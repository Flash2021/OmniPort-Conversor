// PX21 V81y: a hora do PC para o jogo e para as medidas.
#pragma once
#include <chrono>
#include <cstdint>
#include <atomic>
#include <cstdio>

// PX21 V80oq (5f, 8k): RELOGIO BARATO para os relatorios periodicos ("a cada 10 s"). Eles pediam a hora (clock_gettime, via
// vdso) em TODA chamada - alguns por pacote do GIF (44 milhoes no teste), por DMA ou por lote - so para ver se ja tinham
// passado 10 s; o perf mostrou o [vdso] com ~10% da thread do jogo. Aqui a hora em segundos e relida so a cada 64 chamadas
// da mesma thread (um relatorio pode sair alguns quadros mais tarde; nada do jogo depende disso). Linux: CLOCK_MONOTONIC_COARSE
// (le a hora guardada pelo nucleo, sem ler o contador da CPU); outros sistemas: steady_clock. Portavel: C++17.
#if defined(__linux__)
#include <time.h>
#endif

namespace px21relogio {

inline int64_t segundosAgora() {
#if defined(__linux__) && defined(CLOCK_MONOTONIC_COARSE)
    timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC_COARSE, &ts) == 0) return int64_t(ts.tv_sec);
#endif
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
// segundos (monotonicos), relidos a cada 64 chamadas da thread
inline int64_t segundos() {
    static thread_local uint32_t n = 0;
    static thread_local int64_t s = 0;
    if ((n++ & 63u) == 0u) s = segundosAgora();
    return s;
}

} // namespace px21relogio

// PX21 V80vh (etapa 17, parte do tempo): relogio do PC nas unidades do PS2, para o jogo ler a hora sem timers imitados.
// Portavel (std::chrono::steady_clock): o mesmo em Windows, Linux, macOS, Android e iOS.

namespace px21tempo {
// Nanossegundos desde a primeira consulta (origem fixa na primeira chamada; monotono).
inline uint64_t nanos() noexcept
{
    static const std::chrono::steady_clock::time_point origem = std::chrono::steady_clock::now();
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - origem).count());
}
// Ciclos do barramento do PS2 (147,456 MHz), a unidade do GetTimerSystemTime da libkernel. Conta em duas partes para nao estourar 64 bits.
inline uint64_t ciclosBarramento() noexcept
{
    const uint64_t ns = nanos();
    return (ns / 1000000u) * 147456u + ((ns % 1000000u) * 147456u) / 1000000u;
}
} // namespace px21tempo

// PX21 V80wf (etapa 13, itens 6 e 7): quanto tempo o jogo passa esperando o disco (todas as leituras de arquivo do jogo:
// setores direto para a RAM do EE/som e arquivos abertos pelo IOP). Sempre ligado (2 leituras de relogio por leitura de arquivo);
// relatorio no fim: se o total for pequeno, cache de som e pre-carregamento de fases nao trazem ganho.
namespace px21disco {
struct Contas { std::atomic<uint64_t> n{0}, bytes{0}, ns{0}, maiorNs{0}, lentas{0}; };
inline Contas &contas() { static Contas c; return c; }
struct Medida { // RAII: mede uma leitura
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now(); uint64_t b;
    explicit Medida(uint64_t bytes) : b(bytes) {}
    ~Medida() {
        const uint64_t d = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        Contas &c = contas(); c.n.fetch_add(1, std::memory_order_relaxed); c.bytes.fetch_add(b, std::memory_order_relaxed); c.ns.fetch_add(d, std::memory_order_relaxed);
        if (d > 8000000u) c.lentas.fetch_add(1, std::memory_order_relaxed); // mais que meio quadro a 60
        uint64_t m = c.maiorNs.load(std::memory_order_relaxed); while (d > m && !c.maiorNs.compare_exchange_weak(m, d)) {}
    }
};
inline void relatorio() {
    const Contas &c = contas();
    std::fprintf(stderr, "[PX21-DISCO-V80wf] leituras=%llu MB=%.1f tempo total=%.1f ms maior=%.2f ms acima de 8 ms=%llu\n", (unsigned long long)c.n.load(),
                 double(c.bytes.load()) / 1048576.0, double(c.ns.load()) / 1e6, double(c.maiorNs.load()) / 1e6, (unsigned long long)c.lentas.load());
}
} // namespace px21disco
