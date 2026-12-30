// PX21 V81o: espera por sinal. O codigo original de varios jogos de PS2 espera em circulos ("enquanto o bit X da palavra Y estiver ligado"),
// gastando um nucleo inteiro. Aqui a tarefa dorme e o agendador a acorda quando os bits caem; quem baixa o sinal continua sendo o codigo
// original, e a condicao original e conferida de novo ao acordar. Generico: qualquer jogo, qualquer endereco (vai para biblioteca_generica_ps2).
// Medido na partida de 27/12/2026 (V81j): 97% do tempo da logica entre 13 e 59 s depois de abrir o jogo. PX21_ESPERA_SINAL=0 volta ao original.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "runtime/ee_scheduler.h"
#include "ps2_runtime.h"

namespace px21sinal {
inline constexpr uint32_t kTipo = 0x50583258u; // PX2X
inline uint64_t pedido(uint32_t endereco, uint32_t bits) { return (uint64_t(endereco & 0x1FFFFFFu) << 32) | bits; }
inline bool caiu(const uint8_t *ram, uint64_t p) {
    if (!ram) return false;
    uint32_t v; std::memcpy(&v, ram + uint32_t(p >> 32), 4); return (v & uint32_t(p)) == 0u;
}
// true = dormiu e o sinal mudou (conferir a condicao de novo); false = nao pode dormir aqui (segue o laco original)
inline bool esperar(PS2Runtime *rt, const uint8_t *ram, uint32_t endereco, uint32_t bits) {
    if (!rt->eeScheduler().isExecutingGuest()) return false;
    const uint64_t p = pedido(endereco, bits); if (caiu(ram, p)) return true;
    return rt->eeScheduler().px21EsperarExternoV80vp(EeWaitReason::External, kTipo, p);
}
} // namespace px21sinal
