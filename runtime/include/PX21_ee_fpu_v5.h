#pragma once
// PX21: native scalar CPU operations. No EE/VU instruction interpreter,
// new RAM/VRAM snapshot or GPU synchronization is used by these helpers.
#include <cmath>
#include <cstdint>
#include <cstring>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include "runtime/PX21_ee_cvt_v1.h"

namespace PX21FpuV5 {
inline uint32_t bits(float value) noexcept {
    uint32_t out; std::memcpy(&out, &value, 4); return out;
}
inline float number(uint32_t value) noexcept {
    float out; std::memcpy(&out, &value, 4); return out;
}
inline float operand(uint32_t value) noexcept {
    const uint32_t exponent = value & 0x7f800000u;
    if (!exponent) return number(value & 0x80000000u);
    if (exponent == 0x7f800000u)
        return number((value & 0x80000000u) | 0x7f7fffffu);
    return number(value);
}
inline float rsqrt(float numerator, float radicand, uint32_t& fcr31) noexcept {
    const uint32_t n = bits(numerator), r = bits(radicand);
    fcr31 &= ~0x00030000u; // clear current divide/invalid causes, keep sticky flags
    if (!(r & 0x7f800000u)) {
        fcr31 |= 0x00010020u;
        return number((r & 0x80000000u) | 0x7f7fffffu);
    }
    const float a = operand(n), b = operand(r & 0x7fffffffu);
    float out;
    if (r & 0x80000000u) {
        fcr31 |= 0x00020040u;
        const float root = static_cast<float>(std::sqrt(static_cast<double>(b)));
        out = a / root;
    } else {
        // Preserve the independent reference's intermediate precision.
        // Rounding sqrt to float before dividing changes some result bits.
        out = static_cast<float>(static_cast<double>(a) / std::sqrt(static_cast<double>(b)));
    }
    uint32_t word = bits(out);
    if ((word & 0x7fffffffu) == 0x7f800000u)
        word = (word & 0x80000000u) | 0x7f7fffffu;
    else if (!(word & 0x7f800000u) && (word & 0x007fffffu))
        word &= 0x80000000u;
    return number(word);
}

} // namespace PX21FpuV5

template<class Context>
inline float PX21_EE_RSQRT_V5(Context* ctx, uint32_t /*pc*/, unsigned fs, unsigned ft, unsigned fd) noexcept {
    // Fetch both inputs before writing, including fd==fs and fd==ft aliases.
    const float n = ctx->f[fs], r = ctx->f[ft];
    const float out = PX21FpuV5::rsqrt(n, r, ctx->fcr31);
    return out;
}
template<class Context>
inline int32_t PX21_EE_CVT_V5(Context* ctx, uint32_t /*pc*/, unsigned fs, unsigned fd) noexcept {
    const float input = ctx->f[fs];
    const int32_t out = PX21_EE_CVT_W_S(input);
    return out;
}
