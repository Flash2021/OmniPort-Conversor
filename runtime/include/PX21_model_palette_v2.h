#ifndef PX21_MODEL_PALETTE_V2_H
#define PX21_MODEL_PALETTE_V2_H

#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Scoped to the four full-lane VSQI instructions at 0015F358..0015F364.
// VI1 starts at zero in this palette loop. The VU0 data window is 4 KiB;
// the architectural VI increment is 16 bits, independent of memory wrapping.
template<unsigned SourceVF>
inline void px21ModelPaletteStore(R5900Context *ctx, PS2Runtime *runtime)
{
    static_assert(SourceVF >= 1 && SourceVF <= 4);
    // PX21 V80uy: grava direto na mesa (vetor comum), sem passar pelo mapa de enderecos da memoria
    const uint32_t offset = (static_cast<uint32_t>(ctx->vi[1]) * 16u) & (PS2_VU0_DATA_SIZE - 1u);
    _mm_storeu_si128(reinterpret_cast<__m128i *>(runtime->memory().getVU0Data() + offset), _mm_castps_si128(ctx->vu0_vf[SourceVF]));
    ctx->vi[1] = static_cast<uint16_t>(ctx->vi[1] + 1u);
}

namespace px21ModelPaletteV2
{
struct Report
{
    const char *directory = nullptr;
    uint64_t matrices = 0;
    uint64_t mismatches = 0;
    
    uint32_t largestVI = 0;
    unsigned samples = 0;

    ~Report()
    {
        if (!matrices) return;
    }

    void record(R5900Context *ctx, PS2Runtime *runtime, uint32_t sourceAddress)
    {
        ++matrices;
        const uint16_t start = static_cast<uint16_t>(ctx->vi[1] - 4u);
        if (ctx->vi[1] > largestVI) largestVI = ctx->vi[1];
        // A valid palette uses the data-memory window, not VU1 register aliases.
        if (samples >= 8) return;
        ++samples;
        alignas(16) unsigned char input[64], output[64];
        for (unsigned column = 0; column < 4; ++column)
        {
            const unsigned offset = ((static_cast<unsigned>(start) + column) * 16u) & 0xfffu;
            _mm_storeu_si128(reinterpret_cast<__m128i *>(input + column * 16u),
                _mm_castps_si128(ctx->vu0_vf[column + 1u]));
            std::memcpy(output + column * 16u, runtime->memory().getVU0Data() + offset, 16);
        }
        const bool equal = std::memcmp(input, output, sizeof(input)) == 0;
        if (!equal) ++mismatches;
        if (!directory || !*directory) return;
        char path[4096];
        const int length = std::snprintf(path, sizeof(path), "%s/PX21_PALETTE_%02u.bin", directory, samples);
        if (length < 0 || static_cast<size_t>(length) >= sizeof(path)) return;
        if (FILE *file = std::fopen(path, "wb"))
        {
            // Versioned header, original source address, VI1 before/after,
            // four VF input columns, and actual VU0 output columns.
            const uint32_t header[6] = {0x32585050u, 2u, sourceAddress, start, ctx->vi[1], equal ? 1u : 0u};
            std::fwrite(header, sizeof(header), 1, file);
            std::fwrite(input, sizeof(input), 1, file);
            std::fwrite(output, sizeof(output), 1, file);
            std::fclose(file);
        }
    }
};
inline void record(R5900Context *ctx, PS2Runtime *runtime, uint32_t sourceAddress)
{
    static Report report;
    report.record(ctx, runtime, sourceAddress);
}
}
#endif
