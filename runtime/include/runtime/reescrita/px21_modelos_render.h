// PX21 V80mk (item 6, saida do GS nativo, parte 3): MONTAGEM DO DESENHO DOS MODELOS NO RENDERIZADOR.
// O lote de modelo (familia 5: vertices calculados na placa) era montado inteiro dentro do GS nativo (submitFamilia5Corpo):
// mistura do ALPHA, teste de alfa (passadas), mascara de cor, tesoura, profundidade, uniforms e o desenho com a faixa de
// guarda. Tudo isso so depende dos REGISTROS (que ja vem do EE: estado do EE nos modelos, V80lq; TEX0/TEXA do EE, V80lv) e da
// FONTE da textura. Agora e daqui (renderizador): o GS nativo so chama.
// O que ainda fica no GS nativo ate a saida da VIF1 / item 8: a escolha da fonte da textura (textura do EE, alvo na placa,
// paleta do alvo, VRAM imitada como reserva), o alvo/profundidade e a marca de paginas desenhadas.
// Mesmas contas de antes (copiadas do GS nativo, sem mudar nada). Portavel: so C++17 + px21gfx (OpenGL/Vulkan/D3D).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_fase.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_familia5.h"

#include <optional> // V80yn
namespace px21modelos {

namespace sh = px21gfx::shader;

// ---------------------------------------------------------------- mistura (ALPHA do GS -> estado da placa)
struct Mistura {
    px21gfx::BlendState gl;
    uint32_t mul = 0, factor = 2;
    bool pabeExact = false; // (Cs-Cd)*F+Cd com F no shader: PABE sai exato
};
// contas: dstAlpha = fator Ad aproximado (Ad/128 por Ad/255); aprox = combinacao aproximada
inline Mistura receita(uint64_t alpha, uint64_t &dstAlpha, uint64_t &aprox) {
    using px21gfx::BlendFactor; using px21gfx::BlendOp;
    const uint32_t A = alpha & 3u, B = (alpha >> 2) & 3u, C = (alpha >> 4) & 3u, D = (alpha >> 6) & 3u;
    const auto code = [](uint32_t v) { return v > 2u ? 2u : v; }; // 3 = zero, como 2
    const uint32_t a = code(A), b = code(B), d = code(D);
    Mistura r;
    const bool ad = C == 1u;
    r.factor = ad ? 2u : (C == 0u ? 0u : 1u);
    const BlendFactor F = ad ? BlendFactor::DstAlpha : BlendFactor::Src1Alpha;
    const BlendFactor invF = ad ? BlendFactor::InvDstAlpha : BlendFactor::InvSrc1Alpha;
    if (ad) ++dstAlpha;
    const auto set = [&](BlendOp op, BlendFactor s, BlendFactor dd) { r.gl.enable = true; r.gl.op = op; r.gl.src = s; r.gl.dst = dd; };
    enum { Cs = 0, Cd = 1, Z = 2 };
    if (a == b) {
        if (d == Cd) set(BlendOp::Add, BlendFactor::Zero, BlendFactor::One);
        else if (d == Z) r.mul = 4;
        return r;
    }
    if (a == Cs && b == Cd) {
        if (d == Cs) { if (ad) { set(BlendOp::Subtract, BlendFactor::One, F); ++aprox; } else { r.mul = 2; set(BlendOp::Subtract, BlendFactor::One, F); } }
        else if (d == Cd) { set(BlendOp::Add, F, invF); r.pabeExact = !ad; }
        else set(BlendOp::Subtract, F, F);
    } else if (a == Cs && b == Z) {
        if (d == Cs) { if (ad) ++aprox; else r.mul = 2; }
        else if (d == Cd) { if (ad) set(BlendOp::Add, BlendFactor::DstAlpha, BlendFactor::One); else { r.mul = 1; set(BlendOp::Add, BlendFactor::One, BlendFactor::One); } }
        else { if (ad) set(BlendOp::Add, BlendFactor::DstAlpha, BlendFactor::Zero); else r.mul = 1; }
    } else if (a == Cd && b == Cs) {
        if (d == Cs) set(BlendOp::Add, invF, F);
        else if (d == Cd) { set(BlendOp::RevSubtract, F, BlendFactor::One); ++aprox; }
        else set(BlendOp::RevSubtract, F, F);
    } else if (a == Cd && b == Z) {
        if (d == Cs) set(BlendOp::Add, BlendFactor::One, F);
        else if (d == Cd) { set(BlendOp::Add, BlendFactor::Zero, BlendFactor::One); ++aprox; }
        else set(BlendOp::Add, BlendFactor::Zero, F);
    } else if (a == Z && b == Cs) {
        if (d == Cs) { if (ad) set(BlendOp::Add, BlendFactor::InvDstAlpha, BlendFactor::Zero); else r.mul = 3; }
        else if (d == Cd) { if (ad) set(BlendOp::RevSubtract, BlendFactor::DstAlpha, BlendFactor::One); else { r.mul = 1; set(BlendOp::RevSubtract, BlendFactor::One, BlendFactor::One); } }
        else r.mul = 4;
    } else { // a == Z && b == Cd
        if (d == Cs) set(BlendOp::Subtract, BlendFactor::One, F);
        else if (d == Cd) set(BlendOp::Add, BlendFactor::Zero, invF);
        else r.mul = 4;
    }
    return r;
}

// ---------------------------------------------------------------- entrada: registros (do EE) e fonte da textura
constexpr uint32_t kCT32 = 0x00u, kCT24 = 0x01u;
struct Estado {
    uint64_t test = 0, alpha = 0, clamp = 0;
    uint32_t framePsm = 0, fbmsk = 0;
    uint32_t zpsm = 0;
    uint32_t ofx = 0, ofy = 0;                 // XYOFFSET (1/16 pixel)
    int scX0 = 0, scY0 = 0, scX1 = 0, scY1 = 0; // SCISSOR
    bool tme = false, abe = false, pabe = false, fba = false, linear = false;
    uint32_t tfx = 0, tcc = 0, tw = 1, th = 1;
    uint8_t texaTa0 = 0, texaTa1 = 0; bool texaAem = false;
    uint8_t fogR = 0, fogG = 0, fogB = 0;
    bool luzPixel = false;                     // V80jc
};
struct Fonte {
    px21gfx::TextureId id = 0;
    float dim[2] = {1, 1}, offset[2] = {0, 0}, texelScale = 1;
    bool fromTarget = false, hd = false;
    uint32_t width = 0;
    uint64_t rttexa = 0;                       // V80cg: 1 = CT24, 2 = 16 bits (alvo lido como textura)
    bool palRt = false, palGpu = false;        // V80lu: indices 8/4 bits do alvo com a paleta
    px21gfx::TextureId palId = 0; uint32_t palMode = 0;
    int32_t palInfo[4] = {0, 0, 0, 0}, clutInfo[4] = {0, 0, 0, 0};
};
struct Montado {
    std::vector<px21gfx::DrawCommand> cmds;     // vazio = nada a desenhar (teste de alfa sem passadas)
    int sx0 = 0, sy0 = 0, sx1 = -1, sy1 = -1;   // tesoura recortada no alvo (pixels 1x)
    bool tesouraVazia = false;
    bool zte = false, zwrite = false, precisaProf = false;
    uint64_t pabeAprox = 0, dstAlpha = 0, aprox = 0; // contas para o relatorio do GS
};

// monta as passadas do lote (mesmas contas do GS nativo). zmask = ZBUF.ZMSK; S = escala da placa; alvoW/alvoH = tamanho 1x do alvo.
inline void montar(const Estado &e, bool zmask, const Fonte &f, uint32_t S, uint32_t alvoW, uint32_t alvoH, Montado &m) {
    using namespace px21gfx;
    m = Montado{};
    const uint64_t test = e.test;
    m.zte = (test >> 16) & 1u;
    const uint32_t ztst = uint32_t(test >> 17) & 3u;
    m.zwrite = m.zte && !zmask;
    uint64_t bits = sh::FAMILIA5;
    if (e.luzPixel) bits |= sh::LUZPIXEL;
    const uint32_t wmU = uint32_t(e.clamp & 3u), wmV = uint32_t((e.clamp >> 2) & 3u);
    const int32_t minU = int32_t((e.clamp >> 4) & 0x3FFu), maxU = int32_t((e.clamp >> 14) & 0x3FFu);
    const int32_t minV = int32_t((e.clamp >> 24) & 0x3FFu), maxV = int32_t((e.clamp >> 34) & 0x3FFu);
    Wrap wrapU = Wrap::Clamp, wrapV = Wrap::Clamp;
    if (e.tme) {
        bits |= sh::TME | (uint64_t(e.tfx & 3u) << sh::TFX_SHIFT);
        if (e.tcc) bits |= sh::TCC;
        bits |= f.rttexa << sh::RTTEXA_SHIFT;
        if (wmU == 0u && f.width == e.tw) wrapU = Wrap::Repeat;
        if (wmV == 0u && uint32_t(f.dim[1]) == e.th) wrapV = Wrap::Repeat;
        if (f.palRt || wmU >= 2u || wmV >= 2u || (f.fromTarget && (wmU == 0u || wmV == 0u))) // V80cg: alvo = busca manual; V80lu: 8 bits = busca manual
            bits |= sh::REGION | (uint64_t(wmU) << sh::WRAPU_SHIFT) | (uint64_t(wmV) << sh::WRAPV_SHIFT);
        if (f.palRt) bits |= uint64_t(f.palMode) << sh::PALRT_SHIFT;
        if (f.palRt && f.palGpu) bits |= sh::PALGPU;
    }
    if (e.fba && e.framePsm != kCT24) bits |= sh::FBA;
    uint64_t alphaReg = e.alpha;
    if (e.framePsm == kCT24 && ((alphaReg >> 4) & 3u) == 1u)
        alphaReg = (alphaReg & ~(0x30ull | (0xFFull << 32))) | 0x20ull | (0x80ull << 32);
    BlendState blend;
    uint32_t mul = 0, factor = 2;
    if (e.abe) {
        const Mistura r = receita(alphaReg, m.dstAlpha, m.aprox);
        blend = r.gl; mul = r.mul; factor = r.factor;
        if (e.pabe) { if (r.pabeExact) bits |= sh::PABE; else ++m.pabeAprox; }
    }
    bits |= uint64_t(mul) << sh::MUL_SHIFT;
    bits |= uint64_t(factor) << sh::FACTOR_SHIFT;
    uint8_t colorMask = 0;
    for (uint32_t c = 0; c < 4u; ++c)
        if (((e.fbmsk >> (c * 8u)) & 0xFFu) != 0xFFu) colorMask |= uint8_t(1u << c);
    if (e.framePsm == kCT24) colorMask &= 0x7u;

    m.sx0 = std::max(0, e.scX0); m.sy0 = std::max(0, e.scY0);
    m.sx1 = std::min(int(alvoW) - 1, e.scX1); m.sy1 = std::min(int(alvoH) - 1, e.scY1);
    if (m.sx1 < m.sx0 || m.sy1 < m.sy0) { m.tesouraVazia = true; return; }
    m.precisaProf = m.zte && (ztst != 1u || m.zwrite);

    Pipeline base;
    base.prim = Prim::Triangles;
    base.blend = blend;
    base.depthTest = m.zte && ztst != 1u;
    base.depthWrite = m.zwrite;
    base.depthFunc = ztst == 1u ? DepthFunc::Always : ztst == 2u ? DepthFunc::GEqual : DepthFunc::Greater;
    base.colorMask = colorMask;
    DrawUniforms u;
    u.texDim[0] = f.dim[0]; u.texDim[1] = f.dim[1];
    u.texOffset[0] = f.offset[0]; u.texOffset[1] = f.offset[1];
    u.texelScale = f.texelScale;
    u.texSize[0] = int32_t(e.tw); u.texSize[1] = int32_t(e.th);
    u.region[0] = minU; u.region[1] = maxU; u.region[2] = minV; u.region[3] = maxV;
    u.aref = float((test >> 4) & 0xFFu);
    u.fix = float((alphaReg >> 32) & 0xFFu);
    u.fogColor[0] = e.fogR; u.fogColor[1] = e.fogG; u.fogColor[2] = e.fogB;
    if (f.palRt) for (int i = 0; i < 4; ++i) u.pal[i] = f.palInfo[i];
    if (f.palRt && f.palGpu) for (int i = 0; i < 4; ++i) u.clut[i] = f.clutInfo[i];
    if (f.palRt && f.palMode == 3u) { u.texa[0] = e.texaTa0; u.texa[1] = e.texaTa1; u.texa[2] = e.texaAem ? 1.0f : 0.0f; }
    const bool ate = (test & 1u) != 0u;
    const uint32_t atst = uint32_t(test >> 1) & 7u, afail = uint32_t(test >> 12) & 3u;
    Pipeline passes[2];
    uint32_t passCount = 0;
    if (!ate || atst == 1u) {
        passes[passCount++] = base;
    } else {
        if (atst != 0u) { Pipeline p = base; p.shaderBits = sh::ATE | (uint64_t(atst) << sh::ATST_SHIFT); passes[passCount++] = p; }
        if (afail != 0u) {
            Pipeline p = base;
            p.shaderBits = sh::ATE | (uint64_t(atst) << sh::ATST_SHIFT) | sh::ATST_INVERT;
            if (afail == 1u) p.depthWrite = false;
            else if (afail == 2u) p.colorMask = 0;
            else { p.depthWrite = false; if (e.framePsm == kCT32) p.colorMask &= 0x7u; }
            passes[passCount++] = p;
        }
    }
    for (uint32_t i = 0; i < passCount; ++i) {
        DrawCommand c;
        c.pipeline = passes[i];
        c.pipeline.shaderBits |= bits;
        c.texture = e.tme ? f.id : 0;
        c.palette = f.palRt ? f.palId : 0;
        c.linear = e.linear || f.hd;
        c.wrapU = wrapU;
        c.wrapV = wrapV;
        c.uniforms = u;
        c.scissor[0] = m.sx0 * int32_t(S);
        c.scissor[1] = m.sy0 * int32_t(S);
        c.scissor[2] = (m.sx1 - m.sx0 + 1) * int32_t(S);
        c.scissor[3] = (m.sy1 - m.sy0 + 1) * int32_t(S);
        m.cmds.push_back(c);
    }
}

// ---------------------------------------------------------------- desenho do lote (vertices na placa) + faixa de guarda
// PX21 V80zzc (usuario 24/12/2026): FUNDO PRETO DO PAINEL DE BOTAO (_switch_off: placa amarela com duas luzes). O fundo do recuo da placa esta em
// z = -0,002, no mesmo plano da parede onde ela e presa, e a moldura sai ate -0,095: a parede cobria o fundo quase todo. Ele anda para -0,055: atras
// da frente da tampa fechada (-0,061; com -0,08 o preto aparecia por cima das tampas) e da moldura. So esta malha (42 vertices) e so os vertices do fundo, achados pelos valores exatos: nenhum outro botao muda.
// PX21_FUNDO_PAINEL=0 volta ao original.
inline void fundoDoPainel(px21gfx::Vertices48 &crus) {
    if (crus.size() != 42u * 48u || !px21fasepainel::naFase.load(std::memory_order_relaxed)) return;
    
    size_t quais[6]; unsigned n = 0;
    for (size_t v = 0; v < 42u; ++v) {
        uint32_t p[3]; int32_t uv[2], nr[3]; const uint8_t *c = crus.data() + 48u * v; std::memcpy(p, c, 12); std::memcpy(uv, c + 16, 8); std::memcpy(nr, c + 32, 12);
        if ((p[2] != 0xBB021ED6u && p[2] != 0xBB021FD6u) || (p[0] != 0xBED67ABBu && p[0] != 0x3EE539D7u) || (p[1] != 0xBF005244u && p[1] != 0x3F3CF32Bu)
            || uv[0] != 3501 || uv[1] != 1757 || nr[0] != 0 || nr[1] != -1 || nr[2] != -128) continue;
        if (n == 6u) return;
        quais[n++] = v;
    }
    if (n != 6u) return;
    const float z = -0.055f; for (const size_t v : quais) std::memcpy(crus.escrever() + 48u * v + 8u, &z, 4);
    static bool disse = false; if (!disse) { disse = true; }
}
// PX21 V80zzd (usuario 24/12/2026: "a sombra desse carro vai piscando conforme me movo"; tambem no original). A sombra do carro QUEBRADO da fase 33
// sao 3 malhas planas (10, 67 e 70 vertices) em y = 0,000, a mesma altura da calcada (medido na partida_2256). A dos carros inteiros, com a mesma
// textura, fica em y = 0,041: aqui tambem. So estas 3 malhas (tamanho e contorno conferidos). PX21_SOMBRA_CARRO=0 volta ao original.
inline void sombraDoCarro(px21gfx::Vertices48 &crus) {
    const size_t nv = crus.size() / 48u; if ((nv != 10u && nv != 67u && nv != 70u && nv != 71u) || !px21fasepainel::naRua33.load(std::memory_order_relaxed)) return;
    
    float a[2] = {1e9f, 1e9f}, b[2] = {-1e9f, -1e9f};
    for (size_t v = 0; v < nv; ++v) { float p[3]; std::memcpy(p, crus.data() + 48u * v, 12); if (!(p[1] > -1e-4f && p[1] < 1e-4f)) return;
        a[0] = std::min(a[0], p[0]); a[1] = std::min(a[1], p[2]); b[0] = std::max(b[0], p[0]); b[1] = std::max(b[1], p[2]); }
    static constexpr float kC[4][4] = {{-1.246f, -0.842f, 1.281f, 1.824f}, {-1.751f, -2.841f, 1.866f, 2.972f}, {-1.989f, -2.638f, 1.866f, 3.026f}, {-1.941f, -2.694f, 1.638f, 2.230f}}; // 71 = jipe inteiro (33_03/33_04)
    const float *c = kC[nv == 10u ? 0 : nv == 67u ? 1 : nv == 70u ? 2 : 3];
    if (std::abs(a[0] - c[0]) > 0.002f || std::abs(a[1] - c[1]) > 0.002f || std::abs(b[0] - c[2]) > 0.002f || std::abs(b[1] - c[3]) > 0.002f) return;
    const float y = 0.041f; for (size_t v = 0; v < nv; ++v) std::memcpy(crus.escrever() + 48u * v + 4u, &y, 4);
    static bool disse = false; if (!disse) { disse = true; }
}
struct Desenhado { size_t triangulos = 0, triangulosGuarda = 0; bool vazio = false; };
// extraVu1: PX21_F5_EXTRA_VU1_V80DG (lote com triangulo a mais usa os da VU1). Devolve vazio=true se nao ha nada (V80eg).
inline Desenhado desenhar(px21gfx::Gravador &dev, const px21gfx::Pass &p, std::vector<px21gfx::DrawCommand> &&cmds,
                          const px21render::Familia5Lote &l, const Estado &e, bool extraVu1) {
    Desenhado r;
    px21gfx::Familia5Draw d;
    fundoDoPainel(l.crus); // V80zzc
    sombraDoCarro(l.crus); // V80zzd
    const std::shared_ptr<const px21gfx::FixoMalha> fixa = l.original.empty() ? l.crus.fixa() : nullptr; const int sentido = l.costasInvertidas ? 1 : 0; // V81n
    if (fixa) { // peca guardada: a lista de triangulos sai uma vez
        if (!fixa->indices[sentido]) { auto n = std::make_shared<px21gfx::FixoIndices>(); px21render::familia5Indices(l, n->b); fixa->indices[sentido] = std::move(n); }
        d.indices.fixar(fixa->indices[sentido]);
    } else {
        d.indices = px21gfx::reservaIndices().tirar(); // V80pf: buffer reaproveitado
        px21render::familia5Indices(l, d.indices.proprio());
    }
    if (d.indices.empty() && l.trisGuarda.empty()) { r.vazio = true; return r; } // V80eg: pode haver so triangulos recortados na placa
    std::memcpy(d.constantes, l.constantes, sizeof(d.constantes));
    d.skin = l.skin; // V80ti
    const uint32_t kind = e.zpsm & 0xFu;
    d.conversao[0] = float(e.ofx) / 16.0f;
    d.conversao[1] = float(e.ofy) / 16.0f;
    d.conversao[2] = kind == 0u ? 4294967295.0f : kind == 1u ? 16777215.0f : 65535.0f;
    d.conversao[3] = kind == 0u ? 4294967296.0f : kind == 1u ? 16777216.0f : 65536.0f;
    d.conversao[4] = float(e.tw);
    d.conversao[5] = float(e.th);
    const bool proprios = l.original.empty() || (px21render::familia5TriangulosProprios() && !(extraVu1 && l.trianguloExtra)); // V80bx/V80dg
    d.conversao[6] = proprios ? 0.0f : 1.0f; // V80bn
    d.conversao[7] = (proprios && l.guarda) ? 1.0f : 0.0f; // V80dn
    d.descartaCostas = proprios && l.descartaCostas; // V80bm
    r.triangulos = d.indices.size() / 3u;
    // V80eg (4g): triangulos que cruzam a faixa de guarda: inteiros, posicao homogenea e planos de recorte, sem descarte de faces
    const bool temGuarda = proprios && !l.trisGuarda.empty();
    std::vector<px21gfx::DrawCommand> cmdsG;
    std::optional<px21gfx::Familia5Draw> gOpt; // V80yn: so quando ha guarda
    if (temGuarda) {
        px21gfx::Familia5Draw &g = gOpt.emplace();
        cmdsG = cmds;
        g.indices = px21gfx::reservaIndices().tirar(); // V80pf
        g.vertices = l.crus; // V81n: peca guardada = so a referencia
        std::vector<uint32_t> &gi = g.indices.proprio(); gi.reserve(l.trisGuarda.size() * 3u);
        for (uint32_t i : l.trisGuarda) { gi.push_back(i); gi.push_back(i + 1u); gi.push_back(i + 2u); }
        std::memcpy(g.constantes, d.constantes, sizeof(g.constantes));
        std::memcpy(g.conversao, d.conversao, sizeof(g.conversao));
        g.conversao[7] = 2.0f;
        g.descartaCostas = false;
        r.triangulosGuarda = g.indices.size() / 3u;
    }
    // V80pf: os vertices do lote sao MOVIDOS para o desenho (o lote ja foi entregue a esta thread e e descartado depois; a copia
    // pela faixa de guarda, acima, ja foi feita). Antes: copia de todos os vertices de cada lote.
    d.vertices = std::move(l.crus);
    { // V80yo
      if (!d.indices.empty()) { if (fixa) { if (!fixa->chave[sentido]) fixa->chave[sentido] = px21gfx::chaveMalhaF5(d); d.chave = fixa->chave[sentido]; } else d.chave = px21gfx::chaveMalhaF5(d); } } // V81n
    if (!d.indices.empty()) dev.drawFamilia5(p, std::move(cmds), std::move(d));
    if (temGuarda) dev.drawFamilia5(p, std::move(cmdsG), std::move(*gOpt));
    return r;
}

} // namespace px21modelos
