// PX21 V81l (usuario 27/12/2026: "nao da para simplesmente corrigir o quadro em si?" ... "faz a correcao total"): MALHAS GUARDADAS.
//
// Medido na luta das mumias (33_03): ~37% do tempo da logica era montar as pecas do desenho, e a cada quadro cada peca tinha a lista de comandos do
// PS2 percorrida e os vertices convertidos de novo, mesmo no cenario parado. Agora a peca convertida fica guardada e so e refeita se a memoria de
// onde ela veio mudar (paginas vigiadas, px21_paginas.h; sem vigia, ex. Windows, compara os bytes: ainda muito menos que converter).
//  - Cenario: vertices prontos + caixa da peca (o teste "esta na tela?" usa os 8 cantos, nao os vertices).
//  - Personagens: as posicoes deformadas mudam a cada quadro e ficam FORA da comparacao; a pose fixa, os pesos e a lista de ossos ficam guardados e por
//    quadro so entram as matrizes dos ossos. Peca que perde a ligacao com os ossos rele as posicoes da RAM (igual ao caminho antigo).
//  - Peca que muda sempre (agua, rastro) deixa de ser guardada por 600 usos.
// PX21_MALHA_GUARDADA=0 volta ao caminho antigo. PX21_MALHA_CONFERIR=1 (diagnostico) faz os dois e compara byte a byte. Portavel, sem SIMD a mao.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>
#include "runtime/reescrita/px21_malha_ee.h"
#include "runtime/reescrita/px21_paginas.h"
#include "runtime/reescrita/px21_tempo_pc.h"
#include "runtime/reescrita/px21_skin_gpu.h"

namespace px21guardada {
using FixaPtr = std::shared_ptr<const px21gfx::FixoMalha>;
// PX21 V81n: peca com posicao inteira somada ao lugar do objeto; cada lugar fica pronto (ate 32 por peca)
inline FixaPtr deslocada(const FixaPtr &m, const uint32_t row[3]) {
    // PX21 V81r: os objetos aparecem na mesma ordem em todo quadro: a busca comeca logo depois do ultimo achado (quase sempre acerta de primeira)
    const uint32_t nd = uint32_t(m->deslocadas.size());
    for (uint32_t k = 0, i = m->vezDeslocada; k < nd; ++k, ++i) { if (i >= nd) i = 0; const auto &d = m->deslocadas[i]; if (d.row[0] == row[0] && d.row[1] == row[1] && d.row[2] == row[2]) { m->vezDeslocada = i + 1u; return d.m; } }
    auto n = std::make_shared<px21gfx::FixoMalha>(); n->b = m->b;
    for (size_t v = 0; v + 48u <= n->b.size(); v += 48u) for (size_t q = 0; q < 3u; ++q) { uint32_t w; std::memcpy(&w, n->b.data() + v + 4u * q, 4); w += row[q]; std::memcpy(n->b.data() + v + 4u * q, &w, 4); }
    if (m->deslocadas.size() >= 32u) m->deslocadas.clear();
    m->deslocadas.push_back({{row[0], row[1], row[2]}, n}); return n;
}
constexpr uint32_t kRam = 0x1FFFFFFu;
struct Contas { std::atomic<uint64_t> usos{0}, feitas{0}, conferidas{0}, diferentes{0}, bytes{0}; };
inline Contas &contas() { static Contas c; return c; }

// pedacos da RAM de onde um resultado veio
struct Trechos {
    std::vector<std::pair<uint32_t, uint32_t>> t; std::vector<uint8_t> copia; uint64_t soma = 0; bool vigiado = false;
    uint64_t somar(const uint8_t *ram) const { uint64_t s = 0; for (const auto &x : t) s += px21paginas::soma(ram + x.first, x.second); return s; }
    bool vigiar(const uint8_t *ram) const { bool v = true; for (const auto &x : t) v = px21paginas::dentro(ram + x.first, x.second) && px21paginas::vigiar(ram + x.first, x.second) && v; return v; }
    // chamar ANTES de ler os dados que o resultado usa (a vigia vem antes da leitura)
    void guardar(const uint8_t *ram) {
        std::sort(t.begin(), t.end()); std::vector<std::pair<uint32_t, uint32_t>> j; size_t n = 0;
        for (const auto &x : t) { if (!x.second) continue; if (!j.empty() && x.first <= j.back().first + j.back().second) j.back().second = std::max(j.back().second, x.first + x.second - j.back().first); else j.push_back(x); }
        t = std::move(j); vigiado = vigiar(ram); soma = vigiado ? somar(ram) : 0u;
        for (const auto &x : t) n += x.second;
        copia.clear(); copia.reserve(n); for (const auto &x : t) copia.insert(copia.end(), ram + x.first, ram + x.first + x.second);
    }
    bool igual(const uint8_t *ram) {
        if (vigiado) { bool p = true; for (const auto &x : t) p = p && px21paginas::todasVigiadas(ram + x.first, x.second); if (p && somar(ram) == soma) return true; }
        const bool v = vigiar(ram); const uint64_t s = v ? somar(ram) : 0u; const uint8_t *c = copia.data();
        for (const auto &x : t) { if (std::memcmp(ram + x.first, c, x.second) != 0) return false; c += x.second; }
        vigiado = v; soma = s; return true;
    }
};

// parte de um sublote de personagem que nao muda enquanto os pedacos do skinning forem os mesmos
struct PecaChave { uint32_t rest, n, local, usa, slot; int32_t vi[3]; bool operator==(const PecaChave &) const = default; };
struct Fixa {
    bool ok = false; std::vector<PecaChave> pecas; uint32_t nPal = 0; float plo[3] = {}, phi[3] = {}, wmin = 0, wmax = 0;
    std::vector<std::pair<uint8_t, uint8_t>> ossos; Trechos rest; FixaPtr crus; uint32_t trocas = 0, espera = 0;
};
struct Guardada { std::vector<px21malha::Sublote> subs; std::vector<Fixa> fixas; std::vector<uint8_t> viva; Trechos lidos; uint32_t usos = 0, falhas = 0, solta = 0; size_t bytes = 0; bool ok = false; };

// os pedacos do skinning que cobrem [ramPos, +12n), na mesma regra do prepararPlaca. 1 = todos; 0 = nenhum (peca sem ossos); -1 = so uma parte
inline int pedacos(const uint8_t *ram, uint32_t ramPos, uint32_t n, std::vector<PecaChave> &out, const px21skingpu::Paleta **pals, px21skinplaca::Info &info) {
    auto &s = px21skingpu::e(); const uint32_t a0 = ramPos & kRam; out.clear(); auto it = s.porPos.upper_bound(a0);
    if (it == s.porPos.begin()) return 0;
    --it; uint32_t k = 0;
    while (k < n && it != s.porPos.end()) {
        const uint32_t addr = a0 + 12u * k; const px21skingpu::Peca &pc = it->second;
        if (addr < it->first || (addr - it->first) % 12u) return -1;
        const uint32_t local = (addr - it->first) / 12u;
        if (local >= pc.n) { ++it; if (it == s.porPos.end() || it->first != addr) return k ? -1 : 0; continue; }
        if (!pc.pal || !px21skingpu::pecaAtual(ram, it->first, pc)) return -1;
        uint32_t slot = 0; while (slot < info.nPaletas && pals[slot] != pc.pal.get()) ++slot;
        if (slot == info.nPaletas) {
            if (slot >= px21skinplaca::kPaletasLote) return -1;
            pals[slot] = pc.pal.get(); info.paletas[slot] = std::shared_ptr<const std::vector<uint8_t>>(pc.pal, &pc.pal->linhas); ++info.nPaletas;
        }
        const uint32_t usa = std::min(pc.n - local, n - k); out.push_back({pc.restRam & kRam, pc.n, local, usa, slot, {pc.vi[0], pc.vi[1], pc.vi[2]}}); k += usa;
    }
    return k == n ? 1 : -1;
}
// depois de um prepararPlaca que deu certo: junta o que nao muda (as mesmas contas da 1a passada dele)
inline void montarFixa(const uint8_t *ram, const std::vector<PecaChave> &pecas, uint32_t nPal, const uint8_t *crus, uint32_t n, Fixa &f) {
    f.ok = false; f.pecas = pecas; f.nPal = nPal; f.ossos.clear(); f.rest.t.clear();
    for (const auto &p : pecas) { if (uint64_t(p.rest) + 32ull * p.n > kRam + 1ull) return; f.rest.t.push_back({p.rest, 32u * p.n}); }
    f.rest.guardar(ram);
    for (int c = 0; c < 3; ++c) { f.plo[c] = 1e30f; f.phi[c] = -1e30f; }
    f.wmin = 1e30f; f.wmax = -1e30f; bool usados[px21skinplaca::kPaletasLote][256] = {};
    for (const auto &p : pecas) {
        const uint8_t *r = ram + p.rest + 32u * p.local; int32_t o[3];
        if (!p.local) { o[0] = p.vi[0]; o[1] = p.vi[1]; o[2] = p.vi[2]; }
        else { uint32_t w; std::memcpy(&w, r - 20, 4); int16_t h[8]; std::memcpy(h, r - 16, 16); o[0] = int16_t(w & 0xFFFFu); o[1] = h[3]; o[2] = h[7]; }
        for (uint32_t i = 0; i < p.usa; ++i, r += 32) {
            float v[3]; std::memcpy(v, r, 12); uint32_t w; std::memcpy(&w, r + 12, 4); int16_t h[8]; std::memcpy(h, r + 16, 16);
            for (int c = 0; c < 3; ++c) { f.plo[c] = std::min(f.plo[c], v[c]); f.phi[c] = std::max(f.phi[c], v[c]); }
            const float ws = (float(h[4]) + float(h[5]) + float(h[6])) / 4096.0f; f.wmin = std::min(f.wmin, ws); f.wmax = std::max(f.wmax, ws);
            for (int c = 0; c < 3; ++c) usados[p.slot][uint32_t(o[c]) & 255u] = true;
            o[0] = int16_t(w & 0xFFFFu); o[1] = h[3]; o[2] = h[7];
        }
    }
    for (uint32_t s = 0; s < nPal; ++s) for (uint32_t b = 0; b < 256u; ++b) if (usados[s][b]) f.ossos.push_back({uint8_t(s), uint8_t(b)});
    auto m = std::make_shared<px21gfx::FixoMalha>(); m->b.assign(crus, crus + size_t(n) * 48u); f.crus = std::move(m); f.ok = true;
}
// 1 = vertices na pose fixa em 'crus' e 'saida' com os ossos deste quadro (igual ao prepararPlaca); 0 = peca sem ossos; -1 = ligada so em parte
inline int placa(const uint8_t *ram, const px21malha::Sublote &m, px21gfx::Vertices48 &crus, std::shared_ptr<const px21skinplaca::Info> &saida, Fixa &f) {
    thread_local std::vector<PecaChave> pecas; const px21skingpu::Paleta *pals[px21skinplaca::kPaletasLote] = {};
    auto info = std::make_shared<px21skinplaca::Info>();
    const int p = pedacos(ram, m.ramPos, m.vertices, pecas, pals, *info); if (p != 1) return p; // V81n: a mesma recusa do prepararPlaca, sem refazer
    const bool tem = !f.espera; if (f.espera) --f.espera;
    if (tem && f.ok && f.nPal == info->nPaletas && f.pecas == pecas && f.crus && f.crus->b.size() == size_t(m.vertices) * 48u && f.rest.igual(ram)) {
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; bool bom = true;
        for (const auto &o : f.ossos) {
            float l[4][4]; for (uint32_t r = 0; r < 4u; ++r) px21skingpu::linha(*pals[o.first], int32_t(o.second), r, l[r]);
            for (int c = 0; c < 3; ++c) {
                float a = l[3][c], z = l[3][c];
                for (int q = 0; q < 3; ++q) { const float x0 = l[q][c] * f.plo[q], x1 = l[q][c] * f.phi[q]; a += std::min(x0, x1); z += std::max(x0, x1); }
                lo[c] = std::min(lo[c], a); hi[c] = std::max(hi[c], z);
            }
        }
        for (int c = 0; c < 3; ++c) {
            const float g = 1e-4f * (std::fabs(lo[c]) + std::fabs(hi[c])) + 1e-3f;
            info->lo[c] = std::min(f.wmin * lo[c], f.wmax * lo[c]) - g; info->hi[c] = std::max(f.wmin * hi[c], f.wmax * hi[c]) + g;
            if (!(info->lo[c] > -1e8f && info->hi[c] < 1e8f)) bom = false;
        }
        if (bom) { crus.fixar(f.crus); saida = std::move(info); 
                   auto &C = px21skingpu::contasPlaca(); C.tentativas.fetch_add(1, std::memory_order_relaxed);  C.vertices.fetch_add(m.vertices, std::memory_order_relaxed); return 1; }
    }
    crus = px21gfx::reservaVertices().tirar(); crus.proprio().assign(m.crus.begin(), m.crus.end());
    if (!px21skingpu::prepararPlaca(ram, m.ramPos, m.ramAtr, m.vertices, crus.escrever(), saida)) return -1;
    
    if (tem) { montarFixa(ram, pecas, info->nPaletas, crus.data(), m.vertices, f); if (++f.trocas >= 16u) { f.trocas = 0; f.espera = 600u; f.ok = false; } } // muda sempre: nao vale guardar
    return 1;
}

inline void caixa(px21malha::Sublote &s) { // caixa dos vertices (inteiros: antes de somar a posicao do objeto)
    s.temCaixa = false; if (!s.vertices || s.crus.size() < size_t(s.vertices) * 48u) return;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (uint32_t v = 0; v < s.vertices; ++v) for (int c = 0; c < 3; ++c) {
        double x; if (s.posInteira) { int32_t i; std::memcpy(&i, s.crus.data() + 48u * v + 4 * c, 4); x = i; } else { float i; std::memcpy(&i, s.crus.data() + 48u * v + 4 * c, 4); x = double(i); }
        if (!(std::fabs(x) < 1e7)) return;
        lo[c] = std::min(lo[c], x); hi[c] = std::max(hi[c], x);
    }
    for (int c = 0; c < 3; ++c) { s.caixaLo[c] = lo[c]; s.caixaHi[c] = hi[c]; }
    s.temCaixa = true;
}
// a cadeia inteira convertida, sem os ossos; 'lidos' = de onde veio
inline bool lerCrua(const uint8_t *ram, uint32_t c, std::vector<px21malha::Sublote> &todos, std::vector<std::pair<uint32_t, uint32_t>> &lidos) {
    std::vector<px21malha::Sublote> subs; std::vector<uint8_t> tmp; todos.clear(); lidos.clear();
    const auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & kRam), 4); return v; };
    for (int j = 0; j < 256; ++j) {
        if (uint64_t(c) + 16u > kRam + 1ull) return false;
        const uint32_t clo = r32(c), cid = (clo >> 28) & 7u, cq = clo & 0xFFFFu, ca = r32(c + 4u) & kRam & ~15u;
        if (cid == 1u) {
            if (uint64_t(c) + 16u + cq * 16u > kRam + 1ull || !px21malha::lerBloco(ram + c, size_t(kRam + 1u - c), subs)) return false;
            for (auto &s : subs) { if (s.ofsPos != ~0u) s.ramPos = c + s.ofsPos; if (s.ofsAtr != ~0u) s.ramAtr = c + s.ofsAtr; }
            lidos.push_back({c, 16u + cq * 16u}); c += 16u + cq * 16u;
        } else if (cid == 3u) {
            if (!cq || uint64_t(ca) + cq * 16u > kRam + 1ull) return false;
            tmp.assign(16u + size_t(cq) * 16u, 0u); std::memcpy(tmp.data(), ram + c, 16u); std::memcpy(tmp.data() + 16u, ram + ca, size_t(cq) * 16u);
            const uint32_t cnt = cq | 0x10000000u; std::memcpy(tmp.data(), &cnt, 4u);
            if (!px21malha::lerBloco(tmp.data(), tmp.size(), subs)) return false;
            for (auto &s : subs) { if (s.ofsPos != ~0u && s.ofsPos >= 16u) s.ramPos = ca + s.ofsPos - 16u; if (s.ofsAtr != ~0u && s.ofsAtr >= 16u) s.ramAtr = ca + s.ofsAtr - 16u; }
            lidos.push_back({c, 16u}); lidos.push_back({ca, cq * 16u}); c += 16u;
        } else { lidos.push_back({c, 16u}); return cid == 6u && !todos.empty(); }
        for (auto &s : subs) todos.push_back(std::move(s));
    }
    return false;
}
inline void copiarSem(const px21malha::Sublote &a, px21malha::Sublote &b) { // tudo menos os vertices
    std::memcpy(b.cabecalho, a.cabecalho, 16); b.vertices = a.vertices; b.posInteira = a.posInteira; b.atributoCor = a.atributoCor; b.uvEscalar = a.uvEscalar; b.mscal = a.mscal;
    b.ofsPos = a.ofsPos; b.ofsAtr = a.ofsAtr; b.ramPos = a.ramPos; b.ramAtr = a.ramAtr; b.temCaixa = a.temCaixa;
    for (int c = 0; c < 3; ++c) { b.caixaLo[c] = a.caixaLo[c]; b.caixaHi[c] = a.caixaHi[c]; }
}
// entrega os sublotes deste quadro a partir da malha guardada. 'novos' = quais estao presos aos ossos agora
// V81r: 'row' (posicao inteira do objeto) = ja entrega a peca no lugar certo, sem passar pela original
inline void entregar(const uint8_t *ram, Guardada &g, std::vector<px21malha::Sublote> &todos, std::vector<uint8_t> *novos, const uint32_t *row = nullptr) {
    todos.clear(); todos.reserve(g.subs.size());
    for (size_t i = 0; i < g.subs.size(); ++i) {
        const px21malha::Sublote &m = g.subs[i]; todos.emplace_back(); px21malha::Sublote &s = todos.back(); copiarSem(m, s);
        if (row && m.posInteira && m.crus.fixa()) { s.crus.fixar(deslocada(m.crus.fixa(), row)); s.deslocada = true; continue; } // V81r (peca com posicao inteira nao tem osso)
        const bool podeOsso = m.ramPos != ~0u && !m.posInteira;
        int osso = -1;
        if (podeOsso && px21skingpu::placa() && m.ramAtr != ~0u) {
            osso = placa(ram, m, s.crus, s.skin, g.fixas[i]); if (osso == 1) { s.temCaixa = false; if (novos) (*novos)[i] = 1u; continue; }
        }
        s.crus.fixar(m.crus.fixa()); // V81n: so a referencia
        if (!podeOsso) continue;
        if (g.viva[i]) { // as posicoes guardadas sao de outro quadro: rele (como o leitor: V3-32 com w = 0 e V3-8 com sinal)
            for (uint32_t v = 0; v < m.vertices; ++v) {
                uint8_t *q = s.crus.escrever() + 48u * v; std::memcpy(q, ram + ((m.ramPos + 12u * v) & kRam), 12); std::memset(q + 12, 0, 4);
                if (m.ramAtr != ~0u) for (uint32_t c = 0; c < 3u; ++c) { const int32_t x = int8_t(ram[(m.ramAtr + 3u * v + c) & kRam]); std::memcpy(q + 32u + 4u * c, &x, 4); }
            }
            s.temCaixa = false; 
        }
        if (osso != 0 && px21skingpu::substituir(ram, m.ramPos, m.ramAtr == ~0u ? 0u : m.ramAtr, m.vertices, s.crus.escrever())) s.temCaixa = false;
    }
}
inline void semOsso(std::vector<std::pair<uint32_t, uint32_t>> &t, uint32_t ini, uint32_t n) { // tira [ini, +n) da lista
    std::vector<std::pair<uint32_t, uint32_t>> o; const uint32_t fim = ini + n;
    for (const auto &x : t) { const uint32_t a = x.first, b = x.first + x.second; if (fim <= a || ini >= b) { o.push_back(x); continue; } if (ini > a) o.push_back({a, ini - a}); if (fim < b) o.push_back({fim, b - fim}); }
    t = std::move(o);
}
// 1 = entregue; 0 = a cadeia nao e entendida; -1 = use o caminho antigo
inline int ler(const uint8_t *ram, uint32_t c, std::vector<px21malha::Sublote> &todos, const uint32_t *row = nullptr) {
    struct Atalho { uint32_t c = ~0u; Guardada *g = nullptr; }; // V81r: caminho curto ate a peca (os nos do mapa nao mudam de lugar)
    struct Tudo { std::unordered_map<uint32_t, Guardada> m; size_t bytes = 0; Atalho at[4096]; }; static thread_local std::unique_ptr<Tudo> T; if (!T) T = std::make_unique<Tudo>();
    Contas &K = contas(); K.usos.fetch_add(1, std::memory_order_relaxed);
    static std::atomic<int64_t> prox{0}; if (const int64_t t = px21relogio::segundos(); t >= prox.load(std::memory_order_relaxed)) { prox.store(t + 10, std::memory_order_relaxed);
        }
    if (T->bytes > (96u << 20) || T->m.size() > 32768u) { T->m.clear(); T->bytes = 0; for (auto &a : T->at) a = Atalho{}; }
    Atalho &at = T->at[((c >> 4) ^ (c >> 16)) & 4095u]; if (at.c != c) { at.g = &T->m[c]; at.c = c; }
    Guardada &g = *at.g;
    if (g.solta) { if (!--g.solta) g.usos = g.falhas = 0;  return -1; }
    ++g.usos;
    if (g.ok && g.lidos.igual(ram)) { entregar(ram, g, todos, nullptr, row); return 1; }
    if (g.ok && ++g.falhas >= 8u && g.falhas * 2u > g.usos) { T->bytes -= g.bytes; g = Guardada{}; g.solta = 600u; return -1; }
    K.feitas.fetch_add(1, std::memory_order_relaxed); T->bytes -= g.bytes; g.bytes = 0; g.ok = false;
    std::vector<std::pair<uint32_t, uint32_t>> lidos; if (!lerCrua(ram, c, g.subs, lidos)) { at = Atalho{}; T->m.erase(c); return -1; } // o antigo da o motivo
    const size_t n = g.subs.size(); g.fixas.assign(n, Fixa{}); g.viva.assign(n, 0u); for (auto &s : g.subs) { caixa(s); auto m = std::make_shared<px21gfx::FixoMalha>(); m->b.assign(s.crus.begin(), s.crus.end()); s.crus.fixar(std::move(m)); }
    std::vector<uint8_t> osso(n, 0u); entregar(ram, g, todos, &osso, row);
    for (size_t i = 0; i < n; ++i) { const auto &s = g.subs[i]; if (!osso[i]) continue; g.viva[i] = 1u; semOsso(lidos, s.ramPos, 12u * s.vertices); semOsso(lidos, s.ramAtr, 3u * s.vertices); }
    g.lidos.t = std::move(lidos); g.lidos.guardar(ram); g.ok = true; g.bytes = g.lidos.copia.size() + sizeof(Guardada);
    for (size_t i = 0; i < n; ++i) g.bytes += g.subs[i].crus.size() + (g.fixas[i].crus ? g.fixas[i].crus->b.size() : 0u) + g.fixas[i].rest.copia.capacity() + sizeof(px21malha::Sublote) + sizeof(Fixa);
    T->bytes += g.bytes; return 1;
}
inline void conferir(uint32_t c, const std::vector<px21malha::Sublote> &a, const std::vector<px21malha::Sublote> &b) { // a = guardada, b = antiga
    contas().conferidas.fetch_add(1, std::memory_order_relaxed); const char *onde = a.size() != b.size() ? "quantidade" : nullptr; size_t i = 0;
    for (; !onde && i < a.size(); ++i) { const auto &x = a[i], &y = b[i];
        if (x.vertices != y.vertices || x.mscal != y.mscal || x.posInteira != y.posInteira || x.atributoCor != y.atributoCor || x.uvEscalar != y.uvEscalar || x.ramPos != y.ramPos || x.ramAtr != y.ramAtr || std::memcmp(x.cabecalho, y.cabecalho, 16)) onde = "campos";
        else if (!(x.crus == y.crus)) onde = "vertices";
        else if (bool(x.skin) != bool(y.skin)) onde = "ligacao com os ossos";
        else if (x.skin && (x.skin->nPaletas != y.skin->nPaletas || std::memcmp(x.skin->lo, y.skin->lo, 12) || std::memcmp(x.skin->hi, y.skin->hi, 12))) onde = "caixa dos ossos";
        else if (x.skin) for (uint32_t p = 0; p < x.skin->nPaletas; ++p) if (x.skin->paletas[p].get() != y.skin->paletas[p].get()) onde = "matrizes"; }
    if (onde) contas().diferentes.fetch_add(1, std::memory_order_relaxed);
}
} // namespace px21guardada
