// PX21 V80ng (item 8, parte 3: GS fora de verdade): LOJA DE ENVIOS DO LADO DO PC.
// O EE manda texturas e paletas como envios (BITBLTBUF/TRXPOS/TRXREG + TRXDIR 0 + IMAGE). Hoje o GS nativo os guarda com mapas
// de blocos de 2 KB (imitando a VRAM bloco a bloco). Aqui cada envio fica guardado como o EE o mandou: endereco (dbp), largura
// (dbw), formato, retangulo e os bytes. Um envio mais novo nas mesmas paginas tira o velho (inteiro dentro do novo, mesmo lugar e
// formato) ou o marca como "coberto" (nao serve mais para leitura simples). A paleta de um TEX0 e a do envio simples mais novo no
// cbp (mesmo formato, comeco em 0,0, cobrindo 16x16 ou 8x2), como a regra V80jr do GS.
// Nesta parte so CONFERE: a cada paleta que o GS acha no envio guardado dele, a da loja e comparada cor a cor (amostra); e os casos
// em que so um dos dois acha. Na proxima, os leitores pedem a paleta e a textura a loja e o GS deixa de guardar envios.
// PX21_LOJA_ENVIOS=1 liga (padrao desligado). Portavel: so C++17.
#pragma once
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <memory>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace px21lojaenvios {

// PX21_LOJA_ENVIOS: 1 = so confere (V80ng); 2 (V80nh) = a paleta vem da loja e o GS nao guarda os envios que nao caem em alvo

// formatos (os mesmos numeros do GS)
constexpr uint32_t kCT32 = 0x00, kCT24 = 0x01, kCT16 = 0x02, kCT16S = 0x0A, kT8 = 0x13, kT4 = 0x14;
inline uint32_t bitsPorPixel(uint32_t psm) {
    switch (psm) { case kCT32: case 0x30: return 32; case kCT24: case 0x31: return 24; case kCT16: case kCT16S: case 0x32: case 0x3A: return 16;
                   case kT8: case 0x1B: return 8; case kT4: case 0x24: case 0x2C: return 4; default: return 32; }
}
// pagina (8 KiB) de cada formato, em pixels (a mesma conta de endereco do GS)
inline void pagina(uint32_t psm, uint32_t &w, uint32_t &h) {
    if (psm == kCT16 || psm == kCT16S || psm == 0x32 || psm == 0x3A) { w = 64; h = 64; }
    else if (psm == kT8) { w = 128; h = 64; }
    else if (psm == kT4) { w = 128; h = 128; }
    else { w = 64; h = 32; }
}
// paginas que um retangulo toca (inclui a seguinte quando o endereco nao comeca no inicio de uma pagina)
template <class F> inline void paraCadaPagina(uint32_t bp, uint32_t bw, uint32_t psm, uint32_t x, uint32_t y, uint32_t w, uint32_t h, F &&f) {
    if (!w || !h) return;
    uint32_t pw, ph; pagina(psm, pw, ph);
    const uint32_t stride = std::max<uint32_t>(1u, (std::max<uint32_t>(bw, 1u) * 64u) / pw), base = bp >> 5;
    const bool desalinhado = (bp & 31u) != 0u;
    for (uint32_t py = y / ph; py <= (y + h - 1u) / ph; ++py)
        for (uint32_t px = x / pw; px <= (x + w - 1u) / pw; ++px) {
            const uint32_t p = base + py * stride + px;
            f(p % 512u);
            if (desalinhado) f((p + 1u) % 512u);
        }
}

struct Envio {
    uint64_t serial = 0;
    uint32_t dbp = 0, dbw = 0, dpsm = 0, x = 0, y = 0, w = 0, h = 0;
    std::vector<uint8_t> bytes;
    size_t esperado = 0;
    bool coberto = false;
    uint64_t visita = 0; // V80nh: ultima busca que ja olhou este envio (sem ordenar listas)
    // envio que comeca em (0,0): ocupa uma FAIXA continua de blocos de 256 bytes [b0, b0+nb) a partir do dbp (as regioes a partir
    // da origem sao continuas na ordem de blocos do GS); os outros so sao comparados por pagina
    bool faixa = false; uint32_t b0 = 0, nb = 0;
    std::shared_ptr<const std::vector<uint8_t>> foto; uint64_t fnv = 0; // V80ny: bytes do envio completo, compartilhados, e o FNV-1a deles
};
// V80to: envio que chegou por referencia: 'foto' (a copia do EE) E os bytes; 'bytes' fica vazio
inline const std::vector<uint8_t> &dadosDe(const Envio &e) { return e.bytes.empty() && e.foto ? *e.foto : e.bytes; }
inline bool faixasCruzam(uint32_t a0, uint32_t an, uint32_t c0, uint32_t cn) {
    for (int k = -1; k <= 1; ++k) { const int64_t d = int64_t(c0) + int64_t(k) * 16384 - int64_t(a0); if (d < int64_t(an) && -d < int64_t(cn)) return true; }
    return false;
}
// dois envios se sobrepoem? (faixa x faixa pela faixa; senao, por estarem na mesma pagina: sim)
inline bool cruzam(const Envio &a, const Envio &b) { return (a.faixa && b.faixa) ? faixasCruzam(a.b0, a.nb, b.b0, b.nb) : true; }

struct Loja {
    std::mutex mx;
    std::unordered_map<uint64_t, Envio> envios;
    std::vector<std::vector<uint64_t>> porPagina = std::vector<std::vector<uint64_t>>(512);
    uint64_t serial = 0, atual = 0, visitas = 0;
    uint64_t palUsadas = 0, palSemLoja = 0, guardadosPulados = 0; // V80nh
    uint64_t bytesGuardados = 0, substituidos = 0, cobertos = 0;
    // conferencia das paletas
    uint64_t palConferidas = 0, soGs = 0, soLoja = 0, ambosSem = 0;
    unsigned mostradas = 0;
};
inline Loja &loja() { static Loja l; return l; }

inline void tirar(Loja &L, uint64_t id) {
    auto it = L.envios.find(id);
    if (it == L.envios.end()) return;
    const Envio &e = it->second;
    paraCadaPagina(e.dbp, e.dbw, e.dpsm, e.x, e.y, e.w, e.h, [&](uint32_t p) {
        auto &v = L.porPagina[p]; v.erase(std::remove(v.begin(), v.end(), id), v.end()); });
    L.bytesGuardados -= std::min<uint64_t>(L.bytesGuardados, dadosDe(e).size());
    L.envios.erase(it);
}

// TRXDIR 0 (EE -> memoria): comeca um envio
inline void comecar(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg) {
    Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
    Envio n;
    n.serial = ++L.serial;
    n.dbp = uint32_t((bitbltbuf >> 32) & 0x3FFF); n.dbw = uint32_t((bitbltbuf >> 48) & 0x3F); n.dpsm = uint32_t((bitbltbuf >> 56) & 0x3F);
    n.x = uint32_t((trxpos >> 32) & 0x7FF); n.y = uint32_t((trxpos >> 48) & 0x7FF);
    n.w = uint32_t(trxreg & 0xFFF); n.h = uint32_t((trxreg >> 32) & 0xFFF);
    n.esperado = (size_t(n.w) * n.h * bitsPorPixel(n.dpsm) + 7u) / 8u;
    n.faixa = n.x == 0u && n.y == 0u; n.b0 = n.dbp; n.nb = uint32_t((n.esperado + 255u) / 256u);
    // envios velhos nas mesmas paginas: inteiro dentro do novo (mesmo lugar e formato) sai; senao fica "coberto"
    // V80nh: sem ordenar (marca de visita); o envio coberto sai da loja (nao serve mais para leitura simples): listas curtas
    static thread_local std::vector<uint64_t> velhos; velhos.clear();
    const uint64_t vis = ++L.visitas;
    paraCadaPagina(n.dbp, n.dbw, n.dpsm, n.x, n.y, n.w, n.h, [&](uint32_t p) {
        for (uint64_t id : L.porPagina[p]) {
            auto it = L.envios.find(id);
            if (it == L.envios.end() || it->second.visita == vis) continue;
            it->second.visita = vis;
            const Envio &v = it->second;
            const bool dentro = v.dbp == n.dbp && v.dbw == n.dbw && v.dpsm == n.dpsm && v.x >= n.x && v.y >= n.y && v.x + v.w <= n.x + n.w && v.y + v.h <= n.y + n.h;
            if (!dentro && !cruzam(v, n)) continue; // mesma pagina, outro lugar dela
            if (dentro) ++L.substituidos; else ++L.cobertos;
            velhos.push_back(id);
        }
    });
    for (uint64_t id : velhos) tirar(L, id);
    const uint64_t id = n.serial;
    paraCadaPagina(n.dbp, n.dbw, n.dpsm, n.x, n.y, n.w, n.h, [&](uint32_t p) { L.porPagina[p].push_back(id); });
    L.envios.emplace(id, std::move(n));
    L.atual = id;
    
    // teto de memoria: os mais velhos saem
    while (L.bytesGuardados > px21memoria::bytes(512ull << 20) && !L.envios.empty()) {
        uint64_t menor = UINT64_MAX; for (const auto &kv : L.envios) menor = std::min(menor, kv.first);
        tirar(L, menor);
    }
}
// dados do IMAGE do envio atual
inline void dados(const uint8_t *d, uint32_t n) {
    if (!d || !n) return;
    Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
    auto it = L.envios.find(L.atual);
    if (it == L.envios.end()) return;
    Envio &e = it->second;
    const size_t falta = e.esperado > e.bytes.size() ? e.esperado - e.bytes.size() : 0u;
    const size_t k = std::min<size_t>(falta, n);
    if (e.bytes.empty()) e.bytes.reserve(e.esperado); // V80to: so quando vai mesmo copiar
    e.bytes.insert(e.bytes.end(), d, d + k);
    L.bytesGuardados += k;
    if (e.bytes.size() >= e.esperado) L.atual = 0;
}
// PX21 V80to: os dados do envio atual por referencia (a copia que o EE ja fez, com o FNV-1a dela): sem copiar nem recalcular
inline void dadosRef(const std::shared_ptr<const std::vector<uint8_t>> &b, uint64_t fnv) {
    if (!b || b->empty()) return;
    {
        Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
        auto it = L.envios.find(L.atual);
        if (it == L.envios.end()) return;
        Envio &e = it->second;
        if (e.bytes.empty() && b->size() == e.esperado) { e.foto = b; e.fnv = fnv; L.bytesGuardados += b->size(); L.atual = 0; return; }
    }
    dados(b->data(), uint32_t(b->size())); // tamanho diferente do esperado: como antes
}
// TRXDIR 2 (copia memoria -> memoria): o destino deixa de ser o que os envios dizem
inline void copiaLocal(uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg) {
    Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
    
    const uint32_t dbp = uint32_t((bitbltbuf >> 32) & 0x3FFF), dbw = uint32_t((bitbltbuf >> 48) & 0x3F), dpsm = uint32_t((bitbltbuf >> 56) & 0x3F);
    paraCadaPagina(dbp, dbw, dpsm, uint32_t((trxpos >> 32) & 0x7FF), uint32_t((trxpos >> 48) & 0x7FF), uint32_t(trxreg & 0xFFF), uint32_t((trxreg >> 32) & 0xFFF),
                   [&](uint32_t p) { for (uint64_t id : L.porPagina[p]) { auto it = L.envios.find(id); if (it != L.envios.end() && !it->second.coberto) { it->second.coberto = true; ++L.cobertos; } } });
    // V80nh: os cobertos pela copia saem (cobertos=true so ate aqui)
    std::vector<uint64_t> fora; for (const auto &kv : L.envios) if (kv.second.coberto) fora.push_back(kv.first);
    for (uint64_t id : fora) tirar(L, id);
}

// paleta de um TEX0: o envio simples mais novo no cbp (mesmo formato, comeco 0,0, cobre cw x ch, inteiro, nao coberto)
// leitor(x, y) -> cor crua (32 bits ou 16 bits), como o leitor da V80jr do GS
inline bool paleta(uint32_t cbp, uint32_t cpsm, bool oitoBits, std::function<uint32_t(uint32_t, uint32_t)> &leitor, std::vector<uint8_t> &copia) {
    Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
    const uint32_t cw = oitoBits ? 16u : 8u, ch = oitoBits ? 16u : 2u;
    const uint32_t bpp = cpsm == kCT32 ? 4u : (cpsm == kCT16 || cpsm == kCT16S) ? 2u : 0u;
    if (!bpp) return false;
    const Envio *melhor = nullptr;
    const uint32_t nbPal = (cw * ch * bpp + 255u) / 256u;
    paraCadaPagina(cbp, 1u, cpsm, 0, 0, cw, ch, [&](uint32_t p) {
        for (uint64_t id : L.porPagina[p]) {
            auto it = L.envios.find(id);
            if (it == L.envios.end()) continue;
            if (it->second.faixa && !faixasCruzam(it->second.b0, it->second.nb, cbp, nbPal)) continue; // outro lugar da pagina
            if (!melhor || it->second.serial > melhor->serial) melhor = &it->second; // o mais novo que toca a paleta
        }
    });
    if (!melhor) return false;
    const Envio &e = *melhor;
    if (e.coberto || e.dbp != cbp || e.dpsm != cpsm || e.x || e.y || e.w < cw || e.h < ch || dadosDe(e).size() < e.esperado) return false;
    (void)copia; // V80nh: sem copia (o leitor e usado na hora, na mesma thread que alimenta a loja)
    const uint8_t *b = dadosDe(e).data(); const uint32_t rrw = e.w;
    leitor = [b, rrw, bpp](uint32_t x, uint32_t y) -> uint32_t {
        const uint8_t *p = b + (size_t(y) * rrw + x) * bpp;
        return bpp == 4u ? uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24) : uint32_t(p[0]) | (uint32_t(p[1]) << 8);
    };
    return true;
}

// conferencia (GS nativo, LoadClut): achouGs = o GS achou a paleta no envio guardado dele (leitorGs valido)
inline void conferirPaleta(uint32_t cbp, uint32_t cpsm, uint32_t psmTextura, uint32_t csm, bool achouGs, const std::function<uint32_t(uint32_t, uint32_t)> &leitorGs) {
    if (csm != 0u) return;
    const bool oito = psmTextura == kT8 || psmTextura == 0x1B;
    std::function<uint32_t(uint32_t, uint32_t)> lj; std::vector<uint8_t> copia;
    const bool achouLoja = paleta(cbp, cpsm, oito, lj, copia);
    Loja &L = loja();
    std::lock_guard<std::mutex> lk(L.mx);
    if (achouGs && achouLoja) {
        ++L.palConferidas;
        // amostra: as 4096 primeiras e depois 1 em 32 (cor a cor)
        if (L.palConferidas <= 4096u || (L.palConferidas & 31u) == 0u) {
            const uint32_t cw = oito ? 16u : 8u, ch = oito ? 16u : 2u;
            bool igual = true;
            for (uint32_t y = 0; y < ch && igual; ++y) for (uint32_t x = 0; x < cw; ++x) if (leitorGs(x, y) != lj(x, y)) { igual = false; break; }
            if (!igual && L.mostradas < 8u) ++L.mostradas;
        }
    } else if (achouGs) { ++L.soGs; if (L.mostradas < 8u) { ++L.mostradas; } }
    else if (achouLoja) ++L.soLoja;
    else ++L.ambosSem;
    static std::atomic<int64_t> prox{0};
    const int64_t agora = px21relogio::segundos() /* V80oq */;
    int64_t pv = prox.load(std::memory_order_relaxed);
}

// PX21 V80nq: a loja tem algum envio nesta pagina? (o GS deixou de guardar os envios das paginas tomadas do alvo; "pagina zerada"
// do renderizador pergunta aqui tambem)
inline bool temEnvio(uint32_t pagina) {
    Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
    return !L.porPagina[pagina % L.porPagina.size()].empty();
}
// PX21 V80ny: o envio mais novo, completo, que comeca no bloco 'dbp' (a "textura do proprio envio" dos modelos, V80jp, sem o GS).
struct Retrato { uint64_t serial = 0; uint32_t dbp = 0, dbw = 0, dpsm = 0, x = 0, y = 0, w = 0, h = 0; std::shared_ptr<const std::vector<uint8_t>> bytes; uint64_t fnv = 0; };
inline bool envioNoDbp(uint32_t dbp, Retrato &out) {
    Loja &L = loja(); std::lock_guard<std::mutex> lk(L.mx);
    uint64_t melhor = 0;
    for (uint64_t id : L.porPagina[(dbp >> 5) % L.porPagina.size()]) {
        auto it = L.envios.find(id);
        if (it == L.envios.end()) continue;
        const Envio &e = it->second;
        if (e.dbp != dbp || !e.esperado || dadosDe(e).size() < e.esperado) continue;
        if (id > melhor) melhor = id;
    }
    if (!melhor) return false;
    Envio &e = L.envios[melhor];
    if (!e.foto) {
        e.foto = std::make_shared<const std::vector<uint8_t>>(e.bytes);
        uint64_t h = 0xcbf29ce484222325ull; for (uint8_t c : e.bytes) { h ^= c; h *= 0x100000001b3ull; }
        e.fnv = h;
    }
    out.serial = e.serial; out.dbp = e.dbp; out.dbw = e.dbw; out.dpsm = e.dpsm; out.x = e.x; out.y = e.y; out.w = e.w; out.h = e.h;
    out.bytes = e.foto; out.fnv = e.fnv;
    return true;
}
// V80nl (para a 8h parte 2): por que o GS ainda guardou o envio. 0 nao cortavel, 1 direto no alvo (CG), 2 sobre pagina desenhada,
// 3 tela, 4 pagina tomada do alvo, 5 pagina desenhada (dirty), 6 sombra; bytes por motivo
inline uint64_t (&motivosGs())[7] { static uint64_t m[7] = {}; return m; }
inline uint64_t (&bytesGs())[7] { static uint64_t m[7] = {}; return m; }

} // namespace px21lojaenvios
