// PX21 V80ul (etapa 19, parte 4): shader unico dos ultimos efeitos de tela (ver px21_efeitos_cena.h).
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include "ps2_runtime.h"
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_efeitos_cena.h"

namespace px21cena {
namespace {
// Bloco de constantes: paleta (256 cores) + parametros. Mesma disposicao da struct Constantes abaixo (std140, tudo em vec4).
#define PX21_BLOCO_CENA "layout(std140, binding = 0) uniform Cena { uvec4 uPal[64]; ivec4 uPar; ivec4 uMis; ivec4 uTes; ivec4 uPrf; vec4 uTam; vec4 uCor[3]; vec4 uDes; };\n"
struct Constantes {
    uint32_t pal[256];
    int32_t par[4];  // escala, modo, largura e altura da fonte (1x)
    int32_t mis[4];  // ALPHA do jogo: A, B, C, D
    int32_t tes[4];  // teste de alfa: ligado, comparacao, referencia, falha
    int32_t prf[4];  // FIX do ALPHA, alfa da cor, teste de profundidade, forca pelo alfa da cena
    float tam[4];    // V80xj: pixels da placa por pixel do jogo (x, y), faixa da profundidade, profundidade do retangulo
    float cor[3][4], des[4];
};
static_assert(sizeof(Constantes) == 1168u, "disposicao do bloco");
const char *vertice() {
    return "#version 430 core\n" PX21_BLOCO_CENA R"(
void main() {
    gl_Position = vec4((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0, 0.0, 1.0);
}
)";
}
const char *fragmento() {
    return "#version 430 core\n" PX21_BLOCO_CENA R"(
layout(binding = 0) uniform sampler2D uFonte;
layout(binding = 1) uniform sampler2D uProf;
out vec4 oCor;
uint paleta(int i) { return uPal[i >> 2][i & 3]; }
uint profundidade() { return uint(min(texelFetch(uProf, ivec2(gl_FragCoord.xy), 0).r * uTam.z, 4294967040.0)); }
bool passaProf(uint z) { // o teste de profundidade do retangulo do jogo
    uint r = uTam.w >= 4294967040.0 ? 4294967295u : uint(uTam.w);
    if (uPrf.z == 0) return false;
    if (uPrf.z == 2) return r >= z;
    if (uPrf.z == 3) return r > z;
    return true;
}
bool passaAlfa(int a) {
    if (uTes.x == 0) return true;
    int r = uTes.z;
    if (uTes.y == 0) return false;
    if (uTes.y == 2) return a < r;
    if (uTes.y == 3) return a <= r;
    if (uTes.y == 4) return a == r;
    if (uTes.y == 5) return a >= r;
    if (uTes.y == 6) return a > r;
    if (uTes.y == 7) return a != r;
    return true;
}
vec3 amostra(vec2 c) { return textureLod(uFonte, c / vec2(uPar.zw), 0.0).rgb; }
void main() {
    vec2 p = gl_FragCoord.xy / uTam.xy - 0.5; // pixel do jogo (inteiro em 1x)
    if (uPar.y == 1) { // indice: bits 8-15 da profundidade no alfa
        oCor = vec4(0.0, 0.0, 0.0, float((profundidade() >> 8) & 255u) / 255.0);
    } else if (uPar.y == 2) { // nevoa: indice no alfa da cena -> cor e forca
        if (!passaProf(profundidade())) discard;
        ivec4 d = ivec4(round(texelFetch(uFonte, ivec2(gl_FragCoord.xy), 0) * 255.0));
        uint e = paleta(d.a);
        ivec3 s = ivec3(int(e & 255u), int((e >> 8) & 255u), int((e >> 16) & 255u));
        int a = min(255, (int(e >> 24) * uPrf.y) >> 7);
        if (!passaAlfa(a)) discard;
        ivec3 A = uMis.x == 0 ? s : uMis.x == 1 ? d.rgb : ivec3(0), B = uMis.y == 0 ? s : uMis.y == 1 ? d.rgb : ivec3(0), D = uMis.w == 0 ? s : uMis.w == 1 ? d.rgb : ivec3(0);
        int f = uMis.z == 0 ? a : uMis.z == 1 ? d.a : uPrf.x;
        oCor = vec4(vec3(clamp((((A - B) * f) >> 7) + D, ivec3(0), ivec3(255))) / 255.0, 1.0);
    } else if (uPar.y == 3) { // forca do foco pela tabela, direto da profundidade
        uint z = profundidade();
        int a = int(paleta(int((z >> 8) & 255u)) >> 24);
        if (!passaProf(z) || !passaAlfa(a)) discard;
        oCor = vec4(0.0, 0.0, 0.0, float(a) / 255.0);
    } else if (uPar.y == 4) { // textura da sombra: verde -> alfa (e vermelho -> azul)
        oCor = texelFetch(uFonte, ivec2(gl_FragCoord.xy), 0).rgrg;
    } else if (uPar.y == 5 || uPar.y == 6) {
        // O PS2 repetia 4 vezes "75% da imagem deslocada 1,8125 pixel + 25% dela" em cada direcao: somadas, sao 5 amostras por direcao
        const float peso[5] = float[5](0.00390625, 0.046875, 0.2109375, 0.421875, 0.31640625);
        vec3 s = vec3(0.0);
        for (int k = 0; k < 5; ++k) {
            float o = 1.8125 * float(k);
            s += peso[k] * (uPar.y == 5 ? amostra(vec2(0.25 + 2.0 * p.x, 0.75 + 2.0 * max(p.y - o, 0.0))) : amostra(vec2(max(p.x + 0.5 - o, 0.5), p.y + 0.5)));
        }
        oCor = vec4(s, 0.5);
    } else { // compor: cena + desfocada (mistura A, somas B e C). uProf = a cena; uFonte = a desfocada
        vec4 cena = texelFetch(uProf, ivec2(gl_FragCoord.xy), 0);
        vec2 lim0 = vec2(5.5), lim1 = vec2(319.5, 223.5);
        vec3 s = min(amostra(clamp(7.75 + p * 0.5, lim0, lim1)) * uCor[0].rgb, vec3(1.0));
        float f = uPrf.w != 0 ? cena.a * (255.0 / 128.0) : uCor[0].a;
        vec3 r = clamp(cena.rgb + (s - cena.rgb) * f, 0.0, 1.0);
        float a = uCor[0].a * (128.0 / 255.0);
        for (int k = 1; k < 3; ++k) {
            if (uCor[k].a == 0.0) continue;
            vec2 q = p - (k == 1 ? uDes.xy : uDes.zw);
            if (q.x < 0.0 || q.y < 0.0 || q.x >= 640.0 || q.y >= 448.0) continue;
            r = min(r + min(amostra(clamp(7.5 + q * 0.5, lim0, lim1)) * uCor[k].rgb, vec3(1.0)) * uCor[k].a, vec3(1.0));
            a = 128.0 / 255.0;
        }
        oCor = vec4(r, a);
    }
}
)";
}
} // namespace

void relatar(const char *quem) {
    return;
    
}

static px21gfx::Gravador *feito = nullptr; static px21gfx::ProgramId prog = 0; static px21gfx::PipelineId pipe[3] = {}; static px21gfx::BufferId buf = 0;
void preparar(px21gfx::Gravador *dev) { // V80xk: chamado ao criar o renderizador (antes da 1a imagem)
    if (feito != dev) {
        px21gfx::ShaderSource s; s.name = "px21_efeitos_cena_V80ul"; s.glslVertex = vertice(); s.glslFragment = fragmento();
        prog = dev->createProgram(s);
        static const uint8_t mascara[3] = {0xF, 0x8, 0x7}; // tudo; so alfa; so cor
        for (int i = 0; i < 3; ++i) { px21gfx::PipelineDesc pd; pd.program = prog; pd.prim = px21gfx::Prim::TriangleStrip; pd.colorMask = mascara[i]; pipe[i] = dev->createPipeline(pd); }
        buf = dev->createBuffer(px21gfx::BufferKind::Constant, uint32_t(sizeof(Constantes))); feito = dev;
    }
}
// Thread de desenho
bool desenhar(const Pedido &P, px21quadro::Destino &d) {
    px21gfx::Gravador *dev = d.placa();
    if (!dev) return false;
    const bool proprio = P.fonte.fbp == P.alvo.fbp, compor = P.modo == kCompor;
    uint32_t fw = 0, fh = uint32_t(P.altura);
    px21gfx::TextureId fonte = 0;
    if (proprio) { if (!d.tamanhoAlvo(P.alvo, fw, fh)) return false; }
    else { if (P.modo == kReduzir) fh = 448u; else if (compor) fh = 224u; fonte = d.texturaDoAlvo(P.fonte, fw, fh); if (!fonte) return false; }
    preparar(dev); // V80xk: normalmente ja feito na abertura
    const bool usaProf = P.modo == kIndiceNoAlfa || P.modo == kNevoa || P.modo == kForcaNoAlfa;
    const bool cobre = P.modo == kReduzir; // so este escreve a area toda sem ler o alvo
    return d.desenhar(P.alvo, 0, 0, P.largura - 1, P.altura - 1, [&](px21gfx::Gravador &g, const px21gfx::Pass &pass) {
        if (usaProf && !pass.depth) return;
        const px21gfx::Gravador::Real R = g.real(pass.width, pass.height); // V80xj
        Constantes C{}; std::memcpy(C.pal, P.pal, sizeof C.pal);
        C.par[0] = 1; C.par[1] = P.modo; C.par[2] = int32_t(fw); C.par[3] = int32_t(fh);
        for (int i = 0; i < 4; ++i) C.mis[i] = int32_t((P.alpha >> (2 * i)) & 3u);
        C.tes[0] = int32_t(P.teste & 1u); C.tes[1] = int32_t((P.teste >> 1) & 7u); C.tes[2] = int32_t((P.teste >> 4) & 0xFFu); C.tes[3] = int32_t((P.teste >> 12) & 3u);
        C.prf[0] = int32_t((P.alpha >> 32) & 0xFFu); C.prf[1] = P.alfaCor; C.prf[2] = ((P.teste >> 16) & 1u) ? int32_t((P.teste >> 17) & 3u) : 1; C.prf[3] = P.alfaDaCena ? 1 : 0;
        const uint32_t tipo = P.alvo.zpsm & 0xFu;
        C.tam[0] = R.ex; C.tam[1] = R.ey; C.tam[2] = tipo == 0u ? 4294967296.0f : tipo == 1u ? 16777216.0f : 65536.0f; C.tam[3] = float(P.zDesenho);
        std::memcpy(C.cor, P.cor, sizeof C.cor); std::memcpy(C.des, P.desloca, sizeof C.des);
        std::vector<uint8_t> cb(sizeof C); std::memcpy(cb.data(), &C, sizeof C); g.updateBuffer(buf, 0, std::move(cb));
        px21gfx::NativePass np; np.color = pass.color; np.width = R.w; np.height = R.h; // sem profundidade: ela e lida como textura
        px21gfx::NativeDraw dr; dr.count = 4; dr.pipeline = pipe[P.modo == kIndiceNoAlfa || P.modo == kForcaNoAlfa ? 1 : P.modo == kNevoa ? 2 : 0];
        dr.constants[0] = {0, buf, 0, uint32_t(sizeof C)}; dr.constantCount = 1;
        const px21gfx::TextureId f = proprio ? (usaProf && P.modo != kNevoa ? pass.depth : pass.color) : fonte;
        const px21gfx::TextureId z = compor ? pass.color : usaProf ? pass.depth : f;
        dr.textures[0] = {0, f, P.modo >= kReduzir, px21gfx::Wrap::Clamp, px21gfx::Wrap::Clamp}; dr.textures[1] = {1, z, false, px21gfx::Wrap::Clamp, px21gfx::Wrap::Clamp}; dr.textureCount = 2;
        dr.scissor[0] = 0; dr.scissor[1] = 0; dr.scissor[2] = int32_t(px21gfx::Gravador::pixel(float(P.largura), R.ex)); dr.scissor[3] = int32_t(px21gfx::Gravador::pixel(float(P.altura), R.ey));
        std::vector<px21gfx::NativeDraw> v{dr}; g.submit(np, std::move(v));
    }, cobre);
}

// Teste visual: o jogo quase nunca liga estes efeitos nas fases gravadas. 8 fases de 120 quadros (a 1a sem nada, para comparar).
void teste(uint8_t *m, PS2Runtime *rt, uint32_t c) {
    static uint32_t n = 0; const uint32_t q = n++, fase = (q / 120u) % 8u; c &= kRam;
    if (!fase) return;
    const px21quadro::Alvo cena = alvoDaCena(m, c);
    static const float um[4] = {1.0f, 1.0f, 1.0f, 1.0f}, zero[4] = {};
    if (fase == 1u || fase == 2u || fase == 3u) {
        Pedido P; P.alvo = P.fonte = cena; P.zDesenho = 0xFFFFu; P.teste = r64(m, c + 0x438u); P.alpha = 0x44u;
        for (uint32_t i = 0; i < 256u; ++i) P.pal[i] = 0x00FF8040u | (((255u - i) / 2u) << 24); // longe = azulado
        std::vector<Pedido> v; P.modo = fase == 3u ? kForcaNoAlfa : kIndiceNoAlfa; v.push_back(P);
        if (fase == 2u) for (uint32_t i = 0; i < 256u; ++i) P.pal[i] = 0x80000000u | i | (i << 8) | (i << 16); // mostra o indice em cinza
        if (fase != 3u) { P.modo = kNevoa; v.push_back(P); }
        std::vector<Item> l; l.push_back(passe(std::move(v))); pedir(m, c, std::move(l));
        if (fase == 3u) cenaDesfocada(m, c, um, zero, zero, zero, true); // foco: longe desfocado
    } else if (fase == 4u) { const float A[4] = {1.0f, 1.0f, 1.0f, 0.99f}; cenaDesfocada(m, c, A, zero, zero, zero, false);
    } else if (fase == 5u) { const float A[4] = {1.0f, 1.0f, 1.0f, 0.0f}, B[4] = {1.0f, 0.5f, 0.2f, 0.4f}, D[4] = {40.0f, 0.0f, 0.0f, 0.0f}; cenaDesfocada(m, c, A, B, zero, D, false);
    } else if (fase == 6u) { const float z[4] = {320.0f, 224.0f, 10.0f, 7.0f}, k[4] = {1.0f, 1.0f, 1.0f, 0.5f}; zoom(m, rt, c, z, k, 3u);
    } else { // 4 particulas inventadas no meio da tela (matriz simples: posicao ja em pixels)
        const float M[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {2048, 2048, 16000000, 1}}; std::vector<Particula> ps;
        for (int i = 0; i < 48; ++i) ps.push_back({{float(i % 4) * 130.0f - 195.0f + float(i / 4) * 4.0f, 0.0f, 0.0f}, 60.0f, 0.0f, 1.0f, {128, 128, 128, 128}}); // 4 grupos de 12 sobrepostas
        std::vector<Item> l; pedirTremor(m, rt, tremor(M, -1.0f, -1.0f, ps), l); pedir(m, c, std::move(l));
    }
}
} // namespace px21cena
