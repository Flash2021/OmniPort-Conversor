// PX21 V80nx (etapa 5f, 8i parte 2, GS fora): o renderizador SEM a reserva do GS nativo e o GS sem paletas nem envios.
//  - ReservaPc: os ganchos do executor das ordens do EE (px21destino::Reserva) so com a LOJA de alvos (px21alvosplaca: criar,
//    crescer, despejar, profundidade) e o MAPA de alvos do EE (px21alvosee: dono e "pagina com dado"). Sem espelho de paginas,
//    sem VRAM imitada, sem subir paginas velhas (nada mais escreve a VRAM imitada no jogo: teste 121232).
//  - Envios: o leitor do GIF nao manda mais LoadClut/BeginTransfer/UploadImage ao GS (as paletas e os bytes ficam na loja de
//    envios do PC). O unico envio que precisa ir a placa e o que cai em alvo desenhado (a CG: 640x448 CT32 no fbp 220): a mesma
//    decisao de antes (px21envio::decidir com a loja de alvos e o mapa do EE de antes do envio) e as linhas vao direto para a
//    textura do alvo a medida que chegam (EnvioDireto).
// PX21_SEM_GS=0 volta ao GS nativo como reserva. Portavel: so C++17 + px21gfx::Gravador.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#include "runtime/reescrita/px21_destino_render.h"
#include "runtime/reescrita/px21_alvos_placa.h"
#include "runtime/reescrita/px21_alvos_ee.h"
#include "runtime/reescrita/px21_envio_render.h"
#include "runtime/reescrita/px21_loja_envios.h"

namespace px21semgs {


struct Contas { std::atomic<uint64_t> desenhos{0}, criados{0}, crescidos{0}, despejados{0}, paletasPuladas{0}, copias{0}; };
inline Contas &contas() { static Contas c; return c; }

// V80us: a ReservaPc (PX21_SEM_GS=1) saiu: deixava cenario e modelos pretos (sonda de 13/12) e a reserva do renderizador ja so usa a loja.

// Envio que cai em alvo desenhado (a CG): direto na textura do alvo, linha a linha, como o envio direto do GS (V80jt/V80mq).
struct EnvioDireto {
    bool ativo = false;
    uint32_t rrw = 0, rrh = 0, linhasFeitas = 0;
    std::vector<uint8_t> bytes;
    struct Destino { uint32_t fbp, fbw, psm, x, y; };
    std::vector<Destino> alvos;
};
inline EnvioDireto &envio() { static EnvioDireto e; return e; }
inline px21gfx::Gravador *placa() {
    px21quadro::Destino *d = px21quadro::estado().destino.load(std::memory_order_acquire);
    return d ? d->placa() : nullptr;
}
// comeco do envio do EE (direcao 0): decide se vai direto em alvo(s)
inline void comecarEnvio(uint32_t dbp, uint32_t dbw, uint32_t dpsm, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    EnvioDireto &E = envio();
    E.ativo = false; E.alvos.clear(); E.bytes.clear(); E.linhasFeitas = 0;
    px21gfx::Gravador *dev = placa();
    if (!dev || !w || !h) return;
    px21envio::Envio e; e.dbp = dbp; e.dbw = dbw; e.dpsm = dpsm; e.x = x; e.y = y; e.w = w; e.h = h;
    std::vector<px21alvosplaca::Alvo> la;
    px21alvosplaca::loja().paraCada([&](const px21alvosplaca::Alvo &a) { la.push_back(a); });
    std::sort(la.begin(), la.end(), [](const px21alvosplaca::Alvo &a, const px21alvosplaca::Alvo &b) { return a.ordem < b.ordem; });
    auto desEe = [&](uint32_t pg) { px21alvosee::Dono d; return px21alvosee::alvoDaPaginaAntesDoEnvio(pg, d); };
    std::vector<px21envio::Alvo> os; uint32_t inv = 0;
    const auto r = px21envio::decidir(e, la, desEe, false, true, os, &inv);
    if (r == px21envio::Nao) return;
    if (r == px21envio::Recusa || dpsm != 0x00u) {  return; }
    for (const auto &d : os) {
        if (d.alturaNova) { px21gfx::TextureId c = 0, z = 0; px21alvosplaca::loja().crescer(*dev, d.fbp, std::max<uint32_t>(d.fbw, 1u), d.psm, d.alturaNova, c, z); contas().crescidos.fetch_add(1, std::memory_order_relaxed); }
        E.alvos.push_back({d.fbp, std::max<uint32_t>(d.fbw, 1u), d.psm, d.x, d.y});
    }
    if (E.alvos.empty()) return;
    E.ativo = true; E.rrw = w; E.rrh = h;
    
}
// dados do envio (pedacos do IMAGE): as linhas completas vao para a textura de cada alvo
inline void dadosEnvio(const uint8_t *d, uint32_t n) {
    EnvioDireto &E = envio();
    if (!E.ativo) return;
    px21gfx::Gravador *dev = placa();
    if (!dev) { E.ativo = false; return; }
    E.bytes.insert(E.bytes.end(), d, d + n);
    const uint32_t linhas = std::min<uint32_t>(E.rrh, uint32_t(E.bytes.size() / (size_t(E.rrw) * 4u)));
    if (linhas <= E.linhasFeitas) return;
    const uint32_t y0 = E.linhasFeitas, k = linhas - y0;
    for (const auto &a : E.alvos) {
        px21alvosplaca::Alvo la;
        if (!px21alvosplaca::loja().achar(a.fbp, a.fbw, a.psm, la) || !la.cor) continue;
        std::vector<uint32_t> px(size_t(E.rrw) * k);
        std::memcpy(px.data(), E.bytes.data() + size_t(y0) * E.rrw * 4u, px.size() * 4u);
        dev->writeTexture(la.cor, int32_t(a.x), int32_t(a.y + y0), E.rrw, k, std::move(px), la.escala);
        px21alvosee::desenhou(a.fbp, a.fbw, a.psm, int(a.x), int(a.y + y0), int(a.x + E.rrw) - 1, int(a.y + y0 + k) - 1);
    }
    E.linhasFeitas = linhas;
    
    if (linhas >= E.rrh) { E.ativo = false; E.bytes.clear(); E.bytes.shrink_to_fit(); }
}

} // namespace px21semgs
