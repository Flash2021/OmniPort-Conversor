// PX21 V80zzd (usuario 24/12/2026: "a parte que ela pisca ainda ocorre ... piscou muito quando fiquei batendo na colisao de uma porta").
// A contagem de golpes ("COMBO" + numero) e escrita pelo roteiro do jogador a cada quadro. Nos quadros em que o laco das entidades
// (sub_0018C8E8) pula o personagem (sub_00160CC0: parada curta do mundo) ou em que o roteiro nao chega a parte do texto, nada escrevia e ela
// sumia por um quadro. Aqui, depois de cada personagem, se a contagem dele nao foi escrita neste quadro mas foi ha menos de 0,2 s, a ultima e
// escrita de novo pela propria sub_0016D8D0. So com PX21_COMBO_PONTE=1 (a causa era outra: ver V80zzd na sub_00160D40); PX21_DIAG_COMBO=1 mostra cada falta e o motivo.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "runtime/reescrita/px21_chamada.h"
#include "runtime/reescrita/px21_tique_script.h"

namespace px21combo {
inline void ponte(uint8_t *m, R5900Context *ctx, PS2Runtime *rt, uint32_t ent, bool pulado) {
    auto &todos = px21tique::combos(); if (todos.empty()) return; // (custo zero sem contagem na tela)
    const auto it = todos.find(ent); if (it == todos.end()) return;
    px21tique::Combo &c = it->second; const uint64_t leitura = px21tique::leituras();
    if (c.visto == leitura) return; // ja escrita neste quadro
    const double idade = std::chrono::duration<double>(std::chrono::steady_clock::now() - c.quando).count();
    uint32_t reg; std::memcpy(&reg, m + ((ent + 0x1E8u) & 0x1FFFFFCu), 4);
    if (idade > 0.2 || reg != c.registro || c.v.size() < 2u) { todos.erase(it); return; }
    return;
    // como a repeticao da sub_00160D40: contexto proprio, copia do texto e pilha abaixo da atual
    // a repeticao nao renova a idade
}
} // namespace px21combo
