// PX21 V80mn (item 6, saida do GS nativo, parte 6): TEXTURA DO EE DOS MODELOS NA PLACA, PELO RENDERIZADOR.
// A textura do lote de modelo que veio do EE (objeto de textura lido da RAM na hora da lista, V80gw) era posta na placa dentro do
// GS nativo (eeSource): HD do preset, chave e guarda do 2D direto, decodificacao e criacao da textura. Agora e daqui: o GS so confere
// se o TEX0 do desenho bate com a textura (bateTex) e chama esta funcao. E a fonte de ~92% dos lotes de modelo (teste 183241:
// 7,60 de 8,26 mi). Mesmas contas de antes (copiadas sem mudar); o pacote HD e o do renderizador (px21_texturas_hd.h).
// Portavel: so C++17 + px21gfx::Gravador.
#pragma once
#include <algorithm>
#include <cstdint>
#include "ps2_runtime_macros.h"                       // px21_2d_direto.h usa GPR_U32/SET_GPR_U32
#include "runtime/reescrita/px21_2d_direto.h"         // px21dois (textura do EE, decodificacao, guarda), px21texdireta, px21texchave
#include "runtime/reescrita/px21_texturas_hd.h"

namespace px21fonteee {

struct Pedido {                     // campos do TEX0/TEXA do desenho (ja do EE pela V80lv)
    uint32_t psm = 0, cpsm = 0, csm = 0, csa = 0, tw = 0, th = 0;   // tw/th em log2 (como no TEX0)
    uint32_t ta0 = 0, ta1 = 0; bool aem = false;
    bool paleta = false;            // formato com paleta (T8/T4/T8H/T4HL/T4HH)
};
struct Saida { px21gfx::TextureId id = 0; float dim[2] = {1, 1}; uint32_t width = 0; float texelScale = 1; bool hd = false; };
enum Resultado { Falhou = 0, Hd = 1, Guardada = 2, Nova = 3 };

inline Resultado fonte(px21gfx::Gravador &dev, const Pedido &q, const px21dois::Textura &t, uint8_t *rdram, Saida &out) {
    const uint64_t x = t.tex0;
    const uint32_t tw = 1u << std::min<uint32_t>(q.tw, 10u), th = 1u << std::min<uint32_t>(q.th, 10u);
    if (!px21hd::pacote().vazio())
        if (const px21hd::Textura *h = px21hd::pacote().achar(dev, t.fnvTex, t.palObj ? t.fnvPal : 0u, q.paleta ? int(q.csa) : -1)) {
            out.id = h->id; out.dim[0] = float(h->ow); out.dim[1] = float(h->oh); out.width = h->ow;
            out.texelScale = float(h->nw) / float(h->ow); out.hd = true;
            return Hd;
        }
    px21dois::Placa &P = px21dois::placa();
    P.guarda.definirPlaca(&dev);
    px21texdireta::Formato f;
    f.psm = q.psm; f.cpsm = q.cpsm; f.csm = q.csm; f.csa = q.csa;
    f.ta0 = q.ta0; f.ta1 = q.ta1; f.aem = q.aem;
    px21texchave::Chave k = px21texchave::montarChave(t.fnvTex, t.fnvPal, f, tw, th); // mesma chave do 2D direto
    k.pad = uint32_t((t.bitbltbuf >> 48) & 0x3Fu) | (uint32_t((t.bitbltbuf >> 56) & 0x3Fu) << 8) | (uint32_t((x >> 14) & 0x3Fu) << 16);
    k.cou |= (t.cldDesenho << 8) | (t.cldCarga << 12) | (t.csaCarga << 16);
    Resultado r = Guardada;
    px21gfx::TextureId id = P.guarda.procurar(k);
    if (!id) {
        px21dois::Lista L; L.rdram = rdram;
        std::vector<uint8_t> img, palb;
        std::vector<uint32_t> rgba;
        uint32_t w2 = 0, h2 = 0;
        GSTexaReg texa; texa.ta0 = uint8_t(q.ta0); texa.ta1 = uint8_t(q.ta1); texa.aem = q.aem;
        if (!rdram || !px21dois::bytesDaTextura(L, t, img, palb) || !px21dois::decodificar(img, palb, t, texa, rgba, w2, h2) || w2 != tw || h2 != th)
            return Falhou;
        id = dev.createTexture(w2, h2, px21gfx::Format::RGBA8);
        dev.writeTexture(id, 0, 0, w2, h2, std::move(rgba), 1u);
        P.guarda.adotar(k, id);
        r = Nova;
    }
    out.id = id; out.dim[0] = float(tw); out.dim[1] = float(th); out.width = tw;
    out.texelScale = 1.0f; out.hd = false;
    return r;
}

} // namespace px21fonteee
