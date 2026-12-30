// PX21 V80zj: o que o SDK FidelityFX 1.1.4 (MIT, AMD) espera do Visual Studio, para GCC/Clang. Entra com -include; o codigo da AMD fica intacto.
#pragma once
#include <bit>
#include <cmath>
#include <math.h>
#include <codecvt>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <locale>
#include <string>
#ifndef _MSC_VER
#ifndef _countof
template <typename T, size_t N> constexpr size_t px21Conta(const T (&)[N]) { return N; }
#define _countof(a) px21Conta(a)
#endif
#ifndef __MINGW32__ // V81w: o MinGW ja traz estas
template <size_t N> inline int wcscpy_s(wchar_t (&d)[N], const wchar_t *s) { std::wcsncpy(d, s, N - 1); d[N - 1] = 0; return 0; }
inline int wcscpy_s(wchar_t *d, size_t n, const wchar_t *s) { std::wcsncpy(d, s, n - 1); d[n - 1] = 0; return 0; }
template <size_t N> inline int strcpy_s(char (&d)[N], const char *s) { std::snprintf(d, N, "%s", s); return 0; }
inline int strcpy_s(char *d, size_t n, const char *s) { std::snprintf(d, n, "%s", s); return 0; }
#endif
template <size_t N, typename... A> inline int sprintf_s(char (&d)[N], const char *f, A... a) { return std::snprintf(d, N, f, a...); }
template <typename... A> inline int sprintf_s(char *d, size_t n, const char *f, A... a) { return std::snprintf(d, n, f, a...); }
#ifndef FFX_UNUSED
#define FFX_UNUSED(x) ((void)(x))
#endif
#endif
// wchar_t tem 4 bytes fora do Windows: o contexto do FSR 3.1 nao cabe nos 128 K palavras padrao (a macro so e usada depois daqui)
#include <FidelityFX/host/ffx_types.h>
#undef FFX_SDK_DEFAULT_CONTEXT_SIZE
#define FFX_SDK_DEFAULT_CONTEXT_SIZE (1024 * 256)

// O jogo abre a biblioteca do Vulkan em tempo de execucao (V80ui): as poucas funcoes que o codigo da AMD chama direto passam por
// ponteiros nossos (px21_fsr31_vk.cpp). Trocadas de nome para nunca aparecerem no lugar das verdadeiras dentro do driver.
#define vkCreateBuffer px21ffx_vkCreateBuffer
#define vkEnumerateDeviceExtensionProperties px21ffx_vkEnumerateDeviceExtensionProperties
#define vkGetDeviceProcAddr px21ffx_vkGetDeviceProcAddr
#define vkGetPhysicalDeviceFeatures px21ffx_vkGetPhysicalDeviceFeatures
#define vkGetPhysicalDeviceFeatures2 px21ffx_vkGetPhysicalDeviceFeatures2
#define vkGetPhysicalDeviceMemoryProperties px21ffx_vkGetPhysicalDeviceMemoryProperties
#define vkGetPhysicalDeviceProperties px21ffx_vkGetPhysicalDeviceProperties
#define vkGetPhysicalDeviceProperties2 px21ffx_vkGetPhysicalDeviceProperties2
// ffx_vk.cpp pede alignas(32) no EffectContext mas o coloca numa memoria repartida de 4 em 4 bytes: com o GCC em -O2 o jogo caia
// (movaps em endereco desalinhado). So esse arquivo e compilado com esta opcao (CMake e fsr3_obj.sh).
#ifdef PX21_FFX_SEM_ALINHAMENTO
#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>
#define alignas(x)
#endif
