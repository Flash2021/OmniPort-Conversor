// PX21 V80im (etapa 5f, item 7, parte E): BRILHO DO POWER-UP (familia 4, rotina 0x0370 da VU1) feito no PC, sem VU1 e
// sem a memoria do GS.
//
// O trabalho 0x0370 so repassa pacotes que o EE montou na memoria da VU1 (XGKICK do TOP, do outro buffer e das faixas que
// a sub-rotina 0x0090 gera). `trabalho0370` faz a mesma sequencia no PC: o pacote sai IGUAL byte a byte ao da VU1 (3/3
// amostras, 221.024 bytes; verificacoes_v80/V80il_brilho_e/relay.py). Esse pacote tem 75 passos que releem a tela de 32
// bits como 16 e 8 bits (truque do PS2). O que eles calculam, conferido no simulador fiel do GS (CLAMP REGION_REPEAT,
// MODULATE/DECAL, T8H, PACKED misto, bilinear de 1/16) sobre a VRAM real capturada (V80il): 71.680/71.680 pixels exatos
// na mascara e no resultado, com os dois conjuntos de parametros vistos:
//   r      = reducao da cena a meia resolucao pela media bilinear do GS (texels 2x-1..2x, 2y-1..2y; pesos 8/16, X depois Y)
//   i      = min(255, (r.R*a >> 7) + (r.B*b >> 7)); i = min(255, i + (pal[r.A].B * c >> 7))
//   mascara (alvo do passo 4)  = pal[i]                       (pal = paleta do jogo, CT32 16x16, ordem CSM1)
//   resultado (alvo do passo 74) = ((r.RGB * mascara.A) >> 7), alfa = mascara.A
// a/b = A/B do RGBAQ do passo 2; c = B do RGBAQ do passo 3 (parametros de intensidade que o EE muda por quadro).
// O verde nao entra NESTA variante (so R e B). Outra variante (hash diferente) nao e trocada: vai o pacote exato.
//
// V80uo: sobrou so o shader, usado pelo bloom de PC (px21_bloom_pc.h); os pacotes e a marca da familia 4 sairam.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace px21brilhof4 {

struct Alvo { uint32_t fbp = 0, fbw = 0, psm = 0; };
struct Parametros {
    bool ok = false;
    uint32_t a = 0, b = 0, c = 0;     // A/B do RGBAQ do passo 2; B do RGBAQ do passo 3
    Alvo cena, mascara, resultado;    // TEX0 do passo 0; FRAME do passo 4; FRAME do passo 74
    uint32_t cbp = 0;                 // paleta (TEX0 do passo 4)
    uint32_t largura = 0, altura = 0; // area da mascara/resultado (meia resolucao): sprites do passo 74
};
struct Estatisticas {  };
inline Estatisticas &stats() { static Estatisticas s; return s; }

// ---- shader (GLSL 4.3; as outras APIs recebem a conversao como os outros shaders nativos). Duas passadas: modo 0 grava a
// mascara, modo 1 o resultado. Um pixel de saida = 1 pixel 1x (com escala S, o bloco SxS inteiro recebe o mesmo valor).
inline const char *shaderVertice() {
    return R"(#version 430 core
layout(std140, binding = 0) uniform Brilho { uvec4 uPal[64]; ivec4 uRet; ivec4 uParam; ivec4 uAbc; vec4 uTam; vec4 uEsc; }; // V80xj: uEsc = pixels da placa por pixel do jogo: alvo (xy) e cena (zw)
void main() {
    vec2 p = vec2((gl_VertexID & 1) != 0 ? uRet.z : uRet.x, (gl_VertexID & 2) != 0 ? uRet.w : uRet.y) ;
    gl_Position = vec4(p / uTam.xy * 2.0 - 1.0, 0.0, 1.0);
}
)";
}
inline const char *shaderFragmento() {
    return R"(#version 430 core
layout(std140, binding = 0) uniform Brilho { uvec4 uPal[64]; ivec4 uRet; ivec4 uParam; ivec4 uAbc; vec4 uTam; vec4 uEsc; }; // V80xj: uEsc = pixels da placa por pixel do jogo: alvo (xy) e cena (zw)
layout(binding = 0) uniform sampler2D uCena;
out vec4 oCor;
ivec4 px(ivec2 p) { // pixel 1x da cena (centro do bloco SxS)
    p = clamp(p, ivec2(0), uParam.zw - 1);
    return ivec4(round(texelFetch(uCena, ivec2((vec2(p) + 0.5) * uEsc.zw), 0) * 255.0));
}
void main() {
    ivec2 q = ivec2(floor(gl_FragCoord.xy / uEsc.xy));
    ivec4 r;
    if (uAbc.w != 0 && uEsc.x > 1.01) {
        // V80ix: mascara NITIDA (PX21_BRILHO_NITIDO=1): a mesma conta em cada pixel da tela ampliada. O ponto do pixel em
        // coordenadas da meia resolucao (xr) cai na cena em 2*xr; o filtro linear da placa faz a media (em 1x e igual ao PS2)
        vec2 xr = gl_FragCoord.xy / uEsc.xy - 0.5;
        r = ivec4(round(texture(uCena, (2.0 * xr) / vec2(uParam.zw)) * 255.0));
    } else {
        ivec4 a = px(2 * q + ivec2(-1, -1)), b = px(2 * q + ivec2(0, -1)), c = px(2 * q + ivec2(-1, 0)), d = px(2 * q);
        if (uTam.z != 0.0) { // PX21_BRILHO_PS2=1: a conta exata do PS2 (V80im)
            ivec4 t = a + (((b - a) * 8) >> 4), u = c + (((d - c) * 8) >> 4);
            r = t + (((u - t) * 8) >> 4); // bilinear do GS (pesos de 1/16, X depois Y)
        } else r = (a + b + c + d + 2) >> 2; // V80np: media dos 4 pixels, arredondada (o filtro linear da placa)
    }
    // V80np: o 3o termo do indice e o VERDE da cena (como o brilho original visto no jogo e no PCSX2: a releitura 32->16 bits
    // converte a cor); a conta exata do PS2 (V80im) usava o azul da paleta no alfa da cena e deixava o brilho fraco
    // (despejos V80no: alfa medio da mascara 15,6 contra 25,8; com o verde 25,5).
    uint ea = uPal[r.a >> 2][r.a & 3];
    int i = min(255, ((r.r * uAbc.x) >> 7) + ((r.b * uAbc.y) >> 7));
    i = min(255, i + (((uTam.z != 0.0 ? int((ea >> 16) & 255u) : r.g) * uAbc.z) >> 7));
    uint e = uPal[i >> 2][i & 3];
    ivec4 m = ivec4(int(e & 255u), int((e >> 8) & 255u), int((e >> 16) & 255u), int(e >> 24));
    if (uParam.y == 0) oCor = vec4(m) / 255.0;
    else if (uTam.z != 0.0) oCor = vec4(vec3((r.rgb * m.a) >> 7), float(m.a)) / 255.0;
    else oCor = vec4(vec3((r.rgb * m.a + 64) >> 7), float(m.a)) / 255.0; // V80np: arredondado (como a placa)
}
)";
}

// Desenho pela placa (definido em ps2_memory.cpp). Falso = recusado.
bool desenharNaPlacaPal(const Parametros &P, const uint32_t pal[256]); // PX21 V80pb: paleta dada (bloom de PC)

} // namespace px21brilhof4
