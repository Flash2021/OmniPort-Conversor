// PX21 V80oj (etapa 5f, 8i): backend do GS que NAO faz nada. Ocupa o lugar enquanto o renderizador do PC (Px21Renderizador) nao foi
// instalado e depois que a janela fecha. Antes era o GS de CPU (rasterizador e VRAM imitados), apagado na 8i: o desenho vem das
// ordens do EE para o renderizador; envios e paletas ficam na loja do PC; nada le nem escreve a VRAM imitada.
#pragma once
#include "runtime/gs/gs_backend.h"
#include "runtime/gs/ps2_gs_memory.h"
#include <mutex>

// V80oj2: as tabelas de enderecamento do GS (usadas pela decodificacao das texturas do EE e pelos arranjos de pagina) eram
// iniciadas pelo GS de CPU apagado; agora aqui, uma vez so.
inline void px21IniciarTabelasGs() { static std::once_flag f; std::call_once(f, [] { GSMem::InitLookupTables(); }); }

class GSNullBackend final : public GSRasterBackend {
public:
    GSNullBackend() { px21IniciarTabelasGs(); }
    void Initialize() override {}
    void Reset() override {}
    void Flush() override {}
    void Sync(GSSyncReason) override {}
    PresentationFrame Present(const GSPresentationRequest &) override { return PresentationFrame{}; }
    bool ClearFramebuffer(const GSContext &, uint32_t) override { return false; }
};
