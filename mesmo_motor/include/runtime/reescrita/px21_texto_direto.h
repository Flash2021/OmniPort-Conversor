// PX21 V80tt (etapa 19, parte 4): TEXTO DO JOGO DIRETO DO EE, sem a lista. A sub_0012DB58 percorre a fila de textos de uma camada e
// escrevia, para CADA LETRA, uma etiqueta de DMA + um pacote do GIF (112 bytes); o leitor relia e traduzia tudo de volta em desenho.
// Aqui a fila e lida uma vez e vira UM comando com todos os quadrilateros (o mesmo lote do 2D direto, px21_2d_direto.h): letras da
// mesma fonte, cor de recorte igual = um desenho so na placa. Na lista fica a marca e o estado final que a original deixaria.
// Conta igual a original (mesma ordem das operacoes e o mesmo arredondamento).
// Fila: [0x255418] = 1a fonte; fonte: +0 textos, +4 tabela de letras, +8 quantas, +0xC textura, +0x10/+0x14 tamanho da imagem,
// +0x18 camada, +0x1C letras deitadas na imagem, +0x24 proxima. Texto: +0 proximo, +4/+8 posicao, +0xC escala, +0x14 espaco entre
// letras, +0x18..+0x24 recorte, +0x28 cor, +0x2C letras (UTF-8; 0 ou 0x1F acaba). Letra (0x1C bytes): +0 largura, +4 altura,
// +8..+0x14 cantos na imagem, +0x18 codigo, +0x1A margem.
// PX21_TEXTO_DIRETO: 1 (padrao) direto; 0 original; 2 confere (desenha a original e compara letra a letra o que ela escreveu).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>
#include "runtime/reescrita/px21_2d_direto.h"
#include "runtime/reescrita/px21_texturas_hd.h" // V80xa
#include "runtime/reescrita/px21_dono_botoes.h" // V80zzy
#include "PX21_ee_fpu_v5.h"
#include "runtime/reescrita/px21_idioma.h"
#include "runtime/reescrita/px21_idioma_motor.h" // V80zd
#include "runtime/reescrita/px21_fluxo_nativo.h" // V80tu

namespace px21texto {
using px21dois::kRam; using px21dois::r32; using px21dois::r64; using px21dois::w32; using px21dois::w64;

inline int modo() {
    static const int v = [] {
        const int m = 1 ; // V80uc: sem a original (ela escrevia na lista)
        return m; }();
    return v;
}
struct Contas { std::atomic<uint64_t> chamadas{0}, original{0}, motivo[8] = {}, iguais{0}, diferentes{0}, quantidade{0}; };
inline Contas &contas() { static Contas c; return c; }
inline float rf(const uint8_t *m, uint32_t a) { const uint32_t v = r32(m, a); float f; std::memcpy(&f, &v, 4); return f; }
inline int32_t inteiro(float f) { return PX21_EE_CVT_W_S(f); } // o cvt.w.s da FPU do PS2 corta a fracao (a mesma funcao do jogo recompilado)
inline float decimalSemSinal(uint32_t v) { // como a original: acima de 2^31 divide por 2 guardando o bit perdido
    if (int32_t(v) >= 0) return float(int32_t(v));
    const float f = float(int32_t((v & 1u) | (v >> 1))); return f + f;
}
// uma letra UTF-8 (tabelas do jogo: bytes extras por 1o byte, e o que descontar)
inline bool proximaLetra(const uint8_t *m, uint32_t &p, uint32_t &letra) {
    const uint32_t extras = m[(px21end::E_23A5E8 + m[p & kRam]) & kRam];
    if (extras > 3u) return false;
    uint32_t s = 0;
    for (uint32_t i = 0; i < extras; ++i) s = (s + m[p++ & kRam]) << 6;
    s += m[p++ & kRam];
    letra = (s - r32(m, px21end::E_23A6E8 + extras * 4u)) & 0xFFFFu;
    return true;
}
inline uint32_t acharLetra(const uint8_t *m, uint32_t tabela, uint32_t n, uint32_t letra) { // a mesma busca binaria do jogo
    uint32_t a = 0, b = n;
    while (a < b) {
        const uint32_t k = (a + b) >> 1, e = tabela + k * 0x1Cu, c = r32(m, e + 0x18u) & 0xFFFFu;
        if (letra == c) return e;
        if (letra < c) b = k; else a = k + 1u;
    }
    return 0;
}

// V80xa: largura do texto na tela (a mesma soma do desenho)
inline void medir(const uint8_t *m, uint32_t s, uint32_t tabela, uint32_t n, float esticar, float &larg, uint32_t pula = 0) { // V80zv: pula = bytes do comeco que nao saem
    const float escala = rf(m, s + 0xCu), espaco = rf(m, s + 0x14u); uint32_t p = s + 0x2Cu + pula; larg = 0.0f;
    for (unsigned k = 0; k < 256u && m[p & kRam] != 0u && m[p & kRam] != 0x1Fu; ++k) {
        uint32_t letra = 0; if (!proximaLetra(m, p, letra)) return; const uint32_t g = acharLetra(m, tabela, n, letra); if (!g) continue;
        larg += (float(int32_t(r32(m, g) - uint32_t(int32_t(int16_t(r32(m, g + 0x18u) >> 16))))) + espaco) * escala * esticar;
    }
}
// PX21 V80zd: acento sobre a letra que acabou de entrar em L (L.els.back()). fx, fy = canto da letra em 1/16 px; lx, ly = tamanho dela;
// du, dv = tamanho na imagem; larg, alt = imagem. A peca e um recorte de outra letra da mesma fonte, na mesma cor e no mesmo lote.
inline void porAcento(const uint8_t *m, px21dois::Lista &L, const px21idioma::Letra &a, uint32_t tabela, uint32_t n, uint32_t alturaLetra, float fx, float fy, float lx, float ly,
                      float du, float dv, float larg, float alt) {
    const px21idioma::Medidas *M = px21idioma::medidas(alturaLetra); if (a.acento == px21idioma::kVirada) { auto &e = L.els.back(); std::swap(e.s[0], e.s[1]); std::swap(e.s[2], e.s[3]); std::swap(e.t[0], e.t[2]); std::swap(e.t[1], e.t[3]); return; } // V80ze: ? !
    if (!M) return;
    const px21idioma::Peca &P = M->p[a.acento]; const uint32_t g = acharLetra(m, tabela, n, uint8_t(P.de)); if (!g) return;
    const float cw = du * larg, ch = dv * alt; if (!(cw > 0.0f) || !(ch > 0.0f)) return;
    const float kx = lx / cw, ky = ly / ch; // 1/16 px da tela por ponto da imagem
    const bool ced = a.acento == px21idioma::kCedilha, mai = a.base < 'a'; const float topo = mai ? M->topoMai : M->topoMin;
    px21dois::Elemento &base = L.els.back();
    auto xy = [](float x, float y) { return (uint32_t(inteiro(x)) & 0xFFFFu) | (uint32_t(inteiro(y)) << 16); };
    if (a.base == 'i') { // sem o pingo: corta a letra na altura das minusculas
        const float corte = ch - topo, tt = base.t[0] - corte / alt; base.t[0] = base.t[1] = tt;
        const float yy = fy + corte * ky; base.xy[0] = xy(fx, yy); base.xy[1] = xy(fx + lx, yy);
    }
    px21dois::Elemento el = base; el.icone = 0;
    const float w = (P.x1 - P.x0) * P.escala, h = (P.y1 - P.y0) * P.escala;
    const float meio = (2.0f + cw) * 0.5f + (ced ? -0.5f : M->folga), pe = ced ? M->pe + P.sobe - h : topo + P.sobe; // y para cima
    const bool trema = a.acento == px21idioma::kTrema; const float lado = trema ? w * 0.6f : 0.0f; // V80ze: dois pontos
    const float x0 = fx + (meio - lado - w * 0.5f) * kx, x1 = x0 + w * kx, y1 = fy + (ch - pe) * ky, y0 = y1 - h * ky;
    const float gs = rf(m, g + 8u), gt = 1.0f - rf(m, g + 0xCu), gh = (rf(m, g + 0x14u) - rf(m, g + 0xCu)) * alt; // topo da peca na imagem = gt
    float s0 = gs + P.x0 / larg, s1 = gs + P.x1 / larg; if (P.espelha) std::swap(s0, s1);
    const float t0 = gt - (gh - P.y1) / alt, t1 = gt - (gh - P.y0) / alt;
    el.s[0] = el.s[2] = s0; el.s[1] = el.s[3] = s1; el.t[0] = el.t[1] = t0; el.t[2] = el.t[3] = t1;
    el.xy[0] = xy(x0, y0); el.xy[1] = xy(x1, y0); el.xy[2] = xy(x0, y1); el.xy[3] = xy(x1, y1);
    L.els.push_back(el);
    if (trema) { const float d = 2.0f * lado * kx; el.xy[0] = xy(x0 + d, y0); el.xy[1] = xy(x1 + d, y0); el.xy[2] = xy(x0 + d, y1); el.xy[3] = xy(x1 + d, y1); L.els.push_back(el); }
}
// PX21 V80zzu (usuario 25/12/2026, "Lista de Combos"): nomes de golpe passavam da moldura ou ficavam embaixo de "Sair" (em portugues eram uns 15). O nome que nao cabe
// na coluna diminui so o necessario (ate 60%); os outros nao mudam. Vale para as 6 linguas e qualquer proporcao. A tela e reconhecida pelo lugar das linhas
// (9 linhas de 28 em 28 a partir de 140; colunas em 144 e 442 do 4:3) e pela combinacao de botoes que o jogo escreve a esquerda de cada nome.
inline float caberCombo(const uint8_t *m, uint32_t s, uint32_t camada, uint32_t tabela, uint32_t n, float esticar) {
    const float x = rf(m, s + 4u), y = rf(m, s + 8u), linha = (y - 140.0f) / 28.0f; const uint8_t c0 = m[(s + 0x2Cu) & kRam];
    if (c0 < 0x20u || linha < -0.01f || linha > 8.01f || std::fabs(linha - std::round(linha)) > 0.02f) return 1.0f;
    const bool esq = std::fabs(x - (320.0f - 176.0f * esticar)) < 0.6f, dir = std::fabs(x - (320.0f + 122.0f * esticar)) < 0.6f; if (!esq && !dir) return 1.0f;
    const bool canto = linha < 0.5f || linha > 7.5f; float lim = (esq ? 160.0f : canto ? 154.0f : 164.0f) * esticar; // (a moldura e cortada nos cantos da direita)
    bool botoes = false; unsigned nf = 0;
    for (uint32_t f = r32(m, px21end::E_255418) & kRam; f && ++nf <= 256u; f = r32(m, f + 0x24u) & kRam) {
        if (r32(m, f + 0x18u) != camada) continue; unsigned ns = 0;
        for (uint32_t t = r32(m, f) & kRam; t && ++ns <= 64u; t = r32(m, t) & kRam) {
            const uint8_t c = m[(t + 0x2Cu) & kRam]; if (!c || c >= 0x20u) continue;
            const float tx = rf(m, t + 4u), dy = std::fabs(rf(m, t + 8u) - y);
            if (dy < 0.5f && tx < x && tx > x - 100.0f * esticar) botoes = true;
            else if (dy < 12.0f && tx > x) lim = std::min(lim, tx - x - 5.0f * esticar); // o "Sair" (ou os botoes da coluna da direita)
        }
    }
    if (!botoes) return 1.0f;
    float l = 0.0f; medir(m, s, tabela, n, esticar, l); return l > lim && lim > 0.0f ? std::max(0.6f, lim / l) : 1.0f;
}
// PX21 V80zv (usuario 24/12/2026, tela "Esquema do Controle"): "Lista de Combos" passava por cima de "Omni -" e "Pausar". Os nomes que ficam em
// cima ou embaixo da ponta e nao cabem ate o vizinho da mesma altura: 1) o dos golpes fica so com a ultima palavra ("Combos"); 2) se ainda
// encostar, a fileira diminui (ate 70%). Vale para qualquer lingua e desenho de controle; quem ja cabia nao muda.
struct Arrumado { uint32_t s = 0, tabela = 0, n = 0, pula = 0; float tx = 0, ty = 0, l = 0, k = 1.0f; };
using Arrumados = std::array<Arrumado, px21icones::kAcoesTela>;
inline Arrumados arrumarControles(const uint8_t *m, uint32_t camada, const px21icones::Tela &tela, float esticar) {
    using namespace px21icones; Arrumados A{}; unsigned nf = 0;
    for (uint32_t f = r32(m, px21end::E_255418) & kRam; f && ++nf <= 256u; f = r32(m, f + 0x24u) & kRam) {
        if (r32(m, f + 0x18u) != camada) continue; unsigned ns = 0;
        for (uint32_t s = r32(m, f) & kRam; s && ++ns <= 64u; s = r32(m, s) & kRam) if (const int i = Tela::qual(rf(m, s + 4u), rf(m, s + 8u)); i >= 0 && !A[size_t(i)].s) { A[size_t(i)].s = s; A[size_t(i)].tabela = r32(m, f + 4u) & kRam; A[size_t(i)].n = r32(m, f + 8u); }
    }
    const auto por = [&](size_t i) { Arrumado &a = A[i]; if (!a.s) return; medir(m, a.s, a.tabela, a.n, esticar, a.l, a.pula); a.l *= a.k; tela.p[i].por(a.l, esticar, a.tx, a.ty); };
    const auto solto = [&](size_t i) { return tela.p[i].lado == Cima || tela.p[i].lado == Baixo; };
    // quanto dois nomes da mesma altura se cobrem (os dos lados contam com a bolinha da linha deles); 5 pontos de folga
    const auto cobre = [&](size_t i, size_t j) {
        if (!A[i].s || !A[j].s || std::fabs(A[i].ty - A[j].ty) > 16.0f) return 0.0f;
        const auto faixa = [&](size_t q) { float a = A[q].tx, b = a + A[q].l; const float bola = 20.0f * esticar; if (tela.p[q].lado == Esquerda) b += bola; if (tela.p[q].lado == Direita) a -= bola; return std::pair<float, float>(a, b); };
        const auto a = faixa(i), b = faixa(j); return std::min(a.second, b.second) - std::max(a.first, b.first) + 5.0f * esticar; };
    const auto pior = [&](size_t i) { float r = 0.0f; for (size_t j = 0; j < A.size(); ++j) if (j != i) r = std::max(r, cobre(i, j)); return r; };
    for (size_t i = 0; i < A.size(); ++i) por(i);
    if (solto(Golpes) && A[Golpes].s && pior(Golpes) > 0.0f) {
        const uint32_t t = A[Golpes].s + 0x2Cu; uint32_t corte = 0; for (uint32_t k = 0; k < 64u && m[(t + k) & kRam] && m[(t + k) & kRam] != 0x1Fu; ++k) if (m[(t + k) & kRam] == ' ') corte = k + 1u;
        const uint8_t c = m[(t + corte) & kRam]; if (corte && (c == 'c' || c == 'C')) { A[Golpes].pula = corte; por(Golpes); } // (o ingles "Combo List" acaba em L: fica inteiro)
    }
    for (int volta = 0; volta < 30; ++volta) {
        std::array<bool, kAcoesTela> menor{}; bool algum = false;
        for (size_t i = 0; i < A.size(); ++i) if (solto(i) && pior(i) > 0.0f) for (size_t j = 0; j < A.size(); ++j) if (solto(j) && A[j].s && std::fabs(A[i].ty - A[j].ty) <= 16.0f && A[j].k > 0.7f) { menor[j] = true; algum = true; }
        if (!algum) break;
        for (size_t i = 0; i < A.size(); ++i) if (menor[i]) { A[i].k -= 0.01f; por(i); }
    }
    return A;
}
// Le a fila da camada. false = algo fora do formato conhecido (a original roda inteira; nada foi mudado).
inline bool montar(const uint8_t *m, uint32_t camada, uint32_t cx, px21dois::Lista &L, std::vector<uint32_t> &fontes, int &motivo) {
    const uint64_t alpha = r64(m, cx + 0x3C8u);
    const float esticar = r32(m, r32(m, px21end::E_266C70 + 0xA4u) + 4u) ? px21menu::fatorHud() : 1.0f; // V80wo: era 0,75 fixo
    const float q = rf(m, px21end::E_266AC4);
    const uint32_t corMolde = 0x00808080u;
    std::unordered_map<uint32_t, int> indice;
    const px21icones::Tela tela = px21icones::telaControles(m, camada, esticar); // V80xa
    const Arrumados arrumados = tela.vale ? arrumarControles(m, camada, tela, esticar) : Arrumados{}; // V80zv
    unsigned nf = 0;
    for (uint32_t f = r32(m, px21end::E_255418) & kRam; f; f = r32(m, f + 0x24u) & kRam) {
        if (++nf > 256u) { motivo = 7; return false; }
        if (r32(m, f + 0x18u) != camada) continue;
        fontes.push_back(f);
        uint32_t s = r32(m, f) & kRam;
        if (!s) continue;
        const uint32_t obj = r32(m, f + 0xCu) & kRam, tabela = r32(m, f + 4u) & kRam, n = r32(m, f + 8u);
        if (n > 0xFFFFu) { motivo = 7; return false; }
        auto it = indice.find(obj);
        if (it == indice.end()) {
            px21dois::Textura t;
            if (!obj) { motivo = 2; return false; }
            const int r = px21dois::lerTextura(m, obj, t);
            if (r >= 0) { motivo = r; return false; }
            t.fnvTex = px21dois::chaveImagem(m, t);
            if (t.palObj) t.fnvPal = px21dois::cacheChaves().chave(m, t.palDados, t.palBytes);
            px21dois::anotar2D(t, "letra"); // V80wq
            it = indice.emplace(obj, int(L.tex.size())).first; L.tex.push_back(t);
        }
        const bool deitada = r32(m, f + 0x1Cu) != 0u;
        const float larg = decimalSemSinal(r32(m, f + 0x10u)), alt = decimalSemSinal(r32(m, f + 0x14u));
        unsigned ns = 0;
        for (; s; s = r32(m, s) & kRam) {
            if (++ns > 4096u) { motivo = 7; return false; }
            const bool do2 = px21dono::linhaDo2(s); // V80zzy
            px21dois::Elemento el;
            el.tex = it->second; el.alpha = alpha; el.clamp = 5; el.q = q;
            el.x0 = int32_t(r32(m, s + 0x18u)); el.y0 = int32_t(r32(m, s + 0x1Cu));
            el.x1 = std::min<int32_t>(int32_t(r32(m, s + 0x20u)), 639); el.y1 = std::min<int32_t>(int32_t(r32(m, s + 0x24u)), 447);
            if (esticar != 1.0f) { el.x0 = 0; el.x1 = 639; } // V80wo: o texto anda com o conjunto; o recorte dos lados era o da posicao antiga
            float tx = rf(m, s + 4u), ty = rf(m, s + 8u); // V80xa: na tela Controller, junto da ponta da linha deste controle
            uint32_t pula = 0; float menor = 1.0f; // V80zv
            if (tela.vale) if (const int qa = px21icones::Tela::qual(tx, ty); qa >= 0 && arrumados[size_t(qa)].s == s) { const Arrumado &a = arrumados[size_t(qa)]; tx = a.tx; ty = a.ty; pula = a.pula; menor = a.k; }
            if (!tela.vale) menor = caberCombo(m, s, camada, tabela, n, esticar); // V80zzu
            const float px = 320.0f - tx; float py = 224.0f - ty; py = 224.0f - py; py = 224.0f - py;
            float x = 2048.0f - px; const float y = 2048.0f - py;
            const uint32_t corTexto = r32(m, s + 0x28u); const float escala = rf(m, s + 0xCu) * menor, espaco = rf(m, s + 0x14u);
            uint32_t p = s + 0x2Cu + pula; unsigned nl = 0;
            uint32_t cor = corTexto;
            while (m[p & kRam] != 0u && m[p & kRam] != 0x1Fu) {
                uint32_t letra = 0;
                if (++nl > 8192u || !proximaLetra(m, p, letra)) { motivo = 6; return false; }
                if (pula && nl == 1u && letra >= 'a' && letra <= 'z') letra -= 32u; // V80zv: "combos" -> "Combos"
                const uint32_t g = acharLetra(m, tabela, n, letra);
                if (!g) continue; // a original so imprime um aviso
                float descer = 0.0f;
                if (letra < 0x20u) cor = corMolde | (corTexto & 0xFF000000u);
                else { cor = corTexto; if (escala < 1.0f) { const float h = float(int32_t(r32(m, g + 4u))), he = h * escala; descer = h - he; } }
                const uint32_t w = r32(m, g); const int32_t margem = int16_t(r32(m, g + 0x18u) >> 16);
                const float x0 = x;
                { float a = float(int32_t(w - uint32_t(margem))) + espaco; a = a * escala; a = a * esticar; x = x0 + a; }
                if (letra == 0x20u || letra == 0xA0u || !w) continue;
                const float s0 = rf(m, g + 8u), t0 = rf(m, g + 0xCu), s1 = rf(m, g + 0x10u), t1 = rf(m, g + 0x14u);
                float du, dv;
                if (deitada) {
                    el.t[0] = s0; el.t[2] = s0; el.s[0] = 1.0f - t0; el.s[1] = 1.0f - t0; el.t[1] = s1; el.t[3] = s1; el.s[3] = 1.0f - t1; el.s[2] = 1.0f - t1;
                    dv = s1 - s0; du = t1 - t0;
                } else {
                    el.s[0] = s0; el.s[2] = s0; el.t[0] = 1.0f - t0; el.t[1] = 1.0f - t0; el.s[1] = s1; el.s[3] = s1; el.t[3] = 1.0f - t1; el.t[2] = 1.0f - t1;
                    du = s1 - s0; dv = t1 - t0;
                }
                const float fx = x0 * 16.0f, fy = (y + descer * 0.5f) * 16.0f;
                float lx = escala * du; lx = lx * larg; lx = lx * esticar;
                float ly = escala * dv; ly = ly * alt;
                const uint32_t ix0 = uint32_t(inteiro(fx)) & 0xFFFFu, iy0 = uint32_t(inteiro(fy)) << 16;
                const uint32_t ix1 = uint32_t(inteiro(fx + lx)) & 0xFFFFu, iy1 = uint32_t(inteiro(fy + ly)) << 16;
                el.xy[0] = ix0 | iy0; el.xy[1] = ix1 | iy0; el.xy[2] = ix0 | iy1; el.xy[3] = ix1 | iy1;
                el.rgba = cor;
                el.icone = 0; el.icone2 = do2; // V80zzy
                if (letra >= 1u && letra <= px21icones::kQuantos && !deitada) { // V80xa: icone de botao: guarda onde fica o desenho dentro da letra
                    const int32_t h = int32_t(r32(m, g + 4u)); const int32_t *c = px21icones::kIcones[letra - 1u].caixa[h == 32 ? 1 : 0];
                    if (h == 36 || h == 32) { el.icone = uint8_t(letra); const float kx = lx / 16.0f / float(w), ky = ly / 16.0f / float(h), bx = fx / 16.0f, by = fy / 16.0f;
                        el.caixa[0] = bx + float(c[0]) * kx; el.caixa[1] = by + float(c[1]) * ky; el.caixa[2] = bx + float(c[0] + c[2]) * kx; el.caixa[3] = by + float(c[1] + c[3]) * ky; }
                }
                L.els.push_back(el);
                if (letra >= 0xA1u && !deitada) if (const auto *ac = px21idioma::letra(letra)) porAcento(m, L, *ac, tabela, n, r32(m, g + 4u), fx, fy, lx, ly, du, dv, larg / 16.0f, alt / 16.0f); // V80zd (larg e alt vem em 1/16)
            }
        }
    }
    if (px21larga::g_avisoSeguirCom2.load(std::memory_order_relaxed)) { // V80zzd: o botao de baixo (seguir sem o jogador 1) e do controle 2
        px21dois::Elemento *baixo = nullptr; unsigned nx = 0;
        for (auto &e : L.els) if (e.icone == 1u) { ++nx; if (!baixo || e.caixa[1] > baixo->caixa[1]) baixo = &e; }
        if (nx >= 2u) baixo->icone2 = true;
    }
    if (px21janela::avisandoControle2()) { // V80zzc: aviso do controle 2: o botao de cima (religar) e do controle 2; o de baixo (seguir sem ele), do 1
        px21dois::Elemento *alto = nullptr; unsigned nx = 0;
        for (auto &e : L.els) if (e.icone == 1u) { ++nx; if (!alto || e.caixa[1] < alto->caixa[1]) alto = &e; }
        if (nx >= 2u || (nx == 1u && px21larga::g_aviso2Teclado.load(std::memory_order_relaxed))) alto->icone2 = true; // V80zzd
    }
    return true;
}

// so no modo 2: o que a original vai escrever e comparado na saida dela
struct Conferencia { bool ativa = false; uint32_t de = 0, cx = 0; px21dois::Lista L; };
inline Conferencia &conferencia() { static thread_local Conferencia c; return c; }

inline void relatorio() {
    static int64_t prox = 0;
    const int64_t t = px21relogio::segundos();
    if (t < prox) return;
    prox = t + 10;
    
}

// EE, no inicio da sub_0012DB58 (a0 = camada). true = desenhado aqui; o chamador volta para o ra.
inline bool tentar(uint8_t *m, R5900Context *ctx, PS2Runtime *runtime) {
    if (!modo()) return false;
    Contas &C = contas();
    C.chamadas.fetch_add(1, std::memory_order_relaxed); relatorio();
    const uint32_t camada = GPR_U32(ctx, 4), cx = r32(m, px21end::E_266C70 + 0x78u) & kRam;
    auto L = std::make_shared<px21dois::Lista>();
    L->runtime = runtime; L->rdram = m;
    std::vector<uint32_t> fontes; int motivo = 0;
    if (!montar(m, camada, cx, *L, fontes, motivo)) {
        C.motivo[motivo & 7].fetch_add(1, std::memory_order_relaxed); C.original.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    
    if (modo() == 2) { Conferencia &q = conferencia(); q.ativa = true; q.cx = cx; q.de = r32(m, cx + 0x60u); q.L = std::move(*L); return false; }
    const uint64_t alpha = r64(m, cx + 0x3C8u);
    const bool fluxo = px21fluxo::modo() == 1 && px21fluxo::ligada(px21fluxo::kTexto); // V80tu: nada na lista
    std::vector<px21fluxo::Item> itens;
    uint32_t cur = r32(m, cx + 0x60u);
    if (!L->els.empty()) {
        px21dois::copiarNovas(*L, m);
        px21quadro::OrigemV80ip og(1);
        const uint32_t id = px21quadro::registrar([L](px21quadro::Destino &d) { px21dois::executar(*L, d); });
        if (fluxo) itens.push_back({true, 0, id});
        else { w64(m, cur, 0x10000001ull); w64(m, cur + 8u, 0); cur += 16u; cur = px21quadro::gravarMarca(m, cur, id); }
    }
    // estado que a original deixa no fim (quem ainda depende da lista): recorte da tela inteira nos dois contextos, ALPHA, CLAMP e PRIM
    const uint32_t tag = cur;
    constexpr uint64_t kTelaInteira = (639ull << 16) | (447ull << 48);
    const uint64_t regs[5][2] = {{alpha, 0x42u}, {0x5Cu, 0x00u}, {0u, 0x08u}, {kTelaInteira, 0x40u}, {kTelaInteira, 0x41u}};
    if (fluxo) {
        for (const auto &r : regs) itens.push_back({false, uint8_t(r[1]), r[0]});
        px21fluxo::pedir(m, cx, px21fluxo::kTexto, std::move(itens));
    } else {
    w64(m, cur, 0x10000006ull); w32(m, cur + 8u, 0x13000000u); w32(m, cur + 12u, 0x50000006u); cur += 16u;
    w64(m, cur, 5ull | (1ull << 15) | (1ull << 60)); w64(m, cur + 8u, 0xEull); cur += 16u;
    for (const auto &r : regs) { w64(m, cur, r[0]); w64(m, cur + 8u, r[1]); cur += 16u; }
    w32(m, cx + 0x60u, cur); w32(m, cx + 0x68u, tag);
    }
    m[(cx + 0x3B0u) & kRam] = 0;
    for (uint32_t f : fontes) w32(m, f, 0u); // fila consumida
    w32(m, px21end::E_255420, 0u);
    return true;
}

// EE, na saida da original (modo 2)
inline void conferir(const uint8_t *m) {
    Conferencia &q = conferencia();
    if (!q.ativa) return;
    q.ativa = false;
    Contas &C = contas();
    const uint32_t ate = r32(m, q.cx + 0x60u);
    uint64_t recorte = 0; size_t i = 0; static int mostras = 0;
    for (uint32_t t = q.de; t < ate && ate - q.de < (4u << 20);) {
        const uint32_t lo = r32(m, t), qwc = lo & 0xFFFFu, tid = (lo >> 28) & 7u, vif = r32(m, t + 12u);
        if (tid == 1u && qwc == 2u && vif == 0x50000002u && r64(m, t + 40u) == 0x40u) recorte = r64(m, t + 32u);
        if (tid == 1u && qwc == 6u && vif == 0x50000006u && (r64(m, t + 16u) & 0x0C00000000000000ull) == 0x0400000000000000ull) {
            if (i < q.L.els.size()) {
                const px21dois::Elemento &e = q.L.els[i]; bool ok = true;
                const uint64_t rc = uint64_t(uint32_t(e.x0)) | (uint64_t(uint32_t(e.x1)) << 16) | (uint64_t(uint32_t(e.y0)) << 32) | (uint64_t(uint32_t(e.y1)) << 48);
                uint32_t qb; std::memcpy(&qb, &e.q, 4);
                ok = rc == recorte && r32(m, t + 32u) == e.rgba && r32(m, t + 36u) == qb;
                for (uint32_t k = 0; k < 4u && ok; ++k) {
                    uint32_t sb, tb; std::memcpy(&sb, &e.s[k], 4); std::memcpy(&tb, &e.t[k], 4);
                    ok = r32(m, t + 40u + k * 16u) == sb && r32(m, t + 44u + k * 16u) == tb && r32(m, t + 48u + k * 16u) == e.xy[k];
                }
                (ok ? C.iguais : C.diferentes).fetch_add(1, std::memory_order_relaxed);
                if (!ok) mostras++;
            }
            if (!i && mostras < 1) { ++mostras; }
            ++i;
        }
        if (tid == 1u) t += 16u + qwc * 16u; else if (tid == 3u || tid == 4u) t += 16u; else if (tid == 5u) t += 16u + qwc * 16u; else break;
    }
    if (i != q.L.els.size()) { C.quantidade.fetch_add(1, std::memory_order_relaxed); mostras++; }
}

} // namespace px21texto
