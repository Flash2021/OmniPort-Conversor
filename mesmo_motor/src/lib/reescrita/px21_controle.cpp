// PX21 V80wv (etapa 12, parte 1): controle nativo. Ver px21_controle.h.
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_ponteiro.h"
#include "runtime/reescrita/px21_ponteiro_motor.h" // V80zzj
#include "runtime/reescrita/px21_idioma.h"
#include "runtime/reescrita/px21_idioma_motor.h" // PX21 V80zd
#include "runtime/reescrita/px21_servicos.h"
#include "ps2_runtime_macros.h"
#include "runtime/reescrita/px21_janela.h"
#include "runtime/reescrita/px21_passo_jogo.h"
#include "runtime/reescrita/px21_2d_larga.h" // V80xr: naLuta
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>


namespace px21controle {
namespace {
constexpr uint32_t kRam = 0x01FFFFFFu;
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam), &v, 4); }
inline int16_t r16(const uint8_t *m, uint32_t a) { int16_t v; std::memcpy(&v, m + (a & kRam), 2); return v; }
inline void w16(uint8_t *m, uint32_t a, int16_t v) { std::memcpy(m + (a & kRam), &v, 2); }
inline uint8_t &b8(uint8_t *m, uint32_t a) { return m[a & kRam]; }
bool chave(const char *n, bool padrao) { const char *e = std::getenv(n); return e && *e ? *e != '0' : padrao; }

// ---- mapa de botoes e teclas (bit = bit do pacote)
struct Acao { const char *nome, *botao, *teclas; };
constexpr Acao kAcoes[16] = {
    // V80xr (pedido do usuario 20/12/2026, "mais agradavel de teclar"): mao esquerda anda (WASD), defende (Shift), gira o Omnitrix (Q/R) e
    // transforma (E); mao direita bate (J fraco, K forte, L especial); polegar pula (Espaco). Quem anda nas setas bate no Z, X e C. Nos
    // menus: Enter confirma, Backspace volta e Esc pausa.
    {"SELECT", "back", "Tab"}, {"L3", "leftstick", "Left Ctrl"}, {"R3", "rightstick", "F"}, {"START", "start", "Escape,P"},
    {"CIMA", "dpup", "W,Up"}, {"DIREITA", "dpright", "D,Right"}, {"BAIXO", "dpdown", "S,Down"}, {"ESQUERDA", "dpleft", "A,Left"},
    {"L2", "lefttrigger", "Q"}, {"R2", "righttrigger", "R"}, {"L1", "leftshoulder", "Left Shift,Right Shift"}, {"R1", "rightshoulder", "E"},
    {"TRIANGULO", "y", "K,X,Backspace"}, {"CIRCULO", "b", "L,C"}, {"CRUZ", "a", "Space,Return"}, {"QUADRADO", "x", "J,Z"}};
struct Mapa { int botao[16]; int tecla[16][3]; };
const Mapa &mapa() {
    static const Mapa m = [] {
        Mapa r{};
        for (int i = 0; i < 16; ++i) {
            const std::string vb = std::string("PX21_BOTAO_") + kAcoes[i].nome, vt = std::string("PX21_TECLA_") + kAcoes[i].nome;
            const char *e = std::getenv(vb.c_str());
            r.botao[i] = px21janela::codigoBotao(e && *e ? e : kAcoes[i].botao);
            if (r.botao[i] < 0) { std::fprintf(stderr, "[PX21-CONTROLE-V80wv] botao desconhecido em %s: %s (fica o padrao)\n", vb.c_str(), e); r.botao[i] = px21janela::codigoBotao(kAcoes[i].botao); }
            const auto ler = [&](const std::string &lista) { // ate 3 teclas separadas por virgula
                int n = 0; size_t p = 0; r.tecla[i][0] = r.tecla[i][1] = r.tecla[i][2] = -1;
                while (p <= lista.size() && n < 3) {
                    size_t v = lista.find(',', p); if (v == std::string::npos) v = lista.size();
                    size_t a = p, b = v; while (a < b && lista[a] == ' ') ++a; while (b > a && lista[b - 1] == ' ') --b;
                    if (b > a) { const int c = px21janela::codigoTecla(lista.substr(a, b - a).c_str());
                        if (c > 0) r.tecla[i][n++] = c; else std::fprintf(stderr, "[PX21-CONTROLE-V80wv] tecla desconhecida em %s: %s\n", vt.c_str(), lista.substr(a, b - a).c_str()); }
                    p = v + 1;
                }
                return n;
            };
            e = std::getenv(vt.c_str());
            if (!(e && *e && ler(e))) ler(kAcoes[i].teclas);
        }
        return r;
    }();
    return m;
}

// V80xr (pedido do usuario 20/12/2026): teclado so em computador (Linux, Windows, macOS). No celular joga-se no toque ou com controle: nada
// de teclas, de icones de tecla, nem da pergunta do teclado (la ela vira a do toque).
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
constexpr bool kTemTeclado = false;
#else
constexpr bool kTemTeclado = true;
#endif

constexpr uint32_t kPorta = 0x74u, kTabelaBotoes = px21end::E_2399A0, kSistema = px21end::E_266D14;

void neutro(uint8_t *m, uint32_t P) { // porta sem controle (0x123B50 e 0x123BE8, um atras do outro)
    w32(m, P + 0x238, 0); w32(m, P + 0x254, 0); w32(m, P + 0x258, 0);
    for (uint32_t i = 0; i < 4; ++i) b8(m, P + 0x25C + i) = 0x80;
    for (uint32_t i = 0; i < 12; ++i) b8(m, P + 0x269 + i) = 0;
    for (uint32_t o = 0x240; o <= 0x24C; o += 4) w32(m, P + o, 0);
}

// uma porta com controle: o caminho estavel da 0x123348 (tipo 3 = DualShock 2 com pressao). passos = leituras do jogo original que cabem
// no tempo passado desde a ultima (so os tempos da vibracao usam: acima de 60 quadros ela nao pode encurtar).
void lerPorta(uint8_t *m, uint32_t obj, uint32_t porta, const uint8_t *d, int passos, bool vibrar) {
    const uint32_t P = obj + porta * kPorta;
    w32(m, P + 0x238, 3); w32(m, P + 0x254, 3); w32(m, P + 0x258, 2);
    const bool parado = r32(m, obj + 0x2F4) != 0;
    uint8_t leve = 0, forte = 0;
    const uint32_t sis = r32(m, kSistema);
    if (sis && r32(m, sis) != 0 && !parado) { // opcao "Vibration" do jogo
        if (r16(m, P + 0x260) != 0) leve = 1;
        if (r16(m, P + 0x262) != 0) forte = b8(m, P + 0x264);
    }
    if (porta == 0 && b8(m, obj + 0x2F0) != 0) { leve = 1; b8(m, obj + 0x2F0) = uint8_t(std::max(0, int(b8(m, obj + 0x2F0)) - passos)); }
    b8(m, P + 0x275) = leve; b8(m, P + 0x276) = forte;
    if (vibrar) px21janela::vibrar(int(porta), forte, leve != 0);

    b8(m, P + 0x268) = 0;
    if (!parado) for (int k = 0; k < passos; ++k) {
        if (const int16_t v = r16(m, P + 0x260)) w16(m, P + 0x260, int16_t(v - 1));
        if (const int16_t v = r16(m, P + 0x262)) w16(m, P + 0x262, int16_t(v - 1));
        const int16_t soma = r16(m, P + 0x266), forca = r16(m, P + 0x264);
        if (soma && forca) { const int16_t v = int16_t(forca + soma); w16(m, P + 0x264, v); if (v <= 0) { w16(m, P + 0x262, 0); w16(m, P + 0x264, 0); w16(m, P + 0x266, 0); } }
    }
    const uint8_t rx = uint8_t(~d[4]), ry = uint8_t(~d[5]), lx = uint8_t(~d[6]), ly = uint8_t(~d[7]);
    b8(m, P + 0x25C) = rx; b8(m, P + 0x25D) = ry; b8(m, P + 0x25E) = lx; b8(m, P + 0x25F) = ly;
    uint32_t bot = uint32_t(int32_t(int16_t(uint16_t(~((uint32_t(d[2]) << 8) | d[3])))));
    if (r32(m, P + 0x23C) == 1) { // analogico esquerdo vale como direcional
        if (lx < 0x41) bot |= 0xFFFF8000u;
        if (lx >= 0xC0) bot |= 0x2000u;
        if (ly < 0x41) bot |= 0x4000u;
        if (ly >= 0xC0) bot |= 0x1000u;
    }
    const uint32_t atual = bot | r32(m, P + 0x250), antes = r32(m, P + 0x244);
    w32(m, P + 0x24C, antes & ~atual); w32(m, P + 0x248, atual & ~antes); w32(m, P + 0x240, antes); w32(m, P + 0x244, atual); w32(m, P + 0x250, 0);
    // pressao por botao (direita, esquerda, cima, baixo, triangulo, circulo, cruz, quadrado, L1, L2, R1, R2)
    static constexpr uint16_t kPressao[12] = {0x0020, 0x0080, 0x0010, 0x0040, 0x1000, 0x2000, 0x4000, 0x8000, 0x0400, 0x0100, 0x0800, 0x0200};
    const uint16_t solto = uint16_t(d[2] | (d[3] << 8));
    for (uint32_t i = 0; i < 12; ++i) b8(m, P + 0x269 + i) = (solto & kPressao[i]) ? 0x00 : 0xFF;
    for (uint32_t i = 0; i < 12; ++i) { // ha quantas leituras cada botao esta apertado
        const uint32_t a = P + 0x208 + 4 * i;
        w32(m, a, (atual & uint32_t(int32_t(r16(m, kTabelaBotoes + 2 * i)))) ? r32(m, a) + 1u : 0u);
    }
}

int passosOriginais() { // leituras do jogo original (batidas/60 s cada) desde a ultima chamada
    using R = std::chrono::steady_clock; static R::time_point antes = R::now(); static double acum = 0.0;
    const R::time_point agora = R::now(); const double dt = std::chrono::duration<double>(agora - antes).count(); antes = agora;
    acum += std::min(dt, 0.25) * 60.0 / std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed));
    const int n = int(acum); acum -= n; return n;
}

void ligar(uint8_t *m, R5900Context *ctx, PS2Runtime *) { // 0x123180
    const uint32_t obj = GPR_U32(ctx, 4);
    for (uint32_t p = 0; p < 2; ++p) {
        const uint32_t P = obj + p * kPorta;
        for (uint32_t o : {0x238u, 0x23Cu, 0x254u, 0x258u}) w32(m, P + o, 0);
        for (uint32_t i = 0; i < 4; ++i) b8(m, P + 0x25C + i) = 0x80;
        for (uint32_t o = 0x260; o <= 0x266; o += 2) w16(m, P + o, 0);
    }
    std::fprintf(stderr, "[PX21-CONTROLE-V80wv] controle nativo ligado (objeto %08x)\n", obj);
    ctx->pc = GPR_U32(ctx, 31);
}

// PX21 V80xr: CONTROLE DESCONECTADO. O jogo tem a tela pronta (roteiro PS2ControllerManager: pausa tudo, mostra o painel e so volta quando a
// porta responde e o X e apertado), mas ela nunca aparecia: a porta 1 estava sempre "ligada" por causa do teclado. Agora a porta de um
// controle que caiu fica vazia ate ele voltar ou o jogador aceitar seguir sem ele (porta 1: no teclado; porta 2: X no controle 1).
struct Porta { bool tinha = false, soltou = false, confirma = false; int fase = 0; bool com2 = false, soltou2 = false, por2 = false; std::chrono::steady_clock::time_point desde{}; /* V80zzd */ }; // fase: 0 normal, 1 esperando, 2 seguindo sem ele
Porta g_portas[2];
bool ligadoAgora(uint32_t p) {
    return px21janela::controle(int(p));
}
// os dois textos do jogo, trocados no lugar (a memoria e recarregada com o roteiro: procura de novo em cada queda)
void textosDaQueda(uint8_t *m, bool com2 = false) { // com2 (V80zzd): caiu o controle 1 e o jogador 2 pode seguir sozinho
    const char *t = PX21_CHAVE("PX21_TECLA_CRUZ"); std::string tecla = t && *t ? t : kAcoes[14].teclas; if (tecla.find("Return") != std::string::npos) tecla = "Enter"; /* V80zzd (usuario): o aviso pede o Enter, nao o Space */ tecla = tecla.substr(0, tecla.find(','));
    tecla.erase(0, tecla.find_first_not_of(' ')); if (tecla.size() > 16) tecla.resize(16);
    std::string novo[2] = {"Controller 1 was disconnected.\x1f\x1fReconnect it and press \x01\x1f" + (kTemTeclado ? "or press " + tecla + " to play\x1fwith the keyboard." : std::string("or touch the screen to play\x1fwith the touch controls.")),
                                 "Controller 2 was disconnected.\x1f\x1fReconnect it and press \x01\x1f" "or press \x01 on controller 1\x1fto play without it."};
    if (com2) novo[0] = std::string("Controller 1 was disconnected.\x1fReconnect it and press \x01,\x1f") + (kTemTeclado ? "press " + tecla + " for the keyboard\x1f" : std::string("touch the screen to play\x1f")) + "or press \x01 on controller 2\x1fto play without player 1.";
    if (com2) px21idioma::porQueda(m, 0, kTemTeclado ? "Controller 1 was disconnected.\x1fReconnect it and press \x01,\x1f" "press %s for the keyboard\x1f" "or press \x01 on controller 2\x1fto play without player 1."
                                                     : "Controller 1 was disconnected.\x1fReconnect it and press \x01,\x1f" "touch the screen to play\x1f" "or press \x01 on controller 2\x1fto play without player 1.", tecla);
    else px21idioma::porQueda(m, 0, kTemTeclado ? "Controller 1 was disconnected.\x1f\x1fReconnect it and press \x01\x1f" "or press %s to play\x1fwith the keyboard."
                                            : "Controller 1 was disconnected.\x1f\x1fReconnect it and press \x01\x1f" "or touch the screen to play\x1fwith the touch controls.", tecla); // V80ze
    const bool teclado1 = kTemTeclado && !ligadoAgora(0); px21larga::g_aviso2Teclado.store(teclado1, std::memory_order_relaxed); // V80zzd: o jogador 1 esta no teclado
    if (teclado1) novo[1] = "Controller 2 was disconnected.\x1f\x1fReconnect it and press \x01\x1f" "or press " + tecla + " on the keyboard\x1fto play without it.";
    px21idioma::porQueda(m, 1, teclado1 ? "Controller 2 was disconnected.\x1f\x1fReconnect it and press \x01\x1f" "or press %s on the keyboard\x1fto play without it." : novo[1], tecla);
    const std::string ini = "The analog controller (DUALSHOCK", fim = "into controller port ";
    const char *a = reinterpret_cast<const char *>(m), *z = a + kRam;
    // V80zzd: o texto em ingles tambem muda entre uma queda e outra: guarda onde ele foi posto (e o espaco), enquanto ainda for o nosso
    struct Posto { uint32_t onde; size_t cabe; int q; }; static std::vector<Posto> postos;
    std::erase_if(postos, [&](const Posto &t) { const char *p = a + t.onde; if (std::strncmp(p, t.q ? "Controller 2 was" : "Controller 1 was", 16) != 0) return true;
        if (novo[t.q].size() <= t.cabe) std::memcpy(m + t.onde, novo[t.q].c_str(), novo[t.q].size() + 1); return false; });
    for (const char *p = a; (p = std::search(p, z, std::boyer_moore_horspool_searcher(ini.begin(), ini.end()))) != z; ++p) {
        const size_t n = strnlen(p, 256); const std::string s(p, n); const size_t k = s.find(fim);
        if (n >= 256 || k == std::string::npos || k + fim.size() >= n) continue;
        const int q = s[k + fim.size()] - '1'; if (q < 0 || q > 1 || novo[q].size() > n) continue;
        std::memcpy(m + (p - a), novo[q].c_str(), novo[q].size() + 1); postos.push_back({uint32_t(p - a), n, q}); // V80zzd
    }
}
// PX21 V80zzc (usuario 24/12/2026): seguir sem o controle 2 tira o jogador 2 na hora, pelo mesmo caminho do "Drop Player Two" da pausa: mensagem
// 0xc03d623f (argumento 1 = jogador 2) ao PlayerSpawner pela sub_0016C660 e a mascara dos jogadores volta a 1. Enquanto a tela do aviso segura
// tudo, a entidade nao recebe mensagens (as mesmas contas da 0x161660): tenta de novo na leitura seguinte.
// V80zzd (usuario 24/12/2026): o mesmo para o jogador 1 (argumento 0, mascara 2 = "Drop Player One"), aceito no X do controle 2.
// PX21 V80zzy: ao aceitar o aviso de controle desligado, o texto ainda fica alguns quadros na tela enquanto ela clareia; as marcas dele (no centro, de quem
// e cada botao) caiam na hora e ele pulava para o lado com o botao trocado. Agora valem ate 0,4 s depois.
bool ateSumir(int qual, bool sim) {
    static std::chrono::steady_clock::time_point ultima[3]{}; const auto agora = std::chrono::steady_clock::now();
    if (sim) ultima[qual] = agora;
    return sim || (ultima[qual].time_since_epoch().count() != 0 && agora - ultima[qual] < std::chrono::milliseconds(400));
}
bool g_tirarJogador[2] = {};
bool osDoisJogando(const uint8_t *m) {
    const uint32_t b = r32(m, px21end::E_222594); if (!b) return false;
    for (const uint32_t n : {0x43u, 0x44u}) { const uint32_t h = r32(m, b + 0x1004u + 4u * n); if (!h || r32(m, b + (h & 0x1FFu) * 8u) != h) return false; }
    return true;
}
void tirarJogador(uint8_t *m, R5900Context *ctx, PS2Runtime *rt, uint32_t p) {
    bool &g_tirarJogador2 = g_tirarJogador[p];
    const uint32_t b = r32(m, px21end::E_222594); if (!b) { g_tirarJogador2 = false; return; }
    const auto numero = [&](uint32_t n) { return r32(m, b + 0x1004u + 4u * n); };
    const auto entidade = [&](uint32_t n) { const uint32_t h = numero(n), s = b + (h & 0x1FFu) * 8u; return h && r32(m, s) == h ? r32(m, s + 4u) : 0u; };
    const uint32_t dono = entidade(0x45u); if (!dono || !osDoisJogando(m)) { g_tirarJogador2 = false; return; } // ninguem para tirar
    if ((r32(m, dono + 0x1D0u) & 0x50u) != 0x40u || r16(m, dono + 0x280u) != 0) return;
    g_tirarJogador2 = false; const auto fn = rt->lookupFunction(px21end::E_16C660); if (!fn) return;
    const R5900Context salvo = *ctx; const uint32_t sp = (GPR_U32(ctx, 29) - 0x200u) & ~0xFu, args = sp + 0x100u;
    w32(m, args, numero(0x45u)); w32(m, args + 4u, 0xC03D623Fu); w32(m, args + 8u, 1u); w32(m, args + 12u, p);
    SET_GPR_U32(ctx, 4, dono); SET_GPR_U32(ctx, 5, args); SET_GPR_U32(ctx, 29, sp); ctx->pc = px21end::E_16C660; ctx->in_delay_slot = false;
    fn(m, ctx, rt); *ctx = salvo;
    w32(m, b + 0x1004u + 4u * 0x53u, p ? 1u : 2u);
    std::fprintf(stderr, "[PX21-CONTROLE-V80zzc] jogador %u retirado\n", p + 1);
}
// true = a porta aparece vazia para o jogo neste quadro. d = pacote da porta; d0 = o do jogador 1 (teclado + controle 1)
uint8_t g_solto2[2] = {0xFF, 0xFF}; // V80zzd: botoes do controle 2 na leitura anterior
bool portaCaida(uint8_t *m, uint32_t p, uint8_t *d, const uint8_t *d0) {
    Porta &P = g_portas[p]; if (p == 1) { g_solto2[0] = d[2]; g_solto2[1] = d[3]; }
    if (ligadoAgora(p)) { // V80xs: voltou com o aviso na tela: ele so fecha com o X, ate la o texto continua no centro (fase 3)
        const bool x = !(d[3] >> 6 & 1u); const int f = (P.fase == 1 || P.fase == 3) && !x ? 3 : 0; P = Porta{}; P.tinha = true; P.fase = f; return false;
    }
    if (p == 1 && px21janela::tomarMudanca2()) { P = Porta{}; return true; } // V80zza: era o mesmo controle do jogador 1, trocando de conexao
    if (P.fase == 3) P.fase = 0; // caiu de novo
    if (!P.tinha) return p == 1; // nunca teve controle: a 1 e o teclado, a 2 nao existe
    constexpr uint16_t kCruz = 1u << 14;
    const bool aperta2 = p == 0 && P.com2 && (uint16_t(~(g_solto2[0] | (g_solto2[1] << 8))) & kCruz) != 0; // V80zzd
    const bool aperta = P.por2 ? aperta2 : (uint16_t(~(d0[2] | (d0[3] << 8))) & kCruz) != 0;
    if (P.fase == 0) { P.fase = 1; P.com2 = p == 0 && osDoisJogando(m) && ligadoAgora(1); textosDaQueda(m, P.com2); std::fprintf(stderr, "[PX21-CONTROLE-V80xr] controle %u desconectado\n", p + 1); }
    if (P.fase == 1) { // a tela do jogo esperando (quem ja estava com o X apertado na hora da queda precisa soltar antes)
        // (so na leitura do tique: a luta a 60 roda os roteiros em 1 de cada 2, o botao do 2 chega aqui uma leitura depois e o "acabou de
        // apertar" da porta 0 dura uma so: caia sempre na que ninguem olha e a tela nao fechava)
        if (!aperta2) P.soltou2 = true; else if (P.soltou2 && px21passo::tiqueAnterior().load(std::memory_order_relaxed)) { // V80zzd: o jogador 2 aceitou: sai o jogador 1; a tela fecha com o X dele posto na porta 0
            P.fase = 2; P.confirma = P.por2 = true; P.desde = std::chrono::steady_clock::now(); g_tirarJogador[0] = true; std::fprintf(stderr, "[PX21-CONTROLE-V80zzd] seguindo sem o jogador 1\n");
            const uint16_t b = uint16_t((d[2] | (d[3] << 8)) & ~kCruz); d[2] = uint8_t(b); d[3] = uint8_t(b >> 8); return false; }
        if (!aperta) P.soltou = true;
        if (!aperta || !P.soltou) return true;
        P.fase = 2; P.confirma = true; P.desde = std::chrono::steady_clock::now(); if (p == 1) g_tirarJogador[1] = true; /* V80zzc */ std::fprintf(stderr, "[PX21-CONTROLE-V80xr] seguindo sem o controle %u\n", p + 1);
    }
    if (p == 1) { d[2] = d[3] = 0xFF; std::memset(d + 4, 0x80, 4); } // ninguem no controle 2
    if (P.confirma) { // a tela do jogo fecha com o X da propria porta
        // V80zzd: um toque curto podia cair fora do quadro em que o roteiro olha e a tela ficava presa para sempre. O X e repetido (133 ms sim, 133 ms
        // nao) ate a marca do proprio aviso (global 0x8C: 1 = aberto) apagar; no maximo 10 s
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - P.desde).count(); const uint32_t b = r32(m, px21end::E_222594);
        const bool aberto = b && r32(m, b + 0x1004u + 4u * 0x8Cu) == 1u;
        const bool aperte = aberto && int(t * 7.5) % 2 == 0; uint16_t bot = uint16_t(d[2] | (d[3] << 8));
        bot = aperte ? uint16_t(bot & ~kCruz) : uint16_t(bot | kCruz); d[2] = uint8_t(bot); d[3] = uint8_t(bot >> 8);
        if ((!aberto && t > 0.1 && !aperta) || t > 10.0) { P.confirma = false; std::fprintf(stderr, "[PX21-CONTROLE-V80zzd] aviso fechado em %.2f s\n", t); }
    }
    return false;
}

void ler(uint8_t *m, R5900Context *ctx, PS2Runtime *rt) { // 0x123348
    const uint32_t obj = GPR_U32(ctx, 4); const int passos = passosOriginais();
    uint8_t d0[32]; std::memset(d0, 0xFF, sizeof d0);
    for (uint32_t p = 0; p < 2; ++p) {
        uint8_t d[32];
        // a porta 0 existe sempre (teclado), menos enquanto a queda do controle espera resposta; a 1 so com o segundo controle (V80xr)
        const bool leu = rt->padBackend().readState(int(p), 0, d, sizeof d); if (p == 0 && leu) std::memcpy(d0, d, sizeof d0);
        const bool caida = !leu || portaCaida(m, p, d, d0);
        if (p == 0) px21janela::segurarIcones(g_portas[0].fase & 1); // o X do aviso e o do ultimo controle 1 (a tecla vem escrita); ao ligar outro, o dele
        if (p == 1) px21janela::avisoControle2(ateSumir(0, g_portas[1].fase & 1)); // V80zzc: o 1o botao do aviso e o do controle 2
        if (p == 1) px21larga::g_textoNoCentro.store(ateSumir(1, (g_portas[0].fase & 1) || (g_portas[1].fase & 1)), std::memory_order_relaxed);
        if (caida) { neutro(m, obj + p * kPorta); continue; }
        lerPorta(m, obj, p, d, passos, true);
    }
    px21larga::g_avisoSeguirCom2.store(ateSumir(2, (g_portas[0].fase & 1) && g_portas[0].com2), std::memory_order_relaxed); // V80zzd
    for (uint32_t p = 0; p < 2; ++p) if (g_tirarJogador[p] && !(p == 0 && g_portas[0].confirma)) tirarJogador(m, ctx, rt, p); // V80zzc; V80zzd: o jogador 1 so sai depois de a tela do aviso fechar (ela espera o X dele)
    ctx->pc = GPR_U32(ctx, 31);
}

} // namespace

PS2Runtime::RecompiledFunction lookup(uint32_t pc) {
    if (pc != px21end::E_123180 && pc != px21end::E_123348) return nullptr;
    return pc == px21end::E_123348 ? ler : ligar; // V80xv: so o nativo (a biblioteca do PS2 e a conferencia sairam)
}

void lerDispositivos(int porta, uint8_t *d) {
    const Mapa &M = mapa(); uint16_t solto = 0xFFFF;
    if (px21janela::controle(porta)) {
        for (int i = 0; i < 16; ++i) if (px21janela::botaoNativo(porta, M.botao[i])) solto &= uint16_t(~(1u << i));
        const auto eixo = [&](int a) { return uint8_t(128 + px21janela::eixo(porta, a) * 127); };
        d[6] = eixo(0); d[7] = eixo(1); d[4] = eixo(2); d[5] = eixo(3);
    }
    if (kTemTeclado && porta == 0 && !px21janela::controle(0)) { // V80xt (usuario 20/12/2026): com controle no slot 1 o teclado fica travado
        bool dir[4] = {};
        for (int i = 0; i < 16; ++i) for (const int t : M.tecla[i]) if (t > 0 && px21janela::teclaNativa(t)) { solto &= uint16_t(~(1u << i)); if (i >= 4 && i < 8) dir[i - 4] = true; }
        // V80xr: "Press Start" da abertura: antes da primeira fase o Enter vale como X e Start (na fase ele nao pausa; la e o Esc)
        static const int enter = px21janela::codigoTecla("Return"); if (!(solto >> 14 & 1u) && px21janela::teclaNativa(enter) && !px21larga::naLuta() && !px21ponteiro::mapaNaTela() /* V80zzj */) solto &= uint16_t(~(1u << 3));
        if (dir[0] || dir[1] || dir[2] || dir[3]) { // direcoes tambem no analogico esquerdo (cima, direita, baixo, esquerda)
            d[6] = uint8_t(128 + 127 * (int(dir[1]) - int(dir[3]))); d[7] = uint8_t(128 + 127 * (int(dir[2]) - int(dir[0])));
        }
    }
    d[2] = uint8_t(solto); d[3] = uint8_t(solto >> 8);
}
} // namespace px21controle
