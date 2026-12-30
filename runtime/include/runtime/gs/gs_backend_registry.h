#pragma once
// PX21 V73: escolha do backend do GS e da API grafica (uma de cada por sessao).
//
// Ordem de prioridade: variavel de ambiente > px21_config.ini > padrao antigo.
//   PX21_GS / gs=        emulado (GS em compute shader, o atual) | nativo (V73) | cpu
//   PX21_GFX_API / api=  opengl | vulkan | d3d11 | d3d12   (so o nativo usa)
//   PX21_ESCALA / escala= 1..8  resolucao interna do nativo (1 = 640x448)
// Sem PX21_GS nem gs=, vale o antigo BEN10_GS_BACKEND (opengl -> emulado; resto -> cpu).
// Arquivo: $PX21_CONFIG ou ./px21_config.ini (linhas chave=valor; # comenta).
#include "runtime/gs/gs_backend.h"
#include "runtime/gfx/px21_gfx.h"
#include <memory>
#include <string>

namespace px21gs {

struct GraphicsConfig {
    std::string gs = "cpu";
    px21gfx::Api api = px21gfx::Api::OpenGL;
    uint32_t scale = 1;
    std::string origin; // de onde veio cada valor (para o log)
};

GraphicsConfig loadGraphicsConfig();

// Cria o backend escolhido. Precisa da janela pronta (contexto GL corrente nesta thread).
// Devolve nullptr para manter o backend atual (cpu). Se o escolhido falhar, cai para o
// GS emulado e depois para a CPU, sempre avisando no log.
std::unique_ptr<GSRasterBackend> createBackend(const GraphicsConfig &config);

} // namespace px21gs
