#pragma once // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#include <cstddef> // PX21 V80qq: tipos basicos e SIMD em qualquer CPU (no ARM64 o sse2neon ja traz o SSE4.1 de verdade)
#include <cstdint>
#include "px21_simd.h"
#if (defined(__x86_64__) || defined(_M_X64)) && !defined(USE_SSE2NEON) && !defined(PX21_CPU_ISOLATED_VARIANT_V15) // Mantem helpers SSE2 somente na base; variantes avancadas compartilham apenas a ABI.
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include <cstdint> // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#include <cstring> // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
namespace px21Sse2V15 { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128 select(__m128 a,__m128 b,__m128 mask) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128 m=_mm_castsi128_ps(_mm_srai_epi32(_mm_castps_si128(mask),31)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_or_ps(_mm_andnot_ps(m,a),_mm_and_ps(m,b)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i selectBytes(__m128i a,__m128i b,__m128i mask) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i m=_mm_cmpgt_epi8(_mm_setzero_si128(),mask); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_or_si128(_mm_andnot_si128(m,a),_mm_and_si128(m,b)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
template<int Lane> inline int32_t extract32(__m128i x) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    static_assert(Lane>=0 && Lane<4); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_cvtsi128_si32(_mm_srli_si128(x,Lane*4)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
template<int Lane> inline int64_t extract64(__m128i x) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    static_assert(Lane>=0 && Lane<2); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_cvtsi128_si64(_mm_srli_si128(x,Lane*8)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i minimum(__m128i a,__m128i b) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i m=_mm_cmpgt_epi32(a,b); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_or_si128(_mm_and_si128(m,b),_mm_andnot_si128(m,a)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i maximum(__m128i a,__m128i b) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i m=_mm_cmpgt_epi32(a,b); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_or_si128(_mm_and_si128(m,a),_mm_andnot_si128(m,b)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i shuffleBytes(__m128i value,__m128i control) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    alignas(16) uint8_t data[16],indices[16],result[16]; // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    _mm_store_si128(reinterpret_cast<__m128i*>(data),value); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    _mm_store_si128(reinterpret_cast<__m128i*>(indices),control); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    for(unsigned i=0;i<16;++i)result[i]=(indices[i]&128u)?0u:data[indices[i]&15u]; // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_load_si128(reinterpret_cast<const __m128i*>(result)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i absolute32(__m128i x) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i s=_mm_srai_epi32(x,31); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_sub_epi32(_mm_xor_si128(x,s),s); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i absolute16(__m128i x) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i s=_mm_srai_epi16(x,15); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_sub_epi16(_mm_xor_si128(x,s),s); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i absolute8(__m128i x) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i s=_mm_cmpgt_epi8(_mm_setzero_si128(),x); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_sub_epi8(_mm_xor_si128(x,s),s); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i multiply32(__m128i a,__m128i b) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i even=_mm_mul_epu32(a,b); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    const __m128i odd=_mm_mul_epu32(_mm_srli_si128(a,4),_mm_srli_si128(b,4)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_unpacklo_epi32(_mm_shuffle_epi32(even,_MM_SHUFFLE(0,0,2,0)),_mm_shuffle_epi32(odd,_MM_SHUFFLE(0,0,2,0))); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
inline __m128i extend8(__m128i x) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_unpacklo_epi16(_mm_unpacklo_epi8(x,_mm_setzero_si128()),_mm_setzero_si128()); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
template<int Lane> inline __m128i insert8(__m128i x,int value) { // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    static_assert(Lane>=0 && Lane<16); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    alignas(16) uint8_t data[16]; // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    _mm_store_si128(reinterpret_cast<__m128i*>(data),x); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    data[Lane]=static_cast<uint8_t>(value); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
    return _mm_load_si128(reinterpret_cast<const __m128i*>(data)); // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
} // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_blendv_ps(a,b,m) px21Sse2V15::select((a),(b),(m)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_blendv_epi8(a,b,m) px21Sse2V15::selectBytes((a),(b),(m)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_extract_epi32(x,i) px21Sse2V15::extract32<(i)>((x)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_extract_epi64(x,i) px21Sse2V15::extract64<(i)>((x)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_min_epi32(a,b) px21Sse2V15::minimum((a),(b)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_max_epi32(a,b) px21Sse2V15::maximum((a),(b)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_shuffle_epi8(x,m) px21Sse2V15::shuffleBytes((x),(m)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_abs_epi32(x) px21Sse2V15::absolute32((x)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_abs_epi16(x) px21Sse2V15::absolute16((x)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_abs_epi8(x) px21Sse2V15::absolute8((x)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_mullo_epi32(a,b) px21Sse2V15::multiply32((a),(b)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_cvtepu8_epi32(x) px21Sse2V15::extend8((x)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#define _mm_insert_epi8(x,a,i) px21Sse2V15::insert8<(i)>((x),(a)) // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
#endif // Implementa a mesma operacao por bits na base SSE2, sem exigir SSE4.1.
