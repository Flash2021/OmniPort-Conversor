#pragma once
// PX21 V80bh — Reescrita para PC, etapa 3 (passo 4): vertex shader da FAMILIA 5 da VU1 (modelos e cenario).
// Fonte unica (GLSL 4.3); as outras APIs recebem a conversao na compilacao do projeto (PLANO.md, regra 8).
// Semantica conferida contra as amostras reais da VU1 (REESCRITA_PC/ETAPA3_FAMILIA5.md,
// vu1_gerador/referencia_f5.py) e, na placa, por verificacoes_v80/testar_familia5_egl.py.
//
// Entrada por vertice: os 3 quadwords que o jogo desempacota na memoria da VU1, sem conversao:
//   aQ0 = posicao (float, ou inteiro 12.4 quando uModo.x & 1)
// V80cx: uModo.x & 2 = reflexo (2f00/3108): uv = 0.5 + (normal inteira . uLuzDir.xyz, normal . uLuzCor.xyz) e cor = ambiente
//   aQ1 = u, v (inteiros; /4096), z = marcas (0x8000 inicio de tira / ADC, 0x4000 inverte o sentido)
//   aQ2 = normal inteira (+-127) quando uModo.y != 0 (formato A, iluminado), senao cor RGB do vertice
// Constantes (bloco no slot 0): as colunas de vf11..vf14 (transformacao completa ja pronta na
// continuacao), a direcao da luz no espaco do objeto (vf15.x, vf16.x, vf17.x), a cor da luz (vf19) e o
// ambiente (vf22).
// Saida em unidades do GS (como o pacote que a VU1 mandaria): X, Y em 12.4, Z inteiro, ST com Q e a cor.
// A conversao final para o alvo (XYOFFSET, tamanho da textura, escala de Z) fica com o GS nativo.

namespace px21render {

inline const char *familia5VertexComum() {
    return R"(
layout(location = 0) in ivec4 aQ0;
layout(location = 1) in ivec4 aQ1;
layout(location = 2) in ivec4 aQ2;
layout(std140, binding = 0) uniform Familia5 {
    vec4 uM[4];        // vf11..vf14 (colunas)
    vec4 uLuzDir;      // (vf15.x, vf16.x, vf17.x, fator do alfa)
    vec4 uLuzCor;      // vf19
    vec4 uAmbiente;    // vf22
    ivec4 uModo;       // x: posicao inteira (ITOF4); y: formato A (iluminado); z: alfa pelo material (V80bz); w: cor somada a luz, rgb em bytes (V80bz)
    vec4 uLuz1Dir;     // V80gp: 2a luz (direcao) e cor; 3a luz idem. Zero quando o laco so tem uma luz.
    vec4 uLuz1Cor;
    vec4 uLuz2Dir;
    vec4 uLuz2Cor;
};

struct VerticeGs {
    vec3 pos; // V80zzl: posicao na tela sem arredondar (pixels do jogo; z na escala do GS)
    ivec3 xyz;    // X, Y em 12.4; Z inteiro (FTOI0)
    vec3 st;      // s*q, t*q, q
    ivec3 cor;    // 0..255
    int alfa;     // V80bq: 128, ou a entrada (aQ2.w) x fator
    bool atras;   // w <= 0 (o triangulo que toca este vertice e descartado)
    int marcas;   // bits 0x8000 / 0x4000 do qword de UV
    vec4 clip;    // V80eg: posicao homogenea (recorte nativo na placa)
    vec2 uvb;     // V80eg: uv antes de x q (interpolado em perspectiva no recorte nativo)
};

// V80ti: os QW 0 e 2 do vertice como o shader os usa (no lote na pose fixa, uModo.x & 4, ja deformados pelos ossos: px21Skin,
// definida na variante "multi", px21_shaders_gs.cpp). gQ2 fica para o main (normal da luz por pixel).
ivec4 gQ2;
VerticeGs familia5() {
    VerticeGs r;
    ivec4 q0 = aQ0; gQ2 = aQ2;
#ifdef PX21_SKIN_PLACA
    if ((uModo.x & 4) != 0) px21Skin(q0, gQ2); // V80ti
#endif
    precise vec3 p = (uModo.x & 1) != 0 ? vec3(q0.xyz) / 16.0 : intBitsToFloat(q0.xyz);
    const bool reflexo = (uModo.x & 2) != 0; // V80cx
#ifdef CONTORNO
    // V80yb: casca do contorno: direcao da normal NA TELA (passo de 0,01 no objeto); a casca anda abs(uCel) pixels do PS2 so no
    // plano da tela (a profundidade nao muda: so o 1% para tras abaixo). Antes andava no objeto e, nas partes viradas para a
    // camera (a normal quase nao anda na tela), o passo ficava enorme para a frente e virava mancha preta (lobisomem, 21/12).
    vec2 dirTela = vec2(0.0);
    if (uModo.y != 0) {
        vec3 n = vec3(gQ2.xyz); const float ln = length(n);
        if (ln > 1.0) {
            n /= ln;
            const vec4 c0 = uM[0] * p.x + uM[1] * p.y + uM[2] * p.z + uM[3];
            const vec3 p1 = p + n * 0.01;
            const vec4 c1 = uM[0] * p1.x + uM[1] * p1.y + uM[2] * p1.z + uM[3];
            if (c0.w > 0.0 && c1.w > 0.0) { const vec2 dv = c1.xy / c1.w - c0.xy / c0.w; const float dd = length(dv); if (dd > 1e-6) dirTela = dv / dd; }
        }
    }
#endif
    precise vec4 clip = uM[0] * p.x + uM[1] * p.y + uM[2] * p.z + uM[3];
#ifdef CONTORNO
    clip.xy += dirTela * abs(uCel) * clip.w;  // V80yb: abs(uCel) pixels do PS2 na tela
    clip.z *= uCel > 0.0 ? 0.99 : 1.01; // V80yb: 1% para tras (o sinal de uCel diz se maior e mais perto: teste GEQUAL)
#endif
    precise float q = 1.0 / clip.w;
    precise float sx = clip.x * q, sy = clip.y * q, sz = clip.z * q;
    r.xyz = ivec3(int(sx * 16.0), int(sy * 16.0), int(sz)); // FTOI4 / FTOI0: trunca para zero
    r.pos = clamp(vec3(sx, sy, sz), vec3(-134217727.0), vec3(134217727.0)); // V80zzl
    precise vec2 uv = reflexo ? 0.5 + vec2(dot(vec3(gQ2.xyz), uLuzDir.xyz), dot(vec3(gQ2.xyz), uLuzCor.xyz)) : vec2(aQ1.xy) / 4096.0;
    r.st = vec3(uv * q, q);
    r.uvb = uv; // V80eg
    if (uModo.y != 0) {
        // V80gp: as 3 luzes dos lacos 07c8/11a8 da VU1: intensidade_k = max(0, normal . direcao_k); cor = (ambiente +
        // soma de intensidade_k x cor_k) x 126,5. Material ja vem multiplicado nas cores/ambiente (V80gn, na CPU, 1x por lote).
        // Custo: 2 produtos escalares a mais por vertice. Sem 2a/3a luz as cores sao zero (resultado igual ao de 1 luz).
        precise vec3 nrm = vec3(gQ2.xyz) / 127.0;
        precise float d = reflexo ? 0.0 : max(0.0, dot(nrm, uLuzDir.xyz));
        precise float d1 = reflexo ? 0.0 : max(0.0, dot(nrm, uLuz1Dir.xyz));
        precise float d2 = reflexo ? 0.0 : max(0.0, dot(nrm, uLuz2Dir.xyz));
        precise vec3 c = (uAmbiente.rgb + d * uLuzCor.rgb + d1 * uLuz1Cor.rgb + d2 * uLuz2Cor.rgb) * 126.5;
        ivec3 soma = ivec3(uModo.w & 0xFF, (uModo.w >> 8) & 0xFF, (uModo.w >> 16) & 0xFF); // V80bz: piscar do golpe
        r.cor = min(ivec3(255), ivec3(c) + soma);
    } else {
        r.cor = gQ2.xyz;
    }
    // V80bz; V80el: o alfa e o FTOI0 (entrada x fator) BRUTO e o GS usa so o byte de baixo (PACKED: A = palavra & 0xFF), sem
    // saturar. Ex.: entrada com os bits de um float (0x3F800000 = 1,0) -> alfa 0 (amostras 0040/17c0 que nao conferiam).
    precise float af = float(uModo.y != 0 ? 128 : gQ2.w) * uLuzDir.w;
    r.alfa = uModo.z != 0 ? (af >= 2147483648.0 ? 255 : af <= -2147483648.0 ? 0 : (int(af) & 255)) : 128;
    r.atras = clip.w <= 0.0;
    r.marcas = aQ1.z & 0xC000;
    r.clip = clip; // V80eg
    return r;
}
)";
}

} // namespace px21render
