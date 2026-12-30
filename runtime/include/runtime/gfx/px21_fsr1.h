// PX21 V80ro (etapa 9): FSR 1 (AMD FidelityFX Super Resolution 1.0, espacial) — opcao "Upscaling" do menu do jogo, vale na hora.
// Duas passadas de tela feitas UMA vez no Gravador de desenhos pela px21rhi (valem no Vulkan, OpenGL 4.3/3.3/ES, D3D11, D3D12 e Metal):
//   1) EASU: amplia a imagem interna (640x448 x escala) para o tamanho de saida na tela, seguindo as bordas (12 amostras);
//   2) RCAS: nitidez adaptativa (5 amostras) na imagem ja ampliada.
// Desligado = nada disso existe (sem imagens extras, sem passadas: custo zero). So entra quando a imagem e AMPLIADA (saida maior que a
// interna); igual ou menor, a apresentacao normal ja e o melhor.
// Contas portadas do ffx_fsr1.h (versao FP32), licenca MIT (Copyright (c) 2021 Advanced Micro Devices, Inc.) — ver a etapa 20 (licencas).
// Diferencas: texelFetch no lugar do textureGather (vale ate no OpenGL 3.3/ES e no D3D10) e reciprocos exatos com guarda contra 0 no
// lugar dos aproximados por bits (mesmo resultado visual; sem NaN em areas lisas).
// Formato das fontes: "nativo" do Gravador (#version 430 core; bloco no slot 0; texturas layout(binding = K)); paraRhiNativo traduz.
#pragma once

namespace px21fsr1 {

// vertice: um triangulo que cobre a tela; vTex = 0..1 sobre a imagem de saida (o y segue o contrato dos shaders, igual em toda API)
inline const char *kVertice =
    "#version 430 core\n"
    "out vec2 vTex;\n"
    "void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); vTex = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";

// EASU. Constantes: c0 = (escala x, escala y, origem x, origem y) da entrada em texels por pixel de saida;
//                   c1 = (minimo x, minimo y, maximo x, maximo y) da area da entrada (texels validos, para prender as amostras);
//                   c2 = (largura de saida, altura de saida, 0, 0).
inline const char *kEasu =
    "#version 430 core\n"
    "layout(std140, binding = 0) uniform Fsr1Easu { vec4 c0; vec4 c1; vec4 c2; };\n"
    "layout(binding = 0) uniform sampler2D uEntrada;\n"
    "in vec2 vTex;\n"
    "out vec4 oCor;\n"
    "vec3 amostra(vec2 b, float x, float y) { return texelFetch(uEntrada, ivec2(clamp(b + vec2(x, y), c1.xy, c1.zw)), 0).rgb; }\n"
    "float luma(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }\n"
    "float rcpSeg(float x) { return 1.0 / max(x, 1.0 / 65536.0); }\n"
    "void direcao(inout vec2 dir, inout float len, vec2 pp, float w, float lA, float lB, float lC, float lD, float lE) {\n"
    "    float dc = lD - lC, cb = lC - lB;\n"
    "    float lenX = rcpSeg(max(abs(dc), abs(cb)));\n"
    "    float dirX = lD - lB; dir.x += dirX * w;\n"
    "    lenX = clamp(abs(dirX) * lenX, 0.0, 1.0); lenX *= lenX; len += lenX * w;\n"
    "    float ec = lE - lC, ca = lC - lA;\n"
    "    float lenY = rcpSeg(max(abs(ec), abs(ca)));\n"
    "    float dirY = lE - lA; dir.y += dirY * w;\n"
    "    lenY = clamp(abs(dirY) * lenY, 0.0, 1.0); lenY *= lenY; len += lenY * w;\n"
    "}\n"
    "void tap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {\n"
    "    vec2 v = vec2(off.x * dir.x + off.y * dir.y, off.x * (-dir.y) + off.y * dir.x) * len;\n"
    "    float d2 = min(v.x * v.x + v.y * v.y, clp);\n"
    "    float wB = 0.4 * d2 - 1.0, wA = lob * d2 - 1.0;\n"
    "    wB *= wB; wA *= wA; wB = 1.5625 * wB - 0.5625;\n"
    "    float w = wB * wA; aC += c * w; aW += w;\n"
    "}\n"
    "void main() {\n"
    "    vec2 pp = floor(vTex * c2.xy) * c0.xy + c0.zw;\n" // centro do pixel de saida em texels da entrada (menos 0,5)
    "    vec2 fp = floor(pp); pp -= fp;\n"
    // PX21 V80zd: o resultado e sempre preso entre o menor e o maior dos 4 vizinhos do meio (ultima linha). Com os 4 iguais ele so pode
    // ser essa cor: responde ja, sem as outras 8 leituras nem o filtro. Mesma imagem.
    "    vec3 f = amostra(fp, 0.0, 0.0), g = amostra(fp, 1.0, 0.0), j = amostra(fp, 0.0, 1.0), k = amostra(fp, 1.0, 1.0);\n"
    "    vec3 mn4 = min(min(f, g), min(j, k)), mx4 = max(max(f, g), max(j, k));\n"
    "    if (mn4 == mx4) { oCor = vec4(f, 1.0); return; }\n"
    "    vec3 b = amostra(fp, 0.0, -1.0), c = amostra(fp, 1.0, -1.0);\n"
    "    vec3 e = amostra(fp, -1.0, 0.0), h = amostra(fp, 2.0, 0.0);\n"
    "    vec3 i = amostra(fp, -1.0, 1.0), l = amostra(fp, 2.0, 1.0);\n"
    "    vec3 n = amostra(fp, 0.0, 2.0), o = amostra(fp, 1.0, 2.0);\n"
    "    float bL = luma(b), cL = luma(c), eL = luma(e), fL = luma(f), gL = luma(g), hL = luma(h);\n"
    "    float iL = luma(i), jL = luma(j), kL = luma(k), lL = luma(l), nL = luma(n), oL = luma(o);\n"
    "    vec2 dir = vec2(0.0); float len = 0.0;\n"
    "    direcao(dir, len, pp, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);\n"
    "    direcao(dir, len, pp, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);\n"
    "    direcao(dir, len, pp, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);\n"
    "    direcao(dir, len, pp, pp.x * pp.y, gL, jL, kL, lL, oL);\n"
    "    vec2 dir2 = dir * dir; float dirR = dir2.x + dir2.y;\n"
    "    bool zro = dirR < 1.0 / 32768.0;\n"
    "    dirR = zro ? 1.0 : inversesqrt(dirR); dir.x = zro ? 1.0 : dir.x; dir *= dirR;\n"
    "    len = len * 0.5; len *= len;\n"
    "    float stretch = (dir.x * dir.x + dir.y * dir.y) * rcpSeg(max(abs(dir.x), abs(dir.y)));\n"
    "    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);\n"
    "    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;\n"
    "    float clp = 1.0 / lob;\n"
    "    vec3 aC = vec3(0.0); float aW = 0.0;\n"
    "    tap(aC, aW, vec2(0.0, -1.0) - pp, dir, len2, lob, clp, b);\n"
    "    tap(aC, aW, vec2(1.0, -1.0) - pp, dir, len2, lob, clp, c);\n"
    "    tap(aC, aW, vec2(-1.0, 1.0) - pp, dir, len2, lob, clp, i);\n"
    "    tap(aC, aW, vec2(0.0, 1.0) - pp, dir, len2, lob, clp, j);\n"
    "    tap(aC, aW, vec2(0.0, 0.0) - pp, dir, len2, lob, clp, f);\n"
    "    tap(aC, aW, vec2(-1.0, 0.0) - pp, dir, len2, lob, clp, e);\n"
    "    tap(aC, aW, vec2(1.0, 1.0) - pp, dir, len2, lob, clp, k);\n"
    "    tap(aC, aW, vec2(2.0, 1.0) - pp, dir, len2, lob, clp, l);\n"
    "    tap(aC, aW, vec2(2.0, 0.0) - pp, dir, len2, lob, clp, h);\n"
    "    tap(aC, aW, vec2(1.0, 0.0) - pp, dir, len2, lob, clp, g);\n"
    "    tap(aC, aW, vec2(1.0, 2.0) - pp, dir, len2, lob, clp, o);\n"
    "    tap(aC, aW, vec2(0.0, 2.0) - pp, dir, len2, lob, clp, n);\n"
    "    oCor = vec4(min(mx4, max(mn4, aC / aW)), 1.0);\n"
    "}\n";

// RCAS. Constantes: c0 = (nitidez linear = exp2(-paradas), 0, 0, 0); c1 = (largura - 1, altura - 1, largura, altura) da imagem.
inline const char *kRcas =
    "#version 430 core\n"
    "layout(std140, binding = 0) uniform Fsr1Rcas { vec4 c0; vec4 c1; };\n"
    "layout(binding = 0) uniform sampler2D uEntrada;\n"
    "in vec2 vTex;\n"
    "out vec4 oCor;\n"
    "vec3 amostra(ivec2 p) { return texelFetch(uEntrada, clamp(p, ivec2(0), ivec2(c1.xy)), 0).rgb; }\n"
    "void main() {\n"
    "    ivec2 p = ivec2(floor(vTex * c1.zw));\n"
    "    vec3 b = amostra(p + ivec2(0, -1)), d = amostra(p + ivec2(-1, 0)), e = amostra(p), f = amostra(p + ivec2(1, 0)), h = amostra(p + ivec2(0, 1));\n"
    "    vec3 mn4 = min(min(b, d), min(f, h)), mx4 = max(max(b, d), max(f, h));\n"
    "    vec3 hitMin = min(mn4, e) / max(4.0 * mx4, vec3(1.0 / 65536.0));\n"
    "    vec3 hitMax = (1.0 - max(mx4, e)) / min(4.0 * mn4 - 4.0, vec3(-1.0 / 65536.0));\n"
    "    vec3 lobeC = max(-hitMin, hitMax);\n"
    "    float lobe = max(-(0.25 - 1.0 / 16.0), min(max(lobeC.r, max(lobeC.g, lobeC.b)), 0.0)) * c0.x;\n"
    "    oCor = vec4((lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0), 1.0);\n"
    "}\n";

constexpr float kNitidezParadas = 0.2f; // padrao da AMD (0 = mais nitido; cada parada a mais divide a nitidez por 2)

} // namespace px21fsr1
