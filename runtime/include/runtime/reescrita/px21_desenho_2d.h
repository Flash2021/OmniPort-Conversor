// PX21 V80ex (etapa 5b, caminho direto): MONTADOR DE LOTES DO 2D (HUD, menus, telas).
// Recebe os elementos 2D ja em pixels (sem pacote do GS, sem VIF1/GIF, sem VRAM imitada) e entrega tudo de uma
// vez a placa: um vetor de vertices e poucos comandos (elementos seguidos com o mesmo estado viram UM desenho).
// A aritmetica de pixel e a MESMA do caminho atual: usa o shader do GS da interface px21gfx (TFX, TCC, teste de
// alfa, PABE, FBA) e a mesma receita de mistura (copia fiel de Px21Renderizador::blendRecipe, conferida por
// verificacoes_v80/teste_desenho_2d_v80ex.cpp). Assim o desenho direto sai igual ao do GS pixel a pixel, mas
// sem o custo da camada imitada (decodificar pacotes, primitiva por primitiva, VRAM, descidas).
// Texturas: ids de px21_texturas_chave.h (decodificadas uma vez, guardadas na placa pela chave FNV).
// Ainda NAO ligado ao jogo (V80ex): falta conferir o formato dos elementos pelo log da V80ew
// ([PX21-2D-V80ew]) e achar a funcao que desenha os menus. Quando ligar, entra desligado por padrao
// (PX21_2D_NATIVO=1) e conferido contra o caminho do GS.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "runtime/gfx/px21_gfx.h"

namespace px21desenho2d {

// ---------------------------------------------------------------- mistura (ALPHA do GS)
// Copia fiel de Px21Renderizador::blendRecipe (sem os contadores). (A - B) * C / 128 + D, A/B/D: 0 Cs, 1 Cd, 2 zero;
// C: 0 As, 1 Ad, 2 FIX. 'mul' e 'fator' vao para os bits do shader (MUL_SHIFT, FACTOR_SHIFT).
struct ReceitaMistura {
    px21gfx::BlendState gl;
    uint32_t mul = 0, fator = 2;
    bool pabeExato = false;
    bool aproximada = false; // a placa nao reproduz exato (mesmos casos contados como blendApprox no GS)
};

inline ReceitaMistura receitaMistura(uint64_t alpha) {
    using px21gfx::BlendFactor; using px21gfx::BlendOp;
    const uint32_t A = alpha & 3u, B = (alpha >> 2) & 3u, C = (alpha >> 4) & 3u, D = (alpha >> 6) & 3u;
    const auto code = [](uint32_t v) { return v > 2u ? 2u : v; };
    const uint32_t a = code(A), b = code(B), d = code(D);
    ReceitaMistura r;
    const bool ad = C == 1u;
    r.fator = ad ? 2u : (C == 0u ? 0u : 1u);
    const BlendFactor F = ad ? BlendFactor::DstAlpha : BlendFactor::Src1Alpha;
    const BlendFactor invF = ad ? BlendFactor::InvDstAlpha : BlendFactor::InvSrc1Alpha;
    if (ad) r.aproximada = true; // Ad/128 aproximado por Ad/255
    const auto set = [&](BlendOp op, BlendFactor s, BlendFactor dd) { r.gl.enable = true; r.gl.op = op; r.gl.src = s; r.gl.dst = dd; };
    enum { Cs = 0, Cd = 1, Z = 2 };
    if (a == b) {
        if (d == Cd) set(BlendOp::Add, BlendFactor::Zero, BlendFactor::One);
        else if (d == Z) r.mul = 4;
        return r;
    }
    if (a == Cs && b == Cd) {
        if (d == Cs) { if (ad) { set(BlendOp::Subtract, BlendFactor::One, F); r.aproximada = true; } else { r.mul = 2; set(BlendOp::Subtract, BlendFactor::One, F); } }
        else if (d == Cd) { set(BlendOp::Add, F, invF); r.pabeExato = !ad; }
        else set(BlendOp::Subtract, F, F);
    } else if (a == Cs && b == Z) {
        if (d == Cs) { if (ad) r.aproximada = true; else r.mul = 2; }
        else if (d == Cd) { if (ad) set(BlendOp::Add, BlendFactor::DstAlpha, BlendFactor::One); else { r.mul = 1; set(BlendOp::Add, BlendFactor::One, BlendFactor::One); } }
        else { if (ad) set(BlendOp::Add, BlendFactor::DstAlpha, BlendFactor::Zero); else r.mul = 1; }
    } else if (a == Cd && b == Cs) {
        if (d == Cs) set(BlendOp::Add, invF, F);
        else if (d == Cd) { set(BlendOp::RevSubtract, F, BlendFactor::One); r.aproximada = true; }
        else set(BlendOp::RevSubtract, F, F);
    } else if (a == Cd && b == Z) {
        if (d == Cs) set(BlendOp::Add, BlendFactor::One, F);
        else if (d == Cd) { set(BlendOp::Add, BlendFactor::Zero, BlendFactor::One); r.aproximada = true; }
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

// ---------------------------------------------------------------- estado e vertices de um elemento 2D
struct Estado2D {
    // Textura (0 = sem textura). Dimensoes da imagem guardada e TW/TH do jogo (potencias de 2).
    px21gfx::TextureId textura = 0;
    uint32_t texLargura = 1, texAltura = 1, tw = 1, th = 1;
    uint32_t tfx = 0;          // 0 MODULATE, 1 DECAL, 2 HIGHLIGHT, 3 HIGHLIGHT2
    bool tcc = true;
    bool linear = false;       // TEX1 MMAG/MMIN
    float texelScale = 1.0f;   // V80fh: textura HD (V76): tamanho guardado / tamanho do jogo (texLargura/Altura = do jogo)
    bool bloom = false;        // V80jb: filtro moderno do brilho (shader::BLOOM)
    bool bloomSoma = false;    // V80zzt: com bloom: filtro da soma de volta a tela (shader::BLOOM_SOMA)
    // PX21 V80kv: textura T8/T4 lida DIRETO da textura de render de um alvo (enderecamento do GS no shader, modos PALRT 1/5),
    // com a paleta (256x1) montada dos bytes que o EE enviou. palInfo = tbp, tbw, fbp e fbw do alvo. 0 = desligado.
    px21gfx::TextureId paleta = 0;
    uint32_t palModo = 0;
    int32_t palInfo[4] = {0, 0, 0, 0};
    uint64_t clamp = 1ull | (1ull << 2); // CLAMP_1 do GS (padrao: CLAMP nos dois eixos)
    // Mistura
    bool abe = false;
    uint64_t alpha = 0;        // ALPHA_1 cru (FIX nos bits 32..39)
    bool pabe = false;
    bool fba = false;
    // Testes e mascara
    uint64_t test = 0;         // TEST_1 cru (so a parte de alfa e usada; o 2D nao usa profundidade)
    uint32_t fbmsk = 0;
    bool alvo24 = false;       // alvo CT24 (Ad = 0x80, sem canal de alfa)
    // V80hq: profundidade (padrao desligada: os outros usos do 2D ficam iguais). Mesma regra do GS nativo:
    // teste = ZTE e ZTST != ALWAYS; escrita = ZTE e !ZMSK; ztst 2 GEQUAL, 3 GREATER. Z do vertice em Vertice2D::z (0..1).
    bool zTeste = false, zEscrita = false;
    uint32_t ztst = 1;
    // Recorte (SCISSOR_1), pixels 1x, inclusivo
    int32_t x0 = 0, y0 = 0, x1 = 639, y1 = 447;
};

struct Vertice2D {
    float x = 0, y = 0;        // pixels 1x do alvo (ja sem XYOFFSET)
    float s = 0, t = 0, q = 1; // texels 1x (UV / 16, ou S*TW e T*TH com Q)
    uint8_t r = 128, g = 128, b = 128, a = 128;
    float z = 0.0f;            // V80hq: profundidade ja convertida (como depthOf do GS nativo); so usada com zTeste/zEscrita
};

// ---------------------------------------------------------------- lote
class Lote2D {
public:
    // Sprite (prim 6): dois cantos; cor e Q do segundo, como o GS.
    bool sprite(const Estado2D &e, Vertice2D a, Vertice2D b) {
        if (a.q != 1.0f || b.q != 1.0f) { // coordenadas por canto, sem perspectiva
            const float qa = std::fabs(a.q) > 1.0e-8f ? a.q : 1.0f, qb = std::fabs(b.q) > 1.0e-8f ? b.q : 1.0f;
            a.s /= qa; a.t /= qa; a.q = 1.0f;
            b.s /= qb; b.t /= qb; b.q = 1.0f;
        }
        const auto canto = [&](bool direita, bool baixo) {
            px21gfx::Vertex v = converter(a, b);
            v.x = direita ? b.x : a.x; v.s = direita ? b.s : a.s;
            v.y = baixo ? b.y : a.y;   v.t = baixo ? b.t : a.t;
            v.q = 1.0f;
            v.z = b.z; // V80hq: sprite usa o Z do segundo vertice (como o GS)
            return v;
        };
        const px21gfx::Vertex tl = canto(false, false), tr = canto(true, false), bl = canto(false, true), br = canto(true, true);
        const px21gfx::Vertex out[6] = {tl, tr, bl, tr, br, bl};
        return adicionar(e, out, 6u, std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
    }

    // Tira de triangulos (prim 4; o 2D do jogo usa PRIM 0x5C = tira, IIP, TME, ABE). gouraud = IIP.
    bool tira(const Estado2D &e, const Vertice2D *v, uint32_t n, bool gouraud) {
        bool algum = false;
        for (uint32_t i = 2; i < n; ++i) {
            const Vertice2D &p0 = v[i - 2], &p1 = v[i - 1], &p2 = v[i];
            const px21gfx::Vertex out[3] = {converter(p0, gouraud ? p0 : p2), converter(p1, gouraud ? p1 : p2), converter(p2, p2)};
            const float bx0 = std::min({p0.x, p1.x, p2.x}), by0 = std::min({p0.y, p1.y, p2.y});
            const float bx1 = std::max({p0.x, p1.x, p2.x}), by1 = std::max({p0.y, p1.y, p2.y});
            algum |= adicionar(e, out, 3u, bx0, by0, bx1, by1);
        }
        return algum;
    }

    bool vazio() const { return cmds_.empty(); }
    size_t vertices() const { return verts_.size(); }
    size_t comandos() const { return cmds_.size(); }
    uint64_t aproximados() const { return aproximados_; }

    // Entrega tudo a placa num pedido so e esvazia o lote.
    void enviar(px21gfx::Gravador &dev, const px21gfx::Pass &pass) {
        if (!cmds_.empty()) dev.draw(pass, std::move(verts_), std::move(cmds_));
        verts_.clear(); cmds_.clear();
    }

    // Escala do alvo (para o recorte em pixels reais). Chamar antes de adicionar.
    void definirEscala(uint32_t s) { escala_ = std::max<uint32_t>(s, 1u); }

private:
    static px21gfx::Vertex converter(const Vertice2D &p, const Vertice2D &cor) {
        px21gfx::Vertex o{};
        o.x = p.x; o.y = p.y; o.z = p.z; // V80hq: Z do proprio vertice (0 nos usos sem profundidade, como antes)
        o.r = cor.r; o.g = cor.g; o.b = cor.b; o.a = cor.a;
        o.s = p.s; o.t = p.t; o.q = p.q;
        o.fog = 255.0f;
        return o;
    }

    bool adicionar(const Estado2D &e, const px21gfx::Vertex *out, uint32_t count, float bx0, float by0, float bx1, float by1) {
        using namespace px21gfx;
        // Recorte: o retangulo do SCISSOR; nada a desenhar se o elemento cai todo fora.
        const int32_t S = int32_t(escala_);
        if (e.x1 < e.x0 || e.y1 < e.y0) return false;
        if (bx1 < float(e.x0) || by1 < float(e.y0) || bx0 > float(e.x1) + 1.0f || by0 > float(e.y1) + 1.0f) return false;

        uint64_t bits = 0;
        Wrap wrapU = Wrap::Clamp, wrapV = Wrap::Clamp;
        if (e.textura) {
            bits |= shader::TME | (uint64_t(e.tfx & 3u) << shader::TFX_SHIFT);
            if (e.tcc) bits |= shader::TCC;
            const uint32_t wmU = uint32_t(e.clamp & 3u), wmV = uint32_t((e.clamp >> 2) & 3u);
            if (wmU == 0u && e.texLargura == e.tw) wrapU = Wrap::Repeat;
            if (wmV == 0u && e.texAltura == e.th) wrapV = Wrap::Repeat;
            if (wmU >= 2u || wmV >= 2u || e.palModo) bits |= shader::REGION | (uint64_t(wmU) << shader::WRAPU_SHIFT) | (uint64_t(wmV) << shader::WRAPV_SHIFT); // V80kv: paleta do alvo = busca manual
            if (e.palModo) bits |= uint64_t(e.palModo) << shader::PALRT_SHIFT; // V80kv
            if (e.bloom) bits |= shader::BLOOM; // V80jb
            if (e.bloom && e.bloomSoma) bits |= shader::BLOOM_SOMA; // V80zzt
        }
        if (e.fba && !e.alvo24) bits |= shader::FBA;

        uint64_t alphaReg = e.alpha;
        if (e.alvo24 && ((alphaReg >> 4) & 3u) == 1u) alphaReg = (alphaReg & ~(0x30ull | (0xFFull << 32))) | 0x20ull | (0x80ull << 32);
        BlendState blend;
        uint32_t mul = 0, fator = 2;
        if (e.abe) {
            const ReceitaMistura r = receitaMistura(alphaReg);
            blend = r.gl; mul = r.mul; fator = r.fator;
            if (e.pabe && r.pabeExato) bits |= shader::PABE;
            if (r.aproximada) ++aproximados_;
        }
        bits |= uint64_t(mul) << shader::MUL_SHIFT;
        bits |= uint64_t(fator) << shader::FACTOR_SHIFT;

        uint8_t colorMask = 0;
        for (uint32_t c = 0; c < 4u; ++c) if (((e.fbmsk >> (c * 8u)) & 0xFFu) != 0xFFu) colorMask |= uint8_t(1u << c);
        if (e.alvo24) colorMask &= 0x7u;
        if (!colorMask && !e.zEscrita) return false; // V80hq: so profundidade ainda e desenho

        Pipeline base;
        base.prim = Prim::Triangles;
        base.blend = blend;
        base.colorMask = colorMask;
        // V80hq: profundidade igual ao GS nativo (px21_renderizador.cpp: depthTest/depthWrite/depthFunc)
        base.depthTest = e.zTeste;
        base.depthWrite = e.zEscrita;
        base.depthFunc = e.ztst == 1u ? DepthFunc::Always : e.ztst == 2u ? DepthFunc::GEqual : DepthFunc::Greater;

        DrawUniforms u;
        u.texDim[0] = float(e.texLargura); u.texDim[1] = float(e.texAltura);
        u.texelScale = e.texelScale; // V80fh (1 sem HD, como antes)
        u.texSize[0] = int32_t(e.tw); u.texSize[1] = int32_t(e.th);
        u.region[0] = int32_t((e.clamp >> 4) & 0x3FFu); u.region[1] = int32_t((e.clamp >> 14) & 0x3FFu);
        u.region[2] = int32_t((e.clamp >> 24) & 0x3FFu); u.region[3] = int32_t((e.clamp >> 34) & 0x3FFu);
        if (e.palModo) for (int k = 0; k < 4; ++k) u.pal[k] = e.palInfo[k]; // V80kv
        u.aref = float((e.test >> 4) & 0xFFu);
        u.fix = float((alphaReg >> 32) & 0xFFu);

        // Teste de alfa: um passo para quem passa e, com AFAIL, outro para quem falha (igual ao GS).
        const bool ate = (e.test & 1u) != 0u;
        const uint32_t atst = uint32_t(e.test >> 1) & 7u, afail = uint32_t(e.test >> 12) & 3u;
        Pipeline passes[2];
        uint32_t n = 0;
        if (!ate || atst == 1u) passes[n++] = base;
        else {
            if (atst != 0u) { Pipeline p = base; p.shaderBits = shader::ATE | (uint64_t(atst) << shader::ATST_SHIFT); passes[n++] = p; }
            if (afail != 0u) {
                Pipeline p = base;
                p.shaderBits = shader::ATE | (uint64_t(atst) << shader::ATST_SHIFT) | shader::ATST_INVERT;
                // V80hq: AFAIL como o GS nativo: 1 FB_ONLY (sem Z), 2 ZB_ONLY (so Z), 3 RGB_ONLY (sem Z)
                if (afail == 1u) p.depthWrite = false;
                else if (afail == 2u) p.colorMask = 0;          // so profundidade (sem Z: nada)
                else if (afail == 3u) { p.depthWrite = false; if (!e.alvo24) p.colorMask &= 0x7u; } // RGB_ONLY
                if (p.colorMask || p.depthWrite) passes[n++] = p;
            }
        }
        if (!n) return false;
        for (uint32_t i = 0; i < n; ++i) passes[i].shaderBits |= bits;

        const int32_t sc[4] = {std::max(0, e.x0) * S, std::max(0, e.y0) * S, (e.x1 - std::max(0, e.x0) + 1) * S, (e.y1 - std::max(0, e.y0) + 1) * S};
        const uint32_t first = uint32_t(verts_.size());
        verts_.insert(verts_.end(), out, out + count);

        // Junta com os comandos anteriores se o estado for o mesmo (mesma regra do GS nativo).
        bool junta = cmds_.size() >= n;
        if (junta) {
            for (uint32_t i = 0; i < n; ++i) {
                const DrawCommand &c = cmds_[cmds_.size() - n + i];
                if (!(c.pipeline == passes[i]) || c.texture != e.textura || c.palette != e.paleta || c.wrapU != wrapU || c.wrapV != wrapV || c.linear != (e.linear || e.bloom) ||
                    !(c.uniforms == u) || c.firstVertex + c.vertexCount != first || c.scissor[0] != sc[0] || c.scissor[1] != sc[1] ||
                    c.scissor[2] != sc[2] || c.scissor[3] != sc[3]) { junta = false; break; }
            }
            if (junta && n == 2u && cmds_[cmds_.size() - 2].firstVertex != cmds_[cmds_.size() - 1].firstVertex) junta = false;
        }
        if (junta) {
            for (uint32_t i = 0; i < n; ++i) cmds_[cmds_.size() - n + i].vertexCount += count;
            return true;
        }
        for (uint32_t i = 0; i < n; ++i) {
            DrawCommand c;
            c.pipeline = passes[i];
            c.texture = e.textura;
            c.palette = e.paleta; // V80kv
            c.linear = e.linear || e.bloom; // V80rs: o filtro do brilho moderno e sempre bilinear (busca do hardware)
            c.wrapU = wrapU; c.wrapV = wrapV;
            c.uniforms = u;
            for (int k = 0; k < 4; ++k) c.scissor[k] = sc[k];
            c.firstVertex = first;
            c.vertexCount = count;
            cmds_.push_back(c);
        }
        return true;
    }

    std::vector<px21gfx::Vertex> verts_;
    std::vector<px21gfx::DrawCommand> cmds_;
    uint32_t escala_ = 1;
    uint64_t aproximados_ = 0;
};

} // namespace px21desenho2d
