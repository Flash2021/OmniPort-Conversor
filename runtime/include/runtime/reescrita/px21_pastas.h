#pragma once
// PX21 V80wg (organizacao das pastas): o jogo instalado numa pasta so, no modelo do usuario (18/12/2026):
//   <pasta do jogo>/
//     Ben10            executavel (Ben10.exe no Windows)
//     bibliotecas/     .so que o sistema nao tem (no Windows as .dll ficam ao lado do .exe)
//     dados/           arquivos do jogo que nao sao video (programa, modulos, fases, sons), extraidos da ISO do usuario
//     CGs/             videos (.bik)
//     textures/        V80wh: um pacote por subpasta (Original, 4k, ...), escolhido no menu; sem pacote = texturas da ISO
//     hud/             imagens de HUD e menu trocadas pelo usuario
//     languages/       traducoes
//     gamepad/         perfis de controle
//     config/          px21.ini (opcoes do menu)
//     saves/           cartao de memoria (uma pasta por jogo salvo)
//     cache/           shaders prontos da placa (pode apagar: o jogo refaz)
// A pasta e reconhecida por dados/slus_216.61 ao lado do executavel. Sem isso (pasta de desenvolvimento) nada muda: os caminhos
// continuam vindo das variaveis e do ~/.config, ~/.cache. Uma variavel de ambiente ja definida sempre ganha (testes).
// Portabilidade: Linux, Windows e macOS (caminho do executavel pelo sistema, nao pelo argv[0]).
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "runtime/reescrita/px21_windows.h" // V81w
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace px21pastas {
namespace fs = std::filesystem;
constexpr const char *kPrograma = px21jogo::kPrograma;

inline fs::path doExecutavel(const char *argv0) {
    std::error_code ec; fs::path p;
#if defined(_WIN32)
    wchar_t b[4096]; const DWORD n = GetModuleFileNameW(nullptr, b, 4096); if (n && n < 4096) p = fs::path(std::wstring(b, n));
#elif defined(__APPLE__)
    char b[4096]; uint32_t n = sizeof b; if (_NSGetExecutablePath(b, &n) == 0) p = fs::weakly_canonical(b, ec);
#else
    p = fs::read_symlink("/proc/self/exe", ec);
#endif
    if (p.empty()) p = fs::weakly_canonical(argv0 ? argv0 : ".", ec);
    return p.parent_path();
}
inline fs::path &raiz() { static fs::path r; return r; } // vazia = pasta de desenvolvimento
inline bool instalado() { return !raiz().empty(); }

inline void padrao(const char *nome, const std::string &valor) {
    if (const char *v = std::getenv(nome); v && *v) return; // variavel ja definida ganha
#if defined(_WIN32)
    _putenv_s(nome, valor.c_str());
#else
    setenv(nome, valor.c_str(), 1);
#endif
}

// ---- V80wh: pacotes de textura. Cada subpasta de textures/ e um pacote; o nome da pasta e o nome no menu. ----
inline std::string minusc(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
// subpasta pelo nome, sem diferenciar maiusculas (4k = 4K); vazia = nao existe
inline fs::path pastaTexturas(const std::string &nome) {
    std::error_code ec;
    if (!instalado()) return {};
    for (const auto &e : fs::directory_iterator(raiz() / "textures", ec))
        if (e.is_directory(ec) && minusc(e.path().filename().string()) == minusc(nome)) return e.path();
    return {};
}
inline bool temPacote(const fs::path &p) { std::error_code ec; return !p.empty() && (fs::is_regular_file(p / "texturas.pak", ec) || fs::is_regular_file(p / "manifesto.tsv", ec)); } // V80wi: .pak
// nomes para o menu: "Original" sempre (sem pacote nela, valem as texturas da ISO); as outras so quando tem um pacote dentro
inline const std::vector<std::string> &pacotesTexturas() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> r; std::error_code ec;
        if (instalado()) for (const auto &e : fs::directory_iterator(raiz() / "textures", ec)) {
            const std::string n = e.path().filename().string();
            if (e.is_directory(ec) && minusc(n) != "original" && temPacote(e.path())) r.push_back(n);
        }
        std::sort(r.begin(), r.end()); r.insert(r.begin(), "Original");
        return r;
    }();
    return v;
}
// depois do px21.ini: a chave "texturas" (PX21_TEXTURAS) escolhe a subpasta; pacote ausente = texturas da ISO
inline void escolherTexturas() {
    if (!instalado()) return;
    const char *v = PX21_CHAVE("PX21_TEXTURAS"); const std::string nome = v && *v ? v : "Original";
    const fs::path p = pastaTexturas(nome); const bool tem = temPacote(p);
    if (tem) padrao("PX21_TEXTURAS_PRESET", p.string());
    std::fprintf(stderr, "[PX21-TEXTURAS-V80wh] escolhida: %s (%s)\n", nome.c_str(), tem ? "pacote" : "sem pacote: texturas do jogo");
}

// Primeira coisa do main(), antes de qualquer leitura de chave.
inline void preparar(const char *argv0) {
    std::error_code ec;
    const fs::path r = doExecutavel(argv0);
    if (r.empty() || !fs::is_regular_file(r / "dados" / kPrograma, ec)) return;
    raiz() = r;
    for (const char *d : {"config", "saves", "cache", "CGs", "textures", "hud", "languages", "gamepad"}) fs::create_directories(r / d, ec);
    padrao("PX21_WAD_PASTA_V71", (r / "dados").string());
    padrao("PX21_CGS_PASTA", (r / "CGs").string());
    padrao("PX21_HUD_PASTA", (r / "hud").string()); padrao("PX21_GAMEPAD_PASTA", (r / "gamepad").string()); // V80wq
    padrao("PX21_SAVES_PASTA", (r / "saves").string());
    padrao("PX21_CACHE_PASTA", (r / "cache").string());
    padrao("PX21_CONFIG_PASTA", (r / "config").string());
    for (const char *d : {"Original", "4k"}) if (pastaTexturas(d).empty()) fs::create_directories(r / "textures" / d, ec); // V80wh
    // As chaves que os roteiros de desenvolvimento (jogar.sh, repetir.sh, rodar_v48.sh) passavam: aqui sao o padrao do jogo.
    static const char *const ligadas[] = {"PX21_LEITOR_GIF", "PX21_MARCAS_PC", "PX21_VIF1_DESLIGADA", "PX21_QUADRO_NATIVO", "PX21_2D_DIRETO", "PX21_COPIA_BRILHO",
        "PX21_MODELOS_GPU", "PX21_5F_CENARIO", "PX21_5F_MODELOS", "PX21_APRES_PRETO", "PX21_5F_TEXTURA_EE", "PX21_5F_RESTO", "PX21_TEXTURA_EE_GERAL", "PX21_5F_PACOTES_EE",
        "PX21_PARTICULAS_F7", "PX21_BRILHO_PC", "PX21_BLOOM_PC", "PX21_SKIN_GPU", "PX21_MARCAS_FALTANTES", "PX21_BRILHO_NITIDO", "PX21_BRILHO_MODERNO", "PX21_LUZ_PIXEL",
        "PX21_CORTE_VRAM", "PX21_SEM_RESERVAS", "PX21_PACOTES_VIF1_NORMAL", "PX21_ESTADO_LOTES_EE", "PX21_ESTADO_MODELOS_EE", "PX21_ALVOS_EE"};
    for (const char *n : ligadas) padrao(n, "1");
    padrao("PX21_LOJA_ENVIOS", "2"); padrao("PX21_ESTADO_QUADRO", "2"); padrao("PX21_JANELA", "sdl");
    padrao("PX21_GS", "nativo"); padrao("BEN10_GS_BACKEND", "opengl"); padrao("BEN10_DIAGNOSTICS", "0");
    padrao("PX21_PERFORMANCE_COUNTERS", "0"); padrao("PX21_FINE_PROFILE_V43", "0"); padrao("PX21_ASSET_IO_V42", "0");
    padrao("PX21_AUDIO_PAYLOADS", "0"); padrao("B10OR_NATIVE_MOVIE_WAIT_V31", "0");
    std::fprintf(stderr, "[PX21-PASTAS-V80wg] jogo instalado em %s\n", r.string().c_str());
}
inline fs::path programa() { return instalado() ? raiz() / "dados" / kPrograma : fs::path(); }

// pasta dos shaders prontos e listas da placa; vazia = sem cache
inline const std::string &cache() {
    static const std::string c = []() -> std::string {
        std::error_code ec; fs::path p;
        if (const char *v = PX21_CHAVE("PX21_CACHE_PASTA"); v && *v) p = v;
#if defined(_WIN32)
        else if (const char *l = std::getenv("LOCALAPPDATA"); l && *l) p = fs::path(l) / "px21";
#else
        else if (const char *h = std::getenv("HOME"); h && *h) p = fs::path(h) / ".cache" / "px21";
#endif
        if (p.empty()) return {};
        fs::create_directories(p / "spirv", ec);
        return p.string();
    }();
    return c;
}
inline std::string noCache(const char *nome) { return cache().empty() ? std::string() : cache() + "/" + nome; }
// opcoes da instalacao (vazio = usar o do usuario, ~/.config ou %APPDATA%). V80xv: config/settings.ini, antes px21.ini
inline fs::path ini() { const char *v = PX21_CHAVE("PX21_CONFIG_PASTA"); return v && *v ? fs::path(v) / "settings.ini" : fs::path(); }
inline fs::path iniControles() { const fs::path p = ini(); return p.empty() ? p : p.parent_path() / "controllers.ini"; } // V80xv: vibracao medida
inline fs::path saves() { const char *v = PX21_CHAVE("PX21_SAVES_PASTA"); return v && *v ? fs::path(v) : fs::path(); }
} // namespace px21pastas
