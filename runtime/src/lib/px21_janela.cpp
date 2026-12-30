// PX21 V80ps (etapa 9c) / V80qk (9b, limpeza): CAMADA DA JANELA, so SDL2. A janela e criada para a API escolhida (Vulkan:
// SDL_WINDOW_VULKAN; OpenGL: SDL_WINDOW_OPENGL, o contexto e do backend da px21rhi); a imagem vai do renderizador direto para a tela
// pela px21rhi. Aqui ficam: eventos (fechar), teclado e controles num RETRATO atomico (a thread do jogo, que le o controle do PS2,
// nunca chama o SDL) e o tamanho da area de desenho. Codigos de tecla/botao/eixo: os do raylib (os mesmos de Pad.cpp/ps2_pad.cpp),
// traduzidos aqui. Saiu (V80qk): o modo raylib e o desenho da imagem pela janela (a ponte do OpenGL antigo).
// Portavel: SDL2 (Linux, Windows, macOS, Android).
#include "runtime/reescrita/px21_icone_janela.h" // V81v
#include <iterator>
#include <vector>
#include "runtime/reescrita/px21_chaves.h" // V81v
#if defined(__APPLE__)
#include <TargetConditionals.h> // V80xu
#endif
#include "runtime/reescrita/px21_ponteiro.h" // V80zzg
#include "runtime/reescrita/px21_idioma.h" // PX21 V80ze
#include "runtime/reescrita/px21_janela.h"
#include "runtime/reescrita/px21_menu.h" // V80rm
#include "runtime/reescrita/px21_pastas.h" // V80xv
#include "runtime/reescrita/px21_teste_vibracao.h" // V80xv
#include <algorithm>
#include <array>
#include <atomic>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <fstream>
#include <string>
#include <SDL.h>
#include <SDL_vulkan.h>
namespace px21menu { void tamanhoDaJanela(int livreL, int livreA, float monitor, int &w, int &h); } // V80zzu (px21_menu.cpp)
static void px21ComposicaoV80zv(SDL_Window *janela, bool telaCheia); // V80zv: no fim do arquivo (os cabecalhos do X11 definem nomes demais)
#if defined(__APPLE__)
#include <SDL_metal.h> // V80zs
#endif

namespace px21janela {

// ------------------------------------------------------------------ retrato da entrada (escrito pela thread da janela)
namespace {
constexpr int kTeclas = 512, kControles = 4, kBotoes = 18, kEixos = 6;
struct Retrato {
    std::array<std::atomic<uint8_t>, kTeclas> tecla{};
    std::array<std::atomic<uint8_t>, kTeclas> apertada{};
    std::array<std::atomic<uint8_t>, kControles> ligado{};
    std::array<std::array<std::atomic<uint8_t>, kBotoes>, kControles> botao{};
    std::array<std::array<std::atomic<float>, kEixos>, kControles> eixo{};
    std::array<std::atomic<uint8_t>, SDL_NUM_SCANCODES> sc{}; std::array<std::atomic<uint32_t>, kControles> nativos{}; // V80wv: teclas e botoes do SDL
    std::atomic<uint8_t> marca{0}, teclado{1}, marca2{0}; // V80xa
    std::atomic<uint8_t> algum{0}, mexendo{0}; // V80xh: ha controle ligado; botao ou direcional em uso agora (escritos pela thread do controle)
    std::array<std::atomic<uint32_t>, kControles> motor{}, motorMs{}; // V80wv: bit 16 leve, 0..7 forte; hora do pedido (SDL_GetTicks)
};
Retrato &ret() { static Retrato r; return r; }
} // namespace

bool modoVulkan() {
    const char *a = PX21_CHAVE("PX21_GFX_API"); return a && (std::strcmp(a, "vulkan") == 0 || std::strcmp(a, "Vulkan") == 0); // V80ui: sem guardar (a API pode ser trocada se falhar)
}

namespace {
struct Sdl {
    SDL_Window *janela = nullptr; void *vistaMetal = nullptr; // V80zs: so no Mac/iPhone
    bool fechar = false;
    std::array<SDL_GameController *, kControles> controles{};
    std::array<uint8_t, kTeclas> anterior{};
    std::array<Marca, kControles> marcas{}; std::array<SDL_JoystickID, kControles> dono{{-1, -1, -1, -1}}; int emUso = -1; // V80xa
};
Sdl &sdl() { static Sdl s; return s; }

// PX21 V80xa: endereco do controle (so para comparar o comeco dele com fabricantes conhecidos; nao e guardado nem escrito no log)
std::string enderecoV80xa(SDL_GameController *c) {
    std::string s; if (const char *n = SDL_GameControllerGetSerial(c)) s = n;
#if defined(__linux__)
    if (const char *p = s.empty() ? SDL_GameControllerPath(c) : nullptr) if (const char *b = std::strrchr(p, '/')) { std::ifstream f(std::string("/sys/class/input") + b + "/device/uniq"); std::getline(f, s); }
#endif
    std::string r; for (char ch : s) if (std::isxdigit(static_cast<unsigned char>(ch))) r += char(std::tolower(static_cast<unsigned char>(ch)));
    return r;
}
// V80xa: o EasySMX, no modo Switch, se apresenta igual a um Pro Controller da Nintendo (057E:2009, mesmo nome); ai so o comeco do
// endereco Bluetooth separa os dois. Se nao bater, fica Nintendo, que tem os mesmos botoes nos mesmos lugares. No modo Xbox ele se
// apresenta como um controle de Xbox e e tratado como tal.
Marca reconhecer(SDL_GameController *c) {
    std::string n; if (const char *p = SDL_GameControllerName(c)) n = p; for (char &ch : n) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    const uint16_t vid = SDL_GameControllerGetVendor(c);
    if (n.find("easysmx") != std::string::npos) return Marca::EasySMX;
    // V80zu: Ultimate 2C (301B Bluetooth, 310A cabo; conferidos com o aparelho): A embaixo, como no Xbox. O Ultimate (3106; Bluetooth 057E:2009) tem B embaixo
    if (vid == 0x2DC8u && (SDL_GameControllerGetProduct(c) == 0x301Bu || SDL_GameControllerGetProduct(c) == 0x310Au || n.find("ultimate 2c") != std::string::npos)) return Marca::OitoBitDo2C;
    // V80zz: com o firmware que traz a vibracao no Bluetooth, o 2C se apresenta como controle de Xbox (045E:0B13); o endereco continua sendo o da 8BitDo
    if (vid == 0x045Eu && SDL_GameControllerGetProduct(c) == 0x0B13u && enderecoV80xa(c).rfind("e417d8", 0) == 0) return Marca::OitoBitDo2C;
    if (vid == 0x2DC8u || n.find("8bitdo") != std::string::npos || enderecoV80xa(c).rfind("e417d8", 0) == 0) return Marca::OitoBitDo; // V80xv: no modo Switch ele se apresenta como Nintendo; o endereco Bluetooth e do fabricante
    switch (SDL_GameControllerGetType(c)) {
    case SDL_CONTROLLER_TYPE_PS4: return Marca::PS4;
    case SDL_CONTROLLER_TYPE_PS5: return Marca::PS5;
    case SDL_CONTROLLER_TYPE_XBOX360: return Marca::Xbox360;
    case SDL_CONTROLLER_TYPE_XBOXONE: return Marca::Xbox;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return enderecoV80xa(c).rfind("a05a5d", 0) == 0 ? Marca::EasySMX : Marca::Nintendo;
    default: return Marca::Generico; // PS3 e os que nao estao na lista: os botoes de PS2
    }
}

std::string codigoDoControle(SDL_GameController *c) { return px21testevib::codigo(enderecoV80xa(c), SDL_GameControllerGetVendor(c), SDL_GameControllerGetProduct(c)); } // V80xv

// codigos do raylib (GLFW) -> scancode do SDL
int scancode(int k) {
    if (k >= 65 && k <= 90) return SDL_SCANCODE_A + (k - 65);                 // A..Z
    if (k >= 49 && k <= 57) return SDL_SCANCODE_1 + (k - 49);                 // 1..9
    if (k == 48) return SDL_SCANCODE_0;
    if (k >= 290 && k <= 301) return SDL_SCANCODE_F1 + (k - 290);             // F1..F12
    if (k >= 320 && k <= 329) return k == 320 ? SDL_SCANCODE_KP_0 : SDL_SCANCODE_KP_1 + (k - 321); // teclado numerico
    switch (k) {
    case 32: return SDL_SCANCODE_SPACE;   case 39: return SDL_SCANCODE_APOSTROPHE; case 44: return SDL_SCANCODE_COMMA;
    case 45: return SDL_SCANCODE_MINUS;   case 46: return SDL_SCANCODE_PERIOD;     case 47: return SDL_SCANCODE_SLASH;
    case 59: return SDL_SCANCODE_SEMICOLON; case 61: return SDL_SCANCODE_EQUALS;   case 91: return SDL_SCANCODE_LEFTBRACKET;
    case 92: return SDL_SCANCODE_BACKSLASH; case 93: return SDL_SCANCODE_RIGHTBRACKET; case 96: return SDL_SCANCODE_GRAVE;
    case 256: return SDL_SCANCODE_ESCAPE; case 257: return SDL_SCANCODE_RETURN;    case 258: return SDL_SCANCODE_TAB;
    case 259: return SDL_SCANCODE_BACKSPACE; case 260: return SDL_SCANCODE_INSERT; case 261: return SDL_SCANCODE_DELETE;
    case 262: return SDL_SCANCODE_RIGHT;  case 263: return SDL_SCANCODE_LEFT;      case 264: return SDL_SCANCODE_DOWN;
    case 265: return SDL_SCANCODE_UP;     case 266: return SDL_SCANCODE_PAGEUP;    case 267: return SDL_SCANCODE_PAGEDOWN;
    case 268: return SDL_SCANCODE_HOME;   case 269: return SDL_SCANCODE_END;       case 335: return SDL_SCANCODE_KP_ENTER;
    case 340: return SDL_SCANCODE_LSHIFT; case 341: return SDL_SCANCODE_LCTRL;     case 342: return SDL_SCANCODE_LALT;
    case 344: return SDL_SCANCODE_RSHIFT; case 345: return SDL_SCANCODE_RCTRL;     case 346: return SDL_SCANCODE_RALT;
    default: return -1;
    }
}
// botoes do raylib (GamepadButton) -> SDL_GameControllerButton (-1 = gatilho, lido como eixo)
int botaoSdl(int b) {
    switch (b) {
    case 1: return SDL_CONTROLLER_BUTTON_DPAD_UP;    case 2: return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    case 3: return SDL_CONTROLLER_BUTTON_DPAD_DOWN;  case 4: return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    case 5: return SDL_CONTROLLER_BUTTON_Y;          case 6: return SDL_CONTROLLER_BUTTON_B;
    case 7: return SDL_CONTROLLER_BUTTON_A;          case 8: return SDL_CONTROLLER_BUTTON_X;
    case 9: return SDL_CONTROLLER_BUTTON_LEFTSHOULDER; case 11: return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
    case 13: return SDL_CONTROLLER_BUTTON_BACK;      case 14: return SDL_CONTROLLER_BUTTON_GUIDE;
    case 15: return SDL_CONTROLLER_BUTTON_START;     case 16: return SDL_CONTROLLER_BUTTON_LEFTSTICK;
    case 17: return SDL_CONTROLLER_BUTTON_RIGHTSTICK;
    default: return -1;                              // 10 = L2, 12 = R2 (gatilhos)
    }
}

// V80rn: "Fullscreen" do menu (tela cheia sem borda, na resolucao do monitor: troca rapida, sem mudar o modo de video). Na thread da
// janela (aqui, a cada leitura de eventos); a superficie nova chega ao renderizador pelo redimensionamento (swapchain recriada).
// PX21 V80yv: monitores conectados para a opcao "Monitor" (nome curto e so ASCII: a fonte do jogo nao tem acento)
void listarMonitores() {
    const int n = std::min(SDL_GetNumVideoDisplays(), 8); if (n <= 0) return;
    static std::array<std::string, 8> nomes; std::array<const char *, 8> p{};
    for (int i = 0; i < n; ++i) {
        std::string nm; const char *d = SDL_GetDisplayName(i);
        for (const char *c = d ? d : ""; *c && nm.size() < 10u; ++c) if ((unsigned char)*c >= 32u && (unsigned char)*c < 127u) nm += *c;
        while (!nm.empty() && nm.back() == ' ') nm.pop_back();
        SDL_DisplayMode dm{}; const bool ok = SDL_GetDesktopDisplayMode(i, &dm) == 0;
        nomes[size_t(i)] = std::to_string(i + 1) + (nm.empty() ? std::string() : ": " + nm) + (ok ? " " + std::to_string(dm.h) + "p " + std::to_string(dm.refresh_rate) + "Hz" : std::string());
        p[size_t(i)] = nomes[size_t(i)].c_str();
    }
    px21menu::informarMonitores(n, p.data());
}
// V80yv: proporcao, resolucoes e Hz passam a ser os do monitor 'tela'
void informarMonitorDe(int tela) {
    SDL_DisplayMode dm{};
    if (SDL_GetDesktopDisplayMode(tela, &dm) != 0) return;
    px21menu::informarMonitor(float(dm.w), float(dm.h)); px21menu::informarHzMonitor(dm.refresh_rate);
}
// V80yv: opcao do menu = vai para o monitor pedido; janela arrastada = vale o monitor do CENTRO dela (SDL_GetWindowDisplayIndex),
// trocado so depois de 300 ms nele (arrastar devagar na divisa nao fica trocando). Tela cheia: sai, muda de monitor e volta.
// V82e (usuario 29/12/2026: "ele nem muda de monitor quando seleciono o outro"): com a janela maximizada o sistema ignora o pedido de mover, e
// sair da tela cheia leva um tempo. Agora a mudanca e em passos: sai do modo, move ja com o tamanho certo para o monitor novo, volta ao modo e
// confere; se nao foi, tenta de novo (3 vezes) e, se o sistema nao deixar, a opcao volta a mostrar o monitor em que a janela esta.
struct Mudanca { int alvo = -1, passo = 0, vez = 0, w = 0, h = 0; bool cheia = false, inteira = false, solta = false; Uint32 quando = 0; };
bool mudarDeMonitor(SDL_Window *j, Mudanca &m) { // false = acabou
    if (int(SDL_GetTicks() - m.quando) < 0) return true;
    const auto depois = [&m](int passo, Uint32 ms) { m.passo = passo; m.quando = SDL_GetTicks() + ms; return true; };
    if (m.alvo >= SDL_GetNumVideoDisplays()) return false; // desligado no meio
    if (m.passo == 0) {
        if (m.cheia) SDL_SetWindowFullscreen(j, 0);
        if (m.inteira || m.vez > 0) SDL_RestoreWindow(j);
        return depois(1, m.cheia || m.inteira || m.vez > 0 ? 150u : 0u);
    }
    if (m.passo == 1) {
        informarMonitorDe(m.alvo); // primeiro as resolucoes do monitor novo: o tamanho da janela sai da escolhida
        SDL_Rect livre{}; SDL_DisplayMode dm{}; int w = 0, h = 0; const char *t = PX21_CHAVE("PX21_JANELA_TAMANHO");
        if (!(t && *t) && SDL_GetDisplayUsableBounds(m.alvo, &livre) == 0 && SDL_GetDesktopDisplayMode(m.alvo, &dm) == 0 && dm.h > 0) px21menu::tamanhoDaJanela(livre.w - 8, livre.h - 40, float(dm.w) / float(dm.h), w, h);
        if (w > 0 && h > 0) SDL_SetWindowSize(j, w, h);
        m.w = w; m.h = h;
        SDL_SetWindowPosition(j, int(SDL_WINDOWPOS_CENTERED_DISPLAY(m.alvo)), int(SDL_WINDOWPOS_CENTERED_DISPLAY(m.alvo)));
        return depois(2, 150u);
    }
    if (m.passo == 4) { SDL_RestoreWindow(j); return depois(1, 150u); }
    if (m.passo == 2) {
        // o KDE marca como "maximizada so na altura" a janela que enche a tela de cima a baixo, e ai nao aceita outro tamanho: maximizar e restaurar solta
        int w = 0, h = 0; SDL_GetWindowSize(j, &w, &h);
        if (!m.cheia && !m.inteira && !m.solta && m.h > 0 && (w != m.w || h != m.h)) { m.solta = true; SDL_MaximizeWindow(j); return depois(4, 150u); }
        if (SDL_GetWindowDisplayIndex(j) == m.alvo) {
            if (m.cheia) SDL_SetWindowFullscreen(j, SDL_WINDOW_FULLSCREEN_DESKTOP); else if (m.inteira) SDL_MaximizeWindow(j);
        }
        return depois(3, 350u);
    }
    const bool foi = SDL_GetWindowDisplayIndex(j) == m.alvo;
    if (!foi && ++m.vez < 3) return depois(0, 0u);
    if (!foi) { std::fprintf(stderr, "[PX21-JANELA-V82e] o sistema nao deixou a janela ir para o monitor %d\n", m.alvo + 1); if (m.cheia) SDL_SetWindowFullscreen(j, SDL_WINDOW_FULLSCREEN_DESKTOP); else if (m.inteira) SDL_MaximizeWindow(j); }
    return false;
}
void seguirMonitor(SDL_Window *j) {
    if (!j) return;
    static Mudanca mudanca; static bool conferida = false; static const Uint32 nasceu = SDL_GetTicks();
    static int aplicado = SDL_GetWindowDisplayIndex(j), pedidoVisto = px21menu::monitorPedido(), candidato = -1; static Uint32 desde = 0;
    const int pedido = px21menu::monitorPedido();
    if (pedido != pedidoVisto) {
        pedidoVisto = pedido;
        if (pedido >= 0 && pedido < SDL_GetNumVideoDisplays() && (pedido != aplicado || mudanca.alvo >= 0)) {
            const Uint32 modo = SDL_GetWindowFlags(j); const bool nova = mudanca.alvo < 0; // trocou de ideia no meio: vale o modo de antes
            const bool cheia = nova ? (modo & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP : mudanca.cheia, inteira = nova ? (modo & SDL_WINDOW_MAXIMIZED) != 0u : mudanca.inteira;
            mudanca = Mudanca{}; mudanca.alvo = pedido; mudanca.cheia = cheia; mudanca.inteira = inteira; mudanca.quando = SDL_GetTicks();
        }
    }
    if (!conferida && mudanca.alvo < 0 && !PX21_CHAVE("PX21_JANELA_TAMANHO")) { // V82e: ao abrir, uma vez: o sistema pode por a janela em outro monitor ou com outro tamanho
        if (SDL_GetTicks() - nasceu < 600u) return;
        conferida = true; const Uint32 modo = SDL_GetWindowFlags(j); const bool cheia = (modo & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP, inteira = (modo & SDL_WINDOW_MAXIMIZED) != 0u;
        const int quero = pedido >= 0 && pedido < SDL_GetNumVideoDisplays() ? pedido : 0; SDL_Rect livre{}; SDL_DisplayMode dm{}; int w = 0, h = 0, lw = 0, lh = 0; SDL_GetWindowSize(j, &w, &h);
        if (SDL_GetDisplayUsableBounds(quero, &livre) == 0 && SDL_GetDesktopDisplayMode(quero, &dm) == 0 && dm.h > 0) px21menu::tamanhoDaJanela(livre.w - 8, livre.h - 40, float(dm.w) / float(dm.h), lw, lh);
        const bool torta = !cheia && !inteira && lh > 0 && (h * 10 < lh * 9 || w * 10 < lw * 9); // mais de 10% menor do que o pedido
        if (SDL_GetWindowDisplayIndex(j) != quero || torta) { mudanca = Mudanca{}; mudanca.alvo = quero; mudanca.cheia = cheia; mudanca.inteira = inteira; mudanca.solta = !torta; mudanca.quando = SDL_GetTicks(); }
    }
    if (mudanca.alvo >= 0) {
        if (mudarDeMonitor(j, mudanca)) return;
        mudanca.alvo = -1; const int fica = SDL_GetWindowDisplayIndex(j); if (fica < 0) return;
        aplicado = fica; candidato = -1; informarMonitorDe(fica); px21menu::monitorAtual(fica); pedidoVisto = fica; return;
    }
    const int agora = SDL_GetWindowDisplayIndex(j);
    if (agora < 0 || agora == aplicado) { candidato = -1; return; }
    if (agora != candidato) { candidato = agora; desde = SDL_GetTicks(); return; }
    if (SDL_GetTicks() - desde < 300u) return;
    aplicado = agora; candidato = -1; informarMonitorDe(agora); px21menu::monitorAtual(agora); pedidoVisto = agora;
}

void aplicarTelaCheia(SDL_Window *j) {
    static int atual = px21menu::telaCheia() ? 1 : 0; // a janela ja nasce no modo do px21.ini (iniciar): so troca quando o menu muda
    const int quer = px21menu::telaCheia() ? 1 : 0;
    if (!j || quer == atual) return;
    if (SDL_SetWindowFullscreen(j, quer ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) == 0) { atual = quer; }
    else { std::fprintf(stderr, "[PX21-JANELA-V80rn] tela cheia: %s\n", SDL_GetError()); atual = quer; }
}

// PX21 V80zzg: mouse -> px21ponteiro (posicao, botoes, roda). A seta some sozinha depois de 2,5 s parada, menos com um menu aberto.
void mouseV80zzg(const SDL_Event *ev, SDL_Window *j) {
    auto &P = px21ponteiro::e(); static Uint32 mexeu = SDL_GetTicks(); static int mostrada = -1;
    if (!j || !px21ponteiro::ligado()) return;
    if (!ev) { // uma vez por volta da janela
        int w = 0, h = 0; SDL_GetWindowSize(j, &w, &h); P.larg.store(w, std::memory_order_relaxed); P.alt.store(h, std::memory_order_relaxed);
        const int quer = SDL_GetTicks() - mexeu < 2500u || px21ponteiro::menuNaTela() ? 1 : 0;
        if (quer != mostrada) { mostrada = quer; SDL_ShowCursor(quer ? SDL_ENABLE : SDL_DISABLE); }
        return;
    }
    if (ev->type != SDL_MOUSEMOTION && ev->type != SDL_MOUSEBUTTONDOWN && ev->type != SDL_MOUSEBUTTONUP && ev->type != SDL_MOUSEWHEEL && !(ev->type == SDL_WINDOWEVENT && ev->window.event == SDL_WINDOWEVENT_FOCUS_LOST)) return;
    const auto pos = [&](int x, int y) { const int w = P.larg.load(), h = P.alt.load(); if (w > 0 && h > 0) { P.nx.store(float(x) / float(w)); P.ny.store(float(y) / float(h)); } };
    if (ev->type == SDL_MOUSEMOTION) { if (ev->motion.xrel || ev->motion.yrel) { mexeu = SDL_GetTicks(); pos(ev->motion.x, ev->motion.y); P.moveu.fetch_add(1); } }
    else if (ev->type == SDL_MOUSEWHEEL) { mexeu = SDL_GetTicks(); P.moveu.fetch_add(1); P.roda.fetch_add(ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -ev->wheel.y : ev->wheel.y); }
    else if (ev->type == SDL_WINDOWEVENT) P.botoes.store(0); // saiu da janela com o botao apertado
    else {
        const uint32_t b = ev->button.button == SDL_BUTTON_LEFT ? 1u : ev->button.button == SDL_BUTTON_RIGHT ? 2u : 0u; if (!b) return;
        mexeu = SDL_GetTicks(); pos(ev->button.x, ev->button.y); P.moveu.fetch_add(1);
        if (ev->type == SDL_MOUSEBUTTONDOWN) { P.botoes.fetch_or(b); (b == 1u ? P.esquerdos : P.direitos).fetch_add(1); } else P.botoes.fetch_and(~b);
    }
}

void atualizarEntrada() {
    aplicarTelaCheia(sdl().janela);
    seguirMonitor(sdl().janela); // V80yv
    Sdl &s = sdl(); Retrato &r = ret();
    SDL_Event ev;
    mouseV80zzg(nullptr, s.janela); // V80zzg
    while (SDL_PollEvent(&ev)) {
        mouseV80zzg(&ev, s.janela); // V80zzg
        if (ev.type == SDL_QUIT) s.fechar = true;
        else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE) s.fechar = true;
        else if (ev.type == SDL_DISPLAYEVENT) listarMonitores(); // V80yv: monitor ligado/desligado
        // V80xh: ligar e desligar controles: atualizarControles(), na thread do controle
    }
    int n = 0; const uint8_t *k = SDL_GetKeyboardState(&n);
    for (int i = 0; i < SDL_NUM_SCANCODES; ++i) r.sc[size_t(i)].store(i < n ? k[i] : 0, std::memory_order_relaxed); // V80wv
    for (int code = 0; code < kTeclas; ++code) {
        const int sc = scancode(code);
        const uint8_t v = (sc >= 0 && sc < n && k[sc]) ? 1u : 0u;
        r.apertada[size_t(code)].store(uint8_t(v && !s.anterior[size_t(code)]), std::memory_order_relaxed);
        r.tecla[size_t(code)].store(v, std::memory_order_relaxed);
        s.anterior[size_t(code)] = v;
    }
    r.teclado.store(r.algum.load(std::memory_order_relaxed) == 0u ? 1u : 0u, std::memory_order_relaxed); // V80xt: icones de tecla so sem controle no slot 1
}

// PX21 V80xh (teste do usuario 19/12/2026: "quando vou ligar de novo da uma travada"; medido 2133 ms): ao ligar, o SDL conversa com o
// controle (varias perguntas com espera) antes de devolver, e isso era feito na thread da janela, que desenha o jogo. Agora tudo do
// controle (procurar, abrir, ler, vibrar, fechar) e so desta thread; o jogo le o retrato atomico. Os eventos do SDL na janela nao
// mexem mais nos controles (SDL_HINT_AUTO_UPDATE_JOYSTICKS = 0 em iniciar).
// PX21 V80zza (usuario 24/12/2026: "manter os dois conectados ao mesmo tempo"): ao por o cabo, o Bluetooth do mesmo controle demora a cair (16 s medidos) e ele
// contava como 1 e 2. Se o 1 e sem fio e ficou mudo desde que chegou o 2 (com fio, mesma familia), o primeiro botao no 2 faz dele o 1 e o antigo
// some (fantasma) ate cair. Se o antigo der sinal de vida eram dois controles: ele volta a ser o 1 e o outro o 2. Com o mesmo endereco nos dois
// (DualSense, por exemplo) e certeza: troca na hora.
std::atomic<bool> &mudou2V80zza() { static std::atomic<bool> v{false}; return v; }
bool ativoV80zza(SDL_GameController *c) {
    for (int a = 0; a < 4; ++a) if (std::abs(int(SDL_GameControllerGetAxis(c, SDL_GameControllerAxis(a)))) > 16000) return true;
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) if (SDL_GameControllerGetButton(c, SDL_GameControllerButton(b))) return true;
    return false;
}
SDL_JoystickID fantasmaV80zza(Sdl &s, SDL_JoystickID id2, Uint32 agora, Uint32 uso1, Uint32 chegou2) { // devolve o controle escondido (-1 = nenhum)
    static SDL_JoystickID fantasma = -1, desfeito = -1, vi1 = -1, vi2 = -1; static std::string e1, e2;
    SDL_GameController *c1 = s.controles[0], *c2 = s.controles[1];
    if (fantasma >= 0) {
        if (!c2 || id2 != fantasma) return fantasma = -1; // o Bluetooth caiu
        if (!c1 || (e1 != e2 && ativoV80zza(c2))) { // eram dois (ou o do cabo saiu): volta como era
            if (c1) desfeito = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c1));
            std::swap(s.controles[0], s.controles[1]); fantasma = -1; mudou2V80zza().store(false); std::fprintf(stderr, "[PX21-JANELA-V80zza] o controle antigo voltou a ser o 1\n");
        }
        return fantasma;
    }
    if (!c1 || !c2 || agora - chegou2 > 30000u || uso1 > chegou2) return -1;
    const SDL_JoystickID id1 = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c1));
    if (id2 == desfeito || s.dono[0] != id1 || s.dono[1] != id2 || s.marcas[0] != s.marcas[1] || s.marcas[0] == Marca::Generico) return -1;
    if (vi1 != id1 || vi2 != id2) { vi1 = id1; vi2 = id2; e1 = enderecoV80xa(c1); e2 = enderecoV80xa(c2); }
    const auto real = [](const std::string &e) { return e.size() == 12u && e.find_first_not_of('0') != std::string::npos; };
    if (!real(e1) || (e1 != e2 && (real(e2) || !ativoV80zza(c2)))) return -1;
    std::swap(s.controles[0], s.controles[1]); mudou2V80zza().store(true); std::fprintf(stderr, "[PX21-JANELA-V80zza] o mesmo controle foi para o cabo: continua sendo o 1\n");
    return fantasma = id1;
}
void atualizarControles() {
    Sdl &s = sdl(); Retrato &r = ret();
    SDL_GameControllerUpdate();
    for (auto &c : s.controles) if (c && !SDL_GameControllerGetAttached(c)) { SDL_GameControllerClose(c); c = nullptr; }
    // V80zu: o MESMO controle trocando de Bluetooth para cabo (ou receptor): por alguns segundos aparecem os dois, e o novo entrava como
    // controle 2. Se o 1 caiu, o 2 e da mesma familia, chegou ha menos de 30 s e o 1 ficou mudo desde entao, o 2 passa a ser o 1.
    static Uint32 usoV80zu = 0; static Uint32 chegou2V80zu = 0; static SDL_JoystickID id2V80zu = -1; static Marca marca1V80zu = Marca::Generico;
    { const Uint32 agora = SDL_GetTicks(); SDL_GameController *c2 = s.controles[1]; const SDL_JoystickID i2 = c2 ? SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c2)) : -1;
        if (i2 != id2V80zu) { id2V80zu = i2; chegou2V80zu = agora; }
        if (SDL_GameController *c1 = s.controles[0]) { if (s.dono[0] >= 0) marca1V80zu = s.marcas[0]; for (int a = 0; a < 4; ++a) if (std::abs(int(SDL_GameControllerGetAxis(c1, SDL_GameControllerAxis(a)))) > 16000) usoV80zu = agora; for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) if (SDL_GameControllerGetButton(c1, SDL_GameControllerButton(b))) usoV80zu = agora; }
        else if (c2 && marca1V80zu != Marca::Generico && s.dono[1] == i2 && s.marcas[1] == marca1V80zu && agora - chegou2V80zu < 30000u && usoV80zu <= chegou2V80zu) {
            s.controles[0] = c2; s.controles[1] = nullptr; id2V80zu = -1; std::fprintf(stderr, "[PX21-JANELA-V80zu] o mesmo controle trocou de conexao: continua sendo o 1\n"); mudou2V80zza().store(true); } }
    SDL_GameController *const c2V80zza = s.controles[1];
    const SDL_JoystickID escondido = fantasmaV80zza(s, c2V80zza ? SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c2V80zza)) : -1, SDL_GetTicks(), usoV80zu, chegou2V80zu); // V80zza
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (!SDL_IsGameController(i)) continue;
        const SDL_JoystickID novo = SDL_JoystickGetDeviceInstanceID(i); bool jaAberto = novo < 0; // V80sc: o mesmo controle nunca em duas portas
        for (auto &c : s.controles) if (c && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)) == novo) jaAberto = true;
        if (!jaAberto) for (auto &c : s.controles) if (!c) { c = SDL_GameControllerOpen(i); if (c) std::fprintf(stderr, "[PX21-JANELA-V80ps] controle: %s\n", SDL_GameControllerName(c)); break; }
    }
    bool algum = false, mexendo = false;
    for (int i = 0; i < kControles; ++i) {
        SDL_GameController *c = s.controles[size_t(i)];
        if (i == 1 && c && escondido >= 0 && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)) == escondido) c = nullptr; // V80zza
        r.ligado[size_t(i)].store(c ? 1u : 0u, std::memory_order_relaxed);
        if (!c) continue;
        for (int b = 0; b < kBotoes; ++b) {
            const int sb = botaoSdl(b);
            uint8_t v = 0;
            if (sb >= 0) v = SDL_GameControllerGetButton(c, SDL_GameControllerButton(sb)) ? 1u : 0u;
            else if (b == 10) v = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16384 ? 1u : 0u;
            else if (b == 12) v = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16384 ? 1u : 0u;
            r.botao[size_t(i)][size_t(b)].store(v, std::memory_order_relaxed);
        }
        { // V80wv: botoes do SDL num so valor + vibracao (a SDL so aceita daqui, a thread da janela)
            uint32_t v = 0; for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) if (SDL_GameControllerGetButton(c, SDL_GameControllerButton(b))) v |= 1u << b;
            if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16384) v |= 1u << 30;
            if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16384) v |= 1u << 31;
            r.nativos[size_t(i)].store(v, std::memory_order_relaxed);
            // V80xa: marca (uma vez por controle ligado) e quem foi usado por ultimo
            algum |= i == 0; const SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
            static std::array<int, kControles> vibra{}; bool medir = false; // V80xv: resultado do teste (px21testevib::Resultado)
            if (s.dono[size_t(i)] != id) { s.dono[size_t(i)] = id; s.marcas[size_t(i)] = reconhecer(c);
                // V80xv: so os do tipo Switch Pro; EasySMX ja conhecido, 8BitDo, PS4, PS5, Xbox e outros nunca (PX21_TESTE_VIBRACAO=1 forca, diagnostico)
                vibra[size_t(i)] = 0;
                if (s.marcas[size_t(i)] == Marca::Nintendo ) { vibra[size_t(i)] = px21testevib::ler(px21pastas::iniControles(), codigoDoControle(c)); medir = vibra[size_t(i)] == 0; }
                if (i == 0) { s.emUso = 0; r.teclado.store(0); } /* V80xr: os icones sao so do controle 1 */
                std::fprintf(stderr, "[PX21-CONTROLE-V80xa] controle %d: %s (%04x:%04x) -> icones %s | caminho %s\n", i + 1, SDL_GameControllerName(c), SDL_GameControllerGetVendor(c), SDL_GameControllerGetProduct(c), nomeMarca(s.marcas[size_t(i)]), SDL_GameControllerPath(c) ? SDL_GameControllerPath(c) : "-"); }
            bool mexeu = v != 0; for (int a = 0; a < 4 && !mexeu; ++a) mexeu = std::abs(int(SDL_GameControllerGetAxis(c, SDL_GameControllerAxis(a)))) > 16384;
            if (mexeu && i == 0) { r.teclado.store(0, std::memory_order_relaxed); mexendo = true; } // V80xr: o jogador 2 nao muda os icones
            static std::array<uint32_t, kControles> posto{}, quando{}; const uint32_t agora = SDL_GetTicks();
            uint32_t q = r.motor[size_t(i)].load(std::memory_order_relaxed); if (agora - r.motorMs[size_t(i)].load(std::memory_order_relaxed) > 250u) q = 0;
            // PX21 V80xb (teste do usuario: "a vibracao nao funciona corretamente"): o jogo muda a forca a cada leitura (o tranco cai de 16 em
            // 16), mas os controles do tipo Nintendo recebem UMA ordem a cada 50 ms e o driver poe o resto em fila: a vibracao saia atrasada e
            // continuava depois da hora. O comeco vai na hora; as mudancas seguintes, no maximo a cada 60 ms, sempre com o valor mais novo.
            // PX21 V80xd (medido no controle do usuario, pelo acelerometro dele):
            //  - Linux sem acesso direto (/dev/hidraw): o driver hid-nintendo leva ate 0,7 s por ordem em alguns controles e guarda 8 na fila (um
            //    golpe de 2,1 s so parava 6,5 s depois). Ali vai uma ordem no comeco e uma no fim. Com acesso direto (regra do udev em
            //    roteiros/60-ben10-controle.rules) e nos outros sistemas o proprio SDL fala com o controle, sem fila.
            //  - EasySMX no modo Switch: so liga e desliga (a forca nao muda) e ignora o motor leve. O motor leve vai para o grave; o fim do tranco
            //    (forca abaixo de 64, que no PS2 quase nao gira o motor) desliga, para nao sentir forca cheia ate o ultimo instante.
            const bool ligaDesliga = (s.marcas[size_t(i)] == Marca::EasySMX && SDL_GameControllerGetVendor(c) == 0x057Eu) || vibra[size_t(i)] == px21testevib::LigaDesliga; // V80xv: ou o teste mostrou
            if (ligaDesliga) q = (q >> 16) || (q & 0xFFu) >= 64u ? 0xFFu : 0u;
            const char *caminho = SDL_GameControllerPath(c);
            const bool fila = SDL_GameControllerGetVendor(c) == 0x057Eu && caminho && std::strncmp(caminho, "/dev/input/", 11) == 0;
            // PX21 V80xv: teste da vibracao (px21_teste_vibracao.h), so nos do tipo Switch Pro ainda nao medidos; enquanto dura, o motor e dele
            static std::array<px21testevib::Teste, kControles> teste; auto &T = teste[size_t(i)];
            if (medir) { float z[3]; const bool sensor = SDL_GameControllerHasSensor(c, SDL_SENSOR_ACCEL) && SDL_GameControllerSetSensorEnabled(c, SDL_SENSOR_ACCEL, SDL_TRUE) == 0 && SDL_GameControllerGetSensorData(c, SDL_SENSOR_ACCEL, z, 3) == 0;
                T = {}; if (sensor) T.comecar(agora, fila); }
            bool testando = T.ativo();
            if (testando) {
                float z[3] = {}; SDL_GameControllerGetSensorData(c, SDL_SENSOR_ACCEL, z, 3);
                if (T.andar(agora, z)) {
                    SDL_GameControllerSetSensorEnabled(c, SDL_SENSOR_ACCEL, SDL_FALSE); vibra[size_t(i)] = T.saiu;
                    const bool gravou = px21testevib::gravar(px21pastas::iniControles(), codigoDoControle(c), SDL_GameControllerName(c) ? SDL_GameControllerName(c) : "", T.saiu);
                }
                q = T.forca(agora);
                if (q != posto[size_t(i)]) { SDL_GameControllerRumble(c, Uint16(q * 257u), 0, q ? (fila ? 1500u : 1000u) : 0u); posto[size_t(i)] = q; quando[size_t(i)] = agora; }
            }
            if (!testando) {
            if (fila && q && posto[size_t(i)]) q = posto[size_t(i)];
            if (q != posto[size_t(i)] && posto[size_t(i)] && q && agora - quando[size_t(i)] < 60u) q = posto[size_t(i)]; // (parar vai sempre na hora)
            if (q != posto[size_t(i)] || (q && agora - quando[size_t(i)] > (fila ? 4000u : 400u))) {
                SDL_GameControllerRumble(c, Uint16((q & 0xFFu) * 257u), (q >> 16) ? 0xFFFF : 0, q ? (fila ? 5000u : 1000u) : 0u); posto[size_t(i)] = q; quando[size_t(i)] = agora;
            }
            }
        }
        // eixos do raylib: 0 LX, 1 LY, 2 RX, 3 RY (-1..1), 4 LT, 5 RT (-1 solto .. 1 apertado, como o GLFW)
        const SDL_GameControllerAxis ax[kEixos] = {SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX,
                                                   SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT};
        for (int a = 0; a < kEixos; ++a) {
            const float v = float(SDL_GameControllerGetAxis(c, ax[a])) / 32767.0f;
            r.eixo[size_t(i)][size_t(a)].store(a >= 4 ? std::clamp(v, 0.0f, 1.0f) * 2.0f - 1.0f : std::clamp(v, -1.0f, 1.0f), std::memory_order_relaxed);
        }
    }
    // V80xr (pedido do usuario 19/12/2026): controle 1 desligado NAO passa os icones para o 2; ficam os dele ate ele voltar
    for (int i = 0; i < kControles; ++i) if (!s.controles[size_t(i)]) s.dono[size_t(i)] = -1;
    r.marca2.store(uint8_t(s.marcas[1]), std::memory_order_relaxed); // V80xu
    r.marca.store(uint8_t(s.emUso >= 0 ? s.marcas[size_t(s.emUso)] : Marca::Generico), std::memory_order_relaxed);
    r.algum.store(algum ? 1u : 0u, std::memory_order_relaxed); r.mexendo.store(mexendo ? 1u : 0u, std::memory_order_relaxed);
}
// V80xh: 500 leituras por segundo (o jogo le 60). O objeto nunca e destruido: sair sem fechar() nao pode derrubar o programa.
struct ThreadControle { std::thread t; std::atomic<bool> parar{false}; };
ThreadControle &threadControle() { static ThreadControle *p = new ThreadControle; return *p; }
void ligarThreadControle() {
    ThreadControle &q = threadControle(); if (q.t.joinable()) return;
    q.parar.store(false); q.t = std::thread([&q] { while (!q.parar.load(std::memory_order_relaxed)) { atualizarControles(); SDL_Delay(2); } });
}
void pararThreadControle() { ThreadControle &q = threadControle(); q.parar.store(true); if (q.t.joinable()) q.t.join(); }
} // namespace

bool iniciar(int w, int h, const char *titulo) {
    Sdl &s = sdl();
    // PX21 V80sc (teste do usuario 05/12/2026, Nintendo Switch Pro Controller: "inverteu a ordem dos botoes para o do Nintendo em vez
    // do padrao PS"): no SDL2 os controles da Nintendo seguem o ROTULO impresso (A = botao da direita) por padrao. O jogo quer a
    // POSICAO, como no PS2: baixo = X (Cruz), direita = Circulo, esquerda = Quadrado, cima = Triangulo, em qualquer controle.
#ifdef SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
#endif
#ifdef SDL_HINT_AUTO_UPDATE_JOYSTICKS
    SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0"); // V80xh: so a thread do controle atualiza os controles
#endif
#ifdef SDL_HINT_JOYSTICK_THREAD
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1"); // V80xh: Windows: avisos de ligar/desligar fora da thread da janela
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) { std::fprintf(stderr, "[PX21-JANELA-V80qk] SDL_Init: %s\n", SDL_GetError()); return false; }
#if defined(__APPLE__)
    const bool metal = [] { const char *a = PX21_CHAVE("PX21_GFX_API"); return a && std::strcmp(a, "metal") == 0; }(); // V80zs: a janela precisa nascer no modo Metal
    const Uint32 api = metal ? SDL_WINDOW_METAL : modoVulkan() ? SDL_WINDOW_VULKAN : SDL_WINDOW_OPENGL;
#else
    // V82g (29/12/2026, Wine: a imagem do DirectX as vezes nao chegava a janela): uma janela marcada para OpenGL recebe um formato de pixel que a
    // Microsoft nao permite misturar com a tela "flip" do DXGI. O DirectX usa uma janela comum; se ele falhar, a janela e refeita para a outra API.
    const char *apiV82g = PX21_CHAVE("PX21_GFX_API"); const bool directX = apiV82g && std::strncmp(apiV82g, "d3d", 3) == 0;
    const Uint32 api = modoVulkan() ? SDL_WINDOW_VULKAN : directX ? 0u : SDL_WINDOW_OPENGL;
#endif
    const Uint32 cheia = px21menu::telaCheia() ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0u; // V80rn: "Fullscreen" do px21.ini
    if (const char *t = PX21_CHAVE("PX21_JANELA_TAMANHO"); t && *t) { // V80ro: so para testes (ex.: 1024x700; FSR 1 com ampliacao)
        int tw = 0, th = 0; if (std::sscanf(t, "%dx%d", &tw, &th) == 2 && tw >= 320 && th >= 240) { w = tw; h = th; }
    }
    int md = px21menu::monitorPedido(); if (md < 0 || md >= SDL_GetNumVideoDisplays()) md = 0; // V80yv: abre no monitor escolhido (sumiu = principal)
    { // V80zzu: tamanho inicial da janela = resolucao escolhida (sair da tela cheia tambem volta para ele). O espaco livre ja desconta as barras do sistema; 40 = barra de titulo
        SDL_Rect livre{}; SDL_DisplayMode dm{}; const char *t = PX21_CHAVE("PX21_JANELA_TAMANHO");
        if (!(t && *t) && SDL_GetDisplayUsableBounds(md, &livre) == 0 && SDL_GetDesktopDisplayMode(md, &dm) == 0 && dm.h > 0) px21menu::tamanhoDaJanela(livre.w - 8, livre.h - 40, float(dm.w) / float(dm.h), w, h);
    }
    // V80zv (usuario 24/12/2026, Omnitrix do menu "como se o vsync nao tivesse ligado"): o SDL pede, por padrao, que o ambiente (KDE e outros, X11) desligue
    // a composicao enquanto o jogo esta aberto. Em tela cheia e bom (imagem trocada inteira, menos atraso); em JANELA a imagem passa a ser copiada
    // para a tela sem esperar o monitor e aparece cortada, mesmo com o VSync. So a tela cheia pede; o modo trocado no menu muda junto.
#ifdef SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, cheia ? "1" : "0");
#endif
    s.janela = SDL_CreateWindow(titulo, int(SDL_WINDOWPOS_CENTERED_DISPLAY(md)), int(SDL_WINDOWPOS_CENTERED_DISPLAY(md)), w, h, api | SDL_WINDOW_RESIZABLE | cheia);
    if (!s.janela) { std::fprintf(stderr, "[PX21-JANELA-V80qk] janela: %s\n", SDL_GetError()); return false; }
#if !defined(__APPLE__) && !defined(__ANDROID__)
    { // V81v: icone do jogo na janela e na barra de tarefas (no Mac e no Android quem define e o pacote do programa)
        std::vector<uint32_t> pontos; pontos.reserve(size_t(px21icone::kLado) * px21icone::kLado);
        for (size_t i = 0; i + 1 < std::size(px21icone::kPares); i += 2) pontos.insert(pontos.end(), px21icone::kPares[i], px21icone::kPares[i + 1]);
        if (SDL_Surface *f = SDL_CreateRGBSurfaceWithFormatFrom(pontos.data(), px21icone::kLado, px21icone::kLado, 32, px21icone::kLado * 4, SDL_PIXELFORMAT_RGBA32)) { SDL_SetWindowIcon(s.janela, f); SDL_FreeSurface(f); }
    }
#endif
#if defined(__APPLE__)
    // V80zs: a vista e feita AQUI, na thread da janela: a Apple so aceita mexer em janelas pela thread principal, e o renderizador abre em outra
    if (metal) { s.vistaMetal = SDL_Metal_CreateView(s.janela); if (!s.vistaMetal) { std::fprintf(stderr, "[PX21-JANELA-V80zs] vista Metal: %s\n", SDL_GetError()); return false; } }
#endif
    { // V80rm: proporcao do monitor (o "Aspect Ratio" esconde as mais largas que ele; "Auto" segue a janela)
        SDL_DisplayMode dm{};
        const int tela = std::max(0, SDL_GetWindowDisplayIndex(s.janela));
        if (SDL_GetDesktopDisplayMode(tela, &dm) == 0) {
            px21menu::informarMonitor(float(dm.w), float(dm.h));
            px21menu::informarHzMonitor(dm.refresh_rate); // V80ry
        }
    }
    listarMonitores(); // V80yv
    atualizarControles(); atualizarEntrada(); ligarThreadControle(); // V80xh: os ja ligados entram antes do 1o quadro
    std::fprintf(stderr, "[PX21-JANELA-V80qk] janela SDL %dx%d para %s\n", w, h, api == SDL_WINDOW_VULKAN ? "Vulkan" : api == SDL_WINDOW_OPENGL ? "OpenGL" : api ? "Metal" : "DirectX");
    return true;
}
bool pronta() { return sdl().janela != nullptr; }
void fechar() {
    Sdl &s = sdl();
    pararThreadControle(); // V80xh
    for (auto &c : s.controles) if (c) { SDL_GameControllerClose(c); c = nullptr; }
#if defined(__APPLE__)
    if (s.vistaMetal) { SDL_Metal_DestroyView(s.vistaMetal); s.vistaMetal = nullptr; } // antes da janela
#endif
    if (s.janela) { SDL_DestroyWindow(s.janela); s.janela = nullptr; }
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS);
}
bool deveFechar() { return sdl().fechar; }
void pedirFechar() { sdl().fechar = true; } // V80zzj
void eventos() { atualizarEntrada(); }

bool tecla(int k) { return k >= 0 && k < kTeclas && ret().tecla[size_t(k)].load(std::memory_order_relaxed); }
bool teclaApertada(int k) { return k >= 0 && k < kTeclas && ret().apertada[size_t(k)].load(std::memory_order_relaxed); }
int codigoTecla(const char *nome) { const int c = int(SDL_GetScancodeFromName(nome)); return c > 0 ? c : -1; } // V80wv
int codigoBotao(const char *nome) {
    if (!std::strcmp(nome, "lefttrigger")) return 30;
    if (!std::strcmp(nome, "righttrigger")) return 31;
    const int b = int(SDL_GameControllerGetButtonFromString(nome)); return b >= 0 && b < 30 ? b : -1;
}
bool teclaNativa(int c) { return c > 0 && c < SDL_NUM_SCANCODES && ret().sc[size_t(c)].load(std::memory_order_relaxed); }
bool botaoNativo(int i, int c) { return i >= 0 && i < kControles && c >= 0 && c < 32 && (ret().nativos[size_t(i)].load(std::memory_order_relaxed) >> c & 1u); }
void vibrar(int i, uint8_t forte, bool leve) {
    if (i < 0 || i >= kControles) return;
    const uint32_t v = uint32_t(forte) | (leve ? 0x10000u : 0u);
    ret().motor[size_t(i)].store(v, std::memory_order_relaxed); ret().motorMs[size_t(i)].store(SDL_GetTicks(), std::memory_order_relaxed);
}
// PX21 V80xa
const char *nomeMarca(Marca m) {
    static const char *const n[size_t(Marca::Quantas)] = {"generico", "ps4", "ps5", "xbox360", "xbox", "nintendo", "easysmx", "8bitdo", "teclado", "8bitdo2c"};
    return size_t(m) < size_t(Marca::Quantas) ? n[size_t(m)] : n[0];
}
Marca marcaControle() { return Marca(ret().marca.load(std::memory_order_relaxed)); }
static std::atomic<bool> g_segurarV80xr{false};
void segurarIcones(bool sim) { g_segurarV80xr.store(sim, std::memory_order_relaxed); }
// V80xu: tela de botoes do controle 2. PX21_TESTE_CONTROLE2=<numero da marca>: finge um controle no slot 2 (so para teste)
static std::atomic<bool> g_controle2V80xu{false};
// PX21 V80ze: primeira lingua preferida do sistema que temos em languages/ (ou "en")
std::string idiomaDoSistema() {
    std::string r = "en";
    if (SDL_Locale *v = SDL_GetPreferredLocales()) {
        for (const SDL_Locale *l = v; l->language; ++l) { const std::string c = px21idioma::combinar(l->country ? std::string(l->language) + "_" + l->country : l->language); if (!c.empty()) { r = c; break; } }
        SDL_free(v);
    }
    return r;
}
bool tomarMudanca2() { return mudou2V80zza().exchange(false); }
bool temControle2() { return controle(1); }
void telaDoControle2(bool sim) { g_controle2V80xu.store(sim, std::memory_order_relaxed); }
static std::atomic<bool> g_aviso2V80zzc{false};
void avisoControle2(bool sim) { g_aviso2V80zzc.store(sim, std::memory_order_relaxed); }
bool avisandoControle2() { return g_aviso2V80zzc.load(std::memory_order_relaxed); }
bool vendoControle2() { return g_controle2V80xu.load(std::memory_order_relaxed); }
Marca marcaControle2() { return Marca(int(ret().marca2.load(std::memory_order_relaxed))); }
bool tecladoEmUso() {
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    return false; // V80xu: no celular nao ha teclado
#endif
    if (g_segurarV80xr.load(std::memory_order_relaxed)) return false; return ret().teclado.load(std::memory_order_relaxed) != 0; }
bool controle(int i) { return i >= 0 && i < kControles && ret().ligado[size_t(i)].load(std::memory_order_relaxed); }
bool botao(int i, int b) { return i >= 0 && i < kControles && b >= 0 && b < kBotoes && ret().botao[size_t(i)][size_t(b)].load(std::memory_order_relaxed); }
float eixo(int i, int a) { return (i >= 0 && i < kControles && a >= 0 && a < kEixos) ? ret().eixo[size_t(i)][size_t(a)].load(std::memory_order_relaxed) : 0.0f; }

// ---- para os backends da px21rhi ----
bool extensoesVulkan(std::vector<const char *> &out) {
    unsigned n = 0;
    if (!sdl().janela || !SDL_Vulkan_GetInstanceExtensions(sdl().janela, &n, nullptr)) return false;
    out.resize(n);
    return SDL_Vulkan_GetInstanceExtensions(sdl().janela, &n, out.data()) == SDL_TRUE;
}
bool criarSuperficieVulkan(void *instancia, uint64_t &superficie) {
    VkSurfaceKHR sf{};
    if (!sdl().janela || !SDL_Vulkan_CreateSurface(sdl().janela, reinterpret_cast<VkInstance>(instancia), &sf)) return false;
    superficie = 0; std::memcpy(&superficie, &sf, sizeof sf < sizeof superficie ? sizeof sf : sizeof superficie);
    return true;
}
void tamanhoVulkan(int &w, int &h) { w = h = 0; if (sdl().janela) SDL_Vulkan_GetDrawableSize(sdl().janela, &w, &h); }
void tamanhoPixels(int &w, int &h) { w = h = 0; if (sdl().janela) SDL_GetWindowSizeInPixels(sdl().janela, &w, &h); } // V80ro (SDL 2.26+)
void *janelaSdlV80qc() { return sdl().janela; }
void *vistaMetalV80zs() { return sdl().vistaMetal; }

} // namespace px21janela

// V80zv: _NET_WM_BYPASS_COMPOSITOR com a janela ja aberta (1 = tela cheia sem composicao, 0 = sem preferencia). So X11; nos outros sistemas nao faz nada.
#if defined(__linux__) && !defined(__ANDROID__) && __has_include(<X11/Xlib.h>) && __has_include(<SDL_syswm.h>)
#include <SDL_syswm.h>
static void px21ComposicaoV80zv(SDL_Window *janela, bool telaCheia) {
#if defined(SDL_VIDEO_DRIVER_X11)
    SDL_SysWMinfo i; SDL_VERSION(&i.version); if (!janela || !SDL_GetWindowWMInfo(janela, &i) || i.subsystem != SDL_SYSWM_X11) return;
    static void *lib = SDL_LoadObject("libX11.so.6"); if (!lib) return; // a mesma que o SDL ja abriu
    using Atomo = Atom (*)(Display *, const char *, int); using Propriedade = int (*)(Display *, Window, Atom, Atom, int, int, const unsigned char *, int); using Descarga = int (*)(Display *);
    static const auto atomo = reinterpret_cast<Atomo>(SDL_LoadFunction(lib, "XInternAtom")); static const auto por = reinterpret_cast<Propriedade>(SDL_LoadFunction(lib, "XChangeProperty")); static const auto manda = reinterpret_cast<Descarga>(SDL_LoadFunction(lib, "XFlush"));
    if (!atomo || !por || !manda) return;
    const long v = telaCheia ? 1 : 0; por(i.info.x11.display, i.info.x11.window, atomo(i.info.x11.display, "_NET_WM_BYPASS_COMPOSITOR", 0), Atom(6) /* XA_CARDINAL */, 32, 0 /* PropModeReplace */, reinterpret_cast<const unsigned char *>(&v), 1); manda(i.info.x11.display);
#else
    (void)janela; (void)telaCheia;
#endif
}
#else
static void px21ComposicaoV80zv(SDL_Window *, bool) {}
#endif
