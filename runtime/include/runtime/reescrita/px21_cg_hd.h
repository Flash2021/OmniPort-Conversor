#pragma once
// PX21 V80wm: CGs melhoradas (CGs/HD/NOME.webm: 1440x1080, 60 quadros, VP9). O .bik original segue dono do som e da duracao; o video HD
// so fornece a imagem. O player (px21_bink_nativo.cpp) publica aqui o quadro da vez (YUV, como sai do decodificador) e o envio da CG
// (px21_tela_final.h, video; V80wn) desenha este quadro no alvo da tela, no lugar do 640x448 da RAM do jogo. Quem converte a cor e muda o tamanho e a placa
// (um shader, traduzido pela px21rhi para todas as APIs): o custo na CPU e so a copia do quadro, em qualquer resolucao.
// Sem arquivo HD, ou com PX21_CGS_HD=0: tudo como antes. Nada aqui depende de sistema operacional (Windows/macOS/ARM iguais).
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/gfx/px21_gravador.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>
namespace px21cghd {
// Y: 4 pontos por texel RGBA; UV: U e V intercalados, 2 pares por texel
struct Quadro { uint32_t numero = 0, w = 0, h = 0; std::vector<uint32_t> y, uv; };
struct Estado { std::mutex mx; std::shared_ptr<const Quadro> atual; std::atomic<bool> ativo{false}; std::atomic<uint64_t> desenhados{0}, semQuadro{0}; };
inline Estado &estado() { static Estado e; return e; }
inline bool ativo() { return estado().ativo.load(std::memory_order_acquire); }
inline void publicar(std::shared_ptr<const Quadro> q) { auto &e = estado(); const bool ha = bool(q); { std::lock_guard<std::mutex> l(e.mx); e.atual = std::move(q); } e.ativo.store(ha, std::memory_order_release); }
inline std::shared_ptr<const Quadro> pegar() { auto &e = estado(); std::lock_guard<std::mutex> l(e.mx); return e.atual; }

inline uint32_t larguraY(uint32_t w) { return (w + 3u) / 4u; }
inline uint32_t larguraUV(uint32_t w) { return ((w + 1u) / 2u + 1u) / 2u; }
// empacota os 3 planos do decodificador (YUV 4:2:0 de 8 bits)
inline std::shared_ptr<Quadro> empacotar(uint32_t numero, uint32_t w, uint32_t h, const uint8_t *const d[3], const int passo[3]) {
    auto q = std::make_shared<Quadro>(); q->numero = numero; q->w = w; q->h = h;
    const uint32_t ly = larguraY(w), lc = larguraUV(w), cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    q->y.assign(size_t(ly) * h, 0u); q->uv.assign(size_t(lc) * ch, 0x80808080u);
    for (uint32_t y = 0; y < h; ++y) std::memcpy(q->y.data() + size_t(y) * ly, d[0] + ptrdiff_t(y) * passo[0], w);
    for (uint32_t y = 0; y < ch; ++y) {
        uint8_t *o = reinterpret_cast<uint8_t *>(q->uv.data() + size_t(y) * lc); const uint8_t *u = d[1] + ptrdiff_t(y) * passo[1], *v = d[2] + ptrdiff_t(y) * passo[2];
        for (uint32_t x = 0; x < cw; ++x) { o[2u * x] = u[x]; o[2u * x + 1u] = v[x]; }
    }
    return q;
}

inline const char *vertice() {
    return R"(#version 430 core
layout(std140, binding = 0) uniform Cg { vec4 uRet; vec4 uTam; ivec4 uVid; };
void main() {
    vec2 p = uRet.xy + vec2((gl_VertexID & 1) != 0 ? uRet.z : 0.0, (gl_VertexID & 2) != 0 ? uRet.w : 0.0);
    gl_Position = vec4(p / uTam.xy * 2.0 - 1.0, 0.0, 1.0);
}
)";
}
inline const char *fragmento() {
    return R"(#version 430 core
layout(std140, binding = 0) uniform Cg { vec4 uRet; vec4 uTam; ivec4 uVid; }; // retangulo no alvo; tamanho do alvo; video: w, h, amostras x, y
layout(binding = 0) uniform sampler2D uY;
layout(binding = 1) uniform sampler2D uUV;
out vec4 oCor;
float pontoY(ivec2 p) {
    p = clamp(p, ivec2(0), uVid.xy - 1);
    vec4 t = texelFetch(uY, ivec2(p.x >> 2, p.y), 0); int k = p.x & 3;
    return k == 0 ? t.r : k == 1 ? t.g : k == 2 ? t.b : t.a;
}
vec2 pontoUV(ivec2 p) {
    p = clamp(p, ivec2(0), (uVid.xy + 1) / 2 - 1);
    vec4 t = texelFetch(uUV, ivec2(p.x >> 1, p.y), 0);
    return (p.x & 1) == 0 ? t.rg : t.ba;
}
vec3 amostra(vec2 p) { // p em pixels do video (centro do primeiro = 0,5); bilinear a mao, porque os pontos estao empacotados
    vec2 a = p - 0.5, i = floor(a), f = a - i; ivec2 q = ivec2(i);
    float y = mix(mix(pontoY(q), pontoY(q + ivec2(1, 0)), f.x), mix(pontoY(q + ivec2(0, 1)), pontoY(q + ivec2(1, 1)), f.x), f.y);
    a = p * 0.5 - 0.5; i = floor(a); f = a - i; q = ivec2(i);
    vec2 c = mix(mix(pontoUV(q), pontoUV(q + ivec2(1, 0)), f.x), mix(pontoUV(q + ivec2(0, 1)), pontoUV(q + ivec2(1, 1)), f.x), f.y);
    return vec3(y, c);
}
void main() {
    vec2 passo = vec2(uVid.xy) / uRet.zw, o = (gl_FragCoord.xy - uRet.xy - 0.5) * passo;
    vec3 s = vec3(0.0); // ao reduzir (resolucao original) tira a media de varios pontos: sem serrilhado
    for (int j = 0; j < uVid.w; ++j) for (int i = 0; i < uVid.z; ++i) s += amostra(o + (vec2(float(i), float(j)) + 0.5) / vec2(uVid.zw) * passo);
    s = s / float(uVid.z * uVid.w) * 255.0;
    // a mesma conta do conversor do jogo (0x1b59d0), BT.601
    float y = max(s.x - 16.0, 0.0) * (19077.0 / 16384.0), u = s.y - 128.0, v = s.z - 128.0;
    oCor = vec4(clamp(vec3(y + v * (13075.0 / 8192.0), y - u * (3209.0 / 8192.0) - v * (6660.0 / 8192.0), y + u * (16525.0 / 8192.0)) / 255.0, 0.0, 1.0), 0.0);
}
)";
}

// V80zi: programas da CG e das laterais: feitos na abertura (gs_backend_registry.cpp); antes nasciam no 1o quadro da 1a CG e paravam a imagem ~200 ms
struct Programa { px21gfx::Gravador *feito = nullptr; px21gfx::ProgramId prog = 0; px21gfx::PipelineId pipe = 0; px21gfx::BufferId buf = 0; };
inline Programa &programaCg() { static Programa p; return p; }
inline Programa &programaLaterais() { static Programa p; return p; }
inline const char *fragmentoLaterais() {
    return R"(#version 430 core
layout(std140, binding = 0) uniform Cg { vec4 uRet; vec4 uTam; ivec4 uVid; };
layout(binding = 0) uniform sampler2D uImg;
out vec4 oCor;
void main() { vec4 t = texture(uImg, (gl_FragCoord.xy - uRet.xy) / uRet.zw); oCor = vec4(t.rgb * min(t.a * (255.0 / 128.0), 1.0), 1.0); } // alfa do pacote: 128 = cheio
)";
}
inline void preparar(px21gfx::Gravador *g) {
    using namespace px21gfx;
    for (int i = 0; i < 2; ++i) {
        Programa &p = i ? programaLaterais() : programaCg(); if (p.feito == g) continue;
        ShaderSource s; s.name = i ? "px21_cg_laterais_V80xx" : "px21_cg_hd_V80wm"; s.glslVertex = vertice(); s.glslFragment = i ? fragmentoLaterais() : fragmento(); p.prog = g->createProgram(s);
        PipelineDesc pd; pd.program = p.prog; pd.prim = Prim::TriangleStrip; if (i) pd.colorMask = 0x7; p.pipe = g->createPipeline(pd);
        p.buf = g->createBuffer(BufferKind::Constant, 256u); p.feito = g;
    }
}
// Desenha o quadro no retangulo x,y,w,h (pixels reais) do alvo de largura x altura reais. Chamado na ordem do jogo (so grava pedidos).
inline void desenhar(px21gfx::Gravador &g, px21gfx::TextureId alvo, uint32_t larg, uint32_t alt, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const Quadro &q, uint32_t margem = 0) {
    using namespace px21gfx;
    static Gravador *feito = nullptr; static TextureId ty = 0, tuv = 0; static uint32_t vw = 0, vh = 0;
    preparar(&g); const PipelineId pipe = programaCg().pipe; const BufferId buf = programaCg().buf; // V80zi: normalmente ja feito
    if (feito != &g) { ty = tuv = 0; vw = vh = 0; feito = &g; }
    if (vw != q.w || vh != q.h) {
        if (ty) { g.destroyTexture(ty); g.destroyTexture(tuv); }
        ty = g.createTexture(larguraY(q.w), q.h, Format::RGBA8); tuv = g.createTexture(larguraUV(q.w), (q.h + 1u) / 2u, Format::RGBA8); vw = q.w; vh = q.h;
    }
    std::vector<uint32_t> a(q.y), b(q.uv);
    g.writeTexture(ty, 0, 0, larguraY(q.w), q.h, std::move(a), 1u);
    g.writeTexture(tuv, 0, 0, larguraUV(q.w), (q.h + 1u) / 2u, std::move(b), 1u);
    auto amostras = [](uint32_t de, uint32_t para) { return int32_t(std::clamp<uint32_t>((de * 4u + para * 3u - 1u) / (para * 4u), 1u, 4u)); }; // ate 1,25x de reducao: 1
    const float f[8] = {float(x), float(y), float(w), float(h), float(larg), float(alt), 0.0f, 0.0f};
    const int32_t v[4] = {int32_t(q.w), int32_t(q.h), amostras(q.w, w), amostras(q.h, h)};
    std::vector<uint8_t> cb(256u, 0u); std::memcpy(cb.data(), f, 32); std::memcpy(cb.data() + 32, v, 16);
    g.updateBuffer(buf, 0, std::move(cb));
    NativePass np; np.color = alvo; np.width = larg; np.height = alt;
    NativeDraw dr; dr.pipeline = pipe; dr.count = 4; dr.constants[0] = {0, buf, 0, 256u}; dr.constantCount = 1;
    dr.textures[0] = {0, ty, false, Wrap::Clamp, Wrap::Clamp}; dr.textures[1] = {1, tuv, false, Wrap::Clamp, Wrap::Clamp}; dr.textureCount = 2;
    dr.scissor[0] = int32_t(x); dr.scissor[1] = int32_t(y); dr.scissor[2] = int32_t(std::min(w, larg - std::min(x, larg))); dr.scissor[3] = int32_t(std::min(h, alt - std::min(y, alt)));
    dr.scissor[0] += int32_t(margem); dr.scissor[2] -= int32_t(2u * margem); // V80wn: colunas da borda que o jogo nao mostra
    if (dr.scissor[2] <= 0 || dr.scissor[3] <= 0) return;
    std::vector<NativeDraw> l{dr}; g.submit(np, std::move(l));
    estado().desenhados.fetch_add(1, std::memory_order_relaxed);
}
// PX21 V80xx (pedido do usuario 20-21/12/2026): LATERAIS DA CG em tela larga: as linhas do Ultra T (hud/fundos.pak, chave "LATERAIS",
// 7680x2160 = 32:9 com o buraco 4:3 no meio). A imagem e posta na altura da tela, centrada na CG; o que passa da tela fica de fora. Vai
// ANTES da CG (a CG cobre o meio) e sobre o preto das laterais: cor x alfa da imagem, sem mistura, so nos canais de cor (o alfa do alvo fica).
constexpr uint64_t kChaveLaterais = 0x4C41544552414953ull;
inline void desenharLaterais(px21gfx::Gravador &g, px21gfx::TextureId alvo, uint32_t larg, uint32_t alt, uint32_t xCg, uint32_t wCg, uint32_t hCg,
                             px21gfx::TextureId tex, uint32_t texW, uint32_t texH) {
    using namespace px21gfx;
    preparar(&g); const PipelineId pipe = programaLaterais().pipe; const BufferId buf = programaLaterais().buf; // V80zi
    if (!tex || !texW || !texH || wCg >= larg) return;
    const float w = float(wCg) * float(texW) / (float(texH) * 4.0f / 3.0f), x0 = float(xCg) + float(wCg) * 0.5f - w * 0.5f; // buraco 4:3 = largura da CG
    const float f[8] = {x0, 0.0f, w, float(hCg), float(larg), float(alt), 0.0f, 0.0f};
    std::vector<uint8_t> cb(256u, 0u); std::memcpy(cb.data(), f, 32); g.updateBuffer(buf, 0, std::move(cb));
     // diagnostico: medidas reais
    NativePass np; np.color = alvo; np.width = larg; np.height = alt;
    NativeDraw dr; dr.pipeline = pipe; dr.count = 4; dr.constants[0] = {0, buf, 0, 256u}; dr.constantCount = 1;
    dr.textures[0] = {0, tex, true, Wrap::Clamp, Wrap::Clamp}; dr.textureCount = 1;
    dr.scissor[0] = 0; dr.scissor[1] = 0; dr.scissor[2] = int32_t(larg); dr.scissor[3] = int32_t(std::min(hCg, alt));
    std::vector<NativeDraw> l{dr}; g.submit(np, std::move(l));
}
} // namespace px21cghd
