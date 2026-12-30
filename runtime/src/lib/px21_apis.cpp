// PX21 V80ui: ver include/runtime/reescrita/px21_apis.h
#include "runtime/reescrita/px21_apis.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#if defined(PX21_TEM_SDL2)
#include <SDL.h>
#endif

namespace px21rhi { // nos arquivos de cada backend
bool testarOpenGL(bool compativel, bool es, std::string &motivo);
#if defined(PX21_TEM_VULKAN)
bool testarVulkan(std::string &motivo);
#endif
#if defined(_WIN32)
bool testarD3D11(std::string &motivo);
bool testarD3D12(std::string &motivo);
#endif
}

namespace px21apis {
namespace {
struct Estado { std::vector<std::string> boas; std::string atual; bool automatica = false; };
Estado &est() { static Estado e; return e; }
std::string var(const char *k) { const char *e = std::getenv(k); return e ? e : ""; }
void por(const char *k, const char *v) {
#if defined(_WIN32)
    _putenv_s(k, v);
#else
    setenv(k, v, 1);
#endif
}
// da melhor para a pior nesta plataforma (ordem do automatico)
std::vector<std::string> daPlataforma() {
#if defined(__APPLE__)
    return {"metal"};
#elif defined(__ANDROID__)
    return {"vulkan", "opengl_es"};
#elif defined(_WIN32)
    return {"vulkan", "d3d12", "d3d11", "opengl", "opengl_compativel"};
#else
    return {"vulkan", "opengl", "opengl_compativel"};
#endif
}
bool testar(const std::string &a, std::string &motivo) {
    if (a == "opengl") return px21rhi::testarOpenGL(false, false, motivo);
    if (a == "opengl_compativel") return px21rhi::testarOpenGL(true, false, motivo);
    if (a == "opengl_es") return px21rhi::testarOpenGL(false, true, motivo);
#if defined(PX21_TEM_VULKAN)
    if (a == "vulkan") return px21rhi::testarVulkan(motivo);
#endif
#if defined(_WIN32)
    if (a == "d3d11") return px21rhi::testarD3D11(motivo);
    if (a == "d3d12") return px21rhi::testarD3D12(motivo);
#endif
    if (a == "metal") return true; // todo Mac/iPhone aceito tem Metal
    motivo = "nao incluida nesta compilacao"; return false;
}
void usar(const std::string &a) {
    est().atual = a;
    por("PX21_GFX_API", a.rfind("opengl", 0) == 0 ? "opengl" : a.c_str());
    por("PX21_GL_COMPAT", a == "opengl_compativel" ? "1" : "0"); por("PX21_GL_ES", a == "opengl_es" ? "1" : "0");
}
} // namespace

void escolher() {
    Estado &e = est(); const auto t0 = std::chrono::steady_clock::now();
    std::string pedida = var("PX21_GFX_API"); std::transform(pedida.begin(), pedida.end(), pedida.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (pedida == "vk") pedida = "vulkan"; if (pedida == "gl") pedida = "opengl";
    if (pedida == "opengl") { if (var("PX21_GL_COMPAT") == "1") pedida = "opengl_compativel"; else if (var("PX21_GL_ES") == "1") pedida = "opengl_es"; }
    e.automatica = pedida.empty() || pedida == "automatico"; e.boas.clear();
    std::string relato;
    for (const std::string &a : daPlataforma()) { std::string m; const bool ok = testar(a, m); if (ok) e.boas.push_back(a); relato += " " + a + (ok ? "=sim" : "=nao(" + m + ")"); }
    const bool tem = std::find(e.boas.begin(), e.boas.end(), pedida) != e.boas.end();
    if (tem) usar(pedida); else if (!e.boas.empty()) usar(e.boas.front()); else if (e.automatica) usar(daPlataforma().back()); else e.atual = pedida;
    std::fprintf(stderr, "[PX21-APIS-V80ui]%s | pedida=%s usada=%s (%lld ms)\n", relato.c_str(), e.automatica ? "automatico" : pedida.c_str(), e.atual.c_str(),
                 (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
}
bool funciona(const char *ini) {
    const Estado &e = est(); if (std::strcmp(ini, "automatico") == 0) return true;
    return std::find(e.boas.begin(), e.boas.end(), ini) != e.boas.end();
}
bool automatica() { return est().automatica; }
bool emUso(const char *ini) { // V82a
    const Estado &e = est(); return std::strcmp(ini, "automatico") == 0 ? e.boas.empty() || e.boas.front() == e.atual : e.atual == ini;
}
bool proxima() {
    Estado &e = est(); e.boas.erase(std::remove(e.boas.begin(), e.boas.end(), e.atual), e.boas.end());
    const std::string falhou = e.atual; if (e.boas.empty()) return false;
    usar(e.boas.front()); std::fprintf(stderr, "[PX21-APIS-V80ui] %s falhou ao abrir; tentando %s\n", falhou.c_str(), e.atual.c_str());
    return true;
}
void avisarSemApi() {
    std::fprintf(stderr, "[PX21-APIS-V80ui] nenhuma API grafica funcionou\n");
#if defined(PX21_TEM_SDL2)
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ben 10: Protector of Earth - OmniPort", "Nenhuma API gráfica compatível foi encontrada (Vulkan 1.3 ou OpenGL 3.3).\nAtualize o driver da placa de vídeo.", nullptr);
#endif
}
} // namespace px21apis
