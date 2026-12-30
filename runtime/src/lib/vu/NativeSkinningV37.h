#pragma once
// Native CPU skinning leaves. Input matrices/data are read for this call only.
// There is no instruction decode, virtual-cycle loop or per-node queue here.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/ps2_vu1.h"
#include "geometry/VectorMath.h"
#include <cfenv>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include <cstdlib>
#include <cstring>
#include <cstdio>

namespace b10or::vector::skinning {
namespace math=b10or::geometry::math;
inline std::uint32_t fold(std::uint32_t mac) noexcept {
    return (mac&15u?1u:0u)|(mac&240u?2u:0u)|(mac&3840u?4u:0u)|(mac&61440u?8u:0u);
}
struct Flags {
    std::uint32_t mac,status;
    void record(std::uint32_t next,std::uint32_t extra) noexcept {
        mac=next;const auto current=fold(next);
        status=(status&0xff0u)|current|((current|extra)<<6u);
    }
};
// PX21 V80ou (etapa 17/18): as flags MAC/STATUS que o skinning calculava a cada operacao NUNCA sao observadas: o EE so le vi7,
// vi28 e vi29 com CFC2 (nunca vi16/vi17/vi18) e nenhum microprograma da VU0 usa FMAND/FMEQ/FMOR/FSAND/FSOR/FSEQ/FCAND/FCEQ
// (V65 e conferencia de 28/11). Sem elas (padrao), so os VALORES sao calculados, com a MESMA normalizacao exata dos casos
// excepcionais (que muda o valor); as flags do contexto ficam como entraram. PX21_SKIN_FLAGS=1 volta a calcular (diagnostico).
// V80ox (etapa 17): a chave lida uma vez na partida (variavel inline sem guarda), para a checagem embutida custar so um byte.
#if defined(__GNUC__) || defined(__clang__)
#define PX21_SKIN_EMBUTIDA __attribute__((always_inline))
#define PX21_SKIN_FORA __attribute__((noinline,cold))
#define PX21_SKIN_RARO(x) __builtin_expect(!!(x),0)
#else
#define PX21_SKIN_EMBUTIDA
#define PX21_SKIN_FORA
#define PX21_SKIN_RARO(x) (x)
#endif
inline const bool kSkinFlagsV80ox=false;
inline bool skinFlagsV80ou() noexcept { return kSkinFlagsV80ox; }
template<bool Accumulate>
PX21_SKIN_FORA math::Vector multiplyExcepcionalV80ox(math::Vector left,math::Vector right,math::Vector acc) noexcept;
// V80ox (etapa 17): o caminho comum e embutido em cada folha (antes era uma chamada por operacao, ~12% da thread do jogo);
// o compilador tambem passa a reaproveitar o normalize das mesmas entradas. A conta e a mesma, na mesma ordem (o produto
// continua separado da soma pela barreira do separateProduct): resultado igual bit a bit.
template<bool Accumulate>
PX21_SKIN_EMBUTIDA inline math::Vector multiplySemFlags(math::Vector left,math::Vector right,math::Vector acc) noexcept {
    const auto a=math::normalize(left),b=math::normalize(right);
    const auto product=math::separateProduct(a,b);
    const auto c=math::normalize(acc);
    const auto value=Accumulate?_mm_add_ps(c,product):product;
    const auto zero=_mm_setzero_ps();
    const auto normal=[](math::Vector v) {
        const auto exponent=_mm_and_si128(_mm_castps_si128(v),_mm_set1_epi32(0x7f800000));
        return _mm_castsi128_ps(_mm_and_si128(_mm_cmpgt_epi32(exponent,_mm_set1_epi32(0x00800000)),_mm_cmpgt_epi32(_mm_set1_epi32(0x7f000000),exponent)));
    };
    const auto productZero=_mm_or_ps(_mm_cmpeq_ps(a,zero),_mm_cmpeq_ps(b,zero));
    const auto exactZero=Accumulate?_mm_and_ps(productZero,_mm_cmpeq_ps(c,zero)):productZero;
    unsigned safe=unsigned(_mm_movemask_ps(_mm_or_ps(normal(value),exactZero)));
    if constexpr(Accumulate)safe&=unsigned(_mm_movemask_ps(_mm_or_ps(normal(product),productZero)));
    if((safe&7u)==7u)return value;
    return multiplyExcepcionalV80ox<Accumulate>(left,right,acc); // V80ox: caso raro fora da linha
}
template<bool Accumulate>
PX21_SKIN_FORA math::Vector multiplyExcepcionalV80ox(math::Vector left,math::Vector right,math::Vector acc) noexcept {
    constexpr auto kind=Accumulate?math::Arithmetic::MultiplyAdd:math::Arithmetic::Multiply;
    // caso excepcional (raro): a conta exata usa long double (x87). Sem o fesetround da chamada, o x87 recebe o arredondamento
    // para zero so aqui, como antes (e volta ao que estava).
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    struct X87Zero { std::uint16_t cw; X87Zero(){ __asm__ volatile("fnstcw %0":"=m"(cw)); std::uint16_t n=std::uint16_t((cw&~0x0C00u)|0x0C00u); __asm__ volatile("fldcw %0"::"m"(n)); } ~X87Zero(){ __asm__ volatile("fldcw %0"::"m"(cw)); } } rz;
#else
    struct FeZero { int m; FeZero():m(std::fegetround()){ std::fesetround(FE_TOWARDZERO); } ~FeZero(){ std::fesetround(m); } } rz;
#endif
    return math::calculate<kind,14,false>(left,right,acc).value; // mesma normalizacao exata do valor, sem MAC
}
template<bool Accumulate>
PX21_SKIN_FORA math::Vector multiplyComFlagsV80ox(math::Vector left,math::Vector right,math::Vector acc,Flags&flags) noexcept;
template<bool Accumulate>
PX21_SKIN_EMBUTIDA inline math::Vector multiply(math::Vector left,math::Vector right,math::Vector acc,Flags&flags) noexcept {
    if(!PX21_SKIN_RARO(skinFlagsV80ou()))return multiplySemFlags<Accumulate>(left,right,acc); // V80ou
    return multiplyComFlagsV80ox<Accumulate>(left,right,acc,flags); // V80ox: diagnostico PX21_SKIN_FLAGS=1, fora da linha
}
template<bool Accumulate>
PX21_SKIN_FORA math::Vector multiplyComFlagsV80ox(math::Vector left,math::Vector right,math::Vector acc,Flags&flags) noexcept {
    // Keep multiply and add separate; FMA must not change the existing results.
    constexpr auto kind=Accumulate?math::Arithmetic::MultiplyAdd:math::Arithmetic::Multiply;
    const auto a=math::normalize(left),b=math::normalize(right);
    const auto product=math::separateProduct(a,b);
    const auto c=math::normalize(acc);
    const auto value=Accumulate?_mm_add_ps(c,product):product;
    const auto zero=_mm_setzero_ps();
    const auto normal=[](math::Vector v) {
        const auto exponent=_mm_and_si128(_mm_castps_si128(v),_mm_set1_epi32(0x7f800000));
        return _mm_castsi128_ps(_mm_and_si128(_mm_cmpgt_epi32(exponent,_mm_set1_epi32(0x00800000)),_mm_cmpgt_epi32(_mm_set1_epi32(0x7f000000),exponent)));
    };
    const auto productZero=_mm_or_ps(_mm_cmpeq_ps(a,zero),_mm_cmpeq_ps(b,zero));
    const auto exactZero=Accumulate?_mm_and_ps(productZero,_mm_cmpeq_ps(c,zero)):productZero;
    unsigned safe=unsigned(_mm_movemask_ps(_mm_or_ps(normal(value),exactZero)));
    if constexpr(Accumulate)safe&=unsigned(_mm_movemask_ps(_mm_or_ps(normal(product),productZero)));
    if((safe&7u)==7u) {
        // The existing VU fast guard proves Z/S/U/O for selected XYZ lanes.
        // Share one product between numerical output and product sticky flags.
        static constexpr std::uint8_t reverse[16]={0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15};
        const auto mac=(reverse[unsigned(_mm_movemask_ps(_mm_cmpeq_ps(value,zero)))]&14u)|((reverse[unsigned(_mm_movemask_ps(value))]&14u)<<4u);
        std::uint32_t sticky=0;
        if constexpr(Accumulate)sticky=(unsigned(_mm_movemask_ps(product))&7u?2u:0u)|(unsigned(_mm_movemask_ps(productZero))&7u?1u:0u);
        flags.record(mac,sticky);return value;
    }
    // Exceptional magnitudes retain the already established exact normalizer.
    const auto result=math::calculate<kind,14,true>(left,right,acc);
    std::uint32_t sticky=0;
    if constexpr(Accumulate)sticky=fold(math::calculate<math::Arithmetic::Multiply,14,true>(left,right,acc).mac);
    flags.record(result.mac,sticky);return result.value;
}
inline math::Vector load(const std::uint8_t* data,std::int32_t base,std::int32_t offset) noexcept {
    const auto address=(std::uint32_t(base+offset)*16u)&4095u;
    return _mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data+address)));
}
// PX21 V64: total de chamadas atendidas pelas folhas nativas (diagnostico da VU0
// em PS2Runtime::executeVU0Microprogram: chamada nao contada = executor generico).
inline std::uint64_t& nativeCallsV64() noexcept {static thread_local std::uint64_t calls=0;return calls;}
// PX21 V80oy: sem o interpretador da VU0 as folhas sao o unico caminho do skinning: PX21_NATIVE_SKINNING_V37=0 saiu.
constexpr bool enabled() noexcept { return true; }
inline void skin_0000(VU1State& state,float (*vf)[4],const std::uint8_t* data) noexcept { // V80ow: registros VF por ponteiro (os do EE, sem copia)
Flags flags{state.mac,state.status};
const auto input10=_mm_loadu_ps(vf[10]);
const auto input11=_mm_loadu_ps(vf[11]);
const auto input12=_mm_loadu_ps(vf[12]);
const auto input13=_mm_loadu_ps(vf[13]);
const auto inputInteger1=std::int32_t(std::int16_t(state.vi[1]));
// Source 0x0000: operands are SSA values; no instruction scheduler is entered.
const auto loaded0=load(data,inputInteger1, 0);
const auto value10_0_lower=math::merge<15>(input10,loaded0);
// Source 0x0008: operands are SSA values; no instruction scheduler is entered.
const auto loaded1=load(data,inputInteger1, 1);
const auto value11_1_lower=math::merge<15>(input11,loaded1);
// Source 0x0010: operands are SSA values; no instruction scheduler is entered.
const auto loaded2=load(data,inputInteger1, 2);
const auto value12_2_lower=math::merge<15>(input12,loaded2);
// Source 0x0018: operands are SSA values; no instruction scheduler is entered.
const auto loaded3=load(data,inputInteger1, 3);
const auto value13_3_lower=math::merge<15>(input13,loaded3);
// Source 0x0020: operands are SSA values; no instruction scheduler is entered.
// Source 0x0028: operands are SSA values; no instruction scheduler is entered.
// Source 0x0030: operands are SSA values; no instruction scheduler is entered.
_mm_storeu_ps(vf[10],value10_0_lower);
_mm_storeu_ps(vf[11],value11_1_lower);
_mm_storeu_ps(vf[12],value12_2_lower);
_mm_storeu_ps(vf[13],value13_3_lower);
state.mac=flags.mac;state.status=flags.status;state.pc=0x0038u;state.cycles=7u;
state.ebit=false;state.haltAfterDelaySlot=false;state.branchPending=false;state.branchTarget=0;state.branchDelay=0;
state.stoppedByD=false;state.stoppedByT=false;
}
inline void skin_0038(VU1State& state,float (*vf)[4],const std::uint8_t* data) noexcept { // V80ow: registros VF por ponteiro (os do EE, sem copia)
const auto inputAcc=_mm_loadu_ps(state.acc);Flags flags{state.mac,state.status};
const auto input1=_mm_loadu_ps(vf[1]);
const auto input2=_mm_loadu_ps(vf[2]);
const auto input3=_mm_loadu_ps(vf[3]);
const auto input7=_mm_loadu_ps(vf[7]);
const auto input8=_mm_loadu_ps(vf[8]);
const auto input9=_mm_loadu_ps(vf[9]);
const auto input10=_mm_loadu_ps(vf[10]);
const auto input11=_mm_loadu_ps(vf[11]);
const auto input12=_mm_loadu_ps(vf[12]);
const auto input13=_mm_loadu_ps(vf[13]);
const auto input14=_mm_loadu_ps(vf[14]);
const auto input15=_mm_loadu_ps(vf[15]);
const auto input16=_mm_loadu_ps(vf[16]);
const auto input17=_mm_loadu_ps(vf[17]);
const auto input18=_mm_loadu_ps(vf[18]);
const auto input19=_mm_loadu_ps(vf[19]);
const auto input22=_mm_loadu_ps(vf[22]);
const auto input23=_mm_loadu_ps(vf[23]);
const auto input24=_mm_loadu_ps(vf[24]);
const auto input25=_mm_loadu_ps(vf[25]);
const auto input26=_mm_loadu_ps(vf[26]);
const auto input27=_mm_loadu_ps(vf[27]);
const auto input28=_mm_loadu_ps(vf[28]);
const auto inputInteger2=std::int32_t(std::int16_t(state.vi[2]));
const auto inputInteger3=std::int32_t(std::int16_t(state.vi[3]));
// Source 0x0038: operands are SSA values; no instruction scheduler is entered.
const auto value2_0_upper=math::merge<14>(input2,math::toFloat<12>(input2));
// Source 0x0040: operands are SSA values; no instruction scheduler is entered.
const auto product1=multiply<false>(input10,math::broadcast<0>(input1),inputAcc,flags);
const auto accumulator1=math::merge<14>(inputAcc,product1);
// Source 0x0048: operands are SSA values; no instruction scheduler is entered.
const auto product2=multiply<true>(input11,math::broadcast<1>(input1),accumulator1,flags);
const auto accumulator2=math::merge<14>(accumulator1,product2);
// Source 0x0050: operands are SSA values; no instruction scheduler is entered.
const auto product3=multiply<true>(input12,math::broadcast<2>(input1),accumulator2,flags);
const auto accumulator3=math::merge<14>(accumulator2,product3);
// Source 0x0058: operands are SSA values; no instruction scheduler is entered.
const auto product4=multiply<true>(input13,math::broadcast<3>(_mm_setr_ps(0,0,0,1)),accumulator3,flags);
const auto value7_4_upper=math::merge<14>(input7,product4);
// Source 0x0060: operands are SSA values; no instruction scheduler is entered.
const auto product5=multiply<false>(input10,math::broadcast<0>(value2_0_upper),accumulator3,flags);
const auto accumulator5=math::merge<14>(accumulator3,product5);
const auto loaded5=load(data,inputInteger2, 0);
const auto value22_5_lower=math::merge<15>(input22,loaded5);
// Source 0x0068: operands are SSA values; no instruction scheduler is entered.
const auto product6=multiply<true>(input11,math::broadcast<1>(value2_0_upper),accumulator5,flags);
const auto accumulator6=math::merge<14>(accumulator5,product6);
const auto loaded6=load(data,inputInteger2, 1);
const auto value23_6_lower=math::merge<15>(input23,loaded6);
// Source 0x0070: operands are SSA values; no instruction scheduler is entered.
const auto product7=multiply<true>(input12,math::broadcast<2>(value2_0_upper),accumulator6,flags);
const auto loaded7=load(data,inputInteger2, 2);
const auto value24_7_lower=math::merge<15>(input24,loaded7);
const auto value26_7_upper=math::merge<14>(input26,product7);
// Source 0x0078: operands are SSA values; no instruction scheduler is entered.
const auto loaded8=load(data,inputInteger2, 3);
const auto value25_8_lower=math::merge<15>(input25,loaded8);
const auto value3_8_upper=math::merge<14>(input3,math::toFloat<12>(input3));
// Source 0x0080: operands are SSA values; no instruction scheduler is entered.
const auto product9=multiply<false>(value22_5_lower,math::broadcast<0>(value2_0_upper),accumulator6,flags);
const auto accumulator9=math::merge<14>(accumulator6,product9);
// Source 0x0088: operands are SSA values; no instruction scheduler is entered.
const auto product10=multiply<true>(value23_6_lower,math::broadcast<1>(value2_0_upper),accumulator9,flags);
const auto accumulator10=math::merge<14>(accumulator9,product10);
// Source 0x0090: operands are SSA values; no instruction scheduler is entered.
const auto product11=multiply<true>(value24_7_lower,math::broadcast<2>(value2_0_upper),accumulator10,flags);
const auto value27_11_upper=math::merge<14>(input27,product11);
// Source 0x0098: operands are SSA values; no instruction scheduler is entered.
const auto product12=multiply<false>(value22_5_lower,math::broadcast<0>(input1),accumulator10,flags);
const auto accumulator12=math::merge<14>(accumulator10,product12);
const auto loaded12=load(data,inputInteger3, 0);
const auto value22_12_lower=math::merge<15>(value22_5_lower,loaded12);
// Source 0x00a0: operands are SSA values; no instruction scheduler is entered.
const auto product13=multiply<true>(value23_6_lower,math::broadcast<1>(input1),accumulator12,flags);
const auto accumulator13=math::merge<14>(accumulator12,product13);
const auto loaded13=load(data,inputInteger3, 1);
const auto value23_13_lower=math::merge<15>(value23_6_lower,loaded13);
// Source 0x00a8: operands are SSA values; no instruction scheduler is entered.
const auto product14=multiply<true>(value24_7_lower,math::broadcast<2>(input1),accumulator13,flags);
const auto accumulator14=math::merge<14>(accumulator13,product14);
const auto loaded14=load(data,inputInteger3, 2);
const auto value24_14_lower=math::merge<15>(value24_7_lower,loaded14);
// Source 0x00b0: operands are SSA values; no instruction scheduler is entered.
const auto product15=multiply<true>(value25_8_lower,math::broadcast<3>(_mm_setr_ps(0,0,0,1)),accumulator14,flags);
const auto loaded15=load(data,inputInteger3, 3);
const auto value25_15_lower=math::merge<15>(value25_8_lower,loaded15);
const auto value8_15_upper=math::merge<14>(input8,product15);
// Source 0x00b8: operands are SSA values; no instruction scheduler is entered.
const auto product16=multiply<false>(value22_12_lower,math::broadcast<0>(value2_0_upper),accumulator14,flags);
const auto accumulator16=math::merge<14>(accumulator14,product16);
// Source 0x00c0: operands are SSA values; no instruction scheduler is entered.
const auto product17=multiply<true>(value23_13_lower,math::broadcast<1>(value2_0_upper),accumulator16,flags);
const auto accumulator17=math::merge<14>(accumulator16,product17);
// Source 0x00c8: operands are SSA values; no instruction scheduler is entered.
const auto product18=multiply<true>(value24_14_lower,math::broadcast<2>(value2_0_upper),accumulator17,flags);
const auto value28_18_upper=math::merge<14>(input28,product18);
// Source 0x00d0: operands are SSA values; no instruction scheduler is entered.
const auto product19=multiply<false>(value22_12_lower,math::broadcast<0>(input1),accumulator17,flags);
const auto accumulator19=math::merge<14>(accumulator17,product19);
const auto integer4_19=std::int32_t(std::int16_t(math::componentBits(input1,3)));
// Source 0x00d8: operands are SSA values; no instruction scheduler is entered.
const auto product20=multiply<true>(value23_13_lower,math::broadcast<1>(input1),accumulator19,flags);
const auto accumulator20=math::merge<14>(accumulator19,product20);
const auto integer5_20=std::int32_t(std::int16_t(math::componentBits(value2_0_upper,3)));
// Source 0x00e0: operands are SSA values; no instruction scheduler is entered.
const auto product21=multiply<true>(value24_14_lower,math::broadcast<2>(input1),accumulator20,flags);
const auto accumulator21=math::merge<14>(accumulator20,product21);
const auto integer6_21=std::int32_t(std::int16_t(math::componentBits(value3_8_upper,3)));
// Source 0x00e8: operands are SSA values; no instruction scheduler is entered.
const auto product22=multiply<true>(value25_15_lower,math::broadcast<3>(_mm_setr_ps(0,0,0,1)),accumulator21,flags);
const auto value9_22_upper=math::merge<14>(input9,product22);
// Source 0x00f0: operands are SSA values; no instruction scheduler is entered.
const auto product23=multiply<false>(value26_7_upper,math::broadcast<0>(value3_8_upper),accumulator21,flags);
const auto accumulator23=math::merge<14>(accumulator21,product23);
// Source 0x00f8: operands are SSA values; no instruction scheduler is entered.
const auto product24=multiply<true>(value27_11_upper,math::broadcast<1>(value3_8_upper),accumulator23,flags);
const auto accumulator24=math::merge<14>(accumulator23,product24);
// Source 0x0100: operands are SSA values; no instruction scheduler is entered.
const auto product25=multiply<true>(value28_18_upper,math::broadcast<2>(value3_8_upper),accumulator24,flags);
const auto value2_25_upper=math::merge<14>(value2_0_upper,product25);
// Source 0x0108: operands are SSA values; no instruction scheduler is entered.
const auto product26=multiply<false>(value7_4_upper,math::broadcast<0>(value3_8_upper),accumulator24,flags);
const auto accumulator26=math::merge<14>(accumulator24,product26);
const auto loaded26=load(data,integer4_19, 0);
const auto value14_26_lower=math::merge<15>(input14,loaded26);
// Source 0x0110: operands are SSA values; no instruction scheduler is entered.
const auto product27=multiply<true>(value8_15_upper,math::broadcast<1>(value3_8_upper),accumulator26,flags);
const auto accumulator27=math::merge<14>(accumulator26,product27);
const auto loaded27=load(data,integer4_19, 1);
const auto value15_27_lower=math::merge<15>(input15,loaded27);
// Source 0x0118: operands are SSA values; no instruction scheduler is entered.
const auto loaded28=load(data,integer4_19, 2);
const auto value16_28_lower=math::merge<15>(input16,loaded28);
const auto value18_28_upper=math::merge<15>(input18,math::toInteger<4>(value2_25_upper));
// Source 0x0120: operands are SSA values; no instruction scheduler is entered.
const auto product29=multiply<true>(value9_22_upper,math::broadcast<2>(value3_8_upper),accumulator27,flags);
const auto loaded29=load(data,integer4_19, 3);
const auto value17_29_lower=math::merge<15>(input17,loaded29);
const auto value19_29_upper=math::merge<14>(input19,product29);
// Source 0x0128: operands are SSA values; no instruction scheduler is entered.
// Source 0x0130: operands are SSA values; no instruction scheduler is entered.
// Source 0x0138: operands are SSA values; no instruction scheduler is entered.
_mm_storeu_ps(vf[2],value2_25_upper);
_mm_storeu_ps(vf[3],value3_8_upper);
_mm_storeu_ps(vf[7],value7_4_upper);
_mm_storeu_ps(vf[8],value8_15_upper);
_mm_storeu_ps(vf[9],value9_22_upper);
_mm_storeu_ps(vf[14],value14_26_lower);
_mm_storeu_ps(vf[15],value15_27_lower);
_mm_storeu_ps(vf[16],value16_28_lower);
_mm_storeu_ps(vf[17],value17_29_lower);
_mm_storeu_ps(vf[18],value18_28_upper);
_mm_storeu_ps(vf[19],value19_29_upper);
_mm_storeu_ps(vf[22],value22_12_lower);
_mm_storeu_ps(vf[23],value23_13_lower);
_mm_storeu_ps(vf[24],value24_14_lower);
_mm_storeu_ps(vf[25],value25_15_lower);
_mm_storeu_ps(vf[26],value26_7_upper);
_mm_storeu_ps(vf[27],value27_11_upper);
_mm_storeu_ps(vf[28],value28_18_upper);
state.vi[4]=integer4_19;
state.vi[5]=integer5_20;
state.vi[6]=integer6_21;
_mm_storeu_ps(state.acc,accumulator27);
state.mac=flags.mac;state.status=flags.status;state.pc=0x0140u;state.cycles=34u;
state.ebit=false;state.haltAfterDelaySlot=false;state.branchPending=false;state.branchTarget=0;state.branchDelay=0;
state.stoppedByD=false;state.stoppedByT=false;
}
inline void skin_0140(VU1State& state,float (*vf)[4],const std::uint8_t* data) noexcept { // V80ow: registros VF por ponteiro (os do EE, sem copia)
const auto inputAcc=_mm_loadu_ps(state.acc);Flags flags{state.mac,state.status};
const auto input4=_mm_loadu_ps(vf[4]);
const auto input5=_mm_loadu_ps(vf[5]);
const auto input6=_mm_loadu_ps(vf[6]);
const auto input7=_mm_loadu_ps(vf[7]);
const auto input8=_mm_loadu_ps(vf[8]);
const auto input9=_mm_loadu_ps(vf[9]);
const auto input10=_mm_loadu_ps(vf[10]);
const auto input11=_mm_loadu_ps(vf[11]);
const auto input12=_mm_loadu_ps(vf[12]);
const auto input13=_mm_loadu_ps(vf[13]);
const auto input14=_mm_loadu_ps(vf[14]);
const auto input15=_mm_loadu_ps(vf[15]);
const auto input16=_mm_loadu_ps(vf[16]);
const auto input17=_mm_loadu_ps(vf[17]);
const auto input20=_mm_loadu_ps(vf[20]);
const auto input21=_mm_loadu_ps(vf[21]);
const auto input22=_mm_loadu_ps(vf[22]);
const auto input23=_mm_loadu_ps(vf[23]);
const auto input24=_mm_loadu_ps(vf[24]);
const auto input25=_mm_loadu_ps(vf[25]);
const auto input26=_mm_loadu_ps(vf[26]);
const auto input27=_mm_loadu_ps(vf[27]);
const auto input28=_mm_loadu_ps(vf[28]);
const auto inputInteger5=std::int32_t(std::int16_t(state.vi[5]));
const auto inputInteger6=std::int32_t(std::int16_t(state.vi[6]));
// Source 0x0140: operands are SSA values; no instruction scheduler is entered.
const auto value5_0_upper=math::merge<14>(input5,math::toFloat<12>(input5));
// Source 0x0148: operands are SSA values; no instruction scheduler is entered.
const auto product1=multiply<false>(input14,math::broadcast<0>(input4),inputAcc,flags);
const auto accumulator1=math::merge<14>(inputAcc,product1);
// Source 0x0150: operands are SSA values; no instruction scheduler is entered.
const auto product2=multiply<true>(input15,math::broadcast<1>(input4),accumulator1,flags);
const auto accumulator2=math::merge<14>(accumulator1,product2);
// Source 0x0158: operands are SSA values; no instruction scheduler is entered.
const auto product3=multiply<true>(input16,math::broadcast<2>(input4),accumulator2,flags);
const auto accumulator3=math::merge<14>(accumulator2,product3);
// Source 0x0160: operands are SSA values; no instruction scheduler is entered.
const auto product4=multiply<true>(input17,math::broadcast<3>(_mm_setr_ps(0,0,0,1)),accumulator3,flags);
const auto value7_4_upper=math::merge<14>(input7,product4);
// Source 0x0168: operands are SSA values; no instruction scheduler is entered.
const auto product5=multiply<false>(input14,math::broadcast<0>(value5_0_upper),accumulator3,flags);
const auto accumulator5=math::merge<14>(accumulator3,product5);
const auto loaded5=load(data,inputInteger5, 0);
const auto value22_5_lower=math::merge<15>(input22,loaded5);
// Source 0x0170: operands are SSA values; no instruction scheduler is entered.
const auto product6=multiply<true>(input15,math::broadcast<1>(value5_0_upper),accumulator5,flags);
const auto accumulator6=math::merge<14>(accumulator5,product6);
const auto loaded6=load(data,inputInteger5, 1);
const auto value23_6_lower=math::merge<15>(input23,loaded6);
// Source 0x0178: operands are SSA values; no instruction scheduler is entered.
const auto product7=multiply<true>(input16,math::broadcast<2>(value5_0_upper),accumulator6,flags);
const auto loaded7=load(data,inputInteger5, 2);
const auto value24_7_lower=math::merge<15>(input24,loaded7);
const auto value26_7_upper=math::merge<14>(input26,product7);
// Source 0x0180: operands are SSA values; no instruction scheduler is entered.
const auto loaded8=load(data,inputInteger5, 3);
const auto value25_8_lower=math::merge<15>(input25,loaded8);
const auto value6_8_upper=math::merge<14>(input6,math::toFloat<12>(input6));
// Source 0x0188: operands are SSA values; no instruction scheduler is entered.
const auto product9=multiply<false>(value22_5_lower,math::broadcast<0>(value5_0_upper),accumulator6,flags);
const auto accumulator9=math::merge<14>(accumulator6,product9);
// Source 0x0190: operands are SSA values; no instruction scheduler is entered.
const auto product10=multiply<true>(value23_6_lower,math::broadcast<1>(value5_0_upper),accumulator9,flags);
const auto accumulator10=math::merge<14>(accumulator9,product10);
// Source 0x0198: operands are SSA values; no instruction scheduler is entered.
const auto product11=multiply<true>(value24_7_lower,math::broadcast<2>(value5_0_upper),accumulator10,flags);
const auto value27_11_upper=math::merge<14>(input27,product11);
// Source 0x01a0: operands are SSA values; no instruction scheduler is entered.
const auto product12=multiply<false>(value22_5_lower,math::broadcast<0>(input4),accumulator10,flags);
const auto accumulator12=math::merge<14>(accumulator10,product12);
const auto loaded12=load(data,inputInteger6, 0);
const auto value22_12_lower=math::merge<15>(value22_5_lower,loaded12);
// Source 0x01a8: operands are SSA values; no instruction scheduler is entered.
const auto product13=multiply<true>(value23_6_lower,math::broadcast<1>(input4),accumulator12,flags);
const auto accumulator13=math::merge<14>(accumulator12,product13);
const auto loaded13=load(data,inputInteger6, 1);
const auto value23_13_lower=math::merge<15>(value23_6_lower,loaded13);
// Source 0x01b0: operands are SSA values; no instruction scheduler is entered.
const auto product14=multiply<true>(value24_7_lower,math::broadcast<2>(input4),accumulator13,flags);
const auto accumulator14=math::merge<14>(accumulator13,product14);
const auto loaded14=load(data,inputInteger6, 2);
const auto value24_14_lower=math::merge<15>(value24_7_lower,loaded14);
// Source 0x01b8: operands are SSA values; no instruction scheduler is entered.
const auto product15=multiply<true>(value25_8_lower,math::broadcast<3>(_mm_setr_ps(0,0,0,1)),accumulator14,flags);
const auto loaded15=load(data,inputInteger6, 3);
const auto value25_15_lower=math::merge<15>(value25_8_lower,loaded15);
const auto value8_15_upper=math::merge<14>(input8,product15);
// Source 0x01c0: operands are SSA values; no instruction scheduler is entered.
const auto product16=multiply<false>(value22_12_lower,math::broadcast<0>(value5_0_upper),accumulator14,flags);
const auto accumulator16=math::merge<14>(accumulator14,product16);
// Source 0x01c8: operands are SSA values; no instruction scheduler is entered.
const auto product17=multiply<true>(value23_13_lower,math::broadcast<1>(value5_0_upper),accumulator16,flags);
const auto accumulator17=math::merge<14>(accumulator16,product17);
// Source 0x01d0: operands are SSA values; no instruction scheduler is entered.
const auto product18=multiply<true>(value24_14_lower,math::broadcast<2>(value5_0_upper),accumulator17,flags);
const auto value28_18_upper=math::merge<14>(input28,product18);
// Source 0x01d8: operands are SSA values; no instruction scheduler is entered.
const auto product19=multiply<false>(value22_12_lower,math::broadcast<0>(input4),accumulator17,flags);
const auto accumulator19=math::merge<14>(accumulator17,product19);
const auto integer1_19=std::int32_t(std::int16_t(math::componentBits(input4,3)));
// Source 0x01e0: operands are SSA values; no instruction scheduler is entered.
const auto product20=multiply<true>(value23_13_lower,math::broadcast<1>(input4),accumulator19,flags);
const auto accumulator20=math::merge<14>(accumulator19,product20);
const auto integer2_20=std::int32_t(std::int16_t(math::componentBits(value5_0_upper,3)));
// Source 0x01e8: operands are SSA values; no instruction scheduler is entered.
const auto product21=multiply<true>(value24_14_lower,math::broadcast<2>(input4),accumulator20,flags);
const auto accumulator21=math::merge<14>(accumulator20,product21);
const auto integer3_21=std::int32_t(std::int16_t(math::componentBits(value6_8_upper,3)));
// Source 0x01f0: operands are SSA values; no instruction scheduler is entered.
const auto product22=multiply<true>(value25_15_lower,math::broadcast<3>(_mm_setr_ps(0,0,0,1)),accumulator21,flags);
const auto value9_22_upper=math::merge<14>(input9,product22);
// Source 0x01f8: operands are SSA values; no instruction scheduler is entered.
const auto product23=multiply<false>(value26_7_upper,math::broadcast<0>(value6_8_upper),accumulator21,flags);
const auto accumulator23=math::merge<14>(accumulator21,product23);
// Source 0x0200: operands are SSA values; no instruction scheduler is entered.
const auto product24=multiply<true>(value27_11_upper,math::broadcast<1>(value6_8_upper),accumulator23,flags);
const auto accumulator24=math::merge<14>(accumulator23,product24);
// Source 0x0208: operands are SSA values; no instruction scheduler is entered.
const auto product25=multiply<true>(value28_18_upper,math::broadcast<2>(value6_8_upper),accumulator24,flags);
const auto value5_25_upper=math::merge<14>(value5_0_upper,product25);
// Source 0x0210: operands are SSA values; no instruction scheduler is entered.
const auto product26=multiply<false>(value7_4_upper,math::broadcast<0>(value6_8_upper),accumulator24,flags);
const auto accumulator26=math::merge<14>(accumulator24,product26);
const auto loaded26=load(data,integer1_19, 0);
const auto value10_26_lower=math::merge<15>(input10,loaded26);
// Source 0x0218: operands are SSA values; no instruction scheduler is entered.
const auto product27=multiply<true>(value8_15_upper,math::broadcast<1>(value6_8_upper),accumulator26,flags);
const auto accumulator27=math::merge<14>(accumulator26,product27);
const auto loaded27=load(data,integer1_19, 1);
const auto value11_27_lower=math::merge<15>(input11,loaded27);
// Source 0x0220: operands are SSA values; no instruction scheduler is entered.
const auto loaded28=load(data,integer1_19, 2);
const auto value12_28_lower=math::merge<15>(input12,loaded28);
const auto value20_28_upper=math::merge<15>(input20,math::toInteger<4>(value5_25_upper));
// Source 0x0228: operands are SSA values; no instruction scheduler is entered.
const auto product29=multiply<true>(value9_22_upper,math::broadcast<2>(value6_8_upper),accumulator27,flags);
const auto loaded29=load(data,integer1_19, 3);
const auto value13_29_lower=math::merge<15>(input13,loaded29);
const auto value21_29_upper=math::merge<14>(input21,product29);
// Source 0x0230: operands are SSA values; no instruction scheduler is entered.
// Source 0x0238: operands are SSA values; no instruction scheduler is entered.
// Source 0x0240: operands are SSA values; no instruction scheduler is entered.
_mm_storeu_ps(vf[5],value5_25_upper);
_mm_storeu_ps(vf[6],value6_8_upper);
_mm_storeu_ps(vf[7],value7_4_upper);
_mm_storeu_ps(vf[8],value8_15_upper);
_mm_storeu_ps(vf[9],value9_22_upper);
_mm_storeu_ps(vf[10],value10_26_lower);
_mm_storeu_ps(vf[11],value11_27_lower);
_mm_storeu_ps(vf[12],value12_28_lower);
_mm_storeu_ps(vf[13],value13_29_lower);
_mm_storeu_ps(vf[20],value20_28_upper);
_mm_storeu_ps(vf[21],value21_29_upper);
_mm_storeu_ps(vf[22],value22_12_lower);
_mm_storeu_ps(vf[23],value23_13_lower);
_mm_storeu_ps(vf[24],value24_14_lower);
_mm_storeu_ps(vf[25],value25_15_lower);
_mm_storeu_ps(vf[26],value26_7_upper);
_mm_storeu_ps(vf[27],value27_11_upper);
_mm_storeu_ps(vf[28],value28_18_upper);
state.vi[1]=integer1_19;
state.vi[2]=integer2_20;
state.vi[3]=integer3_21;
_mm_storeu_ps(state.acc,accumulator27);
state.mac=flags.mac;state.status=flags.status;state.pc=0x0248u;state.cycles=34u;
state.ebit=false;state.haltAfterDelaySlot=false;state.branchPending=false;state.branchTarget=0;state.branchDelay=0;
state.stoppedByD=false;state.stoppedByT=false;
}
// V80ow (etapa 17): 'vf' = registros VF onde a folha le e grava (padrao: state.vf). O chamador do EE passa os do proprio
// contexto (ctx->vu0_vf, mesmo leiaute de 16 bytes): sem copiar 31 registros na ida e na volta a cada chamada.
inline bool execute(VU1State&state,
                    const std::uint8_t*data,std::uint32_t dataBytes,std::uint32_t budget,float (*vf)[4]=nullptr) noexcept {
    if(!vf)vf=state.vf;
    if(!enabled() || !data || dataBytes!=4096u || state.dBitEnabled || state.tBitEnabled)return false;
    const auto entry=state.pc;
    // PX21 V80un: a folha e escolhida so pela entrada; nao ha mais programa carregado para comparar.
    if(entry!=0x0000u && entry!=0x0038u && entry!=0x0140u)return false;
    if(budget<(entry==0x0000u?7u:34u))return false;
    if(!skinFlagsV80ou()){ // V80ou: sem flags, so a conta SSE precisa do arredondamento para zero (o x87 so no caso excepcional)
        const unsigned csrAntes=_mm_getcsr();
        _mm_setcsr((csrAntes&~0x6000u)|0x6000u);
        switch(entry){
        case 0u:skin_0000(state,vf,data);break;
        case 0x38u:skin_0038(state,vf,data);break;
        case 0x140u:skin_0140(state,vf,data);break;
        }
        _mm_setcsr(csrAntes);
    } else {
    const int rounding=std::fegetround();
    if(rounding<0 || std::fesetround(FE_TOWARDZERO)!=0)return false;
    switch(entry){
    case 0u:skin_0000(state,vf,data);break;
    case 0x38u:skin_0038(state,vf,data);break;
    case 0x140u:skin_0140(state,vf,data);break;
    }
    std::fesetround(rounding);
    }
    static thread_local std::uint64_t counts[3]{};
    const auto index=entry==0u?0u:entry==0x38u?1u:2u;const auto count=++counts[index];++nativeCallsV64();
    return true;
}
} // namespace b10or::vector::skinning
