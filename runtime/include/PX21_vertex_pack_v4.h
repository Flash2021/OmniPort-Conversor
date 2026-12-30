#ifndef PX21_VERTEX_PACK_V4_H
#define PX21_VERTEX_PACK_V4_H

// Read-only check of the actual XYZ buffer after 0015f514. PROT3W itself is
// compiled inline to a native SSE2 shuffle in the generated routine.
// At most 16 records, 52 bytes each; no VU execution, EE/VRAM snapshots or MMIO.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace px21VertexPackV4
{
struct Control
{
    const char *directory = nullptr;
    unsigned checked = 0, mismatches = 0, unavailable = 0, saved = 0;
};

inline Control &control() { static Control c; return c; }

struct HostState
{
    unsigned mxcsr = _mm_getcsr();
    int savedErrno = errno;
    ~HostState() { _mm_setcsr(mxcsr); errno = savedErrno; }
};

inline void verify(uint8_t *rdram, const R5900Context *ctx,
                   PS2Runtime *runtime, uint32_t address) noexcept
{
    // PX21 V66: desligado (sem PX21_VERTEX_PACK_V4_DIR) ou ja completo sai antes de
    // salvar/restaurar MXCSR e errno; este ponto roda uma vez a cada 2 vertices.
    auto &c = control(); // This generated function runs on the single EE thread.
    if (!c.directory || c.checked >= 16) return;
    HostState host;
    try
    {
        const uint8_t *source = nullptr;
        const uint32_t physical = address & 0x1fffffffu;
        if (address >= PS2_SCRATCHPAD_BASE && address <= PS2_SCRATCHPAD_BASE + PS2_SCRATCHPAD_SIZE - 24)
            source = runtime->memory().getScratchpad() + address - PS2_SCRATCHPAD_BASE;
        else if (address >= PS2_SCRATCHPAD_ALIAS_BASE && address <= PS2_SCRATCHPAD_ALIAS_BASE + PS2_SCRATCHPAD_SIZE - 24)
            source = runtime->memory().getScratchpad() + address - PS2_SCRATCHPAD_ALIAS_BASE;
        else if (physical >= 0x1000u && physical <= PS2_RAM_SIZE - 24 &&
                 (address < PS2_RAM_SIZE || (address >= 0x80000000u && address < 0xc0000000u)))
            source = rdram + physical;
        const unsigned serial = ++c.checked;
        std::array<uint8_t, 52> record{};
        std::memcpy(record.data() + 16, &ctx->vu0_vf[21], 12);
        unsigned match = 0;
        if (source)
        {
            std::memcpy(record.data() + 28, source, 24);
            match = std::memcmp(record.data() + 16, record.data() + 40, 12) == 0;
            c.mismatches += !match;
        }
        else ++c.unavailable;
        const uint32_t head[4] = {serial, address, match, source != nullptr};
        std::memcpy(record.data(), head, sizeof(head));
        char name[48];
        std::snprintf(name, sizeof(name), "PACK_%04u.bin", serial);
        const auto path = std::filesystem::path(c.directory) / name;
        if (FILE *f = std::fopen(path.string().c_str(), "wb"))
        {
            const bool wrote = std::fwrite(record.data(), 1, record.size(), f) == record.size();
            const bool closed = std::fclose(f) == 0;
            c.saved += wrote && closed;
        }
    }
    catch (...) {}
}
}
#endif
