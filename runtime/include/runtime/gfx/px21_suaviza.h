// PX21 V80xl: ANTIALIASING leve da cena 3D (opcao "Anti-Aliasing" do menu, vale na hora). Uma passada de tela cheia, feita no comeco da lista
// do HUD (sub_001059A0): a cena ja esta pronta e letras, icones e mapa ainda nao foram desenhados, entao eles continuam nitidos.
// Conta no estilo FXAA (contraste de brilho, direcao da borda, busca das pontas, deslocamento de ate meio ponto), escrita para este port.
// So pontos com contraste de borda mudam; o resto sai identico (o miolo das texturas nao perde detalhe). So texelFetch: igual em toda API.
// Uniforme: c0 = limite relativo, limite minimo, forca da borda fina, 0; c1 = ultimo ponto x/y, largura, altura.
#pragma once

namespace px21suaviza {

inline const char *kPixel =
    "#version 430 core\n"
    "layout(std140, binding = 0) uniform Suaviza { vec4 c0; vec4 c1; };\n"
    "layout(binding = 0) uniform sampler2D uEntrada;\n"
    "in vec2 vTex;\n"
    "out vec4 oCor;\n"
    "vec4 cor(ivec2 p) { return texelFetch(uEntrada, clamp(p, ivec2(0), ivec2(c1.xy)), 0); }\n"
    "float luz(ivec2 p) { return dot(cor(p).rgb, vec3(0.299, 0.587, 0.114)); }\n"
    "void main() {\n"
    "    ivec2 p = ivec2(floor(vTex * c1.zw));\n"
    "    vec4 m = cor(p); float lM = dot(m.rgb, vec3(0.299, 0.587, 0.114));\n"
    "    float lN = luz(p + ivec2(0, -1)), lS = luz(p + ivec2(0, 1)), lW = luz(p + ivec2(-1, 0)), lE = luz(p + ivec2(1, 0));\n"
    "    float mx = max(lM, max(max(lN, lS), max(lW, lE))), mn = min(lM, min(min(lN, lS), min(lW, lE))), faixa = mx - mn;\n"
    "    if (faixa < max(c0.y, mx * c0.x)) { oCor = m; return; }\n"
    "    float nw = luz(p + ivec2(-1, -1)), ne = luz(p + ivec2(1, -1)), sw = luz(p + ivec2(-1, 1)), se = luz(p + ivec2(1, 1));\n"
    "    float h = abs(nw + sw - 2.0 * lW) + 2.0 * abs(lN + lS - 2.0 * lM) + abs(ne + se - 2.0 * lE);\n"
    "    float v = abs(nw + ne - 2.0 * lN) + 2.0 * abs(lW + lE - 2.0 * lM) + abs(sw + se - 2.0 * lS);\n"
    "    bool horizontal = h >= v;\n"                                    // borda deitada: mistura com cima/baixo
    "    float l1 = horizontal ? lN : lW, l2 = horizontal ? lS : lE, g1 = abs(l1 - lM), g2 = abs(l2 - lM);\n"
    "    ivec2 lado = horizontal ? ivec2(0, 1) : ivec2(1, 0); if (g1 >= g2) lado = -lado;\n"
    "    ivec2 anda = horizontal ? ivec2(1, 0) : ivec2(0, 1);\n"
    "    float media = 0.5 * (lM + (g1 >= g2 ? l1 : l2)), corte = 0.25 * max(g1, g2);\n"
    "    float dA = 0.0, dB = 0.0, fA = 0.0, fB = 0.0; bool paraA = false, paraB = false;\n"
    "    for (int i = 1; i <= 8; ++i) {\n"                               // pontas da borda: ate 8 pontos para cada lado
    "        if (!paraA) { ivec2 q = p - anda * i; fA = 0.5 * (luz(q) + luz(q + lado)) - media; dA = float(i); paraA = abs(fA) >= corte; }\n"
    "        if (!paraB) { ivec2 q = p + anda * i; fB = 0.5 * (luz(q) + luz(q + lado)) - media; dB = float(i); paraB = abs(fB) >= corte; }\n"
    "        if (paraA && paraB) break;\n"
    "    }\n"
    "    bool pertoA = dA < dB; float fim = pertoA ? fA : fB;\n"
    "    float desl = ((fim < 0.0) != (lM - media < 0.0)) && (paraA || paraB) ? 0.5 - min(dA, dB) / (dA + dB) : 0.0;\n"
    "    float viz = (2.0 * (lN + lS + lW + lE) + nw + ne + sw + se) / 12.0, s = clamp(abs(viz - lM) / faixa, 0.0, 1.0);\n"
    "    s = s * s * (3.0 - 2.0 * s); desl = max(desl, s * s * c0.z);\n" // risco de 1 ponto: suaviza pouco, para nao sumir o contorno
    "    oCor = vec4(mix(m.rgb, cor(p + lado).rgb, desl), m.a);\n"       // o alfa do alvo fica igual (o jogo o le depois)
    "}\n";

constexpr float kLimite = 0.125f, kMinimo = 0.05f, kFina = 0.35f;

} // namespace px21suaviza
