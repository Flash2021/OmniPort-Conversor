// PX21 V82a: o passo do jogo, visto pela leitura do controle da porta 0 (o jogo le uma vez por quadro dele). Antes morava junto da gravacao do controle
// (px21_roteiro_pad.h) e a contagem so andava gravando ou repetindo: sem isso a correcao do empurrao na parede (px21_empurrao_suave.h) nunca agia.
// Portavel: so C++17.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
namespace px21passo {
// V80rr: batidas por quadro que o JOGO pediu (sub_00173B00) e as que esta usando (a logica a 60 pede 2 e roda com 1)
inline std::atomic<int> &batidasPedidas() { static std::atomic<int> v{1}; return v; }
inline std::atomic<int> &batidasUsadas() { static std::atomic<int> v{1}; return v; }
// V80rx: o relogio do PC esta mandando as trocas de tela (acima de 60)? (gravado pelo agendador, px21_ritmo_quadros.h)
inline std::atomic<bool> &ritmoAcima() { static std::atomic<bool> v{false}; return v; }
// V80rx: a ultima leitura do controle teve tique dos roteiros? (gravado por px21tique::aoLerControle)
inline std::atomic<bool> &tiqueAnterior() { static std::atomic<bool> v{true}; return v; }
// leituras do controle no ritmo ORIGINAL do jogo (30 ou 60 por segundo, seja qual for o FPS): vale como relogio da logica
inline std::atomic<uint64_t> &leituras() { static std::atomic<uint64_t> v{0}; return v; }
// a cada leitura da porta 0, na thread do jogo
inline void ler() {
    static uint64_t meios = 0; // meias leituras: com a logica a 60 na luta o jogo le 2x mais
    const int pedidas = std::max(1, batidasPedidas().load(std::memory_order_relaxed)), usadas = std::max(1, batidasUsadas().load(std::memory_order_relaxed));
    leituras().store(meios / 2u, std::memory_order_relaxed);
    if (ritmoAcima().load(std::memory_order_relaxed) && usadas < pedidas) { if (tiqueAnterior().load(std::memory_order_relaxed)) meios += 2u; } // V80rx: anda no tique
    else meios += usadas < pedidas ? 1u : 2u;
}
} // namespace px21passo
