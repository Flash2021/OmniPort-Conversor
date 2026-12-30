#pragma once
// a parte dos idiomas que mexe nos textos e nas letras deste motor
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_idioma.h"
namespace px21idioma {
constexpr uint32_t kIdioma = px21end::E_266C70, kColuna = 2u;
constexpr uint32_t kIni = 0x14000u, kFim = 0x74000u;       // area livre (paginas usadas perto dela: 0x12000 e 0x75000)
constexpr uint32_t kFontes = 0x6A000u, kPorFonte = 0x2000u, kMaxFontes = 5u; // tabelas de letras aumentadas
constexpr uint32_t kQueda = 0x69400u;                       // aviso de controle desligado: 2 x 0x100 por lingua (px21_controle.cpp)
inline bool porNaRam(uint8_t *m) {
    Todas &X = todas();
    if (X.naRam || X.recusado) return X.naRam;
    for (uint32_t a = kIni; a < kFim; ++a) if (m[a]) { X.recusado = true; std::fprintf(stderr, "[PX21-IDIOMA-V80ze] memoria em uso (%05x): so ingles\n", a); return false; }
    uint32_t p = kIni; std::vector<Lingua *> cada{&X.ingles}; for (Lingua &l : X.l) cada.push_back(&l); // V80zzc
    for (Lingua *pl : cada) {
        Lingua &l = *pl; for (const auto &x : l.t) {
            if (p + x.second.size() + 1u > kQueda) { std::fprintf(stderr, "[PX21-IDIOMA-V80ze] %s: textos demais, o resto fica em ingles\n", l.codigo.c_str()); break; }
            std::memcpy(m + p, x.second.c_str(), x.second.size() + 1u); l.onde[x.first] = p; p += uint32_t(x.second.size()) + 1u;
        }
    }
    std::fprintf(stderr, "[PX21-IDIOMA-V80ze] %u de %u bytes de textos\n", p - kIni, kQueda - kIni);
    return X.naRam = true;
}
// aviso de controle desligado: 'en' = o texto em ingles (e a chave no arquivo da lingua), %s = a tecla
inline void porQueda(uint8_t *m, int q, const std::string &en, const std::string &tecla) {
    if (!todas().naRam || q < 0 || q > 1) return;
    for (size_t i = 0; i < linguas().size(); ++i) {
        const auto k = linguas()[i].t.find(marca(en.data(), en.size())); std::string s = k == linguas()[i].t.end() ? en : k->second;
        if (const size_t x = s.find("%s"); x != std::string::npos) s.replace(x, 2, tecla);
        if (s.size() < 250u) std::memcpy(m + kQueda + uint32_t(i) * 0x200u + uint32_t(q) * 0x100u, s.c_str(), s.size() + 1u);
    }
}
// Textos escritos direto no roteiro, fora dos registros (menu principal: New Game, Continue, Options; "Voice Vol"): "imediato texto" (0x5A)
// seguido da chamada (0x7E) da sub-rotina que desenha. O ponteiro e trocado junto com o idioma e volta ao original em ingles.
struct Literal { uint32_t onde, en; uint64_t marca; };
inline std::vector<Literal> &literais() { static std::vector<Literal> v; return v; }
inline void trocarLiterais(uint8_t *m, const Lingua *g) {
    for (const Literal &l : literais()) {
        const uint32_t v = r32(m, l.onde); if (v != l.en && !(v >= kIni && v < kQueda)) continue; // outro valor = o roteiro ja saiu
        uint32_t novo = l.en; if (g) if (const auto i = g->onde.find(l.marca); i != g->onde.end()) novo = i->second;
        if (v != novo) w32(m, l.onde, novo);
    }
}
inline void literal(const uint8_t *m, uint32_t a) {
    if ((r32(m, a) & 0xFF00FFFFu) != 0x5A000000u || r32(m, a + 8u) != 0x7E000000u) return;
    const uint32_t t = r32(m, a + 4u); if (t < 0x100000u || t >= 0x1FFFF00u) return;
    const char *s = reinterpret_cast<const char *>(m + t); const size_t n = strnlen(s, 64u); if (n < 3u || n >= 64u) return;
    const uint64_t h = marca(s, n); bool tem = false; for (const Lingua &g : linguas()) tem = tem || g.onde.count(h); if (!tem) return;
    auto &v = literais(); for (Literal &l : v) if (l.onde == a + 4u) { l.en = t; l.marca = h; return; }
    v.push_back({a + 4u, t, h});
}

// chave de um texto do jogo: "Nome Qualquer-12"
inline bool chave(const uint8_t *m, uint32_t a) {
    if (a < 0x100000u || a >= 0x2000000u) return false;
    const char *s = reinterpret_cast<const char *>(m + a); size_t n = 0;
    const size_t max = std::min<size_t>(96u, 0x2000000u - a);
    while (n < max && s[n]) { if (s[n] < 0x20 || s[n] > 0x7E) return false; ++n; }
    if (n < 3u || n >= max) return false;
    size_t k = n; while (k > 0 && s[k - 1] >= '0' && s[k - 1] <= '9') --k;
    return k < n && k > 1u && s[k - 1] == '-';
}
// PX21 V80zzf (usuario 25/12/2026: "falha em textos da primeira fase ... nao ocorra em mais nenhuma fase"): cada fase poe na mesma vaga PRIMEIRO
// o pacote de modelos (.psm; 795 KB na 11_01) e DEPOIS o dos textos (.pss). A ficha so guarda as pontas livres de antes dos dois, entao procurar
// a partir da ponta varria o lugar errado (51 das 94 fases com texto podiam mostrar os nomes internos). Agora vale o endereco que a reserva de
// memoria do proprio jogo devolveu (0x1977C0, em 0x1982E4), anotado por ficha. So a thread do jogo usa.
struct Bloco { uint32_t ficha = 0, ini = 0; };
inline Bloco *blocos() { static Bloco b[32]; return b; }
inline void anotarBloco(uint32_t ficha, uint32_t ini) {
    ficha &= kRam; ini &= kRam; Bloco *b = blocos(), *livre = nullptr; if (!ficha) return;
    for (int i = 0; i < 32; ++i) { if (b[i].ficha == ficha) { b[i].ini = ini; return; } if (!b[i].ficha && !livre) livre = &b[i]; }
    if (livre) *livre = {ficha, ini};
}
inline uint32_t blocoDe(uint32_t ficha) { ficha &= kRam; for (int i = 0; i < 32; ++i) if (blocos()[i].ficha == ficha) return blocos()[i].ini; return 0u; }
// EE, no inicio da 0x1964E0 (ativa um pacote ja carregado; a0 = ficha: +0x20 marcas, +0x30 bloco, +0x2AC tamanho)
inline void pacote(uint8_t *m, uint32_t ficha) {
    if (r32(m, ficha + 0x20u) & 4u) return; // ja ativo
    if (!existe() || !porNaRam(m)) return;
    // V80zf: +0x30 = comeco do bloco, mas pacotes de vaga negativa (99_01, o aviso de salvamento) ficam no fim da memoria e o que vale e
    // +0x34 = fim do bloco. +0x2C aponta sempre para dentro do bloco certo.
    const uint32_t n = r32(m, ficha + 0x2ACu), dentro = r32(m, ficha + 0x2Cu) & kRam; uint32_t b = r32(m, ficha + 0x30u) & kRam;
    if (dentro && dentro - b >= n && dentro - ((r32(m, ficha + 0x34u) & kRam) - n) < n) b = (r32(m, ficha + 0x34u) & kRam) - n;
    if (const uint32_t certo = blocoDe(ficha); certo && dentro - certo < n) b = certo; // V80zzf: o endereco de verdade
    else if (n) std::fprintf(stderr, "[PX21-IDIOMA-V80zzf] pacote %.16s sem endereco anotado (%08x, dentro %08x, n %x): usando a ponta da vaga\n", reinterpret_cast<const char *>(m + (ficha & kRam)), certo, dentro, n);
    if (b < 0x100000u || n < 0x50u || n > 0x2000000u - b) return;
    std::vector<Lingua> &G = linguas(); unsigned total = 0, falta = 0; uint32_t antes = 0; // V80zj: ultimo registro certo
    for (uint32_t a = (b + 7u) & ~7u; a + 0x50u <= b + n;) {
        const uint32_t k = r32(m, a), t = r32(m, a + 8u);
        bool ok = r32(m, a + 4u) == 0u && t >= 0x100000u && t < 0x2000000u && k >= 0x100000u && k < 0x2000000u;
        for (uint32_t i = 0x10u; ok && i < 0x50u; i += 4u) ok = r32(m, a + i) == 0u;
        // V80zj ("Options" em ingles na pausa do mapa): registro SEM texto no meio da tabela; o jogo mostra o proprio nome. Se o nome tem
        // traducao, ela entra nas colunas das linguas (a do ingles continua vazia).
        if (antes && a == antes + 0x50u && k >= 0x100000u && k < 0x2000000u) {
            bool vazio = true; for (uint32_t i = 4u; vazio && i < 0x50u; i += 4u) vazio = r32(m, a + i) == 0u;
            if (vazio) {
                const char *s = reinterpret_cast<const char *>(m + k); const uint64_t h = marca(s, strnlen(s, std::min<size_t>(64u, 0x2000000u - k)));
                for (uint32_t g = 0; g < G.size(); ++g) if (const auto i = G[g].onde.find(h); i != G[g].onde.end()) w32(m, a + (kColuna + g) * 8u, i->second);
                antes = a; a += 0x50u; continue;
            }
        }
        if (!ok || !chave(m, k)) { a += 8u; continue; }
        const char *s = reinterpret_cast<const char *>(m + t); const size_t c = strnlen(s, std::min<size_t>(1024u, 0x2000000u - t));
        const uint64_t h = marca(s, c); int q = -1;
        if (c > 60u && std::memcmp(s, "The analog controller (DUALSHOCK", 32) == 0)
            if (const char *p = std::strstr(s, "into controller port "); p && (p[21] == '1' || p[21] == '2')) q = p[21] - '1';
        for (uint32_t g = 0; g < G.size(); ++g) {
            uint32_t novo = t;
            if (const auto i = G[g].onde.find(h); i != G[g].onde.end()) novo = i->second;
            else { ++falta; }
            if (q >= 0) { const uint32_t d = kQueda + g * 0x200u + uint32_t(q) * 0x100u; if (!m[d] && novo != t) std::memcpy(m + d, m + novo, strnlen(reinterpret_cast<const char *>(m + novo), 250u) + 1u); if (m[d]) novo = d; }
            w32(m, a + (kColuna + g) * 8u, novo); w32(m, a + (kColuna + g) * 8u + 4u, r32(m, a + 0xCu)); // a mesma voz
        }
        if (const auto i = todas().ingles.onde.find(h); i != todas().ingles.onde.end()) w32(m, a + 8u, i->second); // V80zzc: coluna do ingles
        antes = a; ++total; a += 0x50u;
    }
    for (uint32_t a = (b + 3u) & ~3u; a + 12u <= b + n; a += 4u) if (m[a + 3u] == 0x5Au) literal(m, a);
    if (r32(m, kIdioma) >= kColuna) trocarLiterais(m, atual());
    if (total) std::fprintf(stderr, "[PX21-IDIOMA-V80zd] pacote %.16s: %u textos, %u sem traducao\n", reinterpret_cast<const char *>(m + (ficha & kRam)), total, falta);
}

// tabela de letras de uma fonte -> copia aumentada (28 bytes por letra, em ordem de codigo: o jogo procura por metades)
inline void fonte(uint8_t *m, uint32_t f) {
    f &= kRam; const uint32_t velha = r32(m, f + 4u) & kRam, n = r32(m, f + 8u);
    if (!velha || (velha >= kFontes && velha < kFim) || !n || n > 260u || !todas().naRam) return;
    static uint32_t donos[kMaxFontes] = {}; int d = -1;
    for (int i = 0; i < int(kMaxFontes) && d < 0; ++i) if (donos[i] == velha || !donos[i]) d = i;
    if (d < 0) return;
    donos[d] = velha;
    struct G { uint8_t b[28]; }; std::vector<G> v(n); std::memcpy(v.data(), m + velha, n * 28u);
    auto cod = [](const G &g) { uint16_t c; std::memcpy(&c, g.b + 0x18, 2); return c; };
    for (const Letra &l : kLetras) {
        const G *base = nullptr; bool tem = false;
        for (uint32_t i = 0; i < n; ++i) { if (cod(v[i]) == uint8_t(l.base)) base = &v[i]; if (cod(v[i]) == l.codigo) tem = true; }
        if (tem || !base) continue;
        G g = *base; std::memcpy(g.b + 0x18, &l.codigo, 2); v.push_back(g);
    }
    std::stable_sort(v.begin(), v.end(), [&](const G &a, const G &b) { return cod(a) < cod(b); });
    const uint32_t nova = kFontes + uint32_t(d) * kPorFonte;
    if (v.size() * 28u > kPorFonte) return;
    std::memcpy(m + nova, v.data(), v.size() * 28u); w32(m, f + 4u, nova); w32(m, f + 8u, uint32_t(v.size()));
    std::fprintf(stderr, "[PX21-IDIOMA-V80zd] fonte %06x: %u letras -> %zu\n", f, n, v.size());
}
// EE, antes de medir (0x12CCD0) e de desenhar textos: a fonte recem-criada precisa das letras novas (letra que falta prende a medida)
inline void conferirFonte(uint8_t *m, uint32_t f) { if (r32(m, kIdioma) >= kColuna && (r32(m, f + 4u) & kRam) >= kFim) fonte(m, f); }
// thread do jogo, uma vez por quadro (leitura do controle)
inline void quadro(uint8_t *m) {
    const uint32_t l = r32(m, kIdioma); if (!l) return; // o jogo ainda nao escolheu o dele
    const Lingua *g = todas().naRam ? atual() : nullptr; const uint32_t quer = g ? kColuna + uint32_t(g - linguas().data()) : 1u;
    if (l == quer) return;
    if (g) { unsigned k = 0; for (uint32_t f = r32(m, px21end::E_255418) & kRam; f && k < 64u; f = r32(m, f + 0x24u) & kRam, ++k) fonte(m, f); }
    w32(m, kIdioma, quer); trocarLiterais(m, g);
}

// ---- desenho: medidas (pontos da imagem original, y para cima a partir do pe da letra) nas duas fontes do jogo ----
struct Peca { char de; float x0, y0, x1, y1, escala, sobe; bool espelha; }; // recorte da letra 'de'; sobe = do topo (cedilha: do pe) da letra ate o pe da peca
struct Medidas { float topoMin, topoMai, pe, folga; Peca p[6]; };            // kAgudo..kTrema (um dos dois pontos)
constexpr Medidas kGrande = {27.0f, 31.0f, 8.0f, 1.0f, {{'`', 4, 25, 12, 31, 1.35f, 0.5f, true}, {'`', 4, 25, 12, 31, 1.35f, 0.5f, false}, {'^', 1, 12, 17, 27, 0.55f, 0.5f, false}, {'~', 3, 15, 18, 24, 0.8f, 0.5f, false}, {',', 0, 5, 11, 15, 0.8f, 1.0f, false}, {'.', 1, 8, 10, 16, 0.65f, 0.5f, false}}};
constexpr Medidas kPequena = {21.0f, 25.0f, 9.0f, 0.0f, {{'`', 2, 21, 7, 25, 1.0f, 1.0f, true}, {'`', 2, 21, 7, 25, 1.0f, 1.0f, false}, {'^', 2, 19, 10, 25, 0.9f, 0.5f, false}, {'~', 2, 13, 13, 18, 0.9f, 1.0f, false}, {',', 2, 8, 6, 14, 1.0f, 1.0f, false}, {'.', 2, 10, 6, 14, 0.9f, 1.0f, false}}};
inline const Medidas *medidas(uint32_t alturaLetra) { return alturaLetra == 33u ? &kGrande : alturaLetra == 25u ? &kPequena : nullptr; }

} // namespace px21idioma
