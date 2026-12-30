#pragma once

// Native draw admission only. This module neither transforms vertices nor
// changes shaders, primitive order, clipping, resource ownership or barriers.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/gs/gs_types.h"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64

namespace b10or::render {
inline bool vertexValidationEnabledV43() noexcept {
    return true;
}

inline bool validVertexScalarV43(const GSVertex& vertex) noexcept {
    // Exact V42 acceptance contract, retained for same-binary comparison.
    if(!std::isfinite(vertex.x) || !std::isfinite(vertex.y) ||
       !std::isfinite(vertex.z) || !std::isfinite(vertex.s) ||
       !std::isfinite(vertex.t) || !std::isfinite(vertex.q))return false;
    return !(std::abs(vertex.x)>65536 || std::abs(vertex.y)>65536 ||
             vertex.z<0 || vertex.z>4294967295.0);
}

inline bool validVertexSimdV43(const GSVertex& vertex) noexcept {
    // The fields are gathered explicitly: GSVertex::z is DOUBLE, and no
    // assumption about field offsets, padding or contiguous float loads is made.
    const auto packed=_mm_setr_ps(vertex.x,vertex.y,vertex.s,vertex.t);
    const auto magnitude=_mm_and_si128(_mm_castps_si128(packed),_mm_set1_epi32(0x7fffffff));
    // Positive IEEE float encodings are monotone. One SSE2 comparison checks
    // finite/range for X/Y and finite-only for S/T. Both signed zeros pass;
    // all NaN payloads and infinities exceed the applicable finite bound.
    const auto limits=_mm_setr_epi32(0x47800000,0x47800000,0x7f7fffff,0x7f7fffff);
    const auto rejected=_mm_cmpgt_epi32(magnitude,limits);
    if(_mm_movemask_ps(_mm_castsi128_ps(rejected)))return false;
    const auto q=std::bit_cast<std::uint32_t>(vertex.q)&0x7fffffffu;
    if(q>0x7f7fffffu)return false;
    // Preserve double precision and both exact depth endpoints. Converting Z
    // to float here would incorrectly round 4294967295 to 4294967296.
    if(!std::isfinite(vertex.z))return false;
    return !(vertex.z<0 || vertex.z>4294967295.0);
}
} // namespace b10or::render
