#pragma once
// PX21 V80zg (pedido do usuario 23/12/2026): VOZES (dublagem) numa opcao separada do idioma dos textos. languages/<codigo>.voz e feito por
// idiomas/voz/criar_voz.py e so tem o que a versao dublada muda, no mesmo recipiente do cgs.pak:
//   nome.som     = a trilha dublada da CG (a imagem continua a do cgs.pak: os quadros sao identicos);
//   nome.pss.voz = as falas do pacote da fase: u32 quantos, u32 tamanho do pacote, quantos x {u32 posicao no pacote, u32 bytes, u32
//                  posicao no item}, dados (ADPCM do jogo). Mesmo lugar e mesmo tamanho do original.
// O pacote e lido como sempre e as falas entram por cima na leitura (px21_wad_folder_v71.h): os arquivos do jogo nao mudam e em ingles
// nada disto roda. Trocar no menu vale a partir da proxima leitura do disco. Portavel (C++17, little-endian).
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "runtime/reescrita/px21_pastas.h"
namespace px21menu { int vozes(); } // px21_menu.cpp: 0 = ingles, n = lista()[n - 1]
namespace px21voz {
struct Item { std::string nome; uint64_t pos = 0, tam = 0; };
inline bool irPara(std::FILE *f, uint64_t p) {
#if defined(_WIN32)
    return _fseeki64(f, (long long)p, SEEK_SET) == 0;
#else
    return fseeko(f, off_t(p), SEEK_SET) == 0;
#endif
}
inline std::string minusculas(std::string s) { for (auto &c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
struct Pacote { std::string arquivo; std::unordered_map<std::string, Item> itens; };
inline Pacote lerPacote(const std::filesystem::path &p) {
        Pacote r; std::error_code ec; const uint64_t total = std::filesystem::file_size(p, ec); if (ec) return r;
        std::FILE *f = std::fopen(p.string().c_str(), "rb"); if (!f) return r;
        unsigned char c[64]; uint32_t versao = 0, n = 0; uint64_t pos = 0, soma = 0;
        bool ok = std::fread(c, 1, 64, f) == 64 && std::memcmp(c, "PX21CGPK", 8) == 0;
        if (ok) { std::memcpy(&versao, c + 8, 4); std::memcpy(&n, c + 12, 4); std::memcpy(&pos, c + 16, 8); std::memcpy(&soma, c + 24, 8); }
        ok = ok && versao == 1u && n <= 10000u && pos >= 64u && pos <= total && uint64_t(n) * 96u == total - pos;
        std::vector<unsigned char> b(ok ? size_t(n) * 96u : 0u);
        ok = ok && irPara(f, pos) && std::fread(b.data(), 1, b.size(), f) == b.size();
        if (ok) { uint64_t h = 1469598103934665603ull; for (const unsigned char x : b) h = (h ^ x) * 1099511628211ull; ok = h == soma; }
        for (uint32_t i = 0; ok && i < n; ++i) {
            const unsigned char *q = b.data() + size_t(i) * 96u; Item it; const void *z = std::memchr(q, 0, 64); if (!z) { ok = false; break; }
            it.nome = reinterpret_cast<const char *>(q); std::memcpy(&it.pos, q + 64, 8); std::memcpy(&it.tam, q + 72, 8);
            ok = !it.nome.empty() && it.pos >= 64u && it.pos <= pos && it.tam <= pos - it.pos; if (ok) r.itens[minusculas(it.nome)] = it;
        }
        std::fclose(f); if (!ok) r.itens.clear(); r.arquivo = p.string();
        std::fprintf(stderr, "[PX21-PACOTE-V80za] %s: %s (%zu itens)\n", r.arquivo.c_str(), ok ? "ok" : "estragado, ignorado", r.itens.size());
        return r;
}
struct Trecho { uint32_t pos, tam, fonte; };
struct Voz { std::string codigo; Pacote pk; std::FILE *f = nullptr; std::unordered_map<std::string, std::vector<Trecho>> falas; };
inline std::vector<std::unique_ptr<Voz>> &lista() {
    static std::vector<std::unique_ptr<Voz>> L = [] {
        std::vector<std::unique_ptr<Voz>> r; std::filesystem::path d; std::error_code ec; std::vector<std::filesystem::path> v;
        if (const char *e = PX21_CHAVE("PX21_IDIOMAS_PASTA"); e && *e) d = e; else if (px21pastas::instalado()) d = px21pastas::raiz() / "languages";
        if (d.empty()) return r;
        for (const auto &x : std::filesystem::directory_iterator(d, ec)) if (x.is_regular_file(ec) && minusculas(x.path().extension().string()) == ".voz") v.push_back(x.path());
        std::sort(v.begin(), v.end());
        for (const auto &p : v) { auto z = std::make_unique<Voz>(); z->codigo = minusculas(p.stem().string()); z->pk = lerPacote(p); if (z->codigo != "en" && !z->pk.itens.empty()) r.push_back(std::move(z)); }
        return r; }();
    return L;
}
inline Voz *porCodigo(const std::string &c) { for (auto &v : lista()) if (v->codigo == c) return v.get(); return nullptr; }
inline Voz *atual() { const int i = px21menu::vozes(); auto &l = lista(); return i > 0 && size_t(i) <= l.size() ? l[size_t(i) - 1u].get() : nullptr; }
// trechos de um pacote, conferidos na 1a leitura (fora dos limites = o pacote fica em ingles)
inline const std::vector<Trecho> &falas(Voz &v, const std::string &nome, uint64_t tamanho) {
    const std::string n = minusculas(nome); const auto ja = v.falas.find(n); if (ja != v.falas.end()) return ja->second;
    auto &r = v.falas[n]; const auto it = v.pk.itens.find(n + ".voz"); if (it == v.pk.itens.end()) return r;
    if (!v.f) v.f = std::fopen(v.pk.arquivo.c_str(), "rb"); 
    const Item &i = it->second; uint32_t c[2] = {}; bool ok = v.f && i.tam >= 8u && irPara(v.f, i.pos) && std::fread(c, 1, 8, v.f) == 8 && c[1] == tamanho && uint64_t(c[0]) * 12u + 8u <= i.tam;
    if (ok) { r.resize(c[0]); ok = std::fread(r.data(), sizeof(Trecho), r.size(), v.f) == r.size(); }
    uint64_t antes = 0; for (const auto &x : r) { ok = ok && x.pos >= antes && uint64_t(x.pos) + x.tam <= tamanho && uint64_t(x.fonte) + x.tam <= i.tam; antes = uint64_t(x.pos) + x.tam; }
    if (!ok) r.clear();
    std::fprintf(stderr, "[PX21-VOZ-V80zg] %s (%s): %zu trechos de fala%s\n", nome.c_str(), v.codigo.c_str(), r.size(), ok ? "" : " (estragado, ignorado)");
    return r;
}
// [a, a+n) do pacote acabou de ser lido em d: poe as falas dubladas por cima. Chamado com a trava do leitor
inline bool aplicar(Voz &v, const std::string &nome, uint64_t tamanho, uint64_t a, uint8_t *d, size_t n) {
    const auto &t = falas(v, nome, tamanho); if (t.empty()) return true;
    const uint64_t b = a + n, base = v.pk.itens.find(minusculas(nome) + ".voz")->second.pos;
    for (auto x = std::upper_bound(t.begin(), t.end(), a, [](uint64_t p, const Trecho &q) { return p < uint64_t(q.pos) + q.tam; }); x != t.end() && x->pos < b; ++x) {
        const uint64_t i = std::max<uint64_t>(a, x->pos), f = std::min<uint64_t>(b, uint64_t(x->pos) + x->tam);
        if (!irPara(v.f, base + x->fonte + (i - x->pos)) || std::fread(d + (i - a), 1, size_t(f - i), v.f) != size_t(f - i)) return false;
    }
    return true;
}
} // namespace px21voz
