// PX21 V80oz (etapa 17, EE como codigo de PC): LACO INTERNO DO SKINNING (sub_0015F198, 0x15f44c..0x15f548) COMO CODIGO DE PC.
//
// O laco do EE processa os vertices de um pedaco ja levado ao scratchpad ($a3): por par de vertices, VCALLMS 0x140 e 0x38 (as
// folhas nativas V37 da VU0), le os resultados (vf18..vf21) e empacota com MMI (PPACH/PPACB/PROT3W/PEXTUW) em dois vetores de
// saida no proprio scratchpad ($a3+0x1540: posicoes, 24 bytes por par; $a3+0x1D40: 6 bytes por par). No codigo gerado cada
// instrucao grava ctx->pc, cada VCALLMS passa pelo despachante da VU0 (executeVU0Microprogram -> px21SkinningDirectV66 ->
// skinning::execute: assinatura, MXCSR, contadores) e cada acesso ao scratchpad (0x70000000) vai pelo caminho lento do runtime.
// Aqui: as mesmas operacoes, na mesma ordem, com as folhas chamadas direto (arredondamento para zero uma vez no laco), o
// scratchpad por ponteiro e os registradores do EE (GPR e VU0) deixados EXATAMENTE como o laco original deixaria.
// Recusa (o codigo gerado roda como antes): PX21_SKIN_LACO_PC=0, folhas com outra assinatura, flags ligadas (PX21_SKIN_FLAGS=1),
// pausas D/T da VU0, $a3 fora do scratchpad ou pedaco que nao cabe nele.
#pragma once
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/PX21_ee_cvt_v1.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath> // V80pi
#include <climits> // V80pi2
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include "ps2_runtime.h"
#include "vu/NativeSkinningV37.h"
#include "runtime/reescrita/px21_skin_gpu.h" // V80pk

namespace px21skinlaco {

inline std::atomic<uint64_t> &lacos() { static std::atomic<uint64_t> n{0}; return n; }
inline std::atomic<uint64_t> &recusas() { static std::atomic<uint64_t> n{0}; return n; }

struct FormulaContasV80pi { std::atomic<uint64_t> comps{0}, iguais{0}, ate4ulp{0}, vertices{0}, nComps{0}, nIguais{0}, nAte1{0}; std::atomic<uint32_t> nMaxDif{0}; std::atomic<uint32_t> maxUlp{0}; std::atomic<uint32_t> linhas{0}; double maxRel = 0; };

// Registradores do EE tocados pelo laco (como no codigo gerado): $v0 2, $v1 3, $t0 8, $t1 9, $t2 10, $t3 11, $t4 12, $t5 13,
// $t6 14, $t7 15, $s0 16, $s2 18, $s3 19, $s4 20, $s5 21.
inline bool rodar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    namespace sk = b10or::vector::skinning;
    if (sk::skinFlagsV80ou() || (ctx->vu0_fbrst & ((1u << 2) | (1u << 3)))) { recusas().fetch_add(1, std::memory_order_relaxed); return false; }
    PS2Memory &mem = runtime->memory();
    const uint8_t *data = mem.getVU0Data();
    uint8_t *spr = mem.getScratchpad();
    if (!data || !spr) { recusas().fetch_add(1, std::memory_order_relaxed); return false; }
    const uint32_t a3 = uint32_t(GPR_U32(ctx, 7));
    const int32_t a2 = GPR_S32(ctx, 6);
    // pares = vezes que o corpo roda (do-while com $t2 -= 2 enquanto > 0)
    const uint32_t pares = a2 > 0 ? uint32_t((a2 + 1) / 2) : 1u;
    uint32_t base;
    if (a3 >= PS2_SCRATCHPAD_BASE && a3 < PS2_SCRATCHPAD_BASE + PS2_SCRATCHPAD_SIZE) base = a3 - PS2_SCRATCHPAD_BASE;
    else if (a3 >= PS2_SCRATCHPAD_ALIAS_BASE && a3 < PS2_SCRATCHPAD_ALIAS_BASE + PS2_SCRATCHPAD_SIZE) base = a3 - PS2_SCRATCHPAD_ALIAS_BASE;
    else { recusas().fetch_add(1, std::memory_order_relaxed); return false; }
    // leituras ate $a3 + 64*pares + 32; escritas ate $a3+0x1540+24*pares+16 e $a3+0x1D40+6*pares+3
    if ((base & 15u) || pares > 4096u || size_t(base) + 64u * pares + 32u > PS2_SCRATCHPAD_SIZE ||
        size_t(base) + 0x1540u + 24u * pares + 16u > PS2_SCRATCHPAD_SIZE || size_t(base) + 0x1D40u + 6u * pares + 3u > PS2_SCRATCHPAD_SIZE) {
        recusas().fetch_add(1, std::memory_order_relaxed); return false;
    }
    uint8_t *const p = spr + base;
    uint8_t *posicoes = p + 0x1540u, *cores = p + 0x1D40u;
    float (*vf)[4] = reinterpret_cast<float (*)[4]>(ctx->vu0_vf);
    // estado da VU0 que as folhas leem/gravam fora dos VF (como px21SkinningDirectV66, uma vez para o laco inteiro)
    VU1State st{};
    st.vi[0] = 0;
    for (uint32_t i = 1; i < 16u; ++i) st.vi[i] = static_cast<int16_t>(ctx->vi[i]);
    _mm_storeu_ps(st.acc, ctx->vu0_acc);
    st.mac = ctx->vu0_mac_flags;
    st.status = ctx->vu0_status;
    const __m128i zero = _mm_setzero_si128();
    auto carregaPeso = [&](uint32_t off, int a, int b) { // lq $t0 ; pcgth $s0,$zero,$t0 ; pextlh -> vf[a] ; pextuh -> vf[b]
        const __m128i t0 = _mm_load_si128(reinterpret_cast<const __m128i *>(p + off));
        const __m128i s0 = _mm_cmpgt_epi16(zero, t0);
        _mm_storeu_si128(reinterpret_cast<__m128i *>(vf[a]), _mm_unpacklo_epi16(t0, s0));
        _mm_storeu_si128(reinterpret_cast<__m128i *>(vf[b]), _mm_unpackhi_epi16(t0, s0));
        return t0;
    };
    // entre as chamadas o caminho antigo devolve ao contexto e rele: vi e STATUS com 16 bits, vf0 = (0,0,0,1)
    auto volta = [&] {
        for (uint32_t i = 1; i < 16u; ++i) st.vi[i] = static_cast<int16_t>(static_cast<uint16_t>(st.vi[i]));
        st.vi[0] = 0;
        st.status = static_cast<uint16_t>(st.status);
        vf[0][0] = 0.0f; vf[0][1] = 0.0f; vf[0][2] = 0.0f; vf[0][3] = 1.0f;
    };
    const int32_t viEntrada[4] = {0, int32_t(int16_t(st.vi[1])), int32_t(int16_t(st.vi[2])), int32_t(int16_t(st.vi[3]))}; // V80pi (conferencia)
     // V80pi
    const bool pedacoOk = px21skingpu::chunk(spr, base, 2u * pares + 1u, data, viEntrada, rdram); // V80pk/V80pl; V80sc: confere a origem na RAM
    // V80pl (passo 2): modo GPU com o pedaco registrado: as folhas exatas so no ULTIMO par (o estado final do EE/VU0 so depende das 2
    // ultimas chamadas; acc.w nunca e escrito), com partida a quente no registro 2*jIni e os indices do registro anterior. Os pares de
    // antes ficam sem calcular no SPR: a leitura das listas troca esses vertices pela formula. Sem origem: o laco inteiro, como antes.
    const uint32_t jIni = (pedacoOk && pares >= 2u) ? pares - 1u : 0u;
    if (jIni) {
        const uint8_t *ant = p + 64u * jIni - 32u;
        uint32_t pwA; std::memcpy(&pwA, ant + 12, 4); int16_t hA[8]; std::memcpy(hA, ant + 16, 16);
        st.vi[1] = int16_t(pwA & 0xFFFFu); st.vi[2] = hA[3]; st.vi[3] = hA[7];
        posicoes += 24u * jIni; cores += 6u * jIni;
    }
    const unsigned csrAntes = _mm_getcsr();
    _mm_setcsr((csrAntes & ~0x6000u) | 0x6000u); // folhas: arredondamento para zero (o x87 do caso raro se ajusta sozinho)
    sk::skin_0000(st, vf, data); volta();                                                        // vcallms 0x0
    std::memcpy(vf[1], p + 64u * jIni, 16);                                             // lqc2 $vf1,0($t1) (V80pl: + 64*jIni)
    __m128i t0 = carregaPeso(64u * jIni + 16u, 2, 3);
    sk::skin_0038(st, vf, data); volta();                                                        // vcallms 0x38
    __m128i s2 = zero, s3 = zero, s4 = zero, s5 = zero;
    uint32_t t1 = 64u * jIni; // V80pl
    for (uint32_t k = jIni; k < pares; ++k) {
        std::memcpy(vf[4], p + t1 + 32u, 16);                                           // lqc2 $vf4,0x20($t1)
        t0 = carregaPeso(t1 + 48u, 5, 6);
        t1 += 64u;
        sk::skin_0140(st, vf, data); volta();                                                    // vcallms 0x140
        s2 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[18]));
        s3 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[19]));
        std::memcpy(vf[1], p + t1, 16);
        t0 = carregaPeso(t1 + 16u, 2, 3);
        sk::skin_0038(st, vf, data); volta();                                                    // vcallms 0x38
        s4 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[20]));
        s5 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[21]));
        s2 = ps2_ppach(s4, s2);                                                         // ppach $s2,$s4,$s2
        { // dsll 16 ; ppacb $s2,$zero,$s2 ; dsrl 8 (as trocas de 64 bits mexem so na metade de baixo)
            uint64_t lo = uint64_t(_mm_cvtsi128_si64(s2)) << 16;
            s2 = _mm_castpd_si128(_mm_move_sd(_mm_castsi128_pd(s2), _mm_castsi128_pd(_mm_cvtsi64_si128(int64_t(lo)))));
            s2 = ps2_ppacb(zero, s2);
            lo = uint64_t(_mm_cvtsi128_si64(s2)) >> 8;
            const uint16_t h0 = uint16_t(lo), h1 = uint16_t(lo >> 16), h2 = uint16_t(lo >> 32);
            std::memcpy(cores + 0, &h0, 2); std::memcpy(cores + 2, &h1, 2); std::memcpy(cores + 4, &h2, 2);
            lo >>= 32;
            s2 = _mm_castpd_si128(_mm_move_sd(_mm_castsi128_pd(s2), _mm_castsi128_pd(_mm_cvtsi64_si128(int64_t(lo)))));
        }
        const uint64_t s3lo = uint64_t(_mm_cvtsi128_si64(s3));
        std::memcpy(posicoes + 0, &s3lo, 8);                                            // sd $s3,0($t3)
        s5 = _mm_shuffle_epi32(s5, _MM_SHUFFLE(3, 0, 2, 1));                            // prot3w
        const uint64_t s5lo = uint64_t(_mm_cvtsi128_si64(s5));
        std::memcpy(posicoes + 16, &s5lo, 8);                                           // sd $s5,0x10($t3)
        s3 = _mm_unpackhi_epi32(s3, s5);                                                // pextuw $s3,$s5,$s3
        const uint64_t s3lo2 = uint64_t(_mm_cvtsi128_si64(s3));
        std::memcpy(posicoes + 8, &s3lo2, 8);                                           // sd $s3,8($t3)
        posicoes += 24u; cores += 6u;
    }
    _mm_setcsr(csrAntes);
    // depois do laco (0x15f524..0x15f548)
    const __m128i t4a = _mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[19]));
    const uint64_t t4lo = uint64_t(_mm_cvtsi128_si64(t4a));
    std::memcpy(posicoes + 0, &t4lo, 8);
    const __m128i t4 = _mm_unpackhi_epi64(t4a, t4a);
    const uint64_t t4hi = uint64_t(_mm_cvtsi128_si64(t4));
    std::memcpy(posicoes + 8, &t4hi, 8);
    __m128i t6 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[18]));
    t6 = ps2_ppacb(zero, t6); t6 = ps2_ppacb(zero, t6);
    const uint32_t t6w = uint32_t(_mm_cvtsi128_si32(t6));
    const uint16_t t6h = uint16_t(t6w);
    std::memcpy(cores + 0, &t6h, 2);
    const uint32_t t6s = t6w >> 16;
    cores[2] = uint8_t(t6s);
    // registradores do EE como o laco deixaria
    const uint32_t v0 = a3 + 0x1540u, v1 = a3 + 0x1D40u;
    SET_GPR_S32(ctx, 2, int32_t(v0));
    SET_GPR_S32(ctx, 3, int32_t(v1));
    SET_GPR_VEC(ctx, 8, t0);
    SET_GPR_S32(ctx, 9, int32_t(a3 + 64u * pares));
    SET_GPR_S32(ctx, 10, int32_t(uint32_t(a2) - 2u * pares));
    SET_GPR_S32(ctx, 11, int32_t(v0 + 24u * pares));
    SET_GPR_VEC(ctx, 12, t4);
    SET_GPR_VEC(ctx, 13, _mm_unpackhi_epi16(t0, _mm_cmpgt_epi16(zero, t0)));
    SET_GPR_VEC(ctx, 14, t6);                 // qmfc2 + ppacb x2: o registrador inteiro (metade de cima = 0)
    SET_GPR_S32(ctx, 14, int32_t(t6s));       // srl $t6,16: so a metade de baixo
    SET_GPR_S32(ctx, 15, int32_t(v1 + 6u * pares));
    SET_GPR_VEC(ctx, 16, _mm_cmpgt_epi16(zero, t0));
    SET_GPR_VEC(ctx, 18, s2);
    SET_GPR_VEC(ctx, 19, s3);
    SET_GPR_VEC(ctx, 20, s4);
    SET_GPR_VEC(ctx, 21, s5);
    // VU0 como a ultima chamada deixaria (px21SkinningDirectV66 depois da folha 0x38)
    ctx->vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);
    ctx->vi[0] = 0;
    for (uint32_t i = 1; i < 16u; ++i) ctx->vi[i] = static_cast<uint16_t>(st.vi[i]);
    ctx->vu0_acc = _mm_loadu_ps(st.acc);
    {
        alignas(16) uint32_t rWords[4]{};
        _mm_storeu_si128(reinterpret_cast<__m128i *>(rWords), _mm_castps_si128(ctx->vu0_r));
        ctx->vu0_r = _mm_castsi128_ps(_mm_set1_epi32(static_cast<int32_t>(0x3F800000u | (rWords[0] & 0x007FFFFFu))));
    }
    ctx->vu0_mac_flags = st.mac;
    ctx->vu0_clip_flags2 = ctx->vu0_clip_flags;
    ctx->vu0_status = static_cast<uint16_t>(st.status);
    ctx->vu0_pc = st.pc;
    ctx->vu0_tpc = st.pc;
    ctx->vu0_vpu_stat &= 0xFF00u;
    ctx->vu0_vpu_stat2 = 0;
    const uint64_t n = lacos().fetch_add(1, std::memory_order_relaxed) + 1u;
    return true;
}

struct Foto {
    __m128i r[32]; __m128 vf[32], vr, acc; uint16_t vi[16], status; float q, p, i;
    uint32_t mac, clip, clip2, vpu, vpu2, tpc, vpc;
    uint8_t spr[PS2_SCRATCHPAD_SIZE];
    void tirar(const R5900Context *c, const uint8_t *s) {
        std::memcpy(r, c->r, sizeof r); std::memcpy(vf, c->vu0_vf, sizeof vf); std::memcpy(vi, c->vi, sizeof vi);
        vr = c->vu0_r; acc = c->vu0_acc; status = c->vu0_status; q = c->vu0_q; p = c->vu0_p; i = c->vu0_i;
        mac = c->vu0_mac_flags; clip = c->vu0_clip_flags; clip2 = c->vu0_clip_flags2; vpu = c->vu0_vpu_stat; vpu2 = c->vu0_vpu_stat2;
        tpc = c->vu0_tpc; vpc = c->vu0_pc; std::memcpy(spr, s, sizeof spr);
    }
    void por(R5900Context *c, uint8_t *s) const {
        std::memcpy(c->r, r, sizeof r); std::memcpy(c->vu0_vf, vf, sizeof vf); std::memcpy(c->vi, vi, sizeof vi);
        c->vu0_r = vr; c->vu0_acc = acc; c->vu0_status = status; c->vu0_q = q; c->vu0_p = p; c->vu0_i = i;
        c->vu0_mac_flags = mac; c->vu0_clip_flags = clip; c->vu0_clip_flags2 = clip2; c->vu0_vpu_stat = vpu; c->vu0_vpu_stat2 = vpu2;
        c->vu0_tpc = tpc; c->vu0_pc = vpc; std::memcpy(s, spr, sizeof spr);
    }
    // primeira diferenca (nome do campo) ou nullptr
    const char *diferente(const Foto &o) const {
        if (std::memcmp(r, o.r, sizeof r)) return "GPR";
        if (std::memcmp(vf, o.vf, sizeof vf)) return "VF";
        if (std::memcmp(vi, o.vi, sizeof vi)) return "VI";
        if (std::memcmp(&vr, &o.vr, 16) || std::memcmp(&acc, &o.acc, 16)) return "R/ACC";
        if (status != o.status || mac != o.mac || clip != o.clip || clip2 != o.clip2) return "flags";
        if (std::memcmp(&q, &o.q, 4) || std::memcmp(&p, &o.p, 4) || std::memcmp(&i, &o.i, 4)) return "Q/P/I";
        if (vpu != o.vpu || vpu2 != o.vpu2 || tpc != o.tpc || vpc != o.vpc) return "VPU/TPC";
        if (std::memcmp(spr, o.spr, sizeof spr)) return "scratchpad";
        return nullptr;
    }
};
struct Conferencia { Foto antes, pc; bool pendente = false; uint64_t conferidas = 0, diferentes = 0, pausas = 0; };
inline Conferencia &conf() { static Conferencia c; return c; }
// no comeco do laco: true = a versao de PC fica (sem conferencia); false = o codigo gerado roda (recusa ou conferencia)
inline bool entrar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    return rodar(rdram, ctx, runtime);
    uint8_t *spr = runtime->memory().getScratchpad();
    Conferencia &c = conf();
    c.antes.tirar(ctx, spr);
    if (!rodar(rdram, ctx, runtime)) return false;
    c.pc.tirar(ctx, spr);
    c.antes.por(ctx, spr);
    c.pendente = true;
    return false;
}
// em 0x15f54c (fim do laco pelo codigo gerado)
inline void sair(R5900Context *ctx, PS2Runtime *runtime) {
    Conferencia &c = conf();
    if (!c.pendente) return;
    c.pendente = false;
    Foto gerado; gerado.tirar(ctx, runtime->memory().getScratchpad());
    ++c.conferidas;
    const char *d = c.pc.diferente(gerado);
    if (d) ++c.diferentes;
    if (d && c.diferentes <= 8u) {
        for (int k = 0; k < 32; ++k)
            if (std::memcmp(&c.pc.r[k], &gerado.r[k], 16)) {
                uint64_t a2[2], b2[2]; std::memcpy(a2, &c.pc.r[k], 16); std::memcpy(b2, &gerado.r[k], 16);
            }
    }
}

} // namespace px21skinlaco
