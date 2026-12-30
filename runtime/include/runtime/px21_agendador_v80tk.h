// PX21 V80tk (etapa 10, parte 10g: agendador do EE como codigo de PC). Ver EeScheduler::checkpointDue.
// Antes, em CADA ponto seguro do EE (milhoes por segundo) o agendador somava os ciclos e ja chamava o relogio Count, os timers do EE
// (PS2Memory::advanceEeTimers) e o lote do IOP (PS2Runtime::advanceIopEeCycles). Agora o ponto seguro so soma o ciclo e compara com
// o "proximo ciclo que interessa" (menor entre: fim da fatia de tempo, limite do proximo timer, fim do lote do IOP). Os timers e o
// IOP guardam uma MARCA (ciclo do EE ate onde ja receberam) e recebem a diferenca de uma vez - a mesma soma que recebiam antes.
// Quem le um timer, o GIF_STAT ou chama o IOP absorve a diferenca antes (valor exato, como antes). Tudo na thread do jogo.
// PX21_AGENDADOR_SIMPLES=0 volta ao caminho antigo. Portavel (nada de SO/CPU).
#pragma once
#include <cstdint>

class PS2Memory;

namespace px21agendV80tk {
bool ligado() noexcept;                 // EeScheduler.cpp (le a variavel de ambiente uma vez)
inline const uint64_t *cicloEe = nullptr; // aponta para EeScheduler::m_eeCycle (so a thread do jogo escreve)
inline uint64_t marcaTimers = 0;        // ciclo do EE ate onde os timers ja receberam
inline uint64_t marcaIop = 0;           // ciclo do EE ate onde o lote do IOP ja recebeu
inline uint64_t proximo = 0;            // proximo ciclo em que o ponto seguro precisa do caminho lento (0 = ja)
inline uint64_t lentos = 0; // contadores (diagnostico PX21_DIAG_AGENDADOR=1)
inline bool rapido = false;             // V81q: ligado() guardado, para o ponto seguro feito no lugar da chamada
inline uint64_t agora() noexcept { return cicloEe ? *cicloEe : 0u; }
} // namespace px21agendV80tk

uint64_t px21CiclosAteTimerV80tk(PS2Memory &memoria) noexcept; // ps2_memory.cpp: ciclos ate os timers precisarem ser aplicados
uint64_t px21CiclosAteLoteIopV80tk() noexcept;                  // ps2_runtime.cpp: ciclos ate o lote do IOP precisar rodar
