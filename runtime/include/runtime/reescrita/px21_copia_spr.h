// PX21 V81y: copias entre a RAM e a area de trabalho rapida, feitas direto.
#pragma once
#include <algorithm>
#include <cstring>
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "runtime/reescrita/px21_spr_origem.h"
#include "ps2_runtime.h"

// PX21 V80vb (etapa 14): copia da RAM para o scratchpad feita direto pelo codigo do jogo (era o DMA do canal 9 montado nos
// registradores D_PCR/D_STAT/MADR/QWC/SADR/CHCR, ~412 mil por partida na luta, todas no skinning sub_0015F198). Mesmo resultado
// da copia do runtime (tryProcessScratchpadDma): memcpy com volta no fim dos 16 KB + origem anotada (skinning na GPU, V80pj).
// O aviso de fim (tratador DMAC da causa 9) so e dado se o jogo registrou um tratador para ela.
namespace px21sprdireto {
// madr = endereco na RAM, sadr = deslocamento no scratchpad (alinhado a 16), qwc = quadwords. false = fora da RAM (caminho antigo)
inline bool copiar(PS2Runtime *rt, uint32_t madr, uint32_t sadr, uint32_t qwc) {
    madr &= 0x7FFFFFF0u; sadr &= 0x3FF0u;
    const uint32_t bytes = (qwc & 0xFFFFu) * 16u;
    if (madr >= PS2_RAM_SIZE || bytes > PS2_RAM_SIZE - madr) return false;
    PS2Memory &mem = rt->memory();
    uint8_t *spr = mem.getScratchpad(); const uint8_t *ram = mem.getRDRAM();
    if (!spr || !ram) return false;
    uint32_t s = sadr, feito = 0;
    while (feito < bytes) {
        const uint32_t pedaco = std::min(bytes - feito, PS2_SCRATCHPAD_SIZE - s);
        std::memcpy(spr + s, ram + madr + feito, pedaco);
        px21sprorigem::anotar(s, madr + feito, pedaco);
        feito += pedaco; s = (s + pedaco) & (PS2_SCRATCHPAD_SIZE - 1u);
    }
    if (rt->eeScheduler().px21TemTratadorDmac(9u)) mem.px21AvisarDmac(9u);
    return true;
}
} // namespace px21sprdireto

// PX21 V80uf (etapa 19): as tres funcoes que levavam blocos entre a RAM e a area de trabalho rapida (16 KiB) pelo DMA agora copiam na hora.
namespace px21spr {
struct Copia { uint32_t qwc = 0, ram = 0, area = 0; };
inline Copia &c() { static Copia v; return v; } // so a thread do jogo
inline void copiar(uint8_t *m, PS2Runtime *rt, bool paraArea) {
    uint8_t *s = rt->memory().getScratchpad(); const Copia &v = c(); if (!s) return;
    uint32_t r = v.ram & 0x1FFFFF0u, a = v.area & 0x3FF0u, n = (v.qwc & 0xFFFFu) * 16u;
    while (n) { // a area de trabalho da a volta nos 16 KiB
        uint32_t k = n < 0x4000u - a ? n : 0x4000u - a;
        if (k > 0x2000000u - r) k = 0x2000000u - r;
        if (paraArea) std::memcpy(s + a, m + r, k); else std::memcpy(m + r, s + a, k);
        a = (a + k) & 0x3FF0u; r = (r + k) & 0x1FFFFF0u; n -= k;
    }
}
} // namespace px21spr
