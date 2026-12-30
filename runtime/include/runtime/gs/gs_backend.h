#pragma once

#include "runtime/gs/gs_types.h"

#include <cstdint>
#include <vector>

namespace px21render { struct Familia5Lote; } // V80bh

class GSRasterBackend
{
public:
    virtual ~GSRasterBackend() = default;

    // V80up (19/6b): Submit, LoadClut, envios/leituras de VRAM, TextureFlush e o retrato da transferencia sairam:
    // ninguem desenha nem envia mais pelo GS (tudo vem do EE para o renderizador).
    virtual void Initialize() = 0;
    virtual void Reset() = 0;

    // V80bh: lote da familia 5 da VU1 desenhado pela GPU (vertex shader). false = sem suporte neste
    // estado: quem chamou processa o pacote original como antes.
    virtual bool SubmitFamilia5(const GSDrawState &, const px21render::Familia5Lote &) { return false; }


    virtual void Flush() = 0;
    virtual void Sync(GSSyncReason reason) = 0;
    virtual PresentationFrame Present(const GSPresentationRequest &request) = 0;

    virtual bool ClearFramebuffer(const GSContext &context, uint32_t rgba) = 0;

};
