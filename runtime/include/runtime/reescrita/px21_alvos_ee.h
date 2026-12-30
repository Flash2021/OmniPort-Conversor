// PX21 V80lx (item 6, b3: alvos fora do GS nativo, 1a parte): MAPA DE ALVOS DO LADO DO EE.
// Hoje "esta textura le um alvo?" e "qual alvo tem esta pagina?" sao respondidos pelas paginas sujas/desatualizadas do GS nativo
// (Target::dirty/stale/pages). Este mapa responde o mesmo so com o que o lado do EE fez, na ordem do quadro:
//  - desenho de um comando do EE (Destino::desenhar) ou de um lote de modelo (estado do EE, V80lq) num alvo -> as paginas do
//    retangulo passam a ser desse alvo;
//  - envio de textura (IMAGE do EE, BITBLTBUF/TRXREG) -> as paginas do retangulo deixam de ser de alvo (o dado e o do envio).
// Contas de pagina: a mesma geometria de memoria do PS2 (pagina 8 KiB: 64x32 em 32 bits, 64x64 em 16 bits, 128x64 em 8 bits,
// 128x128 em 4 bits; largura em unidades de 64 pixels). Nada aqui le o GS. A V80lx compara com o GS nativo (contadores) e, com
// PX21_ALVOS_EE=1 (desligada por padrao), usa a resposta do mapa no lugar da do GS (paleta do alvo V80kv e textura de modelo).
// Portavel (so C++17; sem SIMD).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <algorithm>
#include <atomic>
#include <bitset>  // V80mg
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace px21alvosee {

constexpr uint32_t kPaginas = 512u; // 4 MiB / 8 KiB


struct Dono { uint16_t fbp = 0; uint8_t fbw = 0, psm = 0; bool ok = false; };
struct Mapa {
    std::mutex mx;
    Dono pag[kPaginas];
    std::bitset<kPaginas> comDado; // V80mg: pagina que ja recebeu desenho ou envio (mesmo parcial); as outras sao memoria zerada
    std::atomic<uint64_t> desenhos{0}, envios{0};
    // conferencia com o GS nativo: [0] alvo da pagina (V80kv), [1] textura de modelo le alvo (doAlvo)
    std::atomic<uint64_t> igual[2] = {}, eeSimGsNao[2] = {}, eeNaoGsSim[2] = {}, outroAlvo[2] = {};
    
    // PX21 V80ms: o envio limpa as paginas ANTES de o GS/renderizador decidir se ele vai direto ao alvo (TRXDIR e marcado aqui e so
    // depois chega o BeginTransfer). Guarda o dono de antes das paginas que o ultimo envio limpou, para a decisao (V80mq).
    std::bitset<kPaginas> limpasUltimoEnvio;
    Dono antesDoEnvio[kPaginas];
    uint64_t ultimoDesenho[3] = {~0ull, ~0ull, ~0ull}; // V80ym: ultimo desenhou() (alvo + retangulo); apagado por enviou()
       // V80ym
};
inline Mapa &mapa() { static Mapa m; return m; }

// tamanho da pagina (pixels) pelo formato
inline void tamPagina(uint32_t psm, uint32_t &pw, uint32_t &ph) {
    switch (psm & 0x3Fu) {
    case 0x02u: case 0x0Au: case 0x32u: case 0x3Au: pw = 64; ph = 64; break;   // CT16/CT16S/Z16/Z16S
    case 0x13u: case 0x1Bu: pw = 128; ph = 64; break;                            // T8/T8H
    case 0x14u: case 0x24u: case 0x2Cu: pw = 128; ph = 128; break;               // T4/T4HL/T4HH
    default: pw = 64; ph = 32; break;                                            // CT32/CT24/Z32/Z24
    }
}
// chama f(pagina) para cada pagina do retangulo (inclusivo) de um buffer em bp (blocos de 256 bytes), largura bw (x64 pixels)
template <class F> inline void paraCadaPagina(uint32_t bp, uint32_t bw, uint32_t psm, int x0, int y0, int x1, int y1, F &&f) {
    if (x1 < x0 || y1 < y0 || x0 < 0 || y0 < 0) return;
    uint32_t pw, ph; tamPagina(psm, pw, ph);
    const uint32_t porLinha = std::max<uint32_t>(1u, (std::max<uint32_t>(bw, 1u) * 64u) / pw);
    const uint32_t base = bp >> 5;
    const uint32_t c0 = uint32_t(x0) / pw, c1 = uint32_t(x1) / pw, l0 = uint32_t(y0) / ph, l1 = uint32_t(y1) / ph;
    if ((c1 - c0 + 1u) * (l1 - l0 + 1u) > 4096u) return; // retangulo absurdo: nao mexe
    for (uint32_t l = l0; l <= l1; ++l)
        for (uint32_t c = c0; c <= std::min(c1, porLinha - 1u); ++c) f((base + l * porLinha + c) % kPaginas); // colunas fora da largura: fora do buffer
}

// desenho num alvo (fbp em paginas, fbw x64, psm), retangulo em pixels
inline void desenhou(uint32_t fbp, uint32_t fbw, uint32_t psm, int x0, int y0, int x1, int y1) {
    Mapa &M = mapa();
    std::lock_guard<std::mutex> lk(M.mx);
    M.desenhos.fetch_add(1, std::memory_order_relaxed);
    { // V80ym: mesmo alvo e mesmo retangulo do ultimo, sem envio no meio: as paginas ja estao assim
      const uint64_t k0 = uint64_t(fbp & 0xFFFFu) | (uint64_t(fbw & 0xFFu) << 16) | (uint64_t(psm & 0xFFu) << 24) | (uint64_t(uint32_t(x0)) << 32);
      const uint64_t k1 = uint64_t(uint32_t(y0)) | (uint64_t(uint32_t(x1)) << 32), k2 = uint64_t(uint32_t(y1));
      if (M.ultimoDesenho[0] == k0 && M.ultimoDesenho[1] == k1 && M.ultimoDesenho[2] == k2) {  return; }
      M.ultimoDesenho[0] = k0; M.ultimoDesenho[1] = k1; M.ultimoDesenho[2] = k2; }
    paraCadaPagina(fbp << 5, fbw, psm, x0, y0, x1, y1, [&](uint32_t p) {
        Dono &d = M.pag[p]; d.fbp = uint16_t(fbp); d.fbw = uint8_t(std::max<uint32_t>(fbw, 1u)); d.psm = uint8_t(psm); d.ok = true; M.comDado.set(p); }); // V80mg
}
// PX21 V80mg: desenho pelo caminho antigo do GS (submit): so marca que as paginas tem dado (o dono continua o do mapa)
inline void marcarDado(uint32_t fbp, uint32_t fbw, uint32_t psm, int x0, int y0, int x1, int y1) {
    Mapa &M = mapa();
    std::lock_guard<std::mutex> lk(M.mx);
    paraCadaPagina(fbp << 5, fbw, psm, x0, y0, x1, y1, [&](uint32_t p) { M.comDado.set(p); });
}
// envio de textura (host -> memoria, ou copia memoria -> memoria): as paginas cobertas deixam de ser de alvo
inline void enviou(uint32_t dbp, uint32_t dbw, uint32_t dpsm, int x, int y, uint32_t w, uint32_t h) {
    if (!w || !h) return;
    Mapa &M = mapa();
    std::lock_guard<std::mutex> lk(M.mx);
    M.envios.fetch_add(1, std::memory_order_relaxed);
    M.ultimoDesenho[0] = M.ultimoDesenho[1] = M.ultimoDesenho[2] = ~0ull; // V80ym
    paraCadaPagina(dbp, dbw, dpsm, x, y, x + int(w) - 1, y + int(h) - 1, [&](uint32_t p) { M.comDado.set(p); }); // V80mg: toda pagina tocada (parcial tambem)
    // so paginas INTEIRAS cobertas pelo envio deixam de ser do alvo (envio parcial numa pagina de alvo mistura os dois: fica o alvo)
    uint32_t pw, ph; tamPagina(dpsm, pw, ph);
    const int ax0 = int((uint32_t(x) + pw - 1u) / pw * pw), ay0 = int((uint32_t(y) + ph - 1u) / ph * ph);
    const int ax1 = int((uint32_t(x) + w) / pw * pw) - 1, ay1 = int((uint32_t(y) + h) / ph * ph) - 1;
    M.limpasUltimoEnvio.reset(); // V80ms
    paraCadaPagina(dbp, dbw, dpsm, ax0, ay0, ax1, ay1, [&](uint32_t p) { if (M.pag[p].ok) { M.limpasUltimoEnvio.set(p); M.antesDoEnvio[p] = M.pag[p]; M.pag[p].ok = false;  } });
}
// PX21 V80nx: a pagina ja recebeu desenho, limpeza ou envio? (sem a VRAM imitada: "pagina zerada" do renderizador)
inline bool paginaComDado(uint32_t p) { Mapa &M = mapa(); std::lock_guard<std::mutex> lk(M.mx); return M.comDado.test(p % kPaginas); }
inline bool alvoDaPagina(uint32_t p, Dono &out) {
    Mapa &M = mapa();
    std::lock_guard<std::mutex> lk(M.mx);
    out = M.pag[p % kPaginas];
    return out.ok;
}
// PX21 V80ms: dono da pagina como estava ANTES do ultimo envio (se o envio a limpou); senao o de agora
inline bool alvoDaPaginaAntesDoEnvio(uint32_t p, Dono &out) {
    Mapa &M = mapa();
    std::lock_guard<std::mutex> lk(M.mx);
    p %= kPaginas;
    out = M.limpasUltimoEnvio.test(p) ? M.antesDoEnvio[p] : M.pag[p];
    return out.ok;
}
// algum alvo de cor tem alguma das paginas lidas pela textura? (bitset de paginas do GS nativo: so leitura de bits)
template <class Paginas> inline bool texturaLeAlvo(const Paginas &pags) {
    Mapa &M = mapa();
    std::lock_guard<std::mutex> lk(M.mx);
    for (uint32_t p = 0; p < kPaginas && p < pags.size(); ++p) if (pags.test(p) && M.pag[p].ok) return true;
    return false;
}
// conferencia (qual: 0 alvo da pagina, 1 textura de modelo)
inline void conferir(int qual, bool ee, bool gs, bool mesmoAlvo, uint32_t info) {
    Mapa &M = mapa();
    if (ee == gs && (!ee || mesmoAlvo)) { M.igual[qual].fetch_add(1, std::memory_order_relaxed); return; }
    if (ee && gs) M.outroAlvo[qual].fetch_add(1, std::memory_order_relaxed);
    else if (ee) M.eeSimGsNao[qual].fetch_add(1, std::memory_order_relaxed);
    else M.eeNaoGsSim[qual].fetch_add(1, std::memory_order_relaxed);
}

} // namespace px21alvosee
