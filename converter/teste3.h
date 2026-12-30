// runtime de mentira para a conferencia (conferir.py)
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <csetjmp>
#include <sys/resource.h>
#include <sys/time.h>
#include <unistd.h>
// NaN sempre igual (0x7FC00000): numa conta com dois NaN o processador devolve um ou outro conforme a ordem dos operandos, que o compilador escolhe
inline float cNan(float x) { return x != x ? std::bit_cast<float>(0x7FC00000u) : x; }
inline __m128 cNanV(__m128 x) { const __m128 n = _mm_cmpunord_ps(x, x); return _mm_or_ps(_mm_andnot_ps(n, x), _mm_and_ps(n, _mm_castsi128_ps(_mm_set1_epi32(0x7FC00000)))); }
#undef FPU_ADD_S
#undef FPU_SUB_S
#undef FPU_MUL_S
#undef FPU_DIV_S
#undef PS2_VADD
#undef PS2_VSUB
#undef PS2_VMUL
#define FPU_ADD_S(a, b) cNan((float)(a) + (float)(b))
#define FPU_SUB_S(a, b) cNan((float)(a) - (float)(b))
#define FPU_MUL_S(a, b) cNan((float)(a) * (float)(b))
#define FPU_DIV_S(a, b) cNan((float)(a) / (float)(b))
#define PS2_VADD(a, b) cNanV(_mm_add_ps(a, b))
#define PS2_VSUB(a, b) cNanV(_mm_sub_ps(a, b))
#define PS2_VMUL(a, b) cNanV(_mm_mul_ps(a, b))
#undef PC_LIXO
#define PC_LIXO(...) __VA_ARGS__
#define LG(g, n) g = teste::lixo(n);
#define LV(g, n) px21PcBaixa(g, int64_t(teste::lixo(n)));
#define LF(g, n) g = teste::lixoF(n);
namespace teste {
// V81q: mascaras (bit 0-31 = r, 32-63 = f): o que o alvo de cada chamada le; o resto pode diferir entre as versoes
struct Masc { uint32_t alvo; uint64_t m, d; }; // V81r: d = o que ele devolve alem do resultado
 extern const Masc M[]; extern const size_t NM;
inline uint64_t lixo(int n) { return uint64_t(int64_t(int32_t(0x01230000 + n * 0x940))); }
inline float lixoF(int n) { return 3.25f + float(n); }
inline uint64_t mascara(uint32_t a) { size_t i = 0, j = NM; while (i < j) { const size_t k = (i + j) / 2; if (M[k].alvo < a) i = k + 1; else j = k; } return i < NM && M[i].alvo == a ? M[i].m : ~0ull; }
inline uint64_t devolve(uint32_t a) { size_t i = 0, j = NM; while (i < j) { const size_t k = (i + j) / 2; if (M[k].alvo < a) i = k + 1; else j = k; } return i < NM && M[i].alvo == a ? M[i].d : 0ull; }
constexpr uint64_t kPonteiro = 0xFFull << 4 | 3ull << 2 | 1ull << 29 | 1ull << 31 | 0xFFull << (32 + 12), kVolta = 3ull << 2 | 0xFFull << 16 | 7ull << 28 | 1ull << 32 | 0xFFFull << (32 + 20);
#ifndef PILHA
#define PILHA 0x1F00000u
#endif
constexpr uint32_t kPilha = PILHA;
constexpr size_t kRam = 32u << 20;
struct Grav { uint32_t e; uint64_t v; };
struct Est { uint64_t h = 0, passos = 0, sem = 0; bool falhou = false, parou = false; std::vector<Grav> g; std::vector<uint64_t> cham; } inline E;
inline uint64_t mistura(uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdull; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull; return x ^ (x >> 33); }
inline uint64_t sorte() { return E.sem = mistura(E.sem + 0x9E3779B97F4A7C15ull); }
inline sigjmp_buf Salto; inline uint8_t *R = nullptr; inline uint8_t *Suja = nullptr;
inline uint64_t resumo(const R5900Context *c, uint64_t mk = ~0ull) {
    uint64_t h = 7; const auto m = [&](const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i += 4) { uint32_t w = 0; std::memcpy(&w, b + i, n - i < 4 ? n - i : 4); h = mistura(h ^ w); } };
    for (int i = 1; i < 32; ++i) if (mk >> i & 1) m(&c->r[i], 8);
    for (int i = 0; i < 32; ++i) if (mk >> (32 + i) & 1) { uint32_t w; std::memcpy(&w, &c->f[i], 4); if ((w & 0x7F800000u) == 0x7F800000u && (w & 0x7FFFFFu)) w = 0x7FC00000u; m(&w, 4); }
    for (int i = 0; i < 32; ++i) for (int k = 0; k < 4; ++k) { uint32_t w; std::memcpy(&w, (const char *)&c->vu0_vf[i] + 4 * k, 4); if ((w & 0x7F800000u) == 0x7F800000u && (w & 0x7FFFFFu)) w = 0x7FC00000u; m(&w, 4); }
    m(&c->hi, 8); m(&c->lo, 8); m(&c->hi1, 8); m(&c->lo1, 8); m(&c->fcr31, 4); m(&c->sa, 4); m(c->vi, 32); return h;
}
inline uint32_t semente(uint64_t s, int k) { // valores com cara de jogo: ponteiros na RAM, inteiros pequenos, floats
    const uint64_t x = mistura(s + k); switch (x & 7u) { case 0: return uint32_t(x >> 8) & 15u; case 1: return uint32_t(x >> 40) % 300u; case 2: { float f = float(int32_t(x >> 32) % 2000) / 16.0f; uint32_t w; std::memcpy(&w, &f, 4); return w; } case 3: return 0xC0000000u + (uint32_t(x >> 9) & 0x7FFFFFu); default: return 0x100000u + (uint32_t(x >> 20) & 0xFFFFF0u); }
}
inline void preencher(R5900Context *c, uint64_t s, bool tudo) {
    for (int i = 1; i < 32; ++i) { if (!tudo && ((i >= 16 && i <= 23) || i >= 28)) continue; const int64_t v = int32_t(semente(s, i)); std::memcpy(&c->r[i], &v, 8); if (tudo) { const uint64_t a = mistura(s ^ i); std::memcpy((char *)&c->r[i] + 8, &a, 8); } }
    for (int i = 0; i < (tudo ? 32 : 20); ++i) c->f[i] = float(int32_t(mistura(s + 77 + i)) % 4000) / 16.0f;
    if (tudo) for (int i = 1; i < 32; ++i) for (int k = 0; k < 4; ++k) ((float *)&c->vu0_vf[i])[k] = float(int32_t(mistura(s + 200 + i * 4 + k)) % 4000) / 16.0f;
}
inline void estragar(R5900Context *c, uint64_t s, uint64_t dv = 0) { // depois da chamada: resultado sorteado, volateis com lixo conhecido
    for (int i = 1; i < 26; ++i) { if (i >= 16 && i <= 23) continue; const int64_t v = i == 2 || i == 3 ? int64_t(int32_t(semente(s, i))) : int64_t(lixo(i)); std::memcpy(&c->r[i], &v, 8); if (i < 4) { const uint64_t a = mistura(s ^ i); std::memcpy((char *)&c->r[i] + 8, &a, 8); } }
    { const int64_t v = int64_t(lixo(31)); std::memcpy(&c->r[31], &v, 8); }
    for (int i = 0; i < 20; ++i) c->f[i] = i ? lixoF(i) : float(int32_t(mistura(s + 77)) % 4000) / 16.0f;
    for (int i = 1; i < 32; ++i) if (dv >> i & 1) { const int64_t v = int32_t(semente(s, i)); std::memcpy(&c->r[i], &v, 8); }
    for (int i = 1; i < 32; ++i) if (dv >> (32 + i) & 1) c->f[i] = float(int32_t(mistura(s + 77 + i)) % 4000) / 16.0f;
}
struct RT {
    using K = int;
    static void cheio() { if (E.cham.size() > 20000u) siglongjmp(Salto, 2); }
    void passo() { if (++E.passos > 400u) siglongjmp(Salto, 2); }
    bool eeCheckpointDue(uint32_t = 32u) { passo(); const bool p = (sorte() & 15u) == 0u; E.parou |= p; return p; }
    bool dispatchGuestBranch(uint8_t *, R5900Context *c, uint32_t alvo, uint32_t, uint32_t ret, int kind, const char *) { return chama(c, alvo, ret, kind); }
    bool chama(R5900Context *c, uint32_t alvo, uint32_t ret, int kind = 0) { passo(); const uint64_t mk = kind == 1 ? kPonteiro : mascara(alvo); E.cham.push_back(mistura(resumo(c, mk) ^ alvo)); const uint64_t s = sorte(); if (kind == 1 || mk != ~0ull) estragar(c, s, kind == 1 ? 0ull : devolve(alvo)); else preencher(c, s, false); if ((s & 127u) == 0u) { c->pc = alvo + 4u; E.falhou = true; return false; } c->pc = ret; return true; }
    bool hasFunction(uint32_t) { return true; }
#define PX(T, n) T Load##n(uint8_t *, R5900Context *, uint32_t a) { cheio(); E.cham.push_back(mistura(a ^ n)); return T(sorte()); } void Store##n(uint8_t *, R5900Context *, uint32_t a, T v) { cheio(); uint64_t w = 0; std::memcpy(&w, &v, sizeof(T)); E.cham.push_back(mistura(w + a * 31ull)); }
    PX(uint8_t, 8) PX(uint16_t, 16) PX(uint32_t, 32) PX(uint64_t, 64)
#undef PX
    __m128i Load128(uint8_t *, R5900Context *, uint32_t a) { E.cham.push_back(mistura(a ^ 128)); return _mm_set1_epi32(int(sorte())); }
    void Store128(uint8_t *, R5900Context *, uint32_t a, __m128i v) { uint64_t w[2]; std::memcpy(w, &v, 16); E.cham.push_back(mistura(w[0] + w[1] * 3 + a * 31ull)); }
    void handleSyscall(uint8_t *, R5900Context *c, uint32_t n = 0) { E.cham.push_back(mistura(resumo(c) ^ n)); passo(); preencher(c, sorte(), false); }
    template <class X> void SignalException(R5900Context *, X) {}
    void executeVU0Microprogram(uint8_t *, R5900Context *c, uint32_t a) { E.cham.push_back(mistura(resumo(c) ^ a)); passo(); preencher(c, sorte(), false); }
    void handleBreak(uint8_t *, R5900Context *c) { E.cham.push_back(resumo(c)); passo(); }
};
inline bool chamar(uint8_t *, R5900Context *c, RT *rt, uint32_t alvo, uint32_t, uint32_t ret) { return rt->chama(c, alvo, ret); }
inline bool ponto(RT *rt, uint32_t c = 32u) { return rt->eeCheckpointDue(c); }
// V81r: resposta de um desvio nosso
struct Qualquer { uint64_t v; template <class T, class = std::enable_if_t<std::is_arithmetic_v<T>>> operator T() const { if constexpr (std::is_same_v<T, bool>) return v & 1u; else if constexpr (std::is_floating_point_v<T>) return T(int32_t(v) % 2000) / T(16); else return T(semente(v, 3)); } };
template <class T> auto operator>>(const Qualquer &q, T n) { return uint32_t(q) >> n; } template <class T> auto operator&(const Qualquer &q, T n) { return uint32_t(q) & n; } template <class T> auto operator+(const Qualquer &q, T n) { return uint32_t(q) + n; } template <class T> bool operator!=(const Qualquer &q, T n) { return T(q) != n; } template <class T> bool operator==(const Qualquer &q, T n) { return T(q) == n; } template <class T> bool operator>(const Qualquer &q, T n) { return T(q) > n; } template <class T> bool operator<(const Qualquer &q, T n) { return T(q) < n; }
inline void arg(uint64_t &h, R5900Context *c) { if (c) h = mistura(h ^ resumo(c)); }
inline void arg(uint64_t &, const uint8_t *) {} inline void arg(uint64_t &, RT *) {} inline void arg(uint64_t &, const char *) {}
inline void arg(uint64_t &h, __m128 v) { float f[4]; std::memcpy(f, &v, 16); for (float x : f) h = mistura(h ^ std::bit_cast<uint32_t>(cNan(x))); }
inline void arg(uint64_t &h, const Qualquer &q) { h = mistura(h ^ q.v); }
template <class T> std::enable_if_t<std::is_arithmetic_v<T> || std::is_enum_v<T>> arg(uint64_t &h, T x) { if constexpr (std::is_floating_point_v<T>) h = mistura(h ^ std::bit_cast<uint32_t>(cNan(float(x)))); else h = mistura(h ^ uint64_t(x)); }
template <class T> void sai(T &&x) { using U = std::remove_reference_t<T>; if constexpr (std::is_lvalue_reference_v<T &&> && !std::is_const_v<U> && std::is_integral_v<U>) x = U(sorte()); }
template <class... A> Qualquer L(A &&...a) { uint64_t h = 5; (arg(h, a), ...); return {h}; }
template <unsigned N> void vf(const char *n, R5900Context *c, RT *, uint32_t a) { E.cham.push_back(mistura(a * 7ull ^ uint8_t(*n) ^ resumo(c))); for (int k = 0; k < 4; ++k) ((float *)&c->vu0_vf[N])[k] = float(int32_t(sorte()) % 4000) / 16.0f; }
template <class... A> Qualquer gancho(const char *n, A &&...a) { uint64_t h = 9; for (; *n; ++n) h = mistura(h ^ uint8_t(*n)); (arg(h, a), ...); RT::cheio(); E.cham.push_back(h); (sai(std::forward<A>(a)), ...); return {sorte()}; }
using Fn = void (*)(uint8_t *, R5900Context *, RT *);
struct Par { const char *nome; Fn a, b; uint32_t pc; };
inline void sinal(int s) { siglongjmp(Salto, s == SIGALRM ? 2 : 100 + s); } // laco sem fim: rodada cortada
inline void prazo(int ms) { itimerval t{{0, 0}, {ms / 1000, (ms % 1000) * 1000}}; setitimer(ITIMER_REAL, &t, nullptr); }
inline int roda(Fn f, uint64_t s, uint32_t pc, uint64_t &h, R5900Context &c, uint8_t *ram, uint64_t volta) {
    E = Est{}; E.sem = s; std::memset((void *)&c, 0, sizeof(c)); preencher(&c, s, true); c.pc = pc; ((float *)&c.vu0_vf[0])[3] = 1.0f; const uint32_t sp = kPilha, ra = 0x222220u; uint64_t v = sp; std::memcpy(&c.r[29], &v, 8); v = ra; std::memcpy(&c.r[31], &v, 8);
    RT rt; const int r = sigsetjmp(Salto, 1); if (!r) { prazo(300); f(ram, &c, &rt); while (E.parou && !E.falhou) { E.parou = false; f(ram, &c, &rt); } } // parou no laco: retoma como o agendador
    prazo(0);
    h = r ? 99u : E.falhou ? c.pc : mistura(resumo(&c, c.pc == 0x222220u ? volta : ~0ull) ^ c.pc); for (const uint64_t x : E.cham) h = mistura(h ^ x); return r;
}
inline int tudo(const Par *T, size_t n, int rodadas) {
    { rlimit l{2500u << 20, 2500u << 20}; setrlimit(RLIMIT_AS, &l); } // nunca tomar a memoria do PC
    std::signal(SIGALRM, sinal); std::signal(SIGSEGV, sinal); std::signal(SIGFPE, sinal); std::signal(SIGBUS, sinal); std::signal(SIGILL, sinal);
    // tres memorias: a de base (imutavel), e uma para cada versao; so as paginas sujas sao comparadas e refeitas
    uint8_t *base = (uint8_t *)aligned_alloc(4096, kRam + 4096), *A = (uint8_t *)aligned_alloc(4096, kRam + 4096), *B = (uint8_t *)aligned_alloc(4096, kRam + 4096);
    for (size_t i = 0; i < kRam + 4096; i += 4) { const uint32_t w = semente(12345u, int(i >> 2)); std::memcpy(base + i, &w, 4); }
    std::memcpy(A, base, kRam + 4096); std::memcpy(B, base, kRam + 4096);
    size_t dif = 0, completas = 0, cortadas = 0, caidas = 0, nunca = 0; static R5900Context ca, cb;
    for (size_t i = 0; i < n; ++i) {
        size_t ok = 0; bool ruim = false; const uint64_t volta = mascara(T[i].pc) == ~0ull ? ~0ull : kVolta | devolve(T[i].pc);
        for (int k = 0; k < rodadas && !ruim; ++k) {
            uint64_t ha, hb; const uint64_t s = mistura(k * 7919ull + T[i].pc); const int ra = roda(T[i].a, s, T[i].pc, ha, ca, A, volta); const size_t na = E.cham.size(); const std::vector<uint64_t> CA = E.cham; const int rb = roda(T[i].b, s, T[i].pc, hb, cb, B, volta); const size_t nb = E.cham.size();
            if (ra == 0 && rb == 0) { ++ok; ++completas; } else if (ra == 2 || rb == 2) ++cortadas; else ++caidas;
            for (uint8_t *q : {A, B}) std::memcpy(q + kPilha - 0x10000u, base + kPilha - 0x10000u, 0x10000u); // pilha abaixo da funcao: sobra, nao e resultado
            const bool parou = ra != 0 && ra == rb && ha == hb;
            bool mem = true; uint32_t onde = 0, va = 0, vb = 0; if (parou) { std::memcpy(A, base, kRam); std::memcpy(B, base, kRam); } else if (k % 20 == 19 || k + 1 == rodadas || ha != hb) { mem = std::memcmp(A, B, kRam) == 0;
                if (!mem) { mem = true; for (uint32_t x = 0; x < kRam; x += 4) { uint32_t p, q; std::memcpy(&p, A + x, 4); std::memcpy(&q, B + x, 4); if (p == q) continue; const auto nan = [](uint32_t w) { return (w & 0x7F800000u) == 0x7F800000u && (w & 0x7FFFFFu); }; if (nan(p) && nan(q)) continue; mem = false; onde = x; va = p; vb = q; break; } }
                std::memcpy(A, base, kRam); std::memcpy(B, base, kRam); }
            if (ra != rb || ha != hb || !mem) { ruim = true; ++dif; if (dif < 9) { std::printf("DIFERENTE %s rodada %d saida %d/%d chamadas %zu/%zu%s %x: %08x %08x |", T[i].nome, k, ra, rb, na, nb, mem ? "" : " memoria", onde, va, vb);
                for (int g = 1; g < 32; ++g) if (std::memcmp(&ca.r[g], &cb.r[g], 16)) { uint64_t p, q; std::memcpy(&p, &ca.r[g], 8); std::memcpy(&q, &cb.r[g], 8); std::printf(" r%d %llx %llx", g, (unsigned long long)p, (unsigned long long)q); }
                for (int g = 0; g < 32; ++g) if (std::memcmp(&ca.f[g], &cb.f[g], 4)) std::printf(" f%d %a %a", g, ca.f[g], cb.f[g]);
                for (int i = 0; i < 32; ++i) for (int k2 = 0; k2 < 4; ++k2) { uint32_t w1, w2; std::memcpy(&w1, (const char *)&ca.vu0_vf[i] + 4 * k2, 4); std::memcpy(&w2, (const char *)&cb.vu0_vf[i] + 4 * k2, 4); if (w1 != w2) std::printf(" vf%d.%c %08x %08x", i, "xyzw"[k2], w1, w2); }
                if (ca.lo != cb.lo || ca.hi != cb.hi) std::printf(" hi/lo"); for (size_t q2 = 0; q2 < na && q2 < CA.size() && q2 < E.cham.size(); ++q2) if (CA[q2] != E.cham[q2]) { std::printf(" 1a chamada diferente %zu", q2); break; }
                std::printf("%s fcr %x %x pc %x %x\n", std::memcmp(ca.vu0_vf, cb.vu0_vf, sizeof(ca.vu0_vf)) ? " vf" : "", ca.fcr31, cb.fcr31, ca.pc, cb.pc); } }
        }
        if (!ok) ++nunca;
    }
    std::printf("diferentes=%zu | rodadas completas=%zu cortadas=%zu com queda igual=%zu | funcoes que nunca terminaram=%zu\n", dif, completas, cortadas, caidas, nunca); return 0;
}
} // namespace teste
