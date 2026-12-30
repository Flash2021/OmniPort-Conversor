#pragma once

#include "runtime/gs/gs_backend.h"
#include "runtime/gfx/px21_gfx.h"
#include <memory>

// PX21 V80pe (fim da etapa 8): o antigo "GS nativo" (gs_native_backend) e o RENDERIZADOR do PC: renomeado para px21_renderizador
// (classe Px21Renderizador). As chaves (PX21_GS=nativo) e as etiquetas do log [PX21-GS-NATIVO-*] ficam como estavam.
// PX21 V73: GS nativo. Em vez de emular o rasterizador do GS sobre a VRAM de 4 MB, cada
// alvo de desenho (FRAME) vira uma textura da placa, em resolucao interna maior
// (escala inteira), e cada primitiva vira um desenho da API escolhida (px21_gfx.h).
// A VRAM continua sendo a memoria de referencia para transferencias, paletas e
// texturas; o conteudo dos alvos so desce para ela quando alguem le essa area.
class Px21Renderizador final : public GSRasterBackend
{
public:
    explicit Px21Renderizador(std::unique_ptr<px21gfx::Gravador> device);
    ~Px21Renderizador() override;

    void Initialize() override;
    void Reset() override;
    bool SubmitFamilia5(const GSDrawState &state, const px21render::Familia5Lote &lote) override; // V80bh
    void Flush() override;
    void Sync(GSSyncReason reason) override;
    PresentationFrame Present(const GSPresentationRequest &request) override;
    bool ClearFramebuffer(const GSContext &context, uint32_t rgba) override;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};
