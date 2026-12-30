#pragma once
// PX21 V80zzd (usuario 25/12/2026: "estou achando que nao esta aplicando in game"): a opcao "Logica a 60" so era lida quando o roteiro
// da fase chamava 0x173B00 (batidas por quadro, 0x268558) e 0x173AA0 (passo de dois objetos da cena). Trocada no meio da fase, a
// imagem ia para 30 e a logica seguia a 60. Aqui o inicio de cada quadro do jogo (sub_0018C8E8) confere a escolha e refaz as duas
// gravacoes. PX21_LOGICA_NA_HORA=0 volta ao antigo. Portavel (C++17).
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "runtime/reescrita/px21_menu.h"
#include "runtime/reescrita/px21_passo_jogo.h"
namespace px21logica {
struct Cena { uint32_t obj = 0; int pedidas = 0; };
inline Cena &cena() { static Cena c; return c; } // so a thread do jogo
inline void lembrarCena(uint32_t obj, int pedidas) { cena() = {obj, pedidas}; }
inline void aplicar(uint8_t *ram) {
    const int pedidas = px21passo::batidasPedidas().load(std::memory_order_relaxed), usadas = px21passo::batidasUsadas().load(std::memory_order_relaxed);
    if (pedidas != 2) return; // menus (1): nada a trocar
    const int quer = px21menu::logica60() ? 1 : pedidas;
    if (quer == usadas) return;
    std::memcpy(ram + px21end::E_268558, &quer, 4);
    px21passo::batidasUsadas().store(quer, std::memory_order_relaxed);
    // passo dos dois objetos da cena = base (+0xC) x batidas (+0x3C). So mexe se o valor de agora e exatamente o do ritmo anterior:
    // cena que ja saiu da memoria nao e tocada.
     const Cena c = cena();
    auto valido = [](uint32_t p) { return p >= 0x100000u && p < 0x1FFFE00u && !(p & 3u); };
    if (c.pedidas == pedidas && valido(c.obj)) for (uint32_t d : {0x13Cu, 0x140u}) {
        uint32_t o = 0; std::memcpy(&o, ram + c.obj + d, 4); if (!valido(o)) continue;
        float base = 0.0f, passo = 0.0f; std::memcpy(&base, ram + o + 0xCu, 4); std::memcpy(&passo, ram + o + 0x3Cu, 4);
        if (!(base > 0.0f) || passo != base * float(usadas)) continue;
        passo = base * float(quer); std::memcpy(ram + o + 0x3Cu, &passo, 4); 
    }
}
} // namespace px21logica
