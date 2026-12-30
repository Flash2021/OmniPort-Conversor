// PX21 V80pj (etapa 18/19, skinning na GPU): ORIGEM NA RAM DE CADA PEDACO LEVADO AO SCRATCHPAD. O jogo leva dados da RAM ao SPR por
// DMA (canal 0x1000D400, copiado na hora em PS2Memory::tryProcessScratchpadDma). Aqui fica anotado, por endereco de destino no
// SPR (16 KB / 16 B = 1024 QW), de onde na RAM veio cada QW da ULTIMA transferencia que o escreveu. Quem processa dados no SPR
// (ex.: o laco do skinning) sabe a que bytes da RAM eles correspondem (a malha na pose fixa, para guardar na placa por endereco).
// Custo: um laco de qwc escritas de 4 bytes por transferencia (so a thread do jogo). Portavel: so C++17.
#pragma once
#include <cstdint>

namespace px21sprorigem {

struct Mapa { uint32_t origem[1024] = {}; }; // por QW do SPR: endereco na RAM + 1 (0 = desconhecido)
inline Mapa &mapa() { static Mapa m; return m; }

// sadr = deslocamento no SPR (bytes, alinhado a 16), ram = deslocamento na RAM, bytes = tamanho
inline void anotar(uint32_t sadr, uint32_t ram, uint32_t bytes) {
    Mapa &m = mapa();
    for (uint32_t i = 0; i < bytes; i += 16u) m.origem[((sadr + i) >> 4) & 1023u] = ram + i + 1u;
}
// endereco na RAM do QW do SPR em 'sadr', ou ~0u se desconhecido
inline uint32_t origem(uint32_t sadr) { const uint32_t v = mapa().origem[(sadr >> 4) & 1023u]; return v ? v - 1u : ~0u; }
// true se [sadr, sadr+bytes) veio de um trecho CONTINUO da RAM (devolve o inicio)
inline bool continuo(uint32_t sadr, uint32_t bytes, uint32_t &ram) {
    const uint32_t a = origem(sadr);
    if (a == ~0u) return false;
    for (uint32_t i = 16u; i < bytes; i += 16u) if (origem(sadr + i) != a + i) return false;
    ram = a; return true;
}

} // namespace px21sprorigem
