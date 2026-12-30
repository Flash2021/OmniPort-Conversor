#pragma once
#include <cstdint>
#include <cstring>

// EE CVT.W.S chops toward zero and saturates signed overflow. Float32 bit
// decoding makes conversion independent of the host floating-point mode.
inline int32_t PX21_EE_CVT_W_S(float input) noexcept {
    uint32_t word;std::memcpy(&word,&input,sizeof(word));
    const bool negative=(word>>31u)!=0u;
    const int exponent=int((word>>23u)&255u)-127;
    if(exponent<0)return 0;
    if(exponent>=31)return negative?INT32_MIN:INT32_MAX;
    const uint32_t mantissa=(word&0x7fffffu)|0x800000u;
    const uint32_t magnitude=exponent>=23?mantissa<<unsigned(exponent-23):mantissa>>unsigned(23-exponent);
    return negative?-static_cast<int32_t>(magnitude):static_cast<int32_t>(magnitude);
}
