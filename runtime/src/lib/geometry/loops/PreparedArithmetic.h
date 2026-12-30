#pragma once

// Batch-local SSE2 arithmetic with statically proved, normalized operands.
// No model/pose cache, GPU API, persistent register cache or approximate math.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "geometry/loops/NativeBatchMath.h"
#include <cstdio>

namespace b10or::geometry::algorithms {
inline bool preparedArithmeticEnabledV42() noexcept {
    return true;
}

template<bool Prepared,math::Arithmetic Kind,unsigned Mask,bool NeedMac,
         bool LeftReady,bool RightReady,bool AccReady>
inline math::ArithmeticResult calculatePreparedV42(
        math::Vector rawLeft,math::Vector rawRight,math::Vector rawAcc,bool publish=true) noexcept {
    if constexpr(!Prepared) {
        if constexpr(NeedMac) {
            if(publish)return math::calculate<Kind,Mask,true>(rawLeft,rawRight,rawAcc);
        }
        return math::calculate<Kind,Mask,false>(rawLeft,rawRight,rawAcc);
    } else {
        static_assert(Mask<16);
        constexpr bool cross=Kind==math::Arithmetic::CrossMultiply || Kind==math::Arithmetic::CrossSubtract;
        constexpr bool sum=Kind==math::Arithmetic::MultiplyAdd || Kind==math::Arithmetic::MultiplySubtract || Kind==math::Arithmetic::CrossSubtract;
        constexpr bool subtractProduct=Kind==math::Arithmetic::MultiplySubtract || Kind==math::Arithmetic::CrossSubtract;
        // Readiness is a proof about all four raw lanes, never a magnitude
        // heuristic. Immutable matrix aliases are normalized once per batch.
        auto left=LeftReady?rawLeft:math::normalize(rawLeft);
        auto right=RightReady?rawRight:math::normalize(rawRight);
        auto acc=AccReady?rawAcc:math::normalize(rawAcc);
        if constexpr(cross){left=_mm_shuffle_ps(left,left,_MM_SHUFFLE(3,0,2,1));right=_mm_shuffle_ps(right,right,_MM_SHUFFLE(3,1,0,2));}
        math::Vector value,productValue=_mm_setzero_ps();
        if constexpr(Kind==math::Arithmetic::Add)value=_mm_add_ps(left,right);
        else if constexpr(Kind==math::Arithmetic::Subtract)value=_mm_sub_ps(left,right);
        else {value=math::separateProduct(left,right);productValue=value;if constexpr(sum)value=subtractProduct?_mm_sub_ps(acc,value):_mm_add_ps(acc,value);}
        if constexpr(cross)value=math::merge<1>(value,_mm_setzero_ps());
        const auto zero=_mm_setzero_ps();
        const auto normal=math::ordinaryExponent(value);
        const auto productZero=_mm_or_ps(_mm_cmpeq_ps(left,zero),_mm_cmpeq_ps(right,zero));
        math::Vector exactZero;
        if constexpr(Kind==math::Arithmetic::Add)exactZero=_mm_cmpeq_ps(left,_mm_sub_ps(zero,right));
        else if constexpr(Kind==math::Arithmetic::Subtract)exactZero=_mm_cmpeq_ps(left,right);
        else if constexpr(sum)exactZero=_mm_and_ps(productZero,_mm_cmpeq_ps(acc,zero));
        else exactZero=productZero;
        if constexpr(cross)exactZero=_mm_or_ps(exactZero,_mm_castsi128_ps(_mm_set_epi32(-1,0,0,0)));
        constexpr unsigned selected=((Mask&8)>>3)|((Mask&4)>>1)|((Mask&2)<<1)|((Mask&1)<<3);
        // PX21 V47: mesma prova por lane, com uma unica extracao de mascara.
        auto safeLanes=_mm_or_ps(normal,exactZero);
        if constexpr(sum)safeLanes=_mm_and_ps(safeLanes,_mm_or_ps(math::ordinaryExponent(productValue),productZero));
        const unsigned safe=unsigned(_mm_movemask_ps(safeLanes));
        // Reuse the V40/V41 guard and exact per-lane normalization, including
        // the ordinary lanes of a mixed result. No second product/guard is
        // executed on the exceptional path. The generation test binds this
        // tail to the exact reference arithmetic source.
        math::ArithmeticResult out{value,0};
        // The existing guard proves each lane independently. Keep its ordinary
        // lanes even when a different selected lane needs exact normalization.
        // There is no new magnitude threshold or change to multiply/add rounding.
        const unsigned exceptional=selected&~safe;
        if(!exceptional){
            // Leave the common all-ordinary path unchanged; the mixed-lane mask
            // and its extra lookup are needed only on the exceptional path.
            if constexpr(NeedMac)if(publish){
                static constexpr std::uint8_t reverse[16]={0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15};
                out.mac=(reverse[unsigned(_mm_movemask_ps(_mm_cmpeq_ps(value,zero)))]&Mask)|
                    ((reverse[unsigned(_mm_movemask_ps(value))]&Mask)<<4u);
            }
            return out;
        }
        if constexpr(NeedMac)if(publish){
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
            if constexpr(Kind==math::Arithmetic::Add)exact=x+y;
            else if constexpr(Kind==math::Arithmetic::Subtract)exact=x-y;
            else if constexpr(sum)exact=subtractProduct?static_cast<long double>(c[lane])-static_cast<long double>(product):static_cast<long double>(c[lane])+static_cast<long double>(product);
            else exact=product;
            if constexpr(cross)if(lane==3)exact=0.0L;
            const auto flags=math::normalizeExact(v[lane],exact);
            if constexpr(NeedMac)if(publish)out.mac|=std::uint32_t(spread[flags])<<(3u-lane);
        }
        out.value=_mm_load_ps(v);return out;
    }
}

// PX21 V48: guarda adiada por vertice. Um laco calcula o vertice inteiro sem
// normalizar entradas e sem desviar a cada operacao; cada operacao so acumula
// num vetor as lanes selecionadas que NAO seriam o caminho comum de hoje
// (entrada que a normalizacao alteraria, ou resultado fora da faixa segura).
// Se nada acumulou, todas as entradas eram identicas as normalizadas e todas
// as lanes tomaram o caminho comum: valor e MAC sao bit a bit os da V47. Se
// acumulou, o chamador refaz o vertice com calculatePreparedV42 (exato).
// V50: DESLIGADA por padrao. Teste PX21_V48_TEST-20261026-080307 contra
// PX21_V47_TEST-20261025-235842 (mesmos ~58 vertices por chamada): 0x0A68 foi
// de 5197 para 8587 ns por amostra (+65%), replays 9,3%; os demais lacos nao
// mudaram. PX21_GEOMETRY_DEFERRED_GUARD_V48=1 religa para comparacao.
inline bool deferredGuardEnabledV48() noexcept {
    return false;
}

// normalize(x)==x bit a bit, por lane, exatamente quando o expoente e 1..254
// ou o valor e +0/-0. Prova exaustiva em verificacoes_v48/prova_guarda_adiada.py.
inline math::Vector unchangedByNormalizeV48(math::Vector value) noexcept {
    const auto bits=_mm_castps_si128(value);
    const auto exponent=_mm_and_si128(bits,_mm_set1_epi32(0x7f800000));
    const auto biased=_mm_add_epi32(exponent,_mm_set1_epi32(0x7f800000));
    const auto ordinary=_mm_cmpgt_epi32(_mm_set1_epi32(-0x01000000),biased);
    const auto zero=_mm_cmpeq_epi32(_mm_and_si128(bits,_mm_set1_epi32(0x7fffffff)),_mm_setzero_si128());
    return _mm_castsi128_ps(_mm_or_si128(ordinary,zero));
}

template<bool Fast,bool Prepared,math::Arithmetic Kind,unsigned Mask,bool NeedMac,
         bool LeftReady,bool RightReady,bool AccReady>
inline math::ArithmeticResult calculateDeferredV48(math::Vector& unsafe,
        math::Vector rawLeft,math::Vector rawRight,math::Vector rawAcc,bool publish=true) noexcept {
    if constexpr(!Fast) {
        return calculatePreparedV42<Prepared,Kind,Mask,NeedMac,LeftReady,RightReady,AccReady>(rawLeft,rawRight,rawAcc,publish);
    } else {
        static_assert(Mask<16);
        constexpr bool cross=Kind==math::Arithmetic::CrossMultiply || Kind==math::Arithmetic::CrossSubtract;
        constexpr bool sum=Kind==math::Arithmetic::MultiplyAdd || Kind==math::Arithmetic::MultiplySubtract || Kind==math::Arithmetic::CrossSubtract;
        constexpr bool subtractProduct=Kind==math::Arithmetic::MultiplySubtract || Kind==math::Arithmetic::CrossSubtract;
        // Sem Prepared a V42 normaliza todos os operandos; a prontidao so vale com Prepared.
        constexpr bool leftReady=Prepared && LeftReady,rightReady=Prepared && RightReady,accReady=Prepared && AccReady;
        auto left=rawLeft,right=rawRight;const auto acc=rawAcc;
        if constexpr(cross){left=_mm_shuffle_ps(left,left,_MM_SHUFFLE(3,0,2,1));right=_mm_shuffle_ps(right,right,_MM_SHUFFLE(3,1,0,2));}
        // A normalizacao e por lane e comuta com o embaralhamento; a prova
        // usa as lanes realmente consumidas por cada lane do resultado.
        auto inputs=_mm_castsi128_ps(_mm_set1_epi32(-1));
        if constexpr(!leftReady)inputs=_mm_and_ps(inputs,unchangedByNormalizeV48(left));
        if constexpr(!rightReady)inputs=_mm_and_ps(inputs,unchangedByNormalizeV48(right));
        if constexpr(sum && !accReady)inputs=_mm_and_ps(inputs,unchangedByNormalizeV48(acc));
        math::Vector value,productValue=_mm_setzero_ps();
        if constexpr(Kind==math::Arithmetic::Add)value=_mm_add_ps(left,right);
        else if constexpr(Kind==math::Arithmetic::Subtract)value=_mm_sub_ps(left,right);
        else {value=math::separateProduct(left,right);productValue=value;if constexpr(sum)value=subtractProduct?_mm_sub_ps(acc,value):_mm_add_ps(acc,value);}
        if constexpr(cross)value=math::merge<1>(value,_mm_setzero_ps());
        const auto zero=_mm_setzero_ps();
        const auto normal=math::ordinaryExponent(value);
        const auto productZero=_mm_or_ps(_mm_cmpeq_ps(left,zero),_mm_cmpeq_ps(right,zero));
        math::Vector exactZero;
        if constexpr(Kind==math::Arithmetic::Add)exactZero=_mm_cmpeq_ps(left,_mm_sub_ps(zero,right));
        else if constexpr(Kind==math::Arithmetic::Subtract)exactZero=_mm_cmpeq_ps(left,right);
        else if constexpr(sum)exactZero=_mm_and_ps(productZero,_mm_cmpeq_ps(acc,zero));
        else exactZero=productZero;
        if constexpr(cross)exactZero=_mm_or_ps(exactZero,_mm_castsi128_ps(_mm_set_epi32(-1,0,0,0)));
        auto safeLanes=_mm_or_ps(normal,exactZero);
        if constexpr(sum)safeLanes=_mm_and_ps(safeLanes,_mm_or_ps(math::ordinaryExponent(productValue),productZero));
        const auto selected=_mm_castsi128_ps(_mm_set_epi32(
            Mask&1?-1:0,Mask&2?-1:0,Mask&4?-1:0,Mask&8?-1:0));
        unsafe=_mm_or_ps(unsafe,_mm_andnot_ps(_mm_and_ps(safeLanes,inputs),selected));
        math::ArithmeticResult out{value,0};
        // Mesmo MAC do caminho comum da V42/V47; so e usado se unsafe ficar zero.
        if constexpr(NeedMac)if(publish){
            static constexpr std::uint8_t reverse[16]={0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15};
            out.mac=(reverse[unsigned(_mm_movemask_ps(_mm_cmpeq_ps(value,zero)))]&Mask)|
                ((reverse[unsigned(_mm_movemask_ps(value))]&Mask)<<4u);
        }
        return out;
    }
}

template<unsigned Address>
inline void recordDeferredBatchV48(unsigned items,unsigned replays) noexcept {
    return;
    
}

template<unsigned Address>
inline void recordPreparedBatchV42(unsigned count,bool prepared) noexcept {
    return;
    
}
} // namespace b10or::geometry::algorithms
