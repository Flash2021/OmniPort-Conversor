// PX21 V81d (usuario 27/12/2026: "ou ela joga ele para tras ou empurra para frente sem necessidade"; "aplica em todas"). Medido na 33_06: correndo reto
// a 0,2 por quadro, ao cruzar a beirada do telhado o XLR8 era jogado 0,84 a mais de uma vez; igual com a logica original a 30, ou seja, e do jogo.
// A colisao com paredes (func_161B98) empurra a profundidade INTEIRA do contato num quadro. Vindo pela frente a profundidade e so o que o heroi andou
// contra a parede; cruzando por tras (borda de telhado, grade, escada) e quase o raio dele. A area de luta (ass_ForceInsideRegion) faz o mesmo ao ligar.
// Regra unica, para todas as fases e os dois jogadores: o empurrao horizontal nunca passa do que o heroi andou CONTRA ele mais uma folga pequena; o que
// sobra sai aos poucos nos quadros seguintes. Como o avanco contra a parede e sempre devolvido inteiro, ninguem atravessa nada a mais que no original.
// Inimigos e objetos nao mudam. PX21_EMPURRAO_SUAVE=0 volta ao original. So contas: portavel.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "runtime/reescrita/px21_tique_script.h"
namespace px21empurrao {
// PX21 V81f: o roteiro so anda no FIM dele, depois das colisoes; na hora do empurrao +0x240 ja e igual a posicao e o heroi parecia parado (a V81e nunca agia).
// O movimento de verdade e o que ele andou desde o fim da ultima colisao do tique anterior; vale para todas as colisoes do mesmo tique.
struct Andar { uint64_t idx = 0; float fim[2] = {}, m[2] = {}; bool sabe = false; };
inline Andar *andar() { static Andar a[2]; return a; }
inline void tiqueNovo(int k, const float *p) {
    Andar &A = andar()[k]; const uint64_t i = px21passo::leituras().load(std::memory_order_relaxed);
    if (i != A.idx) { A.sabe = A.idx && i > A.idx && i - A.idx <= 8u; A.m[0] = p[0] - A.fim[0]; A.m[1] = p[2] - A.fim[1]; A.idx = i; }
    A.fim[0] = p[0]; A.fim[1] = p[2];
}
struct Suave {
    uint8_t *ram; uint32_t ent; float folga; bool area; int quem = -1; float antes[3] = {}, m[2] = {};
    Suave(uint8_t *r, uint32_t e, float f, bool a) : ram(r), ent(e & 0x1FFFFFFu), folga(f), area(a) {
        if (!ent) return;
        px21tique::acharHerois(ram); quem = ent == px21tique::herois()[0] ? 0 : ent == px21tique::herois()[1] ? 1 : -1; if (quem < 0) return;
        float ini[3]; std::memcpy(antes, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); std::memcpy(ini, ram + ((ent + 0x240u) & 0x1FFFFFCu), 12);
        m[0] = antes[0] - ini[0]; m[1] = antes[2] - ini[2];
        if (!area) { tiqueNovo(quem, antes); const Andar &A = andar()[quem]; if (!A.sabe) { quem = -1; return; } m[0] = A.m[0]; m[1] = A.m[1]; } // V81f; sem historia: como no original
    }
    ~Suave() {
        if (quem < 0) return;
        aplicar(); if (!area) { float q[3]; std::memcpy(q, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); Andar &A = andar()[quem]; A.fim[0] = q[0]; A.fim[1] = q[2]; }
    }
    void aplicar() {
        static uint64_t saindo[2] = {0, 0}; // ate quando este heroi ainda esta saindo de uma parede (indice do controle)
        uint8_t *o = ram + ((ent + 0x1A0u) & 0x1FFFFFCu); float q[3]; std::memcpy(q, o, 12);
        const float dx = q[0] - antes[0], dz = q[2] - antes[2], d = std::sqrt(dx * dx + dz * dz), andou = std::sqrt(m[0] * m[0] + m[1] * m[1]);
        if (!(d > folga) || !(d < 12.0f) || !(andou < 6.0f)) return; // nada a suavizar; ou troca de lugar feita pelo jogo
        const uint64_t agora = px21passo::leituras().load(std::memory_order_relaxed); const bool jaSaindo = agora <= saindo[quem];
        if (!area && andou < 1e-4f && !jaSaindo) return; // heroi parado: quem se moveu foi a parede (porta, plataforma): empurra como no original
        const float nx = dx / d, nz = dz / d, contra = -(m[0] * nx + m[1] * nz), limite = folga + (contra > 0.0f ? contra : 0.0f);
        if (d <= limite) return;
        q[0] = antes[0] + nx * limite; q[2] = antes[2] + nz * limite; std::memcpy(o, q, 4); std::memcpy(o + 8, &q[2], 4); if (!area) saindo[quem] = agora + 4u;
    }
    Suave(const Suave &) = delete; Suave &operator=(const Suave &) = delete;
};
// PX21 V81e: quem joga o heroi na 33_06 e o PROPRIO ROTEIRO dele (medido vigiando a memoria): ass_MoveForward + ass_MoveUp + ass_RayCastTo procuram uma
// parede a frente, ass_ResetPosition volta ao lugar e, se achou, "posicao = posicao + empurrao" (0x186A88) aplica tudo de uma vez. A rotina e a mesma nos
// seis herois e nos dois jogadores. So a escrita que vem logo depois dessa volta e suavizada: renascer, cenas e portas usam a mesma 0x186A88 sem a volta.
struct Sonda { uint32_t ent = 0; uint64_t quando = 0; };
inline Sonda &sonda() { static Sonda s; return s; }
inline void voltou(const uint8_t *ram, uint32_t ent) { // ass_ResetPosition
    ent &= 0x1FFFFFFu; px21tique::acharHerois(ram); const int k = !ent ? -1 : ent == px21tique::herois()[0] ? 0 : ent == px21tique::herois()[1] ? 1 : -1; if (k < 0) return;
    float p[3]; std::memcpy(p, ram + ((ent + 0x210u) & 0x1FFFFFCu), 12); tiqueNovo(k, p); sonda() = {ent, px21passo::leituras().load(std::memory_order_relaxed)}; // V81f: +0x210 = o lugar para onde ele volta
}
inline uint32_t depoisDaSonda(const uint8_t *ram, uint32_t ent) { // 0x186A88: devolve o heroi se a escrita e a da sonda; 0 = nao mexer
    Sonda s = sonda(); sonda().ent = 0; ent &= 0x1FFFFFFu;
    return s.ent && s.ent == ent && s.quando == px21passo::leituras().load(std::memory_order_relaxed) && std::memcmp(ram + ((ent + 0x1A0u) & 0x1FFFFFCu), ram + ((ent + 0x210u) & 0x1FFFFFCu), 12) == 0 ? ent : 0u;
}
} // namespace px21empurrao
