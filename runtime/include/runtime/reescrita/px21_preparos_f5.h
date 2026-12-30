// PX21 V80fj (etapa 5f, parte 2): PREPAROS da familia 5 da VU1 em C++, para o EE montar as constantes do modelo
// sem a VU1 (regra 0). Traducao direta do microcodigo (REESCRITA_PC/vu1/familia5.txt; dis_f5.py), com a MESMA
// aritmetica da VU (b10or::geometry::math::calculate: normalizacao, produto e soma arredondados separados, sem FMA),
// no arredondamento em direcao a zero do EE do jogo. Conferido bit a bit contra o simulador exato da VU1
// (vu1_gerador/motor_real.py) em verificacoes_v80/teste_preparos_v80fj.
//
// Entradas (tabela 0x0040..0x0190 da familia 5) e o que fazem (P = memoria 1019..1022, projecao do quadro;
// M = qw TOP+4..7, matriz do objeto; L = qw TOP+8..11; C = qw TOP+12..15):
//   tipo A  0040 (vi1=12) 0050 (14) 0140 (44) 0150 (46): vf11..14 = P x M;                          1018.z = vi1
//   tipo B  0080 (20, marca 0) 0180 (52, marca 0x8000):  vf15..18 = L x M; vf19..22 = C; vf11..14 = P x M; 1018.x/z
//   tipo C  0090 (22, marca 0) 0190 (54, marca 0x8000):  vf1..4 = L x M; mem 1008..1011 = C (12,13,14,15);
//                                                        vf11..14 = P x M;                       1018.x/z
//   tipo D  00c0 (28) 0100 (36): vf11..13 = P(1019..1021) x 1/16; vf14 = P(1022);                    1018.z
//   tipo E  00d0 (30, marca 0) 0110 (38, marca 0x8000): igual ao D + 1018.x
//   tipo R  0200 (68) 0210 (70) (V80gc, reflexo): vf11..14 = P x M; eixos do reflexo normalizados x 0.001053;      1018.z
// "A x B" aqui = para cada linha r de B: A0*B_r.x + A1*B_r.y + A2*B_r.z + A3*B_r.w (MULAx, MADDAy, MADDAz, MADDw).
// Os registradores temporarios ficam com os mesmos valores finais do microcodigo (o laco seguinte pode le-los).
#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <limits>
#include "geometry/VectorMath.h"

namespace px21f5prep {

namespace m = b10or::geometry::math;

struct EstadoVu {
    uint32_t vf[32][4];  // bits
    int32_t vi[16];      // valores de 16 bits com sinal
    uint8_t *mem;        // memoria de dados da VU1 (16 KB)
};

inline m::Vector ler(const uint32_t r[4]) { return m::fromBits(r); }
inline void gravar(uint32_t r[4], m::Vector v) { m::toBits(r, v); }
inline m::Vector qw(const uint8_t *mem, uint32_t q) {
    uint32_t w[4];
    std::memcpy(w, mem + ((q * 16u) & 0x3FFFu), 16u);
    return m::fromBits(w);
}
inline void gravarQw(uint8_t *mem, uint32_t q, m::Vector v) {
    uint32_t w[4];
    m::toBits(w, v);
    std::memcpy(mem + ((q * 16u) & 0x3FFFu), w, 16u);
}
inline void isw(uint8_t *mem, uint32_t q, unsigned lane, int32_t v) {
    const uint32_t w = uint32_t(v) & 0xFFFFu;
    std::memcpy(mem + ((q * 16u + lane * 4u) & 0x3FFFu), &w, 4u);
}

// Uma linha: b0*a.x + b1*a.y + b2*a.z + b3*a.w, na ordem da VU (MULA, MADDA, MADDA, MADD).
inline m::Vector linha(m::Vector b0, m::Vector b1, m::Vector b2, m::Vector b3, m::Vector a) {
    using K = m::Arithmetic;
    auto acc = m::calculate<K::Multiply, 15, false>(b0, m::broadcast<0>(a), _mm_setzero_ps()).value;
    acc = m::calculate<K::MultiplyAdd, 15, false>(b1, m::broadcast<1>(a), acc).value;
    acc = m::calculate<K::MultiplyAdd, 15, false>(b2, m::broadcast<2>(a), acc).value;
    return m::calculate<K::MultiplyAdd, 15, false>(b3, m::broadcast<3>(a), acc).value;
}

// A entrada e um dos 12 preparos traduzidos?
inline bool ehPreparo(uint32_t entrada) {
    switch (entrada) {
    case 0x40: case 0x50: case 0x80: case 0x90: case 0xc0: case 0xd0:
    case 0x00: case 0x10: case 0x1c0: case 0x1d0: // V80zzk
    case 0x100: case 0x110: case 0x140: case 0x150: case 0x180: case 0x190: case 0x200: case 0x210: return true; // V80gc: 0200/0210
    default: return false;
    }
}

// Executa a entrada 'entrada' com o TOP 'top'. false = entrada desconhecida (nada alterado).
inline bool executar(uint32_t entrada, uint32_t top, EstadoVu &e) {
    uint8_t *mem = e.mem;
    const auto P0 = qw(mem, 1019), P1 = qw(mem, 1020), P2 = qw(mem, 1021), P3 = qw(mem, 1022);
    auto pxm = [&](m::Vector M0, m::Vector M1, m::Vector M2, m::Vector M3) {
        gravar(e.vf[11], linha(P0, P1, P2, P3, M0));
        gravar(e.vf[12], linha(P0, P1, P2, P3, M1));
        gravar(e.vf[13], linha(P0, P1, P2, P3, M2));
        gravar(e.vf[14], linha(P0, P1, P2, P3, M3));
    };
    auto qtop = [&](uint32_t k) { return qw(mem, top + k); };
    switch (entrada) {
    case 0x0000: case 0x0010: case 0x01c0: case 0x01d0: // V80zzk: mesma preparacao; so muda o slot do despachante (vi1 = slot / 8)
    case 0x0040: case 0x0050: case 0x0140: case 0x0150: {
        // tipo A (1708 / 1a20 / 0318 / 0cd8): XTOP vi2; P x M; temporarios vf1..3 = P2,P1,P0, vf4 = M3
        const int32_t vi1 = entrada == 0x00 ? 4 : entrada == 0x10 ? 6 : entrada == 0x1c0 ? 60 : entrada == 0x1d0 ? 62 : entrada == 0x40 ? 12 : entrada == 0x50 ? 14 : entrada == 0x140 ? 44 : 46;
        const auto M0 = qtop(4), M1 = qtop(5), M2 = qtop(6), M3 = qtop(7);
        pxm(M0, M1, M2, M3);
        gravar(e.vf[3], P0); gravar(e.vf[2], P1); gravar(e.vf[1], P2); gravar(e.vf[4], M3);
        e.vi[1] = vi1; e.vi[2] = int32_t(int16_t(top));
        isw(mem, 1018, 2, vi1);
        return true;
    }
    case 0x0080: case 0x0180: {
        // tipo B (0670 / 0680): XTOP vi3; vf15..18 = L x M; P x M; vf19..22 = C; vf1..4 = P3,P2,P1,P0
        const int32_t vi1 = entrada == 0x80 ? 20 : 52, vi2 = entrada == 0x80 ? 0 : -32768;
        const auto M0 = qtop(4), M1 = qtop(5), M2 = qtop(6), M3 = qtop(7);
        const auto L0 = qtop(8), L1 = qtop(9), L2 = qtop(10), L3 = qtop(11);
        gravar(e.vf[15], linha(L0, L1, L2, L3, M0));
        gravar(e.vf[16], linha(L0, L1, L2, L3, M1));
        gravar(e.vf[17], linha(L0, L1, L2, L3, M2));
        gravar(e.vf[18], linha(L0, L1, L2, L3, M3));
        pxm(M0, M1, M2, M3);
        gravar(e.vf[19], qtop(12)); gravar(e.vf[20], qtop(13)); gravar(e.vf[21], qtop(14)); gravar(e.vf[22], qtop(15));
        gravar(e.vf[4], P0); gravar(e.vf[3], P1); gravar(e.vf[2], P2); gravar(e.vf[1], P3);
        e.vi[1] = vi1; e.vi[2] = vi2; e.vi[3] = int32_t(int16_t(top));
        isw(mem, 1018, 0, vi2); isw(mem, 1018, 2, vi1);
        return true;
    }
    case 0x0090: case 0x0190: {
        // tipo C (1050 / 1060): XTOP vi3; vf1..4 = L x M; mem 1008..1011 = C; P x M
        const int32_t vi1 = entrada == 0x90 ? 22 : 54, vi2 = entrada == 0x90 ? 0 : -32768;
        const auto M0 = qtop(4), M1 = qtop(5), M2 = qtop(6), M3 = qtop(7);
        const auto L0 = qtop(8), L1 = qtop(9), L2 = qtop(10), L3 = qtop(11);
        const auto C0 = qtop(12), C1 = qtop(13), C2 = qtop(14), C3 = qtop(15);
        gravar(e.vf[1], linha(L0, L1, L2, L3, M0));
        gravar(e.vf[2], linha(L0, L1, L2, L3, M1));
        gravar(e.vf[3], linha(L0, L1, L2, L3, M2));
        gravar(e.vf[4], linha(L0, L1, L2, L3, M3));
        gravarQw(mem, 1008, C0); gravarQw(mem, 1009, C1); gravarQw(mem, 1010, C2); gravarQw(mem, 1011, C3);
        pxm(M0, M1, M2, M3);
        gravar(e.vf[9], L0); gravar(e.vf[6], P0); gravar(e.vf[5], P1); gravar(e.vf[8], P2); gravar(e.vf[7], P3);
        e.vi[1] = vi1; e.vi[2] = vi2; e.vi[3] = int32_t(int16_t(top));
        isw(mem, 1018, 0, vi2); isw(mem, 1018, 2, vi1);
        return true;
    }
    case 0x00c0: case 0x0100: case 0x00d0: case 0x0110: {
        // tipos D (1d88 / 34e0) e E (37c8 / 37d8): vf11..13 = P0..2 x 1/16 (MULi, I = 0.0625); vf14 = P3
        const int32_t vi1 = entrada == 0xc0 ? 28 : entrada == 0x100 ? 36 : entrada == 0xd0 ? 30 : 38;
        const auto I = _mm_set1_ps(0.0625f);
        using K = m::Arithmetic;
        gravar(e.vf[11], m::calculate<K::Multiply, 15, false>(P0, I, _mm_setzero_ps()).value);
        gravar(e.vf[12], m::calculate<K::Multiply, 15, false>(P1, I, _mm_setzero_ps()).value);
        gravar(e.vf[13], m::calculate<K::Multiply, 15, false>(P2, I, _mm_setzero_ps()).value);
        gravar(e.vf[14], P3);
        e.vi[1] = vi1;
        isw(mem, 1018, 2, vi1);
        if (entrada == 0xd0 || entrada == 0x110) {
            const int32_t vi2 = entrada == 0xd0 ? 0 : -32768;
            e.vi[2] = vi2;
            isw(mem, 1018, 0, vi2);
        }
        return true;
    }
    case 0x0200: case 0x0210: {
        // V80gc: tipo R (reflexo) 3120 (0200, vi1=68 -> laco 3210) / 2e10 (0210, vi1=70 -> laco 2f00). As duas preparacoes sao
        // iguais instrucao a instrucao, so mudam os registradores. vf11..14 = P x M; eixos do reflexo A = qw TOP+8 e B = TOP+9:
        // xyz x (1/sqrt(x^2+y^2+z^2)) (cada um com o proprio RSQRT, conferido no motor_real), depois xyzw x 0.001053 (LOI).
        using K = m::Arithmetic;
        const bool r200 = entrada == 0x200;
        const int32_t vi1 = r200 ? 68 : 70;
        const auto A = qtop(8), B = qtop(9), M4 = qtop(4);
        auto soma = [&](m::Vector v) { // MUL.xyz t, v, v; ADDy.x t, t, ty; ADDz.x s, t, tz
            const auto t = m::calculate<K::Multiply, 14, false>(v, v, _mm_setzero_ps()).value;
            const auto x = m::calculate<K::Add, 8, false>(t, m::broadcast<1>(t), _mm_setzero_ps()).value;
            return m::calculate<K::Add, 8, false>(x, m::broadcast<2>(t), _mm_setzero_ps()).value; // lane x
        };
        auto rsqrt = [](m::Vector s) { // RSQRT Q, vf0w, s.x (como GeometryDirect5)
            const float numerador = 1.0f, den = m::normalize(m::component(s, 0)), div = std::sqrt(std::fabs(den));
            const float q = div != 0.0f ? numerador / div : std::numeric_limits<float>::max();
            return m::normalize(q);
        };
        const auto sA = soma(A), sB = soma(B);
        const auto I = _mm_set1_ps(0.001053f);
        auto eixo = [&](m::Vector v, m::Vector s) {
            const auto qv = _mm_set1_ps(rsqrt(s));
            const auto t = m::merge<14>(v, m::calculate<K::Multiply, 14, false>(v, qv, _mm_setzero_ps()).value);
            return m::calculate<K::Multiply, 15, false>(t, I, _mm_setzero_ps()).value;
        };
        pxm(M4, qtop(5), qtop(6), qtop(7));
        if (r200) {
            gravar(e.vf[15], eixo(A, sA)); gravar(e.vf[16], eixo(B, sB));
            gravar(e.vf[1], P1); gravar(e.vf[2], P2); gravar(e.vf[4], P3);
            gravar(e.vf[3], m::merge<8>(ler(e.vf[3]), sB));
            gravar(e.vf[5], M4);
        } else {
            gravar(e.vf[1], eixo(A, sA)); gravar(e.vf[2], eixo(B, sB));
            gravar(e.vf[3], P1); gravar(e.vf[4], P2); gravar(e.vf[6], P3);
            gravar(e.vf[5], m::merge<8>(ler(e.vf[5]), sB));
            gravar(e.vf[7], M4);
        }
        e.vi[1] = vi1; e.vi[2] = int32_t(int16_t(top));
        isw(mem, 1018, 2, vi1);
        return true;
    }
    default:
        return false;
    }
}

} // namespace px21f5prep
