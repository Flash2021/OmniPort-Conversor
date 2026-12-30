#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_fase.h"
// PX21 V71: GAME.WAD a partir de uma pasta do PC.
//
// O jogo continua pedindo setores do GAME.WAD (o GAME.DIR guarda nome, tamanho e
// setor de cada um dos 423 arquivos). Com PX21_WAD_PASTA_V71 apontando para uma
// pasta, todo arquivo do GAME.DIR que existir nela com o MESMO tamanho e lido de la;
// o resto continua vindo do GAME.WAD. Assim um arquivo trocado (ferramentas_wad/
// wad.py montar) entra no jogo sem regravar o WAD, e com a pasta completa
// (wad.py extrair-tudo) o GAME.WAD pode virar um arquivo esparso do mesmo tamanho
// (wad.py esparso), sem conteudo no disco.
// Arquivo da pasta com tamanho diferente do GAME.DIR e ignorado (mudaria os setores
// de todos os arquivos seguintes) e aparece no log [PX21-WAD-PASTA-V71].
// Os dois leitores de disco usam esta camada: o do IOP (PS2IopHostAdapter::
// readHostFile) e o do EE (readHostRange em Kernel/Stubs/Helpers/Support.h).
#include <algorithm>
#include <cctype>
#include <chrono> // V80lc
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#include "runtime/reescrita/px21_voz.h" // V80zg

namespace px21WadFolderV71 {

struct Entry {
    uint64_t start = 0, size = 0;   // bytes dentro do GAME.WAD
    std::filesystem::path loose;    // vazio: sem arquivo na pasta
    std::FILE *stream = nullptr;
    std::string name;               // V80lc: nome no GAME.DIR (para o log dos videos)
    int fase = 0;                   // V80xx: NN_MM.pss -> NNMM (px21_fase.h)
    bool video = false;             // V80lc: .BIK (CG); corrigido: .pss sao pacotes BIGB, nao video
};

struct State {
    std::mutex mutex;
    bool initialized = false;
    std::vector<Entry> entries;     // ordenadas por inicio
    uint64_t servedReads = 0;
    const Entry *ultimoVideo = nullptr; // V80lc
};

inline State &state() { static State s; return s; }
inline std::chrono::steady_clock::time_point inicioV80lc() { static const auto t = std::chrono::steady_clock::now(); return t; } // V80lc

inline bool isWadPath(const std::filesystem::path &path) {
    std::string name = path.filename().string();
    for (auto &c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
    return name == "GAME.WAD";
}

inline const char *folder() {
    static const char *const value = [] {
        const char *v = PX21_CHAVE("PX21_WAD_PASTA_V71");
        return (v && *v) ? v : nullptr;
    }();
    return value;
}

// PX21 V80wg: pasta dos videos (.bik) separada dos outros arquivos (CGs/ do jogo instalado); nula = tudo em folder()
inline const char *folderCgs() {
    static const char *const value = [] { const char *v = PX21_CHAVE("PX21_CGS_PASTA"); return (v && *v) ? v : nullptr; }();
    return value;
}

// GAME.DIR ao lado do GAME.WAD pedido (mesmo diretorio do caminho usado pelo jogo).
inline void initLocked(State &s, const std::filesystem::path &wadPath) {
    s.initialized = true;
    (void)inicioV80lc(); // V80lc: marca o tempo zero na 1a leitura do disco
    const auto dirPath = wadPath.parent_path() / "GAME.DIR";
    std::FILE *f = std::fopen(dirPath.string().c_str(), "rb");
    if (!f) {
        return;
    }
    uint32_t count = 0;
    if (std::fread(&count, 4, 1, f) != 1 || count > 100000u) { std::fclose(f); return; }
    unsigned loose = 0;
    for (uint32_t i = 0; i < count; ++i) {
        unsigned char raw[72];
        if (std::fread(raw, 1, 72, f) != 72) break;
        char name[65] = {};
        std::memcpy(name, raw, 64);
        uint32_t size = 0, lsn = 0;
        std::memcpy(&size, raw + 64, 4);
        std::memcpy(&lsn, raw + 68, 4);
        Entry e;
        e.start = uint64_t(lsn) * 2048u;
        e.size = size;
        e.name = name; // V80lc
        { std::string up = e.name; for (auto &c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
          e.video = up.size() > 4u && up.compare(up.size() - 4u, 4u, ".BIK") == 0;
          if (up.size() == 9u && up.compare(5u, 4u, ".PSS") == 0 && up[2] == '_' && std::isdigit((unsigned char)up[0]) && std::isdigit((unsigned char)up[1]) && std::isdigit((unsigned char)up[3]) && std::isdigit((unsigned char)up[4]))
              e.fase = (up[0] - '0') * 1000 + (up[1] - '0') * 100 + (up[3] - '0') * 10 + (up[4] - '0');
          if (e.fase / 100 == 99 || e.fase % 100 == 99) e.fase = 0; } // V80xx: 99_MM e NN_99 sao pacotes comuns (lidos depois da fase), nao fases // V80lc: CGs sao Bink (.bik); os .pss sao pacotes BIGB (dados da fase)
        std::error_code error;
        auto candidate = std::filesystem::path(folder()) / name;
        if (e.video && folderCgs()) { const auto cg = std::filesystem::path(folderCgs()) / name; if (std::filesystem::is_regular_file(cg, error)) candidate = cg; } // V80wg
        if (std::filesystem::is_regular_file(candidate, error)) {
            const auto actual = std::filesystem::file_size(candidate, error);
            if (!error && actual == size) { e.loose = candidate; ++loose; }
            else {
                
                std::fprintf(stderr, "[PX21-WAD-PASTA-V71] IGNORADO %s: tamanho %llu, GAME.DIR espera %u\n",
                             name, static_cast<unsigned long long>(error ? 0u : actual), size);
            }
        }
        s.entries.push_back(std::move(e));
    }
    std::fclose(f);
    std::sort(s.entries.begin(), s.entries.end(), [](const Entry &a, const Entry &b) { return a.start < b.start; });
}

// Depois de ler [offset, offset+size) do GAME.WAD em dst, substitui os trechos que
// pertencem a arquivos presentes na pasta. Devolve false so em erro de leitura.
inline bool overlay(const std::filesystem::path &wadPath, uint64_t offset, uint8_t *dst, size_t size) {
    if (!folder() || !dst || size == 0u || !isWadPath(wadPath))
        return true;
    px21voz::Voz *const voz = px21voz::atual(); // V80zg: nulo = vozes em ingles
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.initialized)
        initLocked(s, wadPath);
    const uint64_t end = offset + size;
    auto it = std::upper_bound(s.entries.begin(), s.entries.end(), offset,
                               [](uint64_t value, const Entry &e) { return value < e.start; });
    if (it != s.entries.begin()) --it;
    for (; it != s.entries.end() && it->start < end; ++it) {
        { // PX21 V80lc: qual CG (.BIK) o jogo comecou a ler (outro video, ou o mesmo lido de novo do comeco), com o tempo desde a
          // 1a leitura do disco (~ inicio do programa; o elapsedMs do [PX21-COSTS-V9] conta do mesmo ponto, +- 1 s)
            const uint64_t a0 = std::max(offset, it->start), b0 = std::min(end, it->start + it->size);
            // so no comeco do arquivo (1o MB): o video e lido aos pedacos, com outros arquivos no meio, e nao deve repetir a linha
            if (it->video && a0 < b0 && a0 - it->start < (uint64_t(1) << 20) && (s.ultimoVideo != &*it || a0 == it->start)) {
                const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioV80lc()).count();
            }
            if (it->video && a0 < b0) s.ultimoVideo = &*it;
            if (!it->video && a0 < b0 && a0 == it->start) px21hdcena::lendoPacote(it->name); // V80zi
            if (it->fase && a0 < b0 && a0 == it->start && px21fase::atual().exchange(it->fase) != it->fase) // V80xx: comecou a ler o pacote de uma fase
              { std::fprintf(stderr, "[PX21-FASE-V80xx] fase %s\n", it->name.c_str());
                px21fasepainel::naFase.store(it->name.rfind("52_05", 0) == 0, std::memory_order_relaxed);
                px21fasepainel::naRua33.store(it->name.rfind("33_", 0) == 0, std::memory_order_relaxed); } // V80zzd
        }
        if (it->loose.empty()) continue;
        const uint64_t a = std::max(offset, it->start), b = std::min(end, it->start + it->size);
        if (a >= b) continue;
        if (!it->stream) {
            it->stream = std::fopen(it->loose.string().c_str(), "rb");
            if (!it->stream) return false;
        }
#if defined(_WIN32)
        if (_fseeki64(it->stream, static_cast<int64_t>(a - it->start), SEEK_SET) != 0 ||
#else
        if (fseeko(it->stream, static_cast<off_t>(a - it->start), SEEK_SET) != 0 ||
#endif
            std::fread(dst + (a - offset), 1, size_t(b - a), it->stream) != size_t(b - a))
            return false;
        if (voz && !it->video && !px21voz::aplicar(*voz, it->name, it->size, a - it->start, dst + (a - offset), size_t(b - a))) return false; // V80zg
        
        ++s.servedReads;
    }
    return true;
}

} // namespace px21WadFolderV71
