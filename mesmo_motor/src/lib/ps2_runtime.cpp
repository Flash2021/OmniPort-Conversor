#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include "runtime/px21_wad_folder_v71.h" // PX21 V80xf
#include "runtime/reescrita/px21_troca_tela.h"
#include "runtime/reescrita/px21_tempo_pc.h"
#include "runtime/reescrita/px21_menu.h" // PX21 V80wf
#include "runtime/reescrita/px21_paginas.h" // PX21 V80vw
#include "runtime/reescrita/px21_apis.h" // PX21 V80ui
#include "runtime/reescrita/px21_sem_pausa.h" // PX21 V80uh
#if defined(__linux__)
#include <dirent.h>
#endif
#include <map>
#include <functional>
extern "C" void rlDrawRenderBatchActive(void); // PX21 V80nn2: do rlgl (raylib), para a foto (sem incluir o rlgl.h)
#include "runtime/reescrita/px21_janela.h" // PX21 V80ps
#include "runtime/reescrita/px21_ritmo_quadros.h" // PX21 V80rx
#include "runtime/reescrita/px21_passo_jogo.h"
#include "runtime/reescrita/px21_aplicar_estado.h" // PX21 V80nk: GIF lido pelo PC
#include "runtime/px21_topo_livre_v80de.h" // V80de
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <memory>
#include <mutex>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include "vu/NativeSkinningV37.h" // PX21 V64: contador das folhas nativas da VU0
#include "runtime/ben10_disc_mapping.h"
#include "runtime/reescrita/px21_servicos.h"
#include "runtime/ben10_iop_heap_bridge.h"
#include <cstdio>
#include "ps2_runtime.h"
#include "ps2_log.h"
#include "ps2_stubs.h"
#include "ps2_syscalls.h"
#include "game_overrides.h"
#include "ps2_runtime_macros.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/ee_scheduler.h"
#include "ThreadNaming.h"
// V80yc: Kernel/Stubs/Audio.h saiu (som do PS2 sem uso)
#include "Kernel/Stubs/GS.h"
// V80yc: Kernel/Stubs/MPEG.h saiu (video do PS2 sem uso)
#include "runtime/reescrita/px21_pacotes_ee.h" // PX21 V80kz: definirRuntime
#include "Kernel/Stubs/SIF.h" // PX21 V53: contadores SIF no despejo de travamento.
#include "runtime/diagnostics/PerformanceCounters.h"
#include "runtime/gs/gs_null_backend.h" // PX21 V80oj (8i): sem o GS de CPU
#include "runtime/gs/gs_backend_registry.h" // PX21 V73
#include <filesystem>
#include "ps2_host_backend.h"
#include "ps2_iop_host.h"
#include "ps2x/iop/iop_subsystem.h"

#include <iostream>
#include <stdexcept>
#include <fstream>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <chrono>
#include <atomic>
#include <thread>
#include <unordered_map>
#include <sstream>
#include <cctype> // PX21 V80tk: std::toupper no nome do modulo
#include "runtime/px21_agendador_v80tk.h" // PX21 V80tk (parte 10g)
#include "runtime/som/px21_som_alasd.h" // PX21 V80tj (etapa 11): driver de som nativo
#include "runtime/ben10_disc_mapping.h" // PX21 V80tj: setores do disco para os streams de musica
#include "runtime/reescrita/px21_fase.h"
#include <fstream>


namespace ps2_stubs
{
    void resetSifState();
}

#define ELF_MAGIC 0x464C457F // "\x7FELF" in little endian
#define ET_EXEC 2            // Executable file
#define EM_MIPS 8            // MIPS architecture
#define PT_LOAD 1            // Loadable segment

static constexpr int FB_WIDTH = 640;
static constexpr int FB_HEIGHT = 512;
static constexpr int DEFAULT_DISPLAY_HEIGHT = 448;
static constexpr uint32_t DEFAULT_FB_SIZE = FB_WIDTH * FB_HEIGHT * 4;
static constexpr uint32_t DEFAULT_FB_ADDR = (PS2_RAM_SIZE - DEFAULT_FB_SIZE - 0x10000u);
#if defined(PLATFORM_VITA)
static constexpr int HOST_WINDOW_WIDTH = 960;
static constexpr int HOST_WINDOW_HEIGHT = 544;
#else
static constexpr int HOST_WINDOW_WIDTH = FB_WIDTH;
static constexpr int HOST_WINDOW_HEIGHT = DEFAULT_DISPLAY_HEIGHT;
#endif
struct ElfHeader
{
    uint32_t magic;
    uint8_t elf_class;
    uint8_t endianness;
    uint8_t version;
    uint8_t os_abi;
    uint8_t abi_version;
    uint8_t padding[7];
    uint16_t type;
    uint16_t machine;
    uint32_t version2;
    uint32_t entry;
    uint32_t phoff;
    uint32_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
};

struct ProgramHeader
{
    uint32_t type;
    uint32_t offset;
    uint32_t vaddr;
    uint32_t paddr;
    uint32_t filesz;
    uint32_t memsz;
    uint32_t flags;
    uint32_t align;
};

namespace
{
    constexpr uint32_t kGuestHeapDefaultBase = 0x00100000u;
    constexpr uint32_t kGuestHeapDefaultAlignment = 16u;
    constexpr uint32_t kGuestHeapSafetyPad = 0x1000u;
    // PX21 V80dd: limite do heap do jogo. Era 0x01F00000 (1 MB abaixo do fim da RAM); o jogo precisa de ~0x01F40000
    // com o pool original de 21 MB (teste 184824: sbrk falhava em 0x01F2A000). Agora 0x01F80000 (+512 KB), deixando
    // 448 KB para a pilha principal (comeca em 0x01FF0000 e desce; no PS2 ela tem 64 KB) e as pilhas dos callbacks
    // acima do limite. PX21_HEAP_LIMITE_V80DD=0x... muda (entre 0x01E00000 e 0x01FC0000).
    inline uint32_t px21HeapLimiteV80dd() {
        static const uint32_t v = [] { // V80de: limite pelo modo do topo da RAM (seguro sem PX21_TOPO_LIVRE_V80DE=1)
            const uint32_t lim = px21v80de::heapLimite();
            return lim;
        }();
        return v;
    }
#define kGuestHeapHardLimit px21HeapLimiteV80dd()

    constexpr uint32_t COP0_CAUSE_EXCCODE_MASK = 0x0000007Cu;
    constexpr uint32_t COP0_CAUSE_BD = 0x80000000u;
    constexpr uint32_t COP0_STATUS_EXL = 0x00000002u;
    constexpr uint32_t COP0_STATUS_BEV = 0x00400000u;
    constexpr uint32_t EXCEPTION_VECTOR_GENERAL = 0x80000080u;
    constexpr uint32_t EXCEPTION_VECTOR_TLB_REFILL = 0x80000000u;
    constexpr uint32_t EXCEPTION_VECTOR_BOOT = 0xBFC00200u;

    struct DispatchHistory
    {
        std::array<uint32_t, 64> pcs{};
        uint32_t next = 0u;
        bool wrapped = false;
    };

    thread_local DispatchHistory g_dispatchHistory;

    bool computeFileCrc32(const std::string &path, uint32_t &crcOut)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            return false;
        }

        static const std::array<uint32_t, 256> table = []
        {
            std::array<uint32_t, 256> values{};
            for (uint32_t i = 0; i < values.size(); ++i)
            {
                uint32_t value = i;
                for (uint32_t bit = 0; bit < 8; ++bit)
                {
                    value = (value & 1u) ? (0xEDB88320u ^ (value >> 1u)) : (value >> 1u);
                }
                values[i] = value;
            }
            return values;
        }();

        uint32_t crc = 0xFFFFFFFFu;
        std::array<uint8_t, 16 * 1024> buffer{};
        while (file.good())
        {
            file.read(reinterpret_cast<char *>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
            const std::streamsize count = file.gcount();
            for (std::streamsize i = 0; i < count; ++i)
            {
                crc = table[(crc ^ buffer[static_cast<size_t>(i)]) & 0xFFu] ^ (crc >> 8u);
            }
        }
        if (file.bad())
        {
            return false;
        }
        crcOut = ~crc;
        return true;
    }

    void pushDispatchPc(uint32_t pc)
    {
        DispatchHistory &h = g_dispatchHistory;
        h.pcs[h.next] = pc;
        h.next = (h.next + 1u) % static_cast<uint32_t>(h.pcs.size());
        if (h.next == 0u)
        {
            h.wrapped = true;
        }
    }

    std::string formatDispatchHistory()
    {
        const DispatchHistory &h = g_dispatchHistory;
        const uint32_t count = h.wrapped ? static_cast<uint32_t>(h.pcs.size()) : h.next;
        if (count == 0u)
        {
            return "(empty)";
        }

        std::ostringstream oss;
        bool first = true;
        for (uint32_t i = 0u; i < count; ++i)
        {
            const uint32_t idx = (h.next + h.pcs.size() - count + i) % static_cast<uint32_t>(h.pcs.size());
            if (!first)
            {
                oss << " -> ";
            }
            first = false;
            oss << "0x" << std::hex << h.pcs[idx];
        }
        return oss.str();
    }

    uint32_t selectExceptionVector(const R5900Context *ctx, bool tlbRefill)
    {
        if (ctx->cop0_status & COP0_STATUS_BEV)
        {
            return EXCEPTION_VECTOR_BOOT;
        }
        return tlbRefill ? EXCEPTION_VECTOR_TLB_REFILL : EXCEPTION_VECTOR_GENERAL;
    }

    void seedVu0IdleSuccess(R5900Context *ctx)
    {
        if (!ctx)
        {
            return;
        }

        ctx->vu0_clip_flags = 0;
        ctx->vu0_clip_flags2 = 0;
        ctx->vu0_mac_flags = 0;
        ctx->vu0_status = 0;
        ctx->vu0_q = 1.0f;
        ctx->vu0_r = _mm_castsi128_ps(_mm_set1_epi32(0x3F800000));
        ctx->vu0_vpu_stat = 0;
        ctx->vu0_vpu_stat2 = 0;
    }

    // PX21 V66: atalho das folhas de skinning da VU0 (V37: entradas 0x0, 0x38 e 0x140).
    // O laco de vertices do EE (0x15f198) faz 3 VCALLMS a cada 2 vertices; antes cada
    // uma passava por V65 (imagem recusada), diagnostico V64, copia completa do estado,
    // reset do escalonador e VU1Interpreter::run so para chegar a mesma folha.
    // Aqui a folha roda direto sobre um VU1State desta thread, com exatamente os
    // campos que copyVu0ContextToState daria a ela (vf, vi, acc, mac, status, pc e bits
    // D/T) e a saida publicada como copyVu0StateToContext faria. Campos que a folha
    // nao toca e a ida e volta preservaria (q, p, i, clip, itop) ficam como estao; os
    // que a volta normaliza (vf0, vi0, R, clip2, vpu_stat) sao normalizados aqui.
    // Mesmas condicoes do caminho antigo: controle nativo V30 ligado, sem selecao
    // explicita de variante de CPU (PX21_CPU_MODE), assinatura completa conferida e
    // arredondamento por truncamento dentro de skinning::execute.
    // PX21 V80oy: sem o interpretador da VU0 nao ha mais para onde "desligar" as folhas: as chaves PX21_SKINNING_DIRETO_V66,
    // PX21_CPU_MODE (variante do interpretador) e B10OR_NATIVE_CONTROL_V30 sairam.

    bool px21SkinningDirectV66(R5900Context *ctx, const uint8_t *data, uint32_t entry)
    {
        if ((entry != 0x0u && entry != 0x38u && entry != 0x140u) || (ctx->vu0_fbrst & ((1u << 2) | (1u << 3))))
            return false;
        static thread_local VU1State state{};
        // PX21 V80ow (etapa 17): as folhas leem e gravam os VF direto no contexto do EE (antes: 31 registros copiados na ida e
        // na volta a cada chamada, ~2% da thread do jogo). Os que a folha nao grava ficam como estavam (igual a copia de volta).
        state.vi[0] = 0;
        for (uint32_t i = 1; i < 16u; ++i)
            state.vi[i] = static_cast<int16_t>(ctx->vi[i]);
        _mm_storeu_ps(state.acc, ctx->vu0_acc);
        state.mac = ctx->vu0_mac_flags;
        state.status = ctx->vu0_status;
        state.pc = entry;
        state.dBitEnabled = state.tBitEnabled = false;
        if (!b10or::vector::skinning::execute(state, data, PS2_VU0_DATA_SIZE, 4096u,
                                              reinterpret_cast<float (*)[4]>(ctx->vu0_vf)))
            return false;
        ctx->vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);
        ctx->vi[0] = 0;
        for (uint32_t i = 1; i < 16u; ++i)
            ctx->vi[i] = static_cast<uint16_t>(state.vi[i]);
        ctx->vu0_acc = _mm_loadu_ps(state.acc);
        alignas(16) uint32_t rWords[4]{};
        _mm_storeu_si128(reinterpret_cast<__m128i *>(rWords), _mm_castps_si128(ctx->vu0_r));
        ctx->vu0_r = _mm_castsi128_ps(_mm_set1_epi32(static_cast<int32_t>(0x3F800000u | (rWords[0] & 0x007FFFFFu))));
        ctx->vu0_mac_flags = state.mac;
        ctx->vu0_clip_flags2 = ctx->vu0_clip_flags;
        ctx->vu0_status = static_cast<uint16_t>(state.status);
        ctx->vu0_pc = state.pc;
        ctx->vu0_tpc = state.pc;
        ctx->vu0_vpu_stat &= 0xFF00u;
        ctx->vu0_vpu_stat2 = 0;
        return true;
    }

    void raiseCop0Exception(R5900Context *ctx, uint32_t exceptionCode, bool tlbRefill = false)
    {
        if (ctx->in_delay_slot)
        {
            ctx->cop0_epc = ctx->branch_pc;
            ctx->cop0_cause = (ctx->cop0_cause & ~COP0_CAUSE_EXCCODE_MASK) |
                              ((exceptionCode << 2) & COP0_CAUSE_EXCCODE_MASK) |
                              COP0_CAUSE_BD;
        }
        else
        {
            ctx->cop0_epc = ctx->pc;
            ctx->cop0_cause = (ctx->cop0_cause & ~(COP0_CAUSE_EXCCODE_MASK | COP0_CAUSE_BD)) |
                              ((exceptionCode << 2) & COP0_CAUSE_EXCCODE_MASK);
        }

        ctx->cop0_status |= COP0_STATUS_EXL;
        ctx->pc = selectExceptionVector(ctx, tlbRefill);
        ctx->in_delay_slot = false;
    }

    std::filesystem::path normalizeAbsolutePath(const std::filesystem::path &path)
    {
        if (path.empty())
        {
            return {};
        }

#if defined(PLATFORM_VITA)
        const std::string generic = path.generic_string();
        const std::size_t colon = generic.find(':');
        if (colon != std::string::npos && colon != 0u)
        {
            const std::size_t slash = generic.find_first_of("/\\");
            if (slash == std::string::npos || colon < slash)
            {
                return path.lexically_normal();
            }
        }
#endif

        std::error_code ec;
        const std::filesystem::path absolute = std::filesystem::absolute(path, ec);
        if (ec)
        {
            return path.lexically_normal();
        }
        return absolute.lexically_normal();
    }

    PS2Runtime::IoPaths &runtimeIoPaths()
    {
        static PS2Runtime::IoPaths paths = []()
        {
            PS2Runtime::IoPaths defaults;
            std::error_code ec;
            const std::filesystem::path cwd = std::filesystem::current_path(ec);
            defaults.elfDirectory = ec ? std::filesystem::path(".") : cwd.lexically_normal();
            defaults.hostRoot = defaults.elfDirectory;
            defaults.cdRoot = defaults.elfDirectory;
            defaults.mcRoot = defaults.elfDirectory / "mc0";
            return defaults;
        }();

        return paths;
    }

    std::string readGuestPrintableString(const uint8_t *rdram, uint32_t addr, size_t maxLen)
    {
        std::string out;
        if (!rdram || maxLen == 0)
        {
            return out;
        }

        out.reserve(std::min<size_t>(maxLen, 64));
        for (size_t i = 0; i < maxLen; ++i)
        {
            const char ch = static_cast<char>(rdram[(addr + static_cast<uint32_t>(i)) & PS2_RAM_MASK]);
            if (ch == '\0')
            {
                break;
            }
            if (ch >= 0x20 && ch < 0x7F)
            {
                out.push_back(ch);
            }
            else
            {
                out.push_back('.');
            }
        }
        return out;
    }
}

// PX21 V80ps (etapa 9c): no modo SDL, a mesma regra do UploadFrame para pegar o quadro novo (uma vez por batida do VBlank do EE)
// V80xh: mostrar a imagem quando a troca termina (luta com a "60 FPS Logic", limite 60 ou menos; acima de 60: V80rx)
static uint64_t g_px21TrocaMostradaV80xh = std::numeric_limits<uint64_t>::max(); // (so a thread da janela)
static bool rt_px21NaTrocaV80xh()
{
    // V80zl: com a geracao de quadros num monitor de 60 a logica volta a 30; mostrar a cada batida entregava tambem a cena pela metade,
    // e o gerador via 60 entregas por segundo (monitor cheio) e nunca gerava
    // V80zzd (usuario 25/12/2026: a 30 "parecia bem menos que isso"): com a logica a 30 tambem. Pela batida, a imagem pega era ora a nova, ora a
    // antiga (repetia uma e depois andava duas). PX21_TROCA_A_30=0 volta ao antigo.
    return px21passo::batidasPedidas().load(std::memory_order_relaxed) >= 2;
}
static void rt_px21LatchV80ps(PS2Runtime *rt)
{
    static uint64_t ultimo = std::numeric_limits<uint64_t>::max();
    uint64_t &ultimaTroca = g_px21TrocaMostradaV80xh;
    const uint64_t t = rt->eeScheduler().currentVSyncTick();
    const uint64_t troca = px21ritmo::trocas().load(std::memory_order_acquire);
    if (px21ritmo::ativo()) { // PX21 V80rx (etapa 10f): acima de 60 na luta, uma apresentacao por troca de tela do jogo
        px21umacena::vale().store(false, std::memory_order_release); // V80zzf
        if (troca != ultimaTroca) { rt->gs().latchHostPresentationFrame(); ultimaTroca = troca; }
        ultimo = t;
        return;
    }
    // PX21 V80xh (engasgo do tornado do Chama): na luta a 60, a batida (t) muda ANTES de a rotina dela mandar os desenhos do quadro
    // (func_14EB10, que soma 1 em trocas() no fim). Mostrar pela batida era uma corrida: ora o quadro novo entrava, ora ficava para a
    // batida seguinte junto com o proximo (imagem repetida e depois 2 quadros de uma vez na placa). Agora mostra quando a troca
    // termina; sem troca em 4 batidas (pausa, carregamento) mostra assim mesmo. PX21_MOSTRAR_NA_TROCA=0 volta ao antigo.
    if (rt_px21NaTrocaV80xh()) {
        if (troca != ultimaTroca || t >= ultimo + 4u || t < ultimo) {
            // PX21 V80zzd: trocas() anda quando a lista e ENTREGUE a thread da lista; sem esperar os desenhos (V80zb, so nos menus) a imagem
            // pega podia ser ainda a anterior: repetia uma e depois andava duas. PX21_ESPERA_LISTA_LUTA=0 volta ao antigo.
            const auto ini = std::chrono::steady_clock::now();
            if (troca != ultimaTroca) { try { rt->memory().px21DrainV52(Px21Vif1AsyncV52::ReasonLibgraph); } catch (...) {} }
            rt->gs().latchHostPresentationFrame(); ultimaTroca = troca; ultimo = t;
            px21umacena::mostrada().store(troca, std::memory_order_release); px21umacena::vale().store(true, std::memory_order_release); } // V80zzf
        return;
    }
    // PX21 V80yz: nos MENUS e carregamentos a mesma corrida da V80xh repetia ~1 em cada 8 imagens com a CPU folgada (medido: batidas com
    // trocas 1-0-2: o quadro foi feito, mas chegou um instante depois de a janela pegar a imagem). Na virada da batida, se a troca dela
    // ainda nao veio, espera no maximo 8 ms por ela. So espera se a MEDIA recente de trocas por batida passa de 0,8 (menu ~1, mesmo com
    // a falha 1-0-2; CG = 0,5; jogo parado = 0): as CGs a 60 seguem so a batida. PX21_ESPERA_TROCA=0 desliga. Portavel (C++17).
    px21umacena::vale().store(false, std::memory_order_release); // V80zzf: menus e carregamentos seguem a batida
    if (t != ultimo) {
        static double media = 0.0; static uint64_t salvas = 0, perdidas = 0;
        uint64_t agora = troca; const auto iniV80za = std::chrono::steady_clock::now(); 
        if (agora == ultimaTroca && media > 0.8) {
            const auto fim = std::chrono::steady_clock::now() + std::chrono::milliseconds(8);
            while ((agora = px21ritmo::trocas().load(std::memory_order_acquire)) == ultimaTroca && std::chrono::steady_clock::now() < fim)
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            ++(agora != ultimaTroca ? salvas : perdidas);
        }
        media += (double(std::min<uint64_t>(agora - ultimaTroca, 4u)) - media) * 0.1;
        // PX21 V80zb: trocas() anda quando a lista do quadro e ENTREGUE a thread da lista (Px21Vif1AsyncV52), nao quando os desenhos ficam
        // prontos. Pegar a imagem nesse meio-tempo mostrava o quadro anterior de novo (e o novo so na batida seguinte): medido, quase todo
        // dobrado que sobrou nos menus vinha de uma troca pega no mesmo instante. Espera os desenhos dela. PX21_ESPERA_LISTA=0 desliga.
        if (agora != ultimaTroca) {
            const auto ini = std::chrono::steady_clock::now();
            try { rt->memory().px21DrainV52(Px21Vif1AsyncV52::ReasonLibgraph); } catch (...) {} // (o erro ja foi escrito no log pela propria thread)
        }
        rt->gs().latchHostPresentationFrame(); ultimo = t; ultimaTroca = agora;
    }
}

PS2Runtime::PS2Runtime()
{
    m_iopHost = std::make_unique<PS2IopHostAdapter>(*this);
    m_iopSubsystem = std::make_unique<ps2x::iop::IopSubsystem>(*m_iopHost);

    m_eeScheduler = std::make_unique<EeScheduler>(*this);

    // Assign rather than memset: R5900Context's constructor zeroes itself and
    // then applies the COP0 reset values, which a memset here would discard.
    m_cpuContext = R5900Context{};

    // R0 is always zero in MIPS
    m_cpuContext.r[0] = _mm_set1_epi32(0);
    m_cpuContext.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);
    m_cpuContext.vu0_q = 1.0f;
    m_cpuContext.vu0_r = _mm_castsi128_ps(_mm_set1_epi32(0x3F800000));

    // Stack pointer (SP) and global pointer (GP) will be set by the loaded ELF

    m_loadedModules.clear();
    m_guestHeapBlocks.clear();
    m_guestHeapBase = kGuestHeapDefaultBase;
    m_guestHeapEnd = kGuestHeapDefaultBase;
    m_guestHeapLimit = std::min(kGuestHeapHardLimit, PS2_RAM_SIZE);
    m_guestHeapSuggestedBase = kGuestHeapDefaultBase;
    m_guestHeapConfigured = false;
    m_asyncCallbackStackFloor = std::min(kGuestHeapHardLimit, PS2_RAM_SIZE);
    m_asyncCallbackStackTop = PS2_RAM_SIZE;
    m_asyncCallbackStackFloor = px21v80de::callbackPilhasPiso(); m_asyncCallbackStackTop = px21v80de::callbackPilhasTopo(); // V80de
}

static void PX21ReleaseWindowBackendV12(PS2Runtime &runtime) {
    // Shared contexts borrow the window display. Destroy them while it exists.
    runtime.gs().setRasterBackend(std::make_unique<GSNullBackend>()); // V80oj
}

PS2Runtime::~PS2Runtime()
{
    try
    {
        requestStop();
        m_iopSubsystem.reset();
        m_iopHost.reset();
#if defined(PLATFORM_VITA)
        m_audioBackend.stopAll();
        m_audioBackend.setAudioReady(false);
#else
        if (IsAudioDeviceReady())
        {
            CloseAudioDevice();
            m_audioBackend.setAudioReady(false);
        }
#endif
        if (px21janela::pronta()) // V80ps
        {
            PX21ReleaseWindowBackendV12(*this);
            px21janela::fechar();
        }

        m_loadedModules.clear();
    }
    catch (const std::exception &e)
    {
        std::cerr << "[~PS2Runtime] cleanup exception: " << e.what() << std::endl;
    }
    catch (...)
    {
        std::cerr << "[~PS2Runtime] cleanup exception: unknown" << std::endl;
    }
}

// PX21 V79: o IOP avanca em lotes. Antes, cada ponto seguro do EE (~32 ciclos) rodava o
// IOP por 4 ciclos dele: ~2 milhoes de entradas por segundo, cada uma com RPC, DMA, mixer
// da SPU2, callbacks, timers e o agendador do IOP (teste 201946: IOP 12,5% do tempo com
// so ~320 mil instrucoes/s). Agora os ciclos do EE acumulam e o IOP roda a cada
// PX21_IOP_LOTE_V79 ciclos do EE (padrao 1024, ~3,5 us de tempo emulado). Antes de toda
// conversa direta do EE com o IOP (RPC, SIF, modulos, memoria do IOP) o IOP e posto em
// dia, entao a ordem dessas operacoes nao muda. PX21_IOP_LOTE_V79=0 volta ao antigo.
// PX21 V80ya (etapa 16, parte 3): o IOP saiu do jogo. O lote de ciclos (V79/V80tj), o "IOP parado" (V80xz) e o caso sem lote dos
// modulos da CG (V80ba) acabaram: nada roda no lugar do IOP. Os avisos de leitura pronta (px21arqV80tl::tique) continuam no mesmo
// ritmo de antes (a cada 16384 ciclos do EE, o lote do V80tj).
namespace px21iopV80ve { int novoBink(); bool ficticio(int id); bool servidorNoPc(uint32_t sid); extern bool binkAtivo; } // PX21 V80ve/vg (definido mais abaixo)

ps2x::iop::ModuleLoadResult PS2Runtime::loadIopModule(std::string_view path, const void *arguments, uint32_t argumentSize)
{
    // PX21 V80tk (etapa 11, parte 7 - limpeza do IOP): com o som nativo o driver de som do jogo (ALASD.IRX) nao e mais
    // carregado no IOP: todo o RPC 0x01212121 e atendido no PC (px21_som_alasd). O CDARB nao importa nada do ALASD
    // (conferido no .irx: so sifman/thbase/libsd...). O LIBSD continua carregado (o CDARB e o modulo de IOP da Bink o
    // importam), mas parado: ninguem chama o sceSdInit e as transferencias do CDARB sao atendidas no PC.
    if (px21som::somNativoLigado())
    {
        std::string nome(path);
        const size_t barra = nome.find_last_of("/\\:");
        if (barra != std::string::npos) nome = nome.substr(barra + 1);
        for (char &c : nome) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (const size_t pv = nome.find(';'); pv != std::string::npos) nome.resize(pv);
        if (nome == "ALASD.IRX" || nome == "SN_ALASD.IRX")
        {
            ps2x::iop::ModuleLoadResult r{};
            r.handled = true; r.moduleId = 0x7A50; r.startResult = 0; // id ficticio, fora da faixa usada pelo IOP
            return r;
        }
        // PX21 V80ve (etapa 16, 1a parte): CD (CDVDFSV), leitor de arquivos (CDARB) e LIBSD nao sao mais carregados no IOP: o PC
        // atende o que eles atendiam (px21iopV80ve, em handleIopRpc). O CDARB e carregado 2 vezes pelo jogo: a 2a nao fica residente
        // (registro de biblioteca duplicado: start=1), como antes.
        // PX21 V80wx (etapa 15): os dois modulos do cartao tambem nao (saves em arquivos do PC)
        if (nome == "MCMAN.IRX" || nome == "MCSERV.IRX")
        {
            ps2x::iop::ModuleLoadResult r{};
            r.handled = true; r.moduleId = nome == "MCMAN.IRX" ? 0x7A55 : 0x7A56; r.startResult = 0;
            return r;
        }
        // PX21 V80xz (etapa 16, fim): nem os tres do controle (lido direto do PC desde a V80xv; ninguem chama os servidores deles)
        if ((nome == "SIO2MAN.IRX" || nome == "MTAPMAN.IRX" || nome == "PADMAN.IRX"))
        {
            ps2x::iop::ModuleLoadResult r{};
            r.handled = true; r.moduleId = nome == "SIO2MAN.IRX" ? 0x7A57 : nome == "MTAPMAN.IRX" ? 0x7A58 : 0x7A59; r.startResult = 0;
            return r;
        }
        if (nome == "CDVDFSV.IRX" || nome == "CDARB.IRX" || nome == "LIBSD.IRX")
        {
            static int cdarbs = 0;
            ps2x::iop::ModuleLoadResult r{};
            r.handled = true;
            if (nome == "CDVDFSV.IRX") r.moduleId = 0x7A51;
            else if (nome == "LIBSD.IRX") r.moduleId = 0x7A54;
            else r.moduleId = 0x7A52 + std::min(cdarbs, 1);
            r.startResult = (nome == "CDARB.IRX" && cdarbs++ > 0) ? 1 : 0;
            std::fprintf(stderr, "[PX21-IOP-V80ve] %s nao carregado no IOP: atendido no PC (id ficticio %d, start=%d)\n", nome.c_str(), r.moduleId, r.startResult);
            return r;
        }
    }
    auto scope = m_iopHost->enterCall(nullptr, m_memory.getRDRAM());
    const auto px21r = m_iopSubsystem->loadModule(path, arguments, argumentSize);
    return px21r;
}

ps2x::iop::ModuleLoadResult PS2Runtime::loadIopModuleBuffer(uint32_t guestAddress, const void *arguments, uint32_t argumentSize)
{
    if (px21som::somNativoLigado())
    { // PX21 V80vg (etapa 16): o modulo de buffer (audio/leitor do Bink) nao vai mais ao IOP. O que ele fazia (sonda V80vf): ao
      // iniciar, avisa o EE com o comando SIF cid 1 {0x10, 0, 1, 3} ("leitor pronto": o tratador sub_001B23C8 liga 0x271b6c, que
      // sub_001B3678 espera). O jogo manda depois o tipo 5 (configuracao), engolido em sendIopSifCommand. Nada mais: o video e o som
      // saem do player nativo (px21_bink_nativo). Parar (LOADFILE f7) e descarregar (f8) sao respondidos em px21iopV80ve::atender.
        ps2x::iop::ModuleLoadResult r{};
        r.handled = true; r.moduleId = px21iopV80ve::novoBink(); r.startResult = 2; // residente removivel, como o modulo real
        px21iopV80ve::binkAtivo = true;
        const uint32_t pronto[4] = {0x10u, 0u, 1u, 3u};
        const bool entregue = ps2_stubs::dispatchSifCommand(m_memory.getRDRAM(), this, 1u, pronto, sizeof(pronto));
        
        return r;
    }
    auto scope = m_iopHost->enterCall(nullptr, m_memory.getRDRAM());
    const auto loaded = m_iopSubsystem->loadModuleBuffer(guestAddress, arguments, argumentSize);
    return loaded;
}

bool PS2Runtime::stopIopModule(int32_t moduleId, int32_t *result)
{
    if (px21iopV80ve::ficticio(moduleId)) { if (result) *result = 1; return true; } // PX21 V80ve: modulo atendido no PC

    auto scope = m_iopHost->enterCall(nullptr, m_memory.getRDRAM());
    const bool stopped=m_iopSubsystem->stopModule(moduleId,result);

    return stopped;
}

ps2x::iop::RpcAbi PS2Runtime::selectIopRpcAbi(const ps2x::iop::RpcAbiRequest &request) const
{
    return m_iopSubsystem->selectRpcAbi(request);
}

bool PS2Runtime::canBindIopRpc(uint32_t sid) const noexcept
{
    if (sid == 0x01212121u && px21som::somNativoLigado()) // PX21 V80tk: servidor de som atendido no PC (sem ALASD no IOP)
        return true;
    if (px21iopV80ve::servidorNoPc(sid)) // PX21 V80ve: CDARB e CDVDFSV atendidos no PC (nao carregados no IOP)
        return true;
    return m_iopSubsystem->canBindRpc(sid);
}

// PX21 V80tj (etapa 11): o driver de som do jogo (sid 0x01212121) e atendido direto no PC (px21_som_alasd), sem o
// IOP, o LIBSD nem a SPU2 imitada. Ligado com PX21_SOM_NATIVO=1. A RAM do IOP continua sendo so memoria: e la que o
// EE deixa os bancos de amostras (SifSetDma) antes do comando Transfer.
static bool px21SomNativoRpcV80tj(PS2Runtime &rt, ps2x::iop::IopSubsystem &iop, uint8_t *rdram, const ps2x::iop::RpcRequest &request,
                                  ps2x::iop::RpcResult &result)
{
    // PX21 V80tj: diagnóstico (PX21_DIAG_SOM=1) dos pedidos de som nos dois modos (antigo e nativo) para comparar.
    if (request.sid != px21som::Alasd::kSid || !px21som::somNativoLigado() || !rdram)
        return false;
    if (!px21som::alasd())
    {
        px21som::Ponte ponte;
        ponte.alocarIop = [&iop](uint32_t n) { return iop.allocateMemory(n, 64u); };
        ponte.liberarIop = [&iop](uint32_t a) { (void)iop.freeMemory(a); };
        ponte.maiorLivreIop = [&iop]() { return iop.maxFreeMemory(); };
        ponte.lerIop = [&iop](uint32_t a, void *d, uint32_t n) { return iop.readMemory(a & 0x1FFFFFu, d, n); };
        ponte.gravarIop = [&iop](uint32_t a, const void *s, uint32_t n) { return iop.writeMemory(a & 0x1FFFFFu, s, n); };
        ponte.lerSetores = [](uint32_t lsn, uint32_t setores, void *destino) {
            // Disco como o IOP o publica (pasta extraida ou imagem): arquivo que contem o setor.
            std::memset(destino, 0, size_t(setores) * 2048u);
            const std::filesystem::path imagem = PS2Runtime::getIoPaths().cdImage;
            if (!imagem.empty())
            {
                std::ifstream f(imagem, std::ios::binary);
                f.seekg(std::streamoff(uint64_t(lsn) * 2048u));
                f.read(static_cast<char *>(destino), std::streamsize(size_t(setores) * 2048u));
                return bool(f) || f.gcount() > 0;
            }
            const auto ext = ben10_disc_mapping::resolve(lsn, 1u);
            if (!ext) return false;
            std::ifstream f(ext->path, std::ios::binary);
            const uint64_t posicao = uint64_t(lsn - ext->lsn) * 2048u; const size_t tamanho = size_t(setores) * 2048u;
            f.seekg(std::streamoff(posicao));
            f.read(static_cast<char *>(destino), std::streamsize(tamanho));
            // PX21 V80xf: no jogo instalado o GAME.WAD e so um marcador vazio; o conteudo vem dos arquivos soltos (dados/), como nos
            // outros dois leitores. Sem isto as falas lidas do disco aos poucos saiam em silencio.
            uint8_t *const dados = static_cast<uint8_t *>(destino);
            
            const bool lido = px21WadFolderV71::overlay(ext->path, posicao, dados, tamanho);
            return lido && f.gcount() > 0;
        };
        ponte.caminhoReverb = (PS2Runtime::getIoPaths().cdRoot / "som" / "reverb.bin").string(); // PX21 V80ya
        ponte.caminhoLibsd = (PS2Runtime::getIoPaths().cdRoot / "MODULES" / "LIBSD.IRX").string();
        px21som::criarAlasd(std::move(ponte));
        // PX21 V80ya: sem SPU2 imitada nem LIBSD no IOP; as amostras do CDARB vao ao som nativo pelo leitor de arquivos do PC
    }
    (void)rt;
    constexpr uint32_t kMascaraEe = 0x01FFFFFFu;
    std::vector<uint8_t> enviado;
    if (request.send.address && request.send.size)
    {
        const uint32_t a = request.send.address & kMascaraEe;
        const uint32_t n = std::min<uint32_t>(request.send.size, 0x02000000u - a);
        enviado.assign(rdram + a, rdram + a + n);
    }
    std::vector<uint8_t> resposta(request.receive.size);
    px21som::alasd()->rpc(request.function, enviado.data(), uint32_t(enviado.size()), resposta.data(), uint32_t(resposta.size()));
    if (request.receive.address && request.receive.size)
    {
        const uint32_t a = request.receive.address & kMascaraEe;
        std::memcpy(rdram + a, resposta.data(), std::min<size_t>(resposta.size(), 0x02000000u - a));
    }
    result.handled = true;
    result.resultAddress = request.receive.address;
    result.serverDispatchPolicy = ps2x::iop::ServerDispatchPolicy::Suppress;
    result.signalNowaitCompletion = true;
    result.signalCompletion = true;
    return true;
}

// PX21 V80tl (etapa 14, parte 1: arquivos direto do EE). O leitor de arquivos do jogo e o CDARB.IRX (sid 0x01212122). Antes,
// cada leitura dava a volta pelo IOP: RPC -> fila da thread do CDARB -> sceCdRead (que ja lia os arquivos do PC) -> DMA do SIF
// para o EE (ou sceSdVoiceTrans para a RAM de som) -> comando SIF cid 0 de volta -> handler do EE 0x12c040 -> callback(res, arg).
// Agora a funcao 2 (ler) e atendida aqui: os setores saem do mesmo leitor do sceCdRead (imagem ou ISO virtual da pasta do PC,
// IopSubsystem::lerSetoresDisco) direto para a RAM do EE (tipo 0) ou para o motor de som nativo (tipo 2); a resposta do RPC e o
// id do pedido (o EE grava esse id como "ocupado" no argumento DEPOIS da volta do RPC, 0x12c298, e o callback zera); por isso o
// aviso de pronto (pacote de 24 bytes: +12 bytes lidos, +16 callback, +20 argumento) e entregue so alguns lotes depois, do mesmo
// lugar onde o IOP rodaria (advanceIopEeCycles). Formato conferido no CDARB.IRX (REESCRITA_PC/arquivos/cdarb.s: RPC 0x44, fila
// 0xdd4, aviso 0xc14/0xd58) e no EE (0x12c1f8, 0x12c040, callback 0x196ce0 = bytes>>11). O que nao e esse caso (outros tipos,
// funcao 3 com callback no IOP, modo de arquivos do ioman) continua pelo IOP. PX21_ARQUIVOS_NATIVO=0 volta ao IOP.
namespace px21arqV80tl {
struct Aviso { uint64_t pronto; uint32_t bytes, callback, argumento; };
std::vector<Aviso> pendentes;
bool modoDisco = false;            // f0 do CDARB com palavra 0 != 0: leitura por setor (o que o jogo usa)
uint32_t proximoId = 1u;
uint64_t lidas = 0, paraSom = 0, peloIop = 0;
constexpr uint64_t kAtrasoCiclos = 32768u; // >= 2 lotes do IOP (~110 us): bem depois do EE gravar o "ocupado"
bool ligado() {
    return true;
}
bool diag() { return false; }
// Entrega os avisos cujo tempo chegou. Chamado na thread do jogo, no mesmo ponto em que o IOP rodaria.
void tique(PS2Runtime &rt, uint8_t *rdram) {
    if (pendentes.empty()) return;
    const uint64_t agora = px21agendV80tk::agora();
    size_t j = 0;
    for (size_t i = 0; i < pendentes.size(); ++i) {
        const Aviso &a = pendentes[i];
        if (a.pronto > agora) { pendentes[j++] = a; continue; }
        uint8_t pacote[24] = {};
        const uint32_t w0 = 24u, cid = 0u;
        std::memcpy(pacote + 0, &w0, 4); std::memcpy(pacote + 8, &cid, 4);
        std::memcpy(pacote + 12, &a.bytes, 4); std::memcpy(pacote + 16, &a.callback, 4); std::memcpy(pacote + 20, &a.argumento, 4);
        (void)ps2_stubs::dispatchSifCommand(rdram, &rt, cid, pacote, sizeof(pacote));
    }
    pendentes.resize(j);
}
} // namespace px21arqV80tl

static bool px21ArquivosRpcV80tl(PS2Runtime &rt, ps2x::iop::IopSubsystem &iop, uint8_t *rdram, const ps2x::iop::RpcRequest &request,
                                 ps2x::iop::RpcResult &result)
{
    namespace A = px21arqV80tl;
    if (request.sid != 0x01212122u || !rdram || !A::ligado())
        return false;
    constexpr uint32_t kMascaraEe = 0x01FFFFFFu;
    auto palavra = [&](uint32_t i) { uint32_t v = 0; if (request.send.address && request.send.size >= 4u * (i + 1u)) std::memcpy(&v, rdram + ((request.send.address & kMascaraEe) + 4u * i), 4); return v; };
    if (request.function == 0u) { A::modoDisco = palavra(0) != 0u; return false; } // f0 segue pelo IOP (inicia o CDARB); so anota o modo
    if (request.function != 2u || !A::modoDisco || request.send.size < 32u)
        return false;
    const uint32_t lsn = palavra(1), setores = palavra(2), destino = palavra(3), tipo = palavra(5), callback = palavra(6), argumento = palavra(7);
    const uint64_t bytes = uint64_t(setores) * 2048u;
    const bool paraEe = tipo == 0u && (destino & kMascaraEe) + bytes <= 0x02000000u;
    const bool paraSom = tipo == 2u && px21som::alasd() != nullptr && bytes <= 0x200000u;
    if (!paraEe && !paraSom)
    {
        ++A::peloIop;
        return false;
    }
    // EE: le direto na RAM do jogo (sem buffer nem copia). Som: buffer reaproveitado. Se a leitura falhar, o pedido inteiro
    // segue pelo IOP, que trata o erro como sempre tratou.
    static std::vector<uint8_t> dadosSom; // so a thread do jogo
    if (paraSom) dadosSom.resize(size_t(bytes));
    if (paraEe) px21paginas::antesDoSistema(rdram + (destino & kMascaraEe), size_t(bytes)); // PX21 V80vw: leitura pelo sistema
    if (paraEe) px21hdcena::leitura(lsn, setores); // PX21 V80yy: qual cena esta carregando (pacote HD carrega antes)
    bool px21Lido; { px21disco::Medida md(bytes); px21Lido = iop.lerSetoresDisco(lsn, setores, paraEe ? rdram + (destino & kMascaraEe) : dadosSom.data()); } // V80wf
    if (!px21Lido)
    {
        ++A::peloIop;
        std::fprintf(stderr, "[PX21-ARQ-V80tl] leitura falhou (lsn=0x%x setores=%u): segue pelo IOP\n", lsn, setores);
        return false;
    }
    if (paraSom) px21som::alasd()->transferirParaSom(destino, dadosSom.data(), uint32_t(bytes));
    const uint32_t id = A::proximoId++;
    if (A::proximoId == 0u) A::proximoId = 1u;
    if (request.receive.address && request.receive.size >= 4u) // so a palavra 0 (id); as outras ficam como o f0 do IOP deixou
        std::memcpy(rdram + (request.receive.address & kMascaraEe), &id, 4);
    if (callback != 0u)
        A::pendentes.push_back({px21agendV80tk::agora() + A::kAtrasoCiclos, uint32_t(bytes), callback, argumento});
    ++A::lidas;  A::paraSom += paraSom;
    (void)rt;
    result.handled = true;
    result.resultAddress = request.receive.address;
    result.serverDispatchPolicy = ps2x::iop::ServerDispatchPolicy::Suppress;
    result.signalNowaitCompletion = true;
    result.signalCompletion = true;
    return true;
}

// PX21 V80ve (etapa 16, 1a parte): o que o CDVDFSV, o CDARB (funcao 0) e o modulo de audio do Bink respondiam, atendido no PC
// (formatos medidos na sonda V80vd, [PX21-CENSO-RPC-V80vd]). Nenhum desses modulos e carregado no IOP.
namespace px21iopV80ve {
int proximoBink = 0x7A60;
int ultimoParado = 0;
bool binkAtivo = false; // PX21 V80vg: leitor do Bink carregado (ficticio): o comando SIF cid 1 do jogo e engolido
int novoBink() { const int id = proximoBink++; if (proximoBink > 0x7AFF) proximoBink = 0x7A60; return id; }
bool ficticio(int id) { return id >= 0x7A50 && id <= 0x7AFF; }
bool servidorNoPc(uint32_t sid) {
    return px21som::somNativoLigado() && (sid == 0x01212122u || (sid >= 0x80000592u && sid <= 0x8000059Cu));
}
void escrever(uint8_t *rdram, uint32_t endereco, const void *dados, uint32_t bytes) {
    if (endereco && bytes) std::memcpy(rdram + (endereco & 0x01FFFFFFu), dados, bytes);
}
uint32_t palavra(uint8_t *rdram, const ps2x::iop::RpcRequest &q, uint32_t i) {
    uint32_t v = 0; if (q.send.address && q.send.size >= 4u * (i + 1u)) std::memcpy(&v, rdram + ((q.send.address & 0x01FFFFFFu) + 4u * i), 4); return v;
}
void pronto(const ps2x::iop::RpcRequest &q, ps2x::iop::RpcResult &r, bool nowait) {
    r.handled = true; r.resultAddress = q.receive.address; r.signalNowaitCompletion = nowait; r.signalCompletion = true;
    r.serverDispatchPolicy = ps2x::iop::ServerDispatchPolicy::Suppress;
}
bool atender(ps2x::iop::IopSubsystem &iop, uint8_t *rdram, const ps2x::iop::RpcRequest &q, ps2x::iop::RpcResult &r) {
    if (!rdram || !px21som::somNativoLigado()) return false;
    if (q.sid == 0x01212122u && q.function == 0u) { // CDARB f0 (iniciar): resposta 0, 0, 0x203, 0; modo de leitura por setor
        px21arqV80tl::modoDisco = palavra(rdram, q, 0) != 0u;
        const uint32_t resp[4] = {0u, 0u, 0x203u, 0u};
        if (q.receive.size >= 16u) escrever(rdram, q.receive.address, resp, 16u);
        pronto(q, r, true); return true;
    }
    if (q.sid == 0x01212122u && q.function != 2u) { // o jogo so usa f0 e f2 (f2 = px21ArquivosRpcV80tl)
        static unsigned n = 0; if (n++ < 8u) std::fprintf(stderr, "[PX21-IOP-V80ve] AVISO: CDARB funcao %u sem atendimento no PC (sem modulo no IOP)\n", q.function);
        pronto(q, r, true); return true;
    }
    if (q.sid == 0x80000597u) { // sceCdSearchFile: pacote de 300 bytes, nome em +0x24, destino (o proprio pacote) em +0x124
        char nome[257] = {};
        if (q.send.address && q.send.size >= 0x124u) std::memcpy(nome, rdram + ((q.send.address & 0x01FFFFFFu) + 0x24u), 256u);
        const uint32_t destino = palavra(rdram, q, 0x124u / 4u);
        uint8_t arquivo[32] = {};
        const bool achou = iop.buscarArquivoDisco(nome, arquivo);
        if (achou) escrever(rdram, destino, arquivo, 32u);
        const uint32_t res = achou ? 1u : 0u;
        if (q.receive.size >= 4u) escrever(rdram, q.receive.address, &res, 4u);
        uint32_t lsn = 0, tam = 0; std::memcpy(&lsn, arquivo, 4); std::memcpy(&tam, arquivo + 4, 4);
        std::fprintf(stderr, "[PX21-IOP-V80ve] busca de arquivo no PC: %s -> %s (lsn=0x%x tamanho=%u)\n", nome, achou ? "achou" : "NAO ACHOU", lsn, tam);
        pronto(q, r, true); return true;
    }
    if (q.sid >= 0x80000592u && q.sid <= 0x8000059Cu) { // outros servicos do CDVDFSV: o jogo nao usa (censo V80vd)
        static unsigned n = 0; if (n++ < 8u) std::fprintf(stderr, "[PX21-IOP-V80ve] AVISO: CD sid=%08x f=%u sem atendimento no PC\n", q.sid, q.function);
        const uint32_t zero[4] = {};
        escrever(rdram, q.receive.address, zero, std::min<uint32_t>(q.receive.size, 16u));
        pronto(q, r, true); return true;
    }
    if (q.sid == 0x80000006u && q.function == 7u && ficticio(int(palavra(rdram, q, 0)))) { // parar modulo do Bink: id, 1
        ultimoParado = int(palavra(rdram, q, 0));
        const uint32_t resp[2] = {uint32_t(ultimoParado), 1u};
        if (q.receive.size >= 8u) escrever(rdram, q.receive.address, resp, 8u);
        pronto(q, r, false); return true;
    }
    if (q.sid == 0x80000006u && q.function == 8u && ultimoParado) { // descarregar o modulo que acabou de parar: 0
        ultimoParado = 0; binkAtivo = false; // PX21 V80vg
        const uint32_t zero = 0u;
        if (q.receive.size >= 4u) escrever(rdram, q.receive.address, &zero, 4u);
        pronto(q, r, false); return true;
    }
    return false;
}
} // namespace px21iopV80ve

ps2x::iop::RpcResult PS2Runtime::handleIopRpc(uint8_t *rdram, R5900Context *ctx, ps2x::iop::RpcRequest request)
{
    if (ps2x::iop::RpcResult nativo{}; px21iopV80ve::atender(*m_iopSubsystem, rdram, request, nativo))
        return nativo; // PX21 V80ve
    if (ps2x::iop::RpcResult nativo{}; px21ArquivosRpcV80tl(*this, *m_iopSubsystem, rdram, request, nativo))
        return nativo; // PX21 V80tl
    if (ps2x::iop::RpcResult nativo{}; px21SomNativoRpcV80tj(*this, *m_iopSubsystem, rdram, request, nativo))
        return nativo; // PX21 V80tj
    auto scope = m_iopHost->enterCall(ctx, rdram);
    request.callToken = scope.token();
    auto result = m_iopSubsystem->handleRpc(request);
    return result;
}

void PS2Runtime::notifyIopSifTransfer(uint8_t *rdram, const ps2x::iop::SifTransfer &transfer)
{
    auto scope = m_iopHost->enterCall(nullptr, rdram);
    m_iopSubsystem->onSifTransfer(transfer);
}

// PX21 V80tk/V80ya: ciclos do EE ate o proximo ponto em que o runtime entrega os avisos de leitura pronta (o antigo lote do IOP).
uint64_t px21CiclosAteLoteIopV80tk() noexcept { return 16384u; }

void PS2Runtime::advanceIopEeCycles(uint64_t) noexcept
{
    px21arqV80tl::tique(*this, m_memory.getRDRAM()); // PX21 V80tl: avisos de leitura pronta (onde o IOP rodaria)
}

void PS2Runtime::resetIop()
{
    px21arqV80tl::pendentes.clear(); px21arqV80tl::modoDisco = false; // PX21 V80tl: o CDARB recomeca do zero
    m_iopSubsystem->reset();
}

ps2x::iop::DebugSnapshot PS2Runtime::iopDebugSnapshot() const
{
    return m_iopSubsystem->debugSnapshot();
}

uint32_t PS2Runtime::allocateIopMemory(uint32_t size, uint32_t alignment)
{
    return m_iopSubsystem ? m_iopSubsystem->allocateMemory(size, alignment) : 0u;
}

bool PS2Runtime::freeIopMemory(uint32_t address)
{
    return m_iopSubsystem && m_iopSubsystem->freeMemory(address);
}

bool PS2Runtime::readIopMemory(uint32_t address, void *destination, size_t size) const
{
    return m_iopSubsystem && m_iopSubsystem->readMemory(address, destination, size);
}

bool PS2Runtime::writeIopMemory(uint32_t address, const void *source, size_t size)
{
    return m_iopSubsystem && m_iopSubsystem->writeMemory(address, source, size);
}

bool PS2Runtime::zeroIopMemory(uint32_t address, size_t size)
{
    return m_iopSubsystem && m_iopSubsystem->zeroMemory(address, size);
}

bool PS2Runtime::isIopMemoryRange(uint32_t address, size_t size) const
{
    return m_iopSubsystem && m_iopSubsystem->isMemoryRange(address, size);
}

bool PS2Runtime::sendIopSifCommand(uint32_t commandId, const void *packet, size_t size)
{
    if (commandId == 1u && px21iopV80ve::binkAtivo) // PX21 V80vg: configuracao (tipo 5) do leitor do Bink, atendido no PC: nada a fazer
        return true;
    if (!m_iopSubsystem || !m_iopHost) return false;
    auto scope=m_iopHost->enterCall(nullptr,m_memory.getRDRAM());
    return m_iopSubsystem->sendSifCommand(commandId,packet,size);
}

bool PS2Runtime::syncCoreSubsystems()
{
    uint8_t *const rdram = m_memory.getRDRAM();
    if (!rdram)
    {
        return false;
    }

    if (m_boundRdram == rdram)
    {
        return true;
    }

    m_gs.init(&m_memory.gs()); // V80ts: sem a VRAM de 4 MB
    px21pacotes::definirRuntime(this); // PX21 V80kz: o leitor das listas ja tem o runtime na abertura (CG), antes do 1o envio de textura
    // PX21 V80uo (etapa 19, parte 6): nao ha mais pacotes do GIF: os pedidos do jogo vao direto ao renderizador (px21_aplicar_estado.h).
    // PX21 V80ol (8i, VU1 fora): os trabalhos da VU1 (GeometryProcessor + programas traduzidos da VU1) nao sao mais chamados:
    // a lista e lida pelo leitor do PC (V80nc..nv) e tudo vai direto ao renderizador. Programa desconhecido: aviso no leitor.
    // PX21 V52: thread do jogo, no envio da VIF1. Pausas D/T ligadas: processa na hora.
    m_memory.setVif1AsyncGateV52([this]() {
        R5900Context* cpuContext = m_eeScheduler ? m_eeScheduler->currentContext() : nullptr;
        if (!cpuContext) cpuContext = &m_cpuContext;
        if ((cpuContext->vu0_fbrst & ((1u << 10) | (1u << 11))) != 0u)
            return false;
        cpuContext->vu0_vpu_stat &= ~0x0600u;
        return true;
    });
    resetIop();

    m_boundRdram = rdram;
    return true;
}

bool PS2Runtime::initialize(const char *title)
{
    try
    {
        if (!m_memory.initialize())
        {
            std::cerr << "Failed to initialize PS2 memory" << std::endl;
            return false;
        }

        if (!syncCoreSubsystems())
        {
            std::cerr << "Failed to bind runtime core subsystems" << std::endl;
            return false;
        }
#if defined(PLATFORM_VITA)
        InitWindow(HOST_WINDOW_WIDTH, HOST_WINDOW_HEIGHT, title); // raylib vita does not support audio
#else
        px21apis::escolher(); // PX21 V80ui: antes da janela (ela depende da API)
        px21janela::iniciar(HOST_WINDOW_WIDTH, HOST_WINDOW_HEIGHT, title); // PX21 V80ps: raylib ou SDL2 (PX21_JANELA=sdl)
        InitAudioDevice(); // o audio do raylib (miniaudio) e independente da janela
        m_audioBackend.setAudioReady(IsAudioDeviceReady());
#endif
        if(px21janela::pronta()) { // V80ps; V80qk: sem a ponte de apresentacao do GL antigo
            // The first GS context predates the window. Rebind once, before
            // the game starts, so the worker can share its output texture.
            // PX21 V73: o registro escolhe emulado (BEN10_GS_BACKEND=opengl, como antes),
            // nativo (PX21_GS=nativo) ou cpu; ver gs_backend_registry.h.
            // PX21 V80ui: se a API falhar ao abrir, fecha a janela e tenta a proxima que funciona; sem nenhuma, avisa e sai
            for(;;){
                const auto cfg=px21gs::loadGraphicsConfig();
                if(auto chosen=px21gs::createBackend(cfg)){m_gs.setRasterBackend(std::move(chosen));break;}
                if(cfg.gs!="nativo")break;
                px21janela::fechar();
                if(!px21apis::proxima()||!px21janela::iniciar(HOST_WINDOW_WIDTH, HOST_WINDOW_HEIGHT, title)){px21apis::avisarSemApi();return false;}
            }
        }
        // V80qk: o ritmo vem da batida do VBlank do PS2 e do vsync da px21rhi (sem SetTargetFPS nem a UI de depuracao do raylib)

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << "Failed to initialize PS2 runtime: " << e.what() << std::endl;
    }
    catch (...)
    {
        std::cerr << "Failed to initialize PS2 runtime: unknown exception" << std::endl;
    }

    return false;
}

bool PS2Runtime::loadELF(const std::string &elfPath)
{
    configureIoPathsFromElf(elfPath);

    std::ifstream file(elfPath, std::ios::binary);
    if (!file)
    {
        std::cerr << "Failed to open ELF file: " << elfPath << std::endl;
        return false;
    }

    file.seekg(0, std::ios::end);
    const std::streamoff fileSize = file.tellg();
    if (fileSize < static_cast<std::streamoff>(sizeof(ElfHeader)))
    {
        std::cerr << "ELF file is too small: " << elfPath << std::endl;
        return false;
    }
    file.seekg(0, std::ios::beg);

    ElfHeader header{};
    if (!file.read(reinterpret_cast<char *>(&header), sizeof(header)))
    {
        std::cerr << "Failed to read ELF header from: " << elfPath << std::endl;
        return false;
    }

    if (header.magic != ELF_MAGIC)
    {
        std::cerr << "Invalid ELF magic number" << std::endl;
        return false;
    }

    if (header.elf_class != 1u || header.endianness != 1u)
    {
        std::cerr << "Unsupported ELF format (expected 32-bit little-endian)." << std::endl;
        return false;
    }

    if (header.machine != EM_MIPS || header.type != ET_EXEC)
    {
        std::cerr << "Not a MIPS executable ELF file" << std::endl;
        return false;
    }

    if (header.phnum != 0u && header.phentsize < sizeof(ProgramHeader))
    {
        std::cerr << "Unsupported ELF program-header entry size: " << header.phentsize << std::endl;
        return false;
    }

    const uint64_t programHeaderTableEnd =
        static_cast<uint64_t>(header.phoff) +
        static_cast<uint64_t>(header.phnum) * static_cast<uint64_t>(header.phentsize);
    if (programHeaderTableEnd > static_cast<uint64_t>(fileSize))
    {
        std::cerr << "ELF program-header table is out of range." << std::endl;
        return false;
    }

    m_cpuContext.pc = header.entry;
    m_debugPc.store(m_cpuContext.pc, std::memory_order_relaxed);

    uint32_t maxLoadedRdramEnd = kGuestHeapDefaultBase;
    uint32_t moduleBase = std::numeric_limits<uint32_t>::max();
    uint32_t moduleEnd = 0u;
    bool loadedAnySegment = false;

    for (uint16_t i = 0; i < header.phnum; i++)
    {
        const uint64_t phOffset =
            static_cast<uint64_t>(header.phoff) +
            static_cast<uint64_t>(i) * static_cast<uint64_t>(header.phentsize);
        if (phOffset + sizeof(ProgramHeader) > static_cast<uint64_t>(fileSize))
        {
            std::cerr << "ELF program header " << i << " is out of range." << std::endl;
            return false;
        }

        ProgramHeader ph{};
        file.seekg(static_cast<std::streamoff>(phOffset), std::ios::beg);
        if (!file.read(reinterpret_cast<char *>(&ph), sizeof(ph)))
        {
            std::cerr << "Failed to read ELF program header " << i << std::endl;
            return false;
        }

        if (ph.type != PT_LOAD || ph.memsz == 0u)
        {
            continue;
        }

        if (ph.filesz > ph.memsz)
        {
            std::cerr << "ELF segment " << i << " has filesz > memsz." << std::endl;
            return false;
        }

        const uint64_t segmentFileEnd = static_cast<uint64_t>(ph.offset) + static_cast<uint64_t>(ph.filesz);
        if (segmentFileEnd > static_cast<uint64_t>(fileSize))
        {
            std::cerr << "ELF segment " << i << " exceeds file bounds." << std::endl;
            return false;
        }

        const bool scratch =
            ph.vaddr >= PS2_SCRATCHPAD_BASE &&
            ph.vaddr < (PS2_SCRATCHPAD_BASE + PS2_SCRATCHPAD_SIZE);

        uint32_t physAddr = 0u;
        try
        {
            physAddr = m_memory.translateAddress(ph.vaddr);
        }
        catch (const std::exception &e)
        {
            std::cerr << "Failed to translate ELF segment " << i
                      << " virtual address 0x" << std::hex << ph.vaddr
                      << std::dec << ": " << e.what() << std::endl;
            return false;
        }
        const uint64_t regionSize = scratch ? static_cast<uint64_t>(PS2_SCRATCHPAD_SIZE)
                                            : static_cast<uint64_t>(PS2_RAM_SIZE);
        const uint64_t segmentMemEnd = static_cast<uint64_t>(physAddr) + static_cast<uint64_t>(ph.memsz);
        if (segmentMemEnd > regionSize)
        {
            std::cerr << "ELF segment " << i << " exceeds "
                      << (scratch ? "scratchpad" : "RDRAM")
                      << " bounds (vaddr=0x" << std::hex << ph.vaddr
                      << " memsz=0x" << ph.memsz << std::dec << ")." << std::endl;
            return false;
        }

        uint8_t *destBase = scratch ? m_memory.getScratchpad() : m_memory.getRDRAM();
        if (!destBase)
        {
            std::cerr << "ELF segment " << i << " has no destination memory backing." << std::endl;
            return false;
        }

        uint8_t *dest = destBase + physAddr;
        if (ph.filesz > 0u)
        {
            file.seekg(static_cast<std::streamoff>(ph.offset), std::ios::beg);
            if (!file.read(reinterpret_cast<char *>(dest), ph.filesz))
            {
                std::cerr << "Failed to read ELF segment " << i << " payload." << std::endl;
                return false;
            }
        }

        if (ph.memsz > ph.filesz)
        {
            std::memset(dest + ph.filesz, 0, ph.memsz - ph.filesz);
        }

        RUNTIME_LOG("Loading segment: 0x" << std::hex << ph.vaddr
                                          << " - 0x" << (static_cast<uint64_t>(ph.vaddr) + static_cast<uint64_t>(ph.memsz))
                                          << " (filesz: 0x" << ph.filesz
                                          << ", memsz: 0x" << ph.memsz << ")"
                                          << std::dec << std::endl);

        if (!scratch)
        {
            maxLoadedRdramEnd = std::max(maxLoadedRdramEnd, static_cast<uint32_t>(segmentMemEnd));
        }

        if (ph.flags & 0x1u) // PF_X
        {
            const uint64_t execEnd = static_cast<uint64_t>(ph.vaddr) + static_cast<uint64_t>(ph.filesz);
            if (execEnd <= std::numeric_limits<uint32_t>::max())
            {
                m_memory.registerCodeRegion(ph.vaddr, static_cast<uint32_t>(execEnd));
            }
        }

        loadedAnySegment = true;
        moduleBase = std::min(moduleBase, ph.vaddr);
        const uint64_t segmentVirtualEnd = static_cast<uint64_t>(ph.vaddr) + static_cast<uint64_t>(ph.memsz);
        const uint32_t clampedVirtualEnd =
            (segmentVirtualEnd > std::numeric_limits<uint32_t>::max())
                ? std::numeric_limits<uint32_t>::max()
                : static_cast<uint32_t>(segmentVirtualEnd);
        moduleEnd = std::max(moduleEnd, clampedVirtualEnd);
    }

    if (!loadedAnySegment)
    {
        std::cerr << "ELF contains no loadable PT_LOAD segments." << std::endl;
        return false;
    }

    if (maxLoadedRdramEnd > PS2_RAM_SIZE)
    {
        maxLoadedRdramEnd = PS2_RAM_SIZE;
    }

    const uint32_t paddedEnd = (maxLoadedRdramEnd > (PS2_RAM_SIZE - kGuestHeapSafetyPad))
                                   ? PS2_RAM_SIZE
                                   : (maxLoadedRdramEnd + kGuestHeapSafetyPad);
    const uint32_t suggestedHeapBase = alignGuestHeapValue(paddedEnd, kGuestHeapDefaultAlignment);
    {
        std::lock_guard<std::mutex> lock(m_guestHeapMutex);
        if (!m_guestHeapConfigured)
        {
            const uint32_t hardLimit = std::min(kGuestHeapHardLimit, PS2_RAM_SIZE);
            m_guestHeapSuggestedBase = std::min(suggestedHeapBase, hardLimit);
            m_guestHeapBase = m_guestHeapSuggestedBase;
            m_guestHeapEnd = m_guestHeapSuggestedBase;
            m_guestHeapLimit = hardLimit;
        }
    }
    {
        std::lock_guard<std::mutex> lock(m_asyncCallbackStackMutex);
        const uint32_t hardLimit = std::min(kGuestHeapHardLimit, PS2_RAM_SIZE);
        m_asyncCallbackStackFloor = std::min(std::max(hardLimit, suggestedHeapBase), PS2_RAM_SIZE);
        m_asyncCallbackStackTop = PS2_RAM_SIZE;
        // V80de: pilhas dos callbacks na regiao baixa (16 x 16 KiB)
            m_asyncCallbackStackFloor = px21v80de::callbackPilhasPiso();
            m_asyncCallbackStackTop = px21v80de::callbackPilhasTopo();
        
    }

    LoadedModule module;
    module.name = elfPath.substr(elfPath.find_last_of("/\\") + 1);
    module.baseAddress = (moduleBase == std::numeric_limits<uint32_t>::max()) ? 0x00100000u : moduleBase;
    module.size = (moduleEnd > module.baseAddress) ? static_cast<size_t>(moduleEnd - module.baseAddress) : 0u;
    module.active = true;

    m_loadedModules.push_back(module);

    uint32_t elfCrc32 = 0u;
    const bool elfCrc32Valid = computeFileCrc32(elfPath, elfCrc32);
    if (!elfCrc32Valid)
    {
        std::cerr << "[ps2xIOP] failed to compute ELF CRC32 for '" << elfPath << "'" << std::endl;
    }
    ps2x::iop::GameIdentity identity;
    identity.elfName = module.name;
    identity.entryPoint = m_cpuContext.pc;
    identity.crc32 = elfCrc32;
    std::string romError;
    if (!m_romDevice.configure(identity, &romError))
    {
        std::cerr << "[ROM0] failed to configure profile: " << romError << std::endl;
        return false;
    }

    m_iopSubsystem->reset();

    ps2_game_overrides::applyMatching(*this,
                                      elfPath,
                                      m_cpuContext.pc,
                                      elfCrc32,
                                      elfCrc32Valid);

    RUNTIME_LOG("ELF file loaded successfully. Entry point: 0x" << std::hex << m_cpuContext.pc << std::dec);
    return true;
}

const PS2Runtime::IoPaths &PS2Runtime::getIoPaths()
{
    return runtimeIoPaths();
}

void PS2Runtime::setIoPaths(const IoPaths &paths)
{
    IoPaths normalized = paths;
    normalized.elfPath = normalizeAbsolutePath(normalized.elfPath);
    normalized.elfDirectory = normalizeAbsolutePath(normalized.elfDirectory);
    normalized.hostRoot = normalizeAbsolutePath(normalized.hostRoot);
    normalized.cdRoot = normalizeAbsolutePath(normalized.cdRoot);
    normalized.mcRoot = normalizeAbsolutePath(normalized.mcRoot);
    normalized.cdImage = normalizeAbsolutePath(normalized.cdImage);

    if (normalized.elfDirectory.empty() && !normalized.elfPath.empty())
    {
        normalized.elfDirectory = normalized.elfPath.parent_path();
    }

    if (normalized.hostRoot.empty())
    {
        normalized.hostRoot = normalized.elfDirectory;
    }
    if (normalized.cdRoot.empty())
    {
        normalized.cdRoot = normalized.elfDirectory;
    }
    if (normalized.mcRoot.empty())
    {
        normalized.mcRoot = normalized.elfDirectory / "mc0";
    }

    runtimeIoPaths() = normalized;
}

void PS2Runtime::configureIoPathsFromElf(const std::string &elfPath)
{
    ben10_disc_mapping::clear();
    IoPaths paths = runtimeIoPaths();
    paths.elfPath = normalizeAbsolutePath(std::filesystem::path(elfPath));
    if (!paths.elfPath.empty())
    {
        paths.elfDirectory = paths.elfPath.parent_path();
    }

    if (!paths.elfDirectory.empty())
    {
        paths.hostRoot = paths.elfDirectory;
        paths.cdRoot = paths.elfDirectory;
        paths.mcRoot = px21pastas::saves().empty() ? paths.elfDirectory / "mc0" : px21pastas::saves(); // PX21 V80wg: saves/
    }

    setIoPaths(paths);
}

namespace
{
    bool generatedFunctionTableSlot(uint32_t address, uint32_t &slot)
    {
        if ((address & 3u) != 0u || g_ps2RecompiledFunctionTableSlotCount == 0u)
        {
            return false;
        }

        if (address < g_ps2RecompiledFunctionTableBase || address >= g_ps2RecompiledFunctionTableEnd)
        {
            return false;
        }

        const uint32_t offset = address - g_ps2RecompiledFunctionTableBase;
        slot = offset >> 2;
        return slot < g_ps2RecompiledFunctionTableSlotCount;
    }
}

bool PS2Runtime::replaceFunction(uint32_t address, RecompiledFunction func)
{
    uint32_t slot = 0u;
    if (!generatedFunctionTableSlot(address, slot))
    {
        return false;
    }

    g_ps2RecompiledFunctionTable[slot] = func;
    return true;
}

bool PS2Runtime::registerFunction(uint32_t address, RecompiledFunction func)
{
    return replaceFunction(address, func);
}

bool PS2Runtime::hasFunction(uint32_t address) const
{
    uint32_t slot = 0u;
    return (generatedFunctionTableSlot(address, slot) && g_ps2RecompiledFunctionTable[slot] != nullptr) ||
        px21controle::lookup(address) != nullptr || // PX21 V80xv: as duas do controle so existem nativas
        ben10_iop_heap_bridge::lookup(address,m_boundRdram) != nullptr;
}

const char *describeGuestBranchKind(PS2Runtime::GuestBranchKind kind)
{
    switch (kind)
    {
    case PS2Runtime::GuestBranchKind::DirectJump:
        return "DirectJump";
    case PS2Runtime::GuestBranchKind::DirectCall:
        return "DirectCall";
    case PS2Runtime::GuestBranchKind::IndirectJump:
        return "IndirectJump";
    case PS2Runtime::GuestBranchKind::IndirectCall:
        return "IndirectCall";
    case PS2Runtime::GuestBranchKind::Return:
        return "Return";
    default:
        return "Unknown";
    }
}

PS2Runtime::RecompiledFunction PS2Runtime::lookupFunction(uint32_t address)
{
    pushDispatchPc(address);

    // BEN10-IOP-HEAP-V7: pair the SDK free with the existing native allocator.
    if (RecompiledFunction fn=ben10_iop_heap_bridge::lookup(address,m_boundRdram)) return fn;

    if (RecompiledFunction fn=px21binknativo::lookup(address)) return fn; // PX21 V80os (etapa 7b): player de CG nativo (FFmpeg)
    if (RecompiledFunction fn=px21controle::lookup(address)) return fn; // PX21 V80wv (etapa 12): controle nativo
    if (RecompiledFunction fn=px21saves::lookup(address)) return fn; // PX21 V80ww (etapa 15): saves em arquivos do PC
    if (RecompiledFunction fn=px21opcoesjogo::lookup(address)) return fn; // PX21 V80ri (etapa 9 parte 7): opcoes do PC no menu do jogo
    uint32_t slot = 0u;
    if (generatedFunctionTableSlot(address, slot))
    {
        RecompiledFunction fn = g_ps2RecompiledFunctionTable[slot];
        if (fn != nullptr)
        {
            return fn;
        }
    }

    std::cerr << "Error: No exact recompiled function for guest PC 0x" << std::hex << address
              << " tableBase=0x" << g_ps2RecompiledFunctionTableBase
              << " tableEnd=0x" << g_ps2RecompiledFunctionTableEnd
              << " codeRegion=" << (m_memory.isCodeAddress(address) ? "yes" : "no")
              << " trace=" << formatDispatchHistory()
              << std::dec << std::endl;

    static RecompiledFunction missingFunction = [](uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t badPc = ctx->pc;
        runtime->reportMissingFunction(rdram,
                                       ctx,
                                       badPc,
                                       0u,
                                       PS2Runtime::GuestBranchKind::IndirectJump,
                                       "dispatch");
    };

    return missingFunction;
}

void PS2Runtime::setMissingFunctionPolicy(MissingFunctionPolicy policy)
{
    m_missingFunctionPolicy.store(static_cast<uint32_t>(policy), std::memory_order_release);
}

PS2Runtime::MissingFunctionPolicy PS2Runtime::missingFunctionPolicy() const
{
    return static_cast<MissingFunctionPolicy>(m_missingFunctionPolicy.load(std::memory_order_acquire));
}

void PS2Runtime::resetMissingFunctionReportOnce()
{
    m_missingFunctionReported.store(false, std::memory_order_release);
}

void PS2Runtime::reportMissingFunction(uint8_t *rdram,
                                       R5900Context *ctx,
                                       uint32_t targetPc,
                                       uint32_t sourcePc,
                                       GuestBranchKind kind,
                                       const char *debugName)
{
    const MissingFunctionPolicy policy = missingFunctionPolicy();
    const bool firstReport = !m_missingFunctionReported.exchange(true, std::memory_order_acq_rel);

    const uint32_t pc = ctx->pc;
    const uint32_t ra = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[31], 0));
    const uint32_t sp = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[29], 0));
    const uint32_t gp = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[28], 0));
    const uint32_t a0 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[4], 0));
    const uint32_t a1 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[5], 0));
    const uint32_t a2 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[6], 0));
    const uint32_t a3 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[7], 0));
    const uint32_t s0 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[16], 0));
    const uint32_t s1 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[17], 0));
    const uint32_t v0 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[2], 0));
    const uint32_t v1 = static_cast<uint32_t>(_mm_extract_epi32(ctx->r[3], 0));

    auto readGuestU32At = [rdram](uint32_t addr, uint32_t &out) -> bool
    {
        // TODO this !rdram exist only because of test fix those test later
        if (!rdram || addr > PS2_RAM_SIZE - sizeof(uint32_t))
        {
            out = 0u;
            return false;
        }

        std::memcpy(&out, rdram + addr, sizeof(uint32_t));
        return true;
    };

    auto readGuestU32Offset = [&readGuestU32At](uint32_t base, uint32_t offset, uint32_t &out) -> bool
    {
        if (base > PS2_RAM_SIZE - sizeof(uint32_t) || offset > PS2_RAM_SIZE - sizeof(uint32_t) - base)
        {
            out = 0u;
            return false;
        }

        return readGuestU32At(base + offset, out);
    };

    uint32_t a0Word0 = 0u;
    uint32_t a0Word4 = 0u;
    uint32_t a0Word8 = 0u;
    uint32_t a0WordC = 0u;
    const bool a0Readable =
        readGuestU32Offset(a0, 0x00u, a0Word0) &&
        readGuestU32Offset(a0, 0x04u, a0Word4) &&
        readGuestU32Offset(a0, 0x08u, a0Word8) &&
        readGuestU32Offset(a0, 0x0cu, a0WordC);

    uint32_t s0Word0 = 0u;
    uint32_t s0Word4 = 0u;
    uint32_t s0Word8 = 0u;
    uint32_t s0WordC = 0u;
    const bool s0Readable =
        readGuestU32Offset(s0, 0x00u, s0Word0) &&
        readGuestU32Offset(s0, 0x04u, s0Word4) &&
        readGuestU32Offset(s0, 0x08u, s0Word8) &&
        readGuestU32Offset(s0, 0x0cu, s0WordC);

    uint32_t recordWord0 = 0u;
    uint32_t recordWord4 = 0u;
    uint32_t recordWord8 = 0u;
    uint32_t recordWordC = 0u;
    const bool recordReadable =
        s0Readable && s0Word4 != 0u &&
        readGuestU32Offset(s0Word4, 0x00u, recordWord0) &&
        readGuestU32Offset(s0Word4, 0x04u, recordWord4) &&
        readGuestU32Offset(s0Word4, 0x08u, recordWord8) &&
        readGuestU32Offset(s0Word4, 0x0cu, recordWordC);

    uint32_t vtableSlot0 = 0u;
    uint32_t vtableSlot4 = 0u;
    uint32_t vtableSlot8 = 0u;
    uint32_t vtableSlotC = 0u;
    const bool vtableReadable =
        a0Readable && a0Word0 != 0u &&
        readGuestU32Offset(a0Word0, 0x00u, vtableSlot0) &&
        readGuestU32Offset(a0Word0, 0x04u, vtableSlot4) &&
        readGuestU32Offset(a0Word0, 0x08u, vtableSlot8) &&
        readGuestU32Offset(a0Word0, 0x0cu, vtableSlotC);

    if (firstReport)
    {
        std::ostringstream oss;
        oss << "[guest-branch:missing-target] kind=" << describeGuestBranchKind(kind)
            << " op=" << (debugName ? debugName : "<unknown>")
            << " source=0x" << std::hex << sourcePc
            << " target=0x" << targetPc
            << " pc=0x" << pc
            << " ra=0x" << ra
            << " sp=0x" << sp
            << " gp=0x" << gp
            << " a0=0x" << a0
            << " a1=0x" << a1
            << " a2=0x" << a2
            << " a3=0x" << a3
            << " s0=0x" << s0
            << " s1=0x" << s1
            << " v0=0x" << v0
            << " v1=0x" << v1
            << " a0Readable=" << (a0Readable ? "yes" : "no")
            << " a0[0]=0x" << a0Word0
            << " a0[4]=0x" << a0Word4
            << " a0[8]=0x" << a0Word8
            << " a0[c]=0x" << a0WordC
            << " s0Readable=" << (s0Readable ? "yes" : "no")
            << " s0[0]=0x" << s0Word0
            << " s0[4]=0x" << s0Word4
            << " s0[8]=0x" << s0Word8
            << " s0[c]=0x" << s0WordC
            << " recordReadable=" << (recordReadable ? "yes" : "no")
            << " record[0]=0x" << recordWord0
            << " record[4]=0x" << recordWord4
            << " record[8]=0x" << recordWord8
            << " record[c]=0x" << recordWordC
            << " vtableReadable=" << (vtableReadable ? "yes" : "no")
            << " vtbl[0]=0x" << vtableSlot0
            << " vtbl[4]=0x" << vtableSlot4
            << " vtbl[8]=0x" << vtableSlot8
            << " vtbl[c]=0x" << vtableSlotC
            << " codeRegion=" << (m_memory.isCodeAddress(targetPc) ? "yes" : "no")
            << " policy=" << static_cast<uint32_t>(policy)
            << " trace=" << formatDispatchHistory()
            << std::dec;

        static std::mutex s_missingFunctionLogMutex;
        {
            std::lock_guard<std::mutex> lock(s_missingFunctionLogMutex);
            std::cerr << oss.str() << std::endl;
        }
    }

    if (firstReport && policy == MissingFunctionPolicy::BreakOnce)
    {
#if defined(_MSC_VER)
        __debugbreak();
#endif // TODO others breakpoints
    }

    if (ctx)
    {
        ctx->pc = targetPc;
    }

    if (policy == MissingFunctionPolicy::Stop)
    {
        requestStop();
    }
}

uint64_t px21PausasV80gm() noexcept; // V80gm (EeScheduler.cpp): numero de pausas do agendador ate agora

// PX21 V80vp (etapa 17, item 17): com as fibras nenhuma funcao e retomada pelo retorno de uma chamada; se acontecer e erro.
[[noreturn]] void px21RetomadaPerdidaV80vp(uint32_t pc, uint32_t entrada)
{
    std::fprintf(stderr, "[PX21-RETOMADA-V80vp] retomada perdida pc=0x%08X na funcao 0x%08X (fibras=%d)\n", pc, entrada,
                 px21FibrasLigadasV80vi() ? 1 : 0);
    std::fflush(stderr);
    std::abort();
}

// PX21 V80vl (etapa 17, item 14): partes fora de linha da chamada direta (px21_chamada.h).
bool PS2Runtime::px21PontoSeguroChamadaV80vl()
{
    return m_eeScheduler && px21pausa::segurada() == 0 && m_eeScheduler->checkpointDue(EeScheduler::kGuestDispatchCycles);
}

bool PS2Runtime::px21DepoisDaChamadaV80vl(uint8_t *rdram, R5900Context *ctx, uint32_t alvo, uint32_t retorno)
{
    if (isStopRequested() || ctx->pc == 0u)
        return false;
    if (ctx->pc == alvo) // nativo que nao grava o pc: voltou (com fibras nenhuma pausa desmancha a chamada)
    {
        ctx->pc = retorno;
        return true;
    }
    while (ctx->pc != retorno) // salto de cauda: segue aqui (como a V80vk)
    {
        const uint32_t pc = ctx->pc;
        if (pc == 0u || isStopRequested() || !hasFunction(pc))
            return false;
        if (px21PontoSeguroChamadaV80vl())
            return false;
        lookupFunction(pc)(rdram, ctx, this);
        if (isStopRequested() || ctx->pc == 0u || ctx->pc == pc)
            return ctx->pc == retorno;
    }
    return true;
}

bool PS2Runtime::dispatchGuestBranch(uint8_t *rdram,
                                     R5900Context *ctx,
                                     uint32_t targetPc,
                                     uint32_t sourcePc,
                                     uint32_t fallthroughPc,
                                     GuestBranchKind kind,
                                     const char *debugName)
{

    ctx->pc = targetPc;
    const bool isCall = (kind == GuestBranchKind::DirectCall || kind == GuestBranchKind::IndirectCall);

    // BEN10-ASS-DISPATCH-V1

    // Every inter-function transfer is also a deterministic EE safe point.
    // Backward edges inside generated functions use eeCheckpointDue(), while
    // this charge bounds straight-line call chains that have no local loop.
    if (m_eeScheduler && px21pausa::segurada() == 0 /* PX21 V80uh */ && m_eeScheduler->checkpointDue(EeScheduler::kGuestDispatchCycles))
    {
        return false;
    }

    if (!isCall)
    {
        if (!hasFunction(targetPc))
        {
            reportMissingFunction(rdram, ctx, targetPc, sourcePc, kind, debugName);
        }

        ctx->pc = targetPc;
        return false;
    }

    if (!hasFunction(targetPc))
    {
        reportMissingFunction(rdram, ctx, targetPc, sourcePc, kind, debugName);

        const MissingFunctionPolicy policy = missingFunctionPolicy();

        if (policy == MissingFunctionPolicy::SkipCallDebug && isCall)
        {
            ctx->pc = fallthroughPc;
            return true;
        }

        if (policy == MissingFunctionPolicy::ContinueToTarget)
        {
            ctx->pc = targetPc;
            // if you need the app to keep open to open debug pannel change this to false
            return false;
        }

        return false;
    }

    RecompiledFunction targetFn = lookupFunction(targetPc);
    const uint32_t entryPc = ctx->pc;
    const uint64_t pausasAntes = px21PausasV80gm(); // V80gm

    {

        px21CostsV9::PcScope callCost(targetPc);
        targetFn(rdram, ctx, this);
    }

    if (isStopRequested() || ctx->pc == 0u)
    {
        return false;
    }

    // V80gm: CORRECAO da trava ao sair da galeria dos extras (CONTINUIDADE 64.238).
    // Antes: "pc == entrada" era tratado sempre como "a funcao chamada voltou sem mexer no pc" (funcoes nativas que nao
    // gravam o pc) e o chamador seguia em frente. Mas o pc tambem fica igual a entrada quando, la dentro, a MESMA funcao
    // e chamada de novo (recursao) e essa chamada interna e pausada antes de comecar (dispatchGuestBranch grava
    // pc = destino e devolve false). Caso real: a sub_001D6290 chama o Liberar (0x208ed8) pelo metodo virtual, e o
    // destrutor, mais fundo, chama o Liberar de novo (pela sub_00209170). Com a pausa nessa 2a chamada, a 1a achava que
    // tinha acabado e a sub_001D6290 continuava o laco com os registradores la de dentro (sp/ra/a0 da sub_00209170):
    // lista com no 0 e laco eterno; a borda branca do Fantasmatico tambem pode vir disso.
    // Agora: so trata como "voltou" se NENHUMA pausa aconteceu durante a chamada. Se houve pausa, o pc e um ponto de
    // retomada de verdade e a pilha de chamadas sobe ate o agendador, que retoma ali (como em qualquer outra pausa).
    if (ctx->pc == entryPc && (px21FibrasLigadasV80vi() /* V80vi: pausa na fibra nao desmancha */ || px21PausasV80gm() == pausasAntes))
    {
        ctx->pc = fallthroughPc;
    }

    // PX21 V80vk (etapa 17): a funcao chamada terminou com um salto de cauda (j/jr para outra funcao): o pc aponta o destino, nao o
    // retorno. Antes a cadeia inteira voltava ao agendador (troca de fibra), que chamava o destino. Com fibras segue aqui mesmo, em laco,
    // ate a chamada voltar ao retorno. Pausas no meio sao trocas de fibra (nao desmancham). Qualquer caso fora do comum (pc 0, sem
    // funcao, parada, ponto seguro que pede o agendador fora da fibra, nativo que nao mexe no pc) volta ao caminho de antes.
    if (isCall && ctx->pc != fallthroughPc && px21FibrasLigadasV80vi())
    {
        static uint64_t seguidos = 0;
        while (ctx->pc != fallthroughPc)
        {
            const uint32_t pc = ctx->pc;
            if (pc == 0u || isStopRequested() || !hasFunction(pc))
                return false;
            if (m_eeScheduler && px21pausa::segurada() == 0 && m_eeScheduler->checkpointDue(EeScheduler::kGuestDispatchCycles))
                return false;
            RecompiledFunction fn = lookupFunction(pc);
            ++seguidos;
            fn(rdram, ctx, this);
            if (isStopRequested() || ctx->pc == 0u || ctx->pc == pc)
                return ctx->pc == fallthroughPc;
        }
        (void)seguidos;
        return true;
    }

    return ctx->pc == fallthroughPc;
}

void PS2Runtime::SignalException(R5900Context *ctx, PS2Exception exception)
{
    if (exception == EXCEPTION_INTEGER_OVERFLOW)
    {
        HandleIntegerOverflow(ctx);
        return;
    }

    raiseCop0Exception(ctx, static_cast<uint32_t>(exception),
                       exception == EXCEPTION_TLB_REFILL);
}

void PS2Runtime::executeVU0Microprogram(uint8_t *rdram, R5900Context *ctx, uint32_t address)
{
    (void)rdram;

    uint8_t *const vu0Data = m_memory.getVU0Data();
    const uint32_t startPC = address & ~0x7u;

    if (!vu0Data)
    {
        seedVu0IdleSuccess(ctx);
        return;
    }

    px21CostsV9::Timer nativeCost(px21CostsV9::Vu0);
    // PX21 V66: folhas de skinning direto (fora do diagnostico V64: contadas so
    // em [PX21-CPU-SKINNING-V37]).
    if (px21SkinningDirectV66(ctx, vu0Data, startPC))
        return;
    // PX21 V80oy (etapas 8/17, limpeza): o interpretador da VU0 (VU1Interpreter como m_vu0) saiu. O EE so faz VCALLMS em 3
    // funcoes (0x15f198 -> folhas 0x0/0x38/0x140; 0x121388 e 0x121830 -> imagem 5 pela V65) e ~40 testes de 27-28/11 (inclusive
    // os de 40 min) deram genericas=0, recusadas=0, acimaDoOrcamento=0. Chamada sem caminho direto = aviso e codigo guardado.
    px21Vu0SemCaminhoV80oy(ctx, startPC);
}

// VCALLMS que nenhum caminho direto atende (nunca visto): so avisa. PX21 V80un: nao ha mais programa na VU0 para guardar.
void PS2Runtime::px21Vu0SemCaminhoV80oy(R5900Context *ctx, uint32_t entry)
{
    
    seedVu0IdleSuccess(ctx);
}

void PS2Runtime::vu0StartMicroProgram(uint8_t *rdram, R5900Context *ctx, uint32_t address)
{
    // VCALLMS and VCALLMSR both route here.
    executeVU0Microprogram(rdram, ctx, address);
}

void PS2Runtime::handleSyscall(uint8_t *rdram, R5900Context *ctx)
{
    handleSyscall(rdram, ctx, 0);
}

void PS2Runtime::handleSyscall(uint8_t *rdram, R5900Context *ctx, uint32_t encodedSyscallId)
{
    if (ctx->in_delay_slot)
    {
        throw std::runtime_error("Attempted to execute a syscall inside a branch delay slot! "
                                 "This breaks the atomic basic block model and is structurally unsupported by the emulator.");
    }

    const uint32_t syscallId = (encodedSyscallId != 0u)
                                   ? encodedSyscallId
                                   : getRegU32(ctx, 3); // $v1 / $3 is the EE kernel syscall number

    if (ps2_syscalls::dispatchNumericSyscall(syscallId, rdram, ctx, this))
    {
        return;
    }

    // God help you
    ps2_syscalls::TODO(rdram, ctx, this, encodedSyscallId);
}

void PS2Runtime::handleBreak(uint8_t *rdram, R5900Context *ctx)
{
    raiseCop0Exception(ctx, EXCEPTION_BREAKPOINT);
}

void PS2Runtime::drainCompletedDmacHandlers(uint8_t *rdram)
{
    for (uint32_t cause : m_memory.consumeCompletedDmacCauses())
    {
        ps2_syscalls::dispatchDmacHandlersForCause(rdram, this, cause);
    }
}

void PS2Runtime::handleTrap(uint8_t *rdram, R5900Context *ctx)
{
    raiseCop0Exception(ctx, EXCEPTION_TRAP);
}

void PS2Runtime::handleTLBR(uint8_t *rdram, R5900Context *ctx)
{
    uint32_t vpn = 0;
    uint32_t pfn = 0;
    uint32_t mask = 0;
    bool valid = false;

    const uint32_t index = ctx->cop0_index & 0x3Fu;
    if (!m_memory.tlbRead(index, vpn, pfn, mask, valid))
    {
        raiseCop0Exception(ctx, EXCEPTION_RESERVED_INSTRUCTION);
        return;
    }

    // Preserve low ASID bits in EntryHi.
    ctx->cop0_entryhi = (ctx->cop0_entryhi & 0x00000FFFu) | (vpn & 0xFFFFF000u);
    ctx->cop0_entrylo0 = (ctx->cop0_entrylo0 & ~0x03FFFFC2u) |
                         ((pfn & 0x000FFFFFu) << 6) |
                         (valid ? 0x2u : 0u);
    ctx->cop0_pagemask = mask & 0x01FFE000u;
}

void PS2Runtime::handleTLBWI(uint8_t *rdram, R5900Context *ctx)
{
    const uint32_t index = ctx->cop0_index & 0x3Fu;
    const uint32_t vpn = ctx->cop0_entryhi & 0xFFFFF000u;
    const uint32_t pfn = (ctx->cop0_entrylo0 >> 6) & 0x000FFFFFu;
    const uint32_t mask = ctx->cop0_pagemask & 0x01FFE000u;
    const bool valid = (ctx->cop0_entrylo0 & 0x2u) != 0u;

    if (!m_memory.tlbWrite(index, vpn, pfn, mask, valid))
    {
        raiseCop0Exception(ctx, EXCEPTION_RESERVED_INSTRUCTION);
    }
}

void PS2Runtime::handleTLBWR(uint8_t *rdram, R5900Context *ctx)
{
    const uint32_t entryCount = static_cast<uint32_t>(m_memory.tlbEntryCount());
    if (entryCount == 0)
    {
        raiseCop0Exception(ctx, EXCEPTION_RESERVED_INSTRUCTION);
        return;
    }

    const uint32_t wired = std::min(ctx->cop0_wired, entryCount - 1);
    uint32_t random = ctx->cop0_random % entryCount;
    if (random < wired)
    {
        random = wired;
    }

    const uint32_t vpn = ctx->cop0_entryhi & 0xFFFFF000u;
    const uint32_t pfn = (ctx->cop0_entrylo0 >> 6) & 0x000FFFFFu;
    const uint32_t mask = ctx->cop0_pagemask & 0x01FFE000u;
    const bool valid = (ctx->cop0_entrylo0 & 0x2u) != 0u;

    if (!m_memory.tlbWrite(random, vpn, pfn, mask, valid))
    {
        raiseCop0Exception(ctx, EXCEPTION_RESERVED_INSTRUCTION);
        return;
    }

    // Keep COP0 bookkeeping in sync with the selected slot.
    ctx->cop0_index = (ctx->cop0_index & ~0x3Fu) | (random & 0x3Fu);
    ctx->cop0_random = (random <= wired) ? (entryCount - 1) : (random - 1);
}

void PS2Runtime::handleTLBP(uint8_t *rdram, R5900Context *ctx)
{
    const int32_t index = m_memory.tlbProbe(ctx->cop0_entryhi & 0xFFFFF000u);
    if (index >= 0)
    {
        ctx->cop0_index = (ctx->cop0_index & ~0x8000003Fu) |
                          (static_cast<uint32_t>(index) & 0x3Fu);
    }
    else
    {
        // MIPS sets probe failure bit (P) in Index[31].
        ctx->cop0_index |= 0x80000000u;
    }
}

void PS2Runtime::clearLLBit(R5900Context *ctx)
{
    // LL/SC reservation is tracked separately from COP0 Status.
    ctx->llbit = 0;
    ctx->lladdr = 0;
}

uint32_t PS2Runtime::alignGuestHeapValue(uint32_t value, uint32_t alignment)
{
    if (alignment == 0)
    {
        return value;
    }

    const uint32_t mask = alignment - 1u;
    if (value > (std::numeric_limits<uint32_t>::max() - mask))
    {
        return std::numeric_limits<uint32_t>::max();
    }
    return (value + mask) & ~mask;
}

bool PS2Runtime::isGuestHeapAlignmentValid(uint32_t alignment)
{
    return alignment != 0u && (alignment & (alignment - 1u)) == 0u;
}

uint32_t PS2Runtime::normalizeGuestHeapAlignment(uint32_t alignment)
{
    if (!isGuestHeapAlignmentValid(alignment))
    {
        return kGuestHeapDefaultAlignment;
    }
    return std::max(alignment, kGuestHeapDefaultAlignment);
}

uint32_t PS2Runtime::clampGuestHeapBase(uint32_t guestBase) const
{
    uint32_t normalized = guestBase;
    if (normalized >= PS2_RAM_SIZE)
    {
        normalized &= PS2_RAM_MASK;
    }
    const uint32_t hardLimit = std::min(kGuestHeapHardLimit, PS2_RAM_SIZE);
    return std::min(normalized, hardLimit);
}

uint32_t PS2Runtime::clampGuestHeapLimit(uint32_t guestLimit) const
{
    const uint32_t hardLimit = std::min(kGuestHeapHardLimit, PS2_RAM_SIZE);
    if (guestLimit == 0u || guestLimit > hardLimit)
    {
        return hardLimit;
    }
    return guestLimit;
}

void PS2Runtime::resetGuestHeapLocked(uint32_t guestBase, uint32_t guestLimit)
{
    uint32_t base = alignGuestHeapValue(clampGuestHeapBase(guestBase), kGuestHeapDefaultAlignment);
    uint32_t limit = clampGuestHeapLimit(guestLimit);
    if (base == 0u)
    {
        const uint32_t fallbackBase = (m_guestHeapSuggestedBase != 0u) ? m_guestHeapSuggestedBase : kGuestHeapDefaultBase;
        base = alignGuestHeapValue(clampGuestHeapBase(fallbackBase), kGuestHeapDefaultAlignment);
    }

    if (limit <= base)
    {
        base = alignGuestHeapValue(clampGuestHeapBase(m_guestHeapSuggestedBase), kGuestHeapDefaultAlignment);
        limit = clampGuestHeapLimit(0u);
    }

    if (limit <= base)
    {
        base = 0u;
        limit = 0u;
    }

    m_guestHeapBlocks.clear();
    if (limit > base)
    {
        m_guestHeapBlocks.push_back({base, limit - base, true});
    }

    m_guestHeapBase = base;
    m_guestHeapEnd = base;
    m_guestHeapLimit = limit;
    m_guestHeapConfigured = true;
}

void PS2Runtime::ensureGuestHeapInitializedLocked()
{
    if (m_guestHeapConfigured)
    {
        return;
    }

    const uint32_t suggested = (m_guestHeapSuggestedBase == 0u) ? kGuestHeapDefaultBase : m_guestHeapSuggestedBase;
    resetGuestHeapLocked(suggested, clampGuestHeapLimit(0u));
}

int32_t PS2Runtime::findGuestHeapBlockIndexLocked(uint32_t guestAddr) const
{
    const uint32_t normalizedAddr = guestAddr & PS2_RAM_MASK;
    for (size_t i = 0; i < m_guestHeapBlocks.size(); ++i)
    {
        const GuestHeapBlock &block = m_guestHeapBlocks[i];
        if (!block.free && block.addr == normalizedAddr)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

uint32_t PS2Runtime::allocateGuestBlockLocked(uint32_t size, uint32_t alignment)
{
    if (size == 0u)
    {
        return 0u;
    }

    const uint32_t normalizedAlignment = normalizeGuestHeapAlignment(alignment);
    if (size > (std::numeric_limits<uint32_t>::max() - (kGuestHeapDefaultAlignment - 1u)))
    {
        return 0u;
    }

    const uint32_t allocSize = alignGuestHeapValue(size, kGuestHeapDefaultAlignment);
    if (allocSize == 0u)
    {
        return 0u;
    }

    for (size_t i = 0; i < m_guestHeapBlocks.size(); ++i)
    {
        const GuestHeapBlock block = m_guestHeapBlocks[i];
        if (!block.free)
        {
            continue;
        }

        const uint64_t blockStart = block.addr;
        const uint64_t blockEnd = blockStart + static_cast<uint64_t>(block.size);
        const uint32_t alignedAddr = alignGuestHeapValue(block.addr, normalizedAlignment);
        if (alignedAddr < block.addr)
        {
            continue;
        }

        const uint64_t alignedStart = alignedAddr;
        if (alignedStart > blockEnd)
        {
            continue;
        }

        const uint64_t allocEnd = alignedStart + static_cast<uint64_t>(allocSize);
        if (allocEnd > blockEnd)
        {
            continue;
        }

        const uint32_t prefixSize = static_cast<uint32_t>(alignedStart - blockStart);
        const uint32_t suffixSize = static_cast<uint32_t>(blockEnd - allocEnd);

        std::vector<GuestHeapBlock> replacement;
        replacement.reserve(3);
        if (prefixSize > 0u)
        {
            replacement.push_back({block.addr, prefixSize, true});
        }
        replacement.push_back({alignedAddr, allocSize, false});
        if (suffixSize > 0u)
        {
            replacement.push_back({static_cast<uint32_t>(allocEnd), suffixSize, true});
        }

        m_guestHeapBlocks.erase(m_guestHeapBlocks.begin() + static_cast<std::ptrdiff_t>(i));
        m_guestHeapBlocks.insert(m_guestHeapBlocks.begin() + static_cast<std::ptrdiff_t>(i),
                                 replacement.begin(),
                                 replacement.end());

        m_guestHeapEnd = std::max(m_guestHeapEnd, static_cast<uint32_t>(allocEnd));
        return alignedAddr;
    }

    return 0u;
}

void PS2Runtime::coalesceGuestHeapLocked()
{
    if (m_guestHeapBlocks.empty())
    {
        return;
    }

    size_t i = 1;
    while (i < m_guestHeapBlocks.size())
    {
        GuestHeapBlock &prev = m_guestHeapBlocks[i - 1];
        GuestHeapBlock &curr = m_guestHeapBlocks[i];
        const uint64_t prevEnd = static_cast<uint64_t>(prev.addr) + static_cast<uint64_t>(prev.size);
        if (prev.free && curr.free && prevEnd == curr.addr)
        {
            prev.size += curr.size;
            m_guestHeapBlocks.erase(m_guestHeapBlocks.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

void PS2Runtime::freeGuestBlockLocked(uint32_t guestAddr)
{
    const int32_t index = findGuestHeapBlockIndexLocked(guestAddr);
    if (index < 0)
    {
        return;
    }

    m_guestHeapBlocks[static_cast<size_t>(index)].free = true;
    coalesceGuestHeapLocked();
}

void PS2Runtime::configureGuestHeap(uint32_t guestBase, uint32_t guestLimit)
{
    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    uint32_t normalizedBase = alignGuestHeapValue(clampGuestHeapBase(guestBase), kGuestHeapDefaultAlignment);
    if (normalizedBase == 0u)
    {
        normalizedBase = (m_guestHeapSuggestedBase != 0u) ? m_guestHeapSuggestedBase : kGuestHeapDefaultBase;
    }
    m_guestHeapSuggestedBase = normalizedBase;
    resetGuestHeapLocked(normalizedBase, guestLimit);
}

uint32_t PS2Runtime::guestMalloc(uint32_t size, uint32_t alignment)
{
    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    ensureGuestHeapInitializedLocked();
    return allocateGuestBlockLocked(size, alignment);
}

uint32_t PS2Runtime::guestCalloc(uint32_t count, uint32_t size, uint32_t alignment)
{
    if (count == 0u || size == 0u)
    {
        return 0u;
    }
    if (count > (std::numeric_limits<uint32_t>::max() / size))
    {
        return 0u;
    }

    const uint32_t totalSize = count * size;
    const uint32_t guestAddr = guestMalloc(totalSize, alignment);
    if (guestAddr != 0u)
    {
        uint8_t *rdram = m_memory.getRDRAM();
        if (rdram)
        {
            uint32_t physAddr = guestAddr & PS2_RAM_MASK;
            if (physAddr + totalSize <= PS2_RAM_SIZE)
                std::memset(rdram + physAddr, 0, totalSize);
        }
    }

    return guestAddr;
}

uint32_t PS2Runtime::guestRealloc(uint32_t guestAddr, uint32_t newSize, uint32_t alignment)
{
    if (guestAddr == 0u)
    {
        return guestMalloc(newSize, alignment);
    }
    if (newSize == 0u)
    {
        guestFree(guestAddr);
        return 0u;
    }

    if (newSize > (std::numeric_limits<uint32_t>::max() - (kGuestHeapDefaultAlignment - 1u)))
    {
        return 0u;
    }

    const uint32_t normalizedAlignment = normalizeGuestHeapAlignment(alignment);
    const uint32_t requestedSize = alignGuestHeapValue(newSize, kGuestHeapDefaultAlignment);

    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    ensureGuestHeapInitializedLocked();

    const int32_t index = findGuestHeapBlockIndexLocked(guestAddr);
    if (index < 0)
    {
        return 0u;
    }

    const size_t blockIndex = static_cast<size_t>(index);
    const uint32_t oldAddr = m_guestHeapBlocks[blockIndex].addr;
    const uint32_t oldSize = m_guestHeapBlocks[blockIndex].size;

    if (requestedSize <= oldSize)
    {
        if (requestedSize < oldSize)
        {
            const uint32_t tailAddr = oldAddr + requestedSize;
            const uint32_t tailSize = oldSize - requestedSize;
            m_guestHeapBlocks[blockIndex].size = requestedSize;
            m_guestHeapBlocks.insert(m_guestHeapBlocks.begin() + static_cast<std::ptrdiff_t>(blockIndex + 1u),
                                     GuestHeapBlock{tailAddr, tailSize, true});
            coalesceGuestHeapLocked();
        }
        return oldAddr;
    }

    if (blockIndex + 1u < m_guestHeapBlocks.size())
    {
        GuestHeapBlock &next = m_guestHeapBlocks[blockIndex + 1u];
        const uint64_t blockEnd = static_cast<uint64_t>(m_guestHeapBlocks[blockIndex].addr) +
                                  static_cast<uint64_t>(m_guestHeapBlocks[blockIndex].size);
        if (next.free && blockEnd == next.addr)
        {
            const uint64_t combined = static_cast<uint64_t>(m_guestHeapBlocks[blockIndex].size) +
                                      static_cast<uint64_t>(next.size);
            if (combined >= requestedSize)
            {
                const uint32_t extraNeeded = requestedSize - m_guestHeapBlocks[blockIndex].size;
                m_guestHeapBlocks[blockIndex].size = requestedSize;
                if (next.size == extraNeeded)
                {
                    m_guestHeapBlocks.erase(m_guestHeapBlocks.begin() + static_cast<std::ptrdiff_t>(blockIndex + 1u));
                }
                else
                {
                    next.addr += extraNeeded;
                    next.size -= extraNeeded;
                }
                m_guestHeapEnd = std::max(m_guestHeapEnd, oldAddr + requestedSize);
                return oldAddr;
            }
        }
    }

    const uint32_t newAddr = allocateGuestBlockLocked(newSize, normalizedAlignment);
    if (newAddr == 0u)
    {
        return 0u;
    }

    uint8_t *rdram = m_memory.getRDRAM();
    if (rdram)
    {
        const uint32_t copyBytes = std::min(oldSize, newSize);
        uint32_t dstPhys = newAddr & PS2_RAM_MASK;
        uint32_t srcPhys = oldAddr & PS2_RAM_MASK;
        if (dstPhys + copyBytes <= PS2_RAM_SIZE && srcPhys + copyBytes <= PS2_RAM_SIZE)
            {  std::memmove(rdram + dstPhys, rdram + srcPhys, copyBytes); }
    }

    freeGuestBlockLocked(oldAddr);
    return newAddr;
}

void PS2Runtime::guestFree(uint32_t guestAddr)
{
    if (guestAddr == 0u)
    {
        return;
    }

    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    ensureGuestHeapInitializedLocked();
    freeGuestBlockLocked(guestAddr);
}

uint32_t PS2Runtime::guestHeapBase() const
{
    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    return m_guestHeapConfigured ? m_guestHeapBase : m_guestHeapSuggestedBase;
}

uint32_t PS2Runtime::guestHeapEnd() const
{
    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    return m_guestHeapConfigured ? m_guestHeapEnd : m_guestHeapSuggestedBase;
}

uint32_t PS2Runtime::guestHeapLimit() const
{
    std::lock_guard<std::mutex> lock(m_guestHeapMutex);
    return m_guestHeapConfigured ? m_guestHeapLimit : m_guestHeapSuggestedBase;
}

uint32_t PS2Runtime::reserveAsyncCallbackStack(uint32_t size, uint32_t alignment)
{
    if (size == 0u)
    {
        return 0u;
    }

    const uint32_t normalizedAlignment = normalizeGuestHeapAlignment(alignment);
    const uint32_t allocSize = alignGuestHeapValue(size, kGuestHeapDefaultAlignment);
    if (allocSize == 0u)
    {
        return 0u;
    }

    std::lock_guard<std::mutex> lock(m_asyncCallbackStackMutex);
    uint32_t top = m_asyncCallbackStackTop;
    if (top > PS2_RAM_SIZE)
    {
        top = PS2_RAM_SIZE;
    }
    top &= ~(kGuestHeapDefaultAlignment - 1u);

    if (top <= allocSize)
    {
        return 0u;
    }

    uint32_t base = top - allocSize;
    base &= ~(normalizedAlignment - 1u);
    if (base < m_asyncCallbackStackFloor || base >= top)
    {
        return 0u;
    }

    m_asyncCallbackStackTop = base;
    return top - 0x10u;
}

uint8_t PS2Runtime::Load8(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    try
    {
        return m_memory.read8(vaddr);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_LOAD);
        return 0;
    }
}

uint16_t PS2Runtime::Load16(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    try
    {
        return m_memory.read16(vaddr);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_LOAD);
        return 0;
    }
}

uint32_t PS2Runtime::Load32(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    try
    {
        return m_memory.read32(vaddr);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_LOAD);
        return 0;
    }
}

uint64_t PS2Runtime::Load64(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    try
    {
        return m_memory.read64(vaddr);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_LOAD);
        return 0;
    }
}

__m128i PS2Runtime::Load128(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    try
    {
        return m_memory.read128(vaddr);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_LOAD);
        return _mm_setzero_si128();
    }
}

void PS2Runtime::Store8(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint8_t value)
{

    try
    {
        m_memory.write8(vaddr, value);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_STORE);
    }
}

void PS2Runtime::Store16(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint16_t value)
{

    try
    {
        m_memory.write16(vaddr, value);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_STORE);
    }
}

void PS2Runtime::Store32(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint32_t value)
{

    // BEN10-GIF-SUBMIT-PC-V1

    // BEN10-GIF-MMIO-ORIGIN


    try
    {
        m_memory.write32(vaddr, value);
        drainCompletedDmacHandlers(rdram);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_STORE);
    }
}

void PS2Runtime::Store64(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint64_t value)
{

    try
    {
        m_memory.write64(vaddr, value);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_STORE);
    }
}

void PS2Runtime::Store128(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, __m128i value)
{

    try
    {
        m_memory.write128(vaddr, value);
    }
    catch (const std::exception &)
    {
        SignalException(ctx, EXCEPTION_ADDRESS_ERROR_STORE);
    }
}

// PX21 V80oo (8j): registros do libgraph (kernel) -> pacote A+D ao leitor do PC (antes iam ao GS::writeRegister)
void px21RegistrosAdV80oo(PS2Runtime *rt, const uint8_t *regs, const uint64_t *vals, size_t n)
{
    if (rt) rt->memory().px21DrainV52(Px21Vif1AsyncV52::ReasonLibgraph); // a lista da VIF1 em andamento termina antes
    px21aplicar::registros(regs, vals, n);
}

void PS2Runtime::requestStop()
{
    m_stopRequested.store(true, std::memory_order_relaxed);
    if (m_eeScheduler)
    {
        m_eeScheduler->requestStop();
    }
}

bool PS2Runtime::isStopRequested() const
{
    return m_stopRequested.load(std::memory_order_relaxed);
}

EeScheduler &PS2Runtime::eeScheduler()
{
    return *m_eeScheduler;
}

const EeScheduler &PS2Runtime::eeScheduler() const
{
    return *m_eeScheduler;
}

void PS2Runtime::postEeEvent(EeEvent event)
{
    m_eeScheduler->postEvent(event);
}

bool PS2Runtime::eeCheckpointDue(uint32_t cycles) noexcept
{
    if (px21pausa::segurada() > 0) return false; // PX21 V80uh
    return m_eeScheduler->checkpointDue(cycles);
}

[[noreturn]] void PS2Runtime::eeWaitVSyncTicks(uint32_t ticks, uint32_t resumePc)
{
    const uint64_t currentTick = m_eeScheduler->currentVSyncTick();
    const uint64_t waitTicks = std::max<uint64_t>(1u, ticks);
    m_eeScheduler->waitVSync(currentTick + waitTicks - 1u,
                             0,
                             [resumePc](R5900Context &context)
                             {
                                 context.pc = resumePc;
                             });
}

void PS2Runtime::addEeExitHandler(int threadId, uint32_t function, uint32_t argument)
{
    std::lock_guard lock(m_eeKernelStateMutex);
    m_eeExitHandlers[threadId].push_back({function, argument});
}

std::vector<PS2Runtime::EeExitHandlerRegistration> PS2Runtime::takeEeExitHandlers(int threadId)
{
    std::lock_guard lock(m_eeKernelStateMutex);
    auto it = m_eeExitHandlers.find(threadId);
    if (it == m_eeExitHandlers.end())
    {
        return {};
    }
    auto handlers = std::move(it->second);
    m_eeExitHandlers.erase(it);
    return handlers;
}

void PS2Runtime::removeEeExitHandlers(int threadId)
{
    std::lock_guard lock(m_eeKernelStateMutex);
    m_eeExitHandlers.erase(threadId);
}

bool PS2Runtime::findEeSyscallOverride(uint32_t syscallNumber, uint32_t &handler) const
{
    std::lock_guard lock(m_eeKernelStateMutex);
    const auto it = m_eeSyscallOverrides.find(syscallNumber);
    if (it == m_eeSyscallOverrides.end())
    {
        return false;
    }
    handler = it->second;
    return true;
}

void PS2Runtime::setEeSyscallOverride(uint8_t *rdram, uint32_t syscallNumber, uint32_t handler)
{
    constexpr uint32_t kTableBase = 0x80011F80u & 0x1FFFFFFFu;
    constexpr uint32_t kMirrorLimit = 0x00080000u;
    const int64_t offset = static_cast<int64_t>(static_cast<int32_t>(syscallNumber)) * 4;
    const int64_t address = static_cast<int64_t>(kTableBase) + offset;

    std::lock_guard lock(m_eeKernelStateMutex);
    if (handler == 0u)
    {
        m_eeSyscallOverrides.erase(syscallNumber);
    }
    else
    {
        m_eeSyscallOverrides[syscallNumber] = handler;
    }
    if (!rdram || address < 0 || address + 4 > kMirrorLimit)
    {
        return;
    }
    const uint32_t guestAddress = static_cast<uint32_t>(address);
    std::memcpy(rdram + guestAddress, &handler, sizeof(handler));
    if (handler == 0u)
    {
        m_eeSyscallMirrorAddresses.erase(guestAddress);
    }
    else
    {
        m_eeSyscallMirrorAddresses.insert(guestAddress);
    }
}

void PS2Runtime::initializeEeKernelState(uint8_t *rdram)
{
    if (!rdram)
    {
        return;
    }
    constexpr uint32_t kTableGuestBase = 0x80011F80u;
    constexpr uint32_t kTableBase = kTableGuestBase & 0x1FFFFFFFu;
    constexpr uint32_t kMirrorLimit = 0x00080000u;
    constexpr uint32_t kProbeBase = 0x000002F0u;

    std::lock_guard lock(m_eeKernelStateMutex);
    for (const uint32_t address : m_eeSyscallMirrorAddresses)
    {
        const uint32_t zero = 0u;
        std::memcpy(rdram + address, &zero, sizeof(zero));
    }
    m_eeSyscallMirrorAddresses.clear();
    const uint32_t high = kTableGuestBase >> 16;
    const uint32_t low = kTableGuestBase & 0xFFFFu;
    std::memcpy(rdram + kProbeBase, &high, sizeof(high));
    std::memcpy(rdram + kProbeBase + 8u, &low, sizeof(low));
    m_eeSyscallMirrorAddresses.insert(kProbeBase);
    m_eeSyscallMirrorAddresses.insert(kProbeBase + 8u);

    for (const auto &[syscallNumber, handler] : m_eeSyscallOverrides)
    {
        const int64_t offset = static_cast<int64_t>(static_cast<int32_t>(syscallNumber)) * 4;
        const int64_t address = static_cast<int64_t>(kTableBase) + offset;
        if (address < 0 || address + 4 > kMirrorLimit)
        {
            continue;
        }
        const uint32_t guestAddress = static_cast<uint32_t>(address);
        std::memcpy(rdram + guestAddress, &handler, sizeof(handler));
        m_eeSyscallMirrorAddresses.insert(guestAddress);
    }
}

void PS2Runtime::HandleIntegerOverflow(R5900Context *ctx)
{
    raiseCop0Exception(ctx, EXCEPTION_INTEGER_OVERFLOW);
}

// V80qv (diagnostico, PX21_BATIDA_ATRASADA=1): BATIDA ATRASADA DO JOGO. A batida do VBlank e entregue pela propria thread do jogo (agendador
// do EE): se ela atrasa, o jogo estava ocupado (calculando) ou parado esperando algo. Enquanto a batida nao vem (> 20 ms), a thread da janela
// olha o estado da GameThread no /proc (R = calculando; S/D = esperando, com a chamada de sistema e o wchan) a cada ~0,5 ms; quando a
// batida chega, sai uma linha com o resumo e o horario (CLOCK_MONOTONIC, o mesmo do perf -k mono) para cruzar com o perf. So Linux.
static void px21BatidaAtrasadaV80qv(uint64_t batida, const std::function<std::string()> &estadoEE) {
#if defined(__linux__)
    return;
    
#endif
}

void PS2Runtime::run()
{
    
    m_stopRequested.store(false, std::memory_order_relaxed);
    ps2_stubs::resetSifState();
    resetIop();
    // V80yc: resetAudioStubState/resetMpegStubState sairam com o som e o video do PS2 (sem uso no jogo)
    initializeEeKernelState(m_memory.getRDRAM());
    m_cpuContext.r[4] = _mm_setzero_si128();
    m_cpuContext.r[5] = _mm_setzero_si128();
    m_cpuContext.r[29] = _mm_set_epi64x(0, static_cast<int64_t>(PS2_RAM_SIZE - 0x10u));
    m_debugPc.store(m_cpuContext.pc, std::memory_order_relaxed);
    m_debugRa.store(static_cast<uint32_t>(_mm_extract_epi32(m_cpuContext.r[31], 0)), std::memory_order_relaxed);
    m_debugSp.store(static_cast<uint32_t>(_mm_extract_epi32(m_cpuContext.r[29], 0)), std::memory_order_relaxed);
    m_debugGp.store(static_cast<uint32_t>(_mm_extract_epi32(m_cpuContext.r[28], 0)), std::memory_order_relaxed);

    RUNTIME_LOG("Starting execution at address 0x" << std::hex << m_cpuContext.pc << std::dec);

    // V80qk: a imagem vai do renderizador direto para a tela pela px21rhi (Vulkan/OpenGL/D3D); aqui o laco so cuida da janela.

    std::atomic<bool> gameThreadFinished{false};

    std::thread gameThread([&]()
                           {
        ThreadNaming::SetCurrentThreadName("GameThread");
        try
        {
            m_eeScheduler->reset(m_memory.getRDRAM(), m_cpuContext);
            m_eeScheduler->run();
            uint32_t pc = m_debugPc.load(std::memory_order_relaxed);
            RUNTIME_LOG("Game thread returned. PC=0x" << std::hex << pc
                      << " RA=0x" << static_cast<uint32_t>(_mm_extract_epi32(m_cpuContext.r[31], 0)) << std::dec << std::endl);
        }
        catch (const std::exception &e)
        {
            std::cerr << "Error during program execution: " << e.what() << std::endl;
        }
        catch (...)
        {
            std::cerr << "Error during program execution: unknown exception" << std::endl;
        }
        gameThreadFinished.store(true, std::memory_order_release); });

    uint64_t tick = 0;
    while (!isStopRequested() && !gameThreadFinished.load(std::memory_order_acquire))
    {
        PS2_IF_AGRESSIVE_LOGS({
            tick++;
            if ((tick % 120) == 0)
            {
                uint64_t curDma = m_memory.dmaStartCount();
                uint64_t curGs = m_memory.gsWriteCount();
                uint64_t curVif = m_memory.vifWriteCount();
                const GSRegisters &gs = m_memory.gs();
                const uint32_t dbgPc = m_debugPc.load(std::memory_order_relaxed);
                const uint32_t dbgRa = m_debugRa.load(std::memory_order_relaxed);
                const uint32_t dbgSp = m_debugSp.load(std::memory_order_relaxed);
                const uint32_t dbgGp = m_debugGp.load(std::memory_order_relaxed);
                const auto eeSnapshot = m_eeScheduler->snapshot();

                RUNTIME_LOG("[run:tick] tick=" << tick
                                               << " pc=0x" << std::hex << dbgPc
                                               << " ra=0x" << dbgRa
                                               << " sp=0x" << dbgSp
                                               << " gp=0x" << dbgGp
                                               << " dispfb1=0x" << gs.dispfb1
                                               << " display1=0x" << gs.display1
                                               << std::dec
                                               << " activeThreads=" << eeSnapshot.threads.size()
                                               << " dma=" << curDma
                                               << " gsw=" << curGs
                                               << " vif=" << curVif
                                               << std::endl);

            }
        });
        if (px21CostsV9::reportDue()) {
            const auto state=m_eeScheduler->snapshot();
            px21CostsV9::report(state.eeCycle,m_eeScheduler->currentVSyncTick());
        }
        {
            // PX21 V53: travamento sem desenho (ex.: CG preta apos o memory card).
            // Se nenhuma DMA for iniciada por 8 s de vblanks, despeja uma vez o
            // estado das threads do EE, do leitor de arquivos do filme e dos
            // comandos SIF. So le estado; nao altera o jogo.
            static uint64_t lastDma = ~0ull, lastTick = 0u;
            static bool dumped = false;
            const uint64_t dma = m_memory.m_dmaStartCount.load(std::memory_order_relaxed);
            const uint64_t tick = m_eeScheduler->currentVSyncTick();
            if (dma != lastDma) { lastDma = dma; lastTick = tick; dumped = false; }
            else if (!dumped && tick >= lastTick + 8u * 60u)
            {
                dumped = true;
                const auto state = m_eeScheduler->snapshot();
                std::fprintf(stderr, "[PX21-HANG-V53] sem DMA por %llu vblanks (tick=%llu eeCycle=%llu thread=%d)\n",
                             (unsigned long long)(tick - lastTick), (unsigned long long)tick, (unsigned long long)state.eeCycle, state.runningThreadId);
                for (const auto &t : state.threads)
                    std::fprintf(stderr, "[PX21-HANG-V53] thread id=%d status=%u espera=%u waitId=%d pc=%08x ra=%08x prio=%d invocacoes=%u\n",
                                 t.id, unsigned(t.status), unsigned(t.waitReason), t.waitId, t.pc, t.ra, t.currentPriority, t.invocationDepth);
                // V80ge: trava ao sair do menu de extras (teste 151921, CONTINUIDADE 64.229). O retrato acima so muda
                // quando o despachante troca de funcao; se o EE gira dentro de uma funcao (laco ou chamadas diretas),
                // ele fica velho (ali saiu pc=0). Aqui le o contexto VIVO 200 vezes em ~1 s (o codigo recompilado grava
                // ctx->pc a cada instrucao) e mostra os pc mais vistos com o ra mais comum de cada um, os registradores
                // de uma amostra e os enderecos de codigo achados na pilha (rastro aproximado de quem chamou).
                // So le; uma vez por trava. Leitura sem trava de outra thread: valor rasgado e possivel, so diagnostico.
                // Port: usa so std::this_thread e memcpy, nada de x86.
                if (const uint8_t *ramG = m_memory.getRDRAM()) {
                    std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint32_t>> vistosPc; // pc -> (ra -> vezes)
                    R5900Context amostra{}; bool temAmostra = false; int vazias = 0;
                    for (int i = 0; i < 200; ++i) {
                        if (const R5900Context *vivo = m_eeScheduler->liveContextV80ge()) {
                            const uint32_t pc = vivo->pc, ra = getRegU32(vivo, 31);
                            ++vistosPc[pc][ra];
                            if (i == 100 || !temAmostra) { std::memcpy(&amostra, vivo, sizeof amostra); temAmostra = true; }
                        } else ++vazias;
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    }
                    std::vector<std::pair<uint32_t, uint32_t>> ordem; // (vezes, pc)
                    for (const auto &[pc, ras] : vistosPc) { uint32_t s = 0; for (const auto &kv : ras) s += kv.second; ordem.push_back({s, pc}); }
                    std::sort(ordem.begin(), ordem.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
                    std::string top;
                    for (size_t k = 0; k < ordem.size() && k < 12u; ++k) {
                        uint32_t raMais = 0, raVezes = 0;
                        for (const auto &kv : vistosPc[ordem[k].second]) if (kv.second > raVezes) { raVezes = kv.second; raMais = kv.first; }
                        char b[64]; std::snprintf(b, sizeof b, "%06x(x%u ra=%06x) ", ordem[k].second, ordem[k].first, raMais); top += b;
                    }
                    std::fprintf(stderr, "[PX21-HANG-V80ge] pc ao vivo (200 amostras, %d sem execucao, %zu pcs diferentes): %s\n",
                                 vazias, ordem.size(), top.c_str());
                    if (temAmostra) {
                        const auto g = [&amostra](int r) { return getRegU32(&amostra, r); };
                        std::fprintf(stderr, "[PX21-HANG-V80ge] registradores pc=%08x ra=%08x sp=%08x v0=%08x v1=%08x a0=%08x a1=%08x a2=%08x a3=%08x t0=%08x t1=%08x s0=%08x s1=%08x s2=%08x s3=%08x s4=%08x s5=%08x s6=%08x s7=%08x fp=%08x\n",
                                     amostra.pc, g(31), g(29), g(2), g(3), g(4), g(5), g(6), g(7), g(8), g(9), g(16), g(17), g(18), g(19), g(20), g(21), g(22), g(23), g(30));
                        // Rastro aproximado: palavras da pilha (ate 2 KiB acima do sp) que parecem endereco de retorno
                        // (dentro do codigo do jogo, 0x100000..0x300000, alinhadas). Pode trazer lixo antigo da pilha.
                        const uint32_t sp = g(29) & 0x1FFFFF0u;
                        std::string rastro; int achados = 0;
                        for (uint32_t off = 0; off < 2048u && achados < 24 && sp + off + 4u <= 0x2000000u; off += 4u) {
                            uint32_t w = 0; std::memcpy(&w, ramG + sp + off, 4u);
                            if (w >= 0x100000u && w < 0x300000u && (w & 3u) == 0u) {
                                char b[32]; std::snprintf(b, sizeof b, "+%03x:%06x ", off, w); rastro += b; ++achados;
                            }
                        }
                        std::fprintf(stderr, "[PX21-HANG-V80ge] pilha (possiveis retornos): %s\n", rastro.c_str());
                    }
                }
                // PX21 V80fl: trava intermitente no carregamento (CONTINUIDADE 64.195): thread presa no laco da sub_001D6290
                // (percorre uma lista: s1 = *s1 ate voltar a cabeca+4 = s3; chama sub_001D7F00 com a0 = no atual). Mostra os
                // registradores e anda a lista a partir do no atual (ate 64 nos), dizendo onde ela fecha o ciclo e se a
                // cabeca aparece. So le a RAM.
                if (const uint8_t *ramL = m_memory.getRDRAM())
                    for (const auto &t : state.threads) {
                        std::fprintf(stderr, "[PX21-HANG-V80fl] thread id=%d a0=%08x a1=%08x a2=%08x a3=%08x s0=%08x s1=%08x s2=%08x s3=%08x sp=%08x\n",
                                     t.id, t.gprV80fl[0], t.gprV80fl[1], t.gprV80fl[2], t.gprV80fl[3], t.gprV80fl[4], t.gprV80fl[5], t.gprV80fl[6], t.gprV80fl[7], t.sp);
                        if (!((t.pc >= px21end::E_1D6290 && t.pc < px21end::E_1D6340) || t.pc == px21end::E_1D7F00 || t.ra == px21end::E_1D62F0)) continue;
                        const uint32_t cabeca = t.gprV80fl[7] & 0x1FFFFFCu; // s3 = cabeca + 4
                        uint32_t no = (t.pc == px21end::E_1D7F00 ? t.gprV80fl[0] : t.gprV80fl[4]) & 0x1FFFFFCu;
                        uint32_t vistos[64]; int n = 0; bool achouCabeca = false; int ciclo = -1;
                        std::string trilha;
                        for (; n < 64 && no; ++n) {
                            for (int k = 0; k < n; ++k) if (vistos[k] == no) { ciclo = k; break; }
                            if (ciclo >= 0) break;
                            vistos[n] = no;
                            if (no == cabeca) { achouCabeca = true; break; }
                            uint32_t prox = 0, ant = 0; std::memcpy(&prox, ramL + no, 4u); std::memcpy(&ant, ramL + ((no + 4u) & 0x1FFFFFCu), 4u);
                            char b[40]; std::snprintf(b, sizeof b, "%06x(p=%06x a=%06x) ", no, prox & 0x1FFFFFFu, ant & 0x1FFFFFFu); trilha += b;
                            no = prox & 0x1FFFFFCu;
                        }
                        std::fprintf(stderr, "[PX21-HANG-V80fl] lista da sub_001D6290: cabeca+4=%06x nos=%d cabeca=%s ciclo=%s%d | %s\n",
                                     cabeca, n, achouCabeca ? "sim" : "NAO", ciclo >= 0 ? "no " : "-", ciclo, trilha.c_str());
                    }
                for (const auto &sema : state.semaphores)
                    if (sema.waiters)
                        std::fprintf(stderr, "[PX21-HANG-V53] semaforo id=%d count=%d max=%d esperando=%u\n", sema.id, sema.count, sema.maxCount, sema.waiters);
                for (const auto &flag : state.eventFlags)
                    if (flag.waiters)
                        std::fprintf(stderr, "[PX21-HANG-V53] eventflag id=%d bits=%08x esperando=%u\n", flag.id, flag.bits, flag.waiters);
                if (const uint8_t *ram = m_memory.getRDRAM())
                {
                    const auto word = [ram](uint32_t at) { uint32_t v = 0; std::memcpy(&v, ram + at, 4u); return v; };
                    // Leitor de arquivos do Bink (ver CONTINUIDADE secoes 11.1 e 22).
                    std::fprintf(stderr, "[PX21-HANG-V53] leitor cid=%08x emAndamento(1b64)=%u pronto(1b6c)=%u 1b70=%u 1b50=%08x 1b5c=%08x ativo(6f60)=%u abortar(6f64)=%u emHandler(6f68)=%u reentrada(6fc8)=%u\n",
                                 word(px21end::E_271B60), word(px21end::E_271B64), word(px21end::E_271B6C), word(px21end::E_271B70), word(px21end::E_271B50), word(px21end::E_271B5C),
                                 word(px21end::E_226F60), word(px21end::E_226F64), word(px21end::E_226F68), word(px21end::E_226FC8));
                    std::fprintf(stderr, "[PX21-HANG-V53] leitor filaLeitura(1bb8+24)=%08x filaB(1b98+18)=%08x filaC(1b78+1c)=%08x atual(1c88)=%08x atual(1c8c)=%08x 1cc0=%08x\n",
                                 word(px21end::E_271BB8 + 0x24u), word(px21end::E_271B98 + 0x18u), word(px21end::E_271B78 + 0x1cu), word(px21end::E_271C88), word(px21end::E_271C8C), word(px21end::E_271CC0));
                }
                ps2_stubs::px21SifDumpV53();
            }
        }
        // PX21 V80ap: PX21_DISTANCIA_DESENHO=f multiplica a distancia de desenho (campo +0x114 da camera de cada
        // uma das 4 vistas em [0x266c70+0x84+4i]+0x2F4, o mesmo que ass_SetDrawDistance grava). Sem a variavel:
        // nada muda. O valor original de cada camera e lembrado; se o jogo trocar, o novo vira a base.
        {
            // PX21 V80wf: valor vivo da opcao "Distancia de desenho" do menu (px21.ini distancia_desenho / PX21_DISTANCIA_DESENHO).
            // Ao mudar no menu, cada camera volta a base e recebe o novo fator (1 = original).
            const float px21DrawMul = px21menu::distanciaDesenho();
            static float px21MulAntes = 1.0f; static bool px21MulUsado = false;
            const bool px21MulMudou = px21DrawMul != px21MulAntes;
            if (px21MulMudou) { px21MulAntes = px21DrawMul; }
            if (px21DrawMul != 1.0f || px21MulUsado) {
                px21MulUsado = true;
                uint8_t *ram = m_memory.getRDRAM();
                static uint32_t camAddr[4] = {}, written[4] = {};
                static float base[4] = {};
                const auto rd = [ram](uint32_t a) { uint32_t v = 0; std::memcpy(&v, ram + (a & 0x01FFFFFCu), 4u); return v; };
                for (uint32_t i = 0; i < 4u; ++i) {
                    const uint32_t view = rd(px21end::E_266C70 + 0x84u + 4u * i);
                    if (view < 0x100000u || view >= 0x2000000u) continue;
                    const uint32_t cam = rd(view + 0x2F4u);
                    if (cam < 0x100000u || cam >= 0x2000000u) continue;
                    const uint32_t field = (cam + 0x114u) & 0x01FFFFFCu;
                    const uint32_t cur = rd(field);
                    if (px21MulMudou && cam == camAddr[i] && cur == written[i]) { // V80wf: so o fator mudou: base * novo
                        const float nv = base[i] * px21DrawMul;
                        std::memcpy(&written[i], &nv, 4u); std::memcpy(ram + field, &nv, 4u);
                        continue;
                    }
                    if (cam != camAddr[i] || cur != written[i]) { // camera nova ou o jogo mudou o valor
                        float b; std::memcpy(&b, &cur, 4u);
                        if (!(b > 0.0f && b < 1.0e7f)) continue;
                        camAddr[i] = cam; base[i] = b;
                        const float nv = b * px21DrawMul;
                        std::memcpy(&written[i], &nv, 4u);
                        std::memcpy(ram + field, &nv, 4u);
                    }
                }
            }
        }
        { px21CostsV9::Timer uploadCost(px21CostsV9::HostUpload); rt_px21LatchV80ps(this); } // o renderizador apresenta sozinho (px21rhi)
        px21janela::eventos();
        { // V80qe: espera a PROXIMA BATIDA do VBlank do PS2 (e nao a apresentacao que ela mesma dispara: essa ida e volta perdia
          // 1 batida em 3 e o jogo de 30 imagens/s aparecia a ~20). Meio milissegundo por volta: CPU desprezivel.
          px21CostsV9::Timer drawCost(px21CostsV9::HostDraw);
          const uint64_t batida = eeScheduler().currentVSyncTick();
          { static bool ramV80rz = false; if (!ramV80rz) { ramV80rz = true; px21opcoesjogo::informarRam(m_memory.getRDRAM()); } } // V80rz: o "16:9" do jogo desde o inicio
          const uint64_t trocaAntes = px21ritmo::trocas().load(std::memory_order_acquire); // PX21 V80rx: acima de 60, acorda na troca
          for (int i = 0; i < 250 && eeScheduler().currentVSyncTick() == batida &&
                          !(px21ritmo::ativo() && px21ritmo::trocas().load(std::memory_order_acquire) != trocaAntes) &&
                          // V80xh: comparada com a ultima MOSTRADA (uma troca que caiu entre o mostrar e esta espera nao se perde)
                          !(rt_px21NaTrocaV80xh() && px21ritmo::trocas().load(std::memory_order_acquire) != g_px21TrocaMostradaV80xh); ++i) {
              std::this_thread::sleep_for(std::chrono::microseconds(200)); // V80rx: 0,2 ms (antes 0,5) para a troca acima de 60
              px21BatidaAtrasadaV80qv(eeScheduler().currentVSyncTick(), [this] { // V80qx: id:estado/motivo:objeto@pc (so as que nao dormem)
                  const auto sn = eeScheduler().snapshot(); std::string t; char b[96];
                  for (const auto &th : sn.threads) { if (th.status == EeThreadStatus::Dormant) continue;
                      std::snprintf(b, sizeof b, "%s%d:%d/%d:%d@%06x(ra %06x)", t.empty() ? "" : " ", th.id, int(th.status), int(th.waitReason), th.waitId, th.pc, th.ra); t += b; }
                  return t; });
          } }
        if (px21janela::deveFechar()) // V80ps: camada
        {
            { // PX21 V80ru: com salvamento pela metade (icon.sys apagado e nao recriado / arquivo do cartao aberto para gravar) o jogo
              // continua ate terminar de salvar (no maximo 10 s); fechar no meio deixava o save "corrompido".
                static std::chrono::steady_clock::time_point inicioEspera{};
                static bool esperando = false;
                if (px21saves::gravando()) { // V80ww; V80wx: sem cartao
                    const auto agora = std::chrono::steady_clock::now();
                    if (!esperando) { esperando = true; inicioEspera = agora; }
                    if (agora - inicioEspera < std::chrono::seconds(10)) continue;
                }
            }
            RUNTIME_LOG("[run] window close requested, breaking out of loop");
            requestStop();
            break;
        }
    }

    requestStop();
    if (gameThread.joinable())
    {
        gameThread.join();

        const auto finalState=m_eeScheduler->snapshot();
        px21CostsV9::report(finalState.eeCycle,m_eeScheduler->currentVSyncTick());
    }

    // PX21 V80nl4 (falha ao fechar, testes 200300/220801): a placa (nativeImage) era liberada com a thread da lista ainda desenhando
    // particulas. Agora a lista termina o que tinha (drain), o leitor para de usar o renderizador (encerrar) e so entao a placa sai.
    m_memory.px21DrainV52(Px21Vif1AsyncV52::ReasonReset);
    px21marcaspc::encerrar(nullptr);
    PX21ReleaseWindowBackendV12(*this);
    px21janela::fechar();

    RUNTIME_LOG("[run] exiting loop");
}
