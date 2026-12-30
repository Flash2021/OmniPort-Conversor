// Saves em arquivos do PC: um por slot, com conferencia e troca segura (grava ao lado e renomeia). Gerado de px21_saves.cpp.
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_saves_pc.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <future>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace px21saves {
namespace {
fs::path g_pasta;
uint64_t fnv(const uint8_t *p, size_t n) { uint64_t h = 1469598103934665603ull; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }

struct Cabecalho { char marca[8]; uint32_t versao, tamanho; uint64_t conferencia; int64_t hora; uint8_t zero[32]; };
static_assert(sizeof(Cabecalho) == 64);

const fs::path &pasta() { static const fs::path p = [] { fs::path x = g_pasta; std::error_code ec; fs::create_directories(x, ec); return x; }(); return p; }
// Linux diferencia maiusculas: "Slot1.SAV" renomeado a mao tambem vale
fs::path arquivo(uint32_t slot) {
    const std::string nome = "slot" + std::to_string(slot + 1) + ".sav"; std::error_code ec;
    const fs::path certo = pasta() / nome; if (fs::exists(certo, ec)) return certo;
    for (fs::directory_iterator it(pasta(), ec), fim; !ec && it != fim; it.increment(ec)) {
        std::string n = it->path().filename().string(); for (char &c : n) if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (n == nome) return it->path();
    }
    return certo;
}
Lido ler(const fs::path &p, uint8_t *dados, uint32_t kSlot) {
    std::error_code ec; if (!fs::is_regular_file(p, ec)) return Lido::nenhum;
#if defined(_WIN32)
    std::FILE *f = _wfopen(p.c_str(), L"rb");
#else
    std::FILE *f = std::fopen(p.c_str(), "rb");
#endif
    if (!f) return Lido::estragado;
    Cabecalho c{}; std::vector<uint8_t> d(kSlot + 1);
    const bool ok = std::fread(&c, 1, sizeof c, f) == sizeof c && !std::memcmp(c.marca, px21jogo::kMarcaSave, 8) && c.versao == 1 && c.tamanho == kSlot &&
                    std::fread(d.data(), 1, d.size(), f) == kSlot && fnv(d.data(), kSlot) == c.conferencia;
    std::fclose(f); if (!ok) return Lido::estragado;
    std::memcpy(dados, d.data(), kSlot); return Lido::ok;
}
bool gravar(const fs::path &p, const std::vector<uint8_t> &dados) {
    Cabecalho c{}; std::memcpy(c.marca, px21jogo::kMarcaSave, 8); c.versao = 1; c.tamanho = uint32_t(dados.size()); c.conferencia = fnv(dados.data(), dados.size()); c.hora = int64_t(std::time(nullptr));
    fs::path t = p; t += ".tmp"; std::error_code ec;
#if defined(_WIN32)
    std::FILE *f = _wfopen(t.c_str(), L"wb");
#else
    std::FILE *f = std::fopen(t.c_str(), "wb");
#endif
    bool ok = f && std::fwrite(&c, 1, sizeof c, f) == sizeof c && std::fwrite(dados.data(), 1, dados.size(), f) == dados.size() && std::fflush(f) == 0;
#if defined(_WIN32)
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    if (f && std::fclose(f) != 0) ok = false;
    if (ok) { fs::rename(t, p, ec); ok = !ec; }
    if (!ok) { fs::remove(t, ec); std::fprintf(stderr, "[PX21-SAVES-V80ww] ERRO ao gravar %s\n", p.string().c_str()); }
    return ok;
}

} // namespace
void definirPasta(const fs::path &p) { g_pasta = p; }
Lido lerSlot(uint32_t slot, uint8_t *dados, uint32_t tamanho) { return ler(arquivo(slot), dados, tamanho); }
bool gravarSlot(uint32_t slot, const std::vector<uint8_t> &dados) { return gravar(arquivo(slot), dados); }
} // namespace px21saves
