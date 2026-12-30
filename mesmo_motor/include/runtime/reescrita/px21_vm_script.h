#pragma once
// PX21 V80zc: laco nativo do interpretador de scripts do jogo (sub_00193B00).
//
// O script do jogo e um bytecode de 32 bits: byte 3 = operacao, byte 2 = destino, byte 1 = operando 2, byte 0 = operando 1 (ou numero
// pequeno). O codigo recompilado gastava a maior parte do tempo BUSCANDO e ESCOLHENDO a operacao (dezenas de idas ao contexto do EE por
// operacao). Aqui as operacoes simples (contas, comparacoes, desvios, copias, vetores) rodam com variaveis locais; as que chamam
// funcoes do jogo (nativas, globais, troca, espera, retorno) voltam ao caminho recompilado, uma de cada vez.
// Os ciclos cobrados do agendador sao os mesmos do caminho recompilado (32 por salto para tras ou por registrador), somados e
// entregues a cada ~1024 ciclos.
//
// PX21_VM=0 desliga; PX21_VM=2 confere: cada operacao roda aqui, e desfeita, roda no recompilado, e os dois resultados sao comparados.
// Portavel: C++ puro, sem nada do sistema. So inteiros e float de 32 bits.
#include "runtime/reescrita/px21_enderecos.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/PX21_ee_cvt_v1.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace px21vm {
inline int modo() {
    static const int m = [] {
        const int v = 1 ;
        return v;
    }();
    return m;
}
struct Estado { uint32_t p, b1, b2, bd; int32_t n; uint32_t t0, t1, t2; }; // $s0, $s5, $s6, $fp, $s7
// V80zf: $t0..$t2 = o que as operacoes de matriz deixam nesses registradores. Sao tambem o 5o ao 7o parametro das funcoes do jogo, e ha
// funcao chamada pelo roteiro sem todos os parametros que usa a sobra (posicao do logo na tela de titulo).
struct Escrita { uint32_t end, antes, depois; };
struct Conferencia {
    bool pendente = false; uint32_t op = 0, pc = 0, ent = 0; Estado e{}; Escrita w[600]; int nw = 0; uint32_t viz[24][17]; int nviz = 0; // V80zf: vizinhanca prevista (16 palavras em volta)
    bool cheio = false;
    uint64_t ok = 0, dif = 0, fora = 0; uint32_t vistas[256] = {};
};
// V80zf: PX21_VM=3 procura uma operacao errada: as de PX21_VM_FORA ("77,A0-AF", hexadecimal) ficam no recompilado
inline const bool *foraV80zf() {
    static const struct T { bool v[256] = {}; T() { const char *p = nullptr; while (p && *p) { char *q; const long a = std::strtol(p, &q, 16); long b = a; if (q == p) break; if (*q == '-') b = std::strtol(q + 1, &q, 16); for (long i = a; i <= b && i < 256; ++i) v[i] = true; p = *q ? q + 1 : q; } } } t;
    return t.v;
}
inline Conferencia &conf() { static thread_local Conferencia c; return c; }

template <bool Conf>
struct Vm {
    uint8_t *rdram; R5900Context *ctx; PS2Runtime *runtime; uint32_t ent, sp; uint32_t ciclos = 0;
    PX21_SEMPRE_EMBUTIDA uint32_t r(uint32_t a) { return READ32(a); }
    PX21_SEMPRE_EMBUTIDA int32_t s(uint32_t a) { return int32_t(READ32(a)); }
    PX21_SEMPRE_EMBUTIDA float f(uint32_t a) { const uint32_t v = READ32(a); float x; std::memcpy(&x, &v, 4); return x; }
    PX21_SEMPRE_EMBUTIDA void w(uint32_t a, uint32_t v) {
        if constexpr (Conf) { Conferencia &c = conf(); if (c.nw < 600) c.w[c.nw++] = {a, r(a), v}; else c.cheio = true; }
        WRITE32(a, v);
    }
    PX21_SEMPRE_EMBUTIDA void wf(uint32_t a, float x) { uint32_t v; std::memcpy(&v, &x, 4); w(a, v); }
    PX21_SEMPRE_EMBUTIDA float dividir(float a, float b) {
        if (b == 0.0f) { ctx->fcr31 |= 0x100000; return copysignf(INFINITY, a * 0.0f); }
        return a / b;
    }
    PX21_SEMPRE_EMBUTIDA static bool divide(int32_t a, int32_t b) { return b != 0 && !(b == -1 && a == INT32_MIN); }
    PX21_SEMPRE_EMBUTIDA void bases(Estado &e) { e.b1 = e.b2 = e.bd = r(ent + 0x1F8u); }
    PX21_SEMPRE_EMBUTIDA void saltar(Estado &e) { const int32_t d = s(e.p); e.p += 4u + uint32_t(d / 4) * 4u; bases(e); } // d/4 trunca, como o jogo
    PX21_SEMPRE_EMBUTIDA void se(Estado &e, bool c) { if (c) saltar(e); else e.p += 4u; }              // desvio com 1 palavra
    PX21_SEMPRE_EMBUTIDA void se2(Estado &e, bool c) { if (c) { e.p += 4u; saltar(e); } else e.p += 8u; } // numero + desvio
    // posicao na matriz: indice x tamanho da linha (meia palavra antes dos dados) + deslocamento guardado em 8($sp), usado uma vez.
    // V80zf: quantos copiar: com deslocamento, $s7 (e.n); SEM deslocamento (-1), a LINHA INTEIRA (o desvio de 0x1944B0 pula o $s7).
    struct Lugar { uint32_t end; int32_t n; };
    PX21_SEMPRE_EMBUTIDA Lugar lugar(Estado &e, uint32_t a2, int32_t indice, bool soT0 = false) {
        const uint32_t m = r(a2); const int32_t linha = int32_t(int16_t(READ16(m - 2u)));
        uint32_t i = uint32_t(indice) * uint32_t(linha); int32_t n = linha;
        const uint32_t t = r(sp + 8u);
        if (t != 0xFFFFFFFFu) { w(sp + 8u, 0xFFFFFFFFu); i += t; n = e.n; }
        if (soT0) e.t0 = t; else { e.t0 = n > 0 ? 0u : uint32_t(n); e.t1 = t; e.t2 = 0xFFFFFFFFu; }
        return {m + i * 4u, n};
    }
    PX21_SEMPRE_EMBUTIDA void ler(uint32_t d, Lugar l) { copiar(d, l.end, l.n); }
    PX21_SEMPRE_EMBUTIDA void gravar(Lugar l, uint32_t o) { copiar(l.end, o, l.n); }
    PX21_SEMPRE_EMBUTIDA void copiar(uint32_t d, uint32_t o, int32_t n) {
        for (int32_t k = 0; k < n; ++k, d += 4u, o += 4u) w(d, r(o));
        if (n > 1) ciclos += 32u * uint32_t(n - 1);
    }

    // Uma operacao. false = nao e daqui (nada foi mudado): o recompilado faz.
    PX21_SEMPRE_EMBUTIDA bool passo(Estado &e) {
        const uint32_t op = r(e.p);
        const uint32_t A1 = e.b1 + (op & 0xFFu) * 4u, A2 = e.b2 + ((op >> 8) & 0xFFu) * 4u, D = e.bd + ((op >> 16) & 0xFFu) * 4u;
        const int32_t im = int32_t(int8_t(op & 0xFFu));
        const uint32_t p0 = e.p; // para devolver sem mudar nada
#define PX21_IMF (float(int32_t(op & 0xFFu)) * 0.125f)
#define PX21_LIT (e.p += 4u, e.p - 4u)
#define PX21_MAIS1 ciclos += 32u
        e.p += 4u;
        switch (op >> 24) {
        // ---- contas de inteiros
        case 0x00: w(D, r(A2) + r(A1)); PX21_MAIS1; break;
        case 0x28: w(D, r(A2) + uint32_t(im)); PX21_MAIS1; break;
        case 0x50: { const uint32_t v = r(PX21_LIT); w(D, r(A2) + v); PX21_MAIS1; break; }
        case 0x01: w(D, r(A2) - r(A1)); PX21_MAIS1; break;
        case 0x29: w(D, r(A2) - uint32_t(im)); PX21_MAIS1; break;
        case 0x51: { const uint32_t v = r(PX21_LIT); w(D, r(A2) - v); PX21_MAIS1; break; }
        case 0x02: w(D, r(A2) * r(A1)); break;
        case 0x2A: w(D, r(A2) * uint32_t(im)); break;
        case 0x52: { const uint32_t v = r(PX21_LIT); w(D, r(A2) * v); break; }
        case 0x04: w(D, r(A1) - r(A2)); PX21_MAIS1; break;
        case 0x2C: w(D, uint32_t(im) - r(A2)); PX21_MAIS1; break;
        case 0x54: { const uint32_t v = r(PX21_LIT); w(D, v - r(A2)); PX21_MAIS1; break; }
#define PX21_DIVI(a, b, sinal) { const int32_t x = (a), y = (b); if (!divide(x, y)) { e.p = p0; return false; } w(D, uint32_t(x sinal y)); break; }
        case 0x03: PX21_DIVI(s(A2), s(A1), /)
        case 0x2B: PX21_DIVI(s(A2), im, /)
        case 0x53: { const int32_t y = s(PX21_LIT), x = s(A2); if (!divide(x, y)) { e.p = p0; return false; } w(D, uint32_t(x / y)); break; }
        case 0x05: PX21_DIVI(s(A1), s(A2), /)
        case 0x2D: PX21_DIVI(im, s(A2), /)
        case 0x55: { const int32_t x = s(PX21_LIT), y = s(A2); if (!divide(x, y)) { e.p = p0; return false; } w(D, uint32_t(x / y)); break; }
        case 0x23: PX21_DIVI(s(A2), s(A1), %)
        case 0x4B: PX21_DIVI(s(A2), im, %)
        case 0x73: { const int32_t y = s(PX21_LIT), x = s(A2); if (!divide(x, y)) { e.p = p0; return false; } w(D, uint32_t(x % y)); break; }
        case 0x24: PX21_DIVI(s(A1), s(A2), %)
        case 0x4C: PX21_DIVI(im, s(A2), %)
        case 0x74: { const int32_t x = s(PX21_LIT), y = s(A2); if (!divide(x, y)) { e.p = p0; return false; } w(D, uint32_t(x % y)); PX21_MAIS1; break; }
        case 0x06: w(D, r(A2) & r(A1)); PX21_MAIS1; break;
        case 0x2E: w(D, r(A2) & uint32_t(im)); PX21_MAIS1; break;
        case 0x56: { const uint32_t v = r(PX21_LIT); w(D, r(A2) & v); PX21_MAIS1; break; }
        case 0x07: w(D, r(A2) | r(A1)); PX21_MAIS1; break;
        case 0x2F: w(D, r(A2) | uint32_t(im)); PX21_MAIS1; break;
        case 0x57: { const uint32_t v = r(PX21_LIT); w(D, r(A2) | v); PX21_MAIS1; break; }
        case 0x08: w(D, r(A2) ^ r(A1)); PX21_MAIS1; break;
        case 0x30: w(D, r(A2) ^ uint32_t(im)); PX21_MAIS1; break;
        case 0x58: { const uint32_t v = r(PX21_LIT); w(D, r(A2) ^ v); PX21_MAIS1; break; }
        case 0x12: w(D, r(A2) << (r(A1) & 31u)); PX21_MAIS1; break;
        case 0x3A: w(D, r(A2) << (uint32_t(im) & 31u)); PX21_MAIS1; break;
        case 0x13: case 0x14: w(D, uint32_t(s(A2) >> (r(A1) & 31u))); PX21_MAIS1; break;
        case 0x3B: case 0x3C: w(D, uint32_t(s(A2) >> (uint32_t(im) & 31u))); PX21_MAIS1; break;
        case 0x63: w(D, uint32_t(im) << (r(A2) & 31u)); PX21_MAIS1; break;
        case 0x64: w(D, uint32_t(im >> (r(A2) & 31u))); PX21_MAIS1; break;
        // ---- e / ou logicos
        case 0x20: w(D, r(A2) != 0u && r(A1) != 0u); PX21_MAIS1; break;
        case 0x48: w(D, r(A2) != 0u && im != 0); PX21_MAIS1; break;
        case 0x70: { const uint32_t v = r(PX21_LIT); w(D, r(A2) != 0u && v != 0u); break; }
        case 0x09: { const bool v = r(A2) != 0u || r(A1) != 0u; w(D, v); if (v) PX21_MAIS1; break; }
        case 0x31: { const bool v = r(A2) != 0u || im != 0; w(D, v); if (v) PX21_MAIS1; break; }
        case 0x59: { const uint32_t v = r(PX21_LIT); w(D, r(A2) != 0u || v != 0u); break; }
        // ---- contas com virgula
        case 0x0B: wf(D, f(A2) + f(A1)); break;
        case 0x33: wf(D, f(A2) + PX21_IMF); break;
        case 0x5B: { const float v = f(PX21_LIT); wf(D, f(A2) + v); break; }
        case 0x0C: wf(D, f(A2) - f(A1)); break;
        case 0x34: wf(D, f(A2) - PX21_IMF); break;
        case 0x5C: { const float v = f(PX21_LIT); wf(D, f(A2) - v); break; }
        case 0x0D: wf(D, f(A2) * f(A1)); break;
        case 0x35: wf(D, (f(A2) * 0.125f) * float(int32_t(op & 0xFFu))); break;
        case 0x5D: { const float v = f(PX21_LIT); wf(D, f(A2) * v); break; }
        case 0x0E: wf(D, dividir(f(A2), f(A1))); break;
        case 0x36: wf(D, dividir(f(A2), PX21_IMF)); break;
        case 0x5E: { const float v = f(PX21_LIT); wf(D, dividir(f(A2), v)); break; }
        case 0x0F: wf(D, f(A1) - f(A2)); break;
        case 0x37: wf(D, PX21_IMF - f(A2)); break;
        case 0x5F: { const float v = f(PX21_LIT); wf(D, v - f(A2)); break; }
        case 0x10: wf(D, dividir(f(A1), f(A2))); break;
        case 0x38: wf(D, dividir(PX21_IMF, f(A2))); break;
        case 0x60: { const float v = f(PX21_LIT); wf(D, dividir(v, f(A2))); break; }
        // ---- vetores de 3 (na ordem do original: destino pode ser um dos operandos)
        case 0x77: for (uint32_t k = 0; k < 12u; k += 4u) wf(D + k, f(A2 + k) + f(A1 + k)); break;
        case 0x7F: for (uint32_t k = 0; k < 12u; k += 4u) wf(D + k, f(A2 + k) - f(A1 + k)); break;
        case 0x6A: for (uint32_t k = 0; k < 12u; k += 4u) wf(D + k, f(A2 + k) * f(A1)); break;
        case 0x6B: for (uint32_t k = 0; k < 12u; k += 4u) wf(D + k, f(A2 + k) * f(e.p)); e.p += 4u; break;
        case 0x6C: for (uint32_t k = 0; k < 12u; k += 4u) wf(D + k, (f(A2 + k) * float(int32_t(op & 0xFFu))) * 0.125f); break;
        // ---- copias, constantes e conversoes
        case 0x0A: w(D, r(A1)); PX21_MAIS1; break;
        case 0x32: w(D, uint32_t(im)); PX21_MAIS1; break;
        case 0x39: wf(D, PX21_IMF); break;
        case 0x5A: { const uint32_t v = r(PX21_LIT); w(D, v); PX21_MAIS1; break; }
        case 0x7B: copiar(D, A2, int32_t(op & 0xFFu)); break;
        case 0x7C: w(D, r(e.p)); w(A2, r(e.p + 4u)); e.p += 8u; break;
        case 0x7D: w(D, r(e.p)); w(A2, r(e.p + 4u)); w(A1, r(e.p + 8u)); e.p += 12u; break;
        case 0x85: w(D, 0u); break;
        case 0x86: w(D, 0u); w(A2, 0u); break;
        case 0x87: w(D, 0u); w(A2, 0u); w(A1, 0u); break;
        case 0x8B: w(D, r(D) + 1u); PX21_MAIS1; break;
        case 0x8C: w(D, r(D) - 1u); PX21_MAIS1; break;
        case 0x8D: wf(D, f(D) + 1.0f); break;
        case 0x8E: wf(D, f(D) - 1.0f); break;
        case 0x8F: w(D, r(A1) == 0u); PX21_MAIS1; break;
        case 0x91: wf(D, float(s(A1))); break;
        case 0x92: w(D, uint32_t(int32_t(PX21_EE_CVT_W_S(f(A1))))); break;
        // ---- matrizes: ler
        case 0x15: ler(D, lugar(e, A2, s(A1))); w(px21end::E_2225A8, r(px21end::E_2225A8) + 1u); break;
        case 0x3D: ler(D, lugar(e, A2, im, true)); break; // esta e a 0x65 so mexem no $t0
        case 0x65: { const Lugar l = lugar(e, A2, s(e.p), true); ler(D, l); e.p += 4u; break; }
        // ---- matrizes: gravar
        case 0x16: gravar(lugar(e, A2, s(A1)), D); break;
        case 0x17: { const int32_t i = s(A1); w(sp + 4u, uint32_t(int32_t(int8_t(op >> 16)))); gravar(lugar(e, A2, i), sp + 4u); break; }
        case 0x18: { const int32_t i = s(A1); wf(sp + 4u, float(int32_t((op >> 16) & 0xFFu)) * 0.125f); gravar(lugar(e, A2, i), sp + 4u); break; }
        case 0x19: { const uint32_t v = r(PX21_LIT); const int32_t i = s(A1); w(sp + 4u, v); gravar(lugar(e, A2, i), sp + 4u); break; }
        case 0x3E: gravar(lugar(e, A2, int32_t(op & 0xFFu)), D); break;
        case 0x3F: w(sp + 4u, uint32_t(int32_t(int8_t(op >> 16)))); gravar(lugar(e, A2, int32_t(op & 0xFFu)), sp + 4u); break;
        case 0x40: wf(sp + 4u, float(int32_t((op >> 16) & 0xFFu)) * 0.125f); gravar(lugar(e, A2, im), sp + 4u); break;
        case 0x41: { const uint32_t o = PX21_LIT; gravar(lugar(e, A2, im), o); break; }
        case 0x66: { const int32_t i = s(PX21_LIT); gravar(lugar(e, A2, i), D); break; }
        case 0x67: { const int32_t i = s(PX21_LIT); w(sp + 4u, uint32_t(int32_t(int8_t(op >> 16)))); gravar(lugar(e, A2, i), sp + 4u); break; }
        case 0x68: { const int32_t i = s(PX21_LIT); wf(sp + 4u, float(int32_t((op >> 16) & 0xFFu)) * 0.125f); gravar(lugar(e, A2, i), sp + 4u); break; }
        case 0x69: { const int32_t i = s(PX21_LIT); const uint32_t o = PX21_LIT; gravar(lugar(e, A2, i), o); break; }
        // ---- estado do interpretador
        case 0x11: w(sp + 8u, (op >> 16) & 0xFFu); e.n = int32_t(op & 0xFFu); break;
        case 0x27: if (((op >> 16) & 0xFFu) == 1u) w(sp + 12u, A1); break;
        case 0x82: { const uint32_t b = r(ent + 0x1F8u); e.b1 = b + ((op & 0xFFu) << 10); e.b2 = b + (((op >> 8) & 0xFFu) << 10); e.bd = b + (((op >> 16) & 0xFFu) << 10); break; }
        // ---- comparacoes -> 0/1
#define PX21_CMP(n1, n2, n3, T, le, sinal, imediato) \
        case n1: w(D, le(A2) sinal le(A1)); PX21_MAIS1; break; \
        case n2: w(D, le(A2) sinal imediato); PX21_MAIS1; break; \
        case n3: { const T v = le(PX21_LIT); w(D, le(A2) sinal v); PX21_MAIS1; break; }
        PX21_CMP(0x96, 0x9C, 0xA2, int32_t, s, ==, im)
        PX21_CMP(0x97, 0x9D, 0xA3, int32_t, s, !=, im)
        PX21_CMP(0x98, 0x9E, 0xA4, int32_t, s, >=, im)
        PX21_CMP(0x99, 0x9F, 0xA5, int32_t, s, <=, im)
        PX21_CMP(0x9A, 0xA0, 0xA6, int32_t, s, >, im)
        PX21_CMP(0x9B, 0xA1, 0xA7, int32_t, s, <, im)
        PX21_CMP(0xA8, 0xAE, 0xB4, float, f, ==, PX21_IMF)
        PX21_CMP(0xA9, 0xAF, 0xB5, float, f, !=, PX21_IMF)
        PX21_CMP(0xAA, 0xB0, 0xB6, float, f, >=, PX21_IMF)
        PX21_CMP(0xAB, 0xB1, 0xB7, float, f, <=, PX21_IMF)
        PX21_CMP(0xAC, 0xB2, 0xB8, float, f, >, PX21_IMF)
        PX21_CMP(0xAD, 0xB3, 0xB9, float, f, <, PX21_IMF)
        // ---- desvios
        case 0x78: e.p += uint32_t(int32_t(int16_t(op & 0xFFFFu)) * 4); bases(e); break;
        case 0x79: if (r(D) != 0u) { e.p += uint32_t(int32_t(int16_t(op & 0xFFFFu)) * 4); bases(e); } break;
        case 0x7A: if (r(D) == 0u) { e.p += uint32_t(int32_t(int16_t(op & 0xFFFFu)) * 4); bases(e); } break;
        case 0x7E: case 0x95: { const uint32_t t = r(ent + 0x1F4u); w(t, e.p + 4u); w(ent + 0x1F4u, t + 4u); saltar(e); break; } // chama trecho do script
        case 0xC8: se(e, s(A2) == s(A1)); break;
        case 0xC9: se(e, s(A2) != s(A1)); break;
        case 0xCA: se(e, s(A2) >= s(A1)); break;
        case 0xCB: se(e, s(A2) <= s(A1)); break;
        case 0xCC: se(e, s(A2) > s(A1)); break;
        case 0xCD: se(e, s(A2) < s(A1)); break;
        case 0xCE: case 0xE6: se(e, (r(A2) | r(A1)) == 0u); break;
        case 0xCF: case 0xE7: se(e, r(A2) == 0u || r(A1) == 0u); break;
        case 0xD0: se(e, s(A2) == im); break;
        case 0xD1: se(e, s(A2) != im); break;
        case 0xD2: se(e, s(A2) >= im); break;
        case 0xD3: se(e, s(A2) <= im); break;
        case 0xD4: se(e, s(A2) > im); break;
        case 0xD5: se(e, s(A2) < im); break;
        case 0xD6: se(e, (s(A2) | im) == 0); break;
        case 0xD7: se(e, r(A2) == 0u || im == 0); break;
        case 0xD8: se2(e, s(A2) == s(e.p)); break;
        case 0xD9: se2(e, s(A2) != s(e.p)); break;
        case 0xDA: se2(e, s(A2) >= s(e.p)); break;
        case 0xDB: se2(e, s(A2) <= s(e.p)); PX21_MAIS1; break;
        case 0xDC: se2(e, s(A2) > s(e.p)); break;
        case 0xDD: se2(e, s(A2) < s(e.p)); PX21_MAIS1; break;
        case 0xE0: se(e, f(A2) == f(A1)); break;
        case 0xE1: se(e, f(A2) != f(A1)); break;
        case 0xE2: se(e, f(A2) >= f(A1)); break;
        case 0xE3: se(e, f(A2) <= f(A1)); break;
        case 0xE4: se(e, f(A2) > f(A1)); break;
        case 0xE5: se(e, f(A2) < f(A1)); break;
        case 0xE8: se(e, f(A2) == PX21_IMF); break;
        case 0xE9: se(e, f(A2) != PX21_IMF); break;
        case 0xEA: se(e, f(A2) >= PX21_IMF); break;
        case 0xEB: se(e, f(A2) <= PX21_IMF); break;
        case 0xEC: se(e, f(A2) > PX21_IMF); break;
        case 0xED: se(e, f(A2) < PX21_IMF); break;
        case 0xEE: { const bool z = f(A2) == 0.0f; if (!z) PX21_MAIS1; se(e, z && (op & 0xFFu) == 0u); break; }
        case 0xEF: se(e, f(A2) == 0.0f || (op & 0xFFu) == 0u); break;
        case 0xF0: se2(e, f(A2) == f(e.p)); break;
        case 0xF1: se2(e, f(A2) != f(e.p)); break;
        case 0xF2: se2(e, f(A2) >= f(e.p)); PX21_MAIS1; break;
        case 0xF3: se2(e, f(A2) <= f(e.p)); PX21_MAIS1; break;
        case 0xF4: se2(e, f(A2) > f(e.p)); PX21_MAIS1; break;
        case 0xF5: se2(e, f(A2) < f(e.p)); PX21_MAIS1; break;
        case 0xF6: { const bool z = f(A2) == 0.0f; if (z) PX21_MAIS1; se2(e, z && f(e.p) == 0.0f); break; }
        case 0xF7: { const bool z = f(A2) == 0.0f; if (!z) PX21_MAIS1; se2(e, z || f(e.p) == 0.0f); break; }
        case 0xFF: break;
        default: e.p = p0; return false; // chamadas, globais, troca, espera, retorno, potencia: recompilado
        }
        ciclos += 64u; // escolha da operacao + volta ao comeco do laco
        return true;
#undef PX21_IMF
#undef PX21_LIT
#undef PX21_MAIS1
#undef PX21_DIVI
#undef PX21_CMP
    }
};

inline Estado lerEstado(R5900Context *ctx) { return {GPR_U32(ctx, 16), GPR_U32(ctx, 21), GPR_U32(ctx, 22), GPR_U32(ctx, 30), GPR_S32(ctx, 23), GPR_U32(ctx, 8), GPR_U32(ctx, 9), GPR_U32(ctx, 10)}; }
inline void gravarEstado(R5900Context *ctx, const Estado &e) {
    SET_GPR_S32(ctx, 16, int32_t(e.p)); SET_GPR_S32(ctx, 21, int32_t(e.b1)); SET_GPR_S32(ctx, 22, int32_t(e.b2));
    SET_GPR_S32(ctx, 30, int32_t(e.bd)); SET_GPR_S32(ctx, 23, e.n);
    SET_GPR_S32(ctx, 8, int32_t(e.t0)); SET_GPR_S32(ctx, 9, int32_t(e.t1)); SET_GPR_S32(ctx, 10, int32_t(e.t2));
}

// Roda ate achar uma operacao que nao e daqui ($s0 aponta para ela). true = o agendador pediu pausa (sair com pc = 0x193BA8).
inline bool rodar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    Vm<false> v{rdram, ctx, runtime, GPR_U32(ctx, 20), GPR_U32(ctx, 29)};
    Estado e = lerEstado(ctx);
    const bool *const fora = modo() == 3 ? foraV80zf() : nullptr;
    for (;;) {
        const bool feito = !(fora && fora[READ32(e.p) >> 24]) && v.passo(e);
        if (feito && v.ciclos < 1024u) continue;
        gravarEstado(ctx, e);
        if (const uint32_t c = v.ciclos) {
            v.ciclos = 0;
            ctx->pc = px21end::E_193BA8;
            if (runtime->eeCheckpointDue(c)) return true;
        }
        if (!feito) return false;
    }
}

// PX21_VM=2: chamado antes de cada operacao do recompilado. Confere a anterior e prepara a proxima.
inline void conferir(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    Conferencia &c = conf();
    const Estado a = lerEstado(ctx);
    const uint32_t ent = GPR_U32(ctx, 20);
    if (c.pendente && c.ent == ent) {
        bool ok = a.p == c.e.p && a.b1 == c.e.b1 && a.b2 == c.e.b2 && a.bd == c.e.bd && a.n == c.e.n && a.t0 == c.e.t0 && a.t1 == c.e.t1 && a.t2 == c.e.t2;
        for (int i = 0; ok && i < c.nw; ++i) {
            bool ultima = true;
            for (int j = i + 1; j < c.nw; ++j) if (c.w[j].end == c.w[i].end) { ultima = false; break; }
            if (!ultima) continue;
            const uint32_t x = READ32(c.w[i].end);
            if (x != c.w[i].depois) { ok = false;    }
        }
        for (int i = 0; ok && i < c.nviz; ++i) for (uint32_t k = 0; ok && k < 16u; ++k) {
            if (c.viz[i][16] + k * 4u == GPR_U32(ctx, 29)) continue; // 0($sp): rascunho do original com a operacao atual, relido so dentro dela
            const uint32_t x = READ32(c.viz[i][16] + k * 4u); if (x != c.viz[i][k]) { ok = false;    }
        }
        if (ok) ++c.ok;
        else ++c.dif;
    }
    c.pendente = false; c.nw = 0; c.cheio = false;
    Vm<true> v{rdram, ctx, runtime, ent, GPR_U32(ctx, 29)};
    Estado e = a;
    const uint32_t fcr = ctx->fcr31;
    c.op = READ32(a.p); c.pc = a.p; c.ent = ent;
    const bool feito = v.passo(e);
    ctx->fcr31 = fcr; c.nviz = 0;
    for (int i = 0; feito && i < c.nw && c.nviz < 24; ++i) {
        const uint32_t b = c.w[i].end - 16u; if (c.nviz && c.w[i].end - c.viz[c.nviz - 1][16] < 32u) continue; // ja esta na anterior
        if (b < 0x100000u || (b & 0x1FFFFFFu) > 0x1FFFF00u) continue;
        c.viz[c.nviz][16] = b; for (uint32_t k = 0; k < 16u; ++k) c.viz[c.nviz][k] = READ32(b + k * 4u); ++c.nviz;
    }
    for (int i = c.nw - 1; i >= 0; --i) WRITE32(c.w[i].end, c.w[i].antes);
    if (feito && !c.cheio) { c.pendente = true; c.e = e; ++c.vistas[c.op >> 24]; } else ++c.fora;
    if (((c.ok + c.dif + c.fora) & 0x3FFFFFu) == 0u) {
        int t = 0; for (uint32_t x : c.vistas) t += x != 0u;
    }
}
} // namespace px21vm
