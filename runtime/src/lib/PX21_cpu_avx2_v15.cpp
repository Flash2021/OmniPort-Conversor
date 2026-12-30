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
PX21_ISOLATED_V15 Result flagsAvx2(const float*a,const float*b,const float*c,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r;const __m256d av=_mm256_cvtps_pd(_mm_loadu_ps(a)),bv=_mm256_cvtps_pd(_mm_loadu_ps(b)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    __m256d product=_mm256_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(__GNUC__) || defined(__clang__) // Impede fusao de produto na compilacao GCC/Clang.
    __asm__ volatile("" : "+v"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // MSVC usa /fp:strict e nao suporta este assembly inline.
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
} // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
} // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
#endif // PX21_X64
