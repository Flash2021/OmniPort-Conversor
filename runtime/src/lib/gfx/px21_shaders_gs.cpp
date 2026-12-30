// PX21 V80py (etapa 9b): FONTES DOS SHADERS DO GS E DOS MODELOS F5 (fonte unica GLSL, dialeto GL 4.3; o gravador de desenhos traduz para o
// dialeto da px21rhi) + nomes das APIs. Sairam do dispositivo OpenGL antigo (apagado no passo e) sem mudar o texto das contas.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_shader_familia5.h" // V80bh
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace px21gfx {

const char *apiName(Api api) {
    switch (api) {
    case Api::OpenGL: return "opengl";
    case Api::Vulkan: return "vulkan";
    case Api::D3D11: return "d3d11";
    case Api::D3D12: return "d3d12";
    case Api::Metal: return "metal"; // V80qt
    }
    return "?";
}

bool parseApi(const std::string &name, Api &out) {
    if (name == "opengl" || name == "gl") { out = Api::OpenGL; return true; }
    if (name == "vulkan" || name == "vk") { out = Api::Vulkan; return true; }
    if (name == "d3d11" || name == "dx11") { out = Api::D3D11; return true; }
    if (name == "d3d12" || name == "dx12") { out = Api::D3D12; return true; }
    if (name == "metal") { out = Api::Metal; return true; } // V80qt
    return false;
}

bool DrawUniforms::operator==(const DrawUniforms &o) const {
    return std::memcmp(this, &o, sizeof(DrawUniforms)) == 0;
}

namespace {
const char *kVertexShader = R"(#version 430 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec3 aTex;
layout(location = 3) in float aFog;
uniform vec2 uPosScale;
uniform float uPosOffset;
uniform vec2 uEscY; // V80xj: eixo y (x = uTexelScale, y = uPosOffset)
uniform int uZeroToOne;
out vec4 vColor;
out vec3 vTex;
out float vFog;
void main() {
    float z = uZeroToOne != 0 ? aPos.z : aPos.z * 2.0 - 1.0;
    gl_Position = vec4((aPos.x + uPosOffset) * uPosScale.x - 1.0, (aPos.y + uEscY.y) * uPosScale.y - 1.0, z, 1.0);
    vColor = aColor;
    vTex = aTex;
    vFog = aFog;
}
)";

// V80bh: vertex shader da familia 5 da VU1 (fonte unica em px21_shader_familia5.h) + conversao para o alvo,
// com as mesmas saidas do kVertexShader (o shader de pixel do GS e o mesmo).
// V80ct (4d): variante "multi" = varios lotes F5 num desenho so; as constantes de cada lote vem de um
// buffer (slot 2, mesmo layout de 192 bytes do bloco std140; V80gp: eram 128) indexado pelo numero do lote de cada vertice.
std::string familia5ComumMulti() {
    std::string c = px21render::familia5VertexComum();
    const size_t a = c.find("layout(std140, binding = 0) uniform Familia5 {");
    const size_t b = a == std::string::npos ? a : c.find("};", a);
    if (a == std::string::npos || b == std::string::npos) return c;
    return c.substr(0, a) +
           "struct Familia5Lote { vec4 m[4]; vec4 luzDir; vec4 luzCor; vec4 ambiente; ivec4 modo; vec4 luz1Dir; vec4 luz1Cor; vec4 luz2Dir; vec4 luz2Cor; };\n" // V80gp
           "layout(std430, binding = 2) readonly buffer Familia5Lotes { Familia5Lote gLotes[]; };\n"
           "layout(location = 3) in int aLote;\n"
           "#define uM gLotes[aLote].m\n#define uLuzDir gLotes[aLote].luzDir\n#define uLuzCor gLotes[aLote].luzCor\n"
           "#define uAmbiente gLotes[aLote].ambiente\n#define uModo gLotes[aLote].modo\n"
           "#define uLuz1Dir gLotes[aLote].luz1Dir\n#define uLuz1Cor gLotes[aLote].luz1Cor\n" // V80gp
           "#define uLuz2Dir gLotes[aLote].luz2Dir\n#define uLuz2Cor gLotes[aLote].luz2Cor\n" +
           // PX21 V80ti (etapa 10, parte 5): SKINNING NA PLACA. Lote na pose fixa (uModo.x & 4; formato em px21_skin_placa.h): a
           // mesma formula da CPU (px21skingpu::formula, V80pi/pl) com as paletas dos ossos no fim deste buffer (linha k do buffer =
           // membro k % 12 do lote k / 12; o comeco de cada paleta nos .w livres). precise: sem fusao/reordem, na ordem da CPU.
           "#define PX21_SKIN_PLACA 1\n"
           "vec4 px21LinhaPal(int r) {\n"
           "    int i = r / 12, k = r - i * 12;\n"
           "    if (k < 4) return gLotes[i].m[k];\n"
           "    if (k == 4) return gLotes[i].luzDir;\n    if (k == 5) return gLotes[i].luzCor;\n    if (k == 6) return gLotes[i].ambiente;\n"
           "    if (k == 7) return intBitsToFloat(gLotes[i].modo);\n"
           "    if (k == 8) return gLotes[i].luz1Dir;\n    if (k == 9) return gLotes[i].luz1Cor;\n    if (k == 10) return gLotes[i].luz2Dir;\n"
           "    return gLotes[i].luz2Cor;\n}\n"
           "int px21S16(int x) { return (x << 16) >> 16; }\n"
           "void px21Skin(inout ivec4 q0, inout ivec4 q2) {\n"
           "    int ossos = q0.w, sl = (ossos >> 24) & 7;\n"
           "    float bf = sl == 0 ? uLuzCor.w : sl == 1 ? uAmbiente.w : sl == 2 ? uLuz1Dir.w : sl == 3 ? uLuz1Cor.w : sl == 4 ? uLuz2Dir.w : uLuz2Cor.w;\n"
           "    int base = floatBitsToInt(bf);\n"
           "    precise vec3 p = intBitsToFloat(q0.xyz);\n"
           "    precise vec3 nf = vec3(float(px21S16(q2.x)), float(q2.x >> 16), float(px21S16(q2.y))) / 4096.0;\n"
           "    precise vec3 w = vec3(float(q2.y >> 16), float(px21S16(q2.z)), float(q2.z >> 16)) / 4096.0;\n"
           "    precise vec3 pos = vec3(0.0), nrm = vec3(0.0);\n"
           "    for (int b = 0; b < 3; ++b) {\n"
           "        int vi = (ossos >> (8 * b)) & 255;\n"
           "        vec4 l0 = px21LinhaPal(base + vi), l1 = px21LinhaPal(base + ((vi + 1) & 255));\n"
           "        vec4 l2 = px21LinhaPal(base + ((vi + 2) & 255)), l3 = px21LinhaPal(base + ((vi + 3) & 255));\n"
           "        precise vec3 ap = l0.xyz * p.x + l1.xyz * p.y + l2.xyz * p.z + l3.xyz;\n"
           "        precise vec3 an = l0.xyz * nf.x + l1.xyz * nf.y + l2.xyz * nf.z;\n"
           "        pos += w[b] * ap; nrm += w[b] * an;\n"
           "    }\n"
           "    ivec3 iv = ivec3(clamp(nrm * 16.0, vec3(-2147483520.0), vec3(2147483520.0))); // FTOI4: trunca para zero\n"
           "    q0.xyz = floatBitsToInt(pos);\n"
           "    q2.xyz = (iv << 24) >> 24; // so o byte de baixo, com sinal (como a CPU grava)\n"
           "}\n" +
           c.substr(b + 2);
}
std::string familia5VertexShader(bool multi = false, bool contorno = false); // V80yb: contorno = casca do contorno
// V80eg (4g): geometry shader do recorte NATIVO no plano de perto (w >= 0,1), so para os triangulos que cruzam a faixa
// de guarda (uConv1.w = 2). Mesma conta da rotina 0x2028 da VU1: vertice novo = P + (P - C) * t, t = (0,1 - wP)/(wP - wC),
// com a cor e o uv interpolados linearmente em coordenadas homogeneas (gl_Position e linear no clip); ordem de saida igual
// (anterior se dentro, depois a intersecao). Depois a cor e afim na tela (vColorW / vWw), como o GS faz entre os vertices.
// As laterais (+-350 px, fora da tela) ficam com gl_ClipDistance 1..4.
const char *kFamilia5GeometryShader = R"(#version 430 core
layout(triangles) in;
layout(triangle_strip, max_vertices = 18) out;
in vec4 vsColor[]; in vec3 vsTex[]; in vec4 vsClip[];
// V80jc: luz por pixel (normal interpolada como a cor; constantes do lote passam sem mudar)
in vec3 vsNrm[]; in float vsNrmLen[]; flat in int vsLit[]; flat in vec4 vsLz0[]; flat in vec4 vsLc0[]; flat in vec4 vsLz1[];
flat in vec4 vsLc1[]; flat in vec4 vsLz2[]; flat in vec4 vsLc2[]; flat in vec4 vsAmb[]; flat in ivec3 vsSoma[];
out vec3 vNrm; out float vNrmLen; flat out int vLit; flat out vec4 vLz0; flat out vec4 vLc0; flat out vec4 vLz1;
flat out vec4 vLc1; flat out vec4 vLz2; flat out vec4 vLc2; flat out vec4 vAmb; flat out ivec3 vSoma;
in gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[5]; } gl_in[];
out gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[5]; };
out vec4 vColor; out vec3 vTex; out float vFog; out float vAtras; out vec4 vColorW; out float vWw;
// V80eg: recorte COMPLETO da rotina 0x2028 (5 planos na ordem perto, +x, -x, +y, -y; leque a partir do 1o vertice), em
// coordenadas homogeneas: k = clip (para os planos), p = gl_Position (linear no clip), c = cor, t = uv.
struct V { vec4 k; vec4 p; vec4 c; vec3 t; vec3 n; float ln; }; // V80jc: + normal e tamanho
float dist(V v, int pl) { // > 0 = fora
    if (pl == 0) return 0.1 - v.k.w;
    float x = (pl <= 2 ? v.k.x : v.k.y) - 2048.0 * v.k.w;
    return ((pl == 1 || pl == 3) ? x : -x) - 350.0 * v.k.w;
}
V mistura(V a, V b, float t) {
    V v; v.k = (a.k - b.k) * t + a.k; v.p = (a.p - b.p) * t + a.p; v.c = (a.c - b.c) * t + a.c; v.t = (a.t - b.t) * t + a.t;
    v.n = (a.n - b.n) * t + a.n; v.ln = (a.ln - b.ln) * t + a.ln; return v; // V80jc
}
void emite(V v) {
    gl_Position = v.p; for (int q = 0; q < 5; ++q) gl_ClipDistance[q] = 1.0;
    vColor = v.c; vTex = v.t; vFog = 0.0; vAtras = 0.0; vColorW = v.c * v.p.w; vWw = v.p.w;
    vNrm = v.n; vNrmLen = v.ln; vLit = vsLit[0]; vLz0 = vsLz0[0]; vLc0 = vsLc0[0]; vLz1 = vsLz1[0]; vLc1 = vsLc1[0]; // V80jc
    vLz2 = vsLz2[0]; vLc2 = vsLc2[0]; vAmb = vsAmb[0]; vSoma = vsSoma[0];
    EmitVertex();
}
void main() {
    V a[8], b[8]; int n = 3;
    for (int i = 0; i < 3; ++i) { a[i].k = vsClip[i]; a[i].p = gl_in[i].gl_Position; a[i].c = vsColor[i]; a[i].t = vsTex[i]; a[i].n = vsNrm[i]; a[i].ln = vsNrmLen[i]; }
    for (int pl = 0; pl < 5; ++pl) {
        bool algumFora = false; // como a VU1: plano sem vertice fora nao roda (a lista nao gira)
        for (int i = 0; i < n; ++i) algumFora = algumFora || dist(a[i], pl) > 0.0;
        if (!algumFora) continue;
        int m = 0;
        for (int i = 0; i < n; ++i) {
            V pv = a[(i + n - 1) % n], cv = a[i];
            float dp = dist(pv, pl), dc = dist(cv, pl);
            bool pin = !(dp > 0.0), cin = !(dc > 0.0);
            if (pin && m < 8) b[m++] = pv;
            if (pin != cin && m < 8) b[m++] = mistura(pv, cv, dp / (dc - dp));
        }
        n = m;
        for (int i = 0; i < n; ++i) a[i] = b[i];
        if (n < 3) return;
    }
    for (int i = 1; i + 1 < n; ++i) { emite(a[0]); emite(a[i]); emite(a[i + 1]); EndPrimitive(); }
}
)";
std::string familia5VertexShaderGs(bool multi = false) { // V80eg: o mesmo VS, com as saidas renomeadas para o GS; V80py: multi (lotes) tambem
    std::string v = familia5VertexShader(multi);
    const std::string ver = "#version 430 core\n";
    return ver + "#define vColor vsColor\n#define vTex vsTex\n#define vFog vsFog\n#define vAtras vsAtras\n#define vColorW vsColorW\n#define vWw vsWw\n#define vClip vsClip\n" +
           // V80jc: entradas da luz por pixel
           "#define vNrm vsNrm\n#define vNrmLen vsNrmLen\n#define vLit vsLit\n#define vLz0 vsLz0\n#define vLc0 vsLc0\n#define vLz1 vsLz1\n#define vLc1 vsLc1\n#define vLz2 vsLz2\n#define vLc2 vsLc2\n#define vAmb vsAmb\n#define vSoma vsSoma\n" +
           v.substr(ver.size());
}
std::string familia5VertexShader(bool multi, bool contorno) {
    std::string comum = multi ? familia5ComumMulti() : std::string(px21render::familia5VertexComum());
    if (multi && contorno) { // V80zs: normal media por posicao (QW1.w, px21_skin_gpu.h) deformada pelos ossos, so para a direcao da casca
        const std::string de = "vec3 n = vec3(gQ2.xyz); const float ln = length(n);"; const size_t k = comum.find(de);
        if (k != std::string::npos) comum.replace(k, de.size(), "vec3 n = vec3(gQ2.xyz);\n#ifdef PX21_SKIN_PLACA\n"
            "        if ((uModo.x & 4) != 0 && (aQ1.w & 0x40000000) != 0) { ivec4 a = aQ0, b = aQ2; ivec3 m = ivec3(aQ1.w << 22, aQ1.w << 12, aQ1.w << 2) >> 22; m *= 8;\n"
            "            b.x = (m.x & 0xFFFF) | (m.y << 16); b.y = (b.y & int(0xFFFF0000u)) | (m.z & 0xFFFF); px21Skin(a, b); if (dot(vec3(b.xyz), vec3(b.xyz)) > 1.0) n = vec3(b.xyz); }\n"
            "#endif\n        const float ln = length(n);");
    }
    return std::string("#version 430 core\n") + (contorno ? "#define CONTORNO 1\nuniform float uCel;\n" : "") + comum + R"(
uniform vec2 uPosScale;
uniform float uPosOffset;
uniform vec2 uEscY; // V80xj: eixo y (x = uTexelScale, y = uPosOffset)
uniform int uZeroToOne;
layout(std140, binding = 1) uniform Familia5Conv {
    vec4 uConv0; // ofx, ofy (pixels 1x), zMax, zFaixa
    vec4 uConv1; // tw, th, triangulos da VU1 (1 = sem o descarte "fora do alcance"), 0
};
out vec4 vColor;
out vec3 vTex;
out float vFog;
out float vAtras;
out vec4 vColorW; // V80eg: cor x w (cor afim na tela com posicao homogenea: vColorW / vWw)
out float vWw;
out vec4 vClip; // V80eg: posicao homogenea para o recorte do geometry shader
// V80jc: luz por pixel (so usada pelo shader de pixel com LUZPIXEL; sem ela as saidas sao ignoradas)
out vec3 vNrm; out float vNrmLen; flat out int vLit; flat out vec4 vLz0; flat out vec4 vLc0; flat out vec4 vLz1;
flat out vec4 vLc1; flat out vec4 vLz2; flat out vec4 vLc2; flat out vec4 vAmb; flat out ivec3 vSoma;
out gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[5]; }; // V80eg: igual ao bloco de entrada do GS
void main() {
    VerticeGs r = familia5();
    // V80bj: sem a volta de 16 bits do registro do GS (vertice muito fora da tela "dava a volta" e o
    // triangulo virava um poligono gigante cruzando a tela); a placa recorta com a coordenada real.
    // PX21 V80zzl (usuario 26/12/2026: "textura fica piscando quando fico em uma posicao"): o vertice era cortado para a grade do GS (1/16 de
    // pixel de 640x448 e distancia inteira). Em duas superficies coladas o corte dizia qual aparecia, e mudava com a camera. Agora vale a conta
    // exata, a mesma do recorte nativo abaixo. O "- 1.0" repoe a folga que o corte dava a sombras e marcas (essas ainda chegam em inteiros).
    float x = r.pos.x - uConv0.x;
    float y = r.pos.y - uConv0.y;
    float zf = min(max(r.pos.z - 1.0, 0.0), uConv0.z) / uConv0.w;
    float z = uZeroToOne != 0 ? zf : zf * 2.0 - 1.0;
    gl_Position = vec4((x + uPosOffset) * uPosScale.x - 1.0, (y + uEscY.y) * uPosScale.y - 1.0, z, 1.0);
    vColor = vec4(vec3(r.cor), float(r.alfa)); // V80bq
    vTex = vec3(r.st.x * uConv1.x, r.st.y * uConv1.y, r.st.z);
    vFog = 0.0;
    vColorW = vColor; vWw = 1.0;
    for (int k = 0; k < 5; ++k) gl_ClipDistance[k] = 1.0;
    vClip = r.clip;
    // V80jc: a mesma conta da luz (px21_shader_familia5.h), refeita em cada pixel com a normal interpolada
    vNrm = vec3(gQ2.xyz) / 127.0; vNrmLen = length(vNrm); // V80ti: gQ2 = aQ2 (ou a normal deformada pelos ossos)
    vLit = (uModo.y != 0 && (uModo.x & 2) == 0) ? 1 : 0;
    vLz0 = uLuzDir; vLc0 = uLuzCor; vLz1 = uLuz1Dir; vLc1 = uLuz1Cor; vLz2 = uLuz2Dir; vLc2 = uLuz2Cor; vAmb = uAmbiente;
    vSoma = ivec3(uModo.w & 0xFF, (uModo.w >> 8) & 0xFF, (uModo.w >> 16) & 0xFF);
    // V80eg (4g): recorte NATIVO dos triangulos que cruzam a faixa de guarda (uConv1.w = 2; a CPU ja escolheu so os que a
    // rotina 0x2028 da VU1 recortaria). Posicao homogenea; a placa recorta em w >= 0,1 e na caixa |X-2048|, |Y-2048| <= 350
    // (gl_ClipDistance), como a rotina. Textura: uv interpolado em perspectiva = (s*q afim)/(q afim) do GS. Cor: afim na
    // tela por vColorW / vWw (os dois em perspectiva), sem noperspective (que quebra com vertice atras da camera).
    const bool nativo = uConv1.z == 0.0 && uConv1.w > 1.5;
    if (nativo) {
        float w = r.clip.w;
        float zh = (r.clip.z - w) / uConv0.w; // V80zzl: a mesma folga de 1
        gl_Position = vec4((r.clip.x + (uPosOffset - uConv0.x) * w) * uPosScale.x - w,
                           (r.clip.y + (uEscY.y - uConv0.y) * w) * uPosScale.y - w,
                           uZeroToOne != 0 ? zh : zh * 2.0 - w, w);
        float rx = r.clip.x - 2048.0 * w, ry = r.clip.y - 2048.0 * w;
        gl_ClipDistance[0] = w - 0.1;
        gl_ClipDistance[1] = 350.0 * w - rx;
        gl_ClipDistance[2] = 350.0 * w + rx;
        gl_ClipDistance[3] = 350.0 * w - ry;
        gl_ClipDistance[4] = 350.0 * w + ry;
        vColorW = vColor * w; vWw = w;
        vTex = vec3(r.uvb.x * uConv1.x, r.uvb.y * uConv1.y, 1.0);
    }
    // V80bj: tambem descarta o triangulo que toca vertice fora do alcance do GS (0..4096 px em 12.4): no PS2
    // a VU marca esses vertices (ADC) e o triangulo nao e desenhado; na placa ele cruzaria a tela.
    // V80bn: com os triangulos tirados do ADC da VU1 (uConv1.z = 1) o descarte "fora do alcance" sai: a VU1 desenha
    // triangulos com vertice muito fora da tela (ex.: as costas do personagem coladas na camera) e a placa recorta.
    bool fora = uConv1.z == 0.0 && (r.xyz.x < 0 || r.xyz.x > 0xFFFF || r.xyz.y < 0 || r.xyz.y > 0xFFFF);
    // V80dn: faixa de guarda do CLIP da VU1 (uConv1.w = 1): |X-2048| ou |Y-2048| > 1000 px, ou w fora de 0.1..2000.1 (q = 1/w)
    if (uConv1.z == 0.0 && uConv1.w != 0.0 && !nativo) {
        float gx = float(r.xyz.x) / 16.0 - 2048.0, gy = float(r.xyz.y) / 16.0 - 2048.0, w = 1.0 / r.st.z;
        fora = fora || abs(gx) > 1000.0 || abs(gy) > 1000.0 || abs(1000.1 - w) > 1000.0;
    }
    // V80bo: com os triangulos da VU1 nao ha descarte nenhum aqui (ela desenha ate triangulo com vertice atras
    // da camera, com Q negativo; a autoconferencia garante que a conta bate nesses vertices).
    vAtras = (uConv1.z == 0.0 && !nativo && (r.atras || fora)) ? 1.0 : 0.0; // V80eg: no nativo a placa recorta
    // PX21 V80zzq (usuario 26/12/2026: quedas na 33_04 e 34_01): o triangulo que toca um vertice destes nao aparece, mas so era recusado no shader de
    // pixel: vigas e feixes de luz perto da camera cobriam a tela inteira e a placa percorria tudo para jogar fora, nas duas passadas. Com a
    // distancia deste vertice muito fora do volume, o recorte da propria placa tira o triangulo antes de virar pixel (o que sobra na ponta e menor
    // que um pixel e continua recusado la). Vale em toda API, sem recurso extra. PX21_CORTA_FORA=0 volta.
#ifndef vAtras
    if (vAtras > 0.0) { gl_Position = vec4(0.0, 0.0, -1.0e6, 1.0); gl_ClipDistance[0] = -1.0e30; } // a 2a: com a trava de profundidade (limitaProfundidade) o corte por distancia nao existe
#endif
#ifdef CONTORNO
    vColor.rgb = vec3(14.0); vColorW = vColor * vWw; vLit = 0; // V80yb: textura x 14/128 = tom escuro da propria cor
#endif
}
)";
}

// PX21 V80zj: movimento de cada modelo (para o FSR 3.1): a mesma malha com a matriz/ossos deste quadro (lote 2i) e do anterior (2i + 1).
std::string movimentoVertexShader() {
    std::string c = familia5ComumMulti(); const std::string de = "gLotes[aLote]", para = "gLotes[gL]";
    for (size_t p = 0; (p = c.find(de, p)) != std::string::npos; p += para.size()) c.replace(p, de.size(), para);
    const std::string in = "layout(location = 3) in int aLote;\n"; const size_t k = c.find(in); if (k != std::string::npos) c.insert(k + in.size(), "int gL;\n");
    return "#version 430 core\n" + c + R"(
uniform vec2 uPosScale;
uniform float uPosOffset;
uniform vec2 uEscY;
layout(std140, binding = 1) uniform Familia5Conv { vec4 uConv0; vec4 uConv1; };
out vec4 vColor;  // posicao deste quadro
out vec4 vColorW; // posicao do quadro anterior
out gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[1]; };
vec4 posDe(int l) {
    gL = l; ivec4 q0 = aQ0, q2 = aQ2;
    if ((uModo.x & 4) != 0) px21Skin(q0, q2);
    vec3 p = (uModo.x & 1) != 0 ? vec3(q0.xyz) / 16.0 : intBitsToFloat(q0.xyz);
    return uM[0] * p.x + uM[1] * p.y + uM[2] * p.z + uM[3];
}
void main() {
    vec4 a = posDe(aLote), b = posDe(aLote + 1); float w = a.w;
    vColor = a; vColorW = b;
    gl_Position = vec4((a.x + (uPosOffset - uConv0.x) * w) * uPosScale.x - w, (a.y + (uEscY.y - uConv0.y) * w) * uPosScale.y - w, a.z / uConv0.w, w);
    gl_ClipDistance[0] = w - 0.1;
}
)";
}
const char *kMovimentoPixel = "#version 430 core\n"
    "in vec4 vColor;\nin vec4 vColorW;\nout vec4 oCor;\nuniform vec2 uTexDim;\n" // uTexDim = pixels da placa por pixel do jogo
    "void main() { oCor = vec4(vColorW.w > 0.05 ? (vColorW.xy / vColorW.w - vColor.xy / vColor.w) * uTexDim : vec2(0.0), 0.0, 1.0); }\n";

// Mesma aritmetica do GS em CPU (gs_cpu_backend.cpp): TFX, neblina, teste de alfa e FBA.
const char *kFragmentShader = R"(
in vec4 vColor;
in vec3 vTex;
in float vFog;
#if F5
in vec4 vColorW; // V80eg
in float vWw;
#define COR_VERTICE (vColorW / vWw)
#else
#define COR_VERTICE vColor
#endif
#if F5 && LUZPIXEL
// PX21 V80jc (PX21_LUZ_PIXEL=1): luz dos modelos por pixel. Mesmas luzes, cores, ambiente e regra (difusa, ate 3 luzes,
// x 126,5, + piscar do golpe) que a VU1 faz por vertice; nos vertices o resultado e o mesmo, entre eles a luz segue a curva
// da normal (sombreado liso, sem as faixas do Gouraud). Sem brilho especular: a estetica do original fica.
in vec3 vNrm; in float vNrmLen; flat in int vLit; flat in vec4 vLz0; flat in vec4 vLc0; flat in vec4 vLz1;
flat in vec4 vLc1; flat in vec4 vLz2; flat in vec4 vLc2; flat in vec4 vAmb; flat in ivec3 vSoma;
#endif
layout(location = 0, index = 0) out vec4 oColor;
layout(location = 0, index = 1) out vec4 oFactor;
uniform sampler2D uTex;
uniform vec2 uTexDim;
uniform vec2 uTexOffset;
uniform float uTexelScale;
uniform vec2 uEscY; // V80xj
uniform ivec2 uTexSize;
uniform ivec4 uRegion;
uniform float uAref;
uniform float uFix;
uniform vec3 uFogColor;
uniform vec3 uTexa;
uniform int uLinear; // V80ah
uniform float uCel; // V80xw: bits = personagens | cenario << 7 | efeitos << 14 | modo << 21 (0 = desligado)

// Alvo de 24/16 bits lido como textura: o alfa vem do TEXA, como no GS.
vec4 rtTexa(vec4 t) {
#if RTTEXA == 1
    t.a = (uTexa.z > 0.5 && t.r + t.g + t.b == 0.0) ? 0.0 : uTexa.x;
#elif RTTEXA == 2
    t.a = t.a >= 128.0 ? uTexa.y : ((uTexa.z > 0.5 && t.r + t.g + t.b == 0.0) ? 0.0 : uTexa.x);
#endif
    return t;
}

int wrapCoord(int c, int size, int mode, int lo, int hi) {
    if (mode == 0) return c & (size - 1);
    if (mode == 1) return clamp(c, 0, size - 1);
    if (mode == 2) return min(max(c, lo), hi);
    return (c & lo) | hi;
}

#if PALRT
// PX21 V80am: textura de 8 bits (T8 = 1, T8H = 2) lida de um alvo de 32 bits na placa, como o GS:
// endereco do texel na memoria (tabelas do GS), pixel/byte do alvo que guarda esse endereco, e a
// paleta (256 cores ja convertidas) na unidade 1. uPalInfo: tbp (blocos), tbw, fbp e fbw do alvo.
uniform sampler2D uPal;
uniform ivec4 uPalInfo;
uniform ivec4 uClutInfo; // V80bb: cbp da paleta (blocos), fbp e fbw do alvo onde ela esta
const int kPalBlock[32] = int[32](0, 1, 4, 5, 16, 17, 20, 21, 2, 3, 6, 7, 18, 19, 22, 23, 8, 9, 12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31);
const int kPalColumn8[256] = int[256](0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54, 8, 12, 24, 28, 40, 44, 56, 60, 10, 14, 26, 30, 42, 46, 58, 62, 33, 37, 49, 53, 1, 5, 17, 21, 35, 39, 51, 55, 3, 7, 19, 23, 41, 45, 57, 61, 9, 13, 25, 29, 43, 47, 59, 63, 11, 15, 27, 31, 96, 100, 112, 116, 64, 68, 80, 84, 98, 102, 114, 118, 66, 70, 82, 86, 104, 108, 120, 124, 72, 76, 88, 92, 106, 110, 122, 126, 74, 78, 90, 94, 65, 69, 81, 85, 97, 101, 113, 117, 67, 71, 83, 87, 99, 103, 115, 119, 73, 77, 89, 93, 105, 109, 121, 125, 75, 79, 91, 95, 107, 111, 123, 127, 128, 132, 144, 148, 160, 164, 176, 180, 130, 134, 146, 150, 162, 166, 178, 182, 136, 140, 152, 156, 168, 172, 184, 188, 138, 142, 154, 158, 170, 174, 186, 190, 161, 165, 177, 181, 129, 133, 145, 149, 163, 167, 179, 183, 131, 135, 147, 151, 169, 173, 185, 189, 137, 141, 153, 157, 171, 175, 187, 191, 139, 143, 155, 159, 224, 228, 240, 244, 192, 196, 208, 212, 226, 230, 242, 246, 194, 198, 210, 214, 232, 236, 248, 252, 200, 204, 216, 220, 234, 238, 250, 254, 202, 206, 218, 222, 193, 197, 209, 213, 225, 229, 241, 245, 195, 199, 211, 215, 227, 231, 243, 247, 201, 205, 217, 221, 233, 237, 249, 253, 203, 207, 219, 223, 235, 239, 251, 255);
const int kPalColumn32[64] = int[64](0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15, 16, 17, 20, 21, 24, 25, 28, 29, 18, 19, 22, 23, 26, 27, 30, 31, 32, 33, 36, 37, 40, 41, 44, 45, 34, 35, 38, 39, 42, 43, 46, 47, 48, 49, 52, 53, 56, 57, 60, 61, 50, 51, 54, 55, 58, 59, 62, 63);
const int kPalInvBlock32[32] = int[32](0, 1, 8, 9, 2, 3, 10, 11, 16, 17, 24, 25, 18, 19, 26, 27, 4, 5, 12, 13, 6, 7, 14, 15, 20, 21, 28, 29, 22, 23, 30, 31);
const int kPalInvColumn32[64] = int[64](0, 1, 8, 9, 2, 3, 10, 11, 4, 5, 12, 13, 6, 7, 14, 15, 16, 17, 24, 25, 18, 19, 26, 27, 20, 21, 28, 29, 22, 23, 30, 31, 32, 33, 40, 41, 34, 35, 42, 43, 36, 37, 44, 45, 38, 39, 46, 47, 48, 49, 56, 57, 50, 51, 58, 59, 52, 53, 60, 61, 54, 55, 62, 63);

const int kPalBlock4[32] = int[32](0, 2, 8, 10, 1, 3, 9, 11, 4, 6, 12, 14, 5, 7, 13, 15, 16, 18, 24, 26, 17, 19, 25, 27, 20, 22, 28, 30, 21, 23, 29, 31); // V80co: tabelas do T4 (ps2_gs_psmt4.h)
const int kPalColumn4[512] = int[512](0, 8, 32, 40, 64, 72, 96, 104, 2, 10, 34, 42, 66, 74, 98, 106, 4, 12, 36, 44, 68, 76, 100, 108, 6, 14, 38, 46, 70, 78, 102, 110, 16, 24, 48, 56, 80, 88, 112, 120, 18, 26, 50, 58, 82, 90, 114, 122, 20, 28, 52, 60, 84, 92, 116, 124, 22, 30, 54, 62, 86, 94, 118, 126, 65, 73, 97, 105, 1, 9, 33, 41, 67, 75, 99, 107, 3, 11, 35, 43, 69, 77, 101, 109, 5, 13, 37, 45, 71, 79, 103, 111, 7, 15, 39, 47, 81, 89, 113, 121, 17, 25, 49, 57, 83, 91, 115, 123, 19, 27, 51, 59, 85, 93, 117, 125, 21, 29, 53, 61, 87, 95, 119, 127, 23, 31, 55, 63, 192, 200, 224, 232, 128, 136, 160, 168, 194, 202, 226, 234, 130, 138, 162, 170, 196, 204, 228, 236, 132, 140, 164, 172, 198, 206, 230, 238, 134, 142, 166, 174, 208, 216, 240, 248, 144, 152, 176, 184, 210, 218, 242, 250, 146, 154, 178, 186, 212, 220, 244, 252, 148, 156, 180, 188, 214, 222, 246, 254, 150, 158, 182, 190, 129, 137, 161, 169, 193, 201, 225, 233, 131, 139, 163, 171, 195, 203, 227, 235, 133, 141, 165, 173, 197, 205, 229, 237, 135, 143, 167, 175, 199, 207, 231, 239, 145, 153, 177, 185, 209, 217, 241, 249, 147, 155, 179, 187, 211, 219, 243, 251, 149, 157, 181, 189, 213, 221, 245, 253, 151, 159, 183, 191, 215, 223, 247, 255, 256, 264, 288, 296, 320, 328, 352, 360, 258, 266, 290, 298, 322, 330, 354, 362, 260, 268, 292, 300, 324, 332, 356, 364, 262, 270, 294, 302, 326, 334, 358, 366, 272, 280, 304, 312, 336, 344, 368, 376, 274, 282, 306, 314, 338, 346, 370, 378, 276, 284, 308, 316, 340, 348, 372, 380, 278, 286, 310, 318, 342, 350, 374, 382, 321, 329, 353, 361, 257, 265, 289, 297, 323, 331, 355, 363, 259, 267, 291, 299, 325, 333, 357, 365, 261, 269, 293, 301, 327, 335, 359, 367, 263, 271, 295, 303, 337, 345, 369, 377, 273, 281, 305, 313, 339, 347, 371, 379, 275, 283, 307, 315, 341, 349, 373, 381, 277, 285, 309, 317, 343, 351, 375, 383, 279, 287, 311, 319, 448, 456, 480, 488, 384, 392, 416, 424, 450, 458, 482, 490, 386, 394, 418, 426, 452, 460, 484, 492, 388, 396, 420, 428, 454, 462, 486, 494, 390, 398, 422, 430, 464, 472, 496, 504, 400, 408, 432, 440, 466, 474, 498, 506, 402, 410, 434, 442, 468, 476, 500, 508, 404, 412, 436, 444, 470, 478, 502, 510, 406, 414, 438, 446, 385, 393, 417, 425, 449, 457, 481, 489, 387, 395, 419, 427, 451, 459, 483, 491, 389, 397, 421, 429, 453, 461, 485, 493, 391, 399, 423, 431, 455, 463, 487, 495, 401, 409, 433, 441, 465, 473, 497, 505, 403, 411, 435, 443, 467, 475, 499, 507, 405, 413, 437, 445, 469, 477, 501, 509, 407, 415, 439, 447, 471, 479, 503, 511);
const int kPalBlock16[32] = int[32](0, 2, 8, 10, 1, 3, 9, 11, 4, 6, 12, 14, 5, 7, 13, 15, 16, 18, 24, 26, 17, 19, 25, 27, 20, 22, 28, 30, 21, 23, 29, 31);
const int kPalColumn16[32] = int[32](0, 2, 8, 10, 16, 18, 24, 26, 1, 3, 9, 11, 17, 19, 25, 27, 4, 6, 12, 14, 20, 22, 28, 30, 5, 7, 13, 15, 21, 23, 29, 31);
const int kPalInvBlock16[32] = int[32](0, 8, 1, 9, 16, 24, 17, 25, 2, 10, 3, 11, 18, 26, 19, 27, 32, 40, 33, 41, 48, 56, 49, 57, 34, 42, 35, 43, 50, 58, 51, 59);
const int kPalInvColumn16[128] = int[128](0, 8, 1, 9, 16, 24, 17, 25, 2, 10, 3, 11, 18, 26, 19, 27, 4, 12, 5, 13, 20, 28, 21, 29, 6, 14, 7, 15, 22, 30, 23, 31, 32, 40, 33, 41, 48, 56, 49, 57, 34, 42, 35, 43, 50, 58, 51, 59, 36, 44, 37, 45, 52, 60, 53, 61, 38, 46, 39, 47, 54, 62, 55, 63, 64, 72, 65, 73, 80, 88, 81, 89, 66, 74, 67, 75, 82, 90, 83, 91, 68, 76, 69, 77, 84, 92, 85, 93, 70, 78, 71, 79, 86, 94, 87, 95, 96, 104, 97, 105, 112, 120, 113, 121, 98, 106, 99, 107, 114, 122, 115, 123, 100, 108, 101, 109, 116, 124, 117, 125, 102, 110, 103, 111, 118, 126, 119, 127);
// V80bb: cor da paleta. Sem PALGPU, textura 256x1 montada na CPU. Com PALGPU, le direto do alvo onde
// o jogo deixou a paleta (CSM1, CT32, 16x16 em cbp com largura 1): indice com os bits 3 e 4 trocados.
vec4 palColor(int idx) {
#if PALGPU
    int i = (idx & 0xE7) | ((idx & 0x08) << 1) | ((idx & 0x10) >> 1);
    ivec2 cxy = ivec2(i & 15, i >> 4);
    int cbp = uClutInfo.x;
    int page = (cbp >> 5) + (cxy.y >> 5) + (cxy.x >> 6);
    int blockId = (cbp & 31) + kPalBlock[((cxy.y >> 3) & 3) * 8 + ((cxy.x >> 3) & 7)];
    int addr = (((page + (blockId >> 5)) << 13) + (blockId & 31) * 256 + kPalColumn32[(cxy.y & 7) * 8 + (cxy.x & 7)] * 4) & 0x3FFFFF;
    int rel = (addr >> 13) - uClutInfo.y;
    int fbw = max(uClutInfo.z, 1);
    int ib = kPalInvBlock32[(addr >> 8) & 31], ic = kPalInvColumn32[(addr >> 2) & 63];
    ivec2 xy = ivec2((rel % fbw) * 64 + (ib & 7) * 8 + (ic & 7), (rel / fbw) * 32 + (ib >> 3) * 8 + (ic >> 3));
    return floor(texelFetch(uPal, ivec2((vec2(xy) + 0.5) * vec2(uTexelScale, uEscY.x)), 0) * 255.0 + 0.5);
#else
    return floor(texelFetch(uPal, ivec2(idx, 0), 0) * 255.0 + 0.5);
#endif
}

#if PALRT == 4
// V80ao: pixel CT32 (texel i do alvo destino, tbp/tbw em uPalInfo.xy) montado a partir de um alvo
// CT16 (fbp/fbw em uPalInfo.zw): as duas meias-palavras do endereco, cada uma num pixel do CT16.
int ct16Half(int addr) {
    addr &= 0x3FFFFF;
    int rel = (addr >> 13) - uPalInfo.z;
    int fbw = max(uPalInfo.w, 1);
    int ib = kPalInvBlock16[(addr >> 8) & 31], ic = kPalInvColumn16[(addr >> 1) & 127];
    ivec2 xy = ivec2((rel % fbw) * 64 + (ib & 7) * 16 + (ic & 15), (rel / fbw) * 64 + (ib >> 3) * 8 + (ic >> 4));
    ivec4 q = ivec4(floor(texelFetch(uTex, ivec2((vec2(xy) + 0.5) * vec2(uTexelScale, uEscY.x)), 0) * 255.0 + 0.5));
    return (q.r >> 3) | ((q.g >> 3) << 5) | ((q.b >> 3) << 10) | (q.a >= 128 ? 0x8000 : 0);
}
vec4 palTexel(ivec2 i) {
    int page = (uPalInfo.x >> 5) + (i.y >> 5) * max(uPalInfo.y, 1) + (i.x >> 6);
    int blockId = (uPalInfo.x & 31) + kPalBlock[((i.y >> 3) & 3) * 8 + ((i.x >> 3) & 7)];
    int addr = ((page + (blockId >> 5)) << 13) + (blockId & 31) * 256 + kPalColumn32[(i.y & 7) * 8 + (i.x & 7)] * 4;
    int lo = ct16Half(addr), hi = ct16Half(addr + 2);
    return vec4(float(lo & 255), float(lo >> 8), float(hi & 255), float(hi >> 8));
}
#else
vec4 palTexel(ivec2 i) {
    int addr;
#if PALRT == 3
    // V80an: CT16 lido de um alvo de 32 bits (meia palavra do pixel), cor 5551 + TEXA.
    int page = (uPalInfo.x >> 5) + (i.y >> 6) * max(uPalInfo.y, 1) + (i.x >> 6);
    int blockId = (uPalInfo.x & 31) + kPalBlock16[((i.y >> 3) & 7) * 4 + ((i.x >> 4) & 3)];
    addr = ((page + (blockId >> 5)) << 13) + (blockId & 31) * 256 + ((i.y >> 1) & 3) * 64 + kPalColumn16[(i.y & 1) * 16 + (i.x & 15)] * 2;
#elif PALRT == 5
    // V80co: T4 lido do alvo CT32 (endereco em nibbles, como o GS); o nibble sai do byte no fim.
    int page = (uPalInfo.x >> 5) + (i.y >> 7) * max(uPalInfo.y >> 1, 1) + (i.x >> 7);
    int blockId = (uPalInfo.x & 31) + kPalBlock4[((i.y >> 4) & 7) * 4 + ((i.x >> 5) & 3)];
    int nib = ((page + (blockId >> 5)) << 14) + (blockId & 31) * 512 + kPalColumn4[(i.y & 15) * 32 + (i.x & 31)];
    addr = nib >> 1;
#elif PALRT == 1
    int page = (uPalInfo.x >> 5) + (i.y >> 6) * max(uPalInfo.y >> 1, 1) + (i.x >> 7);
    int blockId = (uPalInfo.x & 31) + kPalBlock[((i.y >> 4) & 3) * 8 + ((i.x >> 4) & 7)];
    addr = ((page + (blockId >> 5)) << 13) + (blockId & 31) * 256 + kPalColumn8[(i.y & 15) * 16 + (i.x & 15)];
#else
    int page = (uPalInfo.x >> 5) + (i.y >> 5) * max(uPalInfo.y, 1) + (i.x >> 6);
    int blockId = (uPalInfo.x & 31) + kPalBlock[((i.y >> 3) & 3) * 8 + ((i.x >> 3) & 7)];
    addr = ((page + (blockId >> 5)) << 13) + (blockId & 31) * 256 + kPalColumn32[(i.y & 7) * 8 + (i.x & 7)] * 4 + 3;
#endif
    addr &= 0x3FFFFF;
    int rel = (addr >> 13) - uPalInfo.z;
    int fbw = max(uPalInfo.w, 1);
    int ib = kPalInvBlock32[(addr >> 8) & 31], ic = kPalInvColumn32[(addr >> 2) & 63];
    ivec2 xy = ivec2((rel % fbw) * 64 + (ib & 7) * 8 + (ic & 7), (rel / fbw) * 32 + (ib >> 3) * 8 + (ic >> 3));
    vec4 c = texelFetch(uTex, ivec2((vec2(xy) + 0.5) * vec2(uTexelScale, uEscY.x)), 0);
#if PALRT == 3
    ivec4 q = ivec4(floor(c * 255.0 + 0.5));
    int h = (addr & 2) != 0 ? (q.b | (q.a << 8)) : (q.r | (q.g << 8));
    float a = (h & 0x8000) != 0 ? uTexa.y : ((uTexa.z > 0.5 && (h & 0x7FFF) == 0) ? 0.0 : uTexa.x);
    return vec4(float((h & 31) << 3), float(((h >> 5) & 31) << 3), float(((h >> 10) & 31) << 3), a);
#else
    int b = addr & 3;
    float v = b == 0 ? c.r : b == 1 ? c.g : b == 2 ? c.b : c.a;
#if PALRT == 5
    int byteV = int(floor(v * 255.0 + 0.5));
    return palColor((nib & 1) != 0 ? (byteV >> 4) : (byteV & 15));
#else
    return palColor(int(floor(v * 255.0 + 0.5)));
#endif
#endif
}
#endif // PALRT == 4
#endif

#if REGION
vec4 regionTexel(ivec2 i) {
    i.x = wrapCoord(i.x, uTexSize.x, WRAPU, uRegion.x, uRegion.y);
    i.y = wrapCoord(i.y, uTexSize.y, WRAPV, uRegion.z, uRegion.w);
#if PALRT
    return palTexel(i);
#endif
    vec2 p = (vec2(i) + uTexOffset + 0.5) * vec2(uTexelScale, uEscY.x);
    return rtTexa(floor(texelFetch(uTex, ivec2(p), 0) * 255.0 + 0.5));
}
#endif

#if BLOOM
// PX21 V80jb (PX21_BRILHO_MODERNO=1): o brilho do jogo e uma cascata de reducoes e uma soma, como o bloom dos jogos
// de PC atuais; so o FILTRO de cada passo muda (mesmos alvos, tamanhos, cores e mistura -> mesma estetica):
// - reduzindo (cada pixel cobre mais de um texel): 13 amostras (Jimenez, "Next Generation Post Processing", 2014),
//   sem cintilacao nem blocos;
// - ampliando/somando: tenda 3x3 (1-2-1), sem os degraus do bilinear.
// Pesos somam 1: o brilho total e o mesmo do original.
vec4 amostraLinBloom(vec2 t) {
#if REGION && BLOOM_RAPIDO && !PALRT && RTTEXA == 0 && (WRAPU == 1 || WRAPU == 2) && (WRAPV == 1 || WRAPV == 2)
    // PX21 V80rs: recorte em retangulo (CLAMP 1/2): a bilinear das 4 buscas recortadas abaixo e IGUAL a bilinear do hardware com a
    // coordenada presa entre (borda + 0,5) e (fim + 0,5) -- 1 busca no lugar de 4 (o desenho do clarao na tela inteira caiu de 36/72
    // buscas por pixel para 9/18; Radeon 610M: ~3 ms por desenho). O desenho com BLOOM liga o amostrador linear (px21_desenho_2d.h).
    vec2 lo = vec2(WRAPU == 1 ? 0.0 : float(uRegion.x), WRAPV == 1 ? 0.0 : float(uRegion.z));
    vec2 hi = vec2(WRAPU == 1 ? float(uTexSize.x - 1) : float(uRegion.y), WRAPV == 1 ? float(uTexSize.y - 1) : float(uRegion.w));
    return texture(uTex, (clamp(t, lo + 0.5, hi + 0.5) + uTexOffset) / uTexDim) * 255.0;
#elif REGION
    vec2 f = t - 0.5;
    ivec2 i0 = ivec2(floor(f));
    vec2 w = f - vec2(i0);
    vec4 a = mix(regionTexel(i0), regionTexel(i0 + ivec2(1, 0)), w.x);
    vec4 b = mix(regionTexel(i0 + ivec2(0, 1)), regionTexel(i0 + ivec2(1, 1)), w.x);
    return mix(a, b, w.y);
#else
    return rtTexa(texture(uTex, (t + uTexOffset) / uTexDim) * 255.0);
#endif
}
vec4 tendaBloom(vec2 t, float d) { // V80je: tenda 3x3 (1-2-1) com passo d texels
    vec4 v = amostraLinBloom(t) * 4.0;
    v += (amostraLinBloom(t + vec2(-d, 0.0)) + amostraLinBloom(t + vec2(d, 0.0)) + amostraLinBloom(t + vec2(0.0, -d)) + amostraLinBloom(t + vec2(0.0, d))) * 2.0;
    v += amostraLinBloom(t + vec2(-d, -d)) + amostraLinBloom(t + vec2(d, -d)) + amostraLinBloom(t + vec2(-d, d)) + amostraLinBloom(t + vec2(d, d));
    return v * (1.0 / 16.0);
}
vec4 amostraBloom(vec2 t, float r) {
    vec4 v;
    if (r > 1.25) {
        float k = 0.5 * r; // meio passo da reducao, em texels do jogo
        vec4 e = amostraLinBloom(t);
        vec4 a = amostraLinBloom(t + k * vec2(-2.0, -2.0)), b = amostraLinBloom(t + k * vec2(0.0, -2.0)), c = amostraLinBloom(t + k * vec2(2.0, -2.0));
        vec4 d = amostraLinBloom(t + k * vec2(-2.0, 0.0)), f = amostraLinBloom(t + k * vec2(2.0, 0.0));
        vec4 g = amostraLinBloom(t + k * vec2(-2.0, 2.0)), h = amostraLinBloom(t + k * vec2(0.0, 2.0)), i = amostraLinBloom(t + k * vec2(2.0, 2.0));
        vec4 j = amostraLinBloom(t + k * vec2(-1.0, -1.0)), l = amostraLinBloom(t + k * vec2(1.0, -1.0));
        vec4 m = amostraLinBloom(t + k * vec2(-1.0, 1.0)), n = amostraLinBloom(t + k * vec2(1.0, 1.0));
        v = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + l + m + n) * 0.125;
    } else {
        v = tendaBloom(t, 1.0);
        // V80je: na SOMA de volta a tela (o alvo pequeno ampliado, r < 0,75) o halo fica mais largo: metade tenda de 1 texel,
        // metade tenda de BLOOM_RAIO texels (pesos somam 1 = mesma energia), vezes BLOOM_FORCA (1 = forca do jogo).
        if (BLOOM_SOMA == 1 || r < 0.75) v = mix(v, tendaBloom(t, BLOOM_RAIO), 0.5) * BLOOM_FORCA;
    }
    return clamp(floor(v + 0.5), 0.0, 255.0);
}
#endif

vec4 sampleTexture() {
    vec2 t = vTex.xy / vTex.z;
#if REGIAO_REAL && !BLOOM && !PALRT && REGION && (WRAPU == 1 || WRAPU == 2) && (WRAPV == 1 || WRAPV == 2)
    // PX21 V80xm: fonte maior que no PS2 (alvo na resolucao da tela ou textura HD): le na resolucao REAL. A busca manual la embaixo pega
    // so o centro de cada texel do jogo: a copia final da cena saia com 640x447 pontos, esticada ate o tamanho da tela.
    if (uTexelScale > 1.01 || uEscY.x > 1.01) {
        vec2 esc = vec2(uTexelScale, uEscY.x);
#if !F5
        // copia 1:1 da tela (1 pixel da fonte por pixel do alvo): ponto a ponto. O meio texel que o jogo soma no PS2 (0,5) viraria borrao.
        vec2 p = (t + uTexOffset) * esc, passo = vec2(dFdx(p.x), dFdy(p.y));
        if (all(lessThan(abs(passo - 1.0), vec2(0.002))) && all(lessThan(abs(p - gl_FragCoord.xy), esc * 0.55))) {
            vec2 ini = vec2(WRAPU == 1 ? 0.0 : float(uRegion.x), WRAPV == 1 ? 0.0 : float(uRegion.z));
            vec2 fim = vec2(WRAPU == 1 ? float(uTexSize.x - 1) : float(uRegion.y), WRAPV == 1 ? float(uTexSize.y - 1) : float(uRegion.w));
            ivec2 a = ivec2((ini + uTexOffset) * esc), b = min(ivec2((fim + 1.0 + uTexOffset) * esc), textureSize(uTex, 0)) - 1;
            return rtTexa(floor(texelFetch(uTex, clamp(ivec2(gl_FragCoord.xy), a, b), 0) * 255.0 + 0.5));
        }
#endif
        // recorte em retangulo: a busca do hardware (linear ou proxima, conforme o desenho) com a coordenada presa meio ponto real para dentro
        vec2 m = 0.5 / esc;
        vec2 lo = vec2(WRAPU == 1 ? 0.0 : float(uRegion.x), WRAPV == 1 ? 0.0 : float(uRegion.z)) + m;
        vec2 hi = vec2(WRAPU == 1 ? float(uTexSize.x) : float(uRegion.y) + 1.0, WRAPV == 1 ? float(uTexSize.y) : float(uRegion.w) + 1.0) - m;
        return rtTexa(floor(texture(uTex, (clamp(t, lo, hi) + uTexOffset) / uTexDim) * 255.0 + 0.5));
    }
#endif
#if BLOOM
    {   // texels do jogo por pixel do jogo (as derivadas sao por pixel da tela ampliada: x uTexelScale = escala dos alvos)
        vec2 dx = dFdx(t), dy = dFdy(t);
        float r = max(length(dx) * max(uTexelScale, 1.0), length(dy) * max(uEscY.x, 1.0));
        return amostraBloom(t, r);
    }
#endif
#if PX21_REPETE_HW
    // PX21 V80zzw (34_01, feixes de luz; pedido do usuario 26/12/2026): a textura cobre exatamente a area do jogo e a repeticao e a do proprio amostrador: uma
    // busca do hardware resolve tudo, inclusive a borda (contagem do driver: 230 -> 140 por ponto). O miolo ja era lido assim; o Gravador escolhe quando vale.
    return floor(textureLod(uTex, (t + uTexOffset) / uTexDim, 0.0) * 255.0 + 0.5);
#elif REGION
    // PX21 V80ah: com filtro linear (TEX1 MMAG/MMIN) a busca manual tambem filtra, como o GS:
    // 4 texels com o recorte/repeticao aplicado a cada um. Antes era sempre o texel mais proximo
    // e o desfoque em cascata do clarao (REGION_CLAMP) virava blocos.
    if (uLinear != 0) {
        vec2 f = t - 0.5;
        ivec2 i0 = ivec2(floor(f));
#if PX21_BUSCA_UNICA && !PALRT && RTTEXA == 0 && WRAPU < 2 && WRAPV < 2
        // PX21 V80zzr (34_01, feixes de luz da janela): textura que o jogo desenha na hora, repetida, caia aqui com 4 buscas por pixel em varias camadas
        // de tela. No miolo dela nao ha repeticao nem recorte a fazer: uma busca linear do hardware (com uLinear o amostrador ja e linear). So a borda
        // segue na busca manual.
        if (all(greaterThanEqual(i0, ivec2(0))) && all(lessThan(i0 + 1, uTexSize))) return floor(textureLod(uTex, (t + uTexOffset) / uTexDim, 0.0) * 255.0 + 0.5);
#endif
        vec2 w = f - vec2(i0);
        vec4 a = mix(regionTexel(i0), regionTexel(i0 + ivec2(1, 0)), w.x);
        vec4 b = mix(regionTexel(i0 + ivec2(0, 1)), regionTexel(i0 + ivec2(1, 1)), w.x);
        return floor(mix(a, b, w.y) + 0.5);
    }
    return regionTexel(ivec2(floor(t)));
#else
    return rtTexa(floor(texture(uTex, (t + uTexOffset) / uTexDim) * 255.0 + 0.5));
#endif
}

#if F5
in float vAtras; // V80bh: >0 = o triangulo toca um vertice atras da camera (o original nao o desenha)
#endif

// PX21 V80xw (pedido do usuario 19/12/2026): CEL SHADING. A luz vira tres tons chapados (sombra, meio, claro) com a borda fina e lisa (1,5
// pixel da tela em qualquer resolucao). Personagens e objetos iluminados: na luz de cada pixel. Cenario: na luz pintada nos vertices e, mais
// de leve, nos tons da textura. Nada de cor nova: so o brilho muda, e a forca mistura com o original.
float px21Degrau(float x, float b, float w) { return smoothstep(b - w, b + w, x); }
// V80xw (pesquisa 20/12: jogos usam 2 tons e a sombra com cor propria, nao cinza): luz cheia ou sombra a 55%; a sombra fica mais saturada
float px21Luz(float d, float w) { return 0.55 + 0.45 * px21Degrau(d, 0.30, w); }
float px21Tons(float v, float n, float w) { float x = v * n, i = floor(x); return (i + px21Degrau(x - i, 0.5, min(w * n, 0.5))) / n; }
void main() {
#if F5
    if (vAtras > 0.0) discard;
#endif
    vec4 c = floor(COR_VERTICE + 0.5); // V80eg
#if F5
    int celK = PX21_CEL_BITS; // V80xw
#if CONTORNO
    celK = 0; // V80yb: na casca uCel e a espessura
#endif
    float celP = float(celK & 127) / 100.0, celC = float((celK >> 7) & 127) / 100.0, celM = float((celK >> 21) & 3);
    // PX21 V80zzs (34_01, feixes de luz: na Radeon 610M o custo e a quantidade de contas por ponto, nao a textura): cada conta do cel shading so e feita
    // no desenho que a usa. Antes todos os modelos faziam todas, ate com o cel desligado. Mesmos valores, mesma imagem.
    float celL = max(c.r, max(c.g, c.b)) / 255.0, celLw = 0.25;
    if (celC > 0.0) celLw = clamp(fwidth(celL) * 1.5, 0.004, 0.25);
#if LUZPIXEL
    vec3 celD = vec3(0.0), celW = vec3(0.25); float celS = 0.0;
    if (vLit != 0 && celP > 0.0) { // V80zzs: so quem recebe luz por pixel
        vec3 celN = normalize(vNrm + vec3(0.0, 0.0, 1.0e-6)); celD = vec3(dot(celN, vLz0.xyz), dot(celN, vLz1.xyz), dot(celN, vLz2.xyz));
        celW = clamp(fwidth(celD) * 2.0, vec3(0.03), vec3(0.25)); // borda mais macia nas curvas: sem manchas (aviso do Guilty Gear)
        celS = celP * (1.0 - px21Degrau(max(celD.x, max(celD.y, celD.z)), 0.30, max(celW.x, max(celW.y, celW.z)))); // quanto do pixel esta na sombra
    }
#endif
#endif
#if F5 && TME
    // PX21 V80zzm (usuario 26/12/2026: "ainda ocorre muita queda de frame", 33_04): folhas e grades sao desenhadas duas vezes e a maior parte e
    // vazia. O alfa so depende da textura e do vertice: quem o teste recusa sai aqui, e quem tem alfa 0 na mistura normal ja tem a saida
    // conhecida (cor 0, fator 0), antes da luz e do cel shading. Mesma imagem. As derivadas sao tiradas antes de qualquer saida.
    vec4 t = sampleTexture();
    float celV = 0.0, celVw = 0.2; // V80xw: a textura do cenario em tons, com borda macia
    if (celC > 0.0 && celM > 1.5) { celV = max(t.r, max(t.g, t.b)) / 255.0; celVw = clamp(fwidth(celV), 0.02, 0.2); } // V80zzs: so nesse modo
#if ATE && PX21_SAIDA_CEDO
    if (((PX21_CEL_BITS >> 14) & 127) == 0) { // (o traco dos efeitos muda o alfa: esses seguem o caminho inteiro)
        float a0 = c.a;
#if TCC
#if TFX == 0
        a0 = min(floor(t.a * c.a / 128.0), 255.0);
#elif TFX == 2
        a0 = min(t.a + c.a, 255.0);
#else
        a0 = t.a;
#endif
#endif
        bool passa = true;
#if ATST == 0
        passa = false;
#elif ATST == 2
        passa = a0 < uAref;
#elif ATST == 3
        passa = a0 <= uAref;
#elif ATST == 4
        passa = a0 == uAref;
#elif ATST == 5
        passa = a0 >= uAref;
#elif ATST == 6
        passa = a0 > uAref;
#elif ATST == 7
        passa = a0 != uAref;
#endif
#if ATST_INVERT
        passa = !passa;
#endif
        if (!passa) discard;
#if FACTOR == 0 && MUL == 1 && !PABE
        if (a0 == 0.0) {
#if FBA
            oColor = vec4(0.0, 0.0, 0.0, 128.0 / 255.0);
#else
            oColor = vec4(0.0);
#endif
            oFactor = vec4(0.0);
            return;
        }
#endif
    }
#endif
#endif
#if F5 && LUZPIXEL
    if (vLit != 0) { // V80jc
        float ln = length(vNrm);
        vec3 n = ln > 1.0e-6 ? vNrm * (vNrmLen / ln) : vNrm; // direcao interpolada, tamanho da normal do jogo
        vec3 dl = vec3(max(0.0, dot(n, vLz0.xyz)), max(0.0, dot(n, vLz1.xyz)), max(0.0, dot(n, vLz2.xyz)));
        if (celP > 0.0) dl = mix(dl, vec3(px21Luz(celD.x, celW.x), px21Luz(celD.y, celW.y), px21Luz(celD.z, celW.z)) * vNrmLen, celP); // V80xw
        vec3 l = (vAmb.rgb + dl.x * vLc0.rgb + dl.y * vLc1.rgb + dl.z * vLc2.rgb) * 126.5;
        c.rgb = min(vec3(255.0), floor(max(l, vec3(0.0))) + vec3(vSoma));
    }
#endif
#if F5
#if LUZPIXEL
    bool celCen = celC > 0.0 && vLit == 0;
#else
    bool celCen = celC > 0.0;
#endif
    if (celCen && celL > 0.0) c.rgb *= mix(1.0, px21Tons(celL, 5.0, celLw) / celL, celC); // V80xw: a luz pintada do cenario em tons
#endif
#if TME
#if !F5
    vec4 t = sampleTexture();
#else
    if (celCen && celM > 1.5 && celV > 0.0) t.rgb = min(t.rgb * mix(1.0, px21Tons(celV, 6.0, celVw) / celV, 0.7 * celC), vec3(255.0)); // (desligado: a textura pintada fica como e)
#if LUZPIXEL
    if (vLit != 0 && celS > 0.0) { float tl = dot(t.rgb, vec3(0.299, 0.587, 0.114)); t.rgb = clamp(mix(vec3(tl), t.rgb, 1.0 + 0.45 * celS), vec3(0.0), vec3(255.0)); } // V80xw: sombra com cor propria
#endif
#endif
    { // V80xw: EFEITOS (raios, fogo, brilhos: o que mistura com a cena antes do HUD) em camadas chapadas: miolo, meio e borda definidos
        float celE = float((PX21_CEL_BITS >> 14) & 127) / 100.0;
        if (celE > 0.0) {
            float ev = max(t.r, max(t.g, t.b)) / 255.0, ew = clamp(fwidth(ev), 0.02, 0.2);
            if (ev > 0.0) t.rgb = min(t.rgb * mix(1.0, px21Tons(ev, 4.0, ew) / ev, celE), vec3(255.0));
            if (((PX21_CEL_BITS >> 23) & 1) != 0) { // V80xw: traco preto na borda do fogo/fumaca, no proprio desenho (so com mistura normal; somar luz nao escurece)
                float ea = clamp(t.a / 128.0, 0.0, 1.0), eaw = clamp(fwidth(ea), 0.02, 0.15);
                float tinta = smoothstep(0.10 - eaw, 0.10 + eaw, ea) * (1.0 - smoothstep(0.28 - eaw, 0.28 + eaw, ea)) * celE;
                t.rgb = mix(t.rgb, vec3(0.0), tinta); t.a = mix(t.a, 128.0, tinta);
            }
        }
    }
#if TFX == 0
    c.rgb = min(floor(t.rgb * c.rgb / 128.0), 255.0);
#if TCC
    c.a = min(floor(t.a * c.a / 128.0), 255.0);
#endif
#elif TFX == 1
    c.rgb = t.rgb;
#if TCC
    c.a = t.a;
#endif
#elif TFX == 2
    c.rgb = min(floor(t.rgb * c.rgb / 128.0) + c.a, 255.0);
#if TCC
    c.a = min(t.a + c.a, 255.0);
#endif
#else
    c.rgb = min(floor(t.rgb * c.rgb / 128.0) + c.a, 255.0);
#if TCC
    c.a = t.a;
#endif
#endif
#endif
#if ATE
    bool pass = true;
#if ATST == 0
    pass = false;
#elif ATST == 2
    pass = c.a < uAref;
#elif ATST == 3
    pass = c.a <= uAref;
#elif ATST == 4
    pass = c.a == uAref;
#elif ATST == 5
    pass = c.a >= uAref;
#elif ATST == 6
    pass = c.a > uAref;
#elif ATST == 7
    pass = c.a != uAref;
#endif
#if ATST_INVERT
    pass = !pass;
#endif
    if (!pass) discard;
#endif
#if FGE
    float f = floor(vFog + 0.5);
    c.rgb = floor(f * c.rgb / 256.0) + floor((255.0 - f) * uFogColor / 256.0);
#endif
#if FACTOR == 0
    float F = c.a / 128.0;
#elif FACTOR == 1
    float F = uFix / 128.0;
#else
    float F = 1.0;
#endif
#if PABE
    if (c.a < 128.0) F = 1.0; // (Cs-Cd)*1+Cd = Cs: sem mistura neste pixel
#endif
    vec3 rgb = c.rgb;
#if MUL == 1
    rgb = floor(rgb * F);
#elif MUL == 2
    rgb = rgb + floor(rgb * F);
#elif MUL == 3
    rgb = rgb - floor(rgb * F);
#elif MUL == 4
    rgb = vec3(0.0);
#endif
    rgb = clamp(rgb, 0.0, 255.0);
    float a = c.a;
#if FBA
    if (a < 128.0) a += 128.0;
#endif
    oColor = vec4(rgb / 255.0, a / 255.0);
    oFactor = vec4(0.0, 0.0, 0.0, clamp(F, 0.0, 1.0));
}
)";

// PX21 V80pu (etapa 9d): os #define de cada variante do shader do GS e as fontes completas, fora do dispositivo OpenGL, para o
// modulo Vulkan traduzir as MESMAS fontes (uma so fonte GLSL para as duas APIs).
std::string definesGsV80pu(uint64_t bits) {
    // V80je: ajuste do brilho moderno (PX21_BRILHO_RAIO, padrao 2 texels; PX21_BRILHO_FORCA, padrao 1 = forca do jogo)
    static const float brilhoRaio = [] { const float v = 2.0f; return v > 0.5f && v < 8.0f ? v : 2.0f; }();
    // V80rs: busca bilinear do hardware no brilho moderno com recorte em retangulo (PX21_BRILHO_RAPIDO=0 volta as 4 buscas, para comparar)
    static const int brilhoRapido = 1;
    static const float brilhoForca = [] { const float v = 1.0f; return v > 0.0f && v < 4.0f ? v : 1.0f; }();
    // V80xm: PX21_REGIAO_REAL=0 volta a leitura antiga (1 ponto por texel do PS2), so para comparar
    static const int regiaoReal = 1;
    char defines[768];
    std::snprintf(defines, sizeof(defines),
              "#version 430 core\n#define REGIAO_REAL %d\n#define BLOOM_RAPIDO %d\n#define BLOOM_RAIO (float(%d) / 1000.0)\n#define BLOOM_FORCA (float(%d) / 1000.0)\n#define LUZPIXEL %d\n#define BLOOM %d\n#define TME %d\n#define TFX %d\n#define TCC %d\n#define FGE %d\n#define ATE %d\n"
              "#define ATST %d\n#define ATST_INVERT %d\n#define FBA %d\n#define MUL %d\n#define FACTOR %d\n"
              "#define REGION %d\n#define WRAPU %d\n#define WRAPV %d\n#define RTTEXA %d\n#define PABE %d\n#define PALRT %d\n#define PALGPU %d\n#define F5 %d\n#define CONTORNO %d\n",
              regiaoReal, brilhoRapido, int(brilhoRaio * 1000.0f + 0.5f), int(brilhoForca * 1000.0f + 0.5f), // V80je (inteiros: sem virgula decimal de locale)
              int((bits & shader::LUZPIXEL) != 0), int((bits & shader::BLOOM) != 0), // V80jc, V80jb
              int((bits & shader::TME) != 0), int((bits >> shader::TFX_SHIFT) & 3u), int((bits & shader::TCC) != 0),
              int((bits & shader::FGE) != 0), int((bits & shader::ATE) != 0), int((bits >> shader::ATST_SHIFT) & 7u),
              int((bits & shader::ATST_INVERT) != 0), int((bits & shader::FBA) != 0), int((bits >> shader::MUL_SHIFT) & 7u),
              int((bits >> shader::FACTOR_SHIFT) & 3u), int((bits & shader::REGION) != 0),
              int((bits >> shader::WRAPU_SHIFT) & 3u), int((bits >> shader::WRAPV_SHIFT) & 3u),
              int((bits >> shader::RTTEXA_SHIFT) & 3u), int((bits & shader::PABE) != 0), int((bits >> shader::PALRT_SHIFT) & 7u), int((bits & shader::PALGPU) != 0), int((bits & shader::FAMILIA5) != 0), int((bits & (1ull << 60)) != 0)); // V80yb
    return defines;
}

// PX21 V81w: PLACAS SEM DISTANCIAS DE RECORTE (celulares): as mesmas 5 distancias viajam ate o pixel (sao lineares na posicao homogenea, igual ao recorte da
// placa) e ele recusa o que ficou de fora. vClip = (X-2048)*w, (Y-2048)*w, w; fora do recorte nativo = (0, 0, 1): sempre passa.
void trocarV81w(std::string &s, const std::string &de, const std::string &para, bool todas = false) {
    size_t p = s.find(de); if (p == std::string::npos) { return; }
    for (; p != std::string::npos; p = todas ? s.find(de, p + para.size()) : std::string::npos) s.replace(p, de.size(), para);
}
void recorteNoPixelV81w(std::string &vs, std::string &fs) {
    trocarV81w(vs, "    vClip = r.clip;\n", "    vClip = vec4(0.0, 0.0, 1.0, 1.0);\n");
    trocarV81w(vs, "        gl_ClipDistance[4] = 350.0 * w + ry;\n", "        gl_ClipDistance[4] = 350.0 * w + ry;\n        vClip = vec4(rx, ry, w, 1.0);\n");
    if (vs.find("gl_ClipDistance[0] = -1.0e30;") != std::string::npos) trocarV81w(vs, "gl_ClipDistance[0] = -1.0e30;", "gl_ClipDistance[0] = -1.0e30; vClip.z = -1.0e9;");
    trocarV81w(vs, "out gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[5]; };", "out gl_PerVertex { vec4 gl_Position; };\nfloat gl_ClipDistance[5];");
    trocarV81w(vs, "gl_ClipDistance", "px21Corte", true);
    trocarV81w(fs, "in float vWw;\n", "in float vWw;\nin vec4 vClip;\n");
    trocarV81w(fs, "void main() {\n", "void main() {\n#if F5\n    if (vClip.z < 0.1 || abs(vClip.x) > 350.0 * vClip.z || abs(vClip.y) > 350.0 * vClip.z) discard; // V81w\n#endif\n");
}

} // namespace

// fontes GLSL de uma variante do GS: bit 61 = F5 com geometry shader do recorte nativo, bit 62 = F5 em lote (SSBO)
void fontesGsV80pu(uint64_t bits, std::string &vs, std::string &fs, std::string &gs) {
    const std::string defines = definesGsV80pu(bits);
    // PX21 V80zzv (34_01, feixes de luz): bit 59 = desenho sem cel shading nenhum (o registro dele tem 0): as contas do cel nem entram no shader.
    fs = defines + ((bits & (1ull << 58)) ? "#define PX21_REPETE_HW 1\n" : "#define PX21_REPETE_HW 0\n") + ((bits & (1ull << 59)) ? "#define PX21_CEL_BITS 0\n" : "#define PX21_CEL_BITS floatBitsToInt(uCel)\n") + ((bits & shader::BLOOM_SOMA) ? "#define BLOOM_SOMA 1\n" : "#define BLOOM_SOMA 0\n") + ("#define PX21_SAIDA_CEDO 1\n" ) + ("#define PX21_BUSCA_UNICA 1\n" ) + kFragmentShader;
    gs.clear();
    if (bits & shader::FAMILIA5) {
        if (bits & (1ull << 61)) { vs = familia5VertexShaderGs((bits & (1ull << 62)) != 0); gs = kFamilia5GeometryShader; }
        else vs = familia5VertexShader((bits & (1ull << 62)) != 0, (bits & (1ull << 60)) != 0); // V80yb
        // PX21 V80zzs: com o corte no vertice (distancia -1e30: nao sobra nem um pixel) o descarte no pixel nao tem mais o que recusar, e so a presenca dele
        // obriga a placa a gravar a profundidade DEPOIS do shader em todo modelo. No recorte nativo (geometry shader) ele fica. PX21_SEM_DESCARTE=0 volta.
        if (!(bits & (1ull << 61))) { const std::string d = "    if (vAtras > 0.0) discard;\n"; const size_t k = fs.find(d); if (k != std::string::npos) fs.erase(k, d.size()); }
        if ((bits & (1ull << 57)) && !(bits & (1ull << 61))) recorteNoPixelV81w(vs, fs); // V81w: placa sem distancias de recorte
    } else vs = kVertexShader;
    // PX21 V81w: PLACA SEM MISTURA COM DUAS SAIDAS. Bit 56: o fator sai no alfa (o alfa do GS vai numa passada propria); bit 55: o fator nao e usado.
    if (bits & (3ull << 55)) {
        trocarV81w(fs, "layout(location = 0, index = 0) out vec4 oColor;\nlayout(location = 0, index = 1) out vec4 oFactor;\n", "layout(location = 0) out vec4 oColor;\nvec4 oFactor;\n");
        if (bits & (1ull << 56)) {
            trocarV81w(fs, "            oFactor = vec4(0.0);\n", "            oFactor = vec4(0.0); oColor.a = 0.0;\n");
            trocarV81w(fs, "    oFactor = vec4(0.0, 0.0, 0.0, clamp(F, 0.0, 1.0));\n", "    oFactor = vec4(0.0, 0.0, 0.0, clamp(F, 0.0, 1.0)); oColor.a = oFactor.a;\n");
        }
    }
}

void fontesMovimentoV80zj(std::string &vs, std::string &fs, bool semRecorte) {
    vs = movimentoVertexShader(); fs = kMovimentoPixel;
    if (semRecorte) { // V81w: vColor.w e o mesmo w do recorte
        trocarV81w(vs, "out gl_PerVertex { vec4 gl_Position; float gl_ClipDistance[1]; };", "out gl_PerVertex { vec4 gl_Position; };");
        trocarV81w(vs, "    gl_ClipDistance[0] = w - 0.1;\n", "");
        trocarV81w(fs, "void main() { ", "void main() { if (vColor.w < 0.1) discard; ");
    }
}

} // namespace px21gfx
