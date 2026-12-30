#pragma once

// PX21-GEOMETRY-FIX-V3. Included only by affected generated EE functions.
// The two record loads address VU0 data; they never read the low EE RAM.
#include <atomic>
#include <cstdio>
#include <cstring>

namespace px21Vu0RecordsV3 {
inline std::atomic<unsigned> loadSamples{0};
inline bool sample(std::atomic<unsigned>& counter) noexcept {
    unsigned value = counter.load(std::memory_order_relaxed);
    while (value < 8u) {
        if (counter.compare_exchange_weak(value, value + 1u,
                                         std::memory_order_relaxed)) return true;
    }
    return false;
}
template<unsigned Vf> inline void loadRecord(R5900Context* ctx, PS2Runtime* runtime,
                                            uint32_t pc) {
    static_assert(Vf == 30u || Vf == 31u, "Only the two verified record loads");
    const uint16_t before = ctx->vi[1];
    const uint32_t offset = (uint32_t(before) * 16u) & 0xfffu;
    const __m128i data = _mm_loadu_si128(reinterpret_cast<const __m128i *>(runtime->memory().getVU0Data() + offset)); // PX21 V80uy: direto da mesa
    ctx->vu0_vf[Vf] = _mm_castsi128_ps(data);
    ctx->vi[1] = static_cast<uint16_t>(before + 1u);
    if (sample(loadSamples)) {
        alignas(16) uint32_t bits[4];
        _mm_storeu_si128(reinterpret_cast<__m128i*>(bits), data);
    }
}
} // namespace px21Vu0RecordsV3
