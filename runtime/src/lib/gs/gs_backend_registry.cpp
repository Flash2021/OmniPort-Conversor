// PX21 V73: registro dos backends do GS (ver gs_backend_registry.h).
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_menu.h" // PX21 V80wj
#include "runtime/gs/gs_backend_registry.h"
#include "runtime/gs/px21_renderizador.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace px21gfx { class Gravador; }
namespace px21brilhof4 { void preparar(px21gfx::Gravador *dev); } // V80xk (ps2_memory.cpp)
#include "runtime/reescrita/px21_cg_hd.h" // V80zi
namespace px21cena { void preparar(px21gfx::Gravador *dev); }     // V80xk (px21_efeitos_cena.cpp)
namespace px21gs {

namespace {

std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    s.erase(0, i);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string env(const char *name) {
    const char *v = std::getenv(name);
    return v ? trim(v) : std::string();
}

} // namespace

GraphicsConfig loadGraphicsConfig() {
    GraphicsConfig c;
    std::string fileGs, fileApi, fileScale;
    const char *configPath = PX21_CHAVE("PX21_CONFIG");
    const std::string path = configPath && *configPath ? configPath : "px21_config.ini";
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "gs") fileGs = value;
        else if (key == "api") fileApi = value;
        else if (key == "escala") fileScale = value;
    }

    const std::string gsEnv = env("PX21_GS");
    if (!gsEnv.empty()) { c.gs = gsEnv; c.origin += "gs=ambiente "; }
    else if (!fileGs.empty()) { c.gs = fileGs; c.origin += "gs=" + path + " "; }
    else { c.gs = env("BEN10_GS_BACKEND") == "opengl" ? "emulado" : "cpu"; c.origin += "gs=BEN10_GS_BACKEND "; }
    if (c.gs == "opengl") c.gs = "emulado";

    const std::string api = !env("PX21_GFX_API").empty() ? env("PX21_GFX_API") : fileApi;
    if (!api.empty()) px21gfx::parseApi(api, c.api);

    const std::string scale = !env("PX21_ESCALA").empty() ? env("PX21_ESCALA") : fileScale;
    if (!scale.empty()) {
        const long v = std::strtol(scale.c_str(), nullptr, 10);
        c.scale = uint32_t(std::max(1L, std::min(8L, v)));
    }
    // V80xj: a resolucao do menu vale assim que a janela abre (px21menu::escalaDaTela)
    return c;
}

std::unique_ptr<GSRasterBackend> createBackend(const GraphicsConfig &config) {
    std::string gs = config.gs;
    if (gs == "nativo") {
        std::string why;
        auto device = px21gfx::criarGravador(config.api, config.scale, why); // V80py: gravador de desenhos sobre a px21rhi
        if (device) { px21brilhof4::preparar(device.get()); px21cena::preparar(device.get()); px21cghd::preparar(device.get()); /* V80zi */ } // V80xk: programas nativos prontos antes da 1a imagem
        if (device) return std::make_unique<Px21Renderizador>(std::move(device));
        gs = "emulado";
    }
    // V80oj (8i): o GS emulado (OpenGL antigo) e o de CPU foram apagados; sem placa, nao ha renderizador.
    return nullptr;
}

} // namespace px21gs
