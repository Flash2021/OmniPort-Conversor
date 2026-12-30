#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/ee_scheduler.h"
#include "runtime/px21_agendador_v80tk.h" // PX21 V80tk

#include "ps2_log.h"
#include "ps2_runtime_macros.h"
#include "PX21_native_wait_v7.h"
#include "runtime/reescrita/px21_espera_sinal.h" // PX21 V81o
#include "B10OR_native_movie_wait_v31.h"
#include "runtime/diagnostics/PerformanceCounters.h"
#include "runtime/reescrita/px21_ritmo_quadros.h" // PX21 V80rx
#include "runtime/reescrita/px21_troca_tela.h"
#include "runtime/reescrita/px21_troca_atrasada.h"

#include <algorithm>
#include <chrono>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
#include <exception>
#include "runtime/reescrita/px21_fibra.h" // PX21 V80vi



namespace
{
    constexpr int KE_OK = 0;
    constexpr int KE_ERROR = -1;
    constexpr int KE_ILLEGAL_PRIORITY = -403;
    constexpr int KE_ILLEGAL_THID = -406;
    constexpr int KE_UNKNOWN_THID = -407;
    constexpr int KE_UNKNOWN_SEMID = -408;
    constexpr int KE_UNKNOWN_EVFID = -409;
    constexpr int KE_DORMANT = -413;
    constexpr int KE_NOT_DORMANT = -414;
    constexpr int KE_NOT_SUSPEND = -415;
    constexpr int KE_NOT_WAIT = -416;
    constexpr int KE_RELEASE_WAIT = -418;
    constexpr int KE_SEMA_ZERO = -419;
    constexpr int KE_SEMA_OVF = -420;
    constexpr int KE_EVF_COND = -421;
    constexpr int KE_WAIT_DELETE = -425;

    constexpr uint32_t WEF_OR = 0x01u;
    constexpr uint32_t WEF_CLEAR = 0x10u;
    constexpr uint32_t WEF_CLEAR_ALL = 0x20u;
    constexpr auto kVBlankPeriod = std::chrono::microseconds(16667);
    constexpr auto kVBlankDuration = std::chrono::microseconds(500);
    constexpr uint64_t kAlarmTickMicroseconds = 64u;
    constexpr uint32_t kDebugPublishDispatchInterval = 4096u;

    constexpr uint64_t microsecondsToEeCycles(uint64_t microseconds)
    {
        return (microseconds * EeScheduler::kEeClockHz + 999999ull) / 1000000ull;
    }

    std::chrono::nanoseconds eeCyclesToHostDuration(uint64_t cycles)
    {
        constexpr uint64_t kNanosecondsPerSecond = 1000000000ull;
        const uint64_t wholeSeconds = cycles / EeScheduler::kEeClockHz;
        const uint64_t remainingCycles = cycles % EeScheduler::kEeClockHz;
        const uint64_t remainingNanoseconds = (remainingCycles * kNanosecondsPerSecond + EeScheduler::kEeClockHz - 1u) / EeScheduler::kEeClockHz;
        return std::chrono::seconds(wholeSeconds) + std::chrono::nanoseconds(remainingNanoseconds);
    }

    constexpr uint64_t kVBlankPeriodCycles = microsecondsToEeCycles(16667u);
    constexpr uint64_t kVBlankDurationCycles = microsecondsToEeCycles(500u);
    constexpr uint64_t kAlarmTickCycles = microsecondsToEeCycles(kAlarmTickMicroseconds);

    // PX21 V57: a VBlank seguinte era marcada em "VBlank anterior + 16,667 ms"
    // em cadeia absoluta. Depois de um trecho em que o relogio emulado ficou
    // para tras (CG de abertura a 50%: ~11 s de atraso), todas as VBlanks
    // atrasadas disparavam em seguida e o jogo corria a ~170% ate pagar a
    // divida: menu com poucos quadros e musica acelerada. Agora, se a VBlank
    // chegou mais de um periodo atrasada, a cadeia e reancorada no relogio
    // real (o atraso e perdoado, como num console que nunca "corre atras").
    // Atrasos menores que um periodo seguem a cadeia exata de antes.
    // PX21_VBLANK_NO_CATCHUP_V57=0 volta a cobrar o atraso.
    bool px21VblankNoCatchupV57()
    {
        return true;
    }

    template <typename Map>
    int allocatePositiveId(int &nextId, const Map &objects)
    {
        const int first = std::max(1, nextId);
        int candidate = first;
        do
        {
            if (!objects.contains(candidate))
            {
                nextId = (candidate == std::numeric_limits<int>::max()) ? 1 : candidate + 1;
                return candidate;
            }
            candidate = (candidate == std::numeric_limits<int>::max()) ? 1 : candidate + 1;
        } while (candidate != first);
        return 0;
    }
}

EeScheduler::EeScheduler(PS2Runtime &runtime)
    : m_runtime(runtime)
{
}

EeScheduler::~EeScheduler()
{
    requestStop();
}

void EeScheduler::reset(uint8_t *rdram, const R5900Context &mainContext)
{
    m_executorThread = std::this_thread::get_id();
    m_rdram = rdram;
    m_readyQueues = {};
    m_threads.clear();
    m_semaphores.clear();
    m_eventFlags.clear();
    m_alarms.clear();
    m_intcHandlers.clear();
    m_dmacHandlers.clear();
    m_nextThreadId = kFirstThreadId;
    m_nextInvocationThreadId = -1;
    m_nextSemaphoreId = 1;
    m_nextEventFlagId = 1;
    m_nextAlarmId = 1;
    m_nextIntcHandlerId = 1;
    m_nextDmacHandlerId = 1;
    m_intcHeadOrder = 0;
    m_intcTailOrder = 1000;
    m_dmacHeadOrder = 0;
    m_dmacTailOrder = 1000;
    m_enabledIntcMask = 0xFFFFFFFFu;
    m_enabledDmacMask = 0xFFFFFFFFu;
    m_currentThreadId = 0;
    m_rescheduleRequested = false;
    m_timeSliceExpired = false;
    m_insideInterrupt = false;
    m_pendingEeTimerInterrupts = 0u;
    m_eeCycle = 0u;
    px21agendV80tk::cicloEe = &m_eeCycle; // PX21 V80tk
    px21agendV80tk::rapido = px21agendV80tk::ligado(); g_px21Ee = this; // PX21 V81q
    px21agendV80tk::marcaTimers = px21agendV80tk::marcaIop = px21agendV80tk::proximo = 0u;
    px21CostsV9::activate();
    m_cop0Count = mainContext.cop0_count;
    m_cop0CountBase = mainContext.cop0_count;
    m_cop0ClockEpoch = std::chrono::steady_clock::now();
    m_sliceEndCycle = kDefaultTimeSliceCycles;
    m_stopRequested.store(false, std::memory_order_release);
    m_checkpointPending.store(false, std::memory_order_release);
    m_debugPublishCountdown = 0u;
    {
        std::lock_guard lock(m_eventMutex);
        m_events.clear();
        m_deadlines.clear();
        m_pendingInvocations.clear();
    }
    m_eventSequence = 0;
    m_invocationSequence = 0;
    m_vsyncTick = 0;
    m_vsyncFlagAddress = 0;
    m_vsyncTickAddress = 0;
    m_gsVSyncCallback = 0;
    m_gsVSyncCallbackGp = 0;
    m_gsVSyncCallbackSp = 0;
    m_runtime.memory().gs().vsyncTick.store(0u, std::memory_order_release);
    m_runtime.memory().resetEeTimers();

    GuestThread main{};
    main.id = kMainThreadId;
    main.context = mainContext;
    main.entry = mainContext.pc;
    // $sp is live execution state, not the stable initial stack descriptor
    // returned by ReferThreadStatus. SetupThread records that metadata.
    main.stack = 0u;
    main.gp = getRegU32(&mainContext, 28);
    main.initialPriority = 0;
    main.currentPriority = 0;
    main.status = EeThreadStatus::Ready;
    m_threads.emplace(main.id, std::move(main));
    m_readyQueues[0].push_back(kMainThreadId);
    m_vblankPaceCycleV60 = m_eeCycle + kVBlankPeriodCycles;
    m_vblankPaceHostV60 = std::chrono::steady_clock::now() + kVBlankPeriod;
    scheduleEvent(m_vblankPaceCycleV60, m_vblankPaceHostV60,
                  EeEvent{EeEventType::VBlankStart, 0, 0});
    // PX21 V80rx (etapa 10f): relogio do ritmo de quadros do PC (confere a cada 0,5 ms; so age na luta acima de 60)
    scheduleEvent(m_eeCycle + microsecondsToEeCycles(500u), std::chrono::steady_clock::now() + std::chrono::microseconds(500),
                  EeEvent{EeEventType::Px21Quadro, 0, 0});
    publishSnapshot();
}

// PX21 V80vi (etapa 17): fibras. Cada "atividade" (a thread, ou uma chamada de interrupcao dela) roda numa fibra propria; o laco do
// agendador troca para ela e ela volta quando a funcao retorna (ou desmancha por excecao) ou quando PAUSA no meio (ponto seguro,
// semaforo, flag, sleep). Na volta de uma pausa a thread segue exatamente onde estava, sem precisar dos rotulos de retomada.
static int px21OrigemV80vo = 0; // PX21 V80vo: ultimo throw (1..5)
namespace px21fibrasV80vi {
enum Estado : int { Livre, Rodando, Pausada, Retornou, Morta };
struct Atividade
{
    px21fibra::Fibra *fibra = nullptr;
    Estado estado = Livre;
    PS2Runtime::RecompiledFunction fn = nullptr;
    uint8_t *rdram = nullptr;
    R5900Context *ctx = nullptr;
    PS2Runtime *rt = nullptr;
    std::exception_ptr erro;
};
bool ligado() noexcept { static const bool v = [] { const char *e = PX21_CHAVE("PX21_FIBRAS"); return !(e && e[0] == '0'); }(); return v; }
px21fibra::Fibra *agendador = nullptr;
Atividade *atual = nullptr; // a atividade que roda agora (nullptr = o proprio agendador)
std::vector<Atividade *> reserva;
std::vector<Atividade *> aDevolver; // soltas enquanto rodavam (thread que terminou): voltam a reserva na volta ao agendador
uint64_t criadas = 0, trocas = 0, pausas = 0, descartadas = 0;
uint64_t saidasExcecao = 0;
// PX21 V80vo: origem das saidas por excecao (ponto do throw, pc do jogo)
std::unordered_map<uint64_t, uint64_t> origens;
std::unordered_map<uint32_t, uint64_t> retornosPc; // PX21 V80vq: voltas ao agendador com pc != 0 (retorno antecipado), por pc
const char *const nomesOrigem[6] = {"?", "exitCurrent", "transferIfRequested", "invokeCurrent", "invokeCurrentSequence", "blockCurrent"}; // PX21 V80vl: saidas que ainda desmancham a pilha; threads terminadas dentro da fibra
constexpr size_t kPilha = size_t(8) << 20; // como a thread do EE (8 MB; so as paginas usadas ocupam memoria)
void corpo(void *p)
{
    Atividade *a = static_cast<Atividade *>(p);
    for (;;)
    {
        try { a->fn(a->rdram, a->ctx, a->rt); }
        catch (const EeDispatcherTransfer &) {  ++origens[(uint64_t(px21OrigemV80vo) << 32) | (a->ctx ? a->ctx->pc : 0u)]; px21OrigemV80vo = 0; } // saida rara: retoma pelo pc, como antes (V80vl: contada)
        catch (...) { a->erro = std::current_exception(); }
        if (a->ctx && a->ctx->pc != 0u) ++retornosPc[a->ctx->pc]; // PX21 V80vq
        a->estado = Retornou;
        atual = nullptr;
        px21fibra::trocar(a->fibra, agendador);
    }
}
Atividade *pegar()
{
    if (!agendador) agendador = px21fibra::daThreadAtual();
    if (!reserva.empty()) { Atividade *a = reserva.back(); reserva.pop_back(); a->estado = Livre; return a; }
    Atividade *a = new Atividade;
    a->fibra = px21fibra::criar(kPilha, corpo, a);
    ++criadas;
    return a;
}
void devolver(void *&slot)
{
    if (!slot) return;
    Atividade *a = static_cast<Atividade *>(slot);
    slot = nullptr;
    if (a == atual) { aDevolver.push_back(a); return; }
    if (a->estado == Pausada) { ++descartadas; px21fibra::destruir(a->fibra); delete a; return; } // thread terminada parada no meio
    a->estado = Livre; a->erro = nullptr; reserva.push_back(a);
}
bool pausada(void *slot) noexcept { return slot && static_cast<Atividade *>(slot)->estado == Pausada; }
void executar(void *&slot, PS2Runtime::RecompiledFunction fn, uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (!slot) slot = pegar();
    Atividade *a = static_cast<Atividade *>(slot);
    if (a->estado != Pausada) { a->fn = fn; a->rdram = rdram; a->ctx = ctx; a->rt = rt; }
    a->estado = Rodando;
    atual = a;
    ++trocas;
    px21fibra::trocar(agendador, a->fibra);
    atual = nullptr;
    if (a->estado == Morta) // PX21 V80vl: a thread terminou dentro da fibra; a pilha dela e jogada fora (nao roda mais)
    {
        aDevolver.erase(std::remove(aDevolver.begin(), aDevolver.end(), a), aDevolver.end());
        if (slot == static_cast<void *>(a)) slot = nullptr;
        px21fibra::destruir(a->fibra); delete a; 
        return;
    }
    for (Atividade *d : aDevolver) if (d->estado != Rodando && d->estado != Pausada) { d->estado = Livre; d->erro = nullptr; reserva.push_back(d); }
    aDevolver.erase(std::remove_if(aDevolver.begin(), aDevolver.end(), [](Atividade *d) { return d->estado == Livre; }), aDevolver.end());
    if (a->erro) { auto e = a->erro; a->erro = nullptr; std::rethrow_exception(e); }
}
// Dentro de uma atividade: volta ao agendador; retorna true quando a atividade for retomada. Fora (agendador): false.
// PX21 V80vl: a atividade atual termina (fim de thread): volta ao agendador e nunca mais e retomada.
[[noreturn]] void morrer()
{
    Atividade *a = atual;
    a->estado = Morta;
    atual = nullptr;
    px21fibra::trocar(a->fibra, agendador);
    std::abort();
}
bool pausar()
{
    Atividade *a = atual;
    if (!a) return false;
    a->estado = Pausada;
    atual = nullptr;
    ++pausas;
    px21fibra::trocar(a->fibra, agendador);
    return true;
}
} // namespace px21fibrasV80vi

bool px21FibrasLigadasV80vi() noexcept { return px21fibrasV80vi::ligado(); }
bool px21RelogioPcV80vi() noexcept { return true; }
void px21FibrasRelatorioV80vi()
{
    namespace F = px21fibrasV80vi;
    { // PX21 V80vq: retornos antecipados (o item 17 so com zero)
        std::vector<std::pair<uint32_t, uint64_t>> o(F::retornosPc.begin(), F::retornosPc.end());
        uint64_t tot = 0; for (const auto &x : o) tot += x.second;
        std::sort(o.begin(), o.end(), [](const auto &x, const auto &y) { return x.second > y.second; });
        std::fprintf(stderr, "[PX21-RETORNO-V80vq] retornos antecipados=%llu pcs=%zu\n", (unsigned long long)tot, o.size());
        for (size_t i = 0; i < o.size() && i < 12u; ++i)
            std::fprintf(stderr, "[PX21-RETORNO-V80vq] pc=0x%08X vezes=%llu\n", o[i].first, (unsigned long long)o[i].second);
    }
    { // PX21 V80vo: as 12 maiores origens
        std::vector<std::pair<uint64_t, uint64_t>> o(F::origens.begin(), F::origens.end());
        std::sort(o.begin(), o.end(), [](const auto &x, const auto &y) { return x.second > y.second; });
    }
}
namespace {
inline void *&px21SlotV80vi(GuestThread &t) { return t.invocations.empty() ? t.px21Fibra : t.invocations.back().px21Fibra; }
}

// PX21 V80vi (tempo 3): thread de relogio. Dorme ate o proximo prazo (hora do PC) e levanta a flag do ponto seguro; o EE trata o evento
// no proximo ponto seguro (ou acorda da espera). Reavisa a cada 0,25 ms enquanto o prazo continuar vencido e nao tratado.
void EeScheduler::px21RelogioV80vi()
{
    std::unique_lock<std::mutex> l(m_px21RelogioMutexV80vi);
    while (!m_stopRequested.load(std::memory_order_acquire))
    {
        const int64_t p = m_px21ProximaHoraV80vi.load(std::memory_order_acquire);
        if (p == INT64_MAX) { m_px21RelogioCvV80vi.wait_for(l, std::chrono::milliseconds(5)); continue; }
        const auto prazo = std::chrono::steady_clock::time_point(std::chrono::nanoseconds(p));
        if (std::chrono::steady_clock::now() < prazo) { m_px21RelogioCvV80vi.wait_until(l, prazo); continue; }
        m_checkpointPending.store(true, std::memory_order_release);
        m_eventCv.notify_one();
        m_px21RelogioCvV80vi.wait_for(l, std::chrono::microseconds(250));
    }
}

void EeScheduler::run()
{
    assertExecutor();
    m_running.store(true, std::memory_order_release);
    if (px21RelogioPcV80vi() && !m_px21RelogioLigadoV80vi) // PX21 V80vi: thread de relogio (solta: o programa sai com _Exit)
    {
        m_px21RelogioLigadoV80vi = true;
        std::thread([this] { px21RelogioV80vi(); }).detach();
    }

    while (!m_stopRequested.load(std::memory_order_acquire))
    {
        processPendingEvents();
        if (m_stopRequested.load(std::memory_order_acquire))
        {
            break;
        }

        if (m_currentThreadId == 0)
        {
            GuestThread *next = selectReady();
            if (!next && m_pendingInvocations.empty())
            {
                copyMainContextToRuntime();
                publishIdleDebugContext();
                publishSnapshot();
                waitForEvent();
                continue;
            }
            if (next)
            {
                makeRunning(*next);
            }
            else
            {
                GuestThread *owner = &acquireInvocationThread();
                GuestInvocation invocation = std::move(m_pendingInvocations.front());
                m_pendingInvocations.pop_front();
                owner->status = EeThreadStatus::Running;
                m_currentThreadId = owner->id;
                renewTimeSlice();
                if (getRegU32(&invocation.context, 29) == 0u)
                {
                    SET_GPR_U32(&invocation.context, 29, invocationStackTop());
                }
                owner->invocations.push_back(std::move(invocation));
            }
        }

        GuestThread *running = currentThread();
        assert(running != nullptr);
        if (running->resumeCompletion)
        {
            auto completion = std::move(running->resumeCompletion);
            running->resumeCompletion = {};
            try
            {
                completion(running->activeContext());
            }
            catch (const EeDispatcherTransfer &)
            {
            }
            if (m_currentThreadId == 0)
            {
                continue;
            }
        }
        R5900Context &context = running->activeContext();
        // BEN10-CG-CLOCK-V4: Count is a shared hardware clock, not a saved
        // per-thread timer. Publish it on every dispatch, including resumed
        // parents and IOP/SIF callbacks. The native BinkWait reads this field.
        if (lazyCop0CountV68())
            refreshCop0CountV68(); // PX21 V68
        context.cop0_count = m_cop0Count;
        if (m_debugPublishCountdown == 0u)
        {
            copyMainContextToRuntime();
            publishSnapshot();
            m_debugPublishCountdown = kDebugPublishDispatchInterval - 1u;
        }
        else
        {
            --m_debugPublishCountdown;
        }

        publishDebugContext(context);

        PS2Runtime::RecompiledFunction function = nullptr;
        // PX21 V80vi: atividade parada no meio (pausa na fibra): retoma direto, sem procurar funcao pelo pc (o pc dela e o do meio).
        // Uma interrupcao pendente ainda entra antes (ela ganha a propria fibra).
        if (px21fibrasV80vi::ligado() && px21fibrasV80vi::pausada(px21SlotV80vi(*running)) &&
            !(!m_pendingInvocations.empty() && running->invocations.empty()))
            goto px21RetomarV80vi;

        if (context.pc == 0u)
        {
            if (!running->invocations.empty())
            {
                GuestInvocation completed = std::move(running->invocations.back());
                running->invocations.pop_back();
                px21fibrasV80vi::devolver(completed.px21Fibra); // PX21 V80vi
                if (completed.onComplete)
                {
                    try
                    {
                        completed.onComplete(completed.context, running->activeContext());
                    }
                    catch (const EeDispatcherTransfer &)
                    {
                    }
                }
                continue;
            }
            makeDormant(*running);
            m_currentThreadId = 0;
            copyMainContextToRuntime();
            publishIdleDebugContext();
            publishSnapshot();
            continue;
        }

        if (!m_pendingInvocations.empty() && running->invocations.empty())
        {
            GuestInvocation invocation = std::move(m_pendingInvocations.front());
            m_pendingInvocations.pop_front();
            if (getRegU32(&invocation.context, 29) == 0u)
            {
                SET_GPR_U32(&invocation.context, 29, invocationStackTop());
            }
            running->invocations.push_back(std::move(invocation));
            continue;
        }

        if (!m_runtime.hasFunction(context.pc))
        {
            if (!running->invocations.empty())
            {
                context.pc = 0u;
            }
            else
            {
                m_runtime.reportMissingFunction(m_rdram,
                                                &context,
                                                context.pc,
                                                context.pc,
                                                PS2Runtime::GuestBranchKind::DirectJump,
                                                "EE scheduler");
                makeDormant(*running);
                m_currentThreadId = 0;
            }
            continue;
        }
        function = m_runtime.lookupFunction(context.pc);
    px21RetomarV80vi:

        if (checkpointDue(kGuestDispatchCycles))
        {
            continue;
        }

        try
        {
            m_insideInterrupt = !running->invocations.empty() && running->invocations.back().kind == GuestInvocationKind::Interrupt;
            m_guestExecuting.store(true, std::memory_order_release);
            px21CostsV9::PcScope guestCost(context.pc);
            b10or::movie::native::observe(m_rdram,context,running->invocations.size(),m_pendingInvocations.size());
            if(!m_insideInterrupt)if(const uint32_t ring=b10or::movie::native::target(m_rdram,context)){
                // makeReady assigns V0 as for a syscall. This is an internal
                // suspension before JALR: restore the complete original V0.
                const __m128i savedV0=context.r[2];
                b10or::movie::native::blocked(m_rdram,ring,running->invocations.size(),m_pendingInvocations.size());
                waitExternal(EeWaitReason::External,b10or::movie::native::waitType,ring,
                    [savedV0](R5900Context&resumed){resumed.r[2]=savedV0;});
            }
            m_liveCtxV80ge.store(&context, std::memory_order_release); // V80ge: detector de trava le o pc ao vivo
            if (px21fibrasV80vi::ligado()) // PX21 V80vi: na fibra da atividade (volta ao retornar ou ao pausar)
                px21fibrasV80vi::executar(px21SlotV80vi(*running), function, m_rdram, &context, &m_runtime);
            else
                function(m_rdram, &context, &m_runtime);
            m_liveCtxV80ge.store(nullptr, std::memory_order_release); // V80ge
            m_guestExecuting.store(false, std::memory_order_release);
            m_insideInterrupt = false;
        }
        catch (const EeDispatcherTransfer &)
        {
            m_liveCtxV80ge.store(nullptr, std::memory_order_release); // V80ge
            m_guestExecuting.store(false, std::memory_order_release);
            m_insideInterrupt = false;
        }
        catch (...)
        {
            m_liveCtxV80ge.store(nullptr, std::memory_order_release); // V80ge
            m_guestExecuting.store(false, std::memory_order_release);
            m_running.store(false, std::memory_order_release);
            publishSnapshot();
            throw;
        }

        processPendingEvents();
        if (m_rescheduleRequested && m_currentThreadId != 0)
        {
            GuestThread *preempted = currentThread();
            assert(preempted != nullptr);
            enqueueReady(*preempted, !m_timeSliceExpired);
            m_currentThreadId = 0;
            m_rescheduleRequested = false;
            m_timeSliceExpired = false;
        }
    }

    m_guestExecuting.store(false, std::memory_order_release);
    m_running.store(false, std::memory_order_release);
    copyMainContextToRuntime();
    publishSnapshot();
}

void EeScheduler::requestStop()
{
    m_stopRequested.store(true, std::memory_order_release);
    m_checkpointPending.store(true, std::memory_order_release);
    m_eventCv.notify_all();
}

void EeScheduler::postEvent(EeEvent event)
{
    if (event.type == EeEventType::Stop)
    {
        requestStop();
        return;
    }

    {
        std::lock_guard lock(m_eventMutex);
        m_events.push_back(event);
        m_checkpointPending.store(true, std::memory_order_release);
    }
    m_eventCv.notify_one();
}

// V80gm: conta cada pausa (checkpointDue devolvendo true). O dispatchGuestBranch usa isso para saber se a chamada
// foi interrompida por uma pausa (ver ps2_runtime.cpp, V80gm). So a thread do EE escreve e le. Portavel.
static uint64_t g_px21PausasV80gm = 0;
uint64_t px21PausasV80gm() noexcept { return g_px21PausasV80gm; }

// PX21 V80tk (parte 10g): ver px21_agendador_v80tk.h. Depende do Count sob demanda (V68) e dos timers preguicosos (V80ot).
bool px21agendV80tk::ligado() noexcept
{
    static const bool v = [] { const bool on = EeScheduler::lazyCop0CountV68();
        return on; }();
    return v;
}

// PX21 V80tk: entrega aos timers e ao IOP os ciclos do EE desde a ultima marca (a mesma soma que antes ia ponto a ponto).
void EeScheduler::aplicarLoteV80tk() noexcept
{
    namespace A = px21agendV80tk;
    const uint64_t agora = m_eeCycle;
    if (agora != A::marcaTimers)
    {
        const uint64_t c = agora - A::marcaTimers;
        A::marcaTimers = agora;
        m_pendingEeTimerInterrupts |= m_runtime.memory().advanceEeTimers(c);
    }
    if (agora != A::marcaIop)
    {
        const uint64_t c = agora - A::marcaIop;
        A::marcaIop = agora;
        m_runtime.advanceIopEeCycles(c);
    }
    if (m_pendingEeTimerInterrupts != 0u)
        m_checkpointPending.store(true, std::memory_order_release);
}

bool EeScheduler::checkpointDue(uint32_t cycles) noexcept
{
    if (px21agendV80tk::ligado()) // PX21 V80tk
    {
        namespace A = px21agendV80tk;
        m_eeCycle += std::max<uint32_t>(1u, cycles);
        const uint64_t prazo = m_nextDeadlineCycle.load(std::memory_order_relaxed);
        if (m_eeCycle < A::proximo && (prazo == 0u || m_eeCycle < prazo) &&
            !m_checkpointPending.load(std::memory_order_relaxed) && !m_stopRequested.load(std::memory_order_relaxed))
        {
            
            return false; // caminho rapido: nada a fazer neste ponto seguro
        }
        ++A::lentos;
        aplicarLoteV80tk();
        const bool pausa = checkpointLentoV80tk();
        if (pausa)
            A::proximo = 0u; // depois da pausa o proximo ponto seguro recalcula
        else
        {
            uint64_t prox = UINT64_MAX; // PX21 V80vp
            prox = std::min<uint64_t>(prox, m_eeCycle + px21CiclosAteTimerV80tk(m_runtime.memory()));
            prox = std::min<uint64_t>(prox, m_eeCycle + px21CiclosAteLoteIopV80tk());
            A::proximo = prox;
        }
        if (pausa && px21fibrasV80vi::pausar()) // PX21 V80vi: na fibra a pausa e uma troca; na volta segue daqui
            return false;
        return pausa;
    }
    accountCycles(cycles);
    if (checkpointLentoV80tk())
        return !px21fibrasV80vi::pausar(); // PX21 V80vi
    return false;
}

// Resto do checkpointDue original (sinais, prazo, fatia de tempo), sem mudanca.
bool EeScheduler::checkpointLentoV80tk() noexcept
{

    if (m_checkpointPending.load(std::memory_order_acquire) ||
        m_stopRequested.load(std::memory_order_acquire))
    {
        ++g_px21PausasV80gm; // V80gm
        return true;
    }

    const uint64_t nextEventCycle = m_nextDeadlineCycle.load(std::memory_order_acquire);
    if (nextEventCycle != 0u && m_eeCycle >= nextEventCycle)
    {
        m_checkpointPending.store(true, std::memory_order_release);
        ++g_px21PausasV80gm; // V80gm
        return true;
    }

    
        return false;
    

    const GuestThread *running = currentThread();
    if (running != nullptr && hasReadyAtOrAbovePriority(running->currentPriority))
    {
        m_rescheduleRequested = true;
        m_timeSliceExpired = true;
        ++g_px21PausasV80gm; // V80gm
        return true;
    }

    renewTimeSlice();
    return false;
}

void EeScheduler::accountCycles(uint32_t cycles) noexcept
{
    const uint64_t elapsed = std::max<uint64_t>(1u, cycles);
    m_eeCycle += elapsed;
    if (px21agendV80tk::ligado()) // PX21 V80tk: saltos de ciclo (espera, filme) entregam o lote todo e o proximo e recalculado
    {
        aplicarLoteV80tk();
        px21agendV80tk::proximo = 0u;
        return;
    }
    // BEN10-CG-CLOCK-V4: native recompilation charges safe points rather
    // than every EE instruction. Busy BinkWait polls must still observe real
    // elapsed time at the EE Count frequency. Keep deterministic cycle jumps
    // as a lower bound (idle deadlines), without advancing EE/IOP events by
    // wall time or altering the scheduler's existing pacing.
    // PX21 V68: o Count (tempo real) so e calculado onde e lido; ver refreshCop0CountV68.
    if (!lazyCop0CountV68())
        refreshCop0CountV68();
    m_pendingEeTimerInterrupts |= m_runtime.memory().advanceEeTimers(elapsed);
    m_runtime.advanceIopEeCycles(elapsed);
    if (m_pendingEeTimerInterrupts != 0u)
    {
        m_checkpointPending.store(true, std::memory_order_release);
    }
}

// PX21 V68: o Count era recalculado (steady_clock::now + duas divisoes de 64 bits)
// em todo ponto seguro do EE - cada chamada entre funcoes e cada laco, centenas de
// milhoes de vezes por sessao (iopCalls=650 milhoes em 424 s no perfil da V41) -
// mas so tem dois leitores: o MFC0 Count do jogo (0x1b37a8, logo depois de
// syncMovieClockV59) e a publicacao no despacho de thread (que tambem alimenta o
// painel de depuracao). Agora ele e calculado nesses dois pontos, com a mesma
// formula: base + max(m_eeCycle, ciclos do tempo real). A parte deterministica
// (m_eeCycle) e identica; a parte de tempo real passa a ser lida no instante da
// leitura em vez de no ultimo ponto seguro antes dela (mais precisa, continua
// monotona). PX21_COUNT_SOB_DEMANDA_V68=0 volta ao calculo em todo ponto seguro.
bool EeScheduler::lazyCop0CountV68() noexcept
{
    return true;
}

void EeScheduler::refreshCop0CountV68() noexcept
{
    const auto duration=std::chrono::steady_clock::now()-m_cop0ClockEpoch;
    const uint64_t ns=static_cast<uint64_t>(std::max<int64_t>(0,
        std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count()));
    const uint64_t hostCycles=(ns/1000000000ull)*kEeClockHz+
        ((ns%1000000000ull)*kEeClockHz)/1000000000ull;
    m_cop0Count=m_cop0CountBase+static_cast<uint32_t>(std::max(m_eeCycle,hostCycles));
    if (GuestThread *running = currentThread())
    {
        running->activeContext().cop0_count = m_cop0Count;
    }
}

// PX21 V59: o Bink le o Count (que segue o tempo real, CG-CLOCK-V4) e gira
// esperando por ele. Esse laco gasta tempo real cobrando poucos ciclos, entao
// m_eeCycle - e com ele o IOP, os timers e a SPU2 - andava a ~50-58% durante as
// CGs (testes 203739 e 030601: SPU2 a ~30 mil amostras/s, Stretcher esticando,
// "arranhado" no audio). No hardware o tempo do IOP corre normalmente enquanto o
// EE espera. Aqui, a cada leitura do Count do filme, o tempo emulado alcanca o
// tempo real decorrido desde o inicio desta sequencia de leituras (nunca a
// divida antiga do jogo: uma pausa de 250 ms entre leituras reancora). O Count
// em si nao muda (ja era o maior entre ciclos e tempo real). Passo maximo de
// 1/30 s por leitura. PX21_MOVIE_CLOCK_V59=0 desliga.
//
// PX21 V60 (teste 181549, CG in-game apos o menu): o alvo do filme seguia o
// tempo real absoluto, mas o ritmo dos VBlanks perdoa atrasos (V57) e so libera
// um VBlank quando o prazo do host chega. Com o EE pesado cada atraso perdoado
// virava distancia permanente: o relogio empurrava m_eeCycle para alem do
// proximo VBlank e o executor dormia ate o host alcancar (pacingWait de 50% a
// 90% do tempo, CG travando e audio em rajadas - o "granizo"). Agora o alvo
// tambem e limitado ao ponto do ritmo dos VBlanks (ciclo do proximo VBlankStart
// menos o prazo que falta no host), e o passo maximo cai para 1 ms para o
// IOP/SPU2 receberem o tempo continuo.
void EeScheduler::syncMovieClockV59() noexcept
{
    const auto now = std::chrono::steady_clock::now();
    
    if (m_movieAnchorsV59 == 0u || now - m_movieLastReadV59 > std::chrono::milliseconds(250))
    {
        m_movieAnchorHostV59 = now;
        m_movieAnchorCycleV59 = m_eeCycle;
        ++m_movieAnchorsV59;
    }
    m_movieLastReadV59 = now;
    const uint64_t ns = static_cast<uint64_t>(std::max<int64_t>(0,
        std::chrono::duration_cast<std::chrono::nanoseconds>(now - m_movieAnchorHostV59).count()));
    uint64_t target = m_movieAnchorCycleV59 + (ns / 1000000000ull) * kEeClockHz +
                            ((ns % 1000000000ull) * kEeClockHz) / 1000000000ull;
    uint64_t paceTarget = m_vblankPaceCycleV60;
    if (now < m_vblankPaceHostV60)
    {
        const uint64_t ahead = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(m_vblankPaceHostV60 - now).count());
        const uint64_t aheadCycles = (ahead / 1000000000ull) * kEeClockHz +
                                     ((ahead % 1000000000ull) * kEeClockHz) / 1000000000ull;
        paceTarget = paceTarget > aheadCycles ? paceTarget - aheadCycles : 0u;
    }
    if (paceTarget < target)
    {
        target = paceTarget;
        
    }
    if (target > m_eeCycle)
    {
        const uint64_t step = std::min<uint64_t>(target - m_eeCycle, kEeClockHz / 1000u);
        
        accountCycles(static_cast<uint32_t>(step));
    }
    if (lazyCop0CountV68())
        refreshCop0CountV68(); // PX21 V68: o MFC0 Count le logo depois desta chamada.
}

bool EeScheduler::isExecutingGuest() const noexcept
{
    return m_guestExecuting.load(std::memory_order_acquire);
}

void EeScheduler::setupCurrentThread(uint32_t stack, uint32_t stackSize, uint32_t gp)
{
    assertExecutor();
    GuestThread *target = currentThread();
    if (!target)
    {
        return;
    }

    target->stack = stack;
    target->stackSize = stackSize;
    target->gp = gp;
    publishSnapshot();
}

int EeScheduler::createThread(const EeThreadCreateParams &params)
{
    assertExecutor();
    if (params.priority < 1 || params.priority >= kPriorityCount)
    {
        return KE_ILLEGAL_PRIORITY;
    }

    const int id = allocateThreadId();
    if (id == 0)
    {
        return KE_ERROR;
    }

    GuestThread thread{};
    thread.id = id;
    thread.entry = params.entry;
    thread.stack = params.stack;
    thread.stackSize = params.stackSize;
    thread.gp = params.gp;
    thread.attr = params.attr;
    thread.option = params.option;
    thread.initialPriority = params.priority;
    thread.currentPriority = params.priority;
    thread.status = EeThreadStatus::Dormant;
    m_threads.emplace(id, std::move(thread));
    publishSnapshot();
    return id;
}

int EeScheduler::deleteThread(int id, uint32_t &ownedStack)
{
    assertExecutor();
    ownedStack = 0;
    if (id <= kMainThreadId)
    {
        return KE_ILLEGAL_THID;
    }
    auto it = m_threads.find(id);
    if (it == m_threads.end())
    {
        return KE_UNKNOWN_THID;
    }
    if (it->second.status != EeThreadStatus::Dormant)
    {
        return KE_NOT_DORMANT;
    }
    if (it->second.ownsStack)
    {
        ownedStack = it->second.stack;
    }
    m_threads.erase(it);
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::startThread(int id, uint32_t arg, const R5900Context &caller, bool interruptSafe)
{
    assertExecutor();
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    if (target->status != EeThreadStatus::Dormant)
    {
        return KE_NOT_DORMANT;
    }

    target->context = R5900Context{};
    target->context.pc = target->entry;
    target->arg = arg;
    target->suspendCount = 0;
    target->wakeupCount = 0;
    target->wait = {};
    SET_GPR_U32(&target->context, 4, arg);
    SET_GPR_U32(&target->context, 28, target->gp != 0u ? target->gp : getRegU32(&caller, 28));
    const uint32_t stackTop = target->stack != 0u
                                  ? (target->stack + target->stackSize) & ~0xFu
                                  : getRegU32(&caller, 29);
    SET_GPR_U32(&target->context, 29, stackTop);
    SET_GPR_U32(&target->context, 31, 0u);
    enqueueReady(*target);
    requestPreemptionIfHigher(*target, interruptSafe);
    publishSnapshot();
    return KE_OK;
}

[[noreturn]] void EeScheduler::exitCurrent(bool deleteThreadRecord)
{
    assertExecutor();
    GuestThread *exiting = currentThread();
    assert(exiting != nullptr);
    const int id = exiting->id;
    const uint32_t ownedStack = deleteThreadRecord && exiting->ownsStack ? exiting->stack : 0u;
    makeDormant(*exiting);
    m_currentThreadId = 0;
    if (deleteThreadRecord && id != kMainThreadId)
    {
        m_threads.erase(id);
    }
    if (ownedStack != 0u)
    {
        m_runtime.guestFree(ownedStack);
    }
    publishSnapshot();
    if (px21fibrasV80vi::ligado() && px21fibrasV80vi::atual) // PX21 V80vl: na fibra a thread termina trocando de pilha para sempre
        px21fibrasV80vi::morrer();
    px21OrigemV80vo = 1; // PX21 V80vo
    throw EeDispatcherTransfer{};
}

int EeScheduler::terminateThread(int id, uint32_t &ownedStack, bool interruptSafe)
{
    assertExecutor();
    ownedStack = 0;
    if (id == 0 || id == m_currentThreadId)
    {
        return KE_ILLEGAL_THID;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    if (target->status == EeThreadStatus::Dormant)
    {
        return KE_DORMANT;
    }
    if (target->ownsStack)
    {
        ownedStack = target->stack;
        target->ownsStack = false;
    }
    makeDormant(*target);
    (void)interruptSafe;
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::suspendThread(int id, bool interruptSafe)
{
    assertExecutor();
    if (id == 0)
    {
        id = m_currentThreadId;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    if (target->status == EeThreadStatus::Dormant)
    {
        return KE_DORMANT;
    }

    ++target->suspendCount;
    switch (target->status)
    {
    case EeThreadStatus::Running:
        target->status = EeThreadStatus::Suspended;
        m_currentThreadId = 0;
        m_rescheduleRequested = true;
        break;
    case EeThreadStatus::Ready:
        removeReady(*target);
        target->status = EeThreadStatus::Suspended;
        break;
    case EeThreadStatus::Waiting:
        target->status = EeThreadStatus::WaitingSuspended;
        break;
    case EeThreadStatus::WaitingSuspended:
    case EeThreadStatus::Suspended:
        break;
    case EeThreadStatus::Dormant:
        break;
    }
    if (interruptSafe && m_insideInterrupt)
    {
        m_rescheduleRequested = true;
    }
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::resumeThread(int id, bool interruptSafe)
{
    assertExecutor();
    if (id == 0)
    {
        return KE_ILLEGAL_THID;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    if (target->suspendCount == 0)
    {
        return KE_NOT_SUSPEND;
    }
    --target->suspendCount;
    if (target->suspendCount != 0)
    {
        return KE_OK;
    }
    if (target->status == EeThreadStatus::WaitingSuspended)
    {
        target->status = EeThreadStatus::Waiting;
    }
    else if (target->status == EeThreadStatus::Suspended)
    {
        enqueueReady(*target);
        requestPreemptionIfHigher(*target, interruptSafe);
    }
    publishSnapshot();
    return KE_OK;
}

void EeScheduler::sleepCurrent()
{
    assertExecutor();
    GuestThread *self = currentThread();
    assert(self != nullptr);
    if (self->wakeupCount != 0u)
    {
        --self->wakeupCount;
        setReturnS32(&self->activeContext(), KE_OK);
        return;
    }
    px21BloquearV80vi(EeWaitState{EeWaitReason::Sleep, std::monostate{}}); // PX21 V80vi
}

int EeScheduler::wakeupThread(int id, bool interruptSafe)
{
    assertExecutor();
    if (id == 0 || id == m_currentThreadId)
    {
        return KE_ILLEGAL_THID;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    if (target->status == EeThreadStatus::Dormant)
    {
        return KE_DORMANT;
    }
    if ((target->status == EeThreadStatus::Waiting || target->status == EeThreadStatus::WaitingSuspended) &&
        target->wait.reason == EeWaitReason::Sleep)
    {
        makeReady(*target, KE_OK, interruptSafe);
    }
    else
    {
        ++target->wakeupCount;
    }
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::cancelWakeup(int id)
{
    assertExecutor();
    if (id == 0)
    {
        id = m_currentThreadId;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    const int old = static_cast<int>(target->wakeupCount);
    target->wakeupCount = 0;
    publishSnapshot();
    return old;
}

int EeScheduler::changePriority(int id, int priority, bool interruptSafe, int &oldPriority)
{
    assertExecutor();
    if (priority < 1 || priority >= kPriorityCount)
    {
        return KE_ILLEGAL_PRIORITY;
    }
    if (id == 0)
    {
        id = m_currentThreadId;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    oldPriority = target->currentPriority;
    if (target->status == EeThreadStatus::Ready)
    {
        removeReady(*target);
        target->currentPriority = priority;
        enqueueReady(*target);
        requestPreemptionIfHigher(*target, interruptSafe);
    }
    else
    {
        target->currentPriority = priority;
        if (target->status == EeThreadStatus::Running)
        {
            for (int p = 0; p < target->currentPriority; ++p)
            {
                if (!m_readyQueues[p].empty())
                {
                    m_rescheduleRequested = true;
                    break;
                }
            }
        }
    }
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::rotateReadyQueue(int priority, bool interruptSafe)
{
    assertExecutor();
    if (priority == 0)
    {
        const GuestThread *self = currentThread();
        priority = self ? self->currentPriority : 0;
    }
    if (priority < 0 || priority >= kPriorityCount)
    {
        return KE_ILLEGAL_PRIORITY;
    }

    GuestThread *self = currentThread();
    if (self && self->currentPriority == priority)
    {
        enqueueReady(*self);
        m_currentThreadId = 0;
        m_rescheduleRequested = true;
    }
    else
    {
        auto &queue = m_readyQueues[priority];
        if (queue.size() > 1u)
        {
            const int head = queue.front();
            queue.pop_front();
            queue.push_back(head);
        }
    }
    (void)interruptSafe;
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::releaseWait(int id, bool interruptSafe)
{
    assertExecutor();
    if (id == 0)
    {
        return KE_ILLEGAL_THID;
    }
    GuestThread *target = thread(id);
    if (!target)
    {
        return KE_UNKNOWN_THID;
    }
    if (target->status != EeThreadStatus::Waiting && target->status != EeThreadStatus::WaitingSuspended)
    {
        return KE_NOT_WAIT;
    }
    removeFromWaitObject(*target);
    makeReady(*target, KE_RELEASE_WAIT, interruptSafe);
    publishSnapshot();
    return KE_OK;
}

void EeScheduler::transferIfRequested(bool interruptSafe)
{
    assertExecutor();
    if (interruptSafe || m_insideInterrupt || !m_rescheduleRequested)
    {
        return;
    }
    if (m_currentThreadId != 0)
    {
        GuestThread *self = currentThread();
        assert(self != nullptr);
        enqueueReady(*self, true);
        m_currentThreadId = 0;
    }
    m_rescheduleRequested = false;
    m_timeSliceExpired = false;
    publishSnapshot();
    if (px21fibrasV80vi::ligado() && px21fibrasV80vi::pausar()) // PX21 V80vl: troca pedida pela fibra (as 8 chamadas ficam no fim
        return;                                                 // das syscalls: nada roda depois)
    px21OrigemV80vo = 2; // PX21 V80vo
    throw EeDispatcherTransfer{};
}

int EeScheduler::createSemaphore(int initCount, int maxCount, uint32_t attr, uint32_t option)
{
    assertExecutor();
    if (maxCount <= 0 || initCount < 0 || initCount > maxCount)
    {
        return KE_ERROR;
    }
    const int id = allocatePositiveId(m_nextSemaphoreId, m_semaphores);
    if (id == 0)
    {
        return KE_ERROR;
    }
    EeSemaphore semaphore{};
    semaphore.id = id;
    semaphore.count = initCount;
    semaphore.maxCount = maxCount;
    semaphore.initCount = initCount;
    semaphore.attr = attr;
    semaphore.option = option;
    m_semaphores.emplace(id, std::move(semaphore));
    publishSnapshot();
    return id;
}

int EeScheduler::deleteSemaphore(int id, bool interruptSafe)
{
    assertExecutor();
    auto it = m_semaphores.find(id);
    if (it == m_semaphores.end())
    {
        return KE_UNKNOWN_SEMID;
    }
    std::deque<int> waiters = std::move(it->second.waiters);
    m_semaphores.erase(it);
    for (const int threadId : waiters)
    {
        if (GuestThread *waiter = thread(threadId))
        {
            makeReady(*waiter, KE_WAIT_DELETE, interruptSafe);
        }
    }
    publishSnapshot();
    return id;
}

int EeScheduler::signalSemaphore(int id, bool interruptSafe)
{
    assertExecutor();
    EeSemaphore *object = semaphore(id);
    if (!object)
    {
        return KE_UNKNOWN_SEMID;
    }
    if (!object->waiters.empty())
    {
        const int waiterId = object->waiters.front();
        object->waiters.pop_front();
        GuestThread *waiter = thread(waiterId);
        assert(waiter != nullptr);
        makeReady(*waiter, id, interruptSafe);
        publishSnapshot();
        return id;
    }
    if (object->count == object->maxCount)
    {
        return KE_SEMA_OVF;
    }
    ++object->count;
    publishSnapshot();
    return id;
}

int EeScheduler::pollSemaphore(int id)
{
    assertExecutor();
    EeSemaphore *object = semaphore(id);
    if (!object)
    {
        return KE_UNKNOWN_SEMID;
    }
    if (object->count == 0)
    {
        return KE_SEMA_ZERO;
    }
    --object->count;
    publishSnapshot();
    return id;
}

void EeScheduler::waitSemaphore(int id)
{
    assertExecutor();
    EeSemaphore *object = semaphore(id);
    if (!object)
    {
        GuestThread *self = currentThread();
        assert(self != nullptr);
        setReturnS32(&self->activeContext(), KE_UNKNOWN_SEMID);
        return;
    }
    if (object->count != 0)
    {
        --object->count;
        GuestThread *self = currentThread();
        assert(self != nullptr);
        setReturnS32(&self->activeContext(), id);
        publishSnapshot();
        return;
    }
    GuestThread *self = currentThread();
    assert(self != nullptr);
    object->waiters.push_back(self->id);
    px21BloquearV80vi(EeWaitState{EeWaitReason::Semaphore, EeSemaphoreWait{id}}); // PX21 V80vi
}

int EeScheduler::createEventFlag(uint32_t initialBits, uint32_t attr, uint32_t option)
{
    assertExecutor();
    const int id = allocatePositiveId(m_nextEventFlagId, m_eventFlags);
    if (id == 0)
    {
        return KE_ERROR;
    }
    EeEventFlag flag{};
    flag.id = id;
    flag.attr = attr;
    flag.option = option;
    flag.initBits = initialBits;
    flag.bits = initialBits;
    m_eventFlags.emplace(id, std::move(flag));
    publishSnapshot();
    return id;
}

int EeScheduler::deleteEventFlag(int id, bool interruptSafe)
{
    assertExecutor();
    auto it = m_eventFlags.find(id);
    if (it == m_eventFlags.end())
    {
        return KE_UNKNOWN_EVFID;
    }
    std::deque<int> waiters = std::move(it->second.waiters);
    m_eventFlags.erase(it);
    for (const int threadId : waiters)
    {
        if (GuestThread *waiter = thread(threadId))
        {
            makeReady(*waiter, KE_WAIT_DELETE, interruptSafe);
        }
    }
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::setEventFlag(int id, uint32_t bits, bool interruptSafe)
{
    assertExecutor();
    EeEventFlag *flag = eventFlag(id);
    if (!flag)
    {
        return KE_UNKNOWN_EVFID;
    }
    flag->bits |= bits;
    finishEventWaiters(*flag, interruptSafe);
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::clearEventFlag(int id, uint32_t mask)
{
    assertExecutor();
    EeEventFlag *flag = eventFlag(id);
    if (!flag)
    {
        return KE_UNKNOWN_EVFID;
    }
    flag->bits &= mask;
    publishSnapshot();
    return KE_OK;
}

int EeScheduler::pollEventFlag(int id, uint32_t bits, uint32_t mode, uint32_t &observedBits)
{
    assertExecutor();
    EeEventFlag *flag = eventFlag(id);
    if (!flag)
    {
        return KE_UNKNOWN_EVFID;
    }
    if (!eventCondition(flag->bits, bits, mode))
    {
        return KE_EVF_COND;
    }
    observedBits = flag->bits;
    if ((mode & WEF_CLEAR_ALL) != 0u)
    {
        flag->bits = 0;
    }
    else if ((mode & WEF_CLEAR) != 0u)
    {
        flag->bits &= ~bits;
    }
    publishSnapshot();
    return KE_OK;
}

void EeScheduler::waitEventFlag(int id, uint32_t bits, uint32_t mode, uint32_t resultAddress)
{
    assertExecutor();
    EeEventFlag *flag = eventFlag(id);
    GuestThread *self = currentThread();
    assert(self != nullptr);
    if (!flag)
    {
        setReturnS32(&self->activeContext(), KE_UNKNOWN_EVFID);
        return;
    }
    if (eventCondition(flag->bits, bits, mode))
    {
        const uint32_t observed = flag->bits;
        writeGuestU32(resultAddress, observed);
        if ((mode & WEF_CLEAR_ALL) != 0u)
        {
            flag->bits = 0;
        }
        else if ((mode & WEF_CLEAR) != 0u)
        {
            flag->bits &= ~bits;
        }
        setReturnS32(&self->activeContext(), KE_OK);
        publishSnapshot();
        return;
    }
    flag->waiters.push_back(self->id);
    px21BloquearV80vi(EeWaitState{EeWaitReason::EventFlag, // PX21 V80vi
                             EeEventFlagWait{id, bits, mode, resultAddress}});
}

int EeScheduler::setAlarm(uint16_t ticks,
                          uint32_t handler,
                          uint32_t argument,
                          uint32_t gp,
                          uint32_t sp)
{
    assertExecutor();
    if (handler == 0u || !m_runtime.hasFunction(handler))
    {
        return KE_ERROR;
    }
    const int id = allocatePositiveId(m_nextAlarmId, m_alarms);
    if (id == 0)
    {
        return KE_ERROR;
    }
    m_alarms.emplace(id, EeAlarm{id, ticks, handler, argument, gp, sp});
    const uint64_t tickCount = ticks == 0u ? 1u : static_cast<uint64_t>(ticks);
    scheduleEvent(m_eeCycle + tickCount * kAlarmTickCycles,
                  std::chrono::steady_clock::now() + std::chrono::microseconds(tickCount * kAlarmTickMicroseconds),
                  EeEvent{EeEventType::Alarm, static_cast<uint32_t>(id), 0});
    return id;
}

int EeScheduler::cancelAlarm(int id)
{
    assertExecutor();
    if (m_alarms.erase(id) == 0u)
    {
        return KE_ERROR;
    }
    {
        std::lock_guard lock(m_eventMutex);
        std::erase_if(m_deadlines, [id](const ScheduledEvent &scheduled)
                      { return scheduled.event.type == EeEventType::Alarm &&
                               scheduled.event.id == static_cast<uint32_t>(id); });
        updateNextDeadline();
    }
    return KE_OK;
}

void EeScheduler::queueInvocation(GuestInvocation invocation)
{
    assertExecutor();
    invocation.sequence = ++m_invocationSequence;
    m_pendingInvocations.push_back(std::move(invocation));
    m_checkpointPending.store(true, std::memory_order_release);
}

[[noreturn]] void EeScheduler::invokeCurrent(GuestInvocation invocation)
{
    assertExecutor();
    GuestThread *owner = currentThread();
    assert(owner != nullptr);
    if (getRegU32(&invocation.context, 29) == 0u)
    {
        SET_GPR_U32(&invocation.context, 29, invocationStackTop());
    }
    invocation.sequence = ++m_invocationSequence;
    owner->invocations.push_back(std::move(invocation));
    publishSnapshot();
    px21OrigemV80vo = 3; // PX21 V80vo
    throw EeDispatcherTransfer{};
}

// PX21 V80vl: invokeCurrent pela fibra. Quem chama tem que RETORNAR logo depois (o onComplete ja fez o resto).
void EeScheduler::px21InvocarVoltandoV80vl(GuestInvocation invocation)
{
    if (!px21fibrasV80vi::ligado() || !px21fibrasV80vi::atual)
        invokeCurrent(std::move(invocation));
    GuestThread *owner = currentThread();
    assert(owner != nullptr);
    if (getRegU32(&invocation.context, 29) == 0u)
    {
        SET_GPR_U32(&invocation.context, 29, invocationStackTop());
    }
    invocation.sequence = ++m_invocationSequence;
    owner->invocations.push_back(std::move(invocation));
    publishSnapshot();
    px21fibrasV80vi::pausar(); // a interrupcao roda na fibra dela; quando acabar (e o onComplete rodar) esta volta daqui
}

// PX21 V80vn: fim de thread com rotinas de saida. Na fibra: empilha as rotinas e pausa para sempre (o onComplete da ultima chama
// exitCurrent fora da fibra e o makeDormant descarta esta pilha). Se por acaso voltar, quem chama so retorna (fim da syscall).
void EeScheduler::px21SequenciaNaFibraV80vn(std::vector<GuestInvocation> invocations)
{
    if (!px21fibrasV80vi::ligado() || !px21fibrasV80vi::atual)
        invokeCurrentSequence(std::move(invocations));
    GuestThread *owner = currentThread();
    assert(owner != nullptr);
    for (auto it = invocations.rbegin(); it != invocations.rend(); ++it)
    {
        if (getRegU32(&it->context, 29) == 0u)
        {
            SET_GPR_U32(&it->context, 29, invocationStackTop());
        }
        it->sequence = ++m_invocationSequence;
        owner->invocations.push_back(std::move(*it));
    }
    invocations.clear();
    invocations.shrink_to_fit(); // nada vivo nesta pilha alem do minimo (ela pode ser descartada sem voltar)
    publishSnapshot();
    px21fibrasV80vi::pausar();
}

// PX21 V80vp: espera externa pela fibra (V7, espera do quadro). Falso = fora da fibra (quem chama usa o waitExternal de antes).
bool EeScheduler::px21EsperarExternoV80vp(EeWaitReason reason, uint32_t type, uint64_t token)
{
    if (!px21fibrasV80vi::ligado() || !px21fibrasV80vi::atual)
        return false;
    px21BloquearV80vi(EeWaitState{reason, EeExternalWait{type, token}, std::function<void(R5900Context &)>{}});
    return true;
}

// PX21 V80vn: espera do VSync (sceGsSyncV) pela fibra; o resultado fixo vai no v0 pelo makeReady, como antes.
void EeScheduler::px21EsperarVSyncV80vn(uint64_t afterTick, int fixedResult)
{
    if (!px21fibrasV80vi::ligado() || !px21fibrasV80vi::atual)
        waitVSync(afterTick, fixedResult);
    px21BloquearV80vi(EeWaitState{EeWaitReason::VSync, EeVSyncWait{afterTick, fixedResult}, std::function<void(R5900Context &)>{}});
}

[[noreturn]] void EeScheduler::invokeCurrentSequence(std::vector<GuestInvocation> invocations)
{
    assertExecutor();
    GuestThread *owner = currentThread();
    assert(owner != nullptr);
    assert(!invocations.empty());
    for (auto it = invocations.rbegin(); it != invocations.rend(); ++it)
    {
        if (getRegU32(&it->context, 29) == 0u)
        {
            SET_GPR_U32(&it->context, 29, invocationStackTop());
        }
        it->sequence = ++m_invocationSequence;
        owner->invocations.push_back(std::move(*it));
    }
    publishSnapshot();
    px21OrigemV80vo = 4; // PX21 V80vo
    throw EeDispatcherTransfer{};
}

bool EeScheduler::hasInvocation(GuestInvocationKind kind, uint64_t tag) const
{
    const GuestThread *owner = currentThread();
    if (!owner)
    {
        return false;
    }
    return std::any_of(owner->invocations.begin(), owner->invocations.end(),
                       [kind, tag](const GuestInvocation &invocation)
                       {
                           return invocation.kind == kind && invocation.tag == tag;
                       });
}

uint32_t EeScheduler::invocationStackTop()
{
    assertExecutor();
    const GuestThread *owner = currentThread();
    if (!owner)
    {
        throw std::logic_error("EE invocation stack requested without a current guest context");
    }
    const size_t depth = owner ? owner->invocations.size() : 0u;
    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(owner->id)) << 32u) |
                         static_cast<uint32_t>(depth);
    const auto existing = m_invocationStackTops.find(key);
    if (existing != m_invocationStackTops.end())
    {
        return existing->second;
    }
    constexpr uint32_t kInvocationStackSize = 0x4000u;
    const uint32_t top = m_runtime.reserveAsyncCallbackStack(kInvocationStackSize, 16u);
    if (top == 0u)
    {
        throw std::runtime_error("EE invocation stack space exhausted");
    }
    m_invocationStackTops.emplace(key, top);
    return top;
}

int EeScheduler::addIrqHandler(bool dmac,
                               uint32_t cause,
                               uint32_t handler,
                               bool append,
                               uint32_t argument,
                               uint32_t gp,
                               uint32_t sp)
{
    assertExecutor();
    auto &handlers = dmac ? m_dmacHandlers : m_intcHandlers;
    int &nextId = dmac ? m_nextDmacHandlerId : m_nextIntcHandlerId;
    const int id = allocatePositiveId(nextId, handlers);
    if (id == 0)
    {
        return KE_ERROR;
    }
    int &head = dmac ? m_dmacHeadOrder : m_intcHeadOrder;
    int &tail = dmac ? m_dmacTailOrder : m_intcTailOrder;
    handlers.emplace(id,
                     EeIrqHandler{id,
                                  cause,
                                  handler,
                                  argument,
                                  gp,
                                  sp,
                                  true,
                                  append ? ++tail : --head});
    return id;
}

int EeScheduler::removeIrqHandler(bool dmac, uint32_t cause, int id)
{
    assertExecutor();
    auto &handlers = dmac ? m_dmacHandlers : m_intcHandlers;
    auto it = handlers.find(id);
    if (it != handlers.end() && it->second.cause == cause)
    {
        handlers.erase(it);
    }
    return KE_OK;
}

int EeScheduler::setIrqHandlerEnabled(bool dmac, int id, bool enabled)
{
    assertExecutor();
    auto &handlers = dmac ? m_dmacHandlers : m_intcHandlers;
    auto it = handlers.find(id);
    if (it != handlers.end())
    {
        it->second.enabled = enabled;
    }
    return KE_OK;
}

int EeScheduler::setIrqCauseEnabled(bool dmac, uint32_t cause, bool enabled)
{
    assertExecutor();
    if (cause < 32u)
    {
        uint32_t &mask = dmac ? m_enabledDmacMask : m_enabledIntcMask;
        if (enabled)
        {
            mask |= 1u << cause;
        }
        else
        {
            mask &= ~(1u << cause);
        }
    }
    return KE_OK;
}

void EeScheduler::dispatchIrq(bool dmac, uint32_t cause)
{
    assertExecutor();
    const uint32_t mask = dmac ? m_enabledDmacMask : m_enabledIntcMask;
    if (cause < 32u && (mask & (1u << cause)) == 0u)
    {
        return;
    }
    const auto &handlers = dmac ? m_dmacHandlers : m_intcHandlers;
    std::vector<EeIrqHandler> matching;
    for (const auto &[id, handler] : handlers)
    {
        (void)id;
        if (handler.enabled && handler.cause == cause && handler.handler != 0u &&
            m_runtime.hasFunction(handler.handler))
        {
            matching.push_back(handler);
        }
    }
    std::sort(matching.begin(), matching.end(), [](const EeIrqHandler &left, const EeIrqHandler &right)
              { return left.order < right.order; });
    for (const EeIrqHandler &handler : matching)
    {
        GuestInvocation invocation{};
        invocation.kind = GuestInvocationKind::Interrupt;
        invocation.context.pc = handler.handler;
        SET_GPR_U32(&invocation.context, 4, cause);
        SET_GPR_U32(&invocation.context, 5, handler.argument);
        SET_GPR_U32(&invocation.context, 28, handler.gp);
        SET_GPR_U32(&invocation.context, 29, 0u);
        SET_GPR_U32(&invocation.context, 31, 0u);
        queueInvocation(std::move(invocation));
    }
}

void EeScheduler::setVSyncFlag(uint32_t flagAddress, uint32_t tickAddress)
{
    assertExecutor();
    m_vsyncFlagAddress = flagAddress;
    m_vsyncTickAddress = tickAddress;
    writeGuestU32(flagAddress, 0u);
    if (tickAddress != 0u)
    {
        const uint32_t physical = tickAddress & 0x1FFFFFFFu;
        if (m_rdram && physical <= PS2_RAM_SIZE - sizeof(uint64_t))
        {
            const uint64_t zero = 0u;
            std::memcpy(m_rdram + physical, &zero, sizeof(zero));
        }
    }
}

uint64_t EeScheduler::currentVSyncTick() const noexcept
{
    return m_vsyncTick;
}

uint32_t EeScheduler::setGsVSyncCallback(uint32_t callback, uint32_t gp, uint32_t sp)
{
    assertExecutor();
    (void)sp;
    const uint32_t previous = m_gsVSyncCallback;
    m_gsVSyncCallback = callback;
    m_gsVSyncCallbackGp = gp;
    m_gsVSyncCallbackSp = 0u;
    return previous;
}

[[noreturn]] void EeScheduler::waitVSync(uint64_t afterTick, int fixedResult, std::function<void(R5900Context &)> completion)
{
    blockCurrent(EeWaitState{
        EeWaitReason::VSync,
        EeVSyncWait{afterTick, fixedResult},
        std::move(completion)});
}

void EeScheduler::completeVSync(uint64_t tick)
{
    assertExecutor();
    std::vector<int> completed;
    for (const auto &[id, candidate] : m_threads)
    {
        if ((candidate.status == EeThreadStatus::Waiting || candidate.status == EeThreadStatus::WaitingSuspended) &&
            candidate.wait.reason == EeWaitReason::VSync &&
            std::get<EeVSyncWait>(candidate.wait.payload).afterTick < tick)
        {
            completed.push_back(id);
        }
    }
    std::sort(completed.begin(), completed.end());
    for (const int id : completed)
    {
        GuestThread *waiter = thread(id);
        assert(waiter != nullptr);
        const EeVSyncWait wait = std::get<EeVSyncWait>(waiter->wait.payload);
        const int result = wait.fixedResult >= 0
                               ? wait.fixedResult
                               : static_cast<int>((tick - 1u) & 1u);
        makeReady(*waiter, result, false);
    }
    publishSnapshot();
}

void EeScheduler::completeExternalWait(uint32_t type, uint64_t token, int result)
{
    assertExecutor();
    std::vector<int> completed;
    for (const auto &[id, candidate] : m_threads)
    {
        if ((candidate.status != EeThreadStatus::Waiting && candidate.status != EeThreadStatus::WaitingSuspended) ||
            (candidate.wait.reason != EeWaitReason::External &&
             candidate.wait.reason != EeWaitReason::Mpeg))
        {
            continue;
        }
        const auto &external = std::get<EeExternalWait>(candidate.wait.payload);
        if (external.type == type && external.token == token)
        {
            completed.push_back(id);
        }
    }
    std::sort(completed.begin(), completed.end());
    for (const int id : completed)
    {
        GuestThread *waiter = thread(id);
        assert(waiter != nullptr);
        makeReady(*waiter, result, false);
    }
    publishSnapshot();
}

[[noreturn]] void EeScheduler::waitExternal(EeWaitReason reason,
                                            uint32_t type,
                                            uint64_t token,
                                            std::function<void(R5900Context &)> completion)
{
    EeWaitState wait{reason, EeExternalWait{type, token}, std::move(completion)};
    blockCurrent(std::move(wait));
}

GuestThread *EeScheduler::thread(int id)
{
    auto it = m_threads.find(id);
    return it == m_threads.end() ? nullptr : &it->second;
}

const GuestThread *EeScheduler::thread(int id) const
{
    auto it = m_threads.find(id);
    return it == m_threads.end() ? nullptr : &it->second;
}

EeSemaphore *EeScheduler::semaphore(int id)
{
    auto it = m_semaphores.find(id);
    return it == m_semaphores.end() ? nullptr : &it->second;
}

const EeSemaphore *EeScheduler::semaphore(int id) const
{
    auto it = m_semaphores.find(id);
    return it == m_semaphores.end() ? nullptr : &it->second;
}

EeEventFlag *EeScheduler::eventFlag(int id)
{
    auto it = m_eventFlags.find(id);
    return it == m_eventFlags.end() ? nullptr : &it->second;
}

const EeEventFlag *EeScheduler::eventFlag(int id) const
{
    auto it = m_eventFlags.find(id);
    return it == m_eventFlags.end() ? nullptr : &it->second;
}

GuestThread *EeScheduler::currentThread()
{
    return thread(m_currentThreadId);
}

const GuestThread *EeScheduler::currentThread() const
{
    return thread(m_currentThreadId);
}

int EeScheduler::currentThreadId() const noexcept
{
    return m_currentThreadId;
}

R5900Context *EeScheduler::currentContext()
{
    GuestThread *self = currentThread();
    return self ? &self->activeContext() : nullptr;
}

uint8_t *EeScheduler::rdram() const noexcept
{
    return m_rdram;
}

void EeScheduler::bindMainContextForSyscall(R5900Context &ctx, uint8_t *rdram)
{
    if (m_executorThread == std::thread::id{})
    {
        reset(rdram, ctx);
        GuestThread *main = selectReady();
        assert(main != nullptr);
        makeRunning(*main);
        return;
    }
    assertExecutor();
    m_rdram = rdram;
    if (m_currentThreadId == 0)
    {
        GuestThread *main = thread(kMainThreadId);
        assert(main != nullptr);
        assert(main->status == EeThreadStatus::Ready);
        removeReady(*main);
        makeRunning(*main);
    }
}

EeKernelSnapshot EeScheduler::snapshot() const
{
    m_retratoPedidoV80rc.store(true, std::memory_order_relaxed); // V80rc: o proximo ponto de publicacao refaz o retrato
    std::lock_guard lock(m_snapshotMutex);
    return m_snapshot;
}

void EeScheduler::publishSnapshot()
{
    // PX21 V80rc (travadas do jogo): o retrato (todas as threads, semaforos e flags, ordenados) era refeito em TODA troca/espera de
    // thread; nos quadros pesados da luta chegava a 4,5% da thread do jogo no perf. Os leitores sao so diagnosticos (painel, custos,
    // travamento, medidor de batidas): agora e refeito quando um deles pediu desde o ultimo retrato, ou a cada 50 ms.
    {
        const auto agora = std::chrono::steady_clock::now();
        if (!m_retratoPedidoV80rc.exchange(false, std::memory_order_relaxed) && agora - m_retratoUltimoV80rc < std::chrono::milliseconds(50))
            return;
        m_retratoUltimoV80rc = agora;
    }
    EeKernelSnapshot next{};
    next.sequence = ++m_snapshotSequence;
    next.eeCycle = m_eeCycle;
    next.sliceEndCycle = m_sliceEndCycle;
    next.nextEventCycle = m_nextDeadlineCycle.load(std::memory_order_acquire);
    next.runningThreadId = m_currentThreadId;
    next.threads.reserve(m_threads.size());
    for (const auto &[id, item] : m_threads)
    {
        if (id < 0)
        {
            continue;
        }
        EeThreadSnapshot snapshot{};
        snapshot.id = id;
        const R5900Context &context = item.activeContext();
        snapshot.pc = context.pc;
        snapshot.ra = getRegU32(&context, 31);
        snapshot.sp = getRegU32(&context, 29);
        snapshot.contextGp = getRegU32(&context, 28);
        for (int r = 0; r < 4; ++r) { snapshot.gprV80fl[r] = getRegU32(&context, 4 + r); snapshot.gprV80fl[4 + r] = getRegU32(&context, 16 + r); } // PX21 V80fl
        snapshot.entry = item.entry;
        snapshot.stack = item.stack;
        snapshot.stackSize = item.stackSize;
        snapshot.gp = item.gp;
        snapshot.initialPriority = item.initialPriority;
        snapshot.currentPriority = item.currentPriority;
        snapshot.status = item.status;
        snapshot.waitReason = item.wait.reason;
        snapshot.waitId = waitObjectId(item.wait);
        snapshot.suspendCount = item.suspendCount;
        snapshot.wakeupCount = item.wakeupCount;
        snapshot.invocationDepth = static_cast<uint32_t>(item.invocations.size());
        next.threads.push_back(snapshot);
    }
    std::sort(next.threads.begin(), next.threads.end(), [](const auto &left, const auto &right)
              { return left.id < right.id; });
    next.semaphores.reserve(m_semaphores.size());
    for (const auto &[id, item] : m_semaphores)
    {
        next.semaphores.push_back(EeSemaphoreSnapshot{id,
                                                      item.count,
                                                      item.maxCount,
                                                      static_cast<uint32_t>(item.waiters.size())});
    }
    std::sort(next.semaphores.begin(), next.semaphores.end(), [](const auto &left, const auto &right)
              { return left.id < right.id; });
    next.eventFlags.reserve(m_eventFlags.size());
    for (const auto &[id, item] : m_eventFlags)
    {
        next.eventFlags.push_back(EeEventFlagSnapshot{id,
                                                      item.bits,
                                                      item.initBits,
                                                      item.attr,
                                                      static_cast<uint32_t>(item.waiters.size())});
    }
    std::sort(next.eventFlags.begin(), next.eventFlags.end(), [](const auto &left, const auto &right)
              { return left.id < right.id; });
    {
        std::lock_guard lock(m_snapshotMutex);
        m_snapshot = std::move(next);
    }
}

void EeScheduler::assertExecutor() const
{
    assert(m_executorThread == std::this_thread::get_id());
}

int EeScheduler::allocateThreadId()
{
    for (int attempts = 0; attempts <= kLastThreadId - kFirstThreadId; ++attempts)
    {
        const int candidate = m_nextThreadId;
        m_nextThreadId = candidate == kLastThreadId ? kFirstThreadId : candidate + 1;
        if (!m_threads.contains(candidate))
        {
            return candidate;
        }
    }
    return 0;
}

GuestThread &EeScheduler::acquireInvocationThread()
{
    for (auto &[id, candidate] : m_threads)
    {
        if (id < 0 && candidate.status == EeThreadStatus::Dormant && candidate.invocations.empty())
        {
            return candidate;
        }
    }

    GuestThread dispatcher{};
    dispatcher.id = m_nextInvocationThreadId--;
    dispatcher.initialPriority = 0;
    dispatcher.currentPriority = 0;
    dispatcher.status = EeThreadStatus::Dormant;
    return m_threads.emplace(dispatcher.id, std::move(dispatcher)).first->second;
}

void EeScheduler::enqueueReady(GuestThread &item, bool front)
{
    assert(item.currentPriority >= 0 && item.currentPriority < kPriorityCount);
    item.status = EeThreadStatus::Ready;
    auto &queue = m_readyQueues[item.currentPriority];
    if (front)
    {
        queue.push_front(item.id);
    }
    else
    {
        queue.push_back(item.id);
    }
}

void EeScheduler::removeReady(GuestThread &item)
{
    if (item.status != EeThreadStatus::Ready)
    {
        return;
    }
    auto &queue = m_readyQueues[item.currentPriority];
    auto it = std::find(queue.begin(), queue.end(), item.id);
    assert(it != queue.end());
    queue.erase(it);
}

GuestThread *EeScheduler::selectReady()
{
    for (auto &queue : m_readyQueues)
    {
        if (queue.empty())
        {
            continue;
        }
        const int id = queue.front();
        queue.pop_front();
        GuestThread *selected = thread(id);
        assert(selected != nullptr);
        assert(selected->status == EeThreadStatus::Ready);
        return selected;
    }
    return nullptr;
}

void EeScheduler::makeRunning(GuestThread &item)
{
    assert(m_currentThreadId == 0);
    assert(item.status == EeThreadStatus::Ready);
    item.status = EeThreadStatus::Running;
    m_currentThreadId = item.id;
    renewTimeSlice();
}

void EeScheduler::makeDormant(GuestThread &item)
{
    removeReady(item);
    removeFromWaitObject(item);
    item.status = EeThreadStatus::Dormant;
    item.wait = {};
    item.resumeCompletion = {};
    item.suspendCount = 0;
    item.wakeupCount = 0;
    px21fibrasV80vi::devolver(item.px21Fibra); // PX21 V80vi: thread parada no meio e terminada: a fibra e descartada
    for (GuestInvocation &inv : item.invocations) px21fibrasV80vi::devolver(inv.px21Fibra);
    item.invocations.clear();
}

void EeScheduler::removeFromWaitObject(GuestThread &item)
{
    const int id = item.id;
    if (item.wait.reason == EeWaitReason::Semaphore)
    {
        const int objectId = std::get<EeSemaphoreWait>(item.wait.payload).id;
        if (EeSemaphore *object = semaphore(objectId))
        {
            auto it = std::find(object->waiters.begin(), object->waiters.end(), id);
            if (it != object->waiters.end())
            {
                object->waiters.erase(it);
            }
        }
    }
    else if (item.wait.reason == EeWaitReason::EventFlag)
    {
        const int objectId = std::get<EeEventFlagWait>(item.wait.payload).id;
        if (EeEventFlag *object = eventFlag(objectId))
        {
            auto it = std::find(object->waiters.begin(), object->waiters.end(), id);
            if (it != object->waiters.end())
            {
                object->waiters.erase(it);
            }
        }
    }
    item.wait = {};
}

// PX21 V80rw (etapa 10f, diagnostico, desligado): PX21_DIAG_ESPERAS=1 conta onde cada thread do EE
// para (motivo, pc, ra, id do semaforo/flag) e imprime as 12 mais frequentes a cada 600 VBlanks.
// Serve para achar em que o laco de quadros do jogo espera (o VBlank prende a logica em 60).
namespace
{
    struct Px21EsperaV80rw
    {
        bool ligado = false;
        std::unordered_map<std::string, uint64_t> contagem;
        uint64_t ultimoTick = 0;
    };
    Px21EsperaV80rw &px21EsperasV80rw()
    {
        static Px21EsperaV80rw e = [] { Px21EsperaV80rw x; x.ligado = false; return x; }();
        return e;
    }
}

void EeScheduler::px21MarcarBloqueioV80vi(EeWaitState wait)
{
    GuestThread *self = currentThread();
    assert(self != nullptr);
    if (px21EsperasV80rw().ligado) // PX21 V80rw: diagnostico das esperas
    {
        auto &e = px21EsperasV80rw();
        const R5900Context &c = self->activeContext();
        const R5900Context *pc_ = &c;
        uint32_t idw = 0;
        if (wait.reason == EeWaitReason::Semaphore) idw = uint32_t(std::get<EeSemaphoreWait>(wait.payload).id);
        else if (wait.reason == EeWaitReason::EventFlag) idw = uint32_t(std::get<EeEventFlagWait>(wait.payload).id);
        char chave[96];
        std::snprintf(chave, sizeof(chave), "th%d motivo%u id%u pc=%06x ra=%06x", self->id, unsigned(wait.reason), idw,
                      unsigned(c.pc & 0xFFFFFFu), unsigned(GPR_U32(pc_, 31) & 0xFFFFFFu));
        ++e.contagem[chave];
        if (m_vsyncTick >= e.ultimoTick + 600u)
        {
            e.ultimoTick = m_vsyncTick;
            std::vector<std::pair<std::string, uint64_t>> v(e.contagem.begin(), e.contagem.end());
            std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.second > b.second; });
            e.contagem.clear();
        }
    }
    self->wait = std::move(wait);
    self->status = self->suspendCount == 0 ? EeThreadStatus::Waiting : EeThreadStatus::WaitingSuspended;
    m_currentThreadId = 0;
    publishSnapshot();
}

void EeScheduler::blockCurrent(EeWaitState wait)
{
    px21MarcarBloqueioV80vi(std::move(wait));
    px21OrigemV80vo = 5; // PX21 V80vo
    throw EeDispatcherTransfer{};
}

// PX21 V80vi: na fibra o bloqueio troca para o agendador e VOLTA quando a thread for retomada (o resultado ja foi posto no v0 por
// makeReady). Fora da fibra: o bloqueio de antes (excecao).
void EeScheduler::px21BloquearV80vi(EeWaitState wait)
{
    if (!px21fibrasV80vi::ligado() || !px21fibrasV80vi::atual)
        blockCurrent(std::move(wait));
    px21MarcarBloqueioV80vi(std::move(wait));
    px21fibrasV80vi::pausar();
}

void EeScheduler::makeReady(GuestThread &item, int result, bool interruptSafe)
{
    auto completion = std::move(item.wait.completion);
    item.wait = {};
    setReturnS32(&item.activeContext(), result);
    item.resumeCompletion = std::move(completion);
    if (item.suspendCount != 0)
    {
        item.status = EeThreadStatus::Suspended;
        return;
    }
    enqueueReady(item);
    requestPreemptionIfHigher(item, interruptSafe);
}

void EeScheduler::requestPreemptionIfHigher(const GuestThread &readyThread, bool interruptSafe)
{
    const GuestThread *running = currentThread();
    if (!running || readyThread.currentPriority >= running->currentPriority)
    {
        return;
    }
    m_rescheduleRequested = true;
    if (interruptSafe || m_insideInterrupt)
    {
        m_checkpointPending.store(true, std::memory_order_release);
    }
}

void EeScheduler::applyPendingPreemption()
{
    if (!m_rescheduleRequested)
    {
        return;
    }
    if (m_currentThreadId == 0)
    {
        m_rescheduleRequested = false;
        m_timeSliceExpired = false;
        return;
    }
    GuestThread *self = currentThread();
    assert(self != nullptr);
    enqueueReady(*self, !m_timeSliceExpired);
    m_currentThreadId = 0;
    m_rescheduleRequested = false;
    m_timeSliceExpired = false;
}

void EeScheduler::processPendingEvents()
{
    assertExecutor();
    processDueDeadlines();
    const uint32_t timerInterrupts = m_pendingEeTimerInterrupts;
    m_pendingEeTimerInterrupts = 0u;
    for (uint32_t timer = 0u; timer < 4u; ++timer)
    {
        if ((timerInterrupts & (1u << timer)) != 0u)
        {
            dispatchIrq(false, 9u + timer);
        }
    }
    // PX21 V80po (etapa 17): a fila local era uma std::deque criada a cada chamada (na libstdc++ aloca o mapa e um bloco mesmo vazia).
    // Agora so e criada quando ha evento (local: processEvent pode rodar codigo do jogo e reentrar aqui). Mesmos eventos, mesma ordem.
    bool temEventos;
    {
        std::lock_guard lock(m_eventMutex);
        temEventos = !m_events.empty();
    }
    if (temEventos)
    {
        std::deque<EeEvent> pending;
        {
            std::lock_guard lock(m_eventMutex);
            pending.swap(m_events);
        }
        for (const EeEvent &event : pending)
        {
            processEvent(event);
        }
    }

    {
        std::lock_guard lock(m_eventMutex);
        const uint64_t nextEventCycle = m_nextDeadlineCycle.load(std::memory_order_acquire);
        const bool cycleEventDue = nextEventCycle != 0u && m_eeCycle >= nextEventCycle;
        const bool pendingWork = !m_events.empty() || cycleEventDue || m_stopRequested.load(std::memory_order_acquire);
        m_checkpointPending.store(pendingWork, std::memory_order_release);
    }
    // Check after events and guest invocations have had a chance to run.
    // Sleeping does not clear any guest flag or fabricate a DMA completion.
    // WaitingSuspended retains the standard kernel resume semantics.
    std::vector<std::pair<int, unsigned>> framePollReady;
    std::vector<int> sinalV81o;
    for (const auto &[id, candidate] : m_threads)
    {
        if ((candidate.status != EeThreadStatus::Waiting &&
             candidate.status != EeThreadStatus::WaitingSuspended) ||
            candidate.wait.reason != EeWaitReason::External)
            continue;
        const auto &external = std::get<EeExternalWait>(candidate.wait.payload);
        if (external.type == px21sinal::kTipo) // PX21 V81o: espera por bits de uma palavra da memoria
        {
            if (px21sinal::caiu(m_rdram, external.token)) sinalV81o.push_back(id);
            continue;
        }
        if (external.type != px21NativeWaitV7::type ||
            external.token != px21NativeWaitV7::object ||
            !px21NativeWaitV7::target(candidate.activeContext()) || !m_rdram)
            continue;
        const unsigned reason = px21NativeWaitV7::ready(m_rdram, candidate.activeContext());
        if (reason) framePollReady.emplace_back(id, reason);
    }
    std::sort(sinalV81o.begin(), sinalV81o.end());
    for (const int id : sinalV81o) makeReady(*thread(id), KE_OK, false); // PX21 V81o
    std::sort(framePollReady.begin(), framePollReady.end());
    for (const auto &[id, reason] : framePollReady)
    {
        makeReady(*thread(id), KE_OK, false);
        px21NativeWaitV7::completed(reason);
    }
    // File/SIF work and idle-cycle advancement keep their original scheduler.
    // Wake only for a changed original predicate, then call the guest callback
    // again. WaitingSuspended retains the normal explicit-resume behavior.
    std::vector<std::pair<int,unsigned>> movieReady;
    for(const auto&[id,candidate]:m_threads){
        if((candidate.status!=EeThreadStatus::Waiting && candidate.status!=EeThreadStatus::WaitingSuspended) || candidate.wait.reason!=EeWaitReason::External)continue;
        const auto&external=std::get<EeExternalWait>(candidate.wait.payload);
        if(external.type!=b10or::movie::native::waitType)continue;
        if(const unsigned reason=b10or::movie::native::ready(m_rdram,external.token))movieReady.emplace_back(id,reason);
    }
    std::sort(movieReady.begin(),movieReady.end());
    for(const auto&[id,reason]:movieReady){
        const uint64_t ring=std::get<EeExternalWait>(thread(id)->wait.payload).token;
        makeReady(*thread(id),KE_OK,false);b10or::movie::native::completed(ring,reason);
    }
    applyPendingPreemption();
}

void EeScheduler::processDueDeadlines()
{
    for (;;)
    {
        std::vector<ScheduledEvent> due;
        std::chrono::steady_clock::time_point pacingDeadline{};
        {
            std::unique_lock lock(m_eventMutex);
            const auto now = std::chrono::steady_clock::now();
            for (const ScheduledEvent &item : m_deadlines)
            {
                if ((px21RelogioPcV80vi() || item.deadlineCycle <= m_eeCycle) && // PX21 V80vi: so a hora conta
                    (pacingDeadline == std::chrono::steady_clock::time_point{} ||
                     item.hostDeadline < pacingDeadline))
                {
                    pacingDeadline = item.hostDeadline;
                }
            }

            if (pacingDeadline == std::chrono::steady_clock::time_point{})
            {
                updateNextDeadline();
                return;
            }

            if (now < pacingDeadline && px21RelogioPcV80vi()) // PX21 V80vi: nada venceu ainda (sem espera de ritmo: o relogio avisa)
            {
                updateNextDeadline();
                return;
            }
            if (now < pacingDeadline)
            {
                px21CostsV9::Timer pacingCost(px21CostsV9::PacingWait);
                m_eventCv.wait_until(lock, pacingDeadline, [this]()
                                     { return !m_events.empty() ||
                                              m_stopRequested.load(std::memory_order_acquire); });
                if (!m_events.empty() || m_stopRequested.load(std::memory_order_acquire))
                {
                    updateNextDeadline();
                    return;
                }
            }

            const auto pacedNow = std::chrono::steady_clock::now();
            auto firstFuture = std::partition(m_deadlines.begin(), m_deadlines.end(),
                                              [this, pacedNow](const ScheduledEvent &item)
                                              { return (px21RelogioPcV80vi() || item.deadlineCycle <= m_eeCycle) && // PX21 V80vi
                                                       item.hostDeadline <= pacedNow; });
            due.insert(due.end(),
                       std::make_move_iterator(m_deadlines.begin()),
                       std::make_move_iterator(firstFuture));
            m_deadlines.erase(m_deadlines.begin(), firstFuture);
            updateNextDeadline();
        }

        std::sort(due.begin(), due.end(), [](const ScheduledEvent &left, const ScheduledEvent &right)
                  {
                      if (left.deadlineCycle != right.deadlineCycle)
                      {
                          return left.deadlineCycle < right.deadlineCycle;
                      }
                      if (left.event.type != right.event.type)
                      {
                          return left.event.type < right.event.type;
                      }
                      if (left.event.id != right.event.id)
                      {
                          return left.event.id < right.event.id;
                      }
                      return left.sequence < right.sequence; });

        if (due.empty())
        {
            return;
        }

        for (ScheduledEvent &scheduled : due)
        {
            if (scheduled.event.type == EeEventType::Px21Quadro)
            {
                // PX21 V80rx: o proximo toque do relogio do PC (0,5 ms com o ritmo ativo; 4 ms parado, so para perceber a luta)
                const auto agora = std::chrono::steady_clock::now();
                const bool ritmoAtivo = px21ritmo::ativo();
                px21passo::ritmoAcima().store(ritmoAtivo, std::memory_order_relaxed);
                const uint32_t us = ritmoAtivo || px21atrasada::vale() ? 500u : 4000u; // V81d: tambem para a troca atrasada
                // V80rx (2a): o prazo em CICLOS segue a mesma ancora (ciclo, hora) do proximo VBlank. Com m_eeCycle + us, o EE parado
                // so avancava ate o toque seguinte e nunca alcancava a hora: o VBlank caiu a ~10/s e o TIM1 via quadros de 2 ms
                // (teste 03/12: 830 trocas/s "a 144"). Assim a espera do jogo leva o relogio do EE junto com o do PC.
                const auto prazoHost = agora + std::chrono::microseconds(us);
                const int64_t faltaUs = std::chrono::duration_cast<std::chrono::microseconds>(m_vblankPaceHostV60 - prazoHost).count();
                uint64_t prazoCiclo = faltaUs > 0 ? m_vblankPaceCycleV60 - std::min<uint64_t>(m_vblankPaceCycleV60, microsecondsToEeCycles(uint64_t(faltaUs)))
                                                  : m_vblankPaceCycleV60;
                if (prazoCiclo <= m_eeCycle) prazoCiclo = m_eeCycle + 1u;
                scheduleEvent(prazoCiclo, prazoHost, EeEvent{EeEventType::Px21Quadro, 0, 0});
            }
            if (scheduled.event.type == EeEventType::VBlankStart)
            {
                auto hostBase = scheduled.hostDeadline;
                if (px21VblankNoCatchupV57())
                {
                    // PX21 V57: perdoa o atraso maior que um periodo.
                    const auto floor = std::chrono::steady_clock::now() - kVBlankPeriod;
                    if (hostBase < floor)
                    {
                        static uint64_t forgivenUs = 0u;
                        
                        forgivenUs += uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(floor - hostBase).count());
                        hostBase = floor;
                    }
                }
                scheduleEvent(scheduled.deadlineCycle + kVBlankDurationCycles,
                              hostBase + kVBlankDuration,
                              EeEvent{EeEventType::VBlankEnd, 0, m_vsyncTick + 1u});
                m_vblankPaceCycleV60 = scheduled.deadlineCycle + kVBlankPeriodCycles;
                m_vblankPaceHostV60 = hostBase + std::chrono::duration_cast<std::chrono::steady_clock::duration>(kVBlankPeriod + px21ritmo::ajusteVBlank()); // V80xi: preso a tela
                scheduleEvent(m_vblankPaceCycleV60, m_vblankPaceHostV60,
                              EeEvent{EeEventType::VBlankStart, 0, 0});
            }
            processEvent(scheduled.event);
        }
    }
}

void EeScheduler::processEvent(const EeEvent &event)
{
    switch (event.type)
    {
    case EeEventType::Stop:
        requestStop();
        break;
    case EeEventType::VBlankStart:
        ++m_vsyncTick;
        px21ritmo::vblanks().fetch_add(1u, std::memory_order_relaxed); // PX21 V80xi: passo exato do quadro a 60
        m_runtime.memory().gs().vsyncTick.store(m_vsyncTick, std::memory_order_release);
        if ((m_vsyncTick & 1u) != 0u)
        {
            m_runtime.memory().gs().csr.fetch_or(0x2000ull, std::memory_order_acq_rel);
        }
        else
        {
            m_runtime.memory().gs().csr.fetch_and(~0x2000ull, std::memory_order_acq_rel);
        }
        writeGuestU32(m_vsyncFlagAddress, 1u);
        if (m_vsyncTickAddress != 0u)
        {
            const uint32_t physical = m_vsyncTickAddress & 0x1FFFFFFFu;
            if (m_rdram && physical <= PS2_RAM_SIZE - sizeof(uint64_t))
            {
                std::memcpy(m_rdram + physical, &m_vsyncTick, sizeof(m_vsyncTick));
            }
        }
        m_vsyncFlagAddress = 0u;
        m_vsyncTickAddress = 0u;
        completeVSync(m_vsyncTick);
        if (m_gsVSyncCallback != 0u && m_runtime.hasFunction(m_gsVSyncCallback))
        {
            GuestInvocation invocation{};
            invocation.kind = GuestInvocationKind::GsCallback;
            invocation.context.pc = m_gsVSyncCallback;
            SET_GPR_U32(&invocation.context, 4, static_cast<uint32_t>(m_vsyncTick));
            SET_GPR_U32(&invocation.context, 28, m_gsVSyncCallbackGp);
            SET_GPR_U32(&invocation.context, 29, m_gsVSyncCallbackSp);
            SET_GPR_U32(&invocation.context, 31, 0u);
            queueInvocation(std::move(invocation));
        }
        dispatchIrq(false, 2u);
        break;
    case EeEventType::ExternalWake:
        completeExternalWait(event.id, event.value, KE_OK);
        break;
    case EeEventType::Px21Quadro: // PX21 V81u: a troca de quadro pelo relogio do PC usa variaveis de cada jogo: escrever aqui quando for ligar um jogo novo (modelo no Ben 10)
    {
        break;
    }
    case EeEventType::VBlankEnd:
        dispatchIrq(false, 3u);
        break;
    case EeEventType::Dmac:
        break;
    case EeEventType::Alarm:
    {
        auto it = m_alarms.find(static_cast<int>(event.id));
        if (it == m_alarms.end())
        {
            break;
        }
        const EeAlarm alarm = it->second;
        m_alarms.erase(it);
        GuestInvocation invocation{};
        invocation.kind = GuestInvocationKind::Alarm;
        invocation.context.pc = alarm.handler;
        SET_GPR_U32(&invocation.context, 4, static_cast<uint32_t>(alarm.id));
        SET_GPR_U32(&invocation.context, 5, static_cast<uint32_t>(alarm.ticks));
        SET_GPR_U32(&invocation.context, 6, alarm.argument);
        SET_GPR_U32(&invocation.context, 28, alarm.gp);
        SET_GPR_U32(&invocation.context, 29, 0u);
        SET_GPR_U32(&invocation.context, 31, 0u);
        queueInvocation(std::move(invocation));
        break;
    }
    }
}

void EeScheduler::finishEventWaiters(EeEventFlag &flag, bool interruptSafe)
{
    for (auto it = flag.waiters.begin(); it != flag.waiters.end();)
    {
        GuestThread *waiter = thread(*it);
        assert(waiter != nullptr);
        const EeEventFlagWait wait = std::get<EeEventFlagWait>(waiter->wait.payload);
        if (!eventCondition(flag.bits, wait.bits, wait.mode))
        {
            ++it;
            continue;
        }
        const uint32_t observed = flag.bits;
        writeGuestU32(wait.resultAddress, observed);
        if ((wait.mode & WEF_CLEAR_ALL) != 0u)
        {
            flag.bits = 0;
        }
        else if ((wait.mode & WEF_CLEAR) != 0u)
        {
            flag.bits &= ~wait.bits;
        }
        it = flag.waiters.erase(it);
        makeReady(*waiter, KE_OK, interruptSafe);
    }
}

bool EeScheduler::eventCondition(uint32_t current, uint32_t requested, uint32_t mode)
{
    return (mode & WEF_OR) != 0u ? (current & requested) != 0u
                                 : (current & requested) == requested;
}

int EeScheduler::waitObjectId(const EeWaitState &wait)
{
    switch (wait.reason)
    {
    case EeWaitReason::Semaphore:
        return std::get<EeSemaphoreWait>(wait.payload).id;
    case EeWaitReason::EventFlag:
        return std::get<EeEventFlagWait>(wait.payload).id;
    default:
        return 0;
    }
}

void EeScheduler::writeGuestU32(uint32_t address, uint32_t value)
{
    if (address == 0u)
    {
        return;
    }
    const uint32_t physical = address & 0x1FFFFFFFu;
    if (!m_rdram || physical > PS2_RAM_SIZE - sizeof(value))
    {
        return;
    }
    std::memcpy(m_rdram + physical, &value, sizeof(value));
}

void EeScheduler::waitForEvent()
{
    std::unique_lock lock(m_eventMutex);
    if (!m_events.empty() || m_stopRequested.load(std::memory_order_acquire))
    {
        return;
    }
    const uint64_t timerCycles = m_runtime.memory().cyclesUntilNextEeTimerInterrupt();
    const bool hasTimerDeadline = timerCycles != std::numeric_limits<uint64_t>::max();
    if (m_deadlines.empty() && !hasTimerDeadline)
    {
        px21CostsV9::Timer idleCost(px21CostsV9::IdleWait);
        m_eventCv.wait(lock, [this]()
                       { return !m_events.empty() || m_stopRequested.load(std::memory_order_acquire); });
        return;
    }

    uint64_t deadlineCycle = 0u;
    auto hostDeadline = std::chrono::steady_clock::time_point::max();
    if (!m_deadlines.empty())
    {
        const auto next = std::min_element(m_deadlines.begin(), m_deadlines.end(),
                                           [](const ScheduledEvent &left, const ScheduledEvent &right)
                                           {
                                               if (px21RelogioPcV80vi()) // PX21 V80vi: espera ate o prazo mais cedo pela hora
                                                   return left.hostDeadline != right.hostDeadline ? left.hostDeadline < right.hostDeadline
                                                                                                  : left.sequence < right.sequence;
                                               if (left.deadlineCycle != right.deadlineCycle)
                                               {
                                                   return left.deadlineCycle < right.deadlineCycle;
                                               }
                                               return left.sequence < right.sequence;
                                           });
        deadlineCycle = next->deadlineCycle;
        hostDeadline = next->hostDeadline;
    }
    if (hasTimerDeadline)
    {
        const auto timerHostDeadline = std::chrono::steady_clock::now() + eeCyclesToHostDuration(timerCycles);
        if (timerHostDeadline < hostDeadline)
        {
            deadlineCycle = m_eeCycle + timerCycles;
            hostDeadline = timerHostDeadline;
        }
    }

    bool signaled;
    {
        px21CostsV9::Timer idleCost(px21CostsV9::IdleWait);
        signaled = m_eventCv.wait_until(lock, hostDeadline, [this]()
                                       { return !m_events.empty() ||
                                                m_stopRequested.load(std::memory_order_acquire); });
    }
    if (!signaled)
    {
        const uint64_t elapsed = deadlineCycle > m_eeCycle ? deadlineCycle - m_eeCycle : 0u;
        lock.unlock();
        uint64_t remaining = elapsed;
        while (remaining > 0u)
        {
            const uint32_t step = static_cast<uint32_t>(std::min<uint64_t>(remaining, std::numeric_limits<uint32_t>::max()));
            accountCycles(step);
            remaining -= step;
        }
        m_checkpointPending.store(true, std::memory_order_release);
    }
}

void EeScheduler::scheduleEvent(uint64_t deadlineCycle,
                                std::chrono::steady_clock::time_point hostDeadline,
                                EeEvent event)
{
    {
        std::lock_guard lock(m_eventMutex);
        m_deadlines.push_back(ScheduledEvent{deadlineCycle, hostDeadline, event, ++m_eventSequence});
        updateNextDeadline();
    }
    m_eventCv.notify_one();
}

void EeScheduler::updateNextDeadline()
{
    if (px21RelogioPcV80vi()) // PX21 V80vi: o prazo vai para a thread de relogio (hora); nenhum prazo em ciclos no ponto seguro
    {
        int64_t p = INT64_MAX;
        for (const ScheduledEvent &e : m_deadlines)
            p = std::min<int64_t>(p, int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(e.hostDeadline.time_since_epoch()).count()));
        if (m_px21ProximaHoraV80vi.exchange(p, std::memory_order_acq_rel) != p)
            m_px21RelogioCvV80vi.notify_one();
        m_nextDeadlineCycle.store(0u, std::memory_order_release);
        return;
    }
    if (m_deadlines.empty())
    {
        m_nextDeadlineCycle.store(0u, std::memory_order_release);
        return;
    }
    const auto it = std::min_element(m_deadlines.begin(), m_deadlines.end(),
                                     [](const ScheduledEvent &left, const ScheduledEvent &right)
                                     {
                                         if (left.deadlineCycle != right.deadlineCycle)
                                         {
                                             return left.deadlineCycle < right.deadlineCycle;
                                         }
                                         return left.sequence < right.sequence;
                                     });
    m_nextDeadlineCycle.store(it->deadlineCycle, std::memory_order_release);
}

bool EeScheduler::hasReadyAtOrAbovePriority(int priority) const
{
    const int last = std::clamp(priority, 0, kPriorityCount - 1);
    for (int p = 0; p <= last; ++p)
    {
        if (!m_readyQueues[static_cast<size_t>(p)].empty())
        {
            return true;
        }
    }
    return false;
}

void EeScheduler::renewTimeSlice()
{
    m_sliceEndCycle = m_eeCycle + kDefaultTimeSliceCycles;
    m_timeSliceExpired = false;
    px21agendV80tk::proximo = 0u; // PX21 V80tk: a fatia mudou
}

void EeScheduler::copyMainContextToRuntime()
{
    const GuestThread *main = thread(kMainThreadId);
    if (main)
    {
        m_runtime.m_cpuContext = main->context;
    }
}

void EeScheduler::publishDebugContext(const R5900Context &context)
{
    m_runtime.m_debugPc.store(context.pc, std::memory_order_relaxed);
    m_runtime.m_debugRa.store(getRegU32(&context, 31), std::memory_order_relaxed);
    m_runtime.m_debugSp.store(getRegU32(&context, 29), std::memory_order_relaxed);
    m_runtime.m_debugGp.store(getRegU32(&context, 28), std::memory_order_relaxed);
}

void EeScheduler::publishIdleDebugContext()
{
    // Temporary IRQ/RPC/alarm invocations deliberately return to PC=0. Once
    // the scheduler is idle, show a real EE thread context instead of leaving
    // the debugger pinned to that completed dispatcher frame.
    const GuestThread *selected = thread(kMainThreadId);
    if (!selected)
    {
        for (const auto &[id, candidate] : m_threads)
        {
            if (id > 0 && candidate.status != EeThreadStatus::Dormant)
            {
                selected = &candidate;
                break;
            }
        }
    }

    if (selected)
    {
        publishDebugContext(selected->activeContext());
    }
}
