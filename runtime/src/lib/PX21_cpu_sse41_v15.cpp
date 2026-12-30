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
PX21_ISOLATED_V15 Result flagsSse41(const float *a,const float *b,const float *acc,unsigned mode) { // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    Result r; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    for(unsigned half=0;half<2;++half){ // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128 af=_mm_loadu_ps(a),bf=_mm_loadu_ps(b); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        const __m128d av=_mm_cvtps_pd(half?_mm_movehl_ps(af,af):af),bv=_mm_cvtps_pd(half?_mm_movehl_ps(bf,bf):bf); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
        __m128d product=_mm_mul_pd(av,bv); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#if defined(__GNUC__) || defined(__clang__) // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
    #if defined(__GNUC__) || defined(__clang__) // Impede fusao de produto na compilacao GCC/Clang.
    __asm__ volatile("" : "+x"(product)); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
#endif // MSVC usa /fp:strict e nao suporta este assembly inline.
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
} // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
} // Compila apenas esta variante; o chamador verifica CPU e SO antes de executar.
