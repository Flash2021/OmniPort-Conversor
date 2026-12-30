// PX21 V80mq (item 6, saida do GS nativo, parte 9): ENVIO DE TEXTURA DO EE DIRETO NO ALVO, DECIDIDO PELO RENDERIZADOR.
// Um envio IMAGE (host -> memoria) do EE que cai em paginas desenhadas por um alvo de 32 bits vai direto para a textura do alvo
// na placa (V80jt), e o envio da CG que passa da altura do alvo de tela faz o alvo crescer (V80mi), sem tomar paginas de outro
// alvo (V80mj). Antes o GS nativo decidia pela lista de alvos DELE (paginas/sujas). Agora a decisao e daqui:
//  - quais alvos o envio toca: faixas de paginas dos alvos da LOJA (px21alvosplaca);
//  - se as paginas tem desenho de alvo: mapa de alvos do EE (px21alvosee, V80lx);
//  - encaixe (mesma base em pagina inteira, mesma largura, comeco de linha de paginas), deslocamento e crescimento.
// O GS nativo (reserva) so espelha (paginas velhas/sujas, envios guardados) e grava as linhas que chegam na textura da loja.
// Kill switch: PX21_ENVIO_RENDER=0 (decisao do GS, como antes).
// Portavel: so C++17.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "runtime/reescrita/px21_alvos_placa.h"
#include "runtime/reescrita/px21_alvos_ee.h"

namespace px21envio {


struct Envio { uint32_t dbp = 0, dbw = 0, dpsm = 0, x = 0, y = 0, w = 0, h = 0; };
struct Alvo { uint32_t fbp = 0, fbw = 0, psm = 0, x = 0, y = 0; uint32_t alturaNova = 0; }; // alturaNova != 0: o alvo cresce antes
enum Resultado { Nao = 0, Recusa = 1, Direto = 2 };   // Nao = nao toca alvo desenhado (o corte normal cuida); Recusa = conta como antes

inline uint32_t linhasPagina(uint32_t psm) { return px21alvosplaca::c16(psm) ? 64u : 32u; }
inline uint32_t paginasDe(const px21alvosplaca::Alvo &a) { return std::max<uint32_t>(a.fbw, 1u) * ((a.altura + linhasPagina(a.psm) - 1u) / linhasPagina(a.psm)); }
inline bool naFaixa(uint32_t p, uint32_t ini, uint32_t n) { return ((p + 512u - (ini % 512u)) % 512u) < n; }

// paginas do retangulo do envio no formato dele (pagina 64x32 em 32 bits, 64x64 em 16, 128x64 em 8, 128x128 em 4), mesmas regras
// do pagesOf do GS: colunas sem corte na largura e, com base fora do comeco de pagina, a pagina seguinte tambem.
template <class F> inline void paginasDoEnvio(const Envio &e, F &&f) {
    uint32_t pw = 64, ph = 32; // pagina como o GS a ve (T8H/T4HL/T4HH moram em pagina de 32 bits)
    switch (e.dpsm) { case 0x02u: case 0x0Au: case 0x32u: case 0x3Au: pw = 64; ph = 64; break; case 0x13u: pw = 128; ph = 64; break; case 0x14u: pw = 128; ph = 128; break; default: break; }
    const uint32_t stride = std::max<uint32_t>(1u, (std::max<uint32_t>(e.dbw, 1u) * 64u) / pw);
    const uint32_t base = e.dbp >> 5;
    const bool desalinhada = (e.dbp & 31u) != 0u;
    const uint32_t x1 = e.x + e.w - 1u, y1 = e.y + e.h - 1u;
    for (uint32_t py = e.y / ph; py <= y1 / ph; ++py)
        for (uint32_t px = e.x / pw; px <= x1 / pw; ++px) {
            const uint32_t pg = base + py * stride + px;
            f(pg % 512u);
            if (desalinhada) f((pg + 1u) % 512u);
        }
}

// decide. alvos = os da loja; desenhada(p) = a pagina tem desenho de alvo; tocaTela = o envio toca paginas mostradas;
// cobrirLigado = V80mi. Pura (sem efeito): o chamador cresce/grava.
template <class Desenhada>
inline Resultado decidir(const Envio &e, const std::vector<px21alvosplaca::Alvo> &alvos, Desenhada &&desenhada, bool tocaTela, bool cobrirLigado,
                         std::vector<Alvo> &out, uint32_t *invadiria = nullptr) {
    out.clear();
    if (!e.w || !e.h) return Nao;
    bool toca = false, suja = false;
    std::vector<uint8_t> tocados(alvos.size(), 0);
    paginasDoEnvio(e, [&](uint32_t p) {
        for (size_t i = 0; i < alvos.size(); ++i)
            if (naFaixa(p, alvos[i].fbp, paginasDe(alvos[i]))) { toca = true; tocados[i] = 1; if (desenhada(p)) suja = true; }
    });
    if (!toca || !suja) return Nao;                              // sem alvo desenhado: o corte normal ja cuida
    if (e.dpsm != 0x00u || tocaTela) return Recusa;              // so CT32; nunca nas paginas mostradas
    // alturas atualizadas no laco: um alvo que cresceu antes conta com as paginas novas para os seguintes (como o GS)
    std::vector<uint32_t> alt(alvos.size());
    for (size_t i = 0; i < alvos.size(); ++i) alt[i] = alvos[i].altura;
    auto pags = [&](size_t i) { px21alvosplaca::Alvo a = alvos[i]; a.altura = alt[i]; return paginasDe(a); };
    for (size_t i = 0; i < alvos.size(); ++i) {
        if (!tocados[i]) continue;
        const px21alvosplaca::Alvo &t = alvos[i];
        const uint32_t base = t.fbp << 5, fbw = std::max<uint32_t>(t.fbw, 1u);
        if (t.psm != 0x00u || e.dbp < base || ((e.dbp - base) & 31u) || std::max<uint32_t>(e.dbw, 1u) != fbw) { out.clear(); return Recusa; }
        const uint32_t pg = (e.dbp - base) >> 5;
        if (pg % fbw) { out.clear(); return Recusa; }
        const uint32_t yo = pg / fbw * 32u;
        Alvo d; d.fbp = t.fbp; d.fbw = t.fbw; d.psm = t.psm; d.x = e.x; d.y = e.y + yo;
        uint32_t altura = alt[i];
        // V80mi/mj: passa da altura de um alvo de tela (largura >= 512): cresce ate cobrir (ate 512 linhas) se nao tomar paginas de outro
        if (e.x + e.w <= t.largura && e.y + yo + e.h > altura && t.fbw >= 8u && e.y + yo + e.h <= 512u && cobrirLigado) {
            const uint32_t nova = ((e.y + yo + e.h + 31u) / 32u) * 32u;
            const uint32_t ini = (t.fbp + pags(i)) % 512u;
            const uint32_t n = fbw * (nova / 32u) - pags(i);
            bool inv = false;
            for (size_t j = 0; j < alvos.size() && !inv; ++j) {
                if (j == i) continue;
                for (uint32_t k = 0; k < n && !inv; ++k) if (naFaixa((ini + k) % 512u, alvos[j].fbp, pags(j))) inv = true;
            }
            if (inv) { if (invadiria) ++*invadiria; }
            else { d.alturaNova = nova; altura = nova; alt[i] = nova; }
        }
        if (e.x + e.w > t.largura || e.y + yo + e.h > altura) { out.clear(); return Recusa; }
        out.push_back(d);
    }
    return out.empty() ? Nao : Direto;
}

struct Contas { uint64_t diretos = 0, recusas = 0, cresceu = 0, invadiria = 0, igualGs = 0, difGs = 0; int linhas = 0; };
inline Contas &contas() { static Contas c; return c; }

} // namespace px21envio
