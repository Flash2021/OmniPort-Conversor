// PX21 V80ze: VARIOS IDIOMAS. Cada arquivo languages/<codigo>.txt (UTF-8) e uma lingua e aparece sozinho no menu; o ingles e o do jogo.
// "# nome: Português" no comeco do arquivo = como ela aparece no menu. A 1a lingua usa a coluna 2 dos textos, a 2a a coluna 3... (ate 6).
// Sem "idioma" no settings.ini (1a abertura): vale a lingua do sistema, e ela fica gravada (px21_menu.cpp). Trocar no menu vale na hora.
// PX21 V80zd: IDIOMA (portugues do Brasil). O jogo ja nasceu com lugar para varios idiomas: cada texto e um registro de 0x50 bytes com
// 10 colunas de 8 bytes {texto, voz}; a coluna 0 e o nome interno, a 1 e o ingles e as outras vieram vazias. O idioma atual e o numero
// em 0x266C70 (ass_SetLanguage). Aqui a coluna 2 vira o portugues quando um pacote e ativado (0x1964E0): texto traduzido (ou o proprio
// ingles, se faltar) e a MESMA voz do ingles. Trocar de idioma = trocar o numero, na hora; em ingles o jogo fica igual ao original.
// - Traducao: languages/pt_br.txt, "marca|texto" (marca = FNV-1a 64 do texto original: nada do jogo vai no arquivo). Sem o arquivo = so ingles.
// - Os textos ficam na RAM do EE abaixo de 1 MB (area do sistema do PS2, que o jogo nao usa; conferida vazia antes de escrever).
// - A fonte do jogo nao tem acentos: a tabela de letras ganha as acentuadas (mesma largura e imagem da letra sem acento, entao o jogo
//   mede e quebra as linhas certo) e o desenho (px21_texto_direto.h) poe por cima o acento feito com pecas da propria fonte (~ ^ ` ,).
// PX21_IDIOMA = en | pt_br (settings.ini: idioma). Portavel: so C++17.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "runtime/reescrita/px21_pastas.h"

namespace px21menu { int idioma(); } // px21_menu.cpp: valor vivo da opcao "Language" (0 = ingles, n = lingua n - 1 de linguas())

namespace px21idioma {
constexpr uint32_t kRam = 0x01FFFFFFu, kMaxLinguas = 6u;
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam), &v, 4); }
inline uint64_t marca(const char *s, size_t n) { uint64_t h = 0xcbf29ce484222325ull; for (size_t i = 0; i < n; ++i) h = (h ^ uint8_t(s[i])) * 0x100000001b3ull; return h; }

// ---- letras acentuadas ----
enum Acento : uint8_t { kAgudo, kGrave, kCirc, kTil, kCedilha, kTrema, kVirada }; // kVirada: a propria letra de ponta-cabeca
struct Letra { uint16_t codigo; char base; uint8_t acento; };
constexpr Letra kLetras[] = { // em ordem de codigo
    {0xA1, '!', kVirada}, {0xBF, '?', kVirada},
    {0xC0, 'A', kGrave}, {0xC1, 'A', kAgudo}, {0xC2, 'A', kCirc}, {0xC3, 'A', kTil}, {0xC4, 'A', kTrema}, {0xC7, 'C', kCedilha}, {0xC8, 'E', kGrave}, {0xC9, 'E', kAgudo}, {0xCA, 'E', kCirc},
    {0xCB, 'E', kTrema}, {0xCC, 'I', kGrave}, {0xCD, 'I', kAgudo}, {0xCE, 'I', kCirc}, {0xCF, 'I', kTrema}, {0xD1, 'N', kTil}, {0xD2, 'O', kGrave}, {0xD3, 'O', kAgudo}, {0xD4, 'O', kCirc},
    {0xD5, 'O', kTil}, {0xD6, 'O', kTrema}, {0xD9, 'U', kGrave}, {0xDA, 'U', kAgudo}, {0xDB, 'U', kCirc}, {0xDC, 'U', kTrema},
    {0xE0, 'a', kGrave}, {0xE1, 'a', kAgudo}, {0xE2, 'a', kCirc}, {0xE3, 'a', kTil}, {0xE4, 'a', kTrema}, {0xE7, 'c', kCedilha}, {0xE8, 'e', kGrave}, {0xE9, 'e', kAgudo}, {0xEA, 'e', kCirc},
    {0xEB, 'e', kTrema}, {0xEC, 'i', kGrave}, {0xED, 'i', kAgudo}, {0xEE, 'i', kCirc}, {0xEF, 'i', kTrema}, {0xF1, 'n', kTil}, {0xF2, 'o', kGrave}, {0xF3, 'o', kAgudo}, {0xF4, 'o', kCirc},
    {0xF5, 'o', kTil}, {0xF6, 'o', kTrema}, {0xF9, 'u', kGrave}, {0xFA, 'u', kAgudo}, {0xFB, 'u', kCirc}, {0xFC, 'u', kTrema}};
inline const Letra *letra(uint32_t c) { if (c < 0xA1u || c > 0xFCu) return nullptr; for (const Letra &l : kLetras) if (l.codigo == c) return &l; return nullptr; }

// ---- arquivos ----
struct Lingua { std::string codigo, nome; std::unordered_map<uint64_t, std::string> t; std::unordered_map<uint64_t, uint32_t> onde; };
struct Todas { std::vector<Lingua> l; Lingua ingles; /* V80zzc: languages/en.txt, so os textos trocados no ingles */ bool naRam = false, recusado = false; };
inline std::filesystem::path pasta() {
    if (const char *e = PX21_CHAVE("PX21_IDIOMAS_PASTA"); e && *e) return e;
    return px21pastas::instalado() ? px21pastas::raiz() / "languages" : std::filesystem::path();
}
// uma letra que a fonte nao tem prende a medida do texto: troca as parecidas e tira o resto
inline void limpar(std::string &s) {
    std::string r;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]); if (c < 0x80u) { r += s[i++]; continue; }
        const size_t n = c >= 0xF0u ? 4u : c >= 0xE0u ? 3u : 2u; uint32_t u = c & (0xFFu >> (n + 1u));
        if (c < 0xC0u || i + n > s.size()) { ++i; continue; }
        for (size_t k = 1; k < n; ++k) u = (u << 6) | (uint8_t(s[i + k]) & 0x3Fu);
        if (letra(u) || u == 0xAEu || u == 0x2013u || u == 0x2019u || u == 0x2026u || u == 0x2122u) r.append(s, i, n);
        else r += u == 0xDFu ? "ss" : u == 0x153u ? "oe" : u == 0x152u ? "OE" : u == 0xE6u ? "ae" : u == 0x2018u ? "'" : (u == 0x201Cu || u == 0x201Du || u == 0xABu || u == 0xBBu) ? "\"" : u == 0x2014u ? "-" : u == 0xA0u ? " " : "";
        i += n;
    }
    s = r;
}
inline bool ler(const std::filesystem::path &p, Lingua &r) {
    std::ifstream f(p, std::ios::binary); std::string l; bool primeira = true;
    while (std::getline(f, l)) {
        if (primeira) { primeira = false; if (l.compare(0, 3, "\xEF\xBB\xBF") == 0) l.erase(0, 3); }
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.compare(0, 8, "# nome: ") == 0) { r.nome = l.substr(8); limpar(r.nome); continue; }
        if (l.size() < 17u || l[16] != '|') continue;
        char *fim = nullptr; const std::string marcaTxt = l.substr(0, 16); const uint64_t h = std::strtoull(marcaTxt.c_str(), &fim, 16); if (!fim || *fim) continue; // V81s: antes o texto temporario morria antes desta conferencia
        std::string s;
        for (size_t i = 17; i < l.size(); ++i) {
            if (l[i] == '~') { s += '\x1f'; continue; }
            if (l[i] == '{') { const size_t b = l.find('}', i); const int n = b == std::string::npos ? 0 : std::atoi(l.c_str() + i + 1); if (n > 0 && n < 0x20) { s += char(n); i = b; continue; } }
            s += l[i];
        }
        limpar(s); if (s.size() < 400u) r.t[h] = s; // o maior da versao europeia tem 379 bytes; as falas passam por um espaco de 1024
    }
    if (r.nome.empty() || r.nome.size() > 24u) r.nome = r.codigo;
    return !r.t.empty();
}
inline Todas &todas() {
    static Todas T = [] {
        Todas r; const auto d = pasta(); if (d.empty()) return r;
        std::error_code ec; std::vector<std::filesystem::path> v;
        for (const auto &x : std::filesystem::directory_iterator(d, ec)) if (x.is_regular_file(ec) && px21pastas::minusc(x.path().extension().string()) == ".txt") v.push_back(x.path());
        std::sort(v.begin(), v.end());
        for (const auto &p : v) {
            Lingua l; l.codigo = px21pastas::minusc(p.stem().string()); if (l.codigo == "en") { ler(p, r.ingles); continue; } if (!ler(p, l)) continue; // V80zzc
            if (r.l.size() >= kMaxLinguas) { std::fprintf(stderr, "[PX21-IDIOMA-V80ze] linguas demais: %s ficou de fora\n", l.codigo.c_str()); continue; }
            std::fprintf(stderr, "[PX21-IDIOMA-V80ze] %s (%s): %zu textos\n", l.codigo.c_str(), l.nome.c_str(), l.t.size()); r.l.push_back(std::move(l));
        }
        return r; }();
    return T;
}
inline std::vector<Lingua> &linguas() { return todas().l; }
inline bool existe() { return !linguas().empty(); }
inline Lingua *atual() { const int i = px21menu::idioma(); return i > 0 && size_t(i) <= linguas().size() ? &linguas()[size_t(i) - 1u] : nullptr; }
// lingua do sistema ("pt_BR", "pt", "es-MX") -> codigo do arquivo; igual, depois a mesma lingua de outro pais; "" = nao temos
inline std::string combinar(std::string s) {
    s = px21pastas::minusc(s); for (char &c : s) if (c == '-') c = '_'; s = s.substr(0, s.find_first_of(".@"));
    if (s.compare(0, 2, "en") == 0) return "en";
    for (const Lingua &l : linguas()) if (l.codigo == s) return s;
    for (const Lingua &l : linguas()) if (s.size() >= 2u && l.codigo.substr(0, l.codigo.find('_')) == s.substr(0, s.find('_'))) return l.codigo;
    return "";
}
// textos proprios do menu do PC (em ingles no codigo): traduz para a lingua escolhida
inline std::string T(const std::string &s) { const Lingua *l = atual(); if (!l) return s; const auto i = l->t.find(marca(s.data(), s.size())); return i == l->t.end() ? s : i->second; }
} // namespace px21idioma
