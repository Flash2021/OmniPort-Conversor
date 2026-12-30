#pragma once

// Native geometry mathematics. There is no instruction decoder, register
// index, emulated pipeline, GIF parser or runtime backend in this module.
// Callers own lane selection, scalar visibility and resource lifetimes.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64

namespace b10or::geometry::math {
using Vector = __m128;
enum class Arithmetic {
    Add, Subtract, Multiply, MultiplyAdd, MultiplySubtract,
    CrossMultiply, CrossSubtract
};
struct ArithmeticResult {Vector value;std::uint32_t mac=0;};

inline Vector normalize(Vector value) noexcept {
    const auto bits=_mm_castps_si128(value);
    const auto exponent=_mm_and_si128(bits,_mm_set1_epi32(0x7f800000));
    const auto zero=_mm_cmpeq_epi32(exponent,_mm_setzero_si128());
    const auto special=_mm_cmpeq_epi32(exponent,_mm_set1_epi32(0x7f800000));
    const auto sign=_mm_and_si128(bits,_mm_set1_epi32(static_cast<int>(0x80000000u)));
    const auto saturated=_mm_or_si128(sign,_mm_set1_epi32(0x7f7fffff));
    return _mm_castsi128_ps(_mm_or_si128(
        _mm_or_si128(_mm_and_si128(zero,sign),_mm_and_si128(special,saturated)),
        _mm_andnot_si128(_mm_or_si128(zero,special),bits)));
}
inline float normalize(float value) noexcept {
    return _mm_cvtss_f32(normalize(_mm_set1_ps(value)));
}
inline Vector separateProduct(Vector left,Vector right) noexcept {
    auto value=_mm_mul_ps(left,right);
#if defined(__GNUC__) || defined(__clang__)
    __asm__ volatile("" : "+x"(value));
#elif defined(_MSC_VER)
    alignas(16) float lanes[4];_mm_store_ps(lanes,value);
    const volatile float x=lanes[0],y=lanes[1],z=lanes[2],w=lanes[3];
    value=_mm_setr_ps(x,y,z,w);
#endif
    return value;
}
template<unsigned Mask> inline Vector merge(Vector before,Vector value) noexcept {
    static_assert(Mask<16);
    const auto mask=_mm_castsi128_ps(_mm_set_epi32(
        Mask&1?-1:0,Mask&2?-1:0,Mask&4?-1:0,Mask&8?-1:0));
    return _mm_or_ps(_mm_and_ps(mask,value),_mm_andnot_ps(mask,before));
}
inline Vector mergeSelected(Vector before,Vector value,unsigned selected) noexcept {
    const auto mask=_mm_castsi128_ps(_mm_set_epi32(
        selected&1?-1:0,selected&2?-1:0,selected&4?-1:0,selected&8?-1:0));
    return _mm_or_ps(_mm_and_ps(mask,value),_mm_andnot_ps(mask,before));
}
template<unsigned Lane> inline Vector broadcast(Vector value) noexcept {
    static_assert(Lane<4);
    return _mm_shuffle_ps(value,value,_MM_SHUFFLE(Lane,Lane,Lane,Lane));
}
// PX21 V65: MR32 da VU0 (x,y,z,w <- y,z,w,x), bits copiados sem conversao.
inline Vector rotateLeft32(Vector value) noexcept {
    return _mm_shuffle_ps(value,value,_MM_SHUFFLE(0,3,2,1));
}
inline float component(Vector value,unsigned lane) noexcept {
    alignas(16) float v[4];_mm_store_ps(v,value);return v[lane];
}
inline std::uint32_t componentBits(Vector value,unsigned lane) noexcept {
    return std::bit_cast<std::uint32_t>(component(value,lane));
}
inline Vector fromBits(const std::uint32_t*words) noexcept {
    return _mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(words)));
}
inline void toBits(std::uint32_t*words,Vector value) noexcept {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(words),_mm_castps_si128(value));
}
template<bool Maximum> inline Vector selectRaw(Vector left,Vector right) noexcept {
    const auto a=_mm_castps_si128(left),b=_mm_castps_si128(right);
    const auto magnitude=_mm_set1_epi32(0x7fffffff);
    const auto ka=_mm_xor_si128(a,_mm_and_si128(_mm_srai_epi32(a,31),magnitude));
    const auto kb=_mm_xor_si128(b,_mm_and_si128(_mm_srai_epi32(b,31),magnitude));
    const auto choose=Maximum?_mm_cmpgt_epi32(kb,ka):_mm_cmpgt_epi32(ka,kb);
    return _mm_castsi128_ps(_mm_or_si128(_mm_and_si128(choose,b),_mm_andnot_si128(choose,a)));
}
template<unsigned Shift> inline Vector toFloat(Vector raw) noexcept {
    static_assert(Shift==0 || Shift==4 || Shift==12 || Shift==15);
    return _mm_mul_ps(_mm_cvtepi32_ps(_mm_castps_si128(raw)),_mm_set1_ps(1.0f/float(1u<<Shift)));
}
template<unsigned Shift> inline Vector toInteger(Vector value) noexcept {
    static_assert(Shift==0 || Shift==4 || Shift==12 || Shift==15);
    const auto scaled=_mm_mul_ps(normalize(value),_mm_set1_ps(float(1u<<Shift)));
    const auto converted=_mm_cvttps_epi32(scaled);
    const auto overflow=_mm_castps_si128(_mm_cmpge_ps(scaled,_mm_set1_ps(2147483648.0f)));
    return _mm_castsi128_ps(_mm_or_si128(_mm_and_si128(overflow,_mm_set1_epi32(0x7fffffff)),_mm_andnot_si128(overflow,converted)));
}
inline Vector absolute(Vector value) noexcept {
    return _mm_and_ps(normalize(value),_mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)));
}
inline std::uint8_t normalizeExact(float&value,long double exact) noexcept {
    const bool negative=std::signbit(exact);const auto magnitude=std::fabs(exact);
    const auto maximum=static_cast<long double>(std::numeric_limits<float>::max());
    const auto minimum=static_cast<long double>(std::numeric_limits<float>::min());
    std::uint8_t flags=negative?2u:0u;std::uint32_t bits=negative?0x80000000u:0u;
    if(magnitude==0.0L){flags|=1u;value=std::bit_cast<float>(bits);}
    else if(magnitude>maximum){flags|=8u;value=std::bit_cast<float>(bits|0x7f7fffffu);}
    else if(magnitude<minimum){flags|=5u;value=std::bit_cast<float>(bits);}
    return flags;
}

// PX21 V47: lanes cujo expoente e 2..253, a mesma faixa do guard V40
// (cmpgt 0x00800000 e cmpgt 0x7f000000). Uma soma com deslocamento leva o
// limite inferior a INT32_MIN, e uma unica comparacao com sinal substitui as
// duas comparacoes e o AND. Equivalencia exaustiva nos 256 expoentes em
// PX21_DOCUMENTACAO_V46_FIX4/verificacoes_v47/prova_guard.py. Sem limiar novo.
inline Vector ordinaryExponent(Vector value) noexcept {
    const auto exponent=_mm_and_si128(_mm_castps_si128(value),_mm_set1_epi32(0x7f800000));
    const auto biased=_mm_add_epi32(exponent,_mm_set1_epi32(0x7f000000));
    return _mm_castsi128_ps(_mm_cmpgt_epi32(_mm_set1_epi32(-0x02000000),biased));
}

// NeedMac=false removes MAC packing as well as all status/sticky work. Result
// normalization is independent and remains present for exceptional values.
template<Arithmetic Kind,unsigned Mask,bool NeedMac>
inline ArithmeticResult calculate(Vector rawLeft,Vector rawRight,Vector rawAcc) noexcept {
    static_assert(Mask<16);
    constexpr bool cross=Kind==Arithmetic::CrossMultiply || Kind==Arithmetic::CrossSubtract;
    constexpr bool sum=Kind==Arithmetic::MultiplyAdd || Kind==Arithmetic::MultiplySubtract || Kind==Arithmetic::CrossSubtract;
    constexpr bool subtractProduct=Kind==Arithmetic::MultiplySubtract || Kind==Arithmetic::CrossSubtract;
    auto left=normalize(rawLeft),right=normalize(rawRight);auto acc=normalize(rawAcc);
    if constexpr(cross){left=_mm_shuffle_ps(left,left,_MM_SHUFFLE(3,0,2,1));right=_mm_shuffle_ps(right,right,_MM_SHUFFLE(3,1,0,2));}
    Vector value,productValue=_mm_setzero_ps();
    if constexpr(Kind==Arithmetic::Add)value=_mm_add_ps(left,right);
    else if constexpr(Kind==Arithmetic::Subtract)value=_mm_sub_ps(left,right);
    else {value=separateProduct(left,right);productValue=value;if constexpr(sum)value=subtractProduct?_mm_sub_ps(acc,value):_mm_add_ps(acc,value);}
    if constexpr(cross)value=merge<1>(value,_mm_setzero_ps());
    const auto zero=_mm_setzero_ps();
    const auto normal=ordinaryExponent(value);
    const auto productZero=_mm_or_ps(_mm_cmpeq_ps(left,zero),_mm_cmpeq_ps(right,zero));
    Vector exactZero;
    if constexpr(Kind==Arithmetic::Add)exactZero=_mm_cmpeq_ps(left,_mm_sub_ps(zero,right));
    else if constexpr(Kind==Arithmetic::Subtract)exactZero=_mm_cmpeq_ps(left,right);
    else if constexpr(sum)exactZero=_mm_and_ps(productZero,_mm_cmpeq_ps(acc,zero));
    else exactZero=productZero;
    if constexpr(cross)exactZero=_mm_or_ps(exactZero,_mm_castsi128_ps(_mm_set_epi32(-1,0,0,0)));
    constexpr unsigned selected=((Mask&8)>>3)|((Mask&4)>>1)|((Mask&2)<<1)|((Mask&1)<<3);
    auto safeLanes=_mm_or_ps(normal,exactZero);
    if constexpr(sum){
        // An exceptional rounded product can hide an exceptional exact sum
        // behind a normal final SSE value. Its guard is required for values,
        // even when the native caller has proved all MAC outputs dead.
        // PX21 V47: as duas provas sao combinadas por lane antes de uma
        // unica movemask; o conjunto de lanes seguras e identico.
        safeLanes=_mm_and_ps(safeLanes,_mm_or_ps(ordinaryExponent(productValue),productZero));
    }
    const unsigned safe=unsigned(_mm_movemask_ps(safeLanes));
    ArithmeticResult out{value,0};
    // The existing guard proves each lane independently. Keep its ordinary
    // lanes even when a different selected lane needs exact normalization.
    // There is no new magnitude threshold or change to multiply/add rounding.
    const unsigned exceptional=selected&~safe;
    if(!exceptional){
        // Leave the common all-ordinary path unchanged; the mixed-lane mask
        // and its extra lookup are needed only on the exceptional path.
        if constexpr(NeedMac){
            static constexpr std::uint8_t reverse[16]={0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15};
            out.mac=(reverse[unsigned(_mm_movemask_ps(_mm_cmpeq_ps(value,zero)))]&Mask)|
                ((reverse[unsigned(_mm_movemask_ps(value))]&Mask)<<4u);
        }
        return out;
    }
    if constexpr(NeedMac){
        static constexpr std::uint8_t reverse[16]={0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15};
        const unsigned ordinary=reverse[safe&selected];
        out.mac=(reverse[unsigned(_mm_movemask_ps(_mm_cmpeq_ps(value,zero)))]&ordinary)|
            ((reverse[unsigned(_mm_movemask_ps(value))]&ordinary)<<4u);
    }
    alignas(16) float a[4],b[4],c[4],v[4];_mm_store_ps(a,left);_mm_store_ps(b,right);_mm_store_ps(c,acc);_mm_store_ps(v,value);
    static constexpr std::uint16_t spread[16]={0x0000,0x0001,0x0010,0x0011,0x0100,0x0101,0x0110,0x0111,0x1000,0x1001,0x1010,0x1011,0x1100,0x1101,0x1110,0x1111};
    for(unsigned lane=0;lane<4;++lane)if(exceptional&(1u<<lane)){
        const long double x=a[lane],y=b[lane];const double product=double(a[lane])*double(b[lane]);
        long double exact;
        if constexpr(Kind==Arithmetic::Add)exact=x+y;
        else if constexpr(Kind==Arithmetic::Subtract)exact=x-y;
        else if constexpr(sum)exact=subtractProduct?static_cast<long double>(c[lane])-static_cast<long double>(product):static_cast<long double>(c[lane])+static_cast<long double>(product);
        else exact=product;
        if constexpr(cross)if(lane==3)exact=0.0L;
        const auto flags=normalizeExact(v[lane],exact);
        if constexpr(NeedMac)out.mac|=std::uint32_t(spread[flags])<<(3u-lane);
    }
    out.value=_mm_load_ps(v);return out;
}

inline std::uint32_t clipBits(Vector vertex,Vector reference) noexcept {
    const auto w=componentBits(reference,3);
    const auto limit=std::int32_t(w&0x7f800000u?w&0x7fffffffu:0x007fffffu);
    // Preserve the signed raw-bit comparisons, including zero, denormal and
    // special encodings. SSE2 compares all axes without scalar lane branches.
    const auto words=_mm_castps_si128(vertex);
    const auto bound=_mm_set1_epi32(limit);
    const auto sign=_mm_set1_epi32(std::bit_cast<std::int32_t>(0x80000000u));
    const auto positive=unsigned(_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(words,bound))))&7u;
    const auto negative=unsigned(_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(_mm_xor_si128(words,sign),bound))))&7u;
    static constexpr std::uint8_t spread[8]={0,1,4,5,16,17,20,21};
    return spread[positive]|(std::uint32_t(spread[negative])<<1u);
}
} // namespace b10or::geometry::math
