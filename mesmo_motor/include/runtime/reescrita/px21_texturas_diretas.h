// PX21 V80tv (etapa 19, parte 4, grupo das texturas): ENVIO DE TEXTURA E PALETA SEM A LISTA. As cinco funcoes do jogo que ligam uma
// textura (199A68 comum, 199F38 imagem em cadeia, 19A630 com mip, 19DA50 imagem feita na placa, 199A10 vazia; a paleta, 19A340, vai
// junto com quem a usa) nao escrevem mais etiquetas, GIFtags nem imagens na lista: viram um pedido (px21_fluxo_nativo.h) com os
// registros e a imagem por referencia.
// O lugar na memoria de video (a fila circular do jogo em contexto+0 e contexto+0x30) continua sendo escolhido como antes, porque os
// outros desenhos ainda acham a textura por ele. Sai na parte 6, quando a textura for um objeto do PC.
// Imagem em formato desconhecido, ou cursor fora do comeco de uma etiqueta: a funcao original roda inteira (nada foi mudado).
// PX21_FLUXO_NATIVO=2: calcula, desfaz, deixa a original rodar e compara na saida a lista e a memoria que cada uma mudou.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/reescrita/px21_2d_direto.h"

namespace px21envtex {
using px21dois::r32;
using px21dois::r64;
using px21fluxo::Item;
constexpr uint32_t kRam = px21dois::kRam;
enum { kComum = px21fluxo::kTexComum, kCadeia = px21fluxo::kTexCadeia, kMip = px21fluxo::kTexMip, kVazia = px21fluxo::kTexVazia, kAlvo = px21fluxo::kTexAlvo };

inline uint32_t r16(const uint8_t *m, uint32_t a) { uint16_t v; std::memcpy(&v, m + (a & kRam & ~1u), 2); return v; }
inline uint32_t r8(const uint8_t *m, uint32_t a) { return m[a & kRam]; }

// Escritas na memoria do jogo; com 'anotar' guardam o valor antigo (modo 2 desfaz).
struct Memoria {
    uint8_t *m; bool anotar;
    std::vector<std::pair<uint32_t, uint64_t>> antes;
    template <class T> void por(uint32_t a, T v) {
        a &= kRam & ~uint32_t(sizeof(T) - 1u);
        if (anotar) antes.push_back({a & ~7u, r64(m, a)});
        std::memcpy(m + a, &v, sizeof(T));
    }
    void w16(uint32_t a, uint32_t v) { por<uint16_t>(a, uint16_t(v)); }
    void w32(uint32_t a, uint32_t v) { por<uint32_t>(a, v); }
    void w64(uint32_t a, uint64_t v) { por<uint64_t>(a, v); }
};

// Uma imagem a enviar: registros do envio + dados (por endereco, lidos quando a lista e enviada, ou ja juntados).
struct Bloco { uint64_t bitbltbuf = 0, trxreg = 0; uint32_t bloco = 0, dados = 0, bytes = 0; std::shared_ptr<const std::vector<uint8_t>> junta; uint64_t fnv = 0; bool vazio = false; };

inline uint32_t bytesDoEnvio(uint64_t bb, uint64_t tr) {
    const uint32_t b = px21dois::bpp(uint32_t((bb >> 56) & 0x3Fu)), w = uint32_t(tr & 0xFFFu), h = uint32_t((tr >> 32) & 0xFFFu);
    return uint32_t((uint64_t(w) * h * b + 7u) / 8u);
}
// [QW com o DIRECT][GIFtag IMAGE][dados] em 'ender'. Sem endereco e sem dados: o jogo so escreve os registros (imagem feita na placa).
inline bool blocoSimples(const uint8_t *m, uint64_t bb, uint64_t tr, uint32_t ender, uint32_t qwc, Bloco &b) {
    b.bitbltbuf = bb; b.trxreg = tr; b.bloco = ender & kRam & ~15u;
    if (!qwc) { b.vazio = true; return true; }
    b.bytes = bytesDoEnvio(bb, tr);
    if (!ender || (ender & 15u) || !b.bytes) return false;
    return px21dois::imagemDoObjeto(m, ender & kRam, qwc, b.bytes, b.dados);
}
// Imagem em varios pedacos: a copia junta e reaproveitada enquanto os pedacos tiverem os mesmos bytes.
inline bool blocoDaCadeia(const uint8_t *m, uint32_t obj, uint64_t bb, uint64_t tr, uint32_t ender, Bloco &b) {
    using namespace px21dois;
    b.bitbltbuf = bb; b.trxreg = tr; b.bloco = ender & kRam & ~15u; b.bytes = bytesDoEnvio(bb, tr);
    if (!ender || !b.bytes) return false;
    Trechos vif, gif, img;
    if (!vifDaCadeia(m, ender & kRam, vif, uint64_t(b.bytes) + (1u << 20)) || !gifDoVif(m, vif, gif)) return false;
    { LeitorTrechos G{m, gif}; uint64_t lo; // so imagem: se a cadeia tiver outro registro, a original envia
      while (G.tag(lo)) { const uint32_t n = uint32_t(lo & 0x7FFFu); if (n && ((lo >> 58) & 3u) != 2u) return false; G.avancar(uint64_t(n) * 16u, nullptr); } }
    if (!imagemDoGif(m, gif, b.bytes, img) || img.r.empty()) return false;
    if (img.r.size() == 1u) { b.dados = img.r[0].first; return true; }
    struct Junta { std::vector<std::pair<uint32_t, uint32_t>> r; std::shared_ptr<const std::vector<uint8_t>> bytes; uint64_t fnv = 0; };
    static thread_local std::unordered_map<uint32_t, Junta> juntas;
    if (juntas.size() > px21memoria::entradas(2048u)) juntas.clear();
    Junta &j = juntas[obj];
    bool igual = j.bytes && j.r == img.r;
    for (size_t k = 0, pos = 0; igual && k < img.r.size(); pos += img.r[k].second, ++k) igual = !std::memcmp(j.bytes->data() + pos, m + (img.r[k].first & kRam), img.r[k].second);
    if (!igual) {
        auto v = std::make_shared<std::vector<uint8_t>>(); v->reserve(b.bytes);
        for (const auto &p : img.r) v->insert(v->end(), m + (p.first & kRam), m + (p.first & kRam) + p.second);
        j.r = img.r; j.fnv = px21hash::fnvBytes(v->data(), v->size()); j.bytes = std::move(v);
    }
    b.junta = j.bytes; b.fnv = j.fnv;
    return true;
}
inline void itensDoEnvio(std::vector<Item> &l, const Bloco &b) {
    l.push_back({false, 0x50, b.bitbltbuf}); l.push_back({false, 0x51, 0}); l.push_back({false, 0x52, b.trxreg}); l.push_back({false, 0x53, 0});
    if (!b.vazio) l.push_back({true, 0, b.fnv, b.junta ? 0u : b.dados, b.bytes, b.junta});
}

// Reserva de um lugar na fila circular (cabeca em 'p'): o mesmo algoritmo das funcoes do jogo. Devolve o comeco (blocos de 256 bytes).
inline uint32_t reservar(Memoria &M, uint32_t p, uint32_t obj, uint32_t tamanho, bool alinhar) {
    const uint8_t *m = M.m;
    const uint32_t ultimo0 = r32(m, p + 0x28u);
    uint32_t ini = r16(m, ultimo0 + 0x12u);
    if (alinhar && r16(m, obj + 0xEu) != r16(m, ultimo0 + 0xEu)) ini = (ini + 0x1Fu) & 0xFFE0u; // muda o formato: proxima pagina
    if (int32_t(r16(m, p + 0x24u)) - int32_t(ini) < int32_t(tamanho)) { ini = r16(m, p + 0x12u); M.w32(p + 0x28u, p); } // nao cabe: volta ao comeco
    const uint32_t ultimo = r32(m, p + 0x28u), fim = ini + tamanho, prox = r32(m, ultimo + 4u);
    M.w32(ultimo + 4u, obj); M.w32(obj + 4u, prox); M.w32(obj + 8u, ultimo); M.w32(prox + 8u, obj);
    M.w16(obj + 0x12u, fim); M.w16(obj + 0x10u, ini);
    for (uint32_t n = 0; n < 65536u; ++n) { // quem estava no lugar perde a vaga
        const uint32_t v = r32(m, obj + 4u);
        if (r16(m, v + 0x10u) >= (fim & 0xFFFFu)) break;
        M.w16(v + 0xCu, r16(m, v + 0xCu) & 0xFFFEu);
        const uint32_t ant = r32(m, v + 8u), seg = r32(m, v + 4u);
        M.w32(ant + 4u, seg); M.w32(r32(m, v + 4u) + 8u, r32(m, v + 8u));
    }
    M.w32(p + 0x28u, obj);
    M.w16(obj + 0xCu, r16(m, obj + 0xCu) | 1u);
    return ini;
}
inline uint64_t comLugar(uint64_t bb, uint32_t lugar) { return (bb & ~(0x3FFFull << 32)) | (uint64_t(lugar & 0x3FFFu) << 32); }

// Paleta (19A340). ler = antes de mudar qualquer coisa; por = reserva + envio.
inline bool lerPaleta(const uint8_t *m, uint32_t pal, Bloco &b, bool &enviar) {
    enviar = pal && !(r16(m, pal + 0xCu) & 1u);
    return !enviar || blocoSimples(m, r64(m, pal + 0x18u), r64(m, pal + 0x20u), r32(m, pal + 0x28u), r16(m, pal + 0x2Cu), b);
}
inline void porPaleta(Memoria &M, uint32_t ctxp, uint32_t pal, Bloco &b, std::vector<Item> &l) {
    const uint32_t ini = reservar(M, ctxp + 0x30u, pal, r16(M.m, pal + 0x2Eu), false);
    b.bitbltbuf = comLugar(r64(M.m, pal + 0x18u), ini);
    M.w64(pal + 0x18u, b.bitbltbuf);
    M.w32(pal + 0x14u, (r32(M.m, pal + 0x14u) & 0xFFF8001Fu) | ((ini & 0x3FFFu) << 5));
    itensDoEnvio(l, b);
}
// Com paleta: a parte alta do TEX0 do objeto passa a apontar para ela.
inline void ligarPaleta(Memoria &M, uint32_t obj, uint32_t pal) { M.w32(obj + 0x24u, (r32(M.m, obj + 0x24u) & 0x1Fu) | r32(M.m, pal + 0x14u)); }
inline void estadoFinal(const uint8_t *m, uint32_t obj, bool comPaleta, std::vector<Item> &l) {
    const uint64_t t0 = r64(m, obj + 0x20u);
    l.push_back({false, 0x14, r64(m, obj + 0x18u)});
    l.push_back({false, 0x06, comPaleta ? ((t0 & 0xFFFFFFFFFC0FFFFFull) | 0x01300000ull) : t0}); // carga da paleta inteira
    l.push_back({false, 0x16, (t0 & 0x00FFFFFFFFFFFFFFull) | (uint64_t(r8(m, obj + 0xDu)) << 56)});
}

// PX21 V80zzs (mesma falha, para todas as fases): "ja ligada" so vale na MESMA lista. Entre uma lista e outra o fim do quadro (tela final,
// brilhos) grava o TEX0 dele, e no PC os desenhos diretos nao trocam mais contexto+0x2C: na 1a vez de cada lista os registros vao de novo.
inline bool ligadaNestaLista(uint32_t c) {
    static const bool religa = [] { const char *e = PX21_CHAVE("PX21_RELIGA"); return !(e && e[0] == '0'); }();
    if (!religa) return true;
    static thread_local std::unordered_map<uint32_t, uint64_t> vista;
    uint64_t agora; { px21fluxo::Estado &E = px21fluxo::estado(); std::lock_guard<std::mutex> g(E.mx); agora = E.envio + 1u; }
    uint64_t &v = vista[c]; const bool mesma = v == agora; v = agora;
    return mesma;
}
// 199A68 e 199F38
inline bool comum(Memoria &M, uint32_t obj, uint32_t c, bool cadeia, std::vector<Item> &l) {
    const uint8_t *m = M.m;
    const bool naLista = ligadaNestaLista(c); if (naLista && r32(m, c + 0x2Cu) == obj) return true; // ja ligada
    const bool enviar = !(r16(m, obj + 0xCu) & 1u);
    const uint32_t pal = r32(m, obj + 0x28u);
    Bloco b, p; bool enviarPal = false;
    if (enviar && !(cadeia ? blocoDaCadeia(m, obj, r64(m, obj + 0x30u), r64(m, obj + 0x38u), r32(m, obj + 0x40u), b)
                           : blocoSimples(m, r64(m, obj + 0x30u), r64(m, obj + 0x38u), r32(m, obj + 0x40u), r16(m, obj + 0x44u), b))) return false;
    if (!lerPaleta(m, pal, p, enviarPal)) return false;
    if (enviar) {
        const uint32_t ini = reservar(M, c, obj, r16(m, obj + 0x46u), true);
        b.bitbltbuf = comLugar(r64(m, obj + 0x30u), ini);
        M.w64(obj + 0x30u, b.bitbltbuf);
        M.w64(obj + 0x20u, (r64(m, obj + 0x20u) & ~0x3FFFull) | (ini & 0x3FFFu));
        itensDoEnvio(l, b);
    }
    if (pal) { if (enviarPal) porPaleta(M, c, pal, p, l); ligarPaleta(M, obj, pal); }
    estadoFinal(m, obj, pal != 0u, l);
    M.w32(c + 0x2Cu, obj);
    return true;
}
// 19A630: uma imagem por nivel; os niveis 1..6 dao os enderecos de MIPTBP1/2
inline bool comMip(Memoria &M, uint32_t obj, uint32_t c, std::vector<Item> &l) {
    const uint8_t *m = M.m;
    const bool naLista = ligadaNestaLista(c); if (naLista && r32(m, c + 0x2Cu) == obj) return true;
    const bool enviar = !(r16(m, obj + 0xCu) & 1u);
    const uint32_t pal = r32(m, obj + 0x14u), n = r16(m, obj + 0x38u), tab = r32(m, obj + 0x3Cu);
    std::vector<Bloco> bs; Bloco p; bool enviarPal = false;
    if (enviar) {
        if (n > 16u) return false;
        bs.resize(n);
        for (uint32_t k = 0; k < n; ++k) { const uint32_t e = tab + 0x18u * k; if (!blocoSimples(m, r64(m, e), r64(m, e + 8u), r32(m, e + 0x10u), r16(m, e + 0x14u), bs[k])) return false; }
    }
    if (!lerPaleta(m, pal, p, enviarPal)) return false;
    if (enviar) {
        uint32_t lugar = reservar(M, c, obj, r16(m, obj + 0x3Au), true);
        M.w64(obj + 0x20u, (r64(m, obj + 0x20u) & ~0x3FFFull) | (lugar & 0x3FFFu));
        for (uint32_t k = 0; k < n; ++k) {
            const uint32_t e = tab + 0x18u * k;
            bs[k].bitbltbuf = comLugar(r64(m, e), lugar); M.w64(e, bs[k].bitbltbuf);
            lugar = (lugar + r16(m, e + 0x16u)) & 0xFFFFu;
            itensDoEnvio(l, bs[k]);
        }
        if (n >= 2u && n <= 7u) for (uint32_t k = n - 1u; k >= 1u; --k) {
            const uint32_t campo = obj + (k <= 3u ? 0x28u : 0x30u), bit = 20u * ((k - 1u) % 3u);
            M.w64(campo, (r64(m, campo) & ~(0x3FFFull << bit)) | (uint64_t(r32(m, tab + 0x18u * k + 4u) & 0x3FFFu) << bit));
        }
    }
    if (pal) { if (enviarPal) porPaleta(M, c, pal, p, l); ligarPaleta(M, obj, pal); }
    estadoFinal(m, obj, pal != 0u, l);
    l.push_back({false, 0x34, r64(m, obj + 0x28u)}); l.push_back({false, 0x36, r64(m, obj + 0x30u)});
    M.w32(c + 0x2Cu, obj);
    return true;
}
// 19DA50: usa como textura uma imagem desenhada pela placa (o modo em +4 diz qual)
inline bool imagemDaPlaca(Memoria &M, uint32_t obj, uint32_t c, std::vector<Item> &l) {
    const uint8_t *m = M.m;
    const int32_t modo = int32_t(r32(m, obj + 4u));
    const uint64_t lugar = uint64_t(int64_t(int32_t(r32(m, obj + 8u))));
    uint64_t t0 = 0; Bloco p; bool enviarPal = false;
    const uint32_t pal = (modo == 5 || modo == 6) ? r32(m, obj + 0x10u) : 0u;
    if ((modo == 5 || modo == 6) && (!pal || !lerPaleta(m, pal, p, enviarPal))) return false;
    M.w32(c + 0x2Cu, 0u);
    switch (modo) {
    case 0: t0 = ((0x9A00ull << 16) | 0xA280ull) << 2; break;
    case 1: t0 = lugar | 0x24014000ull | (0x8000ull << 18); break;
    case 2: t0 = ((0xCD62ull << 17) | 0xA6E0ull) << 2; break;
    case 3: { const uint32_t f = r32(m, obj + 0xCu); t0 = lugar | 0x28000ull | (uint64_t(int64_t(int32_t(f))) << 20) | (0x9A00ull << 18); if (f == 0x3Au) t0 |= 0x8000ull << 19; break; }
    case 4: t0 = ((0xEAB2ull << 18) | 0xA6E0ull) << 2; break;
    case 5: case 6:
        if (enviarPal) porPaleta(M, c, pal, p, l);
        t0 = (uint64_t(r16(m, pal + 0x10u)) << 37) | ((((0x8000ull << 27 | 0xCD36ull) << 17) | (modo == 5 ? 0xA280ull : 0xA6E0ull)) << 2);
        break;
    default: break;
    }
    l.push_back({false, 0x06, t0}); l.push_back({false, 0x14, (modo >= 4 && modo < 7) ? 0ull : 0x60ull});
    return true;
}

struct Contas { std::atomic<uint64_t> diretas[5] = {}, original[5] = {}, imagens{0}, juntas{0}, iguais[5] = {}, lista[5] = {}, memoria[5] = {}; };
inline Contas &contas() { static Contas c; return c; }
inline void relatorio() {
    static int64_t prox = 0; const int64_t t = px21relogio::segundos(); if (t < prox) return; prox = t + 10;
     
}
struct Conferencia { bool ativa = false; uint32_t f = 0, obj = 0, c = 0, de = 0; std::vector<Item> itens; std::vector<std::pair<uint32_t, uint64_t>> depois; };
inline Conferencia &conferencia() { static thread_local Conferencia q; return q; }

// EE, no inicio da funcao do jogo. true = pedido feito; o chamador volta para o ra.
inline bool tentar(uint8_t *m, uint32_t obj, uint32_t c, uint32_t f) {
    conferencia().ativa = false;
    if (!px21fluxo::ligada(f)) return false;
    const uint32_t i = f - px21fluxo::kTexComum, cur = r32(m, c + 0x60u);
    Contas &C = contas();
    relatorio();
    Memoria M{m, px21fluxo::modo() != 1, {}};
    std::vector<Item> l; l.reserve(12);
    bool ok = !(cur & 15u) && cur && cur < (32u << 20);
    if (ok) switch (f) {
    case kComum: ok = comum(M, obj, c, false, l); break;
    case kCadeia: ok = comum(M, obj, c, true, l); break;
    case kMip: ok = comMip(M, obj, c, l); break;
    case kAlvo: ok = imagemDaPlaca(M, obj, c, l); break;
    default: break; // vazia: so um FLUSHA
    }
    if (!ok) {
        C . original [ i ] . fetch_add ( 1 , std :: memory_order_relaxed ); 
        return false;
    }
    if (px21fluxo::modo() != 1) { // desfaz, guarda o esperado e deixa a original rodar
        Conferencia &q = conferencia();
        q.ativa = true; q.f = f; q.obj = obj; q.c = c; q.de = cur; q.itens = std::move(l); q.depois.clear();
        for (const auto &a : M.antes) q.depois.push_back({a.first, r64(m, a.first)});
        for (size_t k = M.antes.size(); k-- > 0;) std::memcpy(m + M.antes[k].first, &M.antes[k].second, 8);
        return false;
    }
    for (const Item &x : l) if (x.marca) { C.imagens.fetch_add(1, std::memory_order_relaxed); if (x.junta) C.juntas.fetch_add(1, std::memory_order_relaxed); }
    C.diretas[i].fetch_add(1, std::memory_order_relaxed);
    if (!l.empty()) px21fluxo::pedir(m, c, f, std::move(l));
    return true;
}
// EE, na saida da original (modo 2): a lista que ela escreveu e a memoria que ela mudou sao as calculadas?
inline void conferir(const uint8_t *m) {
    Conferencia &q = conferencia();
    if (!q.ativa) return;
    q.ativa = false;
    const uint32_t i = q.f - px21fluxo::kTexComum, ate = r32(m, q.c + 0x60u);
    Contas &C = contas();
    size_t k = 0; bool lista = true; char por[200] = "";
    const auto erro = [&](const char *t, uint32_t a, uint64_t v, uint64_t e) { if (lista) std::snprintf(por, sizeof por, "%s %07x: %016llx x %016llx", t, a, (unsigned long long)v, (unsigned long long)e); lista = false; };
    for (uint32_t t = q.de; t < ate && lista && ate - q.de < (1u << 20);) {
        const uint32_t lo = r32(m, t), ender = r32(m, t + 4u), qwc = lo & 0xFFFFu, id = (lo >> 28) & 7u;
        if (id == 1u) {
            if (qwc) {
                for (uint32_t a = t + 32u; a < t + 16u + qwc * 16u; a += 16u) {
                    const uint32_t r = uint32_t(r64(m, a + 8u) & 0xFFu);
                    if (r == 0x3Fu) continue; // TEXFLUSH: sem efeito no PC
                    if (k >= q.itens.size() || q.itens[k].marca || q.itens[k].reg != r || q.itens[k].v != r64(m, a)) { erro("registro", r, r64(m, a), k < q.itens.size() ? q.itens[k].v : 0); break; }
                    ++k;
                }
            }
            t += 16u + qwc * 16u;
        } else if (id == 3u || id == 5u) {
            if (id == 3u && !qwc) { t += 16u; continue; }
            if (k >= q.itens.size() || !q.itens[k].marca || (id == 3u && q.itens[k].img != (ender & kRam) + 32u)) erro("imagem", ender, qwc, k < q.itens.size() ? q.itens[k].img : 0);
            ++k; t += 16u;
        } else { erro("etiqueta", t, lo, 0); }
    }
    if (lista && k != q.itens.size()) erro("quantidade", 0, k, q.itens.size());
    bool mem = true;
    for (const auto &d : q.depois) if (r64(m, d.first) != d.second) { if (mem) std::snprintf(por + std::strlen(por), sizeof por - std::strlen(por), " memoria %07x(obj%+d): %016llx x %016llx", d.first, int(d.first) - int(q.obj & kRam),
                                                                                          (unsigned long long)r64(m, d.first), (unsigned long long)d.second); mem = false; }
    if (lista && mem) C.iguais[i].fetch_add(1, std::memory_order_relaxed);
    if (!lista) C.lista[i].fetch_add(1, std::memory_order_relaxed);
    if (!mem) C.memoria[i].fetch_add(1, std::memory_order_relaxed);
}
} // namespace px21envtex
