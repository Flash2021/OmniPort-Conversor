// PX21 V80xi (etapa 12): BOTAO DO CONTROLE NA MOEDA DO CHEFE. Na luta com os chefes (fases 11_07, 14_01, 34_01, 44_01 e 54_01) gira uma
// moeda 3D: o rosto do Ben de um lado e, do outro, um anel laranja = o botao CIRCULO do PS2. O anel nao e uma imagem: e uma fita de
// triangulos do proprio modelo (raio de fora e de dentro), em dois tamanhos (a moeda pulsa). Com um controle que tem imagens proprias
// (gamepad/<marca>.pak), o anel vira um disco (os vertices de dentro vao para o centro) com a imagem do botao, que gira e pulsa junto com
// a moeda. Controle generico ou de PS2: o anel do jogo, sem mudanca. Portavel (C++17), vale em qualquer API.
// PX21_MOEDA_BOTAO=0 desliga.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "runtime/reescrita/px21_familia5.h"
#include "runtime/reescrita/px21_fase.h" // V80xx

namespace px21moeda {
// 1o vertice (x, y) dos 4 trechos do anel: dois por tamanho. As malhas sao identicas nas 5 fases.
struct Trecho { uint32_t vertices, x, y; float raio; };
inline constexpr Trecho kTrechos[4] = {{64u, 0xBDAB01E9u, 0x3E9F8D55u, 0.323f}, {32u, 0x3EA5479Du, 0x31F92BF5u, 0.323f},
                                          {64u, 0xBD78775Du, 0x3E67D276u, 0.235f}, {32u, 0x3E7024E8u, 0x31CDBE4Fu, 0.235f}};
inline float raioDoAnel(const px21render::Familia5Lote &l) { // 0 = nao e o anel
    if ((l.vertices != 64u && l.vertices != 32u) || l.posInteira || l.skin || !l.iluminado || l.crus.size() < size_t(l.vertices) * 48u) return 0.0f;
    uint32_t p[3]; std::memcpy(p, l.crus.data(), 12);
    for (const Trecho &t : kTrechos) if (t.vertices == l.vertices && t.x == p[0] && t.y == p[1] && (p[2] & 0xFFFFFFC0u) == 0x3D6EC400u) return t.raio;
    return 0.0f;
}
// PX21 V80xx: o parque (Chicago Lake Front) tem o MESMO anel da moeda, com a mesma textura (11_07/04040f0, 32x32), embaixo de uma
// barreira (no jogo do usuario nao aparece nada ali); com marca de imagens proprias virava o botao (circulo do PS5 no chao). A troca
// agora so vale nas fases dos chefes (ultimo NN_MM.pss lido, px21_fase.h). PX21_MOEDA_VER=1 mostra no log cada anel e a decisao.
inline bool faseDeChefe() {
    const int f = px21fase::atual().load(std::memory_order_relaxed);
    return f == 1107 || f == 1401 || f == 3401 || f == 4401 || f == 5401;
}
inline bool texturaDaMoeda(uint32_t tw, uint32_t th, uint32_t psm) {
     const bool sim = tw == 32u && th == 32u && faseDeChefe();
    return sim;
}
// anel -> disco com a imagem inteira; o lote e de um quadro so (remontado a cada quadro pelo EE)
inline void virarBotao(const px21render::Familia5Lote &l, float raio) {
    uint8_t *v = l.crus.escrever();
    for (uint32_t i = 0; i < l.vertices; ++i, v += 48) {
        float p[3]; std::memcpy(p, v, 12);
        if (std::hypot(p[0], p[1]) < raio * 0.85f) p[0] = p[1] = 0.0f;  // borda de dentro (0,69 a 0,76 do raio) -> centro
        p[2] += 0.006f;                                                  // um pouco a frente do corpo preto (mesma altura no modelo)
        const float k = 0.494f / raio;                                   // a imagem do botao encosta na borda do disco
        const int32_t uv[2] = {int32_t(std::lround((0.5f - p[0] * k) * 4096.0f)), int32_t(std::lround((0.5f - p[1] * k) * 4096.0f))};
        std::memcpy(v, p, 12); std::memcpy(v + 16, uv, 8); // V80xj: v + 24 = marcas do triangulo (sentido, pular): zeradas, metade do disco sumia
    }
    float *c = l.constantes;                                             // cores da imagem como sao (sem luz nem sombra por cima)
    for (int b : {20, 24, 36, 44}) for (int k = 0; k < 3; ++k) c[b + k] = 0.0f;
    const uint32_t soma = 0x808080u; std::memcpy(c + 31, &soma, 4);
}
} // namespace px21moeda
