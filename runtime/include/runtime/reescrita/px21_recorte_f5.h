#pragma once
// PX21 V80du (etapa 4f): rotina de recorte da familia 5 da VU1 (0x2028..0x2dc8) na CPU, com as MESMAS contas.
// Espelho de PX21_DOCUMENTACAO_V46_FIX4/vu1_gerador/recorte_f5.py, conferido bit a bit contra o simulador exato da
// VU1 (motor_real.py) em conferir_recorte_cpu_f5.py: 2126 lotes e 92 pedacos iguais (teste 105332).
// Para cada triangulo (i, i+1, i+2) da faixa que cruzou a faixa de guarda (bits f != 0), sem emenda (marca 0x8000),
// nao trivialmente fora (x/y) e com algum q >= 0: recorta em ate 5 planos (perto w = 0.1, x = 2048 +- 350 w,
// y = 2048 +- 350 w) em coordenadas homogeneas e monta um pacote GIF (leque, PRIM 0x5d) igual ao XGKICK da VU1.
// Contas em float32 com arredondamento em direcao a zero (o MXCSR do jogo), cada produto e soma arredondados
// separados (sem FMA), entradas normalizadas como math::normalize (denormal -> zero, inf/nan -> maximo).
#include <algorithm> // PX21 V80yf: std::max
#include <cstdint>
#include <cstring>
#include <vector>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64

namespace px21recorte {

struct ArredZero { // liga arredondamento em direcao a zero e restaura o MXCSR no fim
    unsigned antes;
    ArredZero() : antes(_mm_getcsr()) { _mm_setcsr((antes & ~0x6000u) | 0x6000u); }
    ~ArredZero() { _mm_setcsr(antes); }
};
inline std::uint32_t bits(float x) { std::uint32_t b; std::memcpy(&b, &x, 4); return b; }
inline float deBits(std::uint32_t b) { float x; std::memcpy(&x, &b, 4); return x; }
inline float nrm(float x) { // math::normalize
    const std::uint32_t b = bits(x), e = b & 0x7F800000u;
    if (e == 0) return deBits(b & 0x80000000u);
    if (e == 0x7F800000u) return deBits((b & 0x80000000u) | 0x7F7FFFFFu);
    return x;
}
inline float barreira(float x) {
#if defined(__GNUC__) || defined(__clang__)
    __asm__ volatile("" : "+x"(x));
#else
    volatile float v = x; x = v;
#endif
    return x;
}
inline float mul(float a, float b) { return nrm(barreira(nrm(a) * nrm(b))); }
inline float add(float a, float b) { return nrm(barreira(nrm(a) + nrm(b))); }
inline std::uint32_t clipBits(const float v[3], float lim) { // math::clipBits
    const std::uint32_t w = bits(lim);
    const std::int32_t limite = std::int32_t((w & 0x7F800000u) ? (w & 0x7FFFFFFFu) : 0x007FFFFFu);
    std::uint32_t pos = 0, neg = 0;
    for (int i = 0; i < 3; ++i) {
        const std::uint32_t b = bits(v[i]);
        if (std::int32_t(b) > limite) pos |= 1u << i;
        if (std::int32_t(b ^ 0x80000000u) > limite) neg |= 1u << i;
    }
    static const std::uint8_t spread[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    return spread[pos] | (std::uint32_t(spread[neg]) << 1u);
}



struct Vertice { float clip[4]; float uv[3]; std::uint32_t codigo; float cor[4]; };


// PX21 V80yf (etapa 21): so a ESCOLHA dos triangulos (o "aceitos" do V80eg) com contas normais do PC, 4 vertices por vez:
// sem arredondamento para zero nem normalizacao de cada conta (a imitacao da VU1 so importava para os pedacos da CPU, que
// nao existem mais: o recorte e da placa). Mesmas regras: emenda, bits f, todos fora do mesmo lado, todos atras e costas.
// 1/0 vira +-maximo (como o DIV da VU1). Conferido contra recortar() com PX21_RECORTE_CONFERIR=1.
inline void aceitosRapido(const std::uint8_t *crus, std::uint32_t n, const float *m, bool inteira, int modoMarca,
                          std::vector<std::uint32_t> &aceitos) {
    aceitos.clear();
    if (n < 3u) return;
    static thread_local std::vector<float> q, sx, sy, sw;
    static thread_local std::vector<std::uint32_t> cod;
    const std::uint32_t n4 = (n + 3u) & ~3u;
    q.resize(n4); sx.resize(n4); sy.resize(n4); sw.resize(n4); cod.resize(n4);
    const __m128 mm[16] = {_mm_set1_ps(m[0]), _mm_set1_ps(m[1]), _mm_set1_ps(m[2]), _mm_set1_ps(m[3]), _mm_set1_ps(m[4]), _mm_set1_ps(m[5]),
                           _mm_set1_ps(m[6]), _mm_set1_ps(m[7]), _mm_set1_ps(m[8]), _mm_set1_ps(m[9]), _mm_set1_ps(m[10]), _mm_set1_ps(m[11]),
                           _mm_set1_ps(m[12]), _mm_set1_ps(m[13]), _mm_set1_ps(m[14]), _mm_set1_ps(m[15])};
    const __m128 um = _mm_set1_ps(1.0f), c16 = _mm_set1_ps(1.0f / 16.0f), c2048 = _mm_set1_ps(2048.0f), c10001 = _mm_set1_ps(deBits(0x447A0666u));
    const __m128 lim = _mm_set1_ps(1000.0f), mlim = _mm_set1_ps(-1000.0f), maximo = _mm_set1_ps(deBits(0x7F7FFFFFu));
    const __m128 sinal = _mm_set1_ps(-0.0f), zero = _mm_setzero_ps();
    for (std::uint32_t v0 = 0; v0 < n; v0 += 4u) {
        alignas(16) std::int32_t iv[3][4] = {};
        const std::uint32_t k4 = n - v0 < 4u ? n - v0 : 4u;
        for (std::uint32_t j = 0; j < k4; ++j) for (int k = 0; k < 3; ++k) std::memcpy(&iv[k][j], crus + 48u * (v0 + j) + 4 * k, 4);
        __m128 P[3];
        for (int k = 0; k < 3; ++k) {
            const __m128i x = _mm_load_si128(reinterpret_cast<const __m128i *>(iv[k]));
            P[k] = inteira ? _mm_mul_ps(_mm_cvtepi32_ps(x), c16) : _mm_castsi128_ps(x);
        }
        __m128 cl[4];
        for (int k = 0; k < 4; ++k)
            cl[k] = _mm_add_ps(_mm_add_ps(_mm_mul_ps(mm[k], P[0]), _mm_mul_ps(mm[4 + k], P[1])), _mm_add_ps(_mm_mul_ps(mm[8 + k], P[2]), mm[12 + k]));
        // q = 1/w; w = +-0 -> +-maximo (DIV da VU1); |q| infinito tambem vira maximo
        __m128 qv = _mm_div_ps(um, cl[3]);
        const __m128 sq = _mm_and_ps(qv, sinal);
        qv = _mm_or_ps(_mm_min_ps(_mm_andnot_ps(sinal, qv), maximo), sq);
        const __m128 X = _mm_mul_ps(cl[0], qv), Y = _mm_mul_ps(cl[1], qv);
        const __m128 g0 = _mm_sub_ps(X, c2048), g1 = _mm_sub_ps(Y, c2048), g2 = _mm_sub_ps(c10001, cl[3]);
        const __m128i c = _mm_or_si128(
            _mm_or_si128(_mm_or_si128(_mm_and_si128(_mm_castps_si128(_mm_cmpgt_ps(g0, lim)), _mm_set1_epi32(1)),
                                      _mm_and_si128(_mm_castps_si128(_mm_cmpgt_ps(g1, lim)), _mm_set1_epi32(4))),
                         _mm_and_si128(_mm_castps_si128(_mm_cmpgt_ps(g2, lim)), _mm_set1_epi32(16))),
            _mm_or_si128(_mm_or_si128(_mm_and_si128(_mm_castps_si128(_mm_cmplt_ps(g0, mlim)), _mm_set1_epi32(2)),
                                      _mm_and_si128(_mm_castps_si128(_mm_cmplt_ps(g1, mlim)), _mm_set1_epi32(8))),
                         _mm_and_si128(_mm_castps_si128(_mm_cmplt_ps(g2, mlim)), _mm_set1_epi32(32))));
        _mm_storeu_ps(&q[v0], qv); _mm_storeu_ps(&sx[v0], X); _mm_storeu_ps(&sy[v0], Y); _mm_storeu_ps(&sw[v0], cl[3]);
        _mm_storeu_si128(reinterpret_cast<__m128i *>(&cod[v0]), c);
        (void)zero;
    }
    for (std::uint32_t i = 0; i + 2u < n; ++i) {
        const std::uint32_t c0 = cod[i], c1 = cod[i + 1u], c2 = cod[i + 2u];
        if (!c2 && !c1 && !c0) continue;                     // f[i+2] = 0: triangulo todo dentro da guarda
        std::uint32_t marcas; std::memcpy(&marcas, crus + 48u * (i + 2u) + 24u, 4);
        if (marcas & 0x8000u) continue;
        if (modoMarca) {
            const double x0 = sx[i], y0 = sy[i], x1 = sx[i + 1u], y1 = sy[i + 1u], x2 = sx[i + 2u], y2 = sy[i + 2u];
            double area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
            if ((bits(sw[i]) ^ bits(sw[i + 1u]) ^ bits(sw[i + 2u])) & 0x80000000u) area = -area;
            const bool costas = (area > 0.0) == bool(marcas & 0x4000u);
            if (costas == (modoMarca == 1)) continue;
        }
        // f[v] = 0x3FFF - cod[v] quando algum dos ultimos 3 tem codigo; a/b como no recortar()
        const auto fde = [&](std::uint32_t v) -> std::uint32_t {
            std::uint32_t o = 0; for (std::uint32_t k = v >= 2u ? v - 2u : 0u; k <= v; ++k) o |= cod[k];
            return o ? ((0x3FFFu - cod[v]) & 0x3FFFu) : 0u; };
        const std::uint32_t f2 = fde(i + 2u);
        if (!f2) continue;
        std::uint32_t a = fde(i), b = fde(i + 1u);
        if (a) a = 0x3FFFu - a;
        if (b) b = 0x3FFFu - b;
        if (a & b & (0x3FFFu - f2) & 15u) continue;
        const float mq = std::max(q[i], std::max(q[i + 1u], q[i + 2u]));
        if (mq < 0.0f) continue;                             // todos atras da camera
        aceitos.push_back(i);
    }
}

} // namespace px21recorte
