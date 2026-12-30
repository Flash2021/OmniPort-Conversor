#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include "runtime/reescrita/px21_imagem_reserva.h"
#include "runtime/reescrita/px21_ritmo_quadros.h"
#include "runtime/reescrita/px21_passo_jogo.h"

// PX21 V81d (usuario 27/12/2026: "ainda esta ocorrendo a perca de frame" na 33_03). Registro: 229 imagens de 25 a 33 ms, todas com "batidas do jogo=2" e a CPU
// em media a 10 ms: o quadro que roda os roteiros (um sim, um nao) passava POUCO dos 16,7 ms, perdia a batida da tela e ficava parado ate a seguinte.
// Agora ele e mostrado assim que fica pronto (a mesma troca do jogo, func_14EB10); o quadro seguinte, mais leve, recupera o atraso. O tempo do jogo
// nao muda: cada quadro continua valendo um numero inteiro de batidas. So na luta e com limite de ate 60 (acima disso o relogio do PC ja troca na hora).
// Portavel: vale para todas as APIs. Arquivo proprio porque le enderecos deste jogo (a parte geral fica em px21_troca_tela.h).
// PX21 V81k: volta SO com a imagem de reserva ligada (px21_imagem_reserva.h). Sozinha, piorava (53 -> 117 repetidas): o quadro saia na hora, mas sem reserva
// ainda chegava tarde a tela. Partida do usuario na V81j: das 109 imagens lentas, 93 eram o jogo perdendo a batida por pouco, com a reserva ja na fila.
namespace px21atrasada {
inline bool vale() { return px21reserva::aMais() && !px21ritmo::ativo() && px21passo::batidasPedidas().load(std::memory_order_relaxed) >= 2; }
inline std::atomic<uint64_t> &ultima() { static std::atomic<uint64_t> v{0}; return v; } // batida da ultima troca atrasada
// quadro pronto que ja devia ter saido numa batida que passou? (as contas da rotina do VBlank, sub_0012E5F8, sem somar batida)
inline bool pronta(const uint8_t *ram) {
    int32_t flag, agora, antes, minimo;
    std::memcpy(&flag, ram + px21end::E_268548, 4); std::memcpy(&agora, ram + px21end::E_26854C, 4); std::memcpy(&antes, ram + px21end::E_268550, 4); std::memcpy(&minimo, ram + px21end::E_26855C, 4);
    return (flag & 6) == 6 && minimo > 0 && agora >= antes + minimo;
}
inline void anotar() { ultima().store(px21ritmo::vblanks().load(std::memory_order_relaxed), std::memory_order_relaxed); }
} // namespace px21atrasada
