#pragma once // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <array> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <chrono> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <cstdint> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <cstdio> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <cstdlib> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <cstring> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <cfenv> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <bit> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include "PX21_cpu_variant_api_v15.h" // Compartilha a ABI entre a base SSE2 e variantes isoladas.
#include <limits> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#if defined(__x86_64__) || defined(_M_X64) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(_MSC_VER) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <intrin.h> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#else // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#include <cpuid.h> // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(__GNUC__) || defined(__clang__) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#define PX21_TARGET_V15(t) __attribute__((target(t),noinline)) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#define PX21_MULTI_V15 1 // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#else // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#define PX21_TARGET_V15(t) __declspec(noinline) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(PX21_MSVC_NATIVE_VARIANTS_V15) // As variantes MSVC sao compiladas em arquivos separados e nao podem contaminar a base.
#define PX21_MULTI_V15 1 // Ativa somente as funcoes vinculadas pelo CMake.
#define PX21_EXTERNAL_VARIANTS_V15 1 // Mantem as definicoes AVX fora desta unidade SSE2.
#else // Mantem o fallback SSE2 quando o build nao inclui as variantes.
#define PX21_MULTI_V15 0 // Mantem a politica de CPU, preserva estado e documenta esta integracao V15.
#endif // Encerra a selecao de variantes compiladas. // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if !defined(PX21_MULTI_V15) // PX21 V80qq: ARM64 (ou outra CPU): so a base SSE2, espelhada em NEON pelo sse2neon
#define PX21_MULTI_V15 0
#define PX21_TARGET_V15(t) __attribute__((noinline))
#endif
namespace px21NativeCpuV15 { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
struct Caps {bool sse41=false,avx=false,avx2=false,avx512=false;}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
inline Caps decodeCaps(uint32_t leaf1,uint32_t leaf7,uint64_t xcr0) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Caps c;c.sse41=(leaf1&(1u<<19))!=0; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    c.avx=(leaf1&(1u<<26)) && (leaf1&(1u<<27)) && (leaf1&(1u<<28)) && (xcr0&6u)==6u; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    c.avx2=c.avx && (leaf7&(1u<<5)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    c.avx512=c.avx && (leaf7&(1u<<16)) && (xcr0&0xe6u)==0xe6u; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return c; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
inline Caps detectCaps() { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if !defined(PX21_X64)
    return Caps{}; // PX21 V80qq: ARM64: so a base (NEON espelhando o SSE2)
#else
    uint32_t one=0,seven=0;uint64_t xcr0=0; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(_MSC_VER) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    int v[4];__cpuid(v,0);const int maximum=v[0]; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(maximum>=1){__cpuidex(v,1,0);one=uint32_t(v[2]);} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(maximum>=7){__cpuidex(v,7,0);seven=uint32_t(v[1]);} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if((one&(1u<<26)) && (one&(1u<<27)))xcr0=_xgetbv(0); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#else // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    unsigned a=0,b=0,c=0,d=0;const unsigned maximum=__get_cpuid_max(0,nullptr); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(maximum>=1){__cpuid_count(1,0,a,b,c,d);one=c;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(maximum>=7){__cpuid_count(7,0,a,b,c,d);seven=b;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if((one&(1u<<26)) && (one&(1u<<27))){uint32_t lo=0,hi=0;__asm__ volatile("xgetbv":"=a"(lo),"=d"(hi):"c"(0));xcr0=uint64_t(lo)|(uint64_t(hi)<<32);} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return decodeCaps(one,seven,xcr0); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
inline uint8_t laneMask(uint8_t dest){return uint8_t(((dest&8u)>>3)|((dest&4u)>>1)|((dest&2u)<<1)|((dest&1u)<<3));} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
inline uint32_t sticky(const Result &r,uint8_t dest) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const auto m=laneMask(dest); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return ((r.productSign&m)?2u:0u)|((r.zero&m)?1u:0u)|((r.overflow&m)?8u:0u)|((r.underflow&m)?5u:0u); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
template<bool Sse41=false> inline Result flagsSseBody(const float *a,const float *b,const float *acc,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    for(unsigned half=0;half<2;++half){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128 af=_mm_loadu_ps(a),bf=_mm_loadu_ps(b); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d av=_mm_cvtps_pd(half?_mm_movehl_ps(af,af):af),bv=_mm_cvtps_pd(half?_mm_movehl_ps(bf,bf):bf); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __m128d product=_mm_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(__GNUC__) || defined(__clang__) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __asm__ volatile("" : "+x"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __m128d value; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        switch(mode&7u){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        case 0:value=_mm_add_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        case 1:value=_mm_sub_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        case 3:case 4:{const __m128 f=_mm_loadu_ps(acc);const __m128d ac=_mm_cvtps_pd(half?_mm_movehl_ps(f,f):f);value=(mode&7u)==4?_mm_sub_pd(ac,product):_mm_add_pd(ac,product);break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        default:value=product;break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        if(half && (mode&8u)){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            if constexpr(Sse41){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if PX21_MULTI_V15 // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                value=_mm_blend_pd(value,_mm_setzero_pd(),2); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#else // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                value=_mm_move_sd(_mm_setzero_pd(),value); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            }else value=_mm_move_sd(_mm_setzero_pd(),value); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d mask=_mm_castsi128_pd(_mm_set_epi32(0x7fffffff,-1,0x7fffffff,-1)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d magnitude=_mm_and_pd(value,mask),pm=_mm_and_pd(product,mask); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const unsigned offset=half*2; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.safe|=uint8_t(_mm_movemask_pd(_mm_and_pd(_mm_cmpge_pd(magnitude,_mm_set1_pd(0x1p-125)),_mm_cmple_pd(magnitude,_mm_set1_pd(0x1p126))))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.sign|=uint8_t(_mm_movemask_pd(value)<<offset);r.productSign|=uint8_t(_mm_movemask_pd(product)<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.zero|=uint8_t(_mm_movemask_pd(_mm_cmpeq_pd(pm,_mm_setzero_pd()))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.overflow|=uint8_t(_mm_movemask_pd(_mm_cmpgt_pd(pm,_mm_set1_pd(double(std::numeric_limits<float>::max()))))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.underflow|=uint8_t(_mm_movemask_pd(_mm_and_pd(_mm_cmplt_pd(pm,_mm_set1_pd(double(std::numeric_limits<float>::min()))),_mm_cmpneq_pd(pm,_mm_setzero_pd())))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        _mm_storeu_pd(r.product+offset,product); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
PX21_TARGET_V15("sse2") inline Result flagsSse2(const float*a,const float*b,const float*c,unsigned mode){return flagsSseBody<false>(a,b,c,mode);} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if PX21_MULTI_V15 && !defined(PX21_EXTERNAL_VARIANTS_V15) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
PX21_TARGET_V15("sse4.1") inline Result flagsSse41(const float *a,const float *b,const float *acc,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    for(unsigned half=0;half<2;++half){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128 af=_mm_loadu_ps(a),bf=_mm_loadu_ps(b); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d av=_mm_cvtps_pd(half?_mm_movehl_ps(af,af):af),bv=_mm_cvtps_pd(half?_mm_movehl_ps(bf,bf):bf); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __m128d product=_mm_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(__GNUC__) || defined(__clang__) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __asm__ volatile("" : "+x"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __m128d value; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        switch(mode&7u){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        case 0:value=_mm_add_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        case 1:value=_mm_sub_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        case 3:case 4:{const __m128 f=_mm_loadu_ps(acc);const __m128d ac=_mm_cvtps_pd(half?_mm_movehl_ps(f,f):f);value=(mode&7u)==4?_mm_sub_pd(ac,product):_mm_add_pd(ac,product);break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        default:value=product;break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        if(half && (mode&8u)){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            if constexpr(true){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if PX21_MULTI_V15 // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                value=_mm_blend_pd(value,_mm_setzero_pd(),2); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#else // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                value=_mm_move_sd(_mm_setzero_pd(),value); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            }else value=_mm_move_sd(_mm_setzero_pd(),value); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d mask=_mm_castsi128_pd(_mm_set_epi32(0x7fffffff,-1,0x7fffffff,-1)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d magnitude=_mm_and_pd(value,mask),pm=_mm_and_pd(product,mask); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const unsigned offset=half*2; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.safe|=uint8_t(_mm_movemask_pd(_mm_and_pd(_mm_cmpge_pd(magnitude,_mm_set1_pd(0x1p-125)),_mm_cmple_pd(magnitude,_mm_set1_pd(0x1p126))))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.sign|=uint8_t(_mm_movemask_pd(value)<<offset);r.productSign|=uint8_t(_mm_movemask_pd(product)<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.zero|=uint8_t(_mm_movemask_pd(_mm_cmpeq_pd(pm,_mm_setzero_pd()))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.overflow|=uint8_t(_mm_movemask_pd(_mm_cmpgt_pd(pm,_mm_set1_pd(double(std::numeric_limits<float>::max()))))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        r.underflow|=uint8_t(_mm_movemask_pd(_mm_and_pd(_mm_cmplt_pd(pm,_mm_set1_pd(double(std::numeric_limits<float>::min()))),_mm_cmpneq_pd(pm,_mm_setzero_pd())))<<offset); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        _mm_storeu_pd(r.product+offset,product); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.

PX21_TARGET_V15("avx") inline Result flagsAvx(const float*a,const float*b,const float*c,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r;const __m256d av=_mm256_cvtps_pd(_mm_loadu_ps(a)),bv=_mm256_cvtps_pd(_mm_loadu_ps(b)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m256d product=_mm256_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __asm__ volatile("" : "+v"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m256d value; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    switch(mode&7u){case 0:value=_mm256_add_pd(av,bv);break;case 1:value=_mm256_sub_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    case 3:case 4:{const __m256d ac=_mm256_cvtps_pd(_mm_loadu_ps(c));value=(mode&7u)==4?_mm256_sub_pd(ac,product):_mm256_add_pd(ac,product);break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    default:value=product;break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(mode&8u)value=_mm256_blend_pd(value,_mm256_setzero_pd(),8); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const __m256d mask=_mm256_set1_pd(std::bit_cast<double>(uint64_t(0x7fffffffffffffffull))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const __m256d magnitude=_mm256_and_pd(value,mask),pm=_mm256_and_pd(product,mask); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.safe=uint8_t(_mm256_movemask_pd(_mm256_and_pd(_mm256_cmp_pd(magnitude,_mm256_set1_pd(0x1p-125),_CMP_GE_OQ),_mm256_cmp_pd(magnitude,_mm256_set1_pd(0x1p126),_CMP_LE_OQ)))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.sign=uint8_t(_mm256_movemask_pd(value));r.productSign=uint8_t(_mm256_movemask_pd(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.zero=uint8_t(_mm256_movemask_pd(_mm256_cmp_pd(pm,_mm256_setzero_pd(),_CMP_EQ_OQ))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.overflow=uint8_t(_mm256_movemask_pd(_mm256_cmp_pd(pm,_mm256_set1_pd(double(std::numeric_limits<float>::max())),_CMP_GT_OQ))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.underflow=uint8_t(_mm256_movemask_pd(_mm256_cmp_pd(pm,_mm256_set1_pd(double(std::numeric_limits<float>::min())),_CMP_LT_OQ))&~r.zero); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    _mm256_storeu_pd(r.product,product); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
PX21_TARGET_V15("avx2") inline Result flagsAvx2(const float*a,const float*b,const float*c,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r;const __m256d av=_mm256_cvtps_pd(_mm_loadu_ps(a)),bv=_mm256_cvtps_pd(_mm_loadu_ps(b)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m256d product=_mm256_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __asm__ volatile("" : "+v"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m256d value; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    switch(mode&7u){case 0:value=_mm256_add_pd(av,bv);break;case 1:value=_mm256_sub_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    case 3:case 4:{const __m256d ac=_mm256_cvtps_pd(_mm_loadu_ps(c));value=(mode&7u)==4?_mm256_sub_pd(ac,product):_mm256_add_pd(ac,product);break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    default:value=product;break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(mode&8u)value=_mm256_blend_pd(value,_mm256_setzero_pd(),8); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const __m256i mask=_mm256_set1_epi64x(0x7fffffffffffffffLL); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const __m256d magnitude=_mm256_castsi256_pd(_mm256_and_si256(_mm256_castpd_si256(value),mask)),pm=_mm256_castsi256_pd(_mm256_and_si256(_mm256_castpd_si256(product),mask)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.safe=uint8_t(_mm256_movemask_pd(_mm256_and_pd(_mm256_cmp_pd(magnitude,_mm256_set1_pd(0x1p-125),_CMP_GE_OQ),_mm256_cmp_pd(magnitude,_mm256_set1_pd(0x1p126),_CMP_LE_OQ)))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.sign=uint8_t(_mm256_movemask_pd(value));r.productSign=uint8_t(_mm256_movemask_pd(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.zero=uint8_t(_mm256_movemask_pd(_mm256_cmp_pd(pm,_mm256_setzero_pd(),_CMP_EQ_OQ))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.overflow=uint8_t(_mm256_movemask_pd(_mm256_cmp_pd(pm,_mm256_set1_pd(double(std::numeric_limits<float>::max())),_CMP_GT_OQ))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.underflow=uint8_t(_mm256_movemask_pd(_mm256_cmp_pd(pm,_mm256_set1_pd(double(std::numeric_limits<float>::min())),_CMP_LT_OQ))&~r.zero); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    _mm256_storeu_pd(r.product,product); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
PX21_TARGET_V15("avx512f") inline Result flagsAvx512(const float*a,const float*b,const float*c,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r;const __m512d av=_mm512_maskz_cvtps_pd(15,_mm256_castps128_ps256(_mm_loadu_ps(a))),bv=_mm512_maskz_cvtps_pd(15,_mm256_castps128_ps256(_mm_loadu_ps(b))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m512d product=_mm512_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __asm__ volatile("" : "+v"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m512d value; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    switch(mode&7u){case 0:value=_mm512_add_pd(av,bv);break;case 1:value=_mm512_sub_pd(av,bv);break; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    case 3:case 4:{const __m512d ac=_mm512_maskz_cvtps_pd(15,_mm256_castps128_ps256(_mm_loadu_ps(c)));value=(mode&7u)==4?_mm512_sub_pd(ac,product):_mm512_add_pd(ac,product);break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    default:value=product;break;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(mode&8u)value=_mm512_mask_mov_pd(value,8,_mm512_setzero_pd()); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const auto mask=_mm512_set1_epi64(0x7fffffffffffffffLL); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const auto magnitude=_mm512_castsi512_pd(_mm512_and_si512(_mm512_castpd_si512(value),mask)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    const auto pm=_mm512_castsi512_pd(_mm512_and_si512(_mm512_castpd_si512(product),mask)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.safe=uint8_t((_mm512_cmp_pd_mask(magnitude,_mm512_set1_pd(0x1p-125),_CMP_GE_OQ)&_mm512_cmp_pd_mask(magnitude,_mm512_set1_pd(0x1p126),_CMP_LE_OQ))&15); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.sign=uint8_t(_mm512_test_epi64_mask(_mm512_castpd_si512(value),_mm512_set1_epi64(INT64_MIN))&15); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.productSign=uint8_t(_mm512_test_epi64_mask(_mm512_castpd_si512(product),_mm512_set1_epi64(INT64_MIN))&15); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.zero=uint8_t(_mm512_cmp_pd_mask(pm,_mm512_setzero_pd(),_CMP_EQ_OQ)&15); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.overflow=uint8_t(_mm512_cmp_pd_mask(pm,_mm512_set1_pd(double(std::numeric_limits<float>::max())),_CMP_GT_OQ)&15); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    r.underflow=uint8_t((_mm512_cmp_pd_mask(pm,_mm512_set1_pd(double(std::numeric_limits<float>::min())),_CMP_LT_OQ)&~r.zero)&15); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    _mm512_mask_storeu_pd(r.product,15,product); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#else // MSVC recebe apenas declaracoes; a implementacao tem /arch e /fp:strict proprios.
Result flagsSse41(const float*,const float*,const float*,unsigned); // Referencia a unidade isolada SSE4.1.
Result flagsAvx(const float*,const float*,const float*,unsigned); // Referencia a unidade isolada AVX.
Result flagsAvx2(const float*,const float*,const float*,unsigned); // Referencia a unidade isolada AVX2.
#if !defined(PX21_NO_AVX512_V15) // Nao exige AVX-512 de um compilador que ainda nao o suporta.
Result flagsAvx512(const float*,const float*,const float*,unsigned); // Referencia a unidade isolada AVX-512.
#endif // Encerra a verificacao do compilador AVX-512.

#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
struct Selection {const char*name="sse2";Flags flags=flagsSse2;double nanoseconds=0;Caps caps{};}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
inline std::array<Selection,5> candidates(Caps c) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    std::array<Selection,5> list{};for(auto &x:list)x.flags=nullptr; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    list[0]={"sse2",flagsSse2,0,c}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if PX21_MULTI_V15 // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(c.sse41)list[1]={"sse4.1",flagsSse41,0,c}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(c.avx)list[2]={"avx",flagsAvx,0,c}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    if(c.avx2)list[3]={"avx2",flagsAvx2,0,c}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if !defined(PX21_NO_AVX512_V15) // Respeita a disponibilidade da variante no compilador.
    if(c.avx512)list[4]={"avx512",flagsAvx512,0,c}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // O fallback continua disponivel quando AVX-512 nao foi compilado.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return list; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
inline const Selection& selected() { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    static const Selection selected=[] { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const Caps caps=detectCaps();auto list=candidates(caps);Selection best=list[0]; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const char*forced=PX21_CHAVE("PX21_CPU_MODE"); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        if(forced && *forced && std::strcmp(forced,"auto")){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            bool found=false;for(const auto &x:list)if(x.flags && !std::strcmp(x.name,forced)){best=x;found=true;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        }else{ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            fenv_t environment;const bool saved=std::feholdexcept(&environment)==0; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            if(saved)std::fesetround(FE_TOWARDZERO); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            const float a[4]={1.25f,-0.125f,12.0f,-6.0f},b[4]={0.5f,2.0f,-0.25f,3.0f},acc[4]={2.0f,1.0f,-1.0f,4.0f}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            volatile uint32_t checksum=0; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            for(unsigned repeat=0;repeat<3;++repeat)for(auto &x:list)if(x.flags){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                const auto start=std::chrono::steady_clock::now(); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                for(unsigned i=0;i<3072;++i){const auto r=x.flags(a,b,acc,i%5u);checksum=checksum+r.safe+r.sign;} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                const double ns=double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count())/3072.0; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
                if(!x.nanoseconds || ns<x.nanoseconds)x.nanoseconds=ns; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            best=list[0];for(const auto &x:list)if(x.flags && x.nanoseconds<best.nanoseconds*0.95)best=x; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            if(saved)std::fesetenv(&environment); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
            best=list[0]; // A regressao medida no trabalho VU completo impede ativar apenas pelo benchmark isolado.
        } // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        return best; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    }(); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    return selected; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.

} // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#undef PX21_TARGET_V15 // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
