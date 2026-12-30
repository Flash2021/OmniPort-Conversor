// PX21 V80tu (etapa 19, parte 4): FLUXO NATIVO. Funcoes do jogo que so mudam estado (recorte, alvo, mistura) ou que ja viraram um
// comando do PC (texto, 2D) nao escrevem mais NADA na lista: o pedido fica aqui, preso ao ponto da lista em que vale (o endereco onde
// a proxima etiqueta sera escrita, [ctx+0x60]). Quem percorre a lista le os pedidos daquele ponto antes da etiqueta. Quando nenhuma
// funcao escrever mais na lista, sobra so este fluxo.
// V80uc: nao ha mais caminho pela lista (as chaves PX21_FLUXO_NATIVO e PX21_FLUXO_FUNCOES sairam).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "PX21_ee_fpu_v5.h"

namespace px21fluxo {
constexpr uint32_t kRam = (32u << 20) - 1u;
enum Funcao : uint32_t { kRecorte1 = 0, kTelaInteira, kRecorte2, kAlvo, kLimpeza, kTexto, k2d, kCenario, kTexComum, kTexCadeia, kTexMip, kTexVazia, kTexAlvo, kModelos, kModelosAlfa, kCenarioFixo, kCenarioAlfa, kParticulas, kCamera, kTelas, kBrilho, kQuadro, kNFuncoes };
inline const char *nome(uint32_t f) { static const char *n[kNFuncoes] = {"1196A8", "1197B0", "119590", "14B820", "14BA08", "texto", "2D", "19CB40", "199A68", "199F38", "19A630", "199A10", "19DA50", "10DD30", "110850", "1337F8", "134138", "particulas", "camera", "telas", "brilho", "quadro"}; return f < kNFuncoes ? n[f] : "?"; }

constexpr int modo() { return 1; }
constexpr bool ligada(uint32_t) { return true; }

// marca: v = id do comando (px21quadro). V80tv: marca com imagem = dados de um envio de textura: 'img' = endereco na RAM (lidos quando
// a lista e enviada) ou 'junta' = copia pronta (v = FNV dela); 'bytes' = tamanho exato.
struct Item { bool marca = false; uint8_t reg = 0; uint64_t v = 0; uint32_t img = 0, bytes = 0; std::shared_ptr<const std::vector<uint8_t>> junta; uint32_t grupo = 0 /* V80tw: grupo de lotes de modelo */; uint32_t particulas = 0 /* V80tx: lote de particulas (v = PRIM) */; std::shared_ptr<void> forma /* V80tw: desenho a completar com o estado deste ponto */; bool imagem() const { return bytes != 0u; } };
// V80tw: completa um desenho (Item::forma) com os registros que valem no ponto dele e o transforma em marca (quem desenha registra a funcao)
using CompletarForma = bool (*)(Item &, const uint64_t *);
inline std::atomic<CompletarForma> &completarForma() { static std::atomic<CompletarForma> f{nullptr}; return f; }
struct Ponto { std::vector<Item> itens; uint64_t envio = 0, grupos = 0; }; // PX21 V81m: itens corridos (antes: um vetor por pedido, movido duas vezes por quadro)
struct Contas { std::atomic<uint64_t> pedidos[kNFuncoes] = {}, lidos{0}, perdidos{0}, iguais[kNFuncoes] = {}, diferentes[kNFuncoes] = {}; };
inline Contas &contas() { static Contas c; return c; }
struct Estado { std::mutex mx; std::unordered_map<uint32_t, Ponto> pontos; std::vector<std::vector<Item>> grandes; /* V81m: vetores corridos ja lidos */ uint64_t envio = 0;
                std::vector<std::vector<Item>> livres; }; // PX21 V80wb: vetores de itens ja lidos (reaproveitados pelo proximo Ponto)
inline Estado &estado() { static Estado e; return e; }
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline uint64_t r64(const uint8_t *m, uint32_t a) { uint64_t v; std::memcpy(&v, m + (a & kRam & ~7u), 8); return v; }
inline float rf(const uint8_t *m, uint32_t a) { const uint32_t v = r32(m, a); float f; std::memcpy(&f, &v, 4); return f; }

// EE: pedido no ponto atual da lista do contexto. true = nada a escrever (a funcao do jogo volta); false = modo 2 (a original escreve).
inline bool pedirEm(uint32_t onde, uint32_t f, std::vector<Item> itens) { // V80ub: ponto dado pelo chamador
    Estado &E = estado();
    const uint32_t cur = onde & kRam & ~15u;
    contas().pedidos[f].fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(E.mx);
    Ponto &p = E.pontos[cur]; p.envio = E.envio; ++p.grupos;
    if (!p.itens.capacity() && !E.grandes.empty()) { p.itens = std::move(E.grandes.back()); E.grandes.pop_back(); }
    p.itens.insert(p.itens.end(), std::make_move_iterator(itens.begin()), std::make_move_iterator(itens.end()));
    if (itens.capacity() && E.livres.size() < 512u) { itens.clear(); E.livres.push_back(std::move(itens)); } // V80wb/V81m: volta para a reserva ja
    return modo() == 1;
}
inline bool pedir(const uint8_t *m, uint32_t ctxp, uint32_t f, std::vector<Item> itens) { return pedirEm(r32(m, ctxp + 0x60u), f, std::move(itens)); }

// Envio (quem monta o que a thread de desenho le): tira os pedidos do ponto, na ordem. Vazio no modo 2.
inline std::vector<Item> tirar(uint32_t a) {
    Estado &E = estado(); std::vector<Item> r;
    std::lock_guard<std::mutex> lk(E.mx);
    if (E.pontos.empty()) return r;
    const auto it = E.pontos.find(a & kRam);
    if (it == E.pontos.end()) return r;
    if (modo() == 1) r = std::move(it->second.itens);
    contas().lidos.fetch_add(it->second.grupos, std::memory_order_relaxed);
    E.pontos.erase(it);
    return r;
}
// PX21 V80vu: o mesmo que tirar(), mas acrescenta direto no buffer de quem chama (sem vetor intermediario).
inline void tirarPara(uint32_t a, std::vector<Item> &out) {
    Estado &E = estado();
    std::lock_guard<std::mutex> lk(E.mx);
    if (E.pontos.empty()) return;
    const auto it = E.pontos.find(a & kRam);
    if (it == E.pontos.end()) return;
    std::vector<Item> &v = it->second.itens;
    if (modo() == 1) { if (out.empty()) out.swap(v); else out.insert(out.end(), std::make_move_iterator(v.begin()), std::make_move_iterator(v.end())); } // V81m
    if (v.capacity() && E.grandes.size() < 8u) { v.clear(); E.grandes.push_back(std::move(v)); }
    contas().lidos.fetch_add(it->second.grupos, std::memory_order_relaxed);
    E.pontos.erase(it);
}
// PX21 V80wb: um vetor de itens vazio, da reserva (com capacidade) quando houver
inline std::vector<Item> vetor() {
    Estado &E = estado(); std::lock_guard<std::mutex> lk(E.mx);
    if (E.livres.empty()) return {};
    std::vector<Item> v = std::move(E.livres.back()); E.livres.pop_back(); return v;
}
// Fim de um envio: pedido que ninguem leu em 64 envios (lista abandonada pelo jogo) sai contado.
inline void fimDoEnvio() {
    Estado &E = estado();
    std::lock_guard<std::mutex> lk(E.mx);
    if ((++E.envio & 63u) != 0u) return;
    for (auto it = E.pontos.begin(); it != E.pontos.end();) {
        if (it->second.envio + 64u > E.envio) { ++it; continue; }
        contas().perdidos.fetch_add(it->second.grupos, std::memory_order_relaxed);
        it = E.pontos.erase(it);
    }
}
inline void relatorio() {
    const Contas &c = contas(); uint64_t n = 0;
    for (uint32_t f = 0; f < kNFuncoes; ++f) { const uint64_t p = c.pedidos[f].load(); n += p;
        }
}

// ---- as funcoes do jogo (valores conferidos com o codigo original; a conversao para inteiro e a do PS2, que corta a fracao) ----
constexpr uint64_t kRecorteTela = (639ull << 16) | (447ull << 48);
inline uint32_t contextoGlobal(const uint8_t *m) { return r32(m, px21end::E_266CE8); }
inline uint64_t recorteDoObjeto(const uint8_t *m, uint32_t o) { // +0x100 y0, +0x104 y1, +0x108 x0, +0x10C x1, com o centro da tela na origem
    const int64_t x0 = PX21_EE_CVT_W_S(rf(m, o + 0x108u) + 320.0f), x1 = int32_t(uint32_t(PX21_EE_CVT_W_S(rf(m, o + 0x10Cu) + 320.0f)) - 1u);
    const int64_t y0 = PX21_EE_CVT_W_S(rf(m, o + 0x100u) + 224.0f), y1 = int32_t(uint32_t(PX21_EE_CVT_W_S(rf(m, o + 0x104u) + 224.0f)) - 1u);
    return uint64_t(x0) | (uint64_t(x1) << 16) | (uint64_t(y0) << 32) | (uint64_t(y1) << 48);
}
inline bool recorte1(const uint8_t *m, uint32_t a0) { return ligada(kRecorte1) && pedir(m, contextoGlobal(m), kRecorte1, {{false, 0x40, recorteDoObjeto(m, a0)}}); }
inline bool telaInteira(const uint8_t *m) { return ligada(kTelaInteira) && pedir(m, contextoGlobal(m), kTelaInteira, {{false, 0x40, kRecorteTela}, {false, 0x41, kRecorteTela}}); }
inline bool recorte2(const uint8_t *m, uint32_t a0) {
    if (!ligada(kRecorte2)) return false;
    const uint64_t r = recorteDoObjeto(m, a0);
    return pedir(m, contextoGlobal(m), kRecorte2, {{false, 0x40, r}, {false, 0x41, r}});
}
// V80tv: o ultimo alvo pedido pelo jogo (a 19CB40 desenha nele na mesma chamada)
struct UltimoAlvo { bool ok = false; uint64_t frame = 0, xyoffset = 0, scissor = 0; };
inline UltimoAlvo &ultimoAlvo() { static thread_local UltimoAlvo u; return u; }
inline bool alvo(uint8_t *m, uint32_t a0, uint32_t c) { // 14B820: a0 = {largura, altura, x, y}
    if (!ligada(kAlvo)) return false;
    const uint32_t w = r32(m, a0), h = r32(m, a0 + 4u), x = r32(m, a0 + 8u), y = r32(m, a0 + 12u);
    const uint64_t xy = uint64_t(int64_t(int32_t((0x800u - x - (w >> 1)) << 4))) | (uint64_t((0x800u - y - (h >> 1)) << 4) << 32);
    const uint64_t sc = uint64_t(int64_t(int32_t(x))) | (uint64_t(uint32_t(x + w - 1u)) << 16) | (uint64_t(y) << 32) | (uint64_t(uint32_t(y + h - 1u)) << 48);
    ultimoAlvo() = {true, r64(m, c + 0x4B8u), xy, sc};
    if (!pedir(m, c, kAlvo, {{false, 0x47, r64(m, c + 0x440u)}, {false, 0x4C, r64(m, c + 0x4B8u)}, {false, 0x42, r64(m, c + 0x3C8u)}, {false, 0x18, xy}, {false, 0x19, xy}, {false, 0x40, sc}, {false, 0x41, sc}})) return false;
    m[(c + 0x3B1u) & kRam] = 2; m[(c + 0x3B0u) & kRam] = 0;
    return true;
}
inline bool limpeza(uint8_t *m, uint32_t o, uint32_t c) { // 14BA08: desenhar dentro da imagem do objeto
    if (!ligada(kLimpeza)) return false;
    const uint64_t frame = uint64_t(r32(m, o + 0x18u) >> 5) | (uint64_t(r32(m, o) >> 6) << 16) | (uint64_t(r32(m, o + 0x1Cu)) << 24) | (uint64_t(r32(m, o + 0x20u)) << 32);
    const uint64_t sc = (uint64_t(uint32_t(r32(m, o) - 1u)) << 16) | (uint64_t(uint32_t(r32(m, o + 4u) - 1u)) << 48);
    ultimoAlvo() = {true, frame, 0, sc};
    if (!pedir(m, c, kLimpeza, {{false, 0x4C, frame}, {false, 0x47, r64(m, c + 0x468u)}, {false, 0x18, 0}, {false, 0x40, sc}})) return false;
    m[(c + 0x3B1u) & kRam] = 7;
    return true;
}
} // namespace px21fluxo
