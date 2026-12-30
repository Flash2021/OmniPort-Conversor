#pragma once
#include "geometry/VectorMath.h"
#include <span>
#if defined(__GNUC__) || defined(__clang__)
#define B10OR_NATIVE_LOOP __attribute__((noinline))
#elif defined(_MSC_VER)
#define B10OR_NATIVE_LOOP __declspec(noinline)
#else
#define B10OR_NATIVE_LOOP
#endif
namespace b10or::geometry::algorithms {
inline math::Vector readLoopRecord(std::span<std::uint8_t> arena,std::uint32_t record) noexcept {
    return _mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(arena.data()+((record*16u)&16383u))));
}
template<unsigned Mask> inline void writeLoopRecord(std::span<std::uint8_t> arena,std::uint32_t record,math::Vector value) noexcept {
    auto* bytes=reinterpret_cast<__m128i*>(arena.data()+((record*16u)&16383u));
    if constexpr(Mask==15u)_mm_storeu_si128(bytes,_mm_castps_si128(value));
    else {
        const auto prior=_mm_castsi128_ps(_mm_loadu_si128(bytes));
        _mm_storeu_si128(bytes,_mm_castps_si128(math::merge<Mask>(prior,value)));
    }
}
}
