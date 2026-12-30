// PX21 V80qw (etapa 9f): opcoes do PC (valores, px21.ini). Ver include/runtime/reescrita/px21_menu.h.
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include "runtime/reescrita/px21_menu.h"
#include "runtime/reescrita/px21_idioma.h"
#include "runtime/reescrita/px21_idioma_motor.h" // PX21 V80zd
#include "runtime/reescrita/px21_voz.h" // PX21 V80zg
namespace px21janela { std::string idiomaDoSistema(); } // PX21 V80ze: px21_janela.cpp
#include "runtime/reescrita/px21_apis.h" // PX21 V80ui

#include <algorithm>
#include <array>
#include <cmath> // V80wj
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace px21menu {
namespace {

struct Opcao { const char *nome; std::vector<const char *> valores; std::vector<const char *> ini; const char *chave; bool reinicia; };

// V80rf: renderizadores DESTA plataforma (decisao do usuario, 01/12/2026: o que a plataforma nao troca nao aparece como escolha):
//   Windows: Vulkan, OpenGL (4.3 e 3.3 compativel), D3D11, D3D12 | Linux: Vulkan, OpenGL (4.3 e 3.3) | Android: Vulkan, OpenGL ES 3.2
//   Mac/iPhone/iPad: so Metal (nativo, sem traducao do Vulkan) -> a opcao fica FIXA (mostra o valor, nao muda).
std::vector<const char *> apisNomes() {
#if defined(__APPLE__)
    return {"Metal"};
#elif defined(__ANDROID__)
    return {"Automático", "Vulkan", "OpenGL ES 3.2"};
#else
    std::vector<const char *> v{"Automático", "Vulkan", "OpenGL", "OpenGL compatível (3.3)"};
#if defined(_WIN32)
    v.push_back("Direct3D 11"); v.push_back("Direct3D 12");
#endif
    return v;
#endif
}
std::vector<const char *> apisIni() {
#if defined(__APPLE__)
    return {"metal"};
#elif defined(__ANDROID__)
    return {"automatico", "vulkan", "opengl_es"};
#else
    std::vector<const char *> v{"automatico", "vulkan", "opengl", "opengl_compativel"};
#if defined(_WIN32)
    v.push_back("d3d11"); v.push_back("d3d12");
#endif
    return v;
#endif
}

static std::string &resolucaoPedidaV80yv() { static std::string s; return s; } // V80yv: resolucao que o jogador escolheu (vai para o ini)
static std::atomic<int> &monitorPedidoV80yv() { static std::atomic<int> m{0}; return m; } // V80yv: monitor pedido no menu/ini
static std::atomic<int> &vozesV80zg() { static std::atomic<int> i{0}; return i; } // V80zg: 0 ingles, n = px21voz::lista()[n - 1]
static std::atomic<int> &idiomaV80zd() { static std::atomic<int> i{0}; return i; } // V80zd: 0 ingles, 1 portugues
static std::atomic<int> &geracaoV80zl() { static std::atomic<int> i{0}; return i; } // V80zl
static std::atomic<uint32_t> &geradoresV80zl() { static std::atomic<uint32_t> i{0}; return i; }
static std::atomic<bool> &geracaoTemporalV80zl() { static std::atomic<bool> i{false}; return i; }
struct Estado {
    std::mutex mx;
    std::atomic<int> limite{0};
    std::atomic<bool> vsync{true}, logica60{false}; // V80rk: valem na hora
    std::atomic<int> proporcao{1};                  // V80rm: indice em kProporcoes (0 = automatica: a da janela/monitor)
    std::atomic<float> janela{4.0f / 3.0f};         // V80rm: largura/altura da janela (o renderizador informa a cada apresentacao)
    std::atomic<bool> telaCheia{false};             // V80rn: tela cheia (sem borda, na resolucao do monitor), vale na hora
    std::atomic<int> escalaImagem{0};               // V80ro: 0 desligada, 1 FSR 1 (vale na hora)
    std::atomic<float> resolucao{0.0f};             // V80xb: altura pedida (0 = original; vale na hora)
    std::atomic<const char *> texturas{""};         // V80xb
    std::atomic<bool> suave{false};                 // V80xl
    std::atomic<int> celP{0}, celC{0}, celO{0}, celE{0}; // V80xw
    std::atomic<int> anis{0};                       // V80xk4
    std::atomic<float> distancia{1.0f};             // V80wf: distancia de desenho (fator; vale na hora)
    std::atomic<float> monitor{0.0f};               // V80rm: largura/altura do monitor (0 = ainda nao se sabe: nada e escondido)
    std::vector<Opcao> opcoes;
    std::vector<int> escolha;      // indice do valor de cada opcao
    bool primeiraVezV80ze = false; // V80ze: falta gravar o idioma achado
    std::vector<int> inicial;      // V80sb: escolha da partida (valor do ini ou da variavel de ambiente do comando)
    Estado() {
        opcoes.push_back({"Renderizador", apisNomes(), apisIni(), "api", true});
        opcoes.push_back({"VSync", {"Ligado", "Desligado"}, {"sim", "nao"}, "vsync", false}); // V80rk: vale na hora
        // V80so (pedido do usuario 06/12/2026): presets das frequencias de monitores comuns e de celulares (72/90), todas que existem; 30 = ritmo original. Com o VSync ligado, os acima da frequencia do
        // monitor nao aparecem (mudar()); com ele desligado aparecem todos.
        opcoes.push_back({"Limite de quadros",
                          {"Sem limite", "30", "50", "60", "72", "75", "85", "90", "100", "120", "144", "160", "165", "170", "175", "180", "200", "240", "280", "300", "360", "390", "480", "500", "540", "600"},
                          {"0", "30", "50", "60", "72", "75", "85", "90", "100", "120", "144", "160", "165", "170", "175", "180", "200", "240", "280", "300", "360", "390", "480", "500", "540", "600"},
                          "limite_quadros", false});
        // V80rl/V80rm: "Proporcao da tela" (Hor+ de PC, vale na hora): a camera alarga so o horizontal, o HUD fica na proporcao certa e a
        // imagem sai na proporcao escolhida. "Automatica" segue a janela; as mais largas que o monitor nao aparecem (disponivel()).
        opcoes.push_back({"Proporção da tela", {"Automática", "4:3", "16:9", "16:10", "21:9", "32:9"},
                          {"auto", "4_3", "16_9", "16_10", "21_9", "32_9"}, "proporcao", false}); // V80rm: Hor+ de PC
        opcoes.push_back({"Lógica a 60", {"Não", "Sim"}, {"nao", "sim"}, "logica_60", false}); // V80rk: vale na hora; V80rv: pulos/golpes iguais ao original (§64.490)
        opcoes.push_back({"Tela cheia", {"Não", "Sim"}, {"nao", "sim"}, "tela_cheia", false}); // V80rn: vale na hora (janela troca de modo)
        // V80ro: escala da imagem (upscaler). FSR 1 existe em toda API; FSR 3.1/4, DLSS e XeSS entram depois da etapa 10 (precisam dos
        // vetores de movimento) e so nas APIs/placas que os aceitam (plano, "O que aparece no menu do jogo").
        opcoes.push_back({"Escala da imagem", {"Desligada", "FSR 1", "FSR 3.1", "FSR 4", "DLSS", "XeSS", "MetalFX"}, {"desligada", "fsr1", "fsr31", "fsr4", "dlss", "xess", "metalfx"}, "escala_imagem", false});
        // V80wf (etapa 13, item 11): distancia de desenho (campo da camera que o jogo usa para cortar o que esta longe; V80ap). Vale na hora.
        opcoes.push_back({"Distância de desenho", {"Original", "1,5x", "2x", "3x"}, {"1", "1.5", "2", "3"}, "distancia_desenho", false});
        { // V80wh: texturas = subpastas de textures/ com pacote (troca na proxima abertura). So "Original": a linha fica travada (fixa())
            std::vector<const char *> n; for (const auto &s : px21pastas::pacotesTexturas()) n.push_back(s.c_str());
            opcoes.push_back({"Texturas", n, n, "texturas", false}); // V80xb: vale na hora
        }
        // V80wj: resolucao em que o jogo desenha (troca na proxima abertura: os alvos da placa sao criados na partida)
        opcoes.push_back({"Resolução", {"Original", "480p", "576p", "720p", "900p", "1080p", "1440p (2K)", "2160p (4K)", "Da tela"}, {"original", "480", "576", "720", "900", "1080", "1440", "2160", "tela"}, "resolucao", false}); // V80xb: vale na hora (px21_renderizador, mudarEscala)
        // V80xk4: filtro anisotropico: chao e parede vistos de lado ficam nitidos de longe
        opcoes.push_back({"Filtro anisotrópico", {"Desligado", "4x", "8x", "16x"}, {"0", "4", "8", "16"}, "filtro_anisotropico", false});
        opcoes.push_back({"Antialiasing", {"Não", "Sim"}, {"nao", "sim"}, "antialiasing", false}); // V80xl
        // V80xw (pedido do usuario 19/12/2026): cel shading, forca separada para personagens e cenario; vale na hora
        opcoes.push_back({"Cel shading: personagens", {"Desligado", "Leve", "Médio", "Forte"}, {"0", "1", "2", "3"}, "cel_personagens", false});
        opcoes.push_back({"Cel shading: cenário", {"Desligado", "Leve", "Médio", "Forte"}, {"0", "1", "2", "3"}, "cel_cenario", false});
        opcoes.push_back({"Cel shading: contornos", {"Desligado", "Leve", "Médio", "Forte"}, {"0", "1", "2", "3"}, "cel_contornos", false});
        opcoes.push_back({"Cel shading: efeitos", {"Desligado", "Leve", "Médio", "Forte"}, {"0", "1", "2", "3"}, "cel_efeitos", false});
        opcoes.push_back({"Monitor", {"Principal"}, {"0"}, "monitor", false}); // V80yv (16): a janela preenche com os conectados
        { // V80zd (17), V80ze: ingles + um valor por arquivo de languages/; vale na hora
            std::vector<const char *> n{"English"}, c{"en"}; for (const auto &l : px21idioma::linguas()) { n.push_back(l.nome.c_str()); c.push_back(l.codigo.c_str()); }
            opcoes.push_back({"Idioma", n, c, "idioma", false});
        }
        { // V80zg (18): vozes, separadas do idioma: ingles + um valor por .voz de languages/; vale na proxima leitura do disco
            std::vector<const char *> n{"English"}, c{"en"};
            for (const auto &v : px21voz::lista()) { const char *nome = v->codigo.c_str(); for (const auto &l : px21idioma::linguas()) if (l.codigo == v->codigo) nome = l.nome.c_str(); n.push_back(nome); c.push_back(v->codigo.c_str()); }
            opcoes.push_back({"Vozes", n, c, "vozes", false});
        }
        // V80zl (19): geracao de quadros, separada da ampliacao; desligada por padrao; so aparece o que a placa aceita. Precisa da ampliacao temporal: ligar uma liga a outra
        opcoes.push_back({"Geração de quadros", {"Desligada", "FSR 3", "FSR 4", "DLSS 2x", "DLSS 3x", "DLSS 4x", "XeSS 2x", "XeSS 3x", "XeSS 4x", "MetalFX"}, // V80zp: MetalFX (so 2x)
                          {"desligada", "fsr", "fsr4", "dlss", "dlss3", "dlss4", "xess", "xess3", "xess4", "metalfx"}, "geracao_quadros", false});
        { // PX21 V80ui: so as APIs que funcionam neste PC. Uma so: a opcao fica travada nela (fixa()), sem "Automatico"
            Opcao &o = opcoes[0]; std::vector<const char *> nv, iv;
            for (size_t i = 0; i < o.ini.size(); ++i) if (px21apis::funciona(o.ini[i])) { nv.push_back(o.valores[i]); iv.push_back(o.ini[i]); }
            if (iv.size() == 2u && std::strcmp(iv[0], "automatico") == 0) { nv.erase(nv.begin()); iv.erase(iv.begin()); }
            if (!iv.empty()) { o.valores = nv; o.ini = iv; }
            std::string l; for (const char *x : o.ini) l += std::string(" ") + x;
            std::fprintf(stderr, "[PX21-MENU-V80ui] renderizadores no menu:%s%s\n", l.c_str(), o.ini.size() < 2u ? " (travado)" : "");
        }
        escolha.assign(opcoes.size(), 0);
        // valores atuais (o px21.ini ja virou variavel de ambiente na partida)
        auto env = [](const char *k) { const char *e = std::getenv(k); return std::string(e ? e : ""); };
        const std::string api = env("PX21_GFX_API");
        std::string apiIni = api.empty() ? "automatico" : api;
        if (api == "opengl" && env("PX21_GL_COMPAT") == "1") apiIni = "opengl_compativel";
        if (api == "opengl" && env("PX21_GL_ES") == "1") apiIni = "opengl_es";
        if (px21apis::automatica()) apiIni = "automatico"; // PX21 V80ui: a variavel ja tem a API escolhida pelo jogo
        acharValor(0, apiIni);
        escolha[1] = env("PX21_VSYNC") == "0" ? 1 : 0;
        acharValor(2, env("PX21_LIMITE_QUADROS").empty() ? "0" : env("PX21_LIMITE_QUADROS"));
        acharValor(3, env("PX21_PROPORCAO").empty() ? (env("PX21_WIDESCREEN") == "1" ? "16_9" : "4_3") : env("PX21_PROPORCAO")); // V80rl: o "widescreen" antigo ainda vale
        { const std::string v = env("PX21_LOGICA60"); escolha[4] = (v == "0" || v == "nao") ? 0 : 1; } // V80rt/V80rv: ligada por padrao (scripts no tique original, pulos/golpes conferidos; §64.490); px21.ini "nao"/0 desliga
        escolha[5] = env("PX21_TELA_CHEIA") == "1" ? 1 : 0; telaCheia.store(escolha[5] == 1); // V80rn
        acharValor(6, env("PX21_ESCALA_IMAGEM")); escalaImagem.store(escolha[6]); // V80ro
        acharValor(7, env("PX21_DISTANCIA_DESENHO")); distancia.store(std::strtof(opcoes[7].ini[size_t(escolha[7])], nullptr)); // V80wf
        { const std::string v = px21pastas::minusc(env("PX21_TEXTURAS")); for (size_t i = 0; i < opcoes[8].ini.size(); ++i) if (px21pastas::minusc(opcoes[8].ini[i]) == v) escolha[8] = int(i); } // V80wh
        acharValor(9, env("PX21_RESOLUCAO")); // V80wj
        acharValor(10, env("PX21_ANISOTROPICO")); anis.store(escolha[10]); // V80xk4
        escolha[11] = env("PX21_ANTIALIASING") == "1" ? 1 : 0; suave.store(escolha[11] == 1); // V80xl
        const std::string idiomaIni = env("PX21_IDIOMA"), idiomaSis = idiomaIni.empty() ? px21janela::idiomaDoSistema() : std::string();
        acharValor(17, idiomaIni.empty() ? idiomaSis : idiomaIni); idiomaV80zd().store(escolha[17]); // V80zd
        // V80zt (pedido do usuario): sem "vozes" no settings.ini = vozes originais em ingles, seja qual for o idioma dos textos ou do sistema; a dublagem e escolha no menu
        acharValor(18, env("PX21_VOZES").empty() ? std::string("en") : env("PX21_VOZES")); vozesV80zg().store(escolha[18]);
        acharValor(19, env("PX21_GERACAO_QUADROS")); if (escolha[6] < 2) escolha[19] = 0; geracaoV80zl().store(escolha[19]); // V80zl
        monitorPedidoV80yv().store(std::max(0, std::atoi(env("PX21_MONITOR").c_str()))); // V80yv
        acharValor(12, env("PX21_CEL_PERSONAGENS")); celP.store(escolha[12]); acharValor(13, env("PX21_CEL_CENARIO")); celC.store(escolha[13]); acharValor(14, env("PX21_CEL_CONTORNOS")); celO.store(escolha[14]); acharValor(15, env("PX21_CEL_EFEITOS")); celE.store(escolha[15]); // V80xw
        resolucao.store(env("PX21_RESOLUCAO") == "tela" ? 100000.0f : std::strtof(env("PX21_RESOLUCAO").c_str(), nullptr)); /* V80xj */ if (!opcoes[8].ini.empty()) texturas.store(opcoes[8].ini[size_t(escolha[8])]); // V80xb
        limite.store(std::atoi(opcoes[2].ini[size_t(escolha[2])]));
        vsync.store(escolha[1] == 0); logica60.store(escolha[4] == 1); proporcao.store(escolha[3]);
        resolucaoPedidaV80yv() = opcoes[9].ini[size_t(escolha[9])]; // V80yv
        inicial = escolha; // V80sb
        if (idiomaIni.empty() && !px21pastas::ini().empty()) { // V80ze: 1a abertura: a lingua do sistema fica gravada no settings.ini
            inicial[17] = -1; std::fprintf(stderr, "[PX21-IDIOMA-V80ze] primeira abertura: idioma = %s, vozes = %s\n", opcoes[17].ini[size_t(escolha[17])], opcoes[18].ini[size_t(escolha[18])]); primeiraVezV80ze = true; }
    }
    void acharValor(size_t o, const std::string &v) {
        for (size_t i = 0; i < opcoes[o].ini.size(); ++i) if (v == opcoes[o].ini[i]) { escolha[o] = int(i); return; }
    }
};
bool salvar(Estado &e);
Estado &est() { static Estado e; static const bool gravou = e.primeiraVezV80ze && salvar(e); (void)gravou; return e; } // V80ze

std::filesystem::path arquivoUsuario() {
    if (const auto ini = px21pastas::ini(); !ini.empty()) return ini; // PX21 V80wg
#if defined(_WIN32)
    const char *ad = std::getenv("APPDATA"); return ad ? std::filesystem::path(ad) / px21jogo::kPastaAntiga / "px21.ini" : std::filesystem::path();
#else
    if (const char *xc = std::getenv("XDG_CONFIG_HOME"); xc && *xc) return std::filesystem::path(xc) / px21jogo::kPastaAntiga / "px21.ini";
    const char *h = std::getenv("HOME"); return h ? std::filesystem::path(h) / ".config" / px21jogo::kPastaAntiga / "px21.ini" : std::filesystem::path();
#endif
}

// grava as chaves do menu no px21.ini do usuario (as outras linhas ficam como estao)
bool salvar(Estado &e) {
    const auto p = arquivoUsuario();
    if (p.empty()) return false;
    std::vector<std::string> linhas; std::string l;
    { std::ifstream f(p); while (std::getline(f, l)) linhas.push_back(l); }
    for (size_t o = 0; o < e.opcoes.size(); ++o) {
        // V80sb: so grava o que foi trocado no menu. Uma variavel do comando (ex.: PX21_GFX_API=opengl num teste) vale so naquela
        // execucao e nao vai para o ini; antes, abrir as opcoes gravava "api = opengl" no px21.ini do usuario.
        if (o < e.inicial.size() && e.escolha[o] == e.inicial[o]) continue;
        const std::string chave = e.opcoes[o].chave, nova = chave + " = " + ((o == 9u && !resolucaoPedidaV80yv().empty()) ? resolucaoPedidaV80yv() : std::string(e.opcoes[o].ini[size_t(e.escolha[o])])); // V80yv
        bool achou = false;
        for (auto &x : linhas) {
            const size_t eq = x.find('=');
            if (eq == std::string::npos || x.find_first_of("#;") < eq) continue;
            std::string k = x.substr(0, eq); while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
            size_t a = 0; while (a < k.size() && (k[a] == ' ' || k[a] == '\t')) ++a;
            if (k.substr(a) == chave || (chave == "logica_60" && k.substr(a) == "PX21_LOGICA60")) { // V80xv: o nome antigo vira o novo
                x = nova; achou = true; }
        }
        if (!achou) linhas.push_back(nova);
    }
    std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::trunc);
    if (!f) return false;
    for (const auto &x : linhas) f << x << '\n';
    e.inicial = e.escolha; // V80sb: o ini agora tem estas escolhas (voltar a uma delas depois tambem grava)
    return true;
}

} // namespace

int vozes() { return est(), vozesV80zg().load(std::memory_order_relaxed); } // V80zg
int idioma() { return est(), idiomaV80zd().load(std::memory_order_relaxed); } // V80zd
int limiteQuadros() { return est().limite.load(std::memory_order_relaxed); }
bool vsync() { return est().vsync.load(std::memory_order_relaxed); }
void informarGeradores(uint32_t b) { geradoresV80zl().store(b, std::memory_order_relaxed); } // V80zl
void ligarGeracao(bool t) { geracaoTemporalV80zl().store(t, std::memory_order_relaxed); }
int geracaoQuadros() { return est(), geracaoV80zl().load(std::memory_order_relaxed); }
// V80zm: quadros mostrados por quadro do jogo. 3x e 4x so com pelo menos ~60 quadros de verdade (monitor/multiplo) quando o VSync esta ligado
static int multiploDe(int v) { return v < 3 ? 2 : (v - 3) % 3 + 2; }
static bool cabeNoMonitor(int m) { const int hz = hzMonitor(); return m <= 2 || !vsync() || hz <= 0 || hz / m >= 59; }
int geracaoMultiplo() { int m = multiploDe(geracaoQuadros()); while (!cabeNoMonitor(m)) --m; return m; }
bool geracaoAtiva() { const int g = geracaoQuadros(); return g > 0 && geracaoTemporalV80zl().load(std::memory_order_relaxed) && ((geradoresV80zl().load(std::memory_order_relaxed) >> g) & 1u); }
// V80zl: com a geracao e o VSync num monitor de ~60 Hz o jogo faz 30 quadros (o ritmo original) e os outros 30 sao gerados: 60 de verdade ja enchem a tela
bool logica60() { if (vsync() && geracaoAtiva()) { const int hz = hzMonitor(); if (hz > 0 && hz < 100) return false; } return est().logica60.load(std::memory_order_relaxed); }
// V80rl: 16:9 escolhido, ou automatico com a janela larga (>= 1,55; 16:10 = 1,6 conta como larga)
// V80rm: Hor+ de PC. A = largura/altura da imagem do jogo (4:3 = a original do PS2).
float proporcaoAtual() {
    static const float kProporcoes[] = {0.0f, 4.0f / 3.0f, 16.0f / 9.0f, 16.0f / 10.0f, 21.0f / 9.0f, 32.0f / 9.0f};
    Estado &e = est(); const int p = e.proporcao.load(std::memory_order_relaxed);
    const float a = p > 0 && p < int(sizeof kProporcoes / sizeof *kProporcoes) ? kProporcoes[p] : e.janela.load(std::memory_order_relaxed);
    return std::min(std::max(a, 4.0f / 3.0f), 32.0f / 9.0f); // mais estreita que 4:3 (celular em pe): 4:3 com faixas
}
bool telaCheia() {
    // PX21 V80sv: com PX21_TELA_CHEIA_TRAVADA=1 (testes automaticos) a janela nunca vai para tela cheia, venha de onde vier o pedido
    static const bool travada = [] { const char *t = PX21_CHAVE("PX21_TELA_CHEIA_TRAVADA"); return t && t[0] == '1'; }();
    return !travada && est().telaCheia.load(std::memory_order_relaxed);
}
static std::atomic<uint32_t> &escalasExtrasV80zk() { static std::atomic<uint32_t> b{0}; return b; }
void informarEscalas(uint32_t bits) { escalasExtrasV80zk().store(bits, std::memory_order_relaxed); } // V80zk: FSR 4, DLSS e XeSS que a placa roda
int escalaImagem() { return est().escalaImagem.load(std::memory_order_relaxed); }
// PX21 V80xj (usuario 19/12/2026: "se um PC nao tem suporte nao tem por que rodar"): a imagem do jogo e desenhada no tamanho exato em que
// aparece. So existem resolucoes que o monitor mostra; nada de desenhar maior e encolher, nem multiplo de 640x448 esticado.
static std::atomic<float> &monitorAltura() { static std::atomic<float> h{0.0f}; return h; }
static float alturaDoIni(const std::string &v) { return v == "tela" ? 100000.0f : std::strtof(v.c_str(), nullptr); } // "original" = 0
void tamanhoImagem(float W, float H, float w, float h, uint32_t &ow, uint32_t &oh) {
    const float A = proporcaoImagem(W, H), esc = std::min(W / w, H / h); float dw = w * esc, dh = h * esc;
    if (A > 4.0f / 3.0f + 0.01f) { dh = std::min(H, W / A); dw = dh * A; } // o jogo ja desenhou a visao larga no quadro
    if (W - dw < 2.0f) dw = W; if (H - dh < 2.0f) dh = H; // 1366x768 nao e 16:9 exato: sem coluna preta
    ow = uint32_t(std::lround(dw)); oh = uint32_t(std::lround(dh));
}
void escalaDaTela(float W, float H, float &ex, float &ey) {
    const float p = est().resolucao.load(std::memory_order_relaxed);
    if (!(p >= 448.0f)) { ex = ey = 1.0f; return; } // original
    uint32_t ow = 0, oh = 0; tamanhoImagem(W, H, 640.0f, 447.0f, ow, oh);
    const float f = p >= float(oh) ? 1.0f : p / float(oh); // V80xt: a escolhida vale mesmo perto da tela (720 em 768: antes virava a da tela e sumia da lista)
    ex = float(ow) * f / 640.0f; ey = float(oh) * f / 447.0f;
}
// o monitor foi reconhecido: saem as resolucoes que ele nao mostra e entra a dele
static void resolucoesDoMonitor(int larg, int alt) {
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    if (larg <= 0 || alt < 448 || e.opcoes.size() < 10u || monitorAltura().load() == float(alt)) return;
    monitorAltura().store(float(alt)); static std::string nome; nome = std::to_string(alt) + "p"; (void)larg; // V80xt: no mesmo formato das outras (768p)
    Opcao &o = e.opcoes[9]; static const Opcao cheia = o; // V80yv: sempre da lista cheia (ir para um monitor maior traz de volta 900p/1080p)
    const std::string atual = resolucaoPedidaV80yv().empty() ? std::string(o.ini[size_t(e.escolha[9])]) : resolucaoPedidaV80yv(); std::vector<const char *> nv, iv;
    for (size_t i = 0; i < cheia.ini.size(); ++i) if (std::strcmp(cheia.ini[i], "tela") != 0 && alturaDoIni(cheia.ini[i]) < float(alt)) { nv.push_back(cheia.valores[i]); iv.push_back(cheia.ini[i]); }
    nv.push_back(nome.c_str()); iv.push_back("tela"); o.valores = nv; o.ini = iv; e.escolha[9] = int(iv.size()) - 1;
    for (size_t i = 0; i < iv.size(); ++i) if (atual == iv[i]) e.escolha[9] = int(i);
    if (e.inicial.size() > 9u) e.inicial[9] = e.escolha[9]; // (o px21.ini so muda se o jogador mudar a opcao)
    e.resolucao.store(alturaDoIni(iv[size_t(e.escolha[9])]));
}
// PX21 V80zzu (usuario 26/12/2026: "Resolution = 720" e o jogo abria numa janela de 640x448, com a imagem em 640x360): a janela nasce do tamanho da
// resolucao e da proporcao escolhidas, sem passar do espaco livre do monitor. "Original" desenha em 448 linhas, mas a janela nasce em 720 (a imagem e ampliada).
void tamanhoDaJanela(int livreL, int livreA, float monitor, int &w, int &h) {
    if (livreL < 640 || livreA < 448) return; // sem medida confiavel: fica o tamanho antigo
    const float A = est().proporcao.load(std::memory_order_relaxed) > 0 ? proporcaoAtual() : std::min(std::max(monitor, 4.0f / 3.0f), 32.0f / 9.0f); // "Auto" = a do monitor
    float alt = est().resolucao.load(std::memory_order_relaxed); if (!(alt >= 480.0f)) alt = 720.0f;
    alt = std::min(alt, std::min(float(livreA), float(livreL) / A));
    w = int(std::lround(alt * A)); h = int(std::lround(alt));
}
bool imagemLarga() { return proporcaoAtual() > 4.0f / 3.0f + 0.01f; }
float fatorHud() { return (4.0f / 3.0f) / proporcaoAtual(); }        // no lugar do 0,75 fixo do modo 16:9 do jogo
float fatorHudInverso() { return proporcaoAtual() * 0.75f; }         // no lugar do 4/3 fixo (camera e paineis)
float proporcaoImagem(float largura, float altura) {
    if (largura > 0.0f && altura > 0.0f) est().janela.store(largura / altura, std::memory_order_relaxed);
    return proporcaoAtual();
}
// V80ry: frequencia do monitor (px21_janela, SDL_GetDesktopDisplayMode): com VSync, o limite acima dela vira ela (px21_ritmo_quadros.h)
static std::atomic<int> &hzMonitorV80ry() { static std::atomic<int> h{0}; return h; }
void informarHzMonitor(int hz) { hzMonitorV80ry().store(hz > 0 ? hz : 0, std::memory_order_relaxed); }
int hzMonitor() { return hzMonitorV80ry().load(std::memory_order_relaxed); }
// PX21 V80zzw (decisao do usuario 26/12/2026): primeira abertura. A resolucao comeca na do monitor; se a placa medida (ms por camada de 1024x1024 da prova
// do Gravador) nao segurar 30 quadros com folga, desce para a maior que segura e liga o FSR 1 (roda em toda placa e e o mais leve) ate o tamanho da tela.
void placaMedida(float msCamada) {
    static const float kJogo = 20.0f; // camadas da prova por megapixel do jogo no Low, no pior quadro da 24_01 (15,2 ms em 1220x686 na Radeon 610M)
    constexpr float kCabe = 26.0f;  // ms por quadro (de 33,3): folga para cenas piores
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    const float alt = monitorAltura().load(), A = std::max(e.monitor.load(), 4.0f / 3.0f); if (!(msCamada > 0.0f) || alt < 448.0f || e.opcoes.size() < 10u) return;
    const auto &ini = e.opcoes[9].ini; int fica = -1;
    const auto custo = [&](size_t i) { const float h = std::min(alturaDoIni(ini[i]), alt); return h * h * A / 1048576.0f * kJogo * msCamada; };
    for (size_t i = ini.size(); i-- > 0;) { if (alturaDoIni(ini[i]) < 480.0f) continue; fica = int(i); if (custo(i) <= kCabe) break; } // nenhuma cabe: a menor (480p)
    if (fica < 0) return;
    const bool menor = alturaDoIni(ini[size_t(fica)]) < alt;
    std::fprintf(stderr, "[PX21-PLACA-V80zzw] %.3f ms por camada, monitor %.0f linhas: resolucao = %s (%.1f ms previstos), escala = %s\n", msCamada, alt, ini[size_t(fica)], custo(size_t(fica)), menor ? "fsr1" : "desligada");
    if (static const char *so = PX21_CHAVE("PX21_PRIMEIRA_VEZ"); !so || so[0] != '1') return; // so medida
    e.escolha[9] = fica; e.resolucao.store(alturaDoIni(ini[size_t(fica)])); resolucaoPedidaV80yv() = ini[size_t(fica)];
    e.escolha[6] = menor ? 1 : 0; e.escalaImagem.store(e.escolha[6]); salvar(e);
}
void informarMonitor(float largura, float altura) { if (largura > 0.0f && altura > 0.0f) { est().monitor.store(largura / altura, std::memory_order_relaxed); resolucoesDoMonitor(int(largura), int(altura)); } } // V80xj

// V80yv: monitores conectados (a janela informa ao abrir e quando um liga/desliga); o pedido que nao existe mais vira o principal
void informarMonitores(int n, const char *const *nomes) {
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    if (n <= 0 || e.opcoes.size() < 17u) return;
    static std::vector<std::string> nn, ii; nn.clear(); ii.clear();
    for (int i = 0; i < n; ++i) { nn.push_back(nomes[i] ? nomes[i] : "?"); ii.push_back(std::to_string(i)); }
    Opcao &o = e.opcoes[16]; o.valores.clear(); o.ini.clear();
    for (size_t i = 0; i < nn.size(); ++i) { o.valores.push_back(nn[i].c_str()); o.ini.push_back(ii[i].c_str()); }
    int m = monitorPedidoV80yv().load(); if (m < 0 || m >= n) { m = 0; monitorPedidoV80yv().store(0); }
    e.escolha[16] = m; if (e.inicial.size() > 16u) e.inicial[16] = m;
}
int monitorPedido() { return monitorPedidoV80yv().load(std::memory_order_relaxed); }
void monitorAtual(int i) { // V80yv: a janela foi arrastada para outro monitor: a opcao acompanha (e vai para o ini ao salvar)
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    if (e.opcoes.size() < 17u || i < 0 || i >= int(e.opcoes[16].ini.size())) return;
    e.escolha[16] = i; monitorPedidoV80yv().store(i);
}
int quantas() { return int(est().opcoes.size()); }
const char *nome(int o) { return o >= 0 && o < quantas() ? est().opcoes[size_t(o)].nome : ""; }
const char *valor(int o) {
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    return o >= 0 && o < quantas() ? e.opcoes[size_t(o)].valores[size_t(e.escolha[size_t(o)])] : "";
}
bool reinicia(int o) { return o >= 0 && o < quantas() && est().opcoes[size_t(o)].reinicia; }
bool faltaReiniciar() { // V82a: hoje so o renderizador
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx); const Opcao &o = e.opcoes[0];
    return !o.ini.empty() && !px21apis::emUso(o.ini[size_t(e.escolha[0])]);
}
bool fixa(int o) { return o >= 0 && o < quantas() && est().opcoes[size_t(o)].valores.size() < 2u; } // V80rf: so um valor nesta plataforma
void mudar(int o, int passo) {
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    if (o < 0 || o >= quantas()) return;
    const int k = int(e.opcoes[size_t(o)].valores.size());
    int &v = e.escolha[size_t(o)];
    v = ((v + passo) % k + k) % k;
    if (o == 3) { // V80rm: proporcoes mais largas que o monitor (com folga) nao aparecem: pula para a proxima
        static const float larg[] = {0.0f, 4.0f / 3.0f, 16.0f / 9.0f, 16.0f / 10.0f, 21.0f / 9.0f, 32.0f / 9.0f};
        const float mon = e.monitor.load(std::memory_order_relaxed);
        for (int t = 0; t < k && mon > 0.0f && larg[v] > mon * 1.02f; ++t) v = ((v + (passo < 0 ? -1 : 1)) % k + k) % k;
    }
    // V80so: com o VSync ligado e a frequencia do monitor conhecida, limites acima dela nao aparecem (pula para o proximo)
    const int hzV80so = hzMonitor();
    // PX21 V80sp (usuario 06/12/2026): com o VSync ligado "Sem limite" tambem some (o VSync ja limita na frequencia do monitor)
    auto acimaDoMonitor = [&](int i) { const int l = std::atoi(e.opcoes[2].ini[size_t(i)]); return e.vsync.load() && hzV80so > 0 && (l == 0 || float(l) > float(hzV80so) * 1.02f + 0.5f); }; // folga: monitor de 59,94/143,9 Hz pode ser informado como 59/143
    if (o == 6) { const int k6 = int(e.opcoes[6].ini.size()); for (int t = 0; t < k6 && v >= 2 && !((escalasExtrasV80zk().load() >> v) & 1u); ++t) v = ((v + (passo < 0 ? -1 : 1)) % k6 + k6) % k6; } // V80zk: so o que a placa roda
    if (o == 2) { const int k2 = int(e.opcoes[2].ini.size()); for (int t = 0; t < k2 && acimaDoMonitor(v); ++t) v = ((v + (passo < 0 ? -1 : 1)) % k2 + k2) % k2; }
    if (o == 2) e.limite.store(std::atoi(e.opcoes[2].ini[size_t(v)])); // limite de quadros: vale na hora
    if (o == 1) e.vsync.store(v == 0);                                    // V80rk: VSync vale na hora (o renderizador confere a cada apresentacao)
    if (o == 1 && acimaDoMonitor(e.escolha[2])) { // V80so: VSync ligado com um limite acima do monitor: vai para o maior que o monitor aceita
        int &l = e.escolha[2]; if (l == 0) l = int(e.opcoes[2].ini.size()) - 1; // V80sp: "Sem limite" vira o maior aceito pelo monitor
        while (l > 1 && acimaDoMonitor(l)) --l;
        e.limite.store(std::atoi(e.opcoes[2].ini[size_t(l)]));
    }
    if (o == 4) e.logica60.store(v == 1);                                 // V80rk: logica a 60 vale na hora (rotina 0x173B00 confere a cada passo)
    // PX21 V80sv (pedido do usuario 07/12/2026: testes automaticos nao podem abrir em tela cheia enquanto ele trabalha): com
    // PX21_TELA_CHEIA_TRAVADA=1 (o repetir.sh liga) a opcao "Fullscreen" do menu nao tem efeito: a gravacao que passa pelo menu
    // Options nao troca a janela; a janela fica no modo de PX21_TELA_CHEIA (0 nos testes).
    static const bool travada = [] { const char *t = PX21_CHAVE("PX21_TELA_CHEIA_TRAVADA"); return t && t[0] == '1'; }();
    if (o == 5 && travada) { v = e.telaCheia.load() ? 1 : 0; e.escolha[5] = v; return; }
    if (o == 5) e.telaCheia.store(v == 1);                                // V80rn: a janela troca de modo no proximo evento
    if (o == 3) e.proporcao.store(v);                                     // V80rm: proporcao vale na hora (camera, HUD e imagem)
    if (o == 19) { const int k9 = int(e.opcoes[19].ini.size()); for (int t = 0; t < k9 && v > 0 && (!((geradoresV80zl().load() >> v) & 1u) || !cabeNoMonitor(multiploDe(v))); ++t) v = ((v + (passo < 0 ? -1 : 1)) % k9 + k9) % k9; // V80zl: so o que a placa roda
        geracaoV80zl().store(v); if (v > 0 && e.escolha[6] < 2) { const int a = v >= 9 ? 6 /* V80zp: MetalFX */ : v >= 6 ? 5 : 2; /* V80zn: XeSS (Direct3D 12) usa o ampliador dele */ e.escolha[6] = a; e.escalaImagem.store(a); } }
    if (o == 6 && v < 2) { e.escolha[19] = 0; geracaoV80zl().store(0); }   // V80zl: sem ampliacao temporal nao ha movimento para gerar
    if (o == 6) e.escalaImagem.store(v);                                  // V80ro: o Gravador confere a cada apresentacao
    if (o == 8) e.texturas.store(e.opcoes[8].ini[size_t(v)]);              // V80xb
    if (o == 9) e.resolucao.store(alturaDoIni(e.opcoes[9].ini[size_t(v)])); // V80xb ("original" = 0)
    if (o == 9) resolucaoPedidaV80yv() = e.opcoes[9].ini[size_t(v)]; // V80yv: a escolha do jogador (vale em qualquer monitor que a tenha)
    if (o == 16) monitorPedidoV80yv().store(v); // V80yv: a janela vai para ele no proximo evento
    if (o == 10) e.anis.store(v); // V80xk4
    if (o == 18) vozesV80zg().store(v); // V80zg
    if (o == 17) idiomaV80zd().store(v); // V80zd: o jogo troca no proximo quadro
    if (o == 11) e.suave.store(v == 1); // V80xl
    if (o == 12) e.celP.store(v); if (o == 13) e.celC.store(v); if (o == 14) e.celO.store(v); if (o == 15) e.celE.store(v); // V80xw
    if (o == 7) e.distancia.store(std::strtof(e.opcoes[7].ini[size_t(v)], nullptr)); // V80wf: a camera recebe no proximo quadro
}
const char *texturasEscolhidas() { return est().texturas.load(std::memory_order_relaxed); } // V80xb
bool antialiasing() { return est().suave.load(std::memory_order_relaxed); } // V80xl
static int forcaCel(int nivel) { static const int f[] = {0, 40, 70, 100}; return f[nivel & 3]; }
int celContorno();
int cel() {
    Estado &e = est();
    const int p = forcaCel(e.celP.load(std::memory_order_relaxed)), c = forcaCel(e.celC.load(std::memory_order_relaxed)), f = forcaCel(e.celE.load(std::memory_order_relaxed));
    return p || c || f || celContorno() > 0 ? p | (c << 7) | (f << 14) | (1 << 21) : 0; // V80xw: so o contorno ligado tambem precisa das marcas
}
// V80xw (20/12/2026): o CONTORNO DO CENARIO ficou fora do jogo. Depois de 15 correcoes (frestas, recortes, agua, quinas) o ceu da represa
// ainda ganhava as emendas da cupula (modelo comum, sem nada que o separe). Os personagens ja tem o traco do proprio jogo. O codigo fica
// para estudo: so liga com PX21_CEL_CONTORNO_ESTUDO=1 (e ai valem o menu/PX21_CEL_TESTE); sem a marca na profundidade (que custava o
// descarte antecipado), entao sem as correcoes das marcas.
int celContorno() {
    return 0;
    return forcaCel(est().celO.load(std::memory_order_relaxed));
}
int anisotropia() { return est().anis.load(std::memory_order_relaxed); } // V80xk4
float distanciaDesenho() { return est().distancia.load(std::memory_order_relaxed); } // V80wf
bool salvarOpcoes() { Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx); return salvar(e); }

// V80ri: textos para o MENU DO JOGO (em ingles, como o resto do menu; a fonte do jogo nao tem acentos)
const char *nomeJogo(int o) {
    static const char *n[] = {"Renderer", "VSync", "Frame Limit", "Aspect Ratio", "60 FPS Logic", "Fullscreen", "Upscaling", "Draw Distance", "Textures", "Resolution", "Anisotropic", "Anti-Aliasing", "Cel Characters", "Cel Scenery", "Cel Outlines", "Cel Effects", "Monitor", "Language", "Voices", "Frame Generation"}; // V80yv // V80wf, V80wh, V80wj
    return o >= 0 && o < quantas() && o < int(sizeof n / sizeof *n) ? n[o] : "";
}
const char *valorJogo(int o) {
    Estado &e = est(); std::lock_guard<std::mutex> lk(e.mx);
    if (o < 0 || o >= quantas()) return "";
    const std::string ini = e.opcoes[size_t(o)].ini[size_t(e.escolha[size_t(o)])];
    if (o == 0) {
        static const std::pair<const char *, const char *> api[] = {{"automatico", "Auto"}, {"vulkan", "Vulkan"}, {"opengl", "OpenGL 4.3"},
            {"opengl_compativel", "OpenGL 3.3"}, {"opengl_es", "OpenGL ES 3.2"}, {"d3d11", "Direct3D 11"}, {"d3d12", "Direct3D 12"}, {"metal", "Metal"}};
        for (const auto &p : api) if (ini == p.first) return p.second;
        return "";
    }
    if (o == 2) {
        // PX21 V80sp: VSync ligado vindo do px21.ini com "Sem limite" ou limite acima do monitor: mostra (e usa) o maior aceito
        const int hz = hzMonitor();
        auto acima = [&](int i) { const int l = std::atoi(e.opcoes[2].ini[size_t(i)]); return l == 0 || float(l) > float(hz) * 1.02f + 0.5f; };
        if (e.vsync.load() && hz > 0 && acima(e.escolha[2])) {
            int l = int(e.opcoes[2].ini.size()) - 1; while (l > 1 && acima(l)) --l;
            e.escolha[2] = l; e.limite.store(std::atoi(e.opcoes[2].ini[size_t(l)]));
        }
        const char *v = e.opcoes[2].ini[size_t(e.escolha[2])];
        if (std::strcmp(v, "0") == 0) return "Unlimited"; return v;
    }
    if (o == 3) { // V80rm
        static const std::pair<const char *, const char *> pr[] = {{"auto", "Auto"}, {"4_3", "4:3"}, {"16_9", "16:9"}, {"16_10", "16:10"}, {"21_9", "21:9"}, {"32_9", "32:9"}};
        for (const auto &x : pr) if (ini == x.first) return x.second;
        return "4:3";
    }
    if (o == 9) { static const std::pair<const char *, const char *> rs[] = {{"480", "480p"}, {"576", "576p"}, {"720", "720p"}, {"900", "900p"}, {"1080", "1080p"}, {"1440", "1440p"}, {"2160", "4K"}}; // V80wj
                  for (const auto &x : rs) if (ini == x.first) return x.second; return ini == "tela" ? (monitorAltura().load() > 0.0f ? e.opcoes[9].valores[size_t(e.escolha[9])] : "Native") : "Original"; } // V80xj
    if (o >= 12 && o <= 15) { static const char *const f[] = {"Off", "Low", "Medium", "High"}; return f[e.escolha[size_t(o)] & 3]; } // V80xw
    if (o == 10) return e.escolha[10] ? e.opcoes[10].valores[size_t(e.escolha[10])] : "Off"; // V80xk4
    if (o == 8) return e.opcoes[8].valores[size_t(e.escolha[8])]; // V80wh: nome da subpasta
    if (o == 6) return ini == "fsr1" ? "FSR 1" : ini == "fsr31" ? "FSR 3.1" : ini == "fsr4" ? "FSR 4" : ini == "dlss" ? "DLSS" : ini == "xess" ? "XeSS" : ini == "metalfx" ? "MetalFX" : "Off"; // V80ro, V80zj, V80zk
    if (o == 19) { return e.escolha[19] ? e.opcoes[19].valores[size_t(e.escolha[19])] : "Off"; } // V80zl
    if (o == 18) return e.opcoes[18].valores[size_t(e.escolha[18])]; // V80zg
    if (o == 17) return e.opcoes[17].valores[size_t(e.escolha[17])]; // V80zd
    if (o == 16) return e.opcoes[16].valores[size_t(e.escolha[16])]; // V80yv
    if (o == 7) { static const std::pair<const char *, const char *> dd[] = {{"1", "Original"}, {"1.5", "1.5x"}, {"2", "2x"}, {"3", "3x"}}; // V80wf
                  for (const auto &x : dd) if (ini == x.first) return x.second; return "Original"; }
    return ini == "sim" ? "On" : "Off";
}

} // namespace px21menu
