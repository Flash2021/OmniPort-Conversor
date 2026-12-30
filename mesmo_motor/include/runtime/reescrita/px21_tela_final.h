// PX21 V80ub (etapa 19, parte 5): FIM DO QUADRO SEM LISTA. A 14D078 montava a cada quadro uma lista fixa em ctx+0x17D0 e a 14EB10 a
// enviava na troca de quadro: copia do alvo 80 para a tela (20 tiras de 32 pixels = um retangulo), com a mistura que deixa rastro do
// quadro anterior; limpeza do alvo 80 com a cor de fundo; e quatro registros para o quadro seguinte. Agora a 14D078 so calcula os
// valores e a 14EB10 pede os dois retangulos direto. Valores conferidos executando a funcao original (roteiros/conferir_14d078.py).
// Modo 2 (PX21_FLUXO_NATIVO=2): a original monta a lista e cada registro e cada vertice e comparado. Portavel (so C++17).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include <algorithm>
#include <mutex>
#include "runtime/reescrita/px21_onda_direta.h"
#include "runtime/reescrita/px21_cg_hd.h" // PX21 V80wn
#include "runtime/reescrita/px21_menu.h" // PX21 V80wp

#include "runtime/reescrita/px21_hash_rapido.h" // V80yl
namespace px21telafinal {
using px21fluxo::Item; using px21fluxo::r32; using px21fluxo::r64; using px21fluxo::rf; using px21partes::kRam;
struct Valores { uint64_t alpha = 0, cor = 0, fundo = 0, regs[4] = {}; uint32_t y1 = 0; bool nativa = false; bool video = false; };
struct Estado { Valores v; std::atomic<uint64_t> quadros{0}, originais{0}, iguais{0}, diferentes{0}; };
inline Estado &estado() { static Estado e; return e; } // so a thread do jogo
constexpr uint64_t kQ1 = 0x3F80000000000000ull;
struct Reg { uint8_t r; uint64_t v; };
inline std::vector<Reg> copia(const Valores &v) {
    return {{0x4C, 0x0A0A0000u}, {0x45, 1u}, {0x44, 0x6071243571603524ull}, {0x40, 0x01FF0000027F0000ull}, {0x47, 0x30002u}, {0x06, 0x16A8028A00ull},
            {0x14, 0x60u}, {0x08, 0x6FC009FC00Aull}, {0x18, 0u}, {0x4E, 0x1010000DCull}, {0x42, v.alpha}, {0x00, 0x156u}, {0x01, v.cor}};
}
inline std::vector<Reg> limpeza(const Valores &v) { return {{0x45, 0u}, {0x4C, 0xA0050u}, {0x47, 0x30000u}, {0x4E, 0x10000DCu}, {0x00, 0x106u}, {0x01, v.fundo}}; }
// video tocando (118A20): o quadro dele e desenhado no alvo 80 depois da limpeza
inline bool comVideo(const uint8_t *m) { return r32(m, px21end::E_21E058) == 1u && r32(m, px21end::E_21E048) != 0u && r32(m, px21end::E_21E068) - 1u < 2u; }
inline bool ligada() { return px21fluxo::ligada(px21fluxo::kQuadro); }

// 14D078: a0 = contexto, a1 = cor (4 float). true = resolvida.
inline bool montar(uint8_t *m, uint32_t c, uint32_t a1) {
    Estado &E = estado(); Valores &v = E.v; v.nativa = false;
    if (!ligada()) return false;
    const float mistura = rf(m, c + 0x384u);
    v.alpha = (uint64_t(uint32_t(0x80 - int32_t(PX21_EE_CVT_W_S(FPU_MUL_S(mistura, 96.0f))))) << 32) | 0x64u;
    const auto canal = [&](uint32_t k, float f) { const int64_t i = PX21_EE_CVT_W_S(FPU_MUL_S(rf(m, a1 + 4u * k), f)); return uint64_t(i < 0x100 ? i : 0xFF); };
    v.cor = canal(0, 128.0f) | (canal(1, 128.0f) << 8) | (canal(2, 128.0f) << 16) | (canal(3, 255.0f) << 24) | kQ1;
    v.y1 = r32(m, c + 0x390u) == 2u ? 0x1C00u : 0x2000u;
    v.fundo = (r32(m, c + 0x2680u) & 0xFFFFFFu) | kQ1;
    v.regs[0] = r64(m, c + 0x4B8u); v.regs[1] = r64(m, c + 0x3C0u); v.regs[2] = 0u; v.regs[3] = r64(m, c + 0x440u);
    static const bool fixo = [m] { // a limpeza usa um bloco fixo do executavel: 20 tiras que cobrem 640 x 448 com profundidade 0
        bool b = r64(m, px21end::E_101600) == 0x2400000000008014ull && r64(m, px21end::E_101608) == 0x55u;
        for (uint64_t k = 0; k < 20u; ++k) b = b && r64(m, px21end::E_101610 + 16u * uint32_t(k)) == k * 0x200u && r64(m, px21end::E_101618 + 16u * uint32_t(k)) == (0x1C000000u | (k + 1u) * 0x200u);
        return b; }();
    v.video = comVideo(m);
    if (!fixo || (v.video && px21fluxo::modo() != 1)) {
        E . originais . fetch_add ( 1 , std :: memory_order_relaxed ); 
        return false;
    }
    if (px21fluxo::modo() != 1) { v.nativa = true; return false; } // modo 2: compara no envio
    v.nativa = true;
    const uint32_t f384 = r32(m, c + 0x384u), f5d0 = r32(m, c + 0x5D0u); std::memcpy(m + ((c + 0x17C0u) & kRam), &f384, 4); std::memcpy(m + ((c + 0x17C4u) & kRam), &f5d0, 4);
    const uint32_t fim[4] = {0x70000000u, 0u, 0u, 0u}; std::memcpy(m + ((c + 0x17D0u) & kRam), fim, 16); // a lista fica vazia
    return true;
}
inline void conferir(const uint8_t *m, uint32_t c, const Valores &v) {
    Estado &E = estado(); uint32_t a = c + 0x17F0u, ruim = 0;
    const auto ver = [&](uint64_t lo, uint64_t hi, uint64_t mask = ~0ull) { if ((r64(m, a) != lo || ((r64(m, a + 8u) ^ hi) & mask)) && !ruim) ruim = a; a += 16u; };
    for (const Reg &r : copia(v)) ver(r.v, r.r);
    a += 16u;
    for (uint64_t k = 0; k < 20u; ++k) { ver(0x80000u | (k * 0x200u), k * 0x200u); ver(0x1C080000u | ((k + 1u) * 0x200u), (uint64_t(v.y1) << 16) | ((k + 1u) * 0x200u)); }
    a += 16u;
    for (const Reg &r : limpeza(v)) ver(r.v, r.r);
    if (r32(m, a + 4u) != px21end::E_101600 && !ruim) ruim = a;
    a += 48u; static const uint8_t rg[4] = {0x4C, 0x4E, 0x08, 0x47};
    for (int k = 0; k < 4; ++k) ver(v.regs[k], rg[k]);
    (ruim ? E.diferentes : E.iguais).fetch_add(1, std::memory_order_relaxed);
    
}
// PX21 V80uc: quadro do video (era a 117B80: enviava a imagem CT32 em 3 partes para a VRAM e desenhava um retangulo). Aqui a imagem vai da
// RAM do jogo para a textura do PC, com a mesma posicao (no centro de 640 x 448) e o mesmo recorte (colunas 2 a 637).
inline void video(uint8_t *m, PS2Runtime *rt, std::vector<Item> &itens) {
    // PX21 V80wn: CG com versao HD: o quadro da vez vai direto para o alvo da tela (fbp 80), no tamanho dele; nem a copia 1024 x 1024 e feita
    if (px21cghd::ativo()) if (const auto q = px21cghd::pegar()) {
        Item i; i.marca = true;
        i.v = px21quadro::registrar([q](px21quadro::Destino &d) {
            px21quadro::Destino::TexturaHd lat; const bool temLat = px21menu::imagemLarga() && d.fundoLargo(px21cghd::kChaveLaterais, lat); // V80xx
            d.desenhar(px21quadro::Alvo{80u, 10u, 0u}, 0, 0, 639, 447, [&](px21gfx::Gravador &g, const px21gfx::Pass &p) {
                const auto R = g.real(p.width, p.height); const uint32_t W = px21gfx::Gravador::pixel(640.0f, R.ex), H = px21gfx::Gravador::pixel(448.0f, R.ey); // V80xj
                // V80wp: CG e 4:3: em tela larga fica no centro, com a proporcao certa (antes esticava)
                const uint32_t lw = px21menu::imagemLarga() ? uint32_t(float(W) * px21menu::fatorHud() + 0.5f) : W;
                if (temLat) px21cghd::desenharLaterais(g, p.color, R.w, R.h, (W - lw) / 2u, lw, H, lat.id, lat.larguraOriginal, lat.alturaOriginal); // V80xx: linhas do Ultra T
                px21cghd::desenhar(g, p.color, R.w, R.h, (W - lw) / 2u, 0u, lw, H, *q, uint32_t(2.0f * float(lw) / 640.0f + 0.5f)); // mesmo recorte do jogo (colunas 2 a 637)
            }, false);
        });
        itens.push_back(std::move(i));
        return;
    }
    const uint32_t tam = r32(m, px21end::E_21E048), w = r32(m, tam), h = std::min(r32(m, tam + 4u), 448u);
    const uint32_t dados = r32(m, r32(m, px21end::E_21E078) == 1u ? px21end::E_21E07C : px21end::E_21E04C) & kRam & ~15u;
    if (!w || !h || w > 640u || uint64_t(dados) + uint64_t(w) * h * 4u > kRam) {
        
        return;
    }
    constexpr uint64_t kTex0 = 0x20000002A8029B80ull; constexpr uint32_t kL = 1024u, kA = 1024u; // largura e altura que o TEX0 diz
    const uint32_t x0 = (640u - w) / 2u, y0 = (448u - h) / 2u;
    auto img = std::make_shared<std::vector<uint8_t>>(size_t(kL) * kA * 4u, uint8_t(0));
    for (uint32_t y = 0; y < h; ++y) std::memcpy(img->data() + (size_t(y0 + y) * kL + x0) * 4u, m + dados + size_t(y) * w * 4u, size_t(w) * 4u);
    auto T = std::make_shared<px21dois::Textura>();
    T->obj = 0x7E270000u | 0x1B80u; T->tex0 = kTex0; T->bitbltbuf = (uint64_t(0x1B80u) << 32) | (uint64_t(16u) << 48); T->trxreg = uint64_t(kL) | (uint64_t(kA) << 32);
    { const px21hash::Chave kq = px21hash::rapido(m + dados, size_t(w) * h * 4u); T->fnvTex = px21hash::mistura(kq.a ^ (kq.b * 0x9E3779B97F4A7C15ull) ^ 0x56494445ull /* 'VIDE' */) ^ ((uint64_t(w) << 32) | h); } // V80yl T->bytes = uint32_t(img->size()); T->w = kL; T->h = kA; T->copiaImg = std::move(img);
    px21pacotes::Desenho D; D.ctx = 1; D.prim = 0x316u; D.scissor = 0x01BF0000027D0002ull; D.test = 0x30000u; D.zbuf = 0x1010000DCull; D.frame = 0xA0050u;
    D.tex1 = 0x60u; D.clamp = 0x6FC009FC00Aull; D.tex0 = kTex0; D.tex = std::move(T);
    px21desenho2d::Vertice2D a, b; a.q = b.q = 1.0f; a.r = a.g = a.b = a.a = b.r = b.g = b.b = b.a = 128u;
    a.s = a.t = 0.5f; b.s = 640.5f; b.t = 448.5f; b.x = 640.0f; b.y = 448.0f;
    if (px21menu::imagemLarga()) { const float m2 = 320.0f * px21menu::fatorHud(); a.x = 320.0f - m2; b.x = 320.0f + m2; } // V80wp
    D.v = {a, b}; D.zs = {0u, 0u};
    for (const Reg &q : std::initializer_list<Reg>{{0x41, D.scissor}, {0x19, 0u}, {0x48, D.test}, {0x4F, D.zbuf}, {0x4D, D.frame}, {0x15, D.tex1}, {0x09, D.clamp}, {0x00, D.prim}, {0x01, 0x80808080ull | kQ1}})
        itens.push_back({false, q.r, q.v});
    itens.push_back(px21onda::pedido(m, rt, std::move(D)));
    
}
// 14EB10, antes de enviar: os dois retangulos e os registros
inline void enviar(uint8_t *m, PS2Runtime *rt, uint32_t c) {
    Estado &E = estado(); const Valores v = E.v;
    E . quadros . fetch_add ( 1 , std :: memory_order_relaxed ); 
    if (!v.nativa) return;
    if (px21fluxo::modo() != 1) { conferir(m, c, v); return; }
    std::vector<Item> itens; itens.reserve(28);
    const auto retangulo = [&](const std::vector<Reg> &rs, float larg, float alt) {
        uint64_t r[128] = {}; for (const Reg &q : rs) { r[q.r] = q.v; itens.push_back({false, q.r, q.v}); }
        px21pacotes::Desenho D; D.prim = r[0]; D.frame = r[0x4C]; D.test = r[0x47]; D.zbuf = r[0x4E]; D.scissor = 0x01FF0000027F0000ull; D.xyoffset = 0u;
        D.alpha = r[0x42]; D.clamp = r[0x08]; D.tex1 = r[0x14]; D.tex0 = r[0x06]; D.texAlvo = (r[0] & 0x10u) != 0u;
        px21desenho2d::Vertice2D a, b; a.q = b.q = 1.0f;
        a.r = b.r = uint8_t(r[1]); a.g = b.g = uint8_t(r[1] >> 8); a.b = b.b = uint8_t(r[1] >> 16); a.a = b.a = uint8_t(r[1] >> 24);
        b.x = larg; b.y = alt; a.t = 0.5f; b.s = 640.0f; b.t = 448.5f;
        D.v = {a, b}; D.zs = {0u, 0u};
        itens.push_back(px21onda::pedido(m, rt, std::move(D)));
    };
    retangulo(copia(v), 640.0f, float(v.y1) / 16.0f);
    retangulo(limpeza(v), 640.0f, 448.0f);
    if (v.video) video(m, rt, itens);
    static const uint8_t rg[4] = {0x4C, 0x4E, 0x08, 0x47};
    for (int k = 0; k < 4; ++k) itens.push_back({false, rg[k], v.regs[k]});
    px21fluxo::pedirEm(c + 0x17D0u, px21fluxo::kQuadro, std::move(itens));
}
} // namespace px21telafinal
