#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_paginas.h" // PX21 V80vw
#include "runtime/ee_scheduler.h" // PX21 V80vi
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/px21_agendador_v80tk.h" // PX21 V80tk
#include "runtime/reescrita/px21_hash_rapido.h" // PX21 V80tm
#include <cstdint>
#include "runtime/reescrita/px21_spr_origem.h" // V80pj
#include "runtime/reescrita/px21_tempo_pc.h"
// PX21 V80ls (diagnostico): envio da VIF1 em processamento (inicio/tamanho) e o ultimo DIRECT (ponteiro), para o censo do caminho antigo
#include <deque>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <new>

#include "runtime/ps2_memory.h"
#include "runtime/reescrita/px21_lista_estado.h" // V80ts
#include "runtime/ps2_address.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/reescrita/px21_estado_quadro.h" // V80ne
#include "runtime/reescrita/px21_aplicar_estado.h" // V80nm2: registro com as anotacoes do caminho da VU1
#include "ps2_log.h"
#include <atomic>
#include <chrono> // PX21 V80ie
#include <cstring>
#include <limits>
#include "ps2_runtime_macros.h" // PX21 V80hk (px21_2d_direto.h usa GPR_U32)
#include "runtime/reescrita/px21_cenario_ee.h" // PX21 V80hk
#include <stdexcept>
#include <algorithm>
#include <string>
#include <vector>

namespace
{
    inline void inRange(uint32_t offset, size_t bytes, size_t regionSize, const char *op, uint32_t address)
    {
        if (static_cast<uint64_t>(offset) + static_cast<uint64_t>(bytes) > static_cast<uint64_t>(regionSize))
        {
            throw std::runtime_error(std::string(op) + " out-of-bounds at address: 0x" + std::to_string(address));
        }
    }

    template <typename T>
    inline T loadScalar(const uint8_t *base, uint32_t offset, size_t regionSize, const char *op, uint32_t address)
    {
        inRange(offset, sizeof(T), regionSize, op, address);
        T value{};
        std::memcpy(&value, base + offset, sizeof(T));
        return value;
    }

    template <typename T>
    inline void storeScalar(uint8_t *base, uint32_t offset, size_t regionSize, T value, const char *op, uint32_t address)
    {
        inRange(offset, sizeof(T), regionSize, op, address);
        std::memcpy(base + offset, &value, sizeof(T));
    }

    inline bool isGsPrivReg(uint32_t addr)
    {
        return Ps2AddressInRange(addr, PS2_GS_PRIV_REG_BASE, PS2_GS_PRIV_REG_SIZE);
    }

    inline bool isIoRegister(uint32_t addr)
    {
        return Ps2AddressInRange(addr, PS2_IO_BASE, PS2_IO_SIZE);
    }

    inline uint64_t *gsRegPtr(GSRegisters &gs, uint32_t addr)
    {
        // Support both 64-bit base offsets and +4 dword aliases.
        uint32_t off = (addr - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        switch (off)
        {
        case 0x0000:
            return &gs.pmode;
        case 0x0010:
            return &gs.smode1;
        case 0x0020:
            return &gs.smode2;
        case 0x0030:
            return &gs.srfsh;
        case 0x0040:
            return &gs.synch1;
        case 0x0050:
            return &gs.synch2;
        case 0x0060:
            return &gs.syncv;
        case 0x0070:
            return &gs.dispfb1;
        case 0x0080:
            return &gs.display1;
        case 0x0090:
            return &gs.dispfb2;
        case 0x00A0:
            return &gs.display2;
        case 0x00B0:
            return &gs.extbuf;
        case 0x00C0:
            return &gs.extdata;
        case 0x00D0:
            return &gs.extwrite;
        case 0x00E0:
            return &gs.bgcolor;
        // CSR (offset 0x1000) is intentionally not handled here: it is
        // std::atomic<uint64_t> and no longer converts to uint64_t*. Callers must
        // check for offset 0x1000 themselves and go through writeCsrHalf/
        // writeCsrFull/gs.csr.load() instead of gsRegPtr().
        case 0x1010:
            return &gs.imr;
        case 0x1040:
            return &gs.busdir;
        case 0x1080:
            return &gs.siglblid;
        default:
            return nullptr;
        }
    }

    constexpr uint32_t kGsCsrRegOffset = 0x1000u;

    // Atomically apply a 32-bit write to one half (off=0 low dword, off=4 high
    // dword) of the GS CSR register. Bits 0..1 of the low dword (SIGNAL/FINISH) are
    // write-one-to-clear; everything else is a plain merge. Uses compare_exchange
    // so the whole read-modify-write is a single atomic step -- this register is
    // also touched by the vsync worker (FIELD bit) and the GIF (SIGNAL/FINISH) on
    // other threads, so a load-then-store here would race with them.
    inline void writeCsrHalf(std::atomic<uint64_t> &csr, uint32_t off, uint32_t value)
    {
        constexpr uint32_t kW1cMask = 0x3u;
        uint64_t expected = csr.load();
        uint64_t desired;
        do
        {
            if (off == 0u)
            {
                uint32_t oldLow = static_cast<uint32_t>(expected & 0xFFFFFFFFull);
                uint32_t mergedLow = (oldLow & kW1cMask) | (value & ~kW1cMask);
                desired = (expected & 0xFFFFFFFF00000000ull) | static_cast<uint64_t>(mergedLow);
                desired &= ~static_cast<uint64_t>(value & kW1cMask);
            }
            else
            {
                uint64_t mask = 0xFFFFFFFFull << (off * 8u);
                desired = (expected & ~mask) | (static_cast<uint64_t>(value) << (off * 8u));
            }
        } while (!csr.compare_exchange_weak(expected, desired));
    }

    // Same as writeCsrHalf but for a full 64-bit CSR write (bits 0..1 are still
    // write-one-to-clear against the current value).
    inline void writeCsrFull(std::atomic<uint64_t> &csr, uint64_t value)
    {
        constexpr uint64_t kW1cMask = 0x3ull;
        uint64_t expected = csr.load();
        uint64_t desired;
        do
        {
            desired = (expected & kW1cMask) | (value & ~kW1cMask);
            desired &= ~(value & kW1cMask);
        } while (!csr.compare_exchange_weak(expected, desired));
    }

    constexpr std::array<uint32_t, 4> kEeTimerBases = {
        0x10000000u,
        0x10000800u,
        0x10001000u,
        0x10001800u,
    };
    constexpr uint32_t kEeTimerCountOffset = 0x00u;
    constexpr uint32_t kEeTimerModeOffset = 0x10u;
    constexpr uint32_t kEeTimerCompareOffset = 0x20u;
    constexpr uint32_t kEeTimerHoldOffset = 0x30u;
    constexpr uint32_t kEeTimerModeClksMask = 0x3u;
    constexpr uint32_t kEeTimerModeConfigMask = 0x3FFu;
    constexpr uint32_t kEeTimerModeStatusMask = 0xC00u;
    constexpr uint32_t kEeTimerModeZret = 1u << 6;
    constexpr uint32_t kEeTimerModeCue = 1u << 7;
    constexpr uint32_t kEeTimerModeCmpe = 1u << 8;
    constexpr uint32_t kEeTimerModeOvfe = 1u << 9;
    constexpr uint32_t kEeTimerModeEquf = 1u << 10;
    constexpr uint32_t kEeTimerModeOvff = 1u << 11;
    constexpr uint64_t kEeClockHz = 294912000ull;
    constexpr std::array<uint64_t, 4> kEeTimerClockHz = {
        147456000ull,
        9216000ull,
        576000ull,
        15734ull,
    };

    inline bool decodeEeTimerRegister(uint32_t address, size_t &timerIndex, uint32_t &offset)
    {
        for (size_t index = 0; index < kEeTimerBases.size(); ++index)
        {
            const uint32_t candidateOffset = address - kEeTimerBases[index];
            if (candidateOffset == kEeTimerCountOffset ||
                candidateOffset == kEeTimerModeOffset ||
                candidateOffset == kEeTimerCompareOffset ||
                (index < 2u && candidateOffset == kEeTimerHoldOffset))
            {
                timerIndex = index;
                offset = candidateOffset;
                return true;
            }
        }
        return false;
    }

    constexpr uint64_t ticksUntilMatch(uint32_t count, uint32_t target)
    {
        const uint32_t distance = (target - count) & 0xFFFFu;
        return distance == 0u ? 0x10000ull : static_cast<uint64_t>(distance);
    }

    struct DmaTagView
    {
        uint16_t qwc = 0;
        uint8_t id = 0;
        bool irq = false;
        uint32_t addr = 0;
        uint32_t upper = 0;
    };

    inline DmaTagView decodeDmaTag(uint64_t tag)
    {
        DmaTagView out{};
        out.qwc = static_cast<uint16_t>(tag & 0xFFFFu);
        out.id = static_cast<uint8_t>((tag >> 28u) & 0x7u);
        out.irq = ((tag >> 31u) & 0x1ull) != 0ull;
        out.addr = static_cast<uint32_t>((tag >> 32u) & 0x7FFFFFFFu);
        out.upper = static_cast<uint32_t>((tag >> 16u) & 0xFFFFu);
        return out;
    }

    inline uint32_t gifTagNloop(uint64_t tagLo)
    {
        return static_cast<uint32_t>(tagLo & 0x7FFFu);
    }

    inline uint8_t gifTagFlg(uint64_t tagLo)
    {
        return static_cast<uint8_t>((tagLo >> 58u) & 0x3u);
    }

    inline uint32_t gifTagNreg(uint64_t tagLo)
    {
        uint32_t nreg = static_cast<uint32_t>((tagLo >> 60u) & 0xFu);
        return nreg == 0u ? 16u : nreg;
    }

}

// Helpers for GS VRAM addressing (PSMCT32 path).
static inline uint32_t gs_vram_offset(uint32_t basePage, uint32_t x, uint32_t y, uint32_t fbw)
{
    // basePage is in 2048-byte units; fbw is in blocks of 64 pixels.
    uint32_t strideBytes = fbw * 64 * 4;
    return basePage * 2048 + y * strideBytes + x * 4;
}


PS2Memory::PS2Memory()
    : m_rdram(nullptr), m_scratchpad(nullptr), iop_ram(nullptr), m_lista(std::make_unique<ListaPc>(*this)) // V80ts
{
    ps2SetScratchpadHostPtr(nullptr);
}

PS2Memory::~PS2Memory()
{
    m_px21Async.reset(); // PX21 V52: termina a fila antes de liberar a memoria que ela usa.
    if (m_rdram)
    {
        
        if (m_ben10MappedRamBytes) px21ram::liberar(m_rdram,m_ben10MappedRamBytes);
        else delete[] m_rdram;
        m_ben10MappedRamBytes=0;
        m_rdram = nullptr;
    }

    if (m_scratchpad)
    {
        ps2SetScratchpadHostPtr(nullptr);
        delete[] m_scratchpad;
        m_scratchpad = nullptr;
    }


    if (m_vu0Data)
    {
        delete[] m_vu0Data;
        m_vu0Data = nullptr;
    }

    if (iop_ram)
    {
        delete[] iop_ram;
        iop_ram = nullptr;
    }
}

bool PS2Memory::initialize(size_t ramSize)
{
    auto cleanup = [this]()
    {
        
        if (m_rdram && m_ben10MappedRamBytes) px21ram::liberar(m_rdram,m_ben10MappedRamBytes);
        else delete[] m_rdram;
        m_ben10MappedRamBytes=0;
        delete[] m_scratchpad;
        delete[] iop_ram;
        delete[] m_vu0Data;
        m_rdram = nullptr;
        m_scratchpad = nullptr;
        ps2SetScratchpadHostPtr(nullptr);
        iop_ram = nullptr;
        m_vu0Data = nullptr;
    };

    m_px21Async.reset(); // PX21 V52: a fila termina antes de a memoria ser trocada.
    cleanup();
    m_dmaStartCount.store(0, std::memory_order_relaxed);
    m_gsWriteCount.store(0, std::memory_order_relaxed);
    m_vifWriteCount.store(0, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(m_completedDmacMutex);
        m_completedDmacCauses.clear();
    }
    m_codeRegions.clear();
    resetEeTimers();

    try
    {
        // Allocate main RAM
        // mmap is page-aligned and owns its pages exclusively.
        // PX21 V81q: um caminho so para Linux, macOS e Windows (px21_ram.h), com a 1a pagina repetida depois do fim (V80vv)
        m_ben10MappedRamBytes=(ramSize+px21ram::espelho()-1)&~(px21ram::espelho()-1);
        m_rdram=px21ram::alocar(m_ben10MappedRamBytes);
        if (!m_rdram) { std::fprintf(stderr,"[PX21-RAM-V80vv] nao consegui espelhar a RAM: o jogo nao pode seguir\n"); std::abort(); }
        px21paginas::instalar(m_rdram); // PX21 V80vw: rastreador de escritas por pagina
        std::memset(m_rdram,0,ramSize);

        // Allocate scratchpad
        m_scratchpad = new uint8_t[PS2_SCRATCHPAD_SIZE];
        std::memset(m_scratchpad, 0, PS2_SCRATCHPAD_SIZE);
        ps2SetScratchpadHostPtr(m_scratchpad);

        // Initialize EE TLB entries (R5900 has 48 entries).
        m_tlbEntries.assign(48, TLBEntry{0, 0, 0, false});

        // Allocate IOP RAM
        iop_ram = new uint8_t[2 * 1024 * 1024]; // 2MB

        // Initialize IOP RAM with zeros
        std::memset(iop_ram, 0, 2 * 1024 * 1024);

        // Initialize I/O registers
        m_ioRegisters.clear();

        // Initialize GS registers
        memset(&gs_regs, 0, sizeof(gs_regs));
        // memset zero-fills std::atomic<uint64_t>::csr's bytes, which is not itself
        // a guaranteed-valid atomic store; make the zero-initialization explicit.
        gs_regs.csr.store(0);
        gs_regs.dispfb1 = (0ULL << 0) | (10ULL << 9) | (0ULL << 15) | (0ULL << 32) | (0ULL << 43);
        gs_regs.display1 = (0ULL << 0) | (0ULL << 12) | (0ULL << 23) | (0ULL << 27) | (639ULL << 32) | (447ULL << 44);
        gs_regs.dispfb2 = gs_regs.dispfb1;
        gs_regs.display2 = gs_regs.display1;

        // PX21 V80ts: os 4 MB da VRAM do GS nao sao mais alocados (ninguem lia nem escrevia)
        // PX21 V80un (etapa 19): sem VIF0 e sem memoria de codigo da VU0. Sobra a mesa de 4 KB dos calculos (contato e paleta dos modelos).
        m_vu0Data = new uint8_t[PS2_VU0_DATA_SIZE];
        std::memset(m_vu0Data, 0, PS2_VU0_DATA_SIZE);

        // Initialize DMA registers
        memset(dma_regs, 0, sizeof(dma_regs));

        if (Px21Vif1AsyncV52::enabledByEnv())
            m_px21Async = std::make_unique<Px21Vif1AsyncV52>(); // PX21 V52

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << "Error initializing PS2 memory: " << e.what() << std::endl;
        cleanup();
        return false;
    }
}

std::vector<uint8_t> px21PegarListaV80tm(); // PX21 V80tm (definida perto de px21ProcessFromChcrV52)
void PS2Memory::resetEeTimers() noexcept
{
    m_eeTimers = {};
    px21agendV80tk::marcaTimers = px21agendV80tk::agora(); px21agendV80tk::proximo = 0u; // PX21 V80tk
}

// PX21 V80ot (etapa 17: EE como codigo de PC): TIMERS DO EE APLICADOS SO QUANDO PRECISA. Antes, a cada ponto seguro do EE
// (milhoes por segundo), advanceEeTimers fazia uma busca num unordered_map (GIF_STAT) e as contas dos 4 timers (~4,6% da thread do
// jogo no perf). Agora os ciclos ficam pendentes e sao aplicados (com a MESMA conta, de uma vez) quando chegam ao limite =
// cyclesUntilNextEeTimerInterrupt (arredondado para cima: o evento cai no mesmo ponto seguro de antes), ou antes de qualquer
// leitura/escrita de registro de timer ou do calculo do proximo evento (o valor lido e sempre o exato). O FQC do GIF_STAT (que o
// original zerava a cada ponto seguro) e zerado na leitura do GIF_STAT se houve ponto seguro depois de ele ser marcado.
// PX21_TIMERS_PREGUICOS=0 volta ao calculo em todo ponto seguro.
namespace px21timersV80ot {
uint64_t pend = 0, limite = 0;
bool limiteOk = false, aplicando = false, forcar = false;
uint32_t mascaraGuardada = 0u;
std::atomic<uint64_t> pontos{0}, pontoFqc{0};

} // namespace px21timersV80ot
// PX21 V80tk: com o agendador simples os ciclos desde a marca ainda nao entraram no pendente; entram aqui (valor exato).
static void px21AbsorverTimersV80tk() {
    namespace T = px21timersV80ot; namespace A = px21agendV80tk;
    if (!A::ligado() || T::aplicando) return;
    const uint64_t agora = A::agora();
    if (agora == A::marcaTimers) return;
    T::pend += agora - A::marcaTimers;
    T::pontos.store(T::pontos.load(std::memory_order_relaxed) + 1u, std::memory_order_relaxed);
    A::marcaTimers = agora;
}
static void px21AplicarTimersV80ot(PS2Memory &m) {
    namespace T = px21timersV80ot;
    px21AbsorverTimersV80tk(); // PX21 V80tk
    if (T::aplicando || !T::pend) return;
    T::forcar = true;
    T::mascaraGuardada |= m.advanceEeTimers(0u);
}

// PX21 V80tk: quantos ciclos do EE faltam para os timers precisarem ser aplicados (mesma regra do V80ot: pendente >= limite).
uint64_t px21CiclosAteTimerV80tk(PS2Memory &m) noexcept
{
    namespace T = px21timersV80ot;
    if (!T::limiteOk)
    {
        T::limiteOk = true;
        T::limite = m.cyclesUntilNextEeTimerInterrupt();
        if (T::limite > (1ull << 22)) T::limite = 1ull << 22;
    }
    return T::limite > T::pend ? T::limite - T::pend : 1u;
}

uint32_t PS2Memory::advanceEeTimers(uint64_t eeCycles) noexcept
{
    namespace T = px21timersV80ot;
    if (!T::aplicando)
    {
        if (!T::limiteOk) // aqui o pendente e sempre 0 (inicio, logo depois de aplicar ou de uma escrita de timer)
        {
            T::limiteOk = true;
            T::limite = cyclesUntilNextEeTimerInterrupt();
            if (T::limite > (1ull << 22)) T::limite = 1ull << 22; // reaplica de vez em quando mesmo sem evento perto
        }
        if (eeCycles)
        {
            T::pontos.store(T::pontos.load(std::memory_order_relaxed) + 1u, std::memory_order_relaxed); // so a thread do jogo escreve: sem trava
            T::pend += eeCycles;
        }
        uint32_t guardada = T::mascaraGuardada;
        T::mascaraGuardada = 0u;
        if (!T::forcar && T::pend < T::limite)
            return guardada;
        T::forcar = false;
        if (!T::pend)
            return guardada;
        const uint64_t c = T::pend;
        T::pend = 0u;
        T::aplicando = true;
        guardada |= advanceEeTimers(c);
        T::aplicando = false;
        T::limiteOk = false;
        
        return guardada;
    }
    if (eeCycles == 0u)
    {
        return 0u;
    }


    uint32_t interruptMask = 0u;
    for (size_t index = 0; index < m_eeTimers.size(); ++index)
    {
        EeTimer &timer = m_eeTimers[index];
        if ((timer.mode & kEeTimerModeCue) == 0u)
        {
            continue;
        }

        const uint64_t clockHz = kEeTimerClockHz[timer.mode & kEeTimerModeClksMask];
        const uint64_t wholeSeconds = eeCycles / kEeClockHz;
        const uint64_t remainingCycles = eeCycles % kEeClockHz;
        const uint64_t scaled = remainingCycles * clockHz + timer.clockRemainder;
        const uint64_t ticks = wholeSeconds * clockHz + scaled / kEeClockHz;
        timer.clockRemainder = scaled % kEeClockHz;
        if (ticks == 0u)
        {
            continue;
        }

        const uint32_t oldCount = timer.count & 0xFFFFu;
        const uint32_t compare = timer.compare & 0xFFFFu;
        const uint64_t compareDistance = ticksUntilMatch(oldCount, compare);
        const uint64_t overflowDistance = 0x10000ull - oldCount;
        const bool zeroReturn = (timer.mode & kEeTimerModeZret) != 0u;
        const bool compareReached = ticks >= compareDistance;
        bool overflowReached = false;

        if (zeroReturn)
        {
            overflowReached = ticks >= overflowDistance && overflowDistance <= compareDistance;
            if (compareReached)
            {
                const uint64_t remaining = ticks - compareDistance;
                timer.count = compare == 0u
                                  ? static_cast<uint32_t>(remaining & 0xFFFFu)
                                  : static_cast<uint32_t>(remaining % compare);
            }
            else
            {
                timer.count = static_cast<uint32_t>((oldCount + ticks) & 0xFFFFu);
            }
        }
        else
        {
            overflowReached = ticks >= overflowDistance;
            timer.count = static_cast<uint32_t>((oldCount + ticks) & 0xFFFFu);
        }

        if (compareReached && (timer.mode & kEeTimerModeCmpe) != 0u && (timer.mode & kEeTimerModeEquf) == 0u)
        {
            timer.mode |= kEeTimerModeEquf;
            interruptMask |= 1u << index;
        }
        if (overflowReached && (timer.mode & kEeTimerModeOvfe) != 0u && (timer.mode & kEeTimerModeOvff) == 0u)
        {
            timer.mode |= kEeTimerModeOvff;
            interruptMask |= 1u << index;
        }
    }
    return interruptMask;
}

uint64_t PS2Memory::cyclesUntilNextEeTimerInterrupt() const noexcept
{
    if (!px21timersV80ot::aplicando) px21AplicarTimersV80ot(const_cast<PS2Memory &>(*this)); // V80ot: o pendente entra antes
    uint64_t nearest = std::numeric_limits<uint64_t>::max();
    for (const EeTimer &timer : m_eeTimers)
    {
        if ((timer.mode & kEeTimerModeCue) == 0u)
        {
            continue;
        }

        const uint32_t count = timer.count & 0xFFFFu;
        const uint32_t compare = timer.compare & 0xFFFFu;
        const uint64_t compareDistance = ticksUntilMatch(count, compare);
        const uint64_t overflowDistance = 0x10000ull - count;
        uint64_t eventTicks = std::numeric_limits<uint64_t>::max();

        if ((timer.mode & kEeTimerModeCmpe) != 0u &&
            (timer.mode & kEeTimerModeEquf) == 0u)
        {
            eventTicks = compareDistance;
        }
        const bool overflowCanOccur = (timer.mode & kEeTimerModeZret) == 0u ||
                                      overflowDistance <= compareDistance;
        if (overflowCanOccur &&
            (timer.mode & kEeTimerModeOvfe) != 0u &&
            (timer.mode & kEeTimerModeOvff) == 0u)
        {
            eventTicks = std::min(eventTicks, overflowDistance);
        }
        if (eventTicks == std::numeric_limits<uint64_t>::max())
        {
            continue;
        }

        const uint64_t clockHz = kEeTimerClockHz[timer.mode & kEeTimerModeClksMask];
        const uint64_t numerator = eventTicks * kEeClockHz - timer.clockRemainder;
        const uint64_t cycles = (numerator + clockHz - 1u) / clockHz;
        nearest = std::min(nearest, std::max<uint64_t>(1u, cycles));
    }
    return nearest;
}

bool PS2Memory::isScratchpad(uint32_t address) const
{
    return ps2IsScratchpadAddress(address);
}

// PX21 V80uy: mapVuMemory saiu (a mesa de 4 KB e um vetor comum, lido direto pelos helpers; a VU1 nao existe mais)

uint32_t PS2Memory::translateAddress(uint32_t virtualAddress)
{
    if (isScratchpad(virtualAddress))
    {
        return ps2ScratchpadOffset(virtualAddress);
    }

    // EE uncached aliases of main RAM (per PS2 memory map):
    //   0x20000000-0x3FFFFFFF -> 32MB mirror of RDRAM
    // This includes the accelerated window rooted at 0x30100000.
    if (Ps2IsUncachedRamMirrorAddress(virtualAddress))
    {
        return virtualAddress & PS2_RAM_MASK;
    }

    // KSEG0/KSEG1 direct-mapped window.
    if (Ps2IsKseg01Address(virtualAddress))
    {
        return Ps2DirectMappedPhysicalAddress(virtualAddress);
    }

    // In this runtime, low segments are treated as physical-style addresses already.
    if (virtualAddress < 0x80000000)
    {
        return virtualAddress;
    }

    // KSEG2/KSEG3 are TLB mapped.
    if (Ps2IsKseg23Address(virtualAddress))
    {
        for (const auto &entry : m_tlbEntries)
        {
            if (entry.valid)
            {
                // PageMask uses bits [24:13]. Build an address-level mask (plus 4KB base page bits).
                const uint32_t mask = entry.mask & 0x01FFE000u;
                const uint32_t compareMask = ~(mask | 0xFFFu);
                if ((virtualAddress & compareMask) == (entry.vpn & compareMask))
                {
                    // TLB hit
                    const uint32_t pageOffsetMask = mask | 0xFFFu;
                    const uint32_t physBase = entry.pfn << 12;
                    return physBase | (virtualAddress & pageOffsetMask);
                }
            }
        }
        throw std::runtime_error("TLB miss for address: 0x" + std::to_string(virtualAddress));
    }

    return virtualAddress;
}

bool PS2Memory::tlbRead(uint32_t index, uint32_t &vpn, uint32_t &pfn, uint32_t &mask, bool &valid) const
{
    if (index >= m_tlbEntries.size())
    {
        return false;
    }

    const TLBEntry &entry = m_tlbEntries[index];
    vpn = entry.vpn;
    pfn = entry.pfn;
    mask = entry.mask;
    valid = entry.valid;
    return true;
}

bool PS2Memory::tlbWrite(uint32_t index, uint32_t vpn, uint32_t pfn, uint32_t mask, bool valid)
{
    if (index >= m_tlbEntries.size())
    {
        return false;
    }

    TLBEntry &entry = m_tlbEntries[index];
    entry.vpn = vpn & 0xFFFFF000u;
    entry.pfn = pfn & 0x000FFFFFu;
    entry.mask = mask & 0x01FFE000u;
    entry.valid = valid;
    return true;
}

int32_t PS2Memory::tlbProbe(uint32_t vpn) const
{
    const uint32_t normalizedVpn = vpn & 0xFFFFF000u;
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_tlbEntries.size()); ++i)
    {
        const TLBEntry &entry = m_tlbEntries[i];
        if (!entry.valid)
        {
            continue;
        }

        const uint32_t mask = entry.mask & 0x01FFE000u;
        const uint32_t compareMask = ~(mask | 0xFFFu);
        if ((normalizedVpn & compareMask) == (entry.vpn & compareMask))
        {
            return static_cast<int32_t>(i);
        }
    }

    return -1;
}

uint8_t PS2Memory::read8(uint32_t address)
{
    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        return m_scratchpad[physAddr];
    }
    if (physAddr < PS2_RAM_SIZE)
    {
        return m_rdram[physAddr];
    }
    if (isIoRegister(physAddr)) // V80uy: sem memoria da VU
    {
        uint32_t regAddr = physAddr & ~0x3;
        uint32_t value = readIORegister(regAddr);
        uint32_t shift = (physAddr & 3) * 8;
        return static_cast<uint8_t>((value >> shift) & 0xFF);
    }

    return 0;
}

uint16_t PS2Memory::read16(uint32_t address)
{
    if (address & 1)
    {
        throw std::runtime_error("Unaligned 16-bit read at address: 0x" + std::to_string(address));
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        return loadScalar<uint16_t>(m_scratchpad, physAddr, PS2_SCRATCHPAD_SIZE, "read16 scratchpad", address);
    }
    if (physAddr < PS2_RAM_SIZE)
    {
        return loadScalar<uint16_t>(m_rdram, physAddr, PS2_RAM_SIZE, "read16 rdram", address);
    }
    if (isIoRegister(physAddr)) // V80uy: sem memoria da VU
    {
        uint32_t regAddr = physAddr & ~0x3;
        uint32_t value = readIORegister(regAddr);
        uint32_t shift = (physAddr & 2) * 8;
        return static_cast<uint16_t>((value >> shift) & 0xFFFF);
    }

    return 0;
}

uint32_t PS2Memory::read32(uint32_t address)
{
    if (address & 3)
    {
        throw std::runtime_error("Unaligned 32-bit read at address: 0x" + std::to_string(address));
    }

    if (isGsPrivReg(address))
    {
        if (m_px21Async) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGsPrivileged); // PX21 V52: SIGNAL/FINISH/LABEL e troca de quadro.
        uint32_t off = address & 7;
        const uint32_t regOff = (address - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        if (regOff == kGsCsrRegOffset)
        {
            uint64_t val = gs_regs.csr.load();
            return (uint32_t)(val >> (off * 8));
        }
        uint64_t *reg = gsRegPtr(gs_regs, address);
        if (!reg)
            return 0;
        uint64_t val = *reg;
        return (uint32_t)(val >> (off * 8));
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        return loadScalar<uint32_t>(m_scratchpad, physAddr, PS2_SCRATCHPAD_SIZE, "read32 scratchpad", address);
    }
    if (physAddr < PS2_RAM_SIZE)
    {
        return loadScalar<uint32_t>(m_rdram, physAddr, PS2_RAM_SIZE, "read32 rdram", address);
    }
    if (isIoRegister(physAddr)) // V80uy: sem memoria da VU
    {
        return readIORegister(physAddr);
    }

    return 0;
}

uint64_t PS2Memory::read64(uint32_t address)
{
    if (address & 7)
    {
        throw std::runtime_error("Unaligned 64-bit read at address: 0x" + std::to_string(address));
    }

    if (isGsPrivReg(address))
    {
        if (m_px21Async) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGsPrivileged); // PX21 V52: SIGNAL/FINISH/LABEL e troca de quadro.
        const uint32_t regOff = (address - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        if (regOff == kGsCsrRegOffset)
        {
            return gs_regs.csr.load();
        }
        uint64_t *reg = gsRegPtr(gs_regs, address);
        return reg ? *reg : 0;
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        return loadScalar<uint64_t>(m_scratchpad, physAddr, PS2_SCRATCHPAD_SIZE, "read64 scratchpad", address);
    }
    if (physAddr < PS2_RAM_SIZE)
    {
        return loadScalar<uint64_t>(m_rdram, physAddr, PS2_RAM_SIZE, "read64 rdram", address);
    }

    // 64-bit IO read: compose from the two adjacent 32-bit IO register slots
    // to avoid any side-effects from read32 handlers.
    if (isIoRegister(address))
    {
        if (m_px21Async && px21IoObservesVif1V52(address, false, 0u)) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGifVifRegister); // PX21 V52
        uint32_t lo = m_ioRegisters.count(address) ? m_ioRegisters[address] : 0u;
        uint32_t hi = m_ioRegisters.count(address + 4) ? m_ioRegisters[address + 4] : 0u;
        return static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
    }
    return (uint64_t)read32(address) | ((uint64_t)read32(address + 4) << 32);
}

__m128i PS2Memory::read128(uint32_t address)
{
    if (address & 15)
    {
        throw std::runtime_error("Unaligned 128-bit read at address: 0x" + std::to_string(address));
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        inRange(physAddr, sizeof(__m128i), PS2_SCRATCHPAD_SIZE, "read128 scratchpad", address);
        return _mm_loadu_si128(reinterpret_cast<__m128i *>(&m_scratchpad[physAddr]));
    }
    if (physAddr < PS2_RAM_SIZE)
    {
        inRange(physAddr, sizeof(__m128i), PS2_RAM_SIZE, "read128 rdram", address);
        return _mm_loadu_si128(reinterpret_cast<__m128i *>(&m_rdram[physAddr]));
    }

    // 128-bit reads are primarily for quad-word loads in the EE, which are only valid for RAM areas
    // Return zeroes for unsupported areas
    return _mm_setzero_si128();
}

void PS2Memory::write8(uint32_t address, uint8_t value)
{
    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        m_scratchpad[physAddr] = value;
    }
    else if (physAddr < PS2_RAM_SIZE)
    {
        m_rdram[physAddr] = value;
    }
    if (isIoRegister(physAddr))
    {
        // IO registers - handle byte writes by modifying the appropriate byte in the word
        uint32_t regAddr = physAddr & ~0x3;
        uint32_t shift = (physAddr & 3) * 8;
        uint32_t mask = ~(0xFF << shift);
        uint32_t newValue = (m_ioRegisters[regAddr] & mask) | ((uint32_t)value << shift);
        writeIORegister(regAddr, newValue);
    }
}

void PS2Memory::write16(uint32_t address, uint16_t value)
{
    if (address & 1)
    {
        throw std::runtime_error("Unaligned 16-bit write at address: 0x" + std::to_string(address));
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        storeScalar<uint16_t>(m_scratchpad, physAddr, PS2_SCRATCHPAD_SIZE, value, "write16 scratchpad", address);
    }
    else if (physAddr < PS2_RAM_SIZE)
    {
        storeScalar<uint16_t>(m_rdram, physAddr, PS2_RAM_SIZE, value, "write16 rdram", address);
    }
    if (isIoRegister(physAddr))
    {
        uint32_t regAddr = physAddr & ~0x3;
        uint32_t shift = (physAddr & 2) * 8;
        uint32_t mask = ~(0xFFFF << shift);
        uint32_t newValue = (m_ioRegisters[regAddr] & mask) | ((uint32_t)value << shift);
        writeIORegister(regAddr, newValue);
    }
}

void PS2Memory::write32(uint32_t address, uint32_t value)
{
    if (address & 3)
    {
        throw std::runtime_error("Unaligned 32-bit write at address: 0x" + std::to_string(address));
    }

    if (isGsPrivReg(address))
    {
        if (m_px21Async) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGsPrivileged); // PX21 V52: SIGNAL/FINISH/LABEL e troca de quadro.
        uint32_t off = address & 7;
        const uint32_t regOff = (address - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        if (regOff == kGsCsrRegOffset)
        {
            // CSR: bits 0..1 of the low dword are write-one-to-clear status bits.
            // Done as a single atomic RMW -- see writeCsrHalf's comment.
            writeCsrHalf(gs_regs.csr, off, value);
        }
        else if (uint64_t *reg = gsRegPtr(gs_regs, address))
        {
            uint64_t mask = 0xFFFFFFFFULL << (off * 8);
            uint64_t newVal = (*reg & ~mask) | ((uint64_t)value << (off * 8));
            *reg = newVal;
        }
        return;
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        storeScalar<uint32_t>(m_scratchpad, physAddr, PS2_SCRATCHPAD_SIZE, value, "write32 scratchpad", address);
    }
    else if (physAddr < PS2_RAM_SIZE)
    {
        // Check if this might be code modification
        markModified(address, 4);

        storeScalar<uint32_t>(m_rdram, physAddr, PS2_RAM_SIZE, value, "write32 rdram", address);
    }
    if (isIoRegister(physAddr))
    {
        writeIORegister(physAddr, value);
    }
}

void PS2Memory::write64(uint32_t address, uint64_t value)
{
    if (address & 7)
    {
        throw std::runtime_error("Unaligned 64-bit write at address: 0x" + std::to_string(address));
    }

    if (isGsPrivReg(address))
    {
        if (m_px21Async) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGsPrivileged); // PX21 V52: SIGNAL/FINISH/LABEL e troca de quadro.
        const uint32_t regOff = (address - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        if (regOff == kGsCsrRegOffset)
        {
            // CSR: bits 0..1 are write-one-to-clear status bits. Done as a single
            // atomic RMW -- see writeCsrFull's comment.
            writeCsrFull(gs_regs.csr, value);
        }
        else if (uint64_t *reg = gsRegPtr(gs_regs, address))
        {
            *reg = value;
        }
        return;
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        storeScalar<uint64_t>(m_scratchpad, physAddr, PS2_SCRATCHPAD_SIZE, value, "write64 scratchpad", address);
    }
    else if (physAddr < PS2_RAM_SIZE)
    {
        markModified(address, 8);
        storeScalar<uint64_t>(m_rdram, physAddr, PS2_RAM_SIZE, value, "write64 rdram", address);
    }
    if (isIoRegister(physAddr))
    {
        write32(address, (uint32_t)value);
        write32(address + 4, (uint32_t)(value >> 32));
    }
}

void PS2Memory::write128(uint32_t address, __m128i value)
{
    if (address & 15)
    {
        throw std::runtime_error("Unaligned 128-bit write at address: 0x" + std::to_string(address));
    }

    const bool scratch = isScratchpad(address);
    uint32_t physAddr = translateAddress(address);

    if (scratch)
    {
        inRange(physAddr, sizeof(__m128i), PS2_SCRATCHPAD_SIZE, "write128 scratchpad", address);
        _mm_storeu_si128(reinterpret_cast<__m128i *>(&m_scratchpad[physAddr]), value);
    }
    else if (physAddr < PS2_RAM_SIZE)
    {
        markModified(address, 16);
        inRange(physAddr, sizeof(__m128i), PS2_RAM_SIZE, "write128 rdram", address);
        _mm_storeu_si128(reinterpret_cast<__m128i *>(&m_rdram[physAddr]), value);
    }
    if (isIoRegister(physAddr))
    {
        // Non-RAM 128-bit stores are modeled as two 64-bit stores.
        uint64_t lo = _mm_extract_epi64(value, 0);
        uint64_t hi = _mm_extract_epi64(value, 1);

        write64(address, lo);
        write64(address + 8, hi);
    }
}

bool PS2Memory::writeIORegister(uint32_t address, uint32_t value)
{
    size_t timerIndex = 0u;
    uint32_t timerOffset = 0u;
    if (decodeEeTimerRegister(address, timerIndex, timerOffset))
    {
        px21AplicarTimersV80ot(*this); px21timersV80ot::limiteOk = false; // V80ot: aplica o pendente; o limite muda com a escrita
        px21agendV80tk::proximo = 0u; // PX21 V80tk: o proximo evento de timer pode ter mudado
        EeTimer &timer = m_eeTimers[timerIndex];
        switch (timerOffset)
        {
        case kEeTimerCountOffset:
            timer.count = value & 0xFFFFu;
            timer.clockRemainder = 0u;
            break;
        case kEeTimerModeOffset:
        {
            const uint32_t previousMode = timer.mode;
            const uint32_t status = (previousMode & kEeTimerModeStatusMask) & ~(value & kEeTimerModeStatusMask);
            timer.mode = (value & kEeTimerModeConfigMask) | status;
            if (timerIndex == 2u && px21RelogioPcV80vi()) // PX21 V80vi (tempo 2): Timer 2 parado. Relogio do sistema (V80vh) e DelayThread
                timer.mode &= ~kEeTimerModeCue;           // (V80vi) vem da hora do PC; ninguem mais le o contador nem precisa da interrupcao
            if (((previousMode ^ timer.mode) & (kEeTimerModeClksMask | kEeTimerModeCue)) != 0u)
            {
                timer.clockRemainder = 0u;
            }
            break;
        }
        case kEeTimerCompareOffset:
            timer.compare = value & 0xFFFFu;
            break;
        case kEeTimerHoldOffset:
            timer.hold = value & 0xFFFFu;
            break;
        default:
            return false;
        }
        return true;
    }

    if (m_px21Async && px21IoObservesVif1V52(address, true, value)) // PX21 V52
        m_px21Async->drain(address == 0x1000A000u ? Px21Vif1AsyncV52::ReasonGifDma :
                           address == 0x10009000u ? Px21Vif1AsyncV52::ReasonVif1FromMemory : Px21Vif1AsyncV52::ReasonGifVifRegister);

    if (isGsPrivReg(address))
    {
        if (m_px21Async) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGsPrivileged); // PX21 V52: SIGNAL/FINISH/LABEL e troca de quadro.
        // NB: unreachable from write8/16/32/64 today since those all funnel IO
        // register writes through addresses in PS2_IO_BASE's range, which is
        // disjoint from PS2_GS_PRIV_REG_BASE; kept correct for direct callers.
        m_ioRegisters[address] = value;
        const uint32_t off = address & 7u;
        const uint32_t regOff = (address - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        if (regOff == kGsCsrRegOffset)
        {
            writeCsrHalf(gs_regs.csr, off, value);
        }
        else if (uint64_t *reg = gsRegPtr(gs_regs, address))
        {
            const uint64_t mask = 0xFFFFFFFFull << (off * 8u);
            *reg = (*reg & ~mask) | (static_cast<uint64_t>(value) << (off * 8u));
        }
        m_gsWriteCount.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    if (address >= 0x10002000 && address <= 0x10002030)
    {
        if (address == 0x10002010)
        {
            m_ioRegisters[address] = value & ~(1u << 31);
            if (value & (1u << 30))
            {
                m_ioRegisters[0x10002000] = 0;
                m_ioRegisters[0x10002020] = 0;
                m_ioRegisters[0x10002030] = 0;
            }
        }
        else
        {
            m_ioRegisters[address] = value;
        }
        return true;
    }

    if (address == 0x1000E010u)
    {
        const uint32_t current = m_ioRegisters.count(address) ? m_ioRegisters[address] : 0u;
        uint32_t status = current & 0x3FFu;
        uint32_t mask = (current >> 16) & 0x3FFu;

        // D_STAT low bits are W1C status, high bits [16..25] toggle masks on write-one.
        status &= ~(value & 0x3FFu);
        mask ^= ((value >> 16) & 0x3FFu);

        uint32_t next = (current & ~((0x3FFu) | (0x3FFu << 16) | (1u << 31)));
        next |= status | (mask << 16);
        if ((status & mask) != 0u)
            next |= (1u << 31);
        m_ioRegisters[address] = next;
        return true;
    }

    m_ioRegisters[address] = value;

    if (address >= 0x10003C00u && address < 0x10003E00u)
    {
        m_vifWriteCount.fetch_add(1, std::memory_order_relaxed);

        return true;
    }

    if (address >= 0x10003800u && address < 0x10003A00u)
    {
        m_vifWriteCount.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    if (address >= 0x10008000 && address < 0x1000F000)
    {
        if ((address & 0xFF) == 0x00 && (value & 0x100))
        {
            const auto dctrlIt = m_ioRegisters.find(0x1000E000u);
            const bool dmacEnabled = (dctrlIt == m_ioRegisters.end()) || ((dctrlIt->second & 0x1u) != 0u);
            if (!dmacEnabled)
            {
                return true;
            }

            const uint32_t channelBase = address & 0xFFFFFF00;
            const uint32_t madr = m_ioRegisters[channelBase + 0x10];
            const uint32_t qwc = m_ioRegisters[channelBase + 0x20];
            // BEN10-DMA-TEX-V3-START
            if (channelBase == 0x1000A000u) {
                static unsigned long long b10GifStarts = 0;
                ++b10GifStarts;
                if (b10GifStarts <= 64 || b10GifStarts % 1000 == 0)
                    do {  } while (0);
            }
            // BEN10-DMA-TEX-V3-END
            m_dmaStartCount.fetch_add(1, std::memory_order_relaxed);
            // PX21 V80tm: novo envio de lista (VIF1) ou de imagem (GIF), em qualquer modo: depois dele o jogo pode reaproveitar a
            // memoria das imagens ja usadas, entao a comparacao do 2D recomeca (px21_hash_rapido.h, verNoEnvio).
            if (channelBase == 0x10009000u || channelBase == 0x1000A000u)
                px21hash::numeroDoEnvio().fetch_add(1, std::memory_order_relaxed);

            if (tryProcessScratchpadDma(channelBase, value))
            {
                return true;
            }

            // PX21 V80un: o canal 0 (VIF0) saiu: as funcoes que o usavam (121388, 121830) leem a RAM direto desde a V80ue.
            // PX21 V80uo: o canal 2 (GIF) tambem: o jogo nao manda mais pacotes (so a biblioteca mandava um, ao ligar o video).
            if (channelBase == 0x10008000u || channelBase == 0x1000A000u)
            {
                static std::atomic<uint32_t> n{0};
                if (n.fetch_add(1, std::memory_order_relaxed) < 8u) std::fprintf(stderr, "[PX21-CANAL-V80uo] envio ignorado: canal=%08x madr=%08x qwc=%u tadr=%08x\n", channelBase, madr, qwc, m_ioRegisters[channelBase + 0x30]);
                m_ioRegisters[channelBase] &= ~0x100u; m_ioRegisters[channelBase + 0x20] = 0;
                uint32_t &d = m_ioRegisters[0x1000E010u]; const uint32_t causa = channelBase == 0x10008000u ? 0u : 2u; d |= 1u << causa; if ((d & 0x3FFu & ((d >> 16) & 0x3FFu)) != 0u) d |= 1u << 31; // terminou
                queueCompletedDmacCause(causa);
                return true;
            }
            if (channelBase == 0x10009000u) // fim do quadro: os pedidos de desenho saem em ordem (nao ha mais lista)
            {
                if (((value >> 2) & 0x3u) != 1u) m_lista->envioSemLista(*this, madr, qwc);
                else m_lista->enviarDireto(*this, m_ioRegisters[channelBase + 0x30]);
                return true;
            }
        }
        return true;
    }

    if (address >= 0x10000000 && address < 0x10010000)
    {
        if (address >= 0x10000200 && address < 0x10000300)
        {
            return true;
        }
        if (address >= 0x10000000 && address < 0x10000100)
        {
            return true;
        }
    }

    return false;
}

bool PS2Memory::tryProcessScratchpadDma(uint32_t channelBase, uint32_t chcr)
{
    static constexpr uint32_t kSprFromChannel = 0x1000D000u;
    static constexpr uint32_t kSprToChannel = 0x1000D400u;
    if (channelBase != kSprFromChannel && channelBase != kSprToChannel)
        return false;

    const uint32_t mode = (chcr >> 2u) & 0x3u;
    if (mode != 0u)
        return false;

    const uint32_t qwc = m_ioRegisters[channelBase + 0x20u] & 0xFFFFu;
    const uint32_t byteCount = qwc * 16u;
    const uint32_t originalMadr = m_ioRegisters[channelBase + 0x10u] & 0x7FFFFFF0u;
    const uint32_t originalSadr = m_ioRegisters[channelBase + 0x80u] & 0x3FF0u;

    uint32_t mainOffset = 0u;
    try
    {
        mainOffset = translateAddress(originalMadr);
    }
    catch (const std::exception &)
    {
        return false;
    }

    if (mainOffset > PS2_RAM_SIZE || byteCount > PS2_RAM_SIZE - mainOffset)
        return false;

    const bool fromScratchpad = channelBase == kSprFromChannel;
    uint32_t scratchOffset = originalSadr;
    uint32_t bytesLeft = byteCount;
    uint32_t copied = 0u;
    while (bytesLeft != 0u)
    {
        const uint32_t scratchChunk = PS2_SCRATCHPAD_SIZE - scratchOffset;
        const uint32_t chunk = std::min(bytesLeft, scratchChunk);
        if (fromScratchpad)
        {
            std::memcpy(m_rdram + mainOffset + copied, m_scratchpad + scratchOffset, chunk);
            markModified(mainOffset + copied, chunk);
        }
        else
        {
            std::memcpy(m_scratchpad + scratchOffset, m_rdram + mainOffset + copied, chunk);
            px21sprorigem::anotar(scratchOffset, mainOffset + copied, chunk); // PX21 V80pj: origem na RAM (skinning na GPU)
        }

        copied += chunk;
        bytesLeft -= chunk;
        scratchOffset = (scratchOffset + chunk) & (PS2_SCRATCHPAD_SIZE - 1u);
    }

    m_ioRegisters[channelBase + 0x10u] = (originalMadr + byteCount) & 0x7FFFFFF0u;
    m_ioRegisters[channelBase + 0x20u] = 0u;
    m_ioRegisters[channelBase + 0x80u] = (originalSadr + byteCount) & 0x3FF0u;
    completeDmacChannel(channelBase, fromScratchpad ? 8u : 9u);
    return true;
}

void PS2Memory::completeDmacChannel(uint32_t channelBase, uint32_t cause)
{
    static constexpr uint32_t kDStat = 0x1000E010u;
    m_ioRegisters[channelBase] &= ~0x100u;

    uint32_t dstat = m_ioRegisters.count(kDStat) ? m_ioRegisters[kDStat] : 0u;
    dstat |= 1u << cause;
    const uint32_t status = dstat & 0x3FFu;
    const uint32_t mask = (dstat >> 16u) & 0x3FFu;
    if ((status & mask) != 0u)
        dstat |= 1u << 31u;
    else
        dstat &= ~(1u << 31u);
    m_ioRegisters[kDStat] = dstat;
    queueCompletedDmacCause(cause);
}

// PX21 V52: chamadores externos (stubs do GS, fontes, runtime) esperam a fila
// da VIF1 e processam na hora, exatamente como antes.
// PX21 V80uo: nao ha mais transferencia guardada para depois: quem chama so espera a thread de desenho terminar o que ja recebeu.
void PS2Memory::processPendingTransfers()
{
    if (m_px21Async)
        m_px21Async->drain(Px21Vif1AsyncV52::ReasonExternalTransfers);
}

// PX21 V59/V67/V80uo: depois do sceDmaSend. Desenho (VIF1), VIF0, GIF e scratchpad terminam na escrita do CHCR: nao ha o que esperar.
// Os outros canais (IPU) esperam a thread de desenho, como antes.
void PS2Memory::px21ProcessAfterDmaSendV59(uint32_t channelBase)
{
    if (!m_px21Async || Px21Vif1AsyncV52::onWorker()) return;
    if (channelBase == 0x10009000u) { m_px21Async->noteNoWaitV59(); return; }
    if (channelBase == 0x10008000u || channelBase == 0x1000A000u || channelBase == 0x1000D000u || channelBase == 0x1000D400u) { m_px21Async->noteNoWaitOtherV67(); return; }
    m_px21Async->noteSendWaitV67(channelBase);
    processPendingTransfers();
}

bool PS2Memory::px21IoObservesVif1V52(uint32_t address, bool write, uint32_t value) const noexcept
{
    if (Px21Vif1AsyncV52::onWorker())
        return false;
    if (address >= 0x10003000u && address < 0x10003100u) // GIF_CTRL/MODE/STAT/... (STAT le MSKPATH3)
        return true;
    if (address >= 0x10003C00u && address < 0x10003E00u) // VIF1 (vif1_regs)
        return true;
    if (address >= 0x10005000u && address < 0x10007000u) // FIFOs da VIF1 e do GIF
        return true;
    if (write && address == 0x10009000u && (value & 0x100u) && (value & 0x1u) == 0u) // VIF1 -> memoria (leitura do GS)
        return true;
    return false;
}

// PX21 V80ua (etapa 19, parte 5): ENVIO DIRETO. O jogo ainda chama o envio da lista no fim do quadro, mas ela esta vazia (todas as funcoes
// pedem direto, px21_fluxo_nativo.h): os pedidos saem em ordem num vetor para a thread de desenho. Nada e copiado nem interpretado.
bool PS2Memory::ListaPc::enviarDireto(PS2Memory &M, uint32_t tadr)
{
    static std::atomic<uint64_t> envios{0}, pedidos{0}, blocos{0}; // blocos: conteudo que alguma funcao ainda escreveu na lista (ignorado)
    static thread_local std::vector<px21fluxo::Item> itens; // PX21 V80vu: buffer reaproveitado (capacidade fica entre envios)
    itens.clear();
    if (itens.capacity() < 4096u) itens.reserve(4096u);
    uint32_t a = tadr & (PS2_RAM_SIZE - 1u) & ~15u;
    for (uint32_t n = 0; m_rdram && n < 65536u; ++n) // ponto a ponto, na ordem das etiquetas (normal: so a do fim)
    {
        px21fluxo::tirarPara(a, itens); // PX21 V80vu
        uint32_t w[2]; std::memcpy(w, m_rdram + a, 8);
        const uint32_t id = (w[0] >> 28) & 7u, qwc = w[0] & 0xFFFFu;
        if (qwc)
        {
            const uint64_t k = blocos.fetch_add(1, std::memory_order_relaxed);
            if (k < 24u || k % 100000u == 0u) std::fprintf(stderr, "[PX21-ENVIO-V80uc] bloco da lista ignorado: em %07x, etiqueta %08x %08x (n=%llu)\n", a, w[0], w[1], (unsigned long long)k + 1u);
        }
        if (id == 1u) a = (a + 16u + qwc * 16u) & (PS2_RAM_SIZE - 1u);
        else if (id == 2u) a = w[1] & (PS2_RAM_SIZE - 1u) & ~15u;
        else if (id == 3u || id == 4u) a = (a + 16u) & (PS2_RAM_SIZE - 1u);
        else break;
    }
    px21lista::novoEnvio();
    if (m_rdram) px21cenario::processarEnvio(m_rdram, itens); // texturas em uso e estado de cada desenho (lado do EE)
    std::vector<px21lista::Ref> refs; px21lista::Ref r; refs.reserve(itens.size());
    std::vector<px21lista::Reg> regsTodos; regsTodos.reserve(itens.size()); // PX21 V80wb: um vetor so de registros por envio
    const auto soltar = [&] { if (r.regs.n) { refs.push_back(std::move(r)); r = px21lista::Ref{}; } };
    for (const auto &i : itens)
    {
        if (i.forma) continue;
        if (!i.particulas && !i.grupo && !i.marca) { if (!r.regs.n) r.regs.ini = uint32_t(regsTodos.size()); regsTodos.push_back({i.reg, i.v}); ++r.regs.n; continue; } // V80wb
        soltar();
        px21lista::Ref g;
        if (i.particulas) g.particulas = i.particulas;
        else if (i.grupo) g.grupo = i.grupo;
        else if (!i.imagem()) { g.marca = uint32_t(i.v) & 0xFFFFFFu; if (!g.marca) continue; px21pacotes::marcasCopiadasDma().fetch_add(1, std::memory_order_relaxed); }
        else // imagem de um envio de textura: a copia que o lado do EE acabou de conferir; sem ela, copia aqui
        {
            g.img = i.junta; g.fnv = i.v; g.end = i.img; g.bytes = i.bytes;
            if (!g.img)
            {
                const auto &mi = px21lista::imagensDoEnvio(); const auto it = mi.find(i.img);
                if (it != mi.end() && it->second.b && it->second.b->size() == i.bytes) { g.img = it->second.b; g.fnv = it->second.fnv; }
                else if (uint64_t(i.img) + i.bytes <= PS2_RAM_SIZE)
                {
                    g.img = std::make_shared<const std::vector<uint8_t>>(m_rdram + i.img, m_rdram + i.img + i.bytes);
                    g.fnv = px21hash::fnvBytes(g.img->data(), g.img->size());
                }
            }
            if (!g.img) continue;
        }
        refs.push_back(std::move(g));
    }
    soltar(); px21fluxo::fimDoEnvio();
    itens.clear(); // PX21 V80vu: solta as imagens ja (a capacidade fica)
    envios.fetch_add(1, std::memory_order_relaxed); pedidos.fetch_add(refs.size(), std::memory_order_relaxed);
    static int64_t prox = 0;
    if (const int64_t t = px21relogio::segundos(); t >= prox)
    {
        prox = t + 10;
        px21fluxo::relatorio();
    }
    const size_t peso = refs.size() * sizeof(px21lista::Ref);
    auto trabalho = [this, refs = std::move(refs), regsTodos = std::move(regsTodos), peso]() mutable { // V80wb: os registros vao junto
        for (auto &q : refs) if (q.regs.n) q.regs.p = regsTodos.data() + q.regs.ini; // V80wb: aponta na hora (a tarefa pode ter sido copiada)
        for (const auto &q : refs) executarPedido(q);
    };
    const bool outraThread = M.m_px21Async && !Px21Vif1AsyncV52::onWorker();
    if (outraThread) { terminarEnvio(M, a); M.m_px21Async->post(std::move(trabalho), peso); }
    else { trabalho(); terminarEnvio(M, a); }
    return true;
}
// PX21 V80vb (etapa 14): o sceDmaSend do canal de desenho chama isto direto (antes escrevia QWC/MADR/TADR/CHCR e a escrita no CHCR
// chegava aqui). Faz o mesmo que aquele caminho: conta o envio, avanca o numero do envio (comparacao do 2D) e manda a lista.
void PS2Memory::px21EnviarListaV80vb(uint32_t tadr)
{
    m_dmaStartCount.fetch_add(1, std::memory_order_relaxed);
    px21hash::numeroDoEnvio().fetch_add(1, std::memory_order_relaxed);
    m_lista->enviarDireto(*this, tadr);
}
// Aviso de envio terminado, na mesma hora de antes: o jogo espera por ele para trocar de lista.
void PS2Memory::ListaPc::terminarEnvio(PS2Memory &M, uint32_t tadr)
{
    static constexpr uint32_t kCanal = 0x10009000u, kStat = 0x1000E010u;
    uint32_t d = M.m_ioRegisters.count(kStat) ? M.m_ioRegisters[kStat] : 0u; d |= 2u;
    if ((d & 0x3FFu & ((d >> 16) & 0x3FFu)) != 0u) d |= 1u << 31; else d &= ~(1u << 31);
    M.m_ioRegisters[kStat] = d; M.m_ioRegisters[kCanal + 0x30u] = tadr; M.m_ioRegisters[kCanal + 0x20u] = 0u;
    M.m_ioRegisters[kCanal] = (M.m_ioRegisters[kCanal] & 0x0000FECFu) | 0x70000000u;
    M.queueCompletedDmacCause(1u);
}
// Envio sem cadeia pelo canal de desenho: o jogo nunca usou (0 em todas as rodadas). Termina na hora e avisa.
void PS2Memory::ListaPc::envioSemLista(PS2Memory &M, uint32_t madr, uint32_t qwc)
{
    static std::atomic<uint64_t> n{0}; const uint64_t k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 16u || k % 1000u == 0u) std::fprintf(stderr, "[PX21-ENVIO-V80uc] envio sem cadeia ignorado: madr=%08x qwc=%u (n=%llu)\n", madr, qwc, (unsigned long long)k + 1u);
    terminarEnvio(M, M.m_ioRegisters[0x10009030u]);
}

void PS2Memory::queueCompletedDmacCause(uint32_t cause)
{
    std::lock_guard<std::mutex> lock(m_completedDmacMutex);
    m_completedDmacCauses.push_back(cause);
}

std::vector<uint32_t> PS2Memory::consumeCompletedDmacCauses()
{
    std::lock_guard<std::mutex> lock(m_completedDmacMutex);
    std::vector<uint32_t> causes;
    causes.swap(m_completedDmacCauses);
    return causes;
}


int PS2Memory::pollDmaRegisters()
{
    return 0;
}

uint32_t PS2Memory::readIORegister(uint32_t address)
{
    size_t timerIndex = 0u;
    uint32_t timerOffset = 0u;
    if (decodeEeTimerRegister(address, timerIndex, timerOffset))
    {
        px21AplicarTimersV80ot(*this); // V80ot: o valor lido e o exato
        const EeTimer &timer = m_eeTimers[timerIndex];
        switch (timerOffset)
        {
        case kEeTimerCountOffset:
            return timer.count & 0xFFFFu;
        case kEeTimerModeOffset:
            return timer.mode & (kEeTimerModeConfigMask | kEeTimerModeStatusMask);
        case kEeTimerCompareOffset:
            return timer.compare & 0xFFFFu;
        case kEeTimerHoldOffset:
            return timer.hold & 0xFFFFu;
        default:
            return 0u;
        }
    }

    if (m_px21Async && px21IoObservesVif1V52(address, false, 0u)) // PX21 V52
        m_px21Async->drain(Px21Vif1AsyncV52::ReasonGifVifRegister);

    if (isGsPrivReg(address))
    {
        if (m_px21Async) m_px21Async->drain(Px21Vif1AsyncV52::ReasonGsPrivileged); // PX21 V52: SIGNAL/FINISH/LABEL e troca de quadro.
        // NB: unreachable from read8/16/32/64 today, same reasoning as the write
        // path above; kept correct for direct callers.
        const uint32_t off = address & 7u;
        const uint32_t regOff = (address - PS2_GS_PRIV_REG_BASE) & ~0x7u;
        if (regOff == kGsCsrRegOffset)
        {
            return static_cast<uint32_t>((gs_regs.csr.load() >> (off * 8u)) & 0xFFFFFFFFull);
        }
        if (uint64_t *reg = gsRegPtr(gs_regs, address))
        {
            return static_cast<uint32_t>((*reg >> (off * 8u)) & 0xFFFFFFFFull);
        }
        return 0u;
    }

    if (address >= 0x10002000 && address <= 0x10002030)
    {
        uint32_t val = 0;
        switch (address)
        {
        case 0x10002000:
            val = m_ioRegisters[address];
            break;
        case 0x10002010:
            val = m_ioRegisters[address] & ~(1u << 31);
            break;
        case 0x10002020:
        case 0x10002030:
            val = m_ioRegisters[address];
            break;
        default:
            val = 0;
            break;
        }
        return val;
    }

    if (address == 0x10003020u) // GIF_STAT
    {
        px21AbsorverTimersV80tk(); // PX21 V80tk: houve ponto seguro desde a marca?
        if (px21timersV80ot::pontos.load(std::memory_order_relaxed) > px21timersV80ot::pontoFqc.load(std::memory_order_relaxed))
        { // V80ot: o original zerava o FQC a cada ponto seguro; houve ponto seguro depois de ele ser marcado -> zerado
            auto itFqc = m_ioRegisters.find(address);
            if (itFqc != m_ioRegisters.end()) itFqc->second &= ~0x1F000000u;
        }
        uint32_t stat = m_ioRegisters.count(address) ? m_ioRegisters[address] : 0u;
        const uint32_t mode = m_ioRegisters.count(0x10003010u) ? m_ioRegisters[0x10003010u] : 0u;
        const uint32_t ctrl = m_ioRegisters.count(0x10003000u) ? m_ioRegisters[0x10003000u] : 0u;

        // M3R and IMT mirror GIF_MODE, PSE mirrors GIF_CTRL, and M3P is the
        // effective PATH3 mask controlled by the VIF1 MSKPATH3 command.
        stat = (stat & ~0xFu) |
               (mode & 0x1u) |
               (mode & 0x4u) |
               (ctrl & 0x8u);
        return stat;
    }

    if (address >= 0x10000000 && address < 0x10010000)
    {
        if (address >= 0x10008000 && address < 0x1000F000)
        {
            if ((address & 0xFF) == 0x00)
            {
                uint32_t channelStatus = m_ioRegisters[address] & ~0x100u;
                m_ioRegisters[address] = channelStatus;
                return channelStatus;
            }
        }

        if (address >= 0x10000200 && address < 0x10000300)
        {
            return 0;
        }

        if (address >= 0x1000F200 && address <= 0x1000F260)
        {
            if (address == 0x1000F230)
            {
                return 0x60000;
            }
            if (address == 0x1000F240)
            {
                return 0xF0000002;
            }
            return 0;
        }
    }

    auto it = m_ioRegisters.find(address);
    if (it != m_ioRegisters.end())
    {
        return it->second;
    }

    return 0;
}

void PS2Memory::registerCodeRegion(uint32_t start, uint32_t end)
{
    if (end <= start)
    {
        std::cerr << "Ignoring invalid code region: start=0x" << std::hex << start
                  << " end=0x" << end << std::dec << std::endl;
        return;
    }

    if ((end - start) > PS2_RAM_SIZE)
    {
        std::cerr << "Ignoring oversized code region: start=0x" << std::hex << start
                  << " end=0x" << end << std::dec << std::endl;
        return;
    }

    for (const auto &existing : m_codeRegions)
    {
        if (existing.start == start && existing.end == end)
        {
            return;
        }
    }

    CodeRegion region;
    region.start = start;
    region.end = end;

    size_t sizeInWords = (end - start + 3u) / 4u;
    region.modified.resize(sizeInWords, false);

    m_codeRegions.push_back(region);
    RUNTIME_LOG("Registered code region: " << std::hex << start << " - " << end << std::dec);
}

bool PS2Memory::isAddressInRegion(uint32_t address, const CodeRegion &region)
{
    return (address >= region.start && address < region.end);
}

bool PS2Memory::isCodeAddress(uint32_t address) const
{
    for (const auto &region : m_codeRegions)
    {
        if (address >= region.start && address < region.end)
        {
            return true;
        }
    }
    return false;
}

void PS2Memory::markModified(uint32_t address, uint32_t size)
{
    if (size == 0)
    {
        return;
    }

    const uint64_t writeEnd = static_cast<uint64_t>(address) + static_cast<uint64_t>(size);
    for (auto &region : m_codeRegions)
    {
        const uint64_t regionStart = region.start;
        const uint64_t regionEnd = region.end;
        if (writeEnd <= regionStart || static_cast<uint64_t>(address) >= regionEnd)
        {
            continue;
        }

        uint32_t overlapStart = static_cast<uint32_t>(std::max<uint64_t>(address, regionStart));
        uint32_t overlapEnd = static_cast<uint32_t>(std::min<uint64_t>(writeEnd, regionEnd));

        for (uint32_t addr = overlapStart; addr < overlapEnd; addr += 4)
        {
            size_t bitIndex = (addr - region.start) / 4;
            if (bitIndex < region.modified.size())
            {
                region.modified[bitIndex] = true;
                RUNTIME_LOG("Marked code at " << std::hex << addr << std::dec << " as modified");
            }
        }
    }
}

bool PS2Memory::isCodeModified(uint32_t address, uint32_t size)
{
    if (size == 0)
    {
        return false;
    }

    const uint64_t writeEnd = static_cast<uint64_t>(address) + static_cast<uint64_t>(size);
    for (const auto &region : m_codeRegions)
    {
        const uint64_t regionStart = region.start;
        const uint64_t regionEnd = region.end;
        if (writeEnd <= regionStart || static_cast<uint64_t>(address) >= regionEnd)
        {
            continue;
        }

        uint32_t overlapStart = static_cast<uint32_t>(std::max<uint64_t>(address, regionStart));
        uint32_t overlapEnd = static_cast<uint32_t>(std::min<uint64_t>(writeEnd, regionEnd));

        for (uint32_t addr = overlapStart; addr < overlapEnd; addr += 4)
        {
            size_t bitIndex = (addr - region.start) / 4;
            if (bitIndex < region.modified.size() && region.modified[bitIndex])
            {
                return true; // Found modified code
            }
        }
    }

    return false; // No modifications found
}

void PS2Memory::clearModifiedFlag(uint32_t address, uint32_t size)
{
    if (size == 0)
    {
        return;
    }

    const uint64_t writeEnd = static_cast<uint64_t>(address) + static_cast<uint64_t>(size);
    for (auto &region : m_codeRegions)
    {
        const uint64_t regionStart = region.start;
        const uint64_t regionEnd = region.end;
        if (writeEnd <= regionStart || static_cast<uint64_t>(address) >= regionEnd)
        {
            continue;
        }

        uint32_t overlapStart = static_cast<uint32_t>(std::max<uint64_t>(address, regionStart));
        uint32_t overlapEnd = static_cast<uint32_t>(std::min<uint64_t>(writeEnd, regionEnd));

        for (uint32_t addr = overlapStart; addr < overlapEnd; addr += 4)
        {
            size_t bitIndex = (addr - region.start) / 4;
            if (bitIndex < region.modified.size())
            {
                region.modified[bitIndex] = false;
            }
        }
    }
}

// PX21 V80ie (5f item 6, parte D): particulas da familia 7 pela placa. Chamado pelo GS (gs_frontend) na marca do lote, com
// o estado do GS daquele ponto (tudo o que veio antes na fila ja foi processado). Usa o mesmo executor dos pacotes do EE
// (px21pacotes::executar: alvo, profundidade, alfa, recorte e textura do EE). Recusa (o pacote exato vai ao caminho antigo)
// se: sem quadro nativo, PRIM fora de tira, FGE/AA1, Z NEVER/DATE, alvo fora de CT32/CT24/CT16/CT16S, sem textura do EE.
#include "runtime/reescrita/px21_particulas_f7.h"
#include "runtime/reescrita/px21_estado_mscal.h" // V80lp
// PX21 V80lp: estado do lote pelo EE (px21estadomscal: chamada da VU1 do lote, na ordem da VIF1). Cada registro: valor do EE se
// ele tem (e PX21_ESTADO_LOTES_EE=1), senao o do GS na marca (como antes). Formatos iguais aos do leitor (registro cru do GS).
namespace px21lotesee {
struct Estado { uint64_t frame, test, alpha, clamp, zbuf, tex0, tex1, scissor, xyoffset; bool zbufEe = false; };
inline uint64_t tex0DoGs(const GSTex0Reg &t0) {
    return uint64_t(t0.tbp0 & 0x3FFFu) | (uint64_t(t0.tbw & 0x3Fu) << 14) | (uint64_t(t0.psm & 0x3Fu) << 20) | (uint64_t(t0.tw & 0xFu) << 26) |
           (uint64_t(t0.th & 0xFu) << 30) | (uint64_t(t0.tcc & 1u) << 34) | (uint64_t(t0.tfx & 3u) << 35) | (uint64_t(t0.cbp & 0x3FFFu) << 37) |
           (uint64_t(t0.cpsm & 0xFu) << 51) | (uint64_t(t0.csm & 1u) << 55) | (uint64_t(t0.csa & 0x1Fu) << 56);
}
inline Estado pegar(const GSContext &cx, uint32_t c) {
    Estado e;
    e.frame = px21pacotes::frameDoGs(cx.frame); e.test = cx.test; e.alpha = cx.alpha; e.clamp = cx.clamp; e.tex1 = cx.tex1;
    e.zbuf = uint64_t(cx.zbuf.zbp & 0x1FFu) | (uint64_t(cx.zbuf.psm & 0xFu) << 24) | (uint64_t(cx.zbuf.zmask ? 1u : 0u) << 32);
    e.tex0 = tex0DoGs(cx.tex0);
    e.scissor = uint64_t(cx.scissor.x0 & 0x7FFu) | (uint64_t(cx.scissor.x1 & 0x7FFu) << 16) | (uint64_t(cx.scissor.y0 & 0x7FFu) << 32) | (uint64_t(cx.scissor.y1 & 0x7FFu) << 48);
    e.xyoffset = uint64_t(cx.xyoffset.ofx) | (uint64_t(cx.xyoffset.ofy) << 32);
    uint64_t v;
    if (px21estadomscal::doEe(c, 0, e.frame, 0xFFFFFFFF3F3F01FFull, v)) e.frame = v;
    if (px21estadomscal::doEe(c, 1, e.test, 0x7FFFFull, v)) e.test = v;
    if (px21estadomscal::doEe(c, 2, e.alpha, 0x000000FF000000FFull, v)) e.alpha = v;
    if (px21estadomscal::doEe(c, 3, e.clamp, ~0ull, v)) e.clamp = v;
    if (px21estadomscal::doEe(c, 4, e.zbuf, 0x000000010F0001FFull, v)) { e.zbuf = v; e.zbufEe = true; }
    if (px21estadomscal::doEe(c, 5, e.tex0, (1ull << 61) - 1ull, v)) e.tex0 = v;
    if (px21estadomscal::doEe(c, 6, e.tex1, ~0ull, v)) e.tex1 = v;
    if (px21estadomscal::doEe(c, 7, e.scissor, 0x07FF07FF07FF07FFull, v)) e.scissor = v & 0x07FF07FF07FF07FFull;
    if (px21estadomscal::doEe(c, 8, e.xyoffset, 0x0000FFFF0000FFFFull, v)) e.xyoffset = v & 0x0000FFFF0000FFFFull;
    return e;
}
inline void zbufNoDesenho(px21pacotes::Desenho &D, const Estado &e) { // executor usa D.ee[7] (V80le) no lugar do GS
    if (e.zbufEe) { D.ee[7] = e.zbuf; D.eeMask = uint8_t(D.eeMask | 0x80u); }
}
} // namespace px21lotesee
namespace px21particulas {
static void relatorioV80ie() { // a cada 10 s
    static std::atomic<int64_t> prox{0};
    const int64_t agora = px21relogio::segundos() /* V80oq */;
    int64_t p = prox.load(std::memory_order_relaxed);
    if (agora < p || !prox.compare_exchange_strong(p, agora + 10)) return;
    
    px21estadomscal::relatorioLotes(); // V80lp
}
bool desenharNaPlaca(const Lote &L) {
    relatorioV80ie();
    PS2Runtime *rt = px21pacotes::runtimeGuardado().load(std::memory_order_relaxed);
    px21quadro::Destino *dst = px21quadro::estado().destino.load(std::memory_order_acquire);
    if (!rt || !dst) return false;
    const uint64_t prim = (L.tagLo >> 47) & 0x7FFu;
    const bool tme = ((prim >> 4) & 1u) != 0, fge = ((prim >> 5) & 1u) != 0, aa1 = ((prim >> 7) & 1u) != 0, fst = ((prim >> 8) & 1u) != 0;
    if ((prim & 7u) != 4u || fge || aa1 || fst) {  return false; }
    const GSDebugSnapshot snap = px21estadoquadro::retrato(rt->gs().getDebugSnapshot(), 3); // V80ne/V80nf: estado do PC
    const uint32_t c = ((prim >> 9) & 1u) ? 1u : 0u;
    const GSContext &cx = snap.ctx[c];
    px21estadomscal::quemLotes() = 0; // V80lr
    const px21lotesee::Estado es = px21lotesee::pegar(cx, c); // V80lp: estado do EE (ou do GS sem a chave)
    px21pacotes::Desenho D;
    D.ctx = c; D.prim = prim;
    D.frame = es.frame;
    D.test = es.test; D.alpha = es.alpha; D.clamp = es.clamp; D.tex1 = es.tex1; D.fba = cx.fba; D.pabe = 0u; // FBA: sem valor do EE (raro)
    D.xyoffset = es.xyoffset;
    D.scissor = es.scissor;
    D.zbufNaMarca = true; px21lotesee::zbufNoDesenho(D, es); // V80lp
    const uint32_t fpsm = uint32_t((es.frame >> 24) & 0x3Fu);
    const bool zte = ((es.test >> 16) & 1u) != 0, zNever = ((es.test >> 17) & 3u) == 0u;
    if ((zte && zNever) || ((es.test >> 14) & 1u) || (fpsm != 0x00u && fpsm != 0x01u && fpsm != 0x02u && fpsm != 0x0Au)) {
         return false;
    }
    uint32_t tw = 1, th = 1;
    uint8_t *rd = nullptr;
    if (tme) {
        const auto mapa = px21texglob::ler(rd);
        GSTex0Reg t0 = cx.tex0; // V80lp: campos do TEX0 do EE
        t0.tbp0 = uint32_t(es.tex0 & 0x3FFFu); t0.tbw = uint32_t((es.tex0 >> 14) & 0x3Fu); t0.psm = uint32_t((es.tex0 >> 20) & 0x3Fu);
        t0.tw = uint32_t((es.tex0 >> 26) & 0xFu); t0.th = uint32_t((es.tex0 >> 30) & 0xFu); t0.tcc = uint32_t((es.tex0 >> 34) & 1u);
        t0.tfx = uint32_t((es.tex0 >> 35) & 3u); t0.cbp = uint32_t((es.tex0 >> 37) & 0x3FFFu); t0.cpsm = uint32_t((es.tex0 >> 51) & 0xFu);
        t0.csm = uint32_t((es.tex0 >> 55) & 1u); t0.csa = uint32_t((es.tex0 >> 56) & 0x1Fu);
        const uint64_t k = px21texglob::chave(t0.tbp0, t0.tbw, t0.psm, t0.tw, t0.th, t0.cbp, t0.cpsm, t0.csm, t0.csa);
        if (!mapa || !rd) { stats().semTextura.fetch_add(1, std::memory_order_relaxed); return false; }
        auto it = mapa->find(k);
        if (it == mapa->end() || !it->second) {
            // V80jj: TEX0 da marca fora do mapa (18 lotes no teste 173341, pulados sem reserva): a mesma imagem e paleta com outro
            // TW/TH (a folha de particulas e enviada com o tamanho dela e desenhada com o do TEX0). So aceita UMA candidata.
            const uint64_t mascara = (uint64_t(0xFFFFFu) /*tbp+tbw*/ | (uint64_t(0x3Fu) << 20)) | (px21texglob::comPaleta(t0.psm) ? (((1ull << 24) - 1ull) << 37) : 0ull);
            int achadas = 0; auto cand = mapa->end();
            for (auto c = mapa->begin(); c != mapa->end(); ++c)
                if (c->second && (c->first & mascara) == (k & mascara)) { if (++achadas == 1) cand = c; else break; }
            if (achadas == 1) { it = cand;  }
            else {
                
                stats().semTextura.fetch_add(1, std::memory_order_relaxed); return false;
            }
        }
        D.tex = it->second;
        tw = 1u << std::min<uint32_t>(t0.tw, 10u); th = 1u << std::min<uint32_t>(t0.th, 10u);
    }
    const float ofx = float(uint32_t(es.xyoffset & 0xFFFFu)) / 16.0f, ofy = float(uint32_t((es.xyoffset >> 32) & 0xFFFFu)) / 16.0f; // V80lp
    // uma tira so: particulas emendadas com 2 vertices repetidos (triangulos sem area; cada particula comeca em indice par)
    for (const Particula &p : L.ps) {
        if (p.descartada) continue;
        if (!D.v.empty()) { D.v.push_back(D.v.back()); D.zs.push_back(D.zs.back()); }
        for (int j = 0; j < 4; ++j) {
            const Vertice &v = p.v[j];
            px21desenho2d::Vertice2D x;
            x.x = float(v.x16 & 0xFFFF) / 16.0f - ofx; x.y = float(v.y16 & 0xFFFF) / 16.0f - ofy;
            x.s = v.s * float(tw); x.t = v.t * float(th); x.q = 1.0f;
            x.r = v.r; x.g = v.g; x.b = v.b; x.a = v.a;
            if (j == 0 && D.v.size() & 1u) { D.v.push_back(x); D.zs.push_back(uint32_t((uint32_t(v.z16) >> 4) & 0xFFFFFFu)); } // emenda
            D.v.push_back(x); D.zs.push_back(uint32_t((uint32_t(v.z16) >> 4) & 0xFFFFFFu));
        }
    }
    if (D.v.size() < 3u) return true; // tudo descartado: nada a desenhar (como a VU1: todos com ADC)
    px21pacotes::Comando C; C.runtime = rt; C.rdram = rd; C.desenhos.push_back(std::move(D));
    px21pacotes::executar(C, *dst);
    return true;
}
} // namespace px21particulas

// PX21 V80im (5f item 7, parte E): brilho do power-up pela placa. Chamado pelo GS na marca do lote (tudo o que veio antes ja
// foi processado). Duas passadas do shader de px21_brilho_f4.h: a mascara (alvo do passo 4) e o resultado (alvo do passo 74),
// lendo a cena direto da textura do alvo (sem copia) e a paleta enviada pelo EE (sem a VRAM imitada).
#include "runtime/reescrita/px21_brilho_f4.h"
#include "runtime/reescrita/px21_bloom_pc.h" // PX21 V80pb
namespace px21brilhof4 {
static px21gfx::Gravador *feito = nullptr;
static px21gfx::ProgramId prog = 0; static px21gfx::PipelineId pipe = 0; static px21gfx::BufferId buf = 0;
void preparar(px21gfx::Gravador *dev) { // V80xk
    if (feito != dev) {
        px21gfx::ShaderSource s; s.name = "px21_brilho_f4_V80im"; s.glslVertex = shaderVertice(); s.glslFragment = shaderFragmento();
        prog = dev->createProgram(s);
        px21gfx::PipelineDesc pd; pd.program = prog; pd.prim = px21gfx::Prim::TriangleStrip;
        pipe = dev->createPipeline(pd);
        buf = dev->createBuffer(px21gfx::BufferKind::Constant, 1104u);
        feito = dev;
    }
}
// PX21 V80pb: o mesmo desenho com a paleta dada (o bloom de PC le a paleta direto do objeto do EE, sem imagem enviada)
bool desenharNaPlacaPal(const Parametros &P, const uint32_t pal[256]) {
    px21quadro::Destino *dst = px21quadro::estado().destino.load(std::memory_order_acquire);
    if (!dst) {  return false; }
    px21gfx::Gravador *dev = dst->placa();
    if (!dev) {  return false; } // V80py: qualquer API (o gravador de desenhos traduz o shader)
    uint32_t cw = 0, ch = 0;
    const px21quadro::Alvo ac{P.cena.fbp, P.cena.fbw, P.cena.psm};
    const px21gfx::TextureId cena = dst->texturaDoAlvo(ac, cw, ch);
    if (!cena || !cw || !ch) {  return false; }
    preparar(dev); // V80xk: normalmente ja feito na abertura
    for (int modo = 0; modo < 2; ++modo) {
        const Alvo &al = modo == 0 ? P.mascara : P.resultado;
        const px21quadro::Alvo alvo{al.fbp, al.fbw, al.psm};
        const bool ok = dst->desenhar(alvo, 0, 0, int(P.largura) - 1, int(P.altura) - 1, [&](px21gfx::Gravador &d, const px21gfx::Pass &pass) {
            const auto R = d.real(pass.width, pass.height), Rc = d.real(cw, ch); // V80xj
            std::vector<uint8_t> cb(1104u, 0u);
            std::memcpy(cb.data(), pal, 1024);
            const int32_t ret[4] = {0, 0, int32_t(P.largura), int32_t(P.altura)};
            const int32_t par[4] = {1, modo, int32_t(cw), int32_t(ch)};
            static const bool nitido = [] { const char *e = px21jogo::valor("PX21_BRILHO_NITIDO"); return e && e[0] == '1'; }(); // V80ix
            const int32_t abc[4] = {int32_t(P.a), int32_t(P.b), int32_t(P.c), nitido ? 1 : 0};
            // V80np: tam.z = 1 -> conta exata do PS2 (PX21_BRILHO_PS2=1); 0 (padrao) -> igual ao brilho original visto (verde da cena)
            const float tam[4] = {float(pass.width), float(pass.height), 0.0f, 0.0f};
            std::memcpy(cb.data() + 1024, ret, 16); std::memcpy(cb.data() + 1040, par, 16);
            std::memcpy(cb.data() + 1056, abc, 16); std::memcpy(cb.data() + 1072, tam, 16);
            const float esc[4] = {R.ex, R.ey, Rc.ex, Rc.ey}; std::memcpy(cb.data() + 1088, esc, 16); // V80xj
            d.updateBuffer(buf, 0, std::move(cb));
            px21gfx::NativePass np; np.color = pass.color; np.width = R.w; np.height = R.h;
            px21gfx::NativeDraw dr; dr.pipeline = pipe; dr.count = 4;
            dr.constants[0] = {0, buf, 0, 1104u}; dr.constantCount = 1;
            dr.textures[0] = {0, cena, true, px21gfx::Wrap::Clamp, px21gfx::Wrap::Clamp}; dr.textureCount = 1; // V80ix: linear (so a nitida usa; texelFetch ignora)
            std::vector<px21gfx::NativeDraw> v{dr};
            d.submit(np, std::move(v));
        }, true); // V80jo: os dois passes escrevem todo o retangulo, opacos (sem ler o alvo)
        if (!ok) {  return false; }
    }
    return true;
}
} // namespace px21brilhof4

// PX21 V80pb (etapa 6): o BLOOM DE PC do brilho do power-up (px21_bloom_pc.h), chamado pela marca que o EE deixou na lista. Sem
// pacote: mascara/resultado pelo shader (desenharNaPlacaPal) e cascata/soma montadas aqui direto da tabela abaixo, no mesmo
// executor dos desenhos do EE (px21pacotes::executar). Geometria e registros = os dos dados fixos 0x102910 (assinatura conferida
// no EE): faixas de 32 pixels, coordenadas do GS em 1/16 (XYOFFSET_2 = (0, 1024)), contexto 2, sprite com textura e mistura.
#include "runtime/reescrita/px21_bloom_pc.h"
namespace px21bloom {
namespace {
struct Faixa { int32_t x0, x1, y1, u0, v0, u1, v1; uint64_t clamp; }; // y0 = 16384 (linha 1024) em todas
// reducoes (0x03e0): 320x224 -> 160x112 -> 80x56 -> 40x28, cada uma ao lado da anterior (x 320.., 480.., 576..)
constexpr Faixa kReduz[3] = {{5120, 7680, 18176, 0, 0, 5120, 3584, 0x37c004fc00aull},
                             {7680, 8960, 17280, 5120, 0, 7680, 1792, 0x1bc0077d40aull},
                             {9216, 9856, 16832, 7680, 0, 8960, 896, 0xdc008bde0aull}};
// ampliacoes (0x0428): 40x28 -> 80x56 -> 160x112 -> 320x224, texel + 15/16 (meio texel menos 1/16, como o EE gravou)
constexpr Faixa kAmplia[3] = {{7680, 8960, 17280, 9231, 15, 9871, 463, 0x6c0099e40aull},
                              {5120, 7680, 18176, 7695, 15, 8975, 911, 0xdc008bde0aull},
                              {0, 5120, 19968, 5135, 15, 7695, 1807, 0x1bc0077d40aull}};
// soma (0x0500): 320x224 -> tela 640x448
constexpr Faixa kSoma = {0, 10240, 23552, 15, 15, 5135, 3599, 0x37c004fc00aull};
struct Imagem { uint64_t tex0Cascata, frame, tex0Soma; };
constexpr Imagem kImg[2] = {{0xea802ae60ull, 0xa0173ull, 0x6a802ae60ull},     // fbp 371 (resultado), sempre
                            {0xea802b720ull, 0x10a01b9ull, 0x6a802b720ull}};  // fbp 441 (mascara, CT24 na cascata), se ITOP
constexpr uint64_t kPrim = 0x356u, kTest = 0x30000u, kTex1 = 0x20u, kScissor = 0x37f0000027f0000ull, kZbuf = 0x1010000dcull;
constexpr uint64_t kXyoff = 0x400000000000ull, kFrameSoma = 0xff000000000a0050ull, kAlphaCopia = 0x80000000a8ull;
inline uint64_t alphaFix(int32_t vi) { return 0x29u | (uint64_t(uint32_t(vi) & 0xFFFFu) << 32); } // Cd*FIX + Cs; .y = 16 bits do vi
}

// monta os desenhos de uma parte (0 = 0x03e0 reducoes, 1 = 0x0428 ampliacoes, 2 = 0x0500 soma); false = alvo sem textura
static bool montar(const Params &P, int parte, uint32_t fba, px21quadro::Destino *dst, std::vector<px21pacotes::Desenho> &out, uint32_t *corFinal = nullptr,
                   uint64_t *alphaFinal = nullptr, uint64_t *tex0Final = nullptr) {
    static const bool moderno = [] { const char *e = px21jogo::valor("PX21_BRILHO_MODERNO"); return e && e[0] == '1'; }(); // V80jb
    auto faixas = [&](const Faixa &f, uint64_t tex0, uint64_t frame, uint64_t alpha, uint32_t rgba) -> bool {
        px21pacotes::Desenho D;
        D.ctx = 1u; D.prim = kPrim; D.frame = frame; D.test = kTest; D.alpha = alpha; D.clamp = f.clamp; D.tex1 = kTex1; D.fba = fba;
        D.xyoffset = 0u; D.scissor = kScissor; D.zbuf = kZbuf;
        const uint32_t tbp = uint32_t(tex0 & 0x3FFFu), tbw = uint32_t((tex0 >> 14) & 0x3Fu), tpsm = uint32_t((tex0 >> 20) & 0x3Fu);
        uint32_t aw = 0, ah = 0;
        if (dst && !dst->tamanhoAlvo(px21quadro::Alvo{tbp >> 5, tbw, tpsm}, aw, ah)) return false;
        D.texAlvo = true; D.tex0 = tex0; D.bloom = moderno;
        const int64_t dx = int64_t(f.x1) - f.x0;
        auto uDe = [&](int32_t x) { return int32_t(f.u0 + (int64_t(x) - f.x0) * (int64_t(f.u1) - f.u0) / dx); };
        for (int32_t xa = f.x0; xa < f.x1; xa += 512) {
            const int32_t xb = std::min(xa + 512, f.x1);
            const int32_t xs[2] = {xa, xb}, ys[2] = {16384, f.y1}, us[2] = {uDe(xa), uDe(xb)}, vs[2] = {f.v0, f.v1};
            for (int k = 0; k < 2; ++k) {
                px21desenho2d::Vertice2D vx;
                vx.x = float(xs[k]) / 16.0f - float(kXyoff & 0xFFFFu) / 16.0f; vx.y = float(ys[k]) / 16.0f - float((kXyoff >> 32) & 0xFFFFu) / 16.0f;
                vx.s = float(us[k]) / 16.0f; vx.t = float(vs[k]) / 16.0f; vx.q = 1.0f;
                vx.r = uint8_t(rgba); vx.g = uint8_t(rgba >> 8); vx.b = uint8_t(rgba >> 16); vx.a = uint8_t(rgba >> 24);
                D.v.push_back(vx); D.zs.push_back(0u);
            }
        }
        out.push_back(std::move(D));
        return true;
    };
    const int nImg = P.itop ? 2 : 1;
    const uint32_t corDecal = 0x00808080u; // a cascata usa DECAL (a cor nao entra); a do PC fica a do pacote 0x0370
    if (parte == 0) { // 0x03e0: copia (A=Cs, FIX 128)
        for (int i = 0; i < nImg; ++i) for (const Faixa &f : kReduz) if (!faixas(f, kImg[i].tex0Cascata, kImg[i].frame, kAlphaCopia, corDecal)) return false;
    } else if (parte == 1) { // 0x0428: FIX de TOP+3 (371) / TOP+4 (441), um por nivel
        for (int i = 0; i < nImg; ++i) {
            const int32_t *fx = i == 0 ? P.v13 : P.v14;
            for (int k = 0; k < 3; ++k) if (!faixas(kAmplia[k], kImg[i].tex0Cascata, kImg[i].frame, alphaFix(int16_t(fx[k] & 0xFFFF)), corDecal)) return false;
        }
    } else { // 0x0500: cor de TOP+1 (371) / TOP+2 (441), FIX de TOP+3.w / TOP+4.w
        for (int i = 0; i < nImg; ++i) {
            const int32_t *c3 = i == 0 ? P.v11 : P.v12;
            const uint32_t cor = (uint32_t(c3[0]) & 0xFFu) | ((uint32_t(c3[1]) & 0xFFu) << 8) | ((uint32_t(c3[2]) & 0xFFu) << 16) | (128u << 24);
            const uint64_t al = alphaFix(int16_t((i == 0 ? P.v13[3] : P.v14[3]) & 0xFFFF));
            if (!faixas(kSoma, kImg[i].tex0Soma, kFrameSoma, al, cor)) return false;
            out.back().brilhoW = 320u; out.back().brilhoH = 224u; // V80zzt: tamanho da fonte (kAmplia[2])
            if (corFinal) *corFinal = cor;
            if (alphaFinal) *alphaFinal = al;
            if (tex0Final) *tex0Final = kImg[i].tex0Soma;
        }
    }
    return true;
}

bool desenhar(px21quadro::Destino &d, const Params &P) {
    (void)d;
    PS2Runtime *rt = px21pacotes::runtimeGuardado().load(std::memory_order_relaxed);
    px21quadro::Destino *dst = px21quadro::estado().destino.load(std::memory_order_acquire);
    if (!rt || !dst) return false;
    // 1. mascara (441) e resultado (371) a partir da cena (fbp 80), meia resolucao 320x224
    px21brilhof4::Parametros M;
    M.ok = true; M.a = uint32_t(P.v10[0]) & 0xFFu; M.b = uint32_t(P.v10[2]) & 0xFFu; M.c = uint32_t(P.v10[1]) & 0xFFu; // ISW de vi1/vi3/vi2
    M.cena = {80u, 10u, 0u}; M.mascara = {441u, 10u, 0u}; M.resultado = {371u, 10u, 0u}; M.largura = 320u; M.altura = 224u;
    if (!px21brilhof4::desenharNaPlacaPal(M, P.pal)) return false;
    // 2/3. cascata e soma
    const GSDebugSnapshot snap = px21estadoquadro::retrato(rt->gs().getDebugSnapshot(), 4);
    px21pacotes::Comando C; C.runtime = rt; C.rdram = nullptr;
    uint32_t corFinal = 0; uint64_t alphaFinal = 0, tex0Final = 0;
    for (int parte = 0; parte < 3; ++parte)
        if (!montar(P, parte, snap.ctx[1].fba, dst, C.desenhos, &corFinal, &alphaFinal, &tex0Final)) return false;
    px21pacotes::executar(C, *dst);
    // 4. o estado do GS que o brilho deixaria (contexto 2), para quem ainda o le
    const uint64_t fin[][2] = {{0x00, kPrim}, {0x01, (uint64_t(0x3f800000u) << 32) | corFinal}, {0x07, tex0Final}, {0x09, kSoma.clamp},
                               {0x15, kTex1}, {0x19, kXyoff}, {0x41, kScissor}, {0x43, alphaFinal}, {0x45, 0u}, {0x48, kTest},
                               {0x4d, kFrameSoma}, {0x4f, kZbuf}};
    for (const auto &r : fin) px21estadoquadro::registro(uint8_t(r[0]), r[1]);
    return true;
}

} // namespace px21bloom

