// PX21 V80qq (etapa 9, ultima parte): CABECALHO UNICO DE SIMD. O codigo do jogo recompilado e o runtime usam os intrinsecos do SSE
// (_mm_*). No x64 eles sao as instrucoes de verdade; no ARM64 o sse2neon (v1.8.0, MIT, third_party/sse2neon) traduz cada um para a
// instrucao NEON equivalente — o NEON ESPELHA o SSE2 (decisao do usuario), sem reescrever o codigo gerado. Os modos PRECISE do sse2neon
// ficam como abaixo para bater bit a bit com o x64 (conferido: teste x64 x ARM64 no qemu); as conversoes float->int32 fora da faixa
// foram ajustadas na copia local do sse2neon (resultado 0x80000000 do x64) (a matematica do PS2 depende disso). O MXCSR
// (arredondamento para zero, denormal = zero) vira o FPCR do ARM pelo proprio sse2neon.
// Partes so do x64 (deteccao de CPU, caminhos AVX/AVX2/AVX-512) ficam sob PX21_X64.
#pragma once
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define PX21_X64 1
#include <immintrin.h>
#elif defined(__aarch64__) || defined(_M_ARM64)
#define PX21_ARM64 1
#ifndef SSE2NEON_PRECISE_MINMAX
#define SSE2NEON_PRECISE_MINMAX 1
#endif
#ifndef SSE2NEON_PRECISE_DIV
#define SSE2NEON_PRECISE_DIV 1
#endif
#ifndef SSE2NEON_PRECISE_SQRT
#define SSE2NEON_PRECISE_SQRT 0 // no ARM64 o exato (IEEE, igual ao x64) e o vsqrtq_f32 = PRECISE_SQRT 0 (o 1 e uma aproximacao para o ARMv7)
#endif
#ifndef SSE2NEON_PRECISE_DP
#define SSE2NEON_PRECISE_DP 1
#endif
#include "../third_party/sse2neon/sse2neon.h"
#else
#error "PX21: CPU sem SSE2 nem NEON (fora dos requisitos minimos)"
#endif
