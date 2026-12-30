// PX21 V80os (etapa 7, parte 7b): player de CG nativo (FFmpeg). Ver px21_bink_nativo.h.
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/som/px21_som_alasd.h" // PX21 V80tj: som nativo exige o player de CG nativo
#include "runtime/reescrita/px21_servicos.h"
#include "ps2_runtime_macros.h"
#include "runtime/px21_wad_folder_v71.h"
#include "runtime/ee_scheduler.h" // V80rd: syncMovieClockV59 no BinkWait

#include "runtime/reescrita/px21_cg_hd.h" // V80wm
#include "runtime/reescrita/px21_menu.h" // V80wn: limite de quadros
#include "runtime/reescrita/px21_cgs_pak.h" // V80za
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

// funcoes originais do jogo (recompiladas)
void PX21_FN_12BAB0(uint8_t *, R5900Context *, PS2Runtime *); // abre o arquivo (Play)
void PX21_FN_1A7EA0(uint8_t *, R5900Context *, PS2Runtime *); // BinkOpen
void PX21_FN_1AA828(uint8_t *, R5900Context *, PS2Runtime *); // BinkWait
void PX21_FN_1A9800(uint8_t *, R5900Context *, PS2Runtime *); // BinkDoFrame
void PX21_FN_1AADF0(uint8_t *, R5900Context *, PS2Runtime *); // BinkCopyToBuffer
void PX21_FN_1A9E10(uint8_t *, R5900Context *, PS2Runtime *); // BinkNextFrame
void PX21_FN_1AAA70(uint8_t *, R5900Context *, PS2Runtime *); // BinkPause
void PX21_FN_1AA260(uint8_t *, R5900Context *, PS2Runtime *); // BinkGoto
void PX21_FN_1AA668(uint8_t *, R5900Context *, PS2Runtime *); // BinkClose
void PX21_FN_1FAD50(uint8_t *, R5900Context *, PS2Runtime *); // malloc do jogo
void PX21_FN_1FADA0(uint8_t *, R5900Context *, PS2Runtime *); // free do jogo

namespace px21binknativo {
namespace {

constexpr uint32_t kRam = 0x1FFFFFFu;
constexpr uint32_t kTamHbink = 0x300u;
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam), &v, 4); }
inline void retornar(R5900Context *ctx, uint32_t v0) { SET_GPR_U32(ctx, 2, v0); ctx->pc = GPR_U32(ctx, 31); }

struct Contas { std::atomic<uint64_t> quadros{0}, copias{0}, esperasMs{0}, recusas{0}, faltaQuadro{0}; };
Contas &contas() { static Contas c; return c; }

// ---- chamada de uma funcao do jogo (malloc/free) a partir do PC: registradores salvos e restaurados; so o v0 volta
uint32_t chamarJogo(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, void (*fn)(uint8_t *, R5900Context *, PS2Runtime *), uint32_t a0, bool &ok) {
    const R5900Context salvo = *ctx;
    const uint32_t volta = GPR_U32(ctx, 31);
    SET_GPR_U32(ctx, 4, a0);
    ctx->in_delay_slot = false;
    fn(ram, ctx, rt);
    ok = ctx->pc == volta;
    const uint32_t v0 = GPR_U32(ctx, 2);
    *ctx = salvo;
    return v0;
}

// ---- conversao YUV420 -> RGBA (alfa 0), a mesma conta do conversor do jogo (0x1b59d0; constantes do ELF 0x249540..0x249560)
inline int c8(int x) { return x < 0 ? 0 : (x > 255 ? 255 : x); }
void converter(const AVFrame *f, uint32_t w, uint32_t h, std::vector<uint8_t> &rgba) {
    rgba.resize(size_t(w) * h * 4u);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t *Y = f->data[0] + size_t(y) * f->linesize[0];
        const uint8_t *U = f->data[1] + size_t(y / 2u) * f->linesize[1];
        const uint8_t *V = f->data[2] + size_t(y / 2u) * f->linesize[2];
        uint8_t *o = rgba.data() + size_t(y) * w * 4u;
        for (uint32_t x = 0; x < w; ++x) {
            const int yl = Y[x] > 16 ? Y[x] - 16 : 0;
            const int yc = int((unsigned(yl) * 19077u) >> 14);
            const int u = int(U[x / 2u]) - 128, v = int(V[x / 2u]) - 128;
            o[4 * x + 0] = uint8_t(c8(yc + ((v * 13075) >> 13)));
            o[4 * x + 1] = uint8_t(c8(yc + ((u * -3209) >> 13) + ((v * -6660) >> 13)));
            o[4 * x + 2] = uint8_t(c8(yc + ((u * 16525) >> 13)));
            o[4 * x + 3] = 0u;
        }
    }
}

struct Quadro { uint32_t numero = 0; std::vector<uint8_t> rgba; std::vector<uint8_t> audio; }; // audio: blocos planares de 1024 bytes

struct Video {
    uint32_t hbink = 0;
    std::string caminho;
    uint32_t w = 0, h = 0, quadros = 0, fpsNum = 30, fpsDen = 1, tamCab = 0;
    PS2Runtime *rt = nullptr;
    // decodificacao (thread propria)
    std::thread th;
    std::atomic<bool> parar{false};
    std::mutex mx;
    std::condition_variable cv;
    std::deque<Quadro> prontos;
    bool fim = false;
    uint32_t pular = 0; // Goto: descarta ate este quadro
    // apresentacao (thread do jogo)
    Quadro atual;
    bool iniciado = false, pausado = false;
    std::chrono::steady_clock::time_point t0{}, pausaIni{};
    // PX21 V80wm: versao HD (CGs/HD/NOME.webm). O jogo ve um video de quadros*fator e fps*fator; o quadro original da vez e
    // ceil(alvo/fator) (som e RAM), e o HD e o proprio alvo.
    uint32_t fator = 1;
    std::string caminhoHd;
    bool soSom = false; // V80za: do pacote: o original so tem a trilha de som; a imagem e sempre a HD
    std::thread thHd;
    std::mutex mxHd;
    std::condition_variable cvHd;
    std::deque<std::shared_ptr<px21cghd::Quadro>> prontosHd;
    bool fimHd = false;
    std::atomic<uint32_t> alvoHd{1}; // quadro que o jogo quer: os atrasados nao sao nem copiados
    uint64_t hdMostrados = 0;
    // PX21 V80wn: o video segue o RELOGIO: o NextFrame pula os quadros vencidos (jogo a 30, limite de FPS, engasgo): nunca acelera nem atrasa.
    // hdMeia: so os quadros pares sao abertos (o conversor deixa os outros descartaveis): limite de ate 30 FPS ou maquina que nao acompanha.
    // hdDesistiu: nem assim acompanhou -> volta para a imagem original, sem parar o video.
    std::atomic<bool> hdMeia{false}, hdDesistiu{false};
    uint32_t hdUltimo = 0, janela = 0, janelaFaltas = 0;
    uint32_t batidasAntes = 0; // 0x268558 antes da CG (0 = nao mexeu)
};

std::mutex g_mx;
std::map<uint32_t, std::unique_ptr<Video>> g_videos; // HBINK -> video
std::string g_nomePendente;                          // nome anotado pelo Play (0x12BAB0) para o proximo BinkOpen

Video *video(uint32_t hbink) {
    std::lock_guard<std::mutex> lk(g_mx);
    auto it = g_videos.find(hbink);
    return it == g_videos.end() ? nullptr : it->second.get();
}

std::string acharArquivo(const std::string &nome) {
    if (!px21WadFolderV71::folder()) return {};
    std::string base = nome;
    const size_t barra = base.find_last_of("/\\:");
    if (barra != std::string::npos) base = base.substr(barra + 1);
    std::string up = base; for (auto &c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
    std::error_code ec;
    for (const char *pasta : {px21WadFolderV71::folderCgs(), px21WadFolderV71::folder()}) if (pasta) // PX21 V80wg: CGs/ primeiro
    for (const auto &e : std::filesystem::directory_iterator(pasta, ec)) {
        std::string n = e.path().filename().string(); for (auto &c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (n == up) return e.path().string();
    }
    if (auto *v = up.size() > 4u ? px21voz::atual() : nullptr) { // V80zg: a trilha dublada, se a voz escolhida tiver esta CG (a imagem e a HD do cgs.pak)
        const std::string n = px21voz::minusculas(up.substr(0, up.size() - 4u)); const std::string som = n + ".som";
        if (v->pk.itens.count(som) && px21cgspak::achar(n + ".webm")) { std::fprintf(stderr, "[PX21-VOZ-V80zg] CG %s: som de %s.voz\n", n.c_str(), v->codigo.c_str()); return px21cgspak::kMarca + "voz:" + v->codigo + ":" + som; }
    }
    if (up.size() > 4u) if (const auto *i = px21cgspak::achar(up.substr(0, up.size() - 4u) + ".som")) return px21cgspak::kMarca + i->nome; // V80za
    return {};
}

// PX21 V80za: o FFmpeg le do arquivo solto ou de dentro do CGs/cgs.pak (um FILE por video aberto: as threads nao disputam o arquivo)
int lerPak(void *o, uint8_t *d, int n) { auto *f = static_cast<px21cgspak::Fonte *>(o); const size_t k = f->ler(d, size_t(std::max(n, 0))); return k ? int(k) : AVERROR_EOF; }
int64_t irPak(void *o, int64_t p, int de) {
    auto *f = static_cast<px21cgspak::Fonte *>(o); de &= ~AVSEEK_FORCE;
    if (de == AVSEEK_SIZE) return int64_t(f->tam);
    const int64_t a = de == SEEK_CUR ? int64_t(f->pos) + p : de == SEEK_END ? int64_t(f->tam) + p : p;
    return f->ir(a) ? a : AVERROR(EINVAL);
}
void soltarPb(AVIOContext *pb) { if (!pb) return; delete static_cast<px21cgspak::Fonte *>(pb->opaque); av_freep(&pb->buffer); avio_context_free(&pb); }
void fecharFmt(AVFormatContext **f) { if (!*f) return; AVIOContext *pb = ((*f)->flags & AVFMT_FLAG_CUSTOM_IO) ? (*f)->pb : nullptr; avformat_close_input(f); soltarPb(pb); }
int abrirFmt(AVFormatContext **f, const std::string &caminho) {
    if (!px21cgspak::doPak(caminho)) return avformat_open_input(f, caminho.c_str(), nullptr, nullptr);
    auto fonte = px21cgspak::abrir(caminho); if (!fonte) return -1;
    constexpr int kBuf = 65536; uint8_t *buf = static_cast<uint8_t *>(av_malloc(size_t(kBuf))); if (!buf) return -1;
    AVIOContext *pb = avio_alloc_context(buf, kBuf, 0, fonte.get(), lerPak, nullptr, irPak); if (!pb) { av_free(buf); return -1; }
    fonte.release(); *f = avformat_alloc_context(); if (!*f) { soltarPb(pb); return -1; }
    (*f)->pb = pb; (*f)->flags |= AVFMT_FLAG_CUSTOM_IO;
    const int r = avformat_open_input(f, nullptr, nullptr, nullptr); if (r < 0) soltarPb(pb); // (a falha solta o fmt, nao o pb)
    return r;
}

// ---- thread de decodificacao: video -> RGBA pronto; audio -> blocos planares de 256 amostras (48 kHz) presos ao quadro seguinte
void decodificar(Video *V) {
    AVFormatContext *fmt = nullptr;
    if (abrirFmt(&fmt, V->caminho) < 0 || (!V->soSom && avformat_find_stream_info(fmt, nullptr) < 0)) { // V80za: no .som o cabecalho ja diz tudo
        std::lock_guard<std::mutex> lk(V->mx); V->fim = true; V->cv.notify_all(); if (fmt) fecharFmt(&fmt); return;
    }
    const int sv = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    const int sa = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    auto abrir = [&](int s) -> AVCodecContext * {
        if (s < 0) return nullptr;
        const AVCodec *c = avcodec_find_decoder(fmt->streams[s]->codecpar->codec_id);
        if (!c) return nullptr;
        AVCodecContext *x = avcodec_alloc_context3(c);
        if (avcodec_parameters_to_context(x, fmt->streams[s]->codecpar) < 0 || avcodec_open2(x, c, nullptr) < 0) { avcodec_free_context(&x); return nullptr; }
        return x;
    };
    AVCodecContext *cvid = V->soSom ? nullptr : abrir(sv), *caud = abrir(sa);
    SwrContext *swr = nullptr;
    if (caud) {
        AVChannelLayout saida = AV_CHANNEL_LAYOUT_STEREO;
        if (swr_alloc_set_opts2(&swr, &saida, AV_SAMPLE_FMT_S16, 48000, &caud->ch_layout, caud->sample_fmt, caud->sample_rate, 0, nullptr) < 0 || swr_init(swr) < 0) swr_free(&swr);
    }
    AVPacket *pkt = av_packet_alloc();
    AVFrame *fr = av_frame_alloc();
    std::vector<int16_t> l, r;        // audio ainda sem bloco completo
    std::vector<uint8_t> audioQuadro; // blocos planares do proximo quadro
    uint32_t numero = 0;
    auto soltarAudio = [&](const int16_t *inter, int n) {
        for (int i = 0; i < n; ++i) { l.push_back(inter[2 * i]); r.push_back(inter[2 * i + 1]); }
        while (l.size() >= 256u) {
            const size_t at = audioQuadro.size(); audioQuadro.resize(at + 1024u);
            std::memcpy(audioQuadro.data() + at, l.data(), 512u); std::memcpy(audioQuadro.data() + at + 512u, r.data(), 512u);
            l.erase(l.begin(), l.begin() + 256); r.erase(r.begin(), r.begin() + 256);
        }
    };
    auto entregarQuadro = [&](const AVFrame *f) {
        ++numero;
        if (numero < V->pular) { audioQuadro.clear(); return; }
        Quadro q; q.numero = numero; if (f) converter(f, V->w, V->h, q.rgba); /* V80za: sem f = so o som */ q.audio.swap(audioQuadro);
        std::unique_lock<std::mutex> lk(V->mx);
        V->cv.wait(lk, [&] { return V->prontos.size() < 6u || V->parar.load(); });
        if (V->parar.load()) return;
        V->prontos.push_back(std::move(q));
        V->cv.notify_all();
    };
    while (!V->parar.load()) {
        const int lido = av_read_frame(fmt, pkt);
        if (lido < 0) break;
        if (V->soSom && pkt->stream_index == sv) entregarQuadro(nullptr); // V80za: um por quadro do original, na mesma ordem: a mesma sincronia
        else if (cvid && pkt->stream_index == sv) {
            if (avcodec_send_packet(cvid, pkt) >= 0)
                while (avcodec_receive_frame(cvid, fr) >= 0) { entregarQuadro(fr); if (V->parar.load()) break; }
        } else if (caud && swr && pkt->stream_index == sa) {
            if (avcodec_send_packet(caud, pkt) >= 0)
                while (avcodec_receive_frame(caud, fr) >= 0) {
                    const int max = swr_get_out_samples(swr, fr->nb_samples);
                    std::vector<int16_t> out(size_t(std::max(max, 0)) * 2u);
                    uint8_t *dst = reinterpret_cast<uint8_t *>(out.data());
                    const int n = swr_convert(swr, &dst, max, const_cast<const uint8_t **>(fr->extended_data), fr->nb_samples);
                    if (n > 0) soltarAudio(out.data(), n);
                }
        }
        av_packet_unref(pkt);
    }
    if (cvid && !V->parar.load()) { avcodec_send_packet(cvid, nullptr); while (avcodec_receive_frame(cvid, fr) >= 0 && !V->parar.load()) entregarQuadro(fr); }
    av_frame_free(&fr); av_packet_free(&pkt);
    if (swr) swr_free(&swr);
    if (cvid) avcodec_free_context(&cvid);
    if (caud) avcodec_free_context(&caud);
    fecharFmt(&fmt);
    std::lock_guard<std::mutex> lk(V->mx); V->fim = true; V->cv.notify_all();
}

// PX21 V80wm: thread do video HD: so decodifica e empacota; a placa converte a cor e ajusta o tamanho
bool abrirHd(const std::string &caminho, AVFormatContext *&fmt, AVCodecContext *&cod, int &sv) {
    if (abrirFmt(&fmt, caminho) < 0) { fmt = nullptr; return false; }
    if (avformat_find_stream_info(fmt, nullptr) >= 0 && (sv = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0)) >= 0)
        if (const AVCodec *c = avcodec_find_decoder(fmt->streams[sv]->codecpar->codec_id)) {
            cod = avcodec_alloc_context3(c);
            if (cod && avcodec_parameters_to_context(cod, fmt->streams[sv]->codecpar) >= 0) {
                cod->thread_count = int(std::clamp(std::thread::hardware_concurrency() / 2u, 1u, 4u)); cod->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
                if (avcodec_open2(cod, c, nullptr) >= 0) return true;
            }
            avcodec_free_context(&cod);
        }
    fecharFmt(&fmt); return false;
}
void decodificarHd(Video *V) {
    AVFormatContext *fmt = nullptr; AVCodecContext *cod = nullptr; int sv = -1;
    if (abrirHd(V->caminhoHd, fmt, cod, sv)) {
        AVPacket *pkt = av_packet_alloc(); AVFrame *fr = av_frame_alloc(); uint32_t pacote = 0;
        const double porSegundo = 60.0 * av_q2d(fmt->streams[sv]->time_base);
        auto receber = [&] {
            while (!V->parar.load() && avcodec_receive_frame(cod, fr) >= 0) {
                const uint32_t numero = uint32_t(double(std::max<int64_t>(fr->best_effort_timestamp, 0)) * porSegundo + 0.5) + 1u; // V80wn: pelo tempo (pacotes podem ser pulados)
                if (numero < V->alvoHd.load() || fr->format != AV_PIX_FMT_YUV420P || fr->width <= 0 || fr->height <= 0) continue;
                auto q = px21cghd::empacotar(numero, uint32_t(fr->width), uint32_t(fr->height), fr->data, fr->linesize);
                std::unique_lock<std::mutex> lk(V->mxHd);
                V->cvHd.wait(lk, [&] { return V->prontosHd.size() < 6u || V->parar.load() || V->hdDesistiu.load(); });
                if (V->hdDesistiu.load()) return;
                V->prontosHd.push_back(std::move(q)); V->cvHd.notify_all();
            }
        };
        while (!V->parar.load() && !V->hdDesistiu.load() && av_read_frame(fmt, pkt) >= 0) {
            if (pkt->stream_index == sv) { const bool impar = (pacote++ & 1u) != 0u; if (!(impar && V->hdMeia.load()) && avcodec_send_packet(cod, pkt) >= 0) receber(); } // V80wn
            av_packet_unref(pkt);
        }
        if (!V->parar.load()) { avcodec_send_packet(cod, nullptr); receber(); }
        av_frame_free(&fr); av_packet_free(&pkt); avcodec_free_context(&cod); fecharFmt(&fmt);
    }
    std::lock_guard<std::mutex> lk(V->mxHd); V->fimHd = true; V->cvHd.notify_all();
}
// PX21 V80zzi (usuario 25/12/2026: engasgos): conferir o video HD (abrir, achar a faixa, medir) lia o disco NA THREAD DO JOGO a cada CG:
// 45 a 85 ms parados em toda abertura de CG. Os do pacote sao medidos uma vez, em segundo plano, logo que o jogo abre (arquivo solto:
// na hora, como antes, porque pode ser trocado com o jogo aberto). Se a CG chegar antes da medida dela, mede na hora.
struct Medida { bool abre = false; double fps = 0.0, dur = 0.0; };
Medida medirAgora(const std::string &c) {
    Medida m; AVFormatContext *fmt = nullptr; AVCodecContext *cod = nullptr; int sv = -1;
    if (!abrirHd(c, fmt, cod, sv)) return m;
    m.abre = true; m.fps = av_q2d(fmt->streams[sv]->avg_frame_rate); m.dur = double(fmt->duration) / AV_TIME_BASE;
    avcodec_free_context(&cod); fecharFmt(&fmt); return m;
}
std::mutex g_mxMedidas; std::map<std::string, Medida> g_medidas;
Medida medirHd(const std::string &c) {
    if (!px21cgspak::doPak(c)) return medirAgora(c);
    { std::lock_guard<std::mutex> lk(g_mxMedidas); const auto it = g_medidas.find(c); if (it != g_medidas.end()) return it->second; }
    const Medida m = medirAgora(c); std::lock_guard<std::mutex> lk(g_mxMedidas); g_medidas[c] = m; return m;
}
// Threads desta parte que nao seguram o jogo: a que mede os videos e as que encerram o decodificador de uma CG fechada.
struct Fundo {
    std::mutex mx; std::atomic<bool> sair{false}; struct T { std::thread th; std::shared_ptr<std::atomic<bool>> fim; }; std::deque<T> ts;
    void rodar(std::function<void()> f) {
        std::lock_guard<std::mutex> lk(mx);
        for (auto it = ts.begin(); it != ts.end();) if (it->fim->load()) { it->th.join(); it = ts.erase(it); } else ++it;
        auto fim = std::make_shared<std::atomic<bool>>(false); ts.push_back(T{std::thread([f = std::move(f), fim] { f(); fim->store(true); }), fim});
    }
    ~Fundo() { sair.store(true); for (auto &t : ts) if (t.th.joinable()) t.th.join(); }
};
Fundo &fundo() { (void)px21cgspak::pacote(); static Fundo f; return f; } // (o pacote nasce antes e morre depois das threads que o leem)
void medirTodas() {
    static std::once_flag uma; std::call_once(uma, [] { Fundo &F = fundo(); F.rodar([&F] {
        const auto t0 = std::chrono::steady_clock::now(); uint32_t n = 0;
        for (const auto &kv : px21cgspak::pacote().itens) {
            const std::string &nome = kv.second.nome; if (F.sair.load()) return;
            if (nome.size() < 5u || nome.compare(nome.size() - 5u, 5u, ".webm") != 0) continue;
            (void)medirHd(px21cgspak::kMarca + nome); ++n; std::this_thread::sleep_for(std::chrono::milliseconds(20)); // sem disputar o disco com o carregamento
        }
    }); });
}
// arquivo HD que combina com o original: existe, abre e tem o dobro dos quadros por segundo e a mesma duracao
std::string acharHd(const std::string &bik, double duracao) {
    const bool pak = px21cgspak::doPak(bik); // V80za: no pacote nao ha imagem original: sempre a HD
    const std::filesystem::path p(pak ? bik.substr(bik.rfind(':') + 1u) : bik); // V80zg: so o nome (a trilha dublada tem "voz:codigo:" antes)
    const std::filesystem::path pasta = pak ? (px21WadFolderV71::folderCgs() ? std::filesystem::path(px21WadFolderV71::folderCgs()) : std::filesystem::path()) : p.parent_path();
    std::string c = (pasta / "HD" / (p.stem().string() + ".webm")).string(); // solto na pasta vale mais que o do pacote
    std::error_code ec; if (!std::filesystem::is_regular_file(c, ec)) { const auto *i = px21cgspak::achar(p.stem().string() + ".webm"); if (!i) return {}; c = px21cgspak::kMarca + i->nome; }
    const Medida md = medirHd(c); const double fps = md.fps, dur = md.dur; // V80zzi: do pacote ja vem medido
    if (!md.abre) { std::fprintf(stderr, "[PX21-CGHD-V80wm] %s nao abre: CG original\n", c.c_str()); return {}; }
    const bool ok = fps > 59.0 && fps < 61.0 && dur > duracao - 0.15 && dur < duracao + 0.15;
    return ok ? c : std::string();
}

void iniciarThread(Video *V, uint32_t pular) {
    V->parar.store(false); V->fim = false; V->pular = pular;
    { std::lock_guard<std::mutex> lk(V->mx); V->prontos.clear(); }
    V->th = std::thread(decodificar, V);
    if (V->fator > 1u) { { std::lock_guard<std::mutex> lk(V->mxHd); V->prontosHd.clear(); V->fimHd = false; } V->thHd = std::thread(decodificarHd, V); } // V80wm
}
void mandarParar(Video *V) { // V80zzi: so avisa, sem esperar
    V->parar.store(true);
    { std::lock_guard<std::mutex> lk(V->mx); V->cv.notify_all(); }
    { std::lock_guard<std::mutex> lk(V->mxHd); V->cvHd.notify_all(); } // V80wm
}
void pararThread(Video *V) {
    mandarParar(V);
    if (V->thHd.joinable()) V->thHd.join();
    if (V->th.joinable()) V->th.join();
}

void relatorio() {
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
    
}

// ---- as funcoes trocadas
void abreArquivo(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x12BAB0
    if (GPR_U32(ctx, 31) == px21end::E_11856C) { // so a chamada do Play
        const uint32_t a0 = GPR_U32(ctx, 4); std::string nome;
        for (uint32_t i = 0; i < 255u; ++i) { const char c = char(ram[(a0 + i) & kRam]); if (!c) break; nome.push_back(c); }
        std::lock_guard<std::mutex> lk(g_mx); g_nomePendente = nome;
    }
    PX21_FN_12BAB0(ram, ctx, rt);
}

void binkOpen(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1A7EA0
    std::string nome; const auto tAbre = std::chrono::steady_clock::now(); // V80zzi
    { std::lock_guard<std::mutex> lk(g_mx); nome.swap(g_nomePendente); }
    const std::string caminho = nome.empty() ? std::string() : acharArquivo(nome);
    uint8_t cab[0x2C] = {};
    bool cabOk = false;
    if (!caminho.empty()) if (px21cgspak::doPak(caminho)) { auto f = px21cgspak::abrir(caminho); cabOk = f && f->ler(cab, sizeof cab) == sizeof cab && std::memcmp(cab, "BIK", 3) == 0; } // V80za
    else if (FILE *f = std::fopen(caminho.c_str(), "rb")) { cabOk = std::fread(cab, 1, sizeof cab, f) == sizeof cab && cab[0] == 'B' && cab[1] == 'I' && cab[2] == 'K'; std::fclose(f); }
    if (!cabOk) {
        contas().recusas.fetch_add(1);
        PX21_FN_1A7EA0(ram, ctx, rt);
        return;
    }
    auto V = std::make_unique<Video>();
    V->caminho = caminho; V->rt = rt; V->soSom = px21cgspak::doPak(caminho); // V80za
    auto c32 = [&](int o) { uint32_t v; std::memcpy(&v, cab + o, 4); return v; };
    V->tamCab = c32(4); V->quadros = c32(8); V->w = c32(0x14); V->h = c32(0x18); V->fpsNum = c32(0x1C); V->fpsDen = c32(0x20);
    if (!V->fpsNum || !V->fpsDen) { V->fpsNum = 30; V->fpsDen = 1; }
    if (V->w == 640u && V->h == 448u && V->fpsNum < 0x40000000u) { // V80wm
        const double fps = double(V->fpsNum) / V->fpsDen;
        if (fps > 29.5 && fps < 30.5) V->caminhoHd = acharHd(caminho, V->quadros / fps);
        if (!V->caminhoHd.empty()) { V->fator = 2u; V->quadros *= 2u; V->fpsNum *= 2u; }
    }
    bool ok = false;
    const uint32_t h = chamarJogo(ram, ctx, rt, PX21_FN_1FAD50, kTamHbink, ok);
    if (!ok || !h) {
        contas().recusas.fetch_add(1);
        std::fprintf(stderr, "[PX21-BINK-V80os] malloc do jogo falhou para '%s': biblioteca Bink original\n", nome.c_str());
        PX21_FN_1A7EA0(ram, ctx, rt);
        return;
    }
    std::memset(ram + (h & kRam), 0, kTamHbink);
    w32(ram, h + 0x00u, V->w); w32(ram, h + 0x04u, V->h); w32(ram, h + 0x08u, V->quadros); w32(ram, h + 0x0Cu, 1u);
    w32(ram, h + 0x10u, 0xFFFFFFFFu); w32(ram, h + 0x14u, V->fpsNum); w32(ram, h + 0x18u, V->fpsDen); w32(ram, h + 0x1Cu, 0u);
    w32(ram, h + 0x20u, GPR_U32(ctx, 5)); w32(ram, h + 0x28u, V->tamCab);
    V->hbink = h;
    Video *pv = V.get();
    { std::lock_guard<std::mutex> lk(g_mx); g_videos[h] = std::move(V); }
    iniciarThread(pv, 1u);
    
    retornar(ctx, h);
}

void binkWait(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1AA828
    Video *V = video(GPR_U32(ctx, 4));
    if (!V) { PX21_FN_1AA828(ram, ctx, rt); return; }
    if (V->pausado) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); retornar(ctx, 1u); return; }
    const uint32_t n = r32(ram, V->hbink + 0x0Cu);
    const auto agora = std::chrono::steady_clock::now();
    if (!V->iniciado) { V->iniciado = true; V->t0 = agora - std::chrono::nanoseconds(int64_t(double(n > 0 ? n - 1 : 0) * 1e9 * V->fpsDen / V->fpsNum)); }
    const auto hora = V->t0 + std::chrono::nanoseconds(int64_t(double(n > 0 ? n - 1 : 0) * 1e9 * V->fpsDen / V->fpsNum));
    // V80wn: a 60, esperar a hora exata fazia perder a batida da tela por um triz (30 trocas/s: o video durava o dobro). Quem da o compasso
    // agora e a batida; aqui so nao deixa passar mais de meio quadro na frente do relogio.
    if (hora > agora && !(V->fator > 1u && hora - agora < std::chrono::milliseconds(9))) {
        // V80rd/V80re: NAO dorme mais o quadro inteiro. Dormindo ate a hora do quadro, as batidas da tela (entregues por esta mesma
        // thread) paravam durante as CGs (ceu roxo: 2.000 batidas a menos em 10 min). O CBinkPlayer::Update (0x117960) chama o BinkWait
        // num laco de ate 50.000 voltas (0x117b1c) ate ele devolver 0; responder "espere" (1) sem deixar o tempo andar fazia as 50.000
        // voltas passarem sem chegar a hora (V80rd2: 2-3 quadros por video, CGs pretas). Agora cada volta dorme no maximo 1 ms e anda o
        // relogio do EE (syncMovieClockV59, o mesmo caminho do Bink original): a batida chega no ponto seguro seguinte e o quadro sai na hora.
        contas().esperasMs.fetch_add(1u); // conta as respostas "espere"
        std::this_thread::sleep_until(std::min(hora, agora + std::chrono::milliseconds(1)));
        // V80ri: o sono passa de 1 ms e o syncMovieClockV59 anda no maximo 1 ms por chamada: com uma chamada so o EE ficava ~10%
        // atras do tempo real e as batidas atrasadas eram perdoadas (ceu roxo: ~45 batidas/s durante as CGs). Ate 3 passos alcancam.
        for (int k = 0; k < 3; ++k) rt->eeScheduler().syncMovieClockV59();
        retornar(ctx, 1u);
        return;
    }
    retornar(ctx, 0u);
}

void binkDoFrame(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1A9800
    Video *V = video(GPR_U32(ctx, 4));
    if (!V) { PX21_FN_1A9800(ram, ctx, rt); return; }
    const uint32_t alvoJogo = r32(ram, V->hbink + 0x0Cu), alvo = (alvoJogo + V->fator - 1u) / V->fator; // V80wm: quadro do original
    std::vector<uint8_t> audio;
    if (V->fator == 1u || V->atual.numero != alvo) { // V80wm: o 2o quadro HD do mesmo original nao repete o som
        std::unique_lock<std::mutex> lk(V->mx); bool pulou = false;
        for (;;) {
            while (!V->prontos.empty() && V->prontos.front().numero < alvo) { // quadros que o jogo pulou: so o audio segue
                audio.insert(audio.end(), V->prontos.front().audio.begin(), V->prontos.front().audio.end());
                V->prontos.pop_front(); pulou = true;
            }
            // V80zi: a fila cheia (6) so de quadros atrasados era esvaziada aqui sem avisar: a thread da CG seguia esperando vaga e o jogo esperava
            // quadro, os dois parados ate o limite de 3 s (acontecia depois de um engasgo de mais de 6 quadros no comeco da CG)
            if (pulou) { V->cv.notify_all(); pulou = false; }
            if (!V->prontos.empty() && V->prontos.front().numero == alvo) {
                V->atual = std::move(V->prontos.front()); V->prontos.pop_front();
                audio.insert(audio.end(), V->atual.audio.begin(), V->atual.audio.end());
                break;
            }
            if (V->fim) {  break; }
            if (!V->cv.wait_for(lk, std::chrono::seconds(3), [&] { return !V->prontos.empty() || V->fim; })) {  break; }
        }
        V->cv.notify_all();
    }
    if (V->fator > 1u && !V->batidasAntes) { // V80wn: uma troca de tela por batida durante a CG HD (o Close devolve)
        V->batidasAntes = std::max(1u, r32(ram, px21end::E_268558)); if (V->batidasAntes == 2u) w32(ram, px21end::E_268558, 1u);
    }
    if (V->fator > 1u && !V->hdDesistiu.load()) { // V80wm: quadro HD da vez. So o primeiro espera; se a maquina atrasar, fica o ultimo mostrado (o som nao para)
        V->alvoHd.store(alvoJogo);
        std::shared_ptr<px21cghd::Quadro> q;
        { std::unique_lock<std::mutex> lk(V->mxHd);
          if (!V->hdMostrados) {
              const auto ini = std::chrono::steady_clock::now();
              V->cvHd.wait_for(lk, std::chrono::milliseconds(600), [&] { return !V->prontosHd.empty() || V->fimHd; });
              if (V->iniciado) V->t0 += std::chrono::steady_clock::now() - ini; // V80wo
          }
          while (!V->prontosHd.empty() && V->prontosHd.front()->numero <= alvoJogo) { q = std::move(V->prontosHd.front()); V->prontosHd.pop_front(); }
          V->cvHd.notify_all(); }
        if (q) { ++V->hdMostrados; V->hdUltimo = q->numero; px21cghd::publicar(std::move(q)); }
        const int limite = px21menu::limiteQuadros(); if (limite > 0 && limite <= 30) V->hdMeia.store(true); // V80wn
        const bool falta = V->hdUltimo + (V->hdMeia.load() ? 1u : 0u) < alvoJogo;
        if (falta) {  ++V->janelaFaltas; }
        if (++V->janela >= 120u) { // a cada ~2 s: mais de 1 em 6 atrasado -> alivia; se ja aliviou, volta para o original
            if (V->janelaFaltas > 20u && !V->fimHd) {
                if (!V->hdMeia.load()) { V->hdMeia.store(true); }
                else if (!V->soSom) { V->hdDesistiu.store(true); { std::lock_guard<std::mutex> lk(V->mxHd); V->prontosHd.clear(); V->cvHd.notify_all(); } px21cghd::publicar(nullptr); }
            }
            V->janela = V->janelaFaltas = 0u;
        }
    }
    for (size_t at = 0; at + 1024u <= audio.size(); at += 1024u) { rt->audioBackend().onPcmTransfer(0u, audio.data() + at, 1024u);  }
    contas().quadros.fetch_add(1);
    relatorio();
    retornar(ctx, 0u);
}

void binkCopyToBuffer(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1AADF0
    Video *V = video(GPR_U32(ctx, 4));
    if (!V) { PX21_FN_1AADF0(ram, ctx, rt); return; }
    const uint32_t dest = GPR_U32(ctx, 5), pitch = GPR_U32(ctx, 6), alt = GPR_U32(ctx, 7), x = GPR_U32(ctx, 8), y = GPR_U32(ctx, 9);
    if (V->atual.rgba.size() == size_t(V->w) * V->h * 4u) {
        const uint32_t linhas = std::min(alt, V->h), bytesLinha = std::min(pitch, V->w * 4u);
        for (uint32_t l = 0; l < linhas; ++l) {
            const uint32_t a = (dest + (y + l) * pitch + x * 4u) & kRam;
            if (uint64_t(a) + bytesLinha > uint64_t(kRam) + 1u) break;
            std::memcpy(ram + a, V->atual.rgba.data() + size_t(l) * V->w * 4u, bytesLinha);
        }
        w32(ram, V->hbink + 0x10u, r32(ram, V->hbink + 0x0Cu));
        contas().copias.fetch_add(1);
    } else if (V->soSom) { w32(ram, V->hbink + 0x10u, r32(ram, V->hbink + 0x0Cu)); contas().copias.fetch_add(1); } // V80za: a imagem HD vai direto para a placa
    retornar(ctx, 0u);
}

void binkNextFrame(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1A9E10
    Video *V = video(GPR_U32(ctx, 4));
    if (!V) { PX21_FN_1A9E10(ram, ctx, rt); return; }
    const uint32_t n = r32(ram, V->hbink + 0x0Cu); uint32_t prox = n + 1u;
    if (V->fator > 1u && V->iniciado && !V->pausado && n < V->quadros) { // V80wn: pula os quadros ja vencidos pelo relogio
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - V->t0).count();
        const double vencido = s * V->fpsNum / V->fpsDen + 1.0; // o quadro k vale de (k-1) a k periodos
        if (vencido > double(prox) + 0.5) prox = uint32_t(std::min(vencido, double(V->quadros)));
        prox = std::min(prox, V->quadros);
    }
    w32(ram, V->hbink + 0x0Cu, prox);
    retornar(ctx, 0u);
}

void binkPause(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1AAA70
    Video *V = video(GPR_U32(ctx, 4));
    if (!V) { PX21_FN_1AAA70(ram, ctx, rt); return; }
    const bool liga = GPR_U32(ctx, 5) != 0u;
    const auto agora = std::chrono::steady_clock::now();
    if (liga && !V->pausado) { V->pausado = true; V->pausaIni = agora; rt->audioBackend().stopPcm(0u); }
    else if (!liga && V->pausado) { V->pausado = false; if (V->iniciado) V->t0 += agora - V->pausaIni; }
    retornar(ctx, liga ? 1u : 0u);
}

void binkGoto(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1AA260
    Video *V = video(GPR_U32(ctx, 4));
    if (!V) { PX21_FN_1AA260(ram, ctx, rt); return; }
    uint32_t q = GPR_U32(ctx, 5);
    if (!q) q = 1u;
    if (q > V->quadros) q = V->quadros;
    pararThread(V);
    rt->audioBackend().stopPcm(0u);
    w32(ram, V->hbink + 0x0Cu, q);
    V->iniciado = false;
    V->atual.numero = 0; V->alvoHd.store(q); V->hdUltimo = 0; V->janela = V->janelaFaltas = 0; // V80wm/wn
    iniciarThread(V, (q + V->fator - 1u) / V->fator);
    retornar(ctx, 0u);
}

void binkClose(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { // 0x1AA668
    const uint32_t h = GPR_U32(ctx, 4);
    std::unique_ptr<Video> V;
    { std::lock_guard<std::mutex> lk(g_mx); auto it = g_videos.find(h); if (it != g_videos.end()) { V = std::move(it->second); g_videos.erase(it); } }
    if (!V) { PX21_FN_1AA668(ram, ctx, rt); return; }
    const auto tFecha = std::chrono::steady_clock::now(); // V80zzi
    mandarParar(V.get()); // V80zzi: o decodificador termina e e solto em segundo plano, no fim desta funcao (ele so mexe nas filas do proprio Video)
    if (V->fator > 1u) { // V80wm
        if (V->batidasAntes == 2u && r32(ram, px21end::E_268558) == 1u) w32(ram, px21end::E_268558, 2u); // V80wn
        px21cghd::publicar(nullptr); 
    }
    rt->audioBackend().stopPcm(0u);
    bool ok = false;
    chamarJogo(ram, ctx, rt, PX21_FN_1FADA0, h, ok);
    { std::shared_ptr<Video> fim(std::move(V)); fundo().rodar([fim] { pararThread(fim.get()); }); } // V80zzi: esperar aqui parava o jogo ate 56 ms
    retornar(ctx, 0u);
}

} // namespace

bool ligado() {
    // V80rd: PADRAO LIGADO. Com a biblioteca Bink do jogo o video da abertura da luta (33_intro) era decodificado na thread do jogo
    // (conversao de cor + decodificador + espera girando no Count: quadros de 3-6 batidas). Ceu roxo 01/12/2026: a gravacao do controle
    // seguiu sincronizada, todas as CGs certas, 0 falhas. PX21_BINK_NATIVO=0 volta a biblioteca do jogo.
    // V80tj: com o som nativo (sem IOP/LIBSD/SPU2) o audio das CGs so existe pelo player nativo (o RAD_IOP_SIDE da biblioteca
    // do jogo toca por ADMA no IOP), entao o som nativo mantem o player ligado mesmo com PX21_BINK_NATIVO=0.
    static const bool v = [] { const char *e = PX21_CHAVE("PX21_BINK_NATIVO"); const bool on = !(e && e[0] == '0') || px21som::somNativoLigado();
        return on; }();
    return v;
}

PS2Runtime::RecompiledFunction lookup(uint32_t pc) {
    switch (pc) {
    case px21end::E_12BAB0: case px21end::E_1A7EA0: case px21end::E_1AA828: case px21end::E_1A9800: case px21end::E_1AADF0: case px21end::E_1A9E10: case px21end::E_1AAA70: case px21end::E_1AA260: case px21end::E_1AA668: break;
    default: return nullptr;
    }
    if (!ligado()) return nullptr;
    medirTodas(); // V80zzi
    switch (pc) {
    case px21end::E_12BAB0: return abreArquivo;
    case px21end::E_1A7EA0: return binkOpen;
    case px21end::E_1AA828: return binkWait;
    case px21end::E_1A9800: return binkDoFrame;
    case px21end::E_1AADF0: return binkCopyToBuffer;
    case px21end::E_1A9E10: return binkNextFrame;
    case px21end::E_1AAA70: return binkPause;
    case px21end::E_1AA260: return binkGoto;
    case px21end::E_1AA668: return binkClose;
    default: return nullptr;
    }
}

} // namespace px21binknativo
