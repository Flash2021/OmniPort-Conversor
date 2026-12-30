// PX21 V81p: base do codigo gerado pela passada do conversor (conversor_pc/passar.py). Registradores do PS2 como variaveis locais do PC.
// g = 64 bits de baixo (uint64_t) ou os 128 (__m128i, so nas funcoes que usam as instrucoes de 128 bits; sufixo V = le/grava a metade de baixo).
#pragma once
#include <cstdint>
#include <cstring>
#include "ps2_runtime_macros.h"
#define PC_CTX ctx // V81r: o contexto so para diagnostico (nao le nem grava registradores)
#define PC_L(g, n) std::memcpy(&g, &ctx->r[n], 8)
#define PC_G(g, n) std::memcpy(&ctx->r[n], &g, 8)
#define PC_LV(g, n) g = ctx->r[n]
#define PC_GV(g, n) ctx->r[n] = g
#define PC_U32(g) uint32_t(g)
#define PC_S32(g) int32_t(uint32_t(g))
#define PC_U64(g) (g)
#define PC_S64(g) int64_t(g)
#define PC_VEC(g) (g)
#define PC_U32V(g) uint32_t(_mm_cvtsi128_si32(g))
#define PC_S32V(g) _mm_cvtsi128_si32(g)
#define PC_U64V(g) uint64_t(_mm_cvtsi128_si64(g))
#define PC_S64V(g) int64_t(_mm_cvtsi128_si64(g))
inline void px21PcBaixa(__m128i &g, int64_t v) { g = _mm_castpd_si128(_mm_move_sd(_mm_castsi128_pd(g), _mm_castsi128_pd(_mm_cvtsi64_si128(v)))); }
#define PC_SET_U32(g, ...) g = uint64_t(int64_t(int32_t(__VA_ARGS__)))
#define PC_SET_S32(g, ...) g = uint64_t(int64_t(int32_t(__VA_ARGS__)))
#define PC_SET_U64(g, ...) g = uint64_t(__VA_ARGS__)
#define PC_SET_S64(g, ...) g = uint64_t(int64_t(__VA_ARGS__))
#define PC_SET_VEC(g, ...) g = (__VA_ARGS__)
#define PC_SET_U32V(g, ...) px21PcBaixa(g, int64_t(int32_t(__VA_ARGS__)))
#define PC_SET_S32V(g, ...) px21PcBaixa(g, int64_t(int32_t(__VA_ARGS__)))
#define PC_SET_U64V(g, ...) px21PcBaixa(g, int64_t(__VA_ARGS__))
#define PC_SET_S64V(g, ...) px21PcBaixa(g, int64_t(__VA_ARGS__))
#define PC_SET_ZE32(g, ...) g = uint64_t(uint32_t(__VA_ARGS__)) // V81q: leitura sem sinal (lbu, lhu, lwu)
#define PC_SET_ZE32V(g, ...) px21PcBaixa(g, int64_t(uint32_t(__VA_ARGS__)))
#define PC_NADA(...) (void)(__VA_ARGS__) // destino $zero: a conta (leituras) continua, o resultado some
#ifndef PC_LIXO
#define PC_LIXO(...) // V81q: o que a chamada pode ter estragado e ninguem le depois; so o teste fora do jogo preenche (conversor_pc/teste2.h)
#endif
