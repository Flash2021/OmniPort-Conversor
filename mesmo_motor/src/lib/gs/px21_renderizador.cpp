#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_estado_mscal.h" // V80lg
#include "runtime/reescrita/px21_tempo_pc.h"
#include "runtime/reescrita/px21_loja_envios.h" // PX21 V80ng
#include "runtime/reescrita/px21_textura_direta.h" // PX21 V80oa
#include "runtime/reescrita/px21_marcas_pc.h" // PX21 V80nk: encerramento seguro
#include "runtime/reescrita/px21_alvos_ee.h" // V80lx
#include "runtime/reescrita/px21_alvos_placa.h" // V80ma: texturas dos alvos na loja do renderizador
#include "runtime/reescrita/px21_fila_passos.h" // V80mf: fila de passos no renderizador
#include "runtime/reescrita/px21_modelos_render.h" // V80mk: montagem do desenho dos modelos no renderizador
#include "runtime/reescrita/px21_apresentacao.h" // V80mf: apresentacao pelo renderizador
#include "runtime/reescrita/px21_fonte_alvo.h" // V80ml: fonte da textura dos modelos lida de alvo + passo pelo renderizador
#include <chrono>
#include "runtime/reescrita/px21_familia5.h" // V80bh
#include "runtime/reescrita/px21_quadro_nativo.h" // V80ez
#include "ps2_runtime_macros.h" // V80gw: px21_2d_direto.h usa GPR_U32/SET_GPR_U32
#include "runtime/reescrita/px21_2d_direto.h"
// PX21 V80uz: px21_paleta_alvo.h saiu (ninguem guardava mais paleta de alvo desde a V80ur)
#include "runtime/reescrita/px21_envio_render.h" // V80mq: envio do EE direto no alvo decidido pelo renderizador
#include "runtime/reescrita/px21_destino_render.h" // V80mp: executor das ordens do EE no renderizador (reserva do GS por ganchos)
#include "runtime/reescrita/px21_fonte_ee.h" // V80mn: textura do EE dos modelos na placa e pacote HD pelo renderizador
#include "runtime/reescrita/px21_texturas_globais.h" // V80hm // V80gw: textura dos modelos lida no EE (decodificacao, chaves e guarda do 2D direto)
#include <atomic>
// PX21 V73: GS nativo (ver px21_renderizador.h). Independente da API grafica: tudo o que
// toca a placa passa por px21gfx::Gravador.
//
// Coerencia entre alvos (texturas da placa) e a VRAM de 4 MB, por pagina de 8 KiB:
// - Target::dirty: paginas em que o alvo e mais novo que a VRAM (ele desenhou depois).
//   Antes de qualquer leitura ou escrita da CPU nessas paginas (transferencias, paleta,
//   textura decodificada, ReadVram), o alvo desce para a VRAM ("download").
// - Target::stale: paginas em que a VRAM (ou outro alvo) e mais nova que o alvo. Antes de
//   o alvo ser usado (desenho, textura, apresentacao), essas linhas sobem da VRAM.
// - pageGen: versao de cada pagina para invalidar o cache de texturas decodificadas.
// (V80oj, 8i: o GS de CPU foi apagado; transferencias e paletas ficam na loja do PC) Antes: o GS em CPU cuidava das transferencias e da paleta (CLUT) na
// VRAM, com a mesma semantica validada; ele nunca desenha aqui.
#include "runtime/gs/px21_renderizador.h"
#include "runtime/gs/gs_backend.h" // V80oj (8i): sem o GS de CPU
#include "runtime/gs/gs_null_backend.h" // V80oj2: px21IniciarTabelasGs
#include "runtime/gs/ps2_gs_memory.h"
#include "runtime/gs/ps2_gs_memory.h"
#include "runtime/gs/ps2_gs_psmct32.h" // V80cl
#include "runtime/gs/ps2_gs_psmt8.h"
#include "runtime/gs/ps2_gs_psmt4.h"

#include <algorithm>
#include <map>   // V80es
#include <set>
#include <tuple>
#include <array>
#include <bitset>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set> // V80bi
#include <vector>

bool px21LoadPngRgbaV76(const std::string &path, std::vector<uint32_t> &rgba, uint32_t &width, uint32_t &height); // px21_png_v76.cpp
bool px21SavePngV79(const std::string &path, const uint32_t *rgba, uint32_t width, uint32_t height);             // idem
extern std::atomic<std::uint32_t> g_px21JobVu1V80hh; // GeometryProcessor.cpp (V80hh)
// PX21 V80ac: verdadeiro enquanto a foto do GS grava (liga o registro da VIF1/VU1 nesse quadro).
// PX21 V80ai: tempo gasto em cada etapa do GS nativo (ns e chamadas). O GeometryProcessor tira a
// diferenca antes/depois de cada job da VU1 e imprime a divisao quando o job passa de 20 ms.
#include "gs/px21_perf_v80ai.h"
#include "runtime/reescrita/px21_hash_rapido.h" // V80ev
#include "runtime/reescrita/px21_moeda_chefe.h" // V80xi
#include "runtime/reescrita/px21_janela.h" // V80xj
Px21PerfV80ai g_px21PerfV80ai;
int g_px21DetailV80aj = 0;
namespace {
struct Px21TimerV80ai {
    uint64_t &ns, &n;
    // V80oq (8k): so pede a hora com o medidor fino ou o detalhe do clarao ligados (antes: 2 leituras da hora por lote)
    const bool on = g_px21DetailV80aj > 0;
    std::chrono::steady_clock::time_point t0 = on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    Px21TimerV80ai(uint64_t &a, uint64_t &b) : ns(a), n(b) {}
    ~Px21TimerV80ai() {
        if (!on) { ++n; return; }
        const uint64_t d = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        ns += d; ++n;
        // V80as: no detalhe do clarao, toda operacao lenta (> 2 ms) com o nome do contador
        if (g_px21DetailV80aj > 0 && d > 2000000u) {
            
            --g_px21DetailV80aj;
        }
    }
};
}
// PX21 V80as: entradas do GS nativo vindas do frontend (paleta, transferencias, envio de imagem...):
// no detalhe do clarao, as que passam de 2 ms saem com o nome.
struct Px21SlowV80as {
    const char *name;
    const bool on = g_px21DetailV80aj > 0; // V80oq: hora so com o detalhe do clarao ligado
    std::chrono::steady_clock::time_point t0 = on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    explicit Px21SlowV80as(const char *n) : name(n) {}
    ~Px21SlowV80as() {
        if (!on || g_px21DetailV80aj <= 0) return;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > 2.0) { --g_px21DetailV80aj; }
    }
};

using px21gfx::BlendFactor;
using px21gfx::BlendOp;
using px21gfx::DepthFunc;
using px21gfx::DrawCommand;
using px21gfx::Pipeline;
using px21gfx::Prim;
using px21gfx::TextureId;
using px21gfx::Vertex;
using px21gfx::Wrap;
namespace shader = px21gfx::shader;

namespace {

constexpr uint32_t kPages = 512u;
using Pages = std::bitset<kPages>;

// PX21 V80nl3 (brilho piscando, testes 204818/211612): quem escreve na VRAM imitada (o alvo e recarregado dela depois).
// lugar: 1 dono/sobre gravado, 2 guardado gravado (materializar), 3 descida de alvo (placa -> VRAM), 4 copia local (TRXDIR 2),
// 5 envio nao cortado. Mostra as 16 primeiras com as paginas e o motivo da descida; contas no relatorio.
bool isColor32(uint32_t psm) { return psm == GS_PSM_CT32 || psm == GS_PSM_CT24; }
bool isColor16(uint32_t psm) { return psm == GS_PSM_CT16 || psm == GS_PSM_CT16S; }
bool isFourBit(uint32_t psm) { return psm == GS_PSM_T4 || psm == GS_PSM_T4HL || psm == GS_PSM_T4HH; }
bool isEightBit(uint32_t psm) { return psm == GS_PSM_T8 || psm == GS_PSM_T8H; }
bool isPaletted(uint32_t psm) { return isFourBit(psm) || isEightBit(psm); }

// Tamanho da pagina (pixels) de cada formato.
void pageExtent(uint32_t psm, uint32_t &w, uint32_t &h) {
    switch (psm) {
    case GS_PSM_CT16: case GS_PSM_CT16S: case GS_PSM_Z16: case GS_PSM_Z16S: w = 64; h = 64; return;
    case GS_PSM_T8: w = 128; h = 64; return;
    case GS_PSM_T4: w = 128; h = 128; return;
    default: w = 64; h = 32; return; // 32 bits, inclusive T8H/T4HL/T4HH
    }
}

// Paginas tocadas pelo retangulo (inclusivo) de um buffer com base em blocos.
Pages pagesOf(uint32_t bp, uint32_t bw, uint32_t psm, int x0, int y0, int x1, int y1) {
    Pages pages;
    if (x1 < x0 || y1 < y0) return pages;
    uint32_t pw = 64, ph = 32;
    pageExtent(psm, pw, ph);
    const uint32_t stride = std::max<uint32_t>(1u, (std::max<uint32_t>(bw, 1u) * 64u) / pw);
    const uint32_t base = bp >> 5;
    const bool unaligned = (bp & 31u) != 0u;
    x0 = std::max(x0, 0); y0 = std::max(y0, 0);
    for (int py = y0 / int(ph); py <= y1 / int(ph); ++py)
        for (int px = x0 / int(pw); px <= x1 / int(pw); ++px) {
            const uint32_t page = base + uint32_t(py) * stride + uint32_t(px);
            pages.set(page % kPages);
            if (unaligned) pages.set((page + 1u) % kPages);
        }
    return pages;
}




uint64_t fnv(const void *data, size_t size, uint64_t h = 14695981039346656037ull) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}


struct Target {
    TextureId color = 0, depth = 0, feedback = 0;
    uint32_t fbp = 0, fbw = 0, psm = 0; // fbp em paginas
    uint32_t width = 0, height = 0;     // 1x
    uint32_t zbp = ~0u, zpsm = 0;
    uint64_t lastUse = 0;
    uint64_t drawSerial = 0, feedbackSerial = ~0ull; // copia de "feedback" so quando o alvo mudou
    // V80am: desenhos contados (++drawSerial nos dois caminhos de desenho) e paginas desenhadas desde a
    // ultima copia de feedback. Se so houve desenhos e nenhum tocou as paginas lidas, a copia ainda vale.
};

struct TexKey {
    uint32_t tbp0, tbw, psm, cpsm, csm, csa, texa, pad; // sem bytes de preenchimento (memcmp/hash)
    uint64_t clut;
    bool operator==(const TexKey &o) const { return std::memcmp(this, &o, sizeof(TexKey)) == 0; }
};
struct TexKeyHash {
    size_t operator()(const TexKey &k) const { return size_t(fnv(&k, sizeof(TexKey))); }
};
// PX21 V74: identidade da textura pelo conteudo (bytes das paginas + paleta + parametros),
// independente de onde ela esta na VRAM. Quando o jogo traz de volta uma textura que ja
// passou por aqui, a imagem pronta na placa e reaproveitada sem decodificar de novo.
struct ContentKey {
    uint32_t blockOffset, tbw, psm, cpsm, csm, csa, texa, width, height, pad; // sem preenchimento
    uint64_t clut, bytes;
    bool operator==(const ContentKey &o) const { return std::memcmp(this, &o, sizeof(ContentKey)) == 0; }
};
static_assert(sizeof(ContentKey) == 56, "ContentKey sem preenchimento");
struct ContentKeyHash {
    size_t operator()(const ContentKey &k) const { return size_t(k.bytes ^ (k.clut * 0x9E3779B97F4A7C15ull) ^ (uint64_t(k.psm) << 56) ^ k.width ^ (uint64_t(k.height) << 16)); }
};
struct ContentTexture {
    TextureId id = 0;
    uint64_t lastUse = 0;
};
// Entrada por endereco (TexKey): aponta para o conteudo que estava la na ultima vez.
struct CachedTexture {
    ContentKey content{};
    TextureId id = 0;
    uint32_t width = 0, height = 0;
    std::vector<uint16_t> pages;
    std::vector<uint32_t> gens;
    uint64_t lastUse = 0;
};


struct Stats {
    uint64_t prims = 0, commands = 0, passes = 0, presents = 0;
    uint64_t f5Triangulos = 0; // V80bh
    // V80cs (etapa 4d): comandos seguidos identicos e com vertices contiguos (juntaveis/juntados), passos
    // quebrados por lote F5 e lotes F5 seguidos com o mesmo estado (candidatos a desenho multiplo).
    uint64_t passosQuebradosF5 = 0;
    uint64_t f5Motivo[8] = {}; // V80bw: recusas por motivo (ordem das saidas do submitFamilia5)
    uint64_t decodes = 0, decodedTexels = 0, feedback = 0;
    uint64_t contentHits = 0, hashedBytes = 0, fastPrims = 0, gpuCopies = 0; // V74
    uint64_t aliasPrims = 0; // V80af: primitivas desenhadas no alvo base deslocado por paginas
    uint64_t batchedDownloads = 0; // V80ag: descidas agrupadas na leitura com paleta
    uint64_t palTargetReads = 0; // V80am: texturas de 8 bits lidas do alvo na placa
    uint64_t gpuConversions = 0; // V80ao: trocas de formato CT32<->CT16 feitas na placa
    uint64_t gpuClutLoads = 0, gpuClutUses = 0, gpuClutCpuFallbacks = 0; // V80bb
    uint64_t hdLoaded = 0, hdFailed = 0; // V76
    uint64_t downloads = 0, downloadedRows = 0, refreshes = 0, refreshedRows = 0;
    uint64_t pabe = 0, date = 0, colclamp = 0, fbmskMixed = 0, mipmap = 0, depthTexture = 0;
};

} // namespace

// V80uq (19/6c-1): campos, estruturas e funcoes sem uso (sobras da VRAM imitada) apagados por editar_v80uq.py.
struct Px21Renderizador::Impl {
    std::unique_ptr<px21gfx::Gravador> dev;
    uint32_t S = 1;
    bool pronto = false; // V80ts: Initialize ja chamado
    mutable std::recursive_mutex mutex;
    std::vector<std::unique_ptr<Target>> targets;
    uint64_t globalGen = 1, useClock = 1;
    std::unordered_map<TexKey, CachedTexture, TexKeyHash> textures;
    std::unordered_map<ContentKey, ContentTexture, ContentKeyHash> contents; // V74: donas das texturas da placa
    uint64_t clutVersion = 1, clutHashVersion = 0, clutHash = 0;
    std::array<uint16_t, 512> clut{};

    // Passo atual (desenhos acumulados de um alvo).
    Target *pass = nullptr;
    // PX21 V80mf: os vertices e comandos acumulados ficam na fila do renderizador (px21_fila_passos.h); verts/cmds sao so
    // nomes para ela (o GS nativo ainda decide quando abrir/fechar o passo, ate a saida da VIF1).
    px21filapassos::Fila fila;
    std::vector<Vertex> &verts = fila.verts;
    std::vector<DrawCommand> &cmds = fila.cmds;
    // PX21 V80ez (5e): destino do quadro nativo chamado pelo EE. Na transicao, os alvos do jogo sao os deste GS
    // nativo: o comando da funcao do EE desenha direto na textura do alvo, depois do que estava acumulado.
    GSFrameReg px21UltimoFrame{};
    bool px21TemFrame = false;
    // PX21 V80mp (item 6, saida do GS, parte 8): o executor das ordens do EE e do renderizador (px21_destino_render.h). O GS so
    // implementa os ganchos da RESERVA (VRAM imitada, paginas velhas/sujas, espelho dos alvos) ate a saida da VIF1.
    struct ReservaV80mp final : px21destino::Reserva {
        Impl *m = nullptr;
        std::recursive_mutex &trava() override { return m->mutex; }
        px21gfx::Gravador *placa() override { return m->dev.get(); }
        bool ultimoFrame(px21quadro::Alvo &out) override {
            if (!m->px21TemFrame) return false;
            out.fbp = m->px21UltimoFrame.fbp; out.fbw = m->px21UltimoFrame.fbw; out.psm = m->px21UltimoFrame.psm;
            return true;
        }
        bool antesDeDesenhar(const px21quadro::Alvo &alvo, uint32_t precisa, int x0, int y0, int x1, int y1, bool substitui) override {
            if (!m->dev || !m->pronto) return false;
            GSFrameReg fr{}; fr.fbp = alvo.fbp; fr.fbw = alvo.fbw; fr.psm = uint8_t(alvo.psm);
            Target &t = m->targetFor(fr, precisa); // V80mo: a loja garante o alvo; aqui o espelho. V80nl8: sem invadir outro alvo
            if (alvo.comZ) m->ensureDepth(t, alvo.zbp, alvo.zpsm); // V80hq
            m->useClock++;
            m->submitPass(); // V80ml: sem abrir o passo do GS; so o que a fila tem vai antes
            
            const int cx0 = std::max(x0, 0), cy0 = std::max(y0, 0);
            const int cx1 = std::min(x1, int(t.width) - 1), cy1 = std::min(y1, int(t.height) - 1);
            if (cx1 >= cx0 && cy1 >= cy0) px21alvosee::desenhou(t.fbp, t.fbw, t.psm, cx0, cy0, cx1, cy1); // V80us: so o mapa do EE
            ++t.drawSerial;
            m->fast.valid = false;
            return true;
        }
        void antesDeLer(const px21quadro::Alvo &o) override {
            m->submitPass();
        }
        void cresceuPorLeitura(const px21quadro::Alvo &o, uint32_t altura) override { // V80mh/mi
            Target *t = m->findTarget(o.fbp, std::max<uint32_t>(o.fbw, 1u), o.psm);
            if (!t) return;
            
            { GSFrameReg fr{}; fr.fbp = t->fbp; fr.fbw = t->fbw; fr.psm = t->psm; m->targetFor(fr, altura); } // V80us: a loja decide
            // V80mi: paginas novas com envio guardado sobem direto dos bytes guardados (V80jv), sem VRAM imitada
            
            if (m->mhLinhas < 8) { ++m->mhLinhas; }
        }
    };
    std::unique_ptr<ReservaV80mp> reservaV80mp;
    std::unique_ptr<px21destino::DestinoRender> destinoV80mp;
     int mhLinhas = 0; // V80mh: alvos de tela crescidos porque o leitor do EE pediu mais linhas
     // V80ky
     // V80lh

    // Transferencia CPU->GS em andamento.
    bool transferActive = false;

    // Ultima textura decodificada (atalho para primitivas seguidas com a mesma textura).
    struct LastDecoded {
        bool valid = false;
        uint32_t tbp0 = 0, tbw = 0, psm = 0, tw = 0, th = 0, cpsm = 0, csm = 0, csa = 0, texa = 0;
        uint64_t clutVersion = 0, globalGen = 0;
    } lastDecoded;

    // PX21 V76: texturas HD do preset (PX21_TEXTURAS_PRESET/manifesto.tsv, gerado pelo
    // pacote_texturas.py). A identidade da textura e a chave do envio que a colocou na
    // VRAM (FNV-1a dos bytes, a mesma do indice.tsv); a da paleta, idem.
    // PX21 V80mn: o manifesto e as texturas HD sao do pacote do renderizador (px21_texturas_hd.h); aqui so o atalho.
    using HdTexture = const px21hd::Textura;

    // PX21 V74: estado ja montado da ultima primitiva. Enquanto o GS nao muda de estado
    // (GSDrawState::stateSerial), a proxima primitiva so converte os vertices e entra no
    // mesmo comando de desenho.
    struct FastState {
        bool valid = false;
        uint64_t serial = 0, globalGen = 0, clutVersion = 0;
        Target *target = nullptr;
        DrawCommand templates[2];
        uint32_t passCount = 0;
        bool decoded = false;          // textura decodificada: conferir se a area usada cabe
        uint32_t srcW = 0, srcH = 0;
        bool palRt = false;            // V80an: textura lida do alvo na placa (paginas conferidas)
        bool palSelf = false;          // V80am: le 8 bits do proprio alvo (copia de feedback)
    } fast;

    TextureId displayTexture = 0; // apresentacao direto da VRAM (sem alvo)

    // PX21 V79: diagnostico da apresentacao e foto pelo gatilho (PX21_GPU_DIAG_GATILHO).
    uint32_t presentLogLines = 0, captures = 0;
    // V80ck: motivo de cada descida (alvo da placa -> VRAM da CPU), para a etapa 4c.
    enum { kDescOutro, kDescEnvioCpu, kDescRefresh, kDescDesenho, kDescDestroi, kDescClutCpu, kDescDecod, kDescApres,
           kDescPaleta, kDescLocalHost, kDescLocalLocal, kDescReadVram, kDescPreto, kDescN };
    struct DescMotivo { int &m; int old; DescMotivo(int &mm, int v) : m(mm), old(mm) { m = v; } ~DescMotivo() { m = old; } };
    // V80fp: diagnostico da queda de FPS (envios T8/T4 desalinhados em paginas desenhadas pela placa -> descida a cada
    // envio). Por pagina: o ultimo retangulo de desenho que a marcou como do alvo. Por recusa: alvo, envio e esse retangulo.
    uint32_t quadroV80fp = 0;
    uint64_t f5TexEeDifere = 0; // V80gw
    uint64_t f5DifClut = 0; // V80gx: qual campo do TEX0 diferiu
    uint64_t f5TexEeSemNada = 0;
     // V80jf: modelos sem textura anexada achados no mapa global do EE
    uint64_t f5AlvoEe = 0, f5AlvoEeSemAlvo = 0;
    // PX21 V80jk: o corte vira GRAVACAO ADIADA. O envio cortado fica guardado (copia simples dos bytes, sem o enderecamento do
    // GS); se algum leitor da memoria imitada (desenho antigo, modelo sem textura do EE, paleta, alvo, copia) precisar de uma
    // pagina cortada, os envios guardados dela sao gravados na hora, na ordem. Quem grava por cima (envio normal, descida de
    // alvo, copia) grava os guardados antes. Teste 184643: texturas distorcidas = ~500 leituras de pagina cortada.
    // V80jm: controle por BLOCO de 256 bytes (como o GS enderessa), nao por pagina: uma pagina tem varias texturas pequenas e
    // paletas; por pagina, cada paleta enviada/carregada obrigava a gravar todas as texturas guardadas dela.
    // V80js: 'mascarados' = blocos que uma escrita mais nova (envio nao cortado / descida de alvo) cobriu INTEIROS depois deste
    // guardado. Eles nao sao gravados de novo (na gravacao: salva os 256 bytes de cada um, grava o envio, restaura). Assim a
    // escrita por cima nao precisa gravar o guardado antes (modelo_corte_v80js.py: 0 erros em 3000 casos).
    uint64_t texEnvioUsadas = 0;
    static uint64_t tex0De(const GSTex0Reg &t) {
        return uint64_t(t.tbp0 & 0x3FFFu) | (uint64_t(t.tbw & 0x3Fu) << 14) | (uint64_t(t.psm & 0x3Fu) << 20) | (uint64_t(t.tw & 0xFu) << 26) |
               (uint64_t(t.th & 0xFu) << 30) | (uint64_t(t.tcc & 1u) << 34) | (uint64_t(t.tfx & 3u) << 35) | (uint64_t(t.cbp & 0x3FFFu) << 37) |
               (uint64_t(t.cpsm & 0xFu) << 51) | (uint64_t(t.csm & 1u) << 55) | (uint64_t(t.csa & 0x1Fu) << 56) | (uint64_t(t.cld & 7u) << 61);
    }
    // V80js: escrita que vai cobrir 'inteiros' por completo: os guardados mais velhos ali deixam esses blocos de lado
    bool recording = false;
    // V80es (etapa 5a): censo do 2D/HUD no quadro da rajada. Chave: alvo, tipo de primitiva, textura, mistura, Z.
    uint64_t censoF5Lotes = 0;
    // PX21 V80h: linha do tempo do quadro fotografado (envios, paletas, desenhos com textura).
    uint32_t orderLines = 0, orderTbp = ~0u, orderCbp = ~0u, orderCsa = ~0u, orderOther = 0, orderRt = 0;
    void orderLog(const char *fmt, ...) {
        if (!recording || orderLines >= 20000u) return;
        ++orderLines;
        va_list ap;
        va_start(ap, fmt);
        std::vfprintf(stderr, fmt, ap);
        va_end(ap);
    }
    uint64_t blackScans = 0;
    // PX21 V80: DISPFB 0 preto por poucos quadros (entre a limpeza e a copia do jogo) repete o
    // ultimo quadro bom em vez de alternar com o FRAME (piscada). PX21_GS_SEGURAR_V80=0 desliga.
    bool heldFrame = false; // V80py: ja ha um quadro na tela (a swapchain da px21rhi segura o ultimo: segurar = nao apresentar de novo)
    bool heldFromDisplay = false;
    uint32_t heldRun = 0;
    uint64_t holds = 0;
    // PX21 V80fz: eventos da apresentacao (quando NAO mostra o DISPFB do jogo: segurado, outro alvo, preto). Sempre
    // ligado, uma linha por mudanca de modo (barato: so nas trocas), ate 3000 linhas.
    Stats stats;
    uint64_t presentCount = 0;


    explicit Impl(std::unique_ptr<px21gfx::Gravador> d) : dev(std::move(d)) {
        S = dev ? dev->scale() : 1u;
        px21hd::pacote().carregar(); // V80mn: pacote HD do renderizador
        px21hd::pacote().carregarPastas(); // V80wq: hud/ e gamepad/
        verts.reserve(1u << 16);
        cmds.reserve(1024);
    }


    // CPU vai escrever 'pages': nenhum alvo pode ter conteudo mais novo ali.





    // Sobe da VRAM as paginas desatualizadas do alvo (todas, ou so 'which').




    // ---------------------------------------------------------------- alvos
    void destroyTarget(Target &t) {
        if (pass == &t) endPass();
        submitPass();
        px21alvosplaca::loja().apagar(*dev, t.fbp, t.fbw, t.psm); // V80ma: cor e profundidade sao da loja do renderizador; V80mb: e a copia
        t.color = 0; t.depth = 0; t.feedback = 0;
    }

    void dropAll() {
        pass = nullptr;
        fila.fechar(); // V80mf
        verts.clear();
        cmds.clear();
        if (dev) px21alvosplaca::loja().apagarTudo(*dev); // V80mb: + copias de leitura // V80ma: cor e profundidade de todos os alvos
        targets.clear();
        for (auto &e : contents) dev->destroyTexture(e.second.id);
        contents.clear();
        for (auto &e : palettes) dev->destroyTexture(e.id); // V80am
        palettes.clear();
        px21hd::pacote().apagarTudo(*dev); // V80mn
        textures.clear();
        ++globalGen;
        lastDecoded.valid = false;
        fast.valid = false;
    }

    Target *findTarget(uint32_t fbp, uint32_t fbw, uint32_t psm) {
        const bool c16 = isColor16(psm);
        for (auto &t : targets)
            if (t->fbp == fbp && t->fbw == fbw && isColor16(t->psm) == c16) return t.get();
        return nullptr;
    }

    uint64_t moDespejos = 0; // V80mo
    void despejarAlvoMo(uint32_t fbp, uint32_t fbw, uint32_t psm) { // a loja escolheu este alvo para sair
        for (size_t i = 0; i < targets.size(); ++i)
            if (targets[i]->fbp == fbp && targets[i]->fbw == fbw && isColor16(targets[i]->psm) == isColor16(psm)) {
                destroyTarget(*targets[i]); // desce as paginas sujas (reserva) e pede a loja para apagar
                targets.erase(targets.begin() + long(i));
                fast.valid = false;
                
                return;
            }
        px21alvosplaca::loja().apagar(*dev, fbp, fbw, psm); // sem espelho no GS: so a loja
    }
    Target &targetFor(const GSFrameReg &frame, uint32_t needHeight) {
        { // PX21 V80nl7 (diagnostico do brilho): quem pede que altura nos alvos do brilho (371 copia da cena, 441 camadas)
            static int mostrasNl7 = 0;
            if ((frame.fbp == 371u || frame.fbp == 441u) && mostrasNl7 < 24) {
                const Target *ja = findTarget(frame.fbp, std::max<uint32_t>(frame.fbw, 1u), frame.psm);
                if (!ja || needHeight > ja->height) { ++mostrasNl7; }
            }
        }
        // V80uv: a loja do renderizador decide a vida do alvo (V80mo); o caminho de antes (GS) saiu
        px21alvosplaca::Alvo a;
        const auto feito = px21alvosplaca::loja().garantir(*dev, frame.fbp, frame.fbw, frame.psm, needHeight, S, useClock,
            [&] { submitPass(); }, [&](uint32_t f, uint32_t w, uint32_t p) { despejarAlvoMo(f, w, p); }, a);
        Target *t = findTarget(a.fbp, a.fbw, frame.psm);
        if (!t) { // espelho novo (criado pela loja agora, ou existia so na loja)
            auto created = std::make_unique<Target>();
            t = created.get();
            t->fbp = a.fbp; t->fbw = a.fbw; t->psm = frame.psm;
            t->width = a.largura; t->height = a.altura;
            t->color = a.cor; t->depth = a.prof;
            targets.push_back(std::move(created));
             
        } else if (feito == px21alvosplaca::Loja::Feito::Crescido || a.altura != t->height) {
            t->color = a.cor; t->depth = a.prof;
            t->feedback = 0; t->feedbackSerial = ~0ull; // a loja apagou a copia de leitura no crescer
            t->height = a.altura;
             
        }
        t->psm = frame.psm;
        t->lastUse = useClock;
        return *t;
    }

    void growTarget(Target &t, uint32_t height) {
        submitPass(); // a textura antiga sera apagada
        px21alvosplaca::loja().crescer(*dev, t.fbp, t.fbw, t.psm, height, t.color, t.depth); // V80ma: a loja cria, copia e apaga
        t.feedback = 0; // V80mb: a loja apagou a copia de leitura no crescer
        t.feedbackSerial = ~0ull;
        t.height = height;
        
    }


    void ensureDepth(Target &t, uint32_t zbp, uint32_t zpsm) {
        // V80mo/V80uv: a loja decide se a profundidade e refeita (sem ou com outro ZBUF)
        bool refeita = false;
        t.depth = px21alvosplaca::loja().garantirProfundidade(*dev, t.fbp, t.fbw, t.psm, zbp, [&] { submitPass(); }, refeita);
        t.zbp = zbp; t.zpsm = zpsm;
    }

    // Comeca (ou continua) o passo de desenho do alvo. As paginas so mudam de dono em
    // markDrawn, por primitiva (V79).
    void activate(Target &t) {
        if (pass == &t) return;
        submitPass();
        pass = &t;
        fila.abrir(t.fbp, t.fbw, t.psm); // V80mf: a fila abre o alvo pela chave do EE (texturas da loja no envio)
    }

    void submitPass() {
        Px21TimerV80ai px21T(g_px21PerfV80ai.gpuNs, g_px21PerfV80ai.gpuN); // V80ai
        { // V80mf: envio pela fila do renderizador (cor/profundidade da loja, juntar V80cs la)
            if (!pass) { fila.limpar(); return; }
            const uint64_t c0 = fila.comandos;
            if (fila.enviar(*dev)) { stats.commands += fila.comandos - c0; ++stats.passes;   }
            return;
        }
        if (!pass || cmds.empty()) {
            verts.clear();
            cmds.clear();
            return;
        }
        px21gfx::Pass p;
        p.color = pass->color;
        p.depth = pass->depth;
        p.width = pass->width * S;
        p.height = pass->height * S;
        p.scale = float(S);
        { // V80cs: comando igual ao anterior (estado inteiro) e que continua os vertices dele = um desenho so.
            size_t w = 0;
            for (size_t i = 0; i < cmds.size(); ++i) {
                if (w != i) cmds[w] = cmds[i];
                ++w;
            }
            cmds.resize(w);
        }
        stats.commands += cmds.size();
        ++stats.passes;
        dev->draw(p, std::move(verts), std::move(cmds));
        verts = std::vector<Vertex>();
        verts.reserve(1u << 16);
        cmds = std::vector<DrawCommand>();
        cmds.reserve(1024);
    }

    void endPass() {
        submitPass();
        pass = nullptr;
        fila.fechar(); // V80mf
    }





    // ---------------------------------------------------------------- texturas HD (V76)
    // PX21 V80mn: loadHdManifest foi para o pacote HD do renderizador (px21hd::Pacote::carregar)


    // PX21 V80lb: registro de paletas reais (V80bi, PX21_PALETAS_REGISTRO_V80BI) removido: coleta de texturas completa




    // PX21 V80mn: hdFor (escolha e carga do PNG) foi para o pacote HD do renderizador (px21hd::Pacote::achar)

    struct Source {
        TextureId id = 0;
        float dim[2] = {1, 1};
        float offset[2] = {0, 0};
        float texelScale = 1;
        bool fromTarget = false;
        bool hd = false; // V76: imagem do preset (filtro linear)
        uint32_t width = 0; // largura 1x decodificada (ou do alvo)
    };

    // Textura vinda de um alvo (render-to-texture): mesma base e largura, formato de cor.
    // PX21 V80me: a textura (32/16 bits) pode ser lida como alvo? Mesmas contas do targetSource, sem efeito nenhum.
    bool alvoLegivelMe(const GSTex0Reg &tex) {
        for (auto &tp : targets) {
            const Target &t = *tp;
            if (t.fbw != std::max<uint32_t>(tex.tbw, 1u) || isColor16(t.psm) != isColor16(tex.psm)) continue;
            const uint32_t base = t.fbp << 5;
            if (tex.tbp0 < base || ((tex.tbp0 - base) & 31u) != 0u) continue;
            uint32_t pw = 64, ph = 32; pageExtent(t.psm, pw, ph);
            const uint32_t stride = std::max<uint32_t>(1u, (t.fbw * 64u) / pw), deltaPages = (tex.tbp0 - base) >> 5;
            if (deltaPages % stride) continue;
            if ((deltaPages / stride) * ph >= t.height) continue;
            return true;
        }
        return false;
    }
    uint64_t meNaoLegivel = 0, meGuardados = 0, mePaleta = 0; // V80me
    uint64_t mlSemAbrir = 0; // V80ml: lotes de modelo sem abrir o passo do GS / que mandaram a fila antes
    bool targetSource(const GSTex0Reg &tex, Target *current, Source &out) {
        Px21TimerV80ai px21T(g_px21PerfV80ai.targetSrcNs, g_px21PerfV80ai.targetSrcN); // V80ai
        if (!(isColor32(tex.psm) || isColor16(tex.psm))) return false;
        // PX21 V80m: primeiro o alvo que comeca exatamente na textura; so depois um alvo que a
        // contem com deslocamento. O fbp 80 (640x480) termina nas paginas onde o 220 comeca: a
        // copia do video (tbp 7040) achava o 80 com y=448 e lia so 32 linhas (CG preta).
        Target *exact = nullptr;
        for (auto &tp : targets)
            if (tp->fbp << 5 == tex.tbp0 && tp->fbw == std::max<uint32_t>(tex.tbw, 1u) && isColor16(tp->psm) == isColor16(tex.psm)) {
                exact = tp.get();
                break;
            }
        for (auto &tp : targets) {
            Target &t = *tp;
            if (exact && &t != exact) continue;
            if (t.fbw != std::max<uint32_t>(tex.tbw, 1u) || isColor16(t.psm) != isColor16(tex.psm)) continue;
            const uint32_t base = t.fbp << 5;
            if (tex.tbp0 < base || ((tex.tbp0 - base) & 31u) != 0u) continue;
            const uint32_t deltaPages = (tex.tbp0 - base) >> 5;
            uint32_t pw = 64, ph = 32;
            pageExtent(t.psm, pw, ph);
            const uint32_t stride = std::max<uint32_t>(1u, (t.fbw * 64u) / pw);
            if (deltaPages % stride) continue;
            const uint32_t yoff = (deltaPages / stride) * ph;
            if (yoff >= t.height) continue;
            t.lastUse = useClock;
            out.fromTarget = true;
            out.dim[0] = float(t.width);
            out.dim[1] = float(t.height);
            out.offset[0] = 0;
            out.offset[1] = float(yoff);
            out.texelScale = float(S);
            out.width = t.width;
            if (&t == current) {
                // Le o proprio alvo: copia o estado ate aqui.
                if (!t.feedback) {
                    t.feedback = px21alvosplaca::loja().copiaDeLeitura(*dev, t.fbp, t.fbw, t.psm); // V80mb: loja do renderizador
                    t.feedbackSerial = ~0ull;
                }
                if (t.feedbackSerial != t.drawSerial) {
                    submitPass();
                    dev->copyTexture(t.color, t.feedback, 0, 0, 0, 0, t.width * S, t.height * S);
                    t.feedbackSerial = t.drawSerial;
                                       ++stats.feedback;
                }
                out.id = t.feedback;
            } else {
                if (pass == &t) submitPass();
                out.id = t.color;
            }
            
            return true;
        }
        return false;
    }

    // PX21 V80ml: a mesma procura do targetSource, so a conta (sem refazer, copiar nem mandar o passo): para conferir com a loja.
    bool alvoDaTexturaGsMl(const GSTex0Reg &tex, uint32_t &fbp, uint32_t &yoffOut) {
        if (!(isColor32(tex.psm) || isColor16(tex.psm))) return false;
        Target *exact = nullptr;
        for (auto &tp : targets)
            if (tp->fbp << 5 == tex.tbp0 && tp->fbw == std::max<uint32_t>(tex.tbw, 1u) && isColor16(tp->psm) == isColor16(tex.psm)) { exact = tp.get(); break; }
        for (auto &tp : targets) {
            const Target &t = *tp;
            if (exact && &t != exact) continue;
            if (t.fbw != std::max<uint32_t>(tex.tbw, 1u) || isColor16(t.psm) != isColor16(tex.psm)) continue;
            const uint32_t base = t.fbp << 5;
            if (tex.tbp0 < base || ((tex.tbp0 - base) & 31u) != 0u) continue;
            const uint32_t deltaPages = (tex.tbp0 - base) >> 5;
            uint32_t pw = 64, ph = 32;
            pageExtent(t.psm, pw, ph);
            const uint32_t stride = std::max<uint32_t>(1u, (t.fbw * 64u) / pw);
            if (deltaPages % stride) continue;
            const uint32_t yoff = (deltaPages / stride) * ph;
            if (yoff >= t.height) continue;
            fbp = t.fbp; yoffOut = yoff;
            return true;
        }
        return false;
    }
    // PX21 V80ml (item 6, saida do GS, parte 4): textura de modelo lida de alvo achada na LOJA do renderizador (px21_fonte_alvo.h).
    // O GS so refaz as paginas cortadas do alvo achado (reserva) e faz a copia de leitura quando o lote le o alvo em que desenha.
    bool fonteAlvoMl(const GSTex0Reg &tex, Target *current, Source &out) {
        px21fontealvo::Achado a;
        const bool lojaOk = px21fontealvo::achar(tex.tbp0, tex.tbw, tex.psm, a);
        uint32_t gFbp = 0, gY = 0;
        // V80my: a conta do GS so roda quando e usada (volta ao GS sem alvo na loja / loja desligada) ou com PX21_CONFERENCIAS=1
        const bool gsOk = (!lojaOk ) ? alvoDaTexturaGsMl(tex, gFbp, gY) : false;
        if (!lojaOk) { return gsOk && targetSource(tex, current, out); }
        Px21TimerV80ai px21T(g_px21PerfV80ai.targetSrcNs, g_px21PerfV80ai.targetSrcN); // V80ai
        Target *gt = findTarget(a.fbp, a.fbw, a.psm);
        if (gt) gt->lastUse = useClock; // reserva: paginas cortadas refeitas dos envios (V80jq/jv)
        out.fromTarget = true;
        out.dim[0] = float(a.largura);
        out.dim[1] = float(a.altura);
        out.offset[0] = 0;
        out.offset[1] = float(a.yoff);
        out.texelScale = float(a.escala);
        out.width = a.largura;
        if (gt && gt == current) { // le o proprio alvo: copia de leitura da loja, refeita so quando ele mudou
            if (!gt->feedback) { gt->feedback = px21alvosplaca::loja().copiaDeLeitura(*dev, gt->fbp, gt->fbw, gt->psm); gt->feedbackSerial = ~0ull; }
            if (gt->feedbackSerial != gt->drawSerial) {
                submitPass();
                dev->copyTexture(gt->color, gt->feedback, 0, 0, 0, 0, gt->width * S, gt->height * S);
                gt->feedbackSerial = gt->drawSerial;
                               ++stats.feedback;
            }
            out.id = gt->feedback;
        } else {
            if (gt && pass == gt) submitPass(); // o que a fila tem para esse alvo vai antes da leitura
            out.id = gt ? gt->color : a.cor;
        }
        
        return true;
    }

    // PX21 V80mm: textura dentro de uma pagina de alvo, com largura diferente da do alvo: pedaco do alvo (px21fontealvo::acharPedaco).
    // Mesmo trato do fonteAlvoMl: o GS refaz as paginas cortadas do alvo (reserva), manda antes o que a fila tem para ele e faz a
    // copia de leitura quando o lote le o alvo em que desenha.
    bool pedacoDoAlvoMm(const GSTex0Reg &tex, uint32_t tw, uint32_t th, Target *current, Source &out) {
        px21fontealvo::Achado a;
        px21alvosee::Dono dn; const bool temDn = px21alvosee::alvoDaPagina(tex.tbp0 >> 5, dn); // V80mm: dono da pagina pelo mapa do EE
        if (!px21fontealvo::acharPedaco(tex.tbp0, tex.psm, tw, th, a, temDn ? int(dn.fbp) : -1, temDn ? uint32_t(dn.fbw) : 0u)) return false;
        Target *gt = findTarget(a.fbp, a.fbw, a.psm);
        if (gt) gt->lastUse = useClock;
        out.fromTarget = true;
        out.dim[0] = float(a.largura);
        out.dim[1] = float(a.altura);
        out.offset[0] = float(a.xoff);
        out.offset[1] = float(a.yoff);
        out.texelScale = float(a.escala);
        out.width = a.largura;
        if (gt && gt == current) {
            if (!gt->feedback) { gt->feedback = px21alvosplaca::loja().copiaDeLeitura(*dev, gt->fbp, gt->fbw, gt->psm); gt->feedbackSerial = ~0ull; }
            if (gt->feedbackSerial != gt->drawSerial) {
                submitPass();
                dev->copyTexture(gt->color, gt->feedback, 0, 0, 0, 0, gt->width * S, gt->height * S);
                gt->feedbackSerial = gt->drawSerial;
                               ++stats.feedback;
            }
            out.id = gt->feedback;
        } else {
            if (gt && pass == gt) submitPass();
            out.id = gt ? gt->color : a.cor;
        }
        
        px21fontealvo::pedacos().fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    // PX21 V80am: textura de 8 bits (T8/T8H) cujas paginas estao todas num alvo de 32 bits com
    // conteudo mais novo que a VRAM: o shader le os bytes direto do alvo (enderecamento do GS) e a
    // paleta vem numa textura 256x1. Sem descer o alvo nem decodificar na CPU (troca de canal do clarao).
    struct PaletteTexture { TextureId id = 0; uint64_t key = 0; uint64_t lastUse = 0; };
    std::vector<PaletteTexture> palettes;



    // V80gw (item 3 da 5f): textura do lote vinda do EE (objeto de textura lido da RAM na hora da lista). So vale quando
    // bate com o TEX0 do desenho (base, largura, formato, tamanho e, com paleta, CBP/CPSM/CSM/CSA); senao, o caminho de
    // antes. Imagem pela mesma chave e guarda do 2D direto (decodificada e enviada a placa uma vez, sem a VRAM imitada).
    // HD do preset pela mesma chave (FNV dos bytes). V80lb: coletor removido.
    // V80gy: TEX0 do desenho e o da textura lida pelo EE (lugar na VRAM, formato, tamanho e, com paleta, a CLUT).
    static bool bateTex(const GSTex0Reg &tex, const px21dois::Textura &t) {
        const uint64_t x = t.tex0;
        if (tex.tbp0 != uint32_t(x & 0x3FFFu) || tex.tbw != uint32_t((x >> 14) & 0x3Fu) || tex.psm != uint32_t((x >> 20) & 0x3Fu) ||
            tex.tw != uint32_t((x >> 26) & 0xFu) || tex.th != uint32_t((x >> 30) & 0xFu)) return false;
        if (isPaletted(tex.psm) && (tex.cbp != uint32_t((x >> 37) & 0x3FFFu) || tex.cpsm != uint32_t((x >> 51) & 0xFu) ||
                                    tex.csm != uint32_t((x >> 55) & 1u) || tex.csa != uint32_t((x >> 56) & 0x1Fu))) return false;
        return true;
    }
    // PX21 V80oq (8k): indice das candidatas da chamada (chave do TEX0 -> indice da MAIS RECENTE que bate). Antes cada lote cuja
    // textura anexada nao batia percorria as ~3.000 candidatas do fim para o comeco (teste 102127: 685.916 lotes sem achar nada
    // = varredura inteira; 1,2 mi achando). A chave usa exatamente os campos do bateTex (os da paleta so quando o formato tem
    // paleta), entao a candidata achada e a mesma da varredura. Refeito so quando o vetor de candidatas muda.
    static uint64_t chaveBateTex(uint32_t tbp, uint32_t tbw, uint32_t psm, uint32_t tw, uint32_t th, uint32_t cbp, uint32_t cpsm, uint32_t csm, uint32_t csa) {
        uint64_t k = uint64_t(tbp & 0x3FFFu) | (uint64_t(tbw & 0x3Fu) << 14) | (uint64_t(psm & 0x3Fu) << 20) | (uint64_t(tw & 0xFu) << 26) | (uint64_t(th & 0xFu) << 30);
        if (isPaletted(psm)) k |= (uint64_t(cbp & 0x3FFFu) << 37) | (uint64_t(cpsm & 0xFu) << 51) | (uint64_t(csm & 1u) << 55) | (uint64_t(csa & 0x1Fu) << 56);
        return k;
    }
    // PX21 V80pf (etapa 17, otimizacao): o indice das candidatas (~4.000 texturas por TEX0) era refeito num unordered_map (um malloc
    // por textura) toda vez que o lote seguinte trazia OUTRA lista de candidatas (listas do resto e partes embutidas se alternam no
    // quadro). Agora: 4 indices guardados (um por lista, o menos usado sai) numa tabela plana com sondagem linear que reaproveita a
    // memoria. Mesma resposta: a chave do lote -> o MAIOR indice com essa chave (como antes).
    struct IndiceCandPf {
        std::shared_ptr<const px21dois::Candidatas> dono; // mantem o vetor vivo (identidade)
        std::vector<uint64_t> chaves; std::vector<uint32_t> valores; // valor = indice + 1 (0 = vazio)
        uint32_t mascara = 0; uint64_t uso = 0;
        static uint32_t mistura(uint64_t k) { return uint32_t((k * 0x9E3779B97F4A7C15ull) >> 32); }
        void montar(const std::shared_ptr<const px21dois::Candidatas> &v) {
            dono = v;
            const size_t n = v ? v->size() : 0u;
            size_t cap = 16u; while (cap < n * 2u + 1u) cap <<= 1u;
            chaves.assign(cap, 0u); valores.assign(cap, 0u); mascara = uint32_t(cap - 1u);
            for (uint32_t i = 0; i < uint32_t(n); ++i) {
                const auto &t = (*v)[i];
                if (!t) continue;
                const uint64_t x = t->tex0;
                const uint64_t k = chaveBateTex(uint32_t(x), uint32_t(x >> 14), uint32_t((x >> 20) & 0x3Fu), uint32_t(x >> 26), uint32_t(x >> 30),
                                                uint32_t(x >> 37), uint32_t(x >> 51), uint32_t(x >> 55), uint32_t(x >> 56));
                uint32_t h = mistura(k) & mascara;
                while (valores[h] && chaves[h] != k) h = (h + 1u) & mascara;
                chaves[h] = k; valores[h] = i + 1u; // o maior indice fica
            }
        }
        int64_t achar(uint64_t k) const {
            uint32_t h = mistura(k) & mascara;
            while (valores[h]) { if (chaves[h] == k) return int64_t(valores[h]) - 1; h = (h + 1u) & mascara; }
            return -1;
        }
    };
    IndiceCandPf candIdxPf[4];
    uint64_t candIdxRelogioPf = 0;
    const px21dois::Textura *candidataQueBate(const GSTex0Reg &tex, const px21render::Familia5Lote &l) {
        if (!l.texCands) return nullptr;
        IndiceCandPf *ix = nullptr;
        for (auto &c : candIdxPf) if (c.dono == l.texCands) { ix = &c; break; }
        if (!ix) {
            ix = &candIdxPf[0];
            for (auto &c : candIdxPf) if (c.uso < ix->uso) ix = &c;
            ix->montar(l.texCands); 
        }
        ix->uso = ++candIdxRelogioPf;
        const px21dois::Candidatas &cands = *ix->dono;
        const int64_t achado = ix->achar(chaveBateTex(tex.tbp0, tex.tbw, tex.psm, tex.tw, tex.th, tex.cbp, tex.cpsm, tex.csm, tex.csa));
        if (achado < 0) return nullptr;
        const uint32_t fim = std::min<uint32_t>(l.texCandFim, uint32_t(cands.size()));
        if (uint32_t(achado) < fim) return cands[size_t(achado)].get();
        for (uint32_t i = fim; i-- > 0;) // (nao acontece: o fim e o tamanho do vetor) varredura como antes
            if (cands[i] && bateTex(tex, *cands[i])) return cands[i].get();
        return nullptr;
    }
    // V80gx: primeiro campo diferente (so para o relatorio)
    void contarDif(const GSTex0Reg &tex, const px21dois::Textura &t) {
        const uint64_t x = t.tex0;
        
        if (tex.psm == uint32_t((x >> 20) & 0x3Fu) && tex.tw == uint32_t((x >> 26) & 0xFu) && tex.th == uint32_t((x >> 30) & 0xFu) &&
            tex.tbp0 == uint32_t(x & 0x3FFFu) && tex.tbw == uint32_t((x >> 14) & 0x3Fu) && tex.cbp == uint32_t((x >> 37) & 0x3FFFu)) ++f5DifClut;
    }
    // PX21 V80mn (item 6, saida do GS, parte 6): a textura do EE vai para a placa pelo renderizador (px21_fonte_ee.h: HD do pacote,
    // guarda e chave do 2D direto, decodificacao). Aqui so a conferencia do TEX0 e os contadores.
    bool eeSource(const GSTex0Reg &tex, const GSTexaReg &texa, const px21dois::Textura &t, uint8_t *rdram, Source &out) {
        if (!bateTex(tex, t)) return false; // V80gy: quem chama ja escolheu a candidata que bate
        if (!dev) return false;
        px21fonteee::Pedido q;
        q.psm = tex.psm; q.cpsm = tex.cpsm; q.csm = tex.csm; q.csa = tex.csa; q.tw = tex.tw; q.th = tex.th;
        q.ta0 = texa.ta0; q.ta1 = texa.ta1; q.aem = texa.aem; q.paleta = isPaletted(tex.psm);
        px21fonteee::Saida so;
        const px21fonteee::Resultado r = px21fonteee::fonte(*dev, q, t, rdram, so);
        if (r == px21fonteee::Falhou) {  return false; }
        if (r == px21fonteee::Hd) {  stats.hdLoaded = px21hd::pacote().carregadas(); stats.hdFailed = px21hd::pacote().falhas(); }
        out.id = so.id; out.dim[0] = so.dim[0]; out.dim[1] = so.dim[1]; out.width = so.width;
        out.texelScale = so.texelScale; out.hd = so.hd;
        if (!so.hd) out.fromTarget = false;
        
        return true;
    }

    // PX21 V80ny: a mesma textura do proprio envio, pela loja de envios do PC (o GS nao recebe mais os envios: px21semgs). O envio
    // so vale se nenhuma pagina dele foi desenhada depois (mapa de alvos do EE). Paleta: o envio que comeca no CBP.
    
    bool texturaDoEnvioLoja(const GSTex0Reg &tg, const GSTexaReg &texa, Source &src) {
        px21lojaenvios::Retrato E;
        if (!px21lojaenvios::envioNoDbp(tg.tbp0, E)) return false;
        auto desenhada = [&](const px21lojaenvios::Retrato &r) {
            bool d = false;
            px21lojaenvios::paraCadaPagina(r.dbp, r.dbw, r.dpsm, r.x, r.y, r.w, r.h, [&](uint32_t p) { px21alvosee::Dono o; if (px21alvosee::alvoDaPagina(p, o)) d = true; });
            return d;
        };
        if (desenhada(E)) return false;
        px21dois::Textura T;
        T.obj = 0x7E210000u | tg.tbp0;
        T.tex0 = tex0De(tg);
        T.bitbltbuf = (uint64_t(E.dbp & 0x3FFFu) << 32) | (uint64_t(E.dbw & 0x3Fu) << 48) | (uint64_t(E.dpsm & 0x3Fu) << 56);
        T.trxreg = uint64_t(E.w) | (uint64_t(E.h) << 32);
        T.copiaImg = E.bytes; T.bytes = uint32_t(E.bytes->size()); T.w = E.w; T.h = E.h;
        T.fnvTex = E.fnv;
        if (isPaletted(tg.psm)) {
            px21lojaenvios::Retrato P;
            if (!px21lojaenvios::envioNoDbp(tg.cbp, P) || desenhada(P)) {  return false; }
            T.palObj = 0x7E220000u | tg.cbp;
            T.copiaPal = P.bytes; T.palBytes = uint32_t(P.bytes->size()); T.palW = P.w; T.palH = P.h;
            T.palBitbltbuf = (uint64_t(P.dbp & 0x3FFFu) << 32) | (uint64_t(P.dbw & 0x3Fu) << 48) | (uint64_t(P.dpsm & 0x3Fu) << 56);
            T.palTrxreg = uint64_t(P.w) | (uint64_t(P.h) << 32);
            T.fnvPal = P.fnv;
            T.cldCarga = (uint32_t(P.w) * P.h >= 256u) ? 1u : 0u; T.csaCarga = 0u; T.cldDesenho = tg.cld;
        }
        uint8_t *rd = nullptr; px21texglob::ler(rd);
        static uint8_t semRam = 0;
        if (!eeSource(tg, texa, T, rd ? rd : &semRam, src)) {  return false; }
         
        return true;
    }
    bool texturaDoEnvio(const GSTex0Reg &tg, const GSTexaReg &texa, Source &src) { // V80jp
        return texturaDoEnvioLoja(tg, texa, src); // V80ny/V80og: so a loja do PC (o GS nao recebe envios)
    }









    // ---------------------------------------------------------------- V80bh: lote da familia 5 pela GPU
    // Mesmo estado do submit() (alvo, textura, mistura, testes, mascara, tesoura), com os vertices calculados
    // na placa pelo shader da familia 5. Casos que este caminho ainda nao cobre devolvem false e o pacote
    // original segue pelo caminho antigo: foto, DATE, alvo novo ou deslocado, textura que a placa desenhou.
    // PX21 V80lq (item 6, b1 dos modelos): com PX21_ESTADO_MODELOS_EE=1 o lote usa o estado que o EE conhecia (lote da VIF1:
    // estado da chamada da VU1, V80lg; grupo montado no EE: estado no marcador do grupo) no lugar do GS na marca: FRAME, TEST,
    // ALPHA, CLAMP, ZBUF, TEX1, SCISSOR, XYOFFSET. TEX0 fica (textura do modelo: b2). Sem valor do EE -> GS (contado).
    uint64_t lvTexaSem = 0; // V80lv
     // V80lw
    uint64_t lqDif[px21estadomscal::kN] = {}, lqIgual[px21estadomscal::kN] = {};
    bool submitFamilia5(const GSDrawState &stGs, const px21render::Familia5Lote &l) {
        px21estadomscal::Estado Eg;
        const uint64_t *eeV = nullptr; uint32_t eeM = 0;
        uint64_t eeTexa = 0; bool eeTexaOk = false; // V80lv
        if (l.eeOk) { eeV = l.eeV; eeM = l.eeMask; eeTexa = l.eeTexa; eeTexaOk = l.eeTexaOk; }
        else if (px21estadomscal::grupoAtual() && px21estadomscal::pegarPorGrupo(px21estadomscal::grupoAtual(), Eg)) { eeV = Eg.v; eeM = Eg.mask; eeTexa = Eg.texa; eeTexaOk = Eg.texaOk; }
        if (!eeV) {  return submitFamilia5Corpo(stGs, l); }
        GSDrawState st = stGs;
        GSContext &cx = st.context;
        const uint32_t c = stGs.prim.ctxt ? 1u : 0u;
        auto tem = [&](int k, uint64_t &v) { const int i = 2 * k + int(c); if (!((eeM >> i) & 1u)) return false; v = eeV[i]; return true; };
        auto conta = [&](int k, bool igual, uint64_t ee, uint64_t gs) {
            if (igual) { ++lqIgual[k]; return; }
            ++lqDif[k];
        };
        uint64_t v;
        if (tem(0, v)) { const uint64_t g = uint64_t(cx.frame.fbp & 0x1FFu) | (uint64_t(cx.frame.fbw & 0x3Fu) << 16) | (uint64_t(cx.frame.psm & 0x3Fu) << 24) | (uint64_t(cx.frame.fbmsk) << 32);
            conta(0, !((v ^ g) & 0xFFFFFFFF3F3F01FFull), v, g);
            cx.frame.fbp = uint32_t(v & 0x1FFu); cx.frame.fbw = uint32_t((v >> 16) & 0x3Fu); cx.frame.psm = uint8_t((v >> 24) & 0x3Fu); cx.frame.fbmsk = uint32_t(v >> 32); }
        if (tem(1, v)) { conta(1, !((v ^ cx.test) & 0x7FFFFull), v, cx.test); cx.test = v; }
        if (tem(2, v)) { conta(2, !((v ^ cx.alpha) & 0x000000FF000000FFull), v, cx.alpha); cx.alpha = v; }
        if (tem(3, v)) { conta(3, v == cx.clamp, v, cx.clamp); cx.clamp = v; }
        if (tem(4, v)) { const uint64_t g = uint64_t(cx.zbuf.zbp & 0x1FFu) | (uint64_t(cx.zbuf.psm & 0xFu) << 24) | (uint64_t(cx.zbuf.zmask ? 1u : 0u) << 32);
            conta(4, !((v ^ g) & 0x000000010F0001FFull), v, g);
            cx.zbuf.zbp = uint32_t(v & 0x1FFu); cx.zbuf.psm = uint8_t(((v >> 24) & 0xFu) | 0x30u); cx.zbuf.zmask = ((v >> 32) & 1u) != 0; }
        if (tem(6, v)) { conta(6, v == cx.tex1, v, cx.tex1); cx.tex1 = v; }
        // PX21 V80lv (b2 dos modelos): TEX0 (ja com o TEX2, V80lt) e TEXA do EE no lugar do GS: a textura do modelo e escolhida pelo
        // que o EE escreveu. V80uv: sem a chave.
        if (st.prim.tme && tem(5, v)) {
            const GSTex0Reg &t0 = cx.tex0;
            const uint64_t g = uint64_t(t0.tbp0 & 0x3FFFu) | (uint64_t(t0.tbw & 0x3Fu) << 14) | (uint64_t(t0.psm & 0x3Fu) << 20) | (uint64_t(t0.tw & 0xFu) << 26) |
                               (uint64_t(t0.th & 0xFu) << 30) | (uint64_t(t0.tcc & 1u) << 34) | (uint64_t(t0.tfx & 3u) << 35) | (uint64_t(t0.cbp & 0x3FFFu) << 37) |
                               (uint64_t(t0.cpsm & 0xFu) << 51) | (uint64_t(t0.csm & 1u) << 55) | (uint64_t(t0.csa & 0x1Fu) << 56);
            conta(5, !((v ^ g) & ((1ull << 61) - 1ull)), v, g);
            GSTex0Reg &tt = cx.tex0;
            tt.tbp0 = uint32_t(v & 0x3FFFu); tt.tbw = uint8_t((v >> 14) & 0x3Fu); tt.psm = uint8_t((v >> 20) & 0x3Fu); tt.tw = uint8_t((v >> 26) & 0xFu);
            tt.th = uint8_t((v >> 30) & 0xFu); tt.tcc = uint8_t((v >> 34) & 1u); tt.tfx = uint8_t((v >> 35) & 3u); tt.cbp = uint32_t((v >> 37) & 0x3FFFu);
            tt.cpsm = uint8_t((v >> 51) & 0xFu); tt.csm = uint8_t((v >> 55) & 1u); tt.csa = uint8_t((v >> 56) & 0x1Fu); tt.cld = uint8_t((v >> 61) & 7u);
            st.textureWidth = static_cast<uint16_t>(1u << std::min<uint32_t>(tt.tw, 10u));
            st.textureHeight = static_cast<uint16_t>(1u << std::min<uint32_t>(tt.th, 10u));
            { // V80lw: TEXA do EE: leitor -> pacote do caminho da VU1 -> valor de inicio (0)
                auto &tx = px21estadomscal::texaV80lw();
                uint64_t tv = 0;
                if (eeTexaOk) tv = eeTexa;
                else if (tx.foraDasListasOk.load(std::memory_order_relaxed)) { tv = tx.foraDasListas.load(std::memory_order_relaxed);  } // V80ly: caminho 0/1
                else ++lvTexaSem; // ninguem do lado do EE escreveu: valor de inicio
                
                GSTexaReg ea; ea.ta0 = uint8_t(tv & 0xFFu); ea.aem = ((tv >> 15) & 1u) != 0; ea.ta1 = uint8_t((tv >> 32) & 0xFFu);
                st.texa = ea;
            }
        }
        if (tem(7, v)) { const uint64_t g = uint64_t(cx.scissor.x0 & 0x7FFu) | (uint64_t(cx.scissor.x1 & 0x7FFu) << 16) | (uint64_t(cx.scissor.y0 & 0x7FFu) << 32) | (uint64_t(cx.scissor.y1 & 0x7FFu) << 48);
            conta(7, !((v ^ g) & 0x07FF07FF07FF07FFull), v, g);
            cx.scissor.x0 = uint16_t(v & 0x7FFu); cx.scissor.x1 = uint16_t((v >> 16) & 0x7FFu); cx.scissor.y0 = uint16_t((v >> 32) & 0x7FFu); cx.scissor.y1 = uint16_t((v >> 48) & 0x7FFu); }
        if (tem(8, v)) { const uint64_t g = uint64_t(cx.xyoffset.ofx) | (uint64_t(cx.xyoffset.ofy) << 32);
            conta(8, !((v ^ g) & 0x0000FFFF0000FFFFull), v, g);
            cx.xyoffset.ofx = uint16_t(v & 0xFFFFu); cx.xyoffset.ofy = uint16_t((v >> 32) & 0xFFFFu); }
        
        static int64_t proxLq = px21relogio::segundosAgora() + 10; // V80oq: relogio barato (antes: hora pedida a cada lote)
        if (px21relogio::segundos() >= proxLq) {
            proxLq = px21relogio::segundosAgora() + 10;
        }
        return submitFamilia5Corpo(st, l);
    }
    bool submitFamilia5Corpo(const GSDrawState &st, const px21render::Familia5Lote &l) {
        const GSContext &ctx = st.context;
        if (ctx.frame.fbw) { px21UltimoFrame = ctx.frame; px21TemFrame = true; } // V80ez
        if (st.prim.type != GS_PRIM_TRISTRIP || st.prim.fst || st.prim.fge) {  ++stats.f5Motivo[0]; return false; }
        const uint64_t test = ctx.test;
        const bool zte = (test >> 16) & 1u;
        const uint32_t ztst = uint32_t(test >> 17) & 3u;
        const bool zwrite = zte && !ctx.zbuf.zmask;
        if (ctx.frame.fbw == 0u || (zte && ztst == 0u)) {  return true; }      // o original nao desenha
        if (ctx.frame.fbmsk == 0xFFFFFFFFu && !zwrite) {  return true; }
        if ((test >> 14) & 1u) {  ++stats.f5Motivo[1]; return false; }                           // DATE
        Target *found = findTarget(ctx.frame.fbp, std::max<uint32_t>(ctx.frame.fbw, 1u), ctx.frame.psm);
        if (!found) {  ++stats.f5Motivo[2]; return false; }
        Target &t = *found;
        const uint32_t tw = st.textureWidth, th = st.textureHeight;
        const uint32_t zpsm = ctx.zbuf.psm;

        Source src;
        uint64_t rttexaMk = 0; // V80mk: alfa de textura lida de alvo (vai para o renderizador)
        // PX21 V80lu: textura de 8/4 bits (T8/T4/T8H) desenhada num alvo da placa: le os indices direto do alvo com a paleta (como o
        // submit() faz, V80am/V80co). Teste 001152: os 79 lotes recusados ('textura desenhada pela placa', targetSource so le
        // 32/16 bits) eram as ~1.500 primitivas que ainda iam pelo caminho antigo (pacote calculado na CPU -> GS). PX21_F5_PALETA_ALVO=0 desliga.
        bool palRtF5 = false, palGpuF5 = false; TextureId palIdF5 = 0; uint32_t palModeF5 = 0;
        int32_t palInfoF5[4] = {0, 0, 0, 0}, clutInfoF5[4] = {0, 0, 0, 0};
        bool luzPixelMk = false;
        { // V80jc: luz por pixel nos modelos (PX21_LUZ_PIXEL=1; desligada = igual ao PS2)
            static const bool luzPixel = [] { const char *e = px21jogo::valor("PX21_LUZ_PIXEL"); return e && e[0] == '1'; }();
            luzPixelMk = luzPixel; // V80mk
        }
        if (st.prim.tme) {
            // Textura que a placa desenhou: V80cg le direto do alvo na placa (como o submit() faz), sem descer o alvo
            // para a CPU; so a paleta de alvo (8 bits) ainda vai pelo caminho antigo.
            // V80gw: textura vinda do EE (objeto na RAM) quando bate com o TEX0: nao consulta a VRAM imitada nem os alvos.
            // V80gy: a textura anexada (ultimo envio antes da parte) ou, se o TEX0 nao bate, a candidata mais recente da
            // chamada com o mesmo TEX0 (ex.: segunda passada com outra textura). Nenhuma = caminho de antes.
            const px21dois::Textura *esc = nullptr;
            if (l.texEe && bateTex(ctx.tex0, *l.texEe)) esc = l.texEe.get();
            else if (l.texCands) {
                esc = candidataQueBate(ctx.tex0, l); // V80oq: indice no lugar da varredura (mesma candidata)
                if (!esc) { if (l.texEe) contarDif(ctx.tex0, *l.texEe); else ++f5TexEeSemNada; }
            } else if (l.texEe) contarDif(ctx.tex0, *l.texEe);
            bool doEe = esc && eeSource(ctx.tex0, st.texa, *esc, l.rdramEe, src);
            if (!doEe) { // V80jf: sem textura anexada que bata -> mapa global do EE (como o caminho antigo, V80hm)
                uint8_t *rdramG = nullptr;
                const auto mapaG = px21texglob::ler(rdramG);
                const GSTex0Reg &tg = ctx.tex0;
                if (mapaG && rdramG) {
                    const auto itG = mapaG->find(px21texglob::chave(tg.tbp0, tg.tbw, tg.psm, tg.tw, tg.th, tg.cbp, tg.cpsm, tg.csm, tg.csa));
                    if (itG != mapaG->end() && itG->second && bateTex(tg, *itG->second) && eeSource(tg, st.texa, *itG->second, rdramG, src)) {
                        doEe = true; 
                    }
                }
            }
            const Pages texPages = doEe ? Pages() : pagesOf(ctx.tex0.tbp0, std::max<uint32_t>(ctx.tex0.tbw, 1u), ctx.tex0.psm, 0, 0, int(tw) - 1, int(th) - 1);
            bool doAlvo = false;
            if (!doEe) { // PX21 V80lx (b3). V80us: so o mapa de alvos do EE (sem a conferencia com as paginas do GS)
                doAlvo = px21alvosee::texturaLeAlvo(texPages);
                // PX21 V80me: o mapa do EE e por PAGINA. Textura de 32/16 bits que nao pode ser lida como alvo (comeco fora do inicio
                // de pagina de um alvo da mesma largura) NAO e leitura de alvo: e textura do EE dentro de pagina desenhada. Teste
                // 220500: CT32 8x8 tbp 14112 -> 'EE sim GS nao' -> lote recusado -> 1.175 primitivas no caminho antigo.
                if (doAlvo && (isColor32(ctx.tex0.psm) || isColor16(ctx.tex0.psm)) && !alvoLegivelMe(ctx.tex0)) {
                    doAlvo = false;
                    // PX21 V80mm: cabe numa pagina so do alvo: e um pedaco dele (le o alvo na placa); senao textura do EE como antes
                    if (pedacoDoAlvoMm(ctx.tex0, tw, th, &t, src)) { doEe = true; ++stats.f5Motivo[5]; rttexaMk = ctx.tex0.psm == GS_PSM_CT24 ? 1u : isColor16(ctx.tex0.psm) ? 2u : 0u; }
                    else ++meNaoLegivel;
                }
            }
            if (l.alvoEe && !doEe) { if (doAlvo) ++f5AlvoEe; else ++f5AlvoEeSemAlvo; } // V80hb
            // PX21 V80ky: textura que E um alvo inteiro (render-to-texture: TBP = base do alvo, mesma largura, mesmo tipo 32/16 bits,
            // cabe nele; ex.: 128x128 CT32 no alvo 361, preparo 0210) le a textura de render direto. V80uv: a leitura geral do alvo
            // (PX21_MODELOS_GPU_ALVO, desligada desde a V80ch) e a paleta do alvo (V80me/V80ur) sairam; o resto que le alvo e recusado.
            bool alvoExatoKy = false;
            if (doAlvo && !l.alvoEe && !doEe && (isColor32(ctx.tex0.psm) || isColor16(ctx.tex0.psm)))
                for (auto &tp : targets)
                    if ((tp->fbp << 5) == ctx.tex0.tbp0 && std::max<uint32_t>(tp->fbw, 1u) == std::max<uint32_t>(ctx.tex0.tbw, 1u) &&
                        isColor16(tp->psm) == isColor16(ctx.tex0.psm) && tw <= tp->width && th <= tp->height) { alvoExatoKy = true;  break; }
            if (doAlvo && !l.alvoEe && !alvoExatoKy) {  ++stats.f5Motivo[3]; return false; } // V80hb
            if (!doEe && !doAlvo && texturaDoEnvio(ctx.tex0, st.texa, src)) { doEe = true; } // V80jp: textura do proprio envio do EE
            if (!doEe && doAlvo) {
                if (!fonteAlvoMl(ctx.tex0, &t, src)) { // V80ml: loja do renderizador (antes targetSource, lista do GS)
                    if (l.alvoEe) {  --f5AlvoEe; } // V80hb: ex.: tela lida como 8 bits com paleta, profundidade
                     ++stats.f5Motivo[3]; return false; // V80ur: sem a paleta do alvo (V80lu, 0 nas gravacoes)
                }
                ++stats.f5Motivo[5]; // V80cg: lidos do alvo na placa (nao e recusa)
                if (ctx.tex0.psm == GS_PSM_CT24) rttexaMk = 1u; // V80mk
                else if (isColor16(ctx.tex0.psm)) rttexaMk = 2u;
            }
            if (!src.id) {  ++stats.f5Motivo[4]; return false; }
            lastDecoded.valid = false; // o atalho do submit() assume a area pedida por ele
        }
        bool botaoMoeda = false; // PX21 V80xi: anel da moeda do chefe com o botao da marca do controle (px21_moeda_chefe.h)
        if (st.prim.tme )
            if (const float raio = px21moeda::raioDoAnel(l); raio > 0.0f && px21moeda::texturaDaMoeda(tw, th, ctx.tex0.psm))
                // V80xs: imagem propria da moeda (teclado: a tecla inteira dentro do disco); sem ela, o botao circulo da marca
                if (const px21hd::Textura *m = px21hd::pacote().acharIcone(*dev, px21icones::chave("moeda"), px21dono::moedaDo2() /* V80zzy */), *h = m && m->id ? m : px21hd::pacote().acharIcone(*dev, px21icones::chave("circulo"), px21dono::moedaDo2()); h && h->id && h->nw) {
                    px21moeda::virarBotao(l, raio); botaoMoeda = true;
                    src = Source(); src.id = h->id; src.dim[0] = float(tw); src.dim[1] = float(th); src.width = tw; // UV de 0 a 1: a imagem inteira
                    src.texelScale = float(h->nw) / float(tw); src.hd = true; rttexaMk = 0;
                    static bool avisou = false; if (!avisou) { avisou = true; }
                }
        // PX21 V80mk (item 6, saida do GS, parte 3): mistura, teste de alfa, mascara, tesoura, uniforms e o desenho com a faixa de
        // guarda sao montados no renderizador (px21_modelos_render.h) com os registros (do EE) e a fonte escolhida acima.
        px21modelos::Estado me;
        me.test = test; me.alpha = ctx.alpha; me.clamp = botaoMoeda ? 5u : ctx.clamp; // V80xi: 5 = sem repetir (U e V)
        me.framePsm = ctx.frame.psm; me.fbmsk = ctx.frame.fbmsk; me.zpsm = zpsm;
        me.ofx = ctx.xyoffset.ofx; me.ofy = ctx.xyoffset.ofy;
        me.scX0 = int(ctx.scissor.x0); me.scY0 = int(ctx.scissor.y0); me.scX1 = int(ctx.scissor.x1); me.scY1 = int(ctx.scissor.y1);
        me.tme = st.prim.tme; me.abe = st.prim.abe; me.pabe = st.pabe; me.fba = (ctx.fba & 1u) != 0u; me.linear = st.linearFilter;
        me.tfx = ctx.tex0.tfx; me.tcc = ctx.tex0.tcc; me.tw = tw; me.th = th;
        me.texaTa0 = st.texa.ta0; me.texaTa1 = st.texa.ta1; me.texaAem = st.texa.aem;
        me.fogR = st.fogR; me.fogG = st.fogG; me.fogB = st.fogB;
        me.luzPixel = luzPixelMk;
        px21modelos::Fonte mf;
        mf.id = src.id; mf.dim[0] = src.dim[0]; mf.dim[1] = src.dim[1]; mf.offset[0] = src.offset[0]; mf.offset[1] = src.offset[1];
        mf.texelScale = src.texelScale; mf.fromTarget = src.fromTarget; mf.hd = src.hd; mf.width = src.width; mf.rttexa = rttexaMk;
        mf.palRt = palRtF5; mf.palGpu = palGpuF5; mf.palId = palIdF5; mf.palMode = palModeF5;
        for (int i = 0; i < 4; ++i) { mf.palInfo[i] = palInfoF5[i]; mf.clutInfo[i] = clutInfoF5[i]; }
        px21modelos::Montado mm;
        px21modelos::montar(me, ctx.zbuf.zmask, mf, S, t.width, t.height, mm);
          stats.pabe += mm.pabeAprox;
        if (mm.tesouraVazia) {  return true; }
        if (mm.precisaProf) ensureDepth(t, ctx.zbuf.zbp, zpsm);
        t.lastUse = ++useClock;
        // PX21 V80ml (parte 5): o lote desenha direto no passo da loja; nao abre o passo do GS
            submitPass(); // so o que ja esta na fila vai antes (mesma ordem do jogo); o passo aberto continua o mesmo

        fast.valid = false;
        lastDecoded.valid = false;
        // Area que o lote pode tocar: a tesoura inteira (os vertices so existem na placa).
        px21alvosee::desenhou(t.fbp, t.fbw, t.psm, mm.sx0, mm.sy0, mm.sx1, mm.sy1); // V80lx: mapa do EE (alvo do estado do EE, V80lq)
        ++t.drawSerial;
        if (mm.cmds.empty()) {  return true; }
        px21gfx::Pass p;
        p.color = t.color;
        p.depth = t.depth;
        p.width = t.width * S;
        p.height = t.height * S;
        p.scale = float(S);
        px21filapassos::passoDaLoja(t.fbp, t.fbw, t.psm, p); // V80mf: texturas do alvo pela loja do renderizador
        uint64_t chaveCs = 0; // V80cs: mesmo alvo, textura e estado do lote F5 anterior (so as constantes/malha mudam)
        {
            chaveCs = (uint64_t(t.color) << 40) ^ (uint64_t(mm.cmds[0].texture) << 20) ^ mm.cmds[0].pipeline.shaderBits;
            for (const auto &c : mm.cmds) chaveCs = chaveCs * 1099511628211ull ^ (uint64_t(c.pipeline.blend.enable) | (uint64_t(c.pipeline.depthWrite) << 1) | (uint64_t(c.pipeline.colorMask) << 2));
        }
        const size_t passosMk = mm.cmds.size();
        // V80dg: lote cuja regra propria desenha triangulo a mais usa os triangulos da VU1 quando ela rodou. PX21_F5_EXTRA_VU1_V80DG=0 desliga.
        const px21modelos::Desenhado dd = px21modelos::desenhar(*dev, p, std::move(mm.cmds), l, me, true);
        if (dd.vazio) return true;

        if (recording) // V80cu: lote F5 na linha do tempo da foto
            orderLog("f5 alvo fbp=%u tbp=%u psm=%02x cbp=%u csa=%u passos=%zu tri=%zu", t.fbp, st.prim.tme ? ctx.tex0.tbp0 : 0u, ctx.tex0.psm,
                     ctx.tex0.cbp, ctx.tex0.csa, passosMk, dd.triangulos);
        return true;
    }



    // ---------------------------------------------------------------- apresentacao
    // PX21 V80b: alvo do buffer exibido, com a altura toda da exibicao. Na CG o video ocupa
    // 448 linhas do fbp=220, mas o alvo nasceu com 224 (altura dos desenhos): a metade de
    // baixo saia preta. As linhas novas vem da VRAM (growTarget marca como desatualizadas).
    Target *displayTarget(const GSFrameReg &frame, uint32_t needHeight) {
        Target *t = findTarget(frame.fbp, std::max<uint32_t>(frame.fbw, 1u), frame.psm);
        if (t && needHeight > t->height && t->fbw >= 8u) { // so buffers de tela inteira
            uint32_t pw = 64, ph = 32;
            pageExtent(t->psm, pw, ph);
            growTarget(*t, std::min<uint32_t>(2048u, ((needHeight + ph - 1u) / ph) * ph));
        }
        return t;
    }



    // PX21 V80mf (saida do GS, parte 2): apresentacao pelo renderizador (px21_apresentacao.h). A escolha e so com os registros
    // do EE (DISPFB/DISPLAY/PMODE), sem ler pixels da placa (o nonBlack lia a tela da placa para a CPU a cada desenho novo do
    // fbp 0), e a textura vem da loja de alvos. O GS nativo so cresce o alvo de tela e sobe paginas da CPU (reserva). Buffer sem
    // alvo na placa, teste da etapa 2, PX21_APRES_PRETO=0 ou quadro segurado (PX21_GS_SEGURAR_V80>0): caminho de antes.
    // V80us: sem alvo na placa para o quadro pedido (2-3 primeiros quadros da partida): mostra preto.
    void presentarPreto(const GSPresentationRequest &r) {
        submitPass();
        if (!displayTexture) {
            displayTexture = dev->createTexture(640u, 512u, px21gfx::Format::RGBA8);
            dev->writeTexture(displayTexture, 0, 0, 640u, 512u, std::vector<uint32_t>(size_t(640u) * 512u, 0u), 1u);
        }
        px21gfx::PresentSource ps;
        ps.texture = displayTexture; ps.sourceScale = 1.0f; ps.width = 640u; ps.height = 448u; ps.tick = r.vsyncTick;
        ++stats.presents; 
        if (++presentCount % 600u == 0u) report();
        dev->present(ps);
    }
    // PX21 V80xb: opcoes "Resolution" e "Textures" (e a proporcao, que muda a escala necessaria) valem na hora, entre um quadro e outro
    void opcoesNaHora() {
        static const bool fixa = [] { const char *e = PX21_CHAVE("PX21_ESCALA"); return e && *e; }(); // testes: escala do comando
        // PX21 V80xj: a imagem do jogo tem o tamanho EXATO que vai aparecer na janela (antes: multiplo inteiro de 640x448, esticado depois)
        static float pedX = 0.0f, pedY = 0.0f; static uint32_t estavel = 0; static bool primeira = true;
        int jw = 0, jh = 0; px21janela::tamanhoPixels(jw, jh); float nx = dev->escalaX(), ny = dev->escalaY();
        if (!fixa && jw > 0 && jh > 0) px21menu::escalaDaTela(float(jw), float(jh), nx, ny);
        if (nx != pedX || ny != pedY) { pedX = nx; pedY = ny; estavel = 0; } else ++estavel; // janela sendo arrastada: espera ela parar
        if ((nx != dev->escalaX() || ny != dev->escalaY()) && (primeira || estavel >= 8u)) {
            primeira = false; constexpr uint32_t n = 1u;
            submitPass(); pass = nullptr; fila.fechar(); dev->escalaAlvos(nx, ny);
            px21alvosplaca::loja().mudarEscala(*dev, n, [&](px21gfx::TextureId de, px21gfx::TextureId para, uint32_t w, uint32_t h, uint32_t antes) {
                px21gfx::Pass p; p.color = para; p.width = w * n; p.height = h * n; p.scale = float(n);
                px21desenho2d::Lote2D l; l.definirEscala(n);
                px21desenho2d::Estado2D e; e.textura = de; e.texLargura = e.tw = w; e.texAltura = e.th = h; e.tfx = 1; e.linear = true; e.texelScale = float(antes);
                e.x1 = int32_t(w) - 1; e.y1 = int32_t(h) - 1;
                px21desenho2d::Vertice2D a, b; b.x = b.s = float(w); b.y = b.t = float(h);
                l.sprite(e, a, b); l.enviar(*dev, p);
            });
            targets.clear(); textures.clear(); ++globalGen; lastDecoded.valid = false; fast.valid = false; // espelhos refeitos a partir da loja
            const auto rXj = dev->real(640u, 447u);
        }
        static const char *tex = px21menu::texturasEscolhidas();
        if (const char *t = px21menu::texturasEscolhidas(); t != tex) { tex = t; submitPass(); pass = nullptr; fila.fechar(); px21hd::pacote().trocarPacote(*dev, t); textures.clear(); ++globalGen; lastDecoded.valid = false; fast.valid = false; }
    }
    void presentRender(const GSPresentationRequest &r) {
        presentRenderQuadro(r); opcoesNaHora(); // V80xb
        if (dev) px21hd::pacote().antecipar(*dev); // PX21 V80yy: texturas HD da cena carregadas antes
    }
    void presentRenderQuadro(const GSPresentationRequest &r) {
        px21apres::Pedido q;
        q.pmode = r.pmode; q.dispfb1 = r.dispfb1; q.display1 = r.display1; q.dispfb2 = r.dispfb2; q.display2 = r.display2; q.tick = r.vsyncTick;
        q.temPreferida = r.hasPreferredSource; q.prefFbp = r.preferredSource.fbp; q.prefFbw = r.preferredSource.fbw;
        q.prefPsm = r.preferredSource.psm; q.prefDestFbp = r.preferredDestFbp;
        px21apres::Escolha e; px21apres::Tela ta, tb;
        if (!px21apres::escolher(q, e, ta, tb)) return presentarPreto(r); // nada valido: o de antes devolve vazio (com a foto/V80jj)
        px21alvosplaca::Alvo la;
        if (!px21alvosplaca::loja().achar(e.fbp, std::max<uint32_t>(e.fbw, 1u), e.psm, la) || !la.cor) {
             // sem alvo na placa (VRAM imitada) ou teste da etapa 2
            return presentarPreto(r);
        }
        GSFrameReg frame{}; frame.fbp = e.fbp; frame.fbw = e.fbw; frame.psm = uint8_t(e.psm);
        (void)displayTarget(frame, e.y + e.tela.h); // cresce o alvo de tela (CG)
        submitPass(); // desenhos acumulados vao a placa antes de mostrar
        if (!px21alvosplaca::loja().achar(e.fbp, std::max<uint32_t>(e.fbw, 1u), e.psm, la) || !la.cor) {  return presentarPreto(r); } // (o crescer trocou a textura)
        px21apres::registrar(e, stats.presents);
        px21gfx::PresentSource ps;
        ps.texture = la.cor;
        ps.sourceScale = float(la.escala);
        ps.x = int32_t(e.x);
        ps.y = int32_t(e.y);
        ps.width = e.tela.w;
        ps.height = e.tela.h;
        ps.tick = r.vsyncTick;
        ps.displayFbp = e.tela.fbp;
        ps.sourceFbp = e.fbp;
        ps.usedPreferred = e.preferida;
        ++stats.presents; quadroV80fp = uint32_t(stats.presents); // V80fp
        if (++presentCount % 600u == 0u) report();
        dev->present(ps); // V80py: apresenta pela px21rhi (swapchain)
        heldFrame = true;
        heldFromDisplay = true;
        heldRun = 0;
        return;
    }


    void report() { // V80uz: so o que ainda existe (o resto eram contas de pecas apagadas nas etapas 18/19)
        return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
        
    }
};

Px21Renderizador::Px21Renderizador(std::unique_ptr<px21gfx::Gravador> device) : m(std::make_unique<Impl>(std::move(device))) {
    px21IniciarTabelasGs(); // V80oj2: tabelas de enderecamento (antes no GS de CPU)
    // V80ez (5e). V80us/V80ux: o executor do renderizador (V80mp) com a reserva dele
    m->reservaV80mp = std::make_unique<Impl::ReservaV80mp>();
    m->reservaV80mp->m = m.get();
    m->destinoV80mp = std::make_unique<px21destino::DestinoRender>(m->reservaV80mp.get());
    px21quadro::instalarDestino(m->destinoV80mp.get());
}

Px21Renderizador::~Px21Renderizador() {
    px21marcaspc::encerrar(this); // PX21 V80nk: a thread da lista para de usar este renderizador antes de ele sumir
    if (m->destinoV80mp) px21quadro::removerDestino(m->destinoV80mp.get()); // V80mp
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    m->dropAll();
    if (m->displayTexture) m->dev->destroyTexture(m->displayTexture);
}

void Px21Renderizador::Initialize() {
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    m->dropAll();
    m->pronto = true; // V80ts: no lugar do ponteiro da VRAM imitada (apagada)
    m->transferActive = false;
    ++m->clutVersion;
}

void Px21Renderizador::Reset() {
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    m->dropAll();
    m->transferActive = false;
    ++m->clutVersion;
}

bool Px21Renderizador::SubmitFamilia5(const GSDrawState &state, const px21render::Familia5Lote &lote) { // V80bh
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    if (!m->pronto) return false; // com a sombra (comparador) ligada, o caminho antigo mantem a comparacao
    return m->submitFamilia5(state, lote);
}

// V80up (19/6b): Submit, LoadClut, BeginTransfer, UploadImage, TextureFlush, ConsumeLocalToHostBytes, Read/WriteVram,
// SnapshotVram e GetTransferSnapshot apagados (sobras do GS, sem chamadas).
void Px21Renderizador::Flush() {
    Px21SlowV80as px21Slow("Flush"); // V80as
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    m->submitPass();
    m->dev->flush();
}

void Px21Renderizador::Sync(GSSyncReason reason) {
    Px21SlowV80as px21Slow("Sync"); // V80as
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    (void)reason; // V80ur: sem descida para a CPU
    m->submitPass();
}

PresentationFrame Px21Renderizador::Present(const GSPresentationRequest &request) {
    // V80qk: apresentacao direta: renderizador -> Gravador de desenhos -> swapchain da px21rhi (V80mf: cai no presentNative se nao servir).
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    m->presentRender(request);
    return PresentationFrame{}; // (sem pixels na CPU)
}

bool Px21Renderizador::ClearFramebuffer(const GSContext &context, uint32_t rgba) {
    Px21SlowV80as px21Slow("ClearFramebuffer"); // V80as
    std::lock_guard<std::recursive_mutex> lock(m->mutex);
    const Pages pages = pagesOf(context.frame.fbp << 5, std::max<uint32_t>(context.frame.fbw, 1u), context.frame.psm,
                                context.scissor.x0, context.scissor.y0, context.scissor.x1, context.scissor.y1);
    (void)pages; (void)rgba; const bool ok = false; // V80oj (8i): sem GS de CPU (a limpeza vem pelo renderizador)
    px21alvosee::marcarDado(context.frame.fbp, context.frame.fbw, context.frame.psm, context.scissor.x0, context.scissor.y0, context.scissor.x1, context.scissor.y1); // V80mg: limpeza = pagina com dado
    return ok;
}

