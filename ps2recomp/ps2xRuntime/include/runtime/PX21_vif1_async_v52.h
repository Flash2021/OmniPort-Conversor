#pragma once
// PX21 V52: VIF1 -> VU1 (geometria nativa) -> GIF -> frontend do GS numa
// thread propria, como no PS2 (a DMA e a VU1 trabalham enquanto o EE segue).
//
// O que o jogo enxerga nao muda: a cadeia de DMA ja e fotografada em
// chainData na escrita do CHCR (thread do jogo), e a conclusao (CHCR, QWC,
// D_STAT, causa do DMAC) continua marcada na mesma hora, como antes. So o
// EFEITO (memoria da VU1, vif1_regs, MSKPATH3, estado e desenho do GS) fica
// para a thread de trabalho, em ordem FIFO. Toda leitura ou escrita do jogo
// que observa esse efeito chama drain() antes: memoria da VU1, registradores
// GIF/VIF1, FIFOs, privilegiados do GS, DMA do GIF (canal 2) e da VIF1 para a
// memoria, stubs do libgraph e qualquer processPendingTransfers() externo.
// PX21_VIF1_ASYNC_V52=0 volta ao processamento na propria chamada.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

class Px21Vif1AsyncV52 {
public:
    enum Reason : unsigned {
        ReasonVu1Memory, ReasonGsPrivileged, ReasonGifVifRegister, ReasonFifo, ReasonGifDma,
        ReasonVif1FromMemory, ReasonLibgraph, ReasonExternalTransfers, ReasonSynchronousKick,
        ReasonReset, ReasonCount
    };

    static bool enabledByEnv() noexcept
    {
        return true;
    }

    Px21Vif1AsyncV52() : m_worker([this] { run(); })
    {
    }
    ~Px21Vif1AsyncV52()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stopping = true;
        }
        m_changed.notify_all();
        m_worker.join();
    }
    Px21Vif1AsyncV52(const Px21Vif1AsyncV52 &) = delete;
    Px21Vif1AsyncV52 &operator=(const Px21Vif1AsyncV52 &) = delete;

    [[nodiscard]] static bool onWorker() noexcept { return t_onWorker; }

    // Thread do jogo. Contrapressao: no maximo 256 lotes ou 64 MiB na fila.
    void post(std::function<void()> job, size_t bytes)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_changed.wait(lock, [&] { return m_jobs.size() < 256u && m_queuedBytes <= (64u << 20); });
        m_jobs.push_back({std::move(job), bytes});
        m_queuedBytes += bytes;
        
        m_maxQueued = std::max<uint64_t>(m_maxQueued, m_jobs.size() + (m_busy ? 1u : 0u));
        m_idle.store(false, std::memory_order_relaxed);
        lock.unlock();
        m_changed.notify_all();
        maybeReport();
    }

    // PX21 V59: sceDmaSend da VIF1 que nao esperou a fila (ver
    // PS2Memory::px21ProcessAfterDmaSendV59).
    void noteNoWaitV59() noexcept {  }
    // PX21 V67: sceDmaSend de VIF0/SPR sem esperar a fila (outros canais) e
    // contagem, por canal, dos envios que ainda esperam (indice (canal>>10)&63).
    void noteNoWaitOtherV67() noexcept {  }
    void noteSendWaitV67(uint32_t channelBase) noexcept
    {
        m_sendWaitV67[(channelBase >> 10) & 63u].fetch_add(1u, std::memory_order_relaxed);
    }

    // Espera a fila esvaziar (todos os efeitos aplicados). Na thread de
    // trabalho nao faz nada (o efeito ja esta sendo aplicado em ordem).
    void drain(unsigned reason)
    {
        if (t_onWorker)
            return;
        if (m_idle.load(std::memory_order_acquire))
        {
            rethrowFailure();
            return;
        }
        const auto start = std::chrono::steady_clock::now();
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            if (!m_jobs.empty() || m_busy)
            {
                m_changed.wait(lock, [&] { return m_jobs.empty() && !m_busy; });
                const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
                if (reason < ReasonCount)
                {
                    ++m_waits[reason];
                    m_waitNs[reason] += ns;
                }
            }
        }
        rethrowFailure();
        maybeReport();
    }

private:
    struct Job {
        std::function<void()> function;
        size_t bytes = 0;
    };

    void run()
    {
        t_onWorker = true;
        for (;;)
        {
            Job job;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_changed.wait(lock, [&] { return m_stopping || !m_jobs.empty(); });
                if (m_jobs.empty())
                    break; // Encerrando com a fila vazia.
                job = std::move(m_jobs.front());
                m_jobs.pop_front();
                m_queuedBytes -= job.bytes;
                m_busy = true;
            }
            m_changed.notify_all();
            const auto start = std::chrono::steady_clock::now();
            try
            {
                job.function();
            }
            catch (...)
            {
                // PX21 V80iz: o erro era guardado em silencio (o resto do lote se perdia e o catch do runtime o engolia na
                // espera seguinte); agora e mostrado no log
                static std::atomic<uint64_t> errosV80iz{0};
                const uint64_t n = errosV80iz.fetch_add(1, std::memory_order_relaxed) + 1u;
                if (n <= 40u || n % 1000u == 0u) {
                    try { throw; }
                    catch (const std::exception &e) { std::fprintf(stderr, "[PX21-VIF1-ASYNC-V80iz] erro na thread da VIF1 (n=%llu): %s\n", (unsigned long long)n, e.what()); }
                    catch (...) { std::fprintf(stderr, "[PX21-VIF1-ASYNC-V80iz] erro desconhecido na thread da VIF1 (n=%llu)\n", (unsigned long long)n); }
                }
                std::lock_guard<std::mutex> lock(m_mutex);
                if (!m_failure)
                    m_failure = std::current_exception();
            }
            const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_busy = false;

                if (m_jobs.empty())
                    m_idle.store(true, std::memory_order_release);
            }
            m_changed.notify_all();
        }
    }

    void rethrowFailure()
    {
        std::exception_ptr failure;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            failure = m_failure;
            m_failure = nullptr;
        }
        if (failure)
            std::rethrow_exception(failure); // Mesmo erro que o caminho sincrono teria lancado.
    }

    void maybeReport()
    {
        const auto now = std::chrono::steady_clock::now();
        if (now < m_nextReport)
            return;
        m_nextReport = now + std::chrono::seconds(10);
        
        std::lock_guard<std::mutex> lock(m_mutex);
        
    }

    static inline thread_local bool t_onWorker = false;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::deque<Job> m_jobs;
    size_t m_queuedBytes = 0;
    bool m_busy = false, m_stopping = false;
    std::atomic<bool> m_idle{true};

    std::array<std::atomic<uint64_t>, 64> m_sendWaitV67{};
    std::exception_ptr m_failure;
    uint64_t m_maxQueued = 0;
    std::array<uint64_t, ReasonCount> m_waits{}, m_waitNs{};
    std::chrono::steady_clock::time_point m_nextReport = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    std::thread m_worker; // Por ultimo: so comeca depois de todo o estado acima existir.
};
