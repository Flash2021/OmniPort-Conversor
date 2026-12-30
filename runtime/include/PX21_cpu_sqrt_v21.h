#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace px21CpuFpuV21 {
// EE SQRT.S reads Ft, unlike the ordinary MIPS encoding that reads Fs.
// Call sites choose Ft from the original opcode before assigning Fd, so
// destination/source aliasing remains valid without an instruction decoder.
inline float sqrtSource(float source, uint32_t& control) noexcept {
    const uint32_t word = std::bit_cast<uint32_t>(source);
    const uint32_t exponent = word & 0x7f800000u;
    control &= ~0x00030000u; // Clear current I/D causes; preserve sticky causes.
    if (!exponent)
        return std::bit_cast<float>(word & 0x80000000u);
    if (word & 0x80000000u)
        control |= 0x00020040u; // Negative operands also set sticky invalid.
    // Match the independent EE compatibility reference for non-IEEE inputs.
    // Finite positive operands are computed directly by native scalar CPU sqrt.
    const uint32_t magnitude = exponent == 0x7f800000u ? 0x7f7fffffu : word & 0x7fffffffu;
    return static_cast<float>(std::sqrt(static_cast<double>(std::bit_cast<float>(magnitude))));
}
} // namespace px21CpuFpuV21
