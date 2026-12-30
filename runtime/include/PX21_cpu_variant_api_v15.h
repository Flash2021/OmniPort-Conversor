#pragma once // Compartilha somente os tipos; nao compila o despacho SSE2 dentro de uma unidade AVX.
#include <cstdint> // Compartilha somente os tipos; nao compila o despacho SSE2 dentro de uma unidade AVX.
namespace px21NativeCpuV15 { // Compartilha somente os tipos; nao compila o despacho SSE2 dentro de uma unidade AVX.
struct Result {double product[4]{};uint8_t safe=0,sign=0,productSign=0,zero=0,overflow=0,underflow=0;}; // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
using Flags=Result(*)(const float*,const float*,const float*,unsigned); // Executa quatro calculos independentes na CPU selecionada, mantendo precisao, flags e requisitos do SO.
} // Compartilha somente os tipos; nao compila o despacho SSE2 dentro de uma unidade AVX.
