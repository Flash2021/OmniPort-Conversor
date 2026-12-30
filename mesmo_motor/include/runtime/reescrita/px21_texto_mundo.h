// PX21 V80zzz (usuario 27/12/2026): TEXTO PRESO A UM PONTO DA FASE e golpes do jogador 2.
//  - O botao em cima da cabeca (pedra, rampa) usa ass_GetScreenPos: a conta do jogo ja da o lugar certo na tela larga. Como quem escreve e o heroi, ele
//    passava pela regra do HUD (px21larga), que o puxava para a borda ou para o meio. Texto escrito no ponto que a propria entidade acabou de projetar nao anda.
//  - A lista de golpes (LEVE LEVE LEVE) do jogador 2 comecava em 405, a ponta de fora da barra dele. Agora termina em 515, junto do relogio: espelho exato do
//    jogador 1, que comeca em 125. PX21_GOLPES_2=0 e PX21_TEXTO_MUNDO=0 voltam ao antigo. So contas: vale para qualquer sistema.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include "runtime/reescrita/px21_2d_larga.h"
#include "runtime/reescrita/px21_dono_botoes.h"
namespace px21mundo {
inline bool liga(const char *n) { const char *e = std::getenv(n); return !(e && e[0] == '0'); }
inline std::unordered_map<uint32_t, float> &pontos() { static std::unordered_map<uint32_t, float> p; return p; } // entidade -> x (0 = meio da tela); so a linha do jogo
inline void aoProjetar(const uint8_t *m, uint32_t res) {
    const uint32_t e = px21larga::escritor(); if (!e) return;
    auto &p = pontos(); if (p.size() > 1024u) p.clear();
    p[e] = px21larga::f(m, res);
}
inline float texto(const uint8_t *m, uint32_t ra, uint32_t s1, float x, float y) {
    static const bool sim = liga("PX21_TEXTO_MUNDO"); const uint32_t e = px21larga::escritor();
    if (sim && e && !pontos().empty()) if (const auto p = pontos().find(e); p != pontos().end() && std::fabs(x - 320.0f - p->second) < 0.05f) {
        
        return x; }
    return px21larga::texto(m, ra, s1, x, y);
}
// ass_DisplayTextLeft: x e y a partir do meio da tela
inline bool golpesDoJogador2(const uint8_t *m, float &x, float y) {
    static const bool sim = liga("PX21_GOLPES_2");
    if (!sim || std::fabs(x - 85.0f) > 0.5f || y > -170.0f) return false;
    const uint32_t e = px21larga::escritor() & px21larga::kRam; if (!e || e != px21dono::heroi(m, 2)) return false;
    x = 195.0f; return true;
}
// ---- SEGUNDA TELA PRETA (usuario 27/12/2026: a tela ja tinha clareado e piscava preta de novo) ----
// Varios roteiros mandam clarear na mesma troca (fase, heroi, chefe, controle). A sub_0012AC08 recomeca sempre do preto total (128), mesmo com a tela ja
// clareando: medido na 24_01, 83 -> 128 num quadro. Agora o pedido do mesmo sentido e da mesma cor continua do ponto em que a tela esta, na velocidade
// pedida; se ela acabou de clarear (menos de 1 s, sem ninguem escurecer no meio), nao ha o que clarear. O inverso vale para escurecer (nao volta ao claro).
// Todo pedido do jogo passa por aqui, entao vale para todas as fases. PX21_FADE_UNICO=0 volta ao antigo.
struct Escuro { uint32_t valor = 0; float passo = 0.0f; uint8_t cor = 0; };
inline Escuro escuro(const uint8_t *m, uint32_t o) { Escuro e; e.valor = px21larga::u(m, o + 0x1Cu); e.passo = px21larga::f(m, o + 0x14u); e.cor = m[(o + 0x10u) & px21larga::kRam]; return e; }
inline float &desdeClaro() { static float s = 1e9f; return s; } // segundos desde que um clarear terminou; so a linha do jogo
// PX21 V81a (partida do usuario de 27/12, 33: a tela ficou preta, abriu, apagou e abriu de novo): o "PlayerShortDistanceTeleporter" escurece e ele
// mesmo clareia quando termina; no meio, o PS2ControllerManager/InitSystem (volta da checagem do controle) mandava clarear por conta propria e o
// teleporte apagava outra vez. Enquanto o teleporte que escureceu existir (ate 3 s), o clarear desses dois espera; se ele sumir sem clarear, ou
// passar dos 3 s, a tela abre sozinha. PX21_FADE_ESPERA=0 desliga.
struct Espera { uint32_t dono = 0, numero = 0; float seg = 0.0f; bool segurado = false; };
inline Espera &espera() { static Espera e; return e; }
inline bool nomeTem(const uint8_t *m, uint32_t ent, const char *a, const char *b = nullptr) {
    ent &= px21larga::kRam; if (!ent) return false; const uint32_t reg = px21larga::u(m, ent + 0x1E8u) & px21larga::kRam, n = reg ? px21larga::u(m, reg + 4u) & px21larga::kRam : 0u;
    if (n < 0x100000u || n > 0x1FFFF00u) return false; char t[48]; std::memcpy(t, m + n, 47); t[47] = 0; return std::strstr(t, a) || (b && std::strstr(t, b));
}
inline void esperarTeleporte(uint8_t *m, uint32_t o, float dt) { // uma vez por quadro
    Espera &E = espera(); if (!E.dono) return; E.seg += dt > 0.0f && dt < 1.0f ? dt : 1.0f / 60.0f;
    const bool some = px21larga::u(m, E.dono + 0x1E0u) != E.numero; if (!some && E.seg < 3.0f) return;
    if (E.segurado && px21larga::u(m, o + 0x1Cu) == 128u && px21larga::f(m, o + 0x14u) == 0.0f) { const float p = -32.0f; std::memcpy(m + ((o + 0x14u) & px21larga::kRam), &p, 4); }
    E = Espera{};
}
inline void aoPassarQuadro(uint8_t *m, uint32_t o, float dt) {
    esperarTeleporte(m, o, dt); // V81a
    static bool clareando = false; const Escuro e = escuro(m, o);
    if (e.passo < 0.0f) clareando = true;
    else if (clareando) { clareando = false; if (e.valor == 0u) desdeClaro() = 0.0f; }
    else if (desdeClaro() < 1e8f) desdeClaro() += dt > 0.0f && dt < 1.0f ? dt : 1.0f / 60.0f;
}
inline void semSegundaTelaPreta(uint8_t *m, uint32_t o, const Escuro &a) {
    static const bool sim = liga("PX21_FADE_UNICO"); if (!sim) return;
    const Escuro n = escuro(m, o); uint32_t v = n.valor; float p = n.passo; const bool mesmaCor = n.cor == a.cor;
    { static const bool segura = liga("PX21_FADE_ESPERA"); const uint32_t quem = px21larga::escritor() & px21larga::kRam; Espera &E = espera(); // V81a
      if (segura && n.passo >= 0.0f) { E = Espera{}; if (nomeTem(m, quem, "Teleporter")) { E.dono = quem; E.numero = px21larga::u(m, quem + 0x1E0u); } }
      else if (segura && E.dono) {
          if (quem != E.dono && mesmaCor && nomeTem(m, quem, "ControllerManager", "InitSystem")) {
              E.segurado = true; std::memcpy(m + ((o + 0x1Cu) & px21larga::kRam), &a.valor, 4); std::memcpy(m + ((o + 0x14u) & px21larga::kRam), &a.passo, 4);
              
              return; }
          E = Espera{}; } }
    if (n.passo < 0.0f) { // clarear
        if (mesmaCor && a.passo < 0.0f && a.valor <= 128u) v = a.valor;
        else if (a.valor == 0u && a.passo == 0.0f && desdeClaro() < 1.0f) { v = 0u; p = 0.0f; }
    } else { // escurecer (aos poucos ou de uma vez)
        if (n.passo > 0.0f && mesmaCor && a.valor <= 128u) v = a.valor;
        desdeClaro() = 1e9f;
    }
    if (v == n.valor && p == n.passo) return;
    std::memcpy(m + ((o + 0x1Cu) & px21larga::kRam), &v, 4); std::memcpy(m + ((o + 0x14u) & px21larga::kRam), &p, 4);
    
}
inline void diagQuadro(const uint8_t *m, uint32_t o, float escala, float dt, bool tique) {
    return;
}
} // namespace px21mundo
