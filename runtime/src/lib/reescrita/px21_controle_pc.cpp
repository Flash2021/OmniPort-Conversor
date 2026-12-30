// Teclado e controles do PC -> pacote de 8 bytes do controle de PS2. Gerado de px21_controle.cpp.
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_controle_pc.h"
#include "runtime/reescrita/px21_janela.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
namespace px21controle {
namespace {
// ---- mapa de botoes e teclas (bit = bit do pacote)
struct Acao { const char *nome, *botao, *teclas; };
constexpr Acao kAcoes[16] = {
    // V80xr (pedido do usuario 20/12/2026, "mais agradavel de teclar"): mao esquerda anda (WASD), defende (Shift), gatilhos (Q/R) e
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
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
constexpr bool kTemTeclado = false;
#else
constexpr bool kTemTeclado = true;
#endif
} // namespace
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
        static const int enter = px21janela::codigoTecla("Return"); if (!(solto >> 14 & 1u) && px21janela::teclaNativa(enter) && px21jogo::enterValeStart()) solto &= uint16_t(~(1u << 3));
        if (dir[0] || dir[1] || dir[2] || dir[3]) { // direcoes tambem no analogico esquerdo (cima, direita, baixo, esquerda)
            d[6] = uint8_t(128 + 127 * (int(dir[1]) - int(dir[3]))); d[7] = uint8_t(128 + 127 * (int(dir[2]) - int(dir[0])));
        }
    }
    d[2] = uint8_t(solto); d[3] = uint8_t(solto >> 8);
}
} // namespace px21controle
