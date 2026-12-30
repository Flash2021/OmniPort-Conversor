// PX21 V80zm: REFLEX (menos atraso no controle com a geracao de quadros do DLSS). O renderizador registra a funcao; a thread do jogo a chama logo
// depois de cada troca de tela, antes de ler o controle do quadro seguinte. Sem placa NVIDIA: um teste de ponteiro nulo por quadro.
#pragma once
#include <atomic>
#include <cstdint>
namespace px21reflex {
using Funcao = void (*)(void *, uint64_t);
inline std::atomic<Funcao> &funcao() { static std::atomic<Funcao> f{nullptr}; return f; }
inline std::atomic<void *> &dono() { static std::atomic<void *> d{nullptr}; return d; }
inline void ligar(Funcao f, void *d) { if (f) { dono().store(d); funcao().store(f, std::memory_order_release); } else funcao().store(nullptr, std::memory_order_release); }
inline void inicio(uint64_t terminou) { if (const Funcao f = funcao().load(std::memory_order_acquire)) f(dono().load(), terminou); } // terminou = numero do quadro que acabou de sair do jogo
}
