#pragma once
// PX21 V80za (pedido do usuario 23/12/2026): AS CGs NUM ARQUIVO SO (CGs/cgs.pak, feito por roteiros/criar_cgs_pak.py). Para cada CG:
//   nome.webm = a versao HD (1440x1080, 60 quadros);  nome.som = a trilha de som original do jogo, sem perda, num .bik sem imagem.
// Nao tem o video original (640x448). Um arquivo solto em CGs/ ou CGs/HD/ vale mais que o do pacote (para trocar uma CG).
// Cabecalho de 64 bytes: "PX21CGPK", u32 versao, u32 quantos, u64 posicao do indice, u64 FNV-1a do indice; itens de 96 bytes. Tudo
// conferido antes de usar: estragado = ignorado. Portavel (C++17, little-endian).
#include "runtime/px21_wad_folder_v71.h" // folderCgs
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
namespace px21cgspak {
inline const std::string kMarca = "cgs.pak:"; // caminho de um item: kMarca + nome
using px21voz::Item; using px21voz::Pacote; using px21voz::irPara; using px21voz::minusculas; // V80zg: a leitura do recipiente mudou para px21_voz.h
inline const Pacote &pacote() {
    static const Pacote pk = [] { const char *d = px21WadFolderV71::folderCgs(); return d ? px21voz::lerPacote(std::filesystem::path(d) / "cgs.pak") : Pacote(); }();
    return pk;
}
inline const Item *achar(const std::string &nome) { const auto &m = pacote().itens; const auto it = m.find(minusculas(nome)); return it == m.end() ? nullptr : &it->second; }
inline bool doPak(const std::string &caminho) { return caminho.compare(0, kMarca.size(), kMarca) == 0; }
struct Fonte { // um item aberto
    std::FILE *f = nullptr; uint64_t base = 0, tam = 0, pos = 0;
    Fonte() = default; Fonte(const Fonte &) = delete; Fonte &operator=(const Fonte &) = delete;
    ~Fonte() { if (f) std::fclose(f); }
    size_t ler(uint8_t *d, size_t n) { if (pos >= tam) return 0; if (n > tam - pos) n = size_t(tam - pos); const size_t k = std::fread(d, 1, n, f); pos += k; return k; }
    bool ir(int64_t p) { if (p < 0 || uint64_t(p) > tam || !irPara(f, base + uint64_t(p))) return false; pos = uint64_t(p); return true; }
};
inline std::unique_ptr<Fonte> abrir(const std::string &caminho) {
    // V80zg: "cgs.pak:voz:<codigo>:nome.som" = a trilha dublada, de languages/<codigo>.voz
    std::string nome = caminho.substr(kMarca.size()); const Pacote *pk = &pacote();
    if (nome.compare(0, 4, "voz:") == 0) { const size_t q = nome.find(':', 4); if (q == std::string::npos) return nullptr; const auto *v = px21voz::porCodigo(nome.substr(4, q - 4)); if (!v) return nullptr; pk = &v->pk; nome.erase(0, q + 1); }
    const auto it = pk->itens.find(minusculas(nome)); if (it == pk->itens.end()) return nullptr; const Item *i = &it->second;
    auto r = std::make_unique<Fonte>(); r->f = std::fopen(pk->arquivo.c_str(), "rb"); if (!r->f) return nullptr;
    r->base = i->pos; r->tam = i->tam; if (!r->ir(0)) return nullptr; return r;
}
} // namespace px21cgspak
