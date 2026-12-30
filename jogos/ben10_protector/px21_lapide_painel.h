// PX21 V81x: o painel de bater espera a lapide sair de cima dele (41_03 e 41_06; defeito do jogo original).
// O piso avisa a lapide ("Statue") e o painel ("GroundPuzzleSwitch") no mesmo passo: a lapide comeca a se arrastar e o painel ja sobe
// por dentro dela. O roteiro do painel, depois do aviso, para um passo (+0x7AC) antes de subir: enquanto houver lapide se arrastando
// por perto ele repete essa parada. Os avisos continuam sendo lidos; se o jogador sair do piso antes, o painel nem sobe.
// V82d: estados do painel medidos no jogo (41_03): 1 = no alto ou subindo, 2 = escondido. Antes estavam trocados e a espera nunca agia.
// O painel anda antes da lapide no mesmo passo: com a lapide ainda fechada ele espera uns passos para ver se ela vai sair.
#pragma once
#include <cstdint>
#include <cstring>
#include <unordered_map>
namespace px21lapide {
constexpr uint32_t kPainel = 0xE16E3ED8u, kLapide = 0x454E0E01u; // identificacao dos roteiros (registro +0x10)
constexpr uint32_t kParada = 0x7ACu, kDepois = 0x7B0u, kEscondido = 0x798u; // painel: a parada, a volta dela e o laco de "escondido"
constexpr uint32_t kArrasta = 0x174u;      // lapide: laco da animacao de abrir
constexpr uint32_t kFechada = 0x10Cu;      // lapide: parada, fechada, esperando o aviso do piso
constexpr int kAviso = 4;                  // passos de espera pela lapide fechada (o aviso chega no passo seguinte)
constexpr uint32_t kPausa = 0x47FFFF00u;   // instrucao "ate o proximo passo"
constexpr float kPerto = 15.0f;            // so a lapide junto do painel
constexpr int kMaximo = 180;               // seguranca: nunca segura mais de 6 s (30 passos por segundo)
inline uint32_t ler(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & 0x1FFFFFCu), 4); return v; }
inline void gravar(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & 0x1FFFFFCu), &v, 4); }
inline uint32_t roteiro(const uint8_t *m, uint32_t ent) { const uint32_t r = ler(m, ent + 0x1E8u) & 0x1FFFFFFu; return r >= 0x100000u && r < 0x1FFFF00u ? ler(m, r + 0x10u) : 0u; }
inline uint32_t onde(const uint8_t *m, uint32_t ent) { return (ler(m, ent + 0x1F0u) & 0x1FFFFFFu) - (ler(m, ler(m, ent + 0x1E8u) + 0xCu) & 0x1FFFFFFu); }
// roda = o roteiro da entidade vai andar neste passo; devolve o mesmo valor
inline bool antes(bool roda, uint8_t *m, uint32_t ent) {
    if (!roda || !ent) return roda;
    const uint32_t h = roteiro(m, ent); if (h != kPainel && h != kLapide) return true;
    static std::unordered_map<uint32_t, int> lapides, espera; // so o laco do jogo usa
    if (h == kLapide) { lapides[ent] = 1; return true; }
    const uint32_t vars = ler(m, ent + 0x1F8u), pc = ler(m, ent + 0x1F0u); int &n = espera[ent];
    if (onde(m, ent) != kDepois || ler(m, pc - 4u) != kPausa) { n = 0; return true; }
    const uint32_t estado = ler(m, vars + 4u * 0x1Eu); // 1 = subir, 2 = escondido
    if (n > 0 && estado == 2u) { gravar(m, ent + 0x1F0u, pc - kDepois + kEscondido); n = 0; return true; } // desistiu antes de subir: segue escondido, sem animacao
    if (estado != 1u || n >= kMaximo) { n = 0; return true; }
    float p[3]; std::memcpy(p, m + ((ent + 0x1A0u) & 0x1FFFFFCu), 12);
    for (auto it = lapides.begin(); it != lapides.end();) {
        if (roteiro(m, it->first) != kLapide) { it = lapides.erase(it); continue; } // saiu da fase
        float q[3]; std::memcpy(q, m + ((it->first + 0x1A0u) & 0x1FFFFFCu), 12);
        const float x = q[0] - p[0], y = q[1] - p[1], z = q[2] - p[2], d2 = x * x + y * y + z * z;
        const uint32_t la = onde(m, it->first);
        if ((la == kArrasta || (la == kFechada && n < kAviso)) && d2 < kPerto * kPerto) {
            ++n;
            gravar(m, ent + 0x1F0u, pc - 4u); return true;
        }
        ++it;
    }
    n = 0;
    return true;
}
} // namespace px21lapide
