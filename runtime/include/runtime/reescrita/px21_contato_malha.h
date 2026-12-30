// PX21 V80zr: contato de uma ESFERA (personagem, golpe) com uma MALHA de triangulos em faixa. Escrito direto para o PC no lugar do programa da
// VU0 convertido (Vu0Direct55.cpp, 670 KB): primeiro a face; se a esfera cai fora dela, as tres arestas. Mesmas contas, na mesma ordem e com o
// mesmo arredondamento (para zero), para a fisica do jogo nao mudar em nada: conferido com testes_rodadas/dx/contato.cpp.
// Portavel: SSE2 no x64, NEON no ARM (px21_simd.h).
#pragma once
#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "px21_simd.h"
namespace px21contato {
constexpr uint32_t kMaxContatos = 18; // o jogo reserva 18 lugares
struct Contato { float ponto[3]; uint32_t marca; float normal[3]; float fundo; }; // fundo = quanto a esfera entrou
// marcas da 4a palavra de cada vertice (valem para o triangulo que ele fecha)
enum Marca : uint32_t { kFechaTriangulo = 64, kInvertido = 256, kContinua = 128 }; // aresta k (0..2): 1 << 2k = so pela frente; 2 << 2k = sempre
namespace detalhe {
inline __m128 rep(float x) { return _mm_set1_ps(x); }
inline float x1(__m128 v) { return _mm_cvtss_f32(v); }
inline float mul(float a, float b) { return x1(_mm_mul_ss(_mm_set_ss(a), _mm_set_ss(b))); } // (intrinsecos: o compilador nao junta em multiplica-e-soma)
inline __m128 cruz(__m128 a, __m128 b) {
    const __m128 a1 = _mm_shuffle_ps(a, a, _MM_SHUFFLE(3, 0, 2, 1)), b1 = _mm_shuffle_ps(b, b, _MM_SHUFFLE(3, 1, 0, 2)), a2 = _mm_shuffle_ps(a, a, _MM_SHUFFLE(3, 1, 0, 2)), b2 = _mm_shuffle_ps(b, b, _MM_SHUFFLE(3, 0, 2, 1));
    return _mm_sub_ps(_mm_mul_ps(a1, b1), _mm_mul_ps(b2, a2));
}
inline float soma3(__m128 p) { return x1(_mm_add_ss(_mm_add_ss(p, _mm_shuffle_ps(p, p, 1)), _mm_shuffle_ps(p, p, 2))); } // (x + y) + z
inline float ponto(__m128 a, __m128 b) { return soma3(_mm_mul_ps(a, b)); }
inline bool positivo(float v) { return v >= FLT_MIN; }  // numero pequeno demais conta como zero, como no console
inline bool negativo(float v) { return v <= -FLT_MIN; }
inline float inverso(float quadrado) { const float a = std::fabs(quadrado); if (a < FLT_MIN) return FLT_MAX; return x1(_mm_div_ss(_mm_set_ss(1.0f), _mm_sqrt_ss(_mm_set_ss(a)))); } // 1 / tamanho
struct ParaZero { int antes = std::fegetround(); ParaZero() { std::fesetround(FE_TOWARDZERO); } ~ParaZero() { std::fesetround(antes); } };
}
// matriz = 4 colunas; vertices = x, y, z e marca; antes = centro da esfera no quadro anterior; raio[0] = raio, raio[3] = alcance da procura
inline uint32_t esferaMalha(const float matriz[16], const float *vertices, uint32_t maxVertices, const float centro[3], const float antes[3], const float raio[4], Contato *saida) {
    using namespace detalhe; const ParaZero modo;
    const __m128 m0 = _mm_loadu_ps(matriz), m1 = _mm_loadu_ps(matriz + 4), m2 = _mm_loadu_ps(matriz + 8), m3 = _mm_loadu_ps(matriz + 12);
    const __m128 c = _mm_setr_ps(centro[0], centro[1], centro[2], 0.0f), ca = _mm_setr_ps(antes[0], antes[1], antes[2], 0.0f);
    const float r = raio[0], alcance = std::fabs(raio[3]), alcance2 = mul(raio[3], raio[3]), kMin = 0.0001f;
    const float perto = x1(_mm_castsi128_ps(_mm_cvtsi32_si128(0x38d1b717))); (void)kMin;
    __m128 v[3] = {_mm_setzero_ps(), _mm_setzero_ps(), _mm_setzero_ps()}; uint32_t n = 0;
    const auto guardar = [&](__m128 normal, float distancia, uint32_t marca) {
        Contato &s = saida[n++]; float t[4]; _mm_storeu_ps(t, _mm_sub_ps(c, _mm_mul_ps(normal, rep(r)))); std::memcpy(s.ponto, t, 12); s.marca = marca;
        _mm_storeu_ps(t, normal); std::memcpy(s.normal, t, 12); s.fundo = x1(_mm_sub_ss(_mm_set_ss(r), _mm_set_ss(distancia)));
    };
    for (uint32_t i = 0; i < maxVertices; ++i) {
        const float *q = vertices + size_t(i) * 4u; uint32_t marca; std::memcpy(&marca, q + 3, 4);
        v[0] = v[1]; v[1] = v[2];
        v[2] = _mm_add_ps(_mm_add_ps(_mm_add_ps(m3, _mm_mul_ps(m0, rep(q[0]))), _mm_mul_ps(m1, rep(q[1]))), _mm_mul_ps(m2, rep(q[2])));
        const bool ultimo = (marca & kContinua) == 0; // sem a marca = ultimo vertice
        if (marca & kFechaTriangulo) {
            if (n == kMaxContatos) break;
            const bool inv = (marca & kInvertido) != 0; const __m128 ini[3] = {inv ? v[1] : v[0], inv ? v[2] : v[1], inv ? v[0] : v[2]}; // onde comeca cada aresta
            const __m128 ar[3] = {inv ? _mm_sub_ps(v[0], v[1]) : _mm_sub_ps(v[1], v[0]), inv ? _mm_sub_ps(v[1], v[2]) : _mm_sub_ps(v[2], v[1]), inv ? _mm_sub_ps(v[2], v[0]) : _mm_sub_ps(v[0], v[2])};
            const __m128 normal = inv ? cruz(ar[1], ar[0]) : cruz(ar[0], ar[1]); const float lado = ponto(_mm_sub_ps(c, v[0]), normal), q1 = inverso(ponto(normal, normal)), dist = mul(lado, q1);
            if (!(dist > alcance)) {
                const bool frente = !std::signbit(lado); const auto vale = [&](int k) { return (marca & (2u << (2 * k))) || (frente && (marca & (1u << (2 * k)))); };
                bool fora = negativo(dist) && negativo(ponto(_mm_sub_ps(ca, v[0]), normal)); // atras da face agora e no quadro anterior
                for (int k = 0; k < 3 && !fora; ++k) fora = positivo(ponto(_mm_sub_ps(c, ini[k]), cruz(ar[k], normal)));
                if (!fora) guardar(_mm_mul_ps(normal, rep(q1)), dist, marca);
                else if (dist > perto) for (int k = 0; k < 3; ++k) if (vale(k)) {
                    const float t2 = ponto(ar[k], ar[k]), t = ponto(_mm_sub_ps(c, ini[k]), ar[k]); if (!(t2 > perto) || negativo(t) || t > t2) continue; // o ponto mais perto precisa cair dentro da aresta
                    const float qa = inverso(t2); const __m128 d = _mm_sub_ps(_mm_sub_ps(c, ini[k]), _mm_mul_ps(_mm_mul_ps(ar[k], rep(qa)), rep(mul(t, qa)))); const float d2 = ponto(d, d);
                    if (d2 > alcance2 || !(d2 > perto)) continue;
                    const float qd = inverso(d2); guardar(_mm_mul_ps(d, rep(qd)), mul(d2, qd), marca + 512u); break; // 512 = contato de aresta
                }
            }
        }
        if (ultimo) break;
    }
    return n;
}
} // namespace px21contato
