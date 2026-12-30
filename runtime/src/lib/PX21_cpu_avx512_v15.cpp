#include "px21_simd.h" // PX21 V80qq
#if defined(PX21_X64) // PX21 V80qq: variante so do x64 (no ARM64 o arquivo fica vazio)
#include "PX21_cpu_variant_api_v15.h" // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include <bit> // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#include <limits> // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#if defined(_MSC_VER) // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#define PX21_ISOLATED_V15 __declspec(noinline) // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#else // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#define PX21_ISOLATED_V15 __attribute__((noinline)) // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#endif // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#define PX21_MULTI_V15 1 // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
namespace px21NativeCpuV15 { // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
PX21_ISOLATED_V15 Result flagsAvx512(const float*a,const float*b,const float*c,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r;const __m512d av=_mm512_maskz_cvtps_pd(15,_mm256_castps128_ps256(_mm_loadu_ps(a))),bv=_mm512_maskz_cvtps_pd(15,_mm256_castps128_ps256(_mm_loadu_ps(b))); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m512d product=_mm512_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(__GNUC__) || defined(__clang__) // Impede fusao de produto na compilacao GCC/Clang.
    __asm__ volatile("" : "+v"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // MSVC usa /fp:strict e nao suporta este assembly inline.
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
} // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
} // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#endif // PX21_X64
