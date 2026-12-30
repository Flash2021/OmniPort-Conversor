// V80up (etapa 19, parte 6b): GS reduzido. Antes: leitor de pacotes do GIF, fila de vertices, envios para a VRAM imitada,
// retrato da VRAM, quadro copiado para a CPU, preset de texturas V72 (hoje em px21_texturas_hd.h) e historico de eventos.
// Agora so: renderizador escolhido, apresentacao (registros de video do jogo -> renderizador) e limpeza de alvo.
// So C++17. Portavel.
#include "runtime/gs/gs_frontend.h"
#include "runtime/gs/gs_null_backend.h" // PX21 V80oj (8i)
#include "runtime/reescrita/px21_marcas_pc.h" // PX21 V80nk: backend() para o caminho do PC
#include "runtime/ps2_memory.h"
#include <atomic>
#include <cstring>

GS::GS() : m_backend(std::make_unique<GSNullBackend>()) // V80oj (8i): o GS de CPU e o OpenGL antigo foram apagados
{
    reset();
}

void GS::init(GSRegisters *privRegs)
{
    m_privRegs = privRegs;
    if (!m_backend)
        m_backend = std::make_unique<GSNullBackend>();
    m_backend->Initialize();
    reset();
}

void GS::reset()
{
    std::lock_guard<std::recursive_mutex> lock(m_stateMutex);
    std::memset(m_ctx, 0, sizeof(m_ctx));
    for (int i = 0; i < 2; ++i) // valores iniciais do GS (a limpeza do sceGsSwapDBuff usa estes contextos)
    {
        m_ctx[i].frame.fbw = 10;
        m_ctx[i].scissor = {0, 639, 0, 447};
        m_ctx[i].xyoffset = {0, 0};
    }
    if (m_backend)
    {
        m_backend->Flush();
        m_backend->Sync(GSSyncReason::Reset);
        m_backend->Reset();
    }
}

GSDebugSnapshot GS::getDebugSnapshot() const
{
    // V80up: so a base; px21estadoquadro::retrato (modo 2) poe o estado do PC por cima.
    std::lock_guard<std::recursive_mutex> lock(m_stateMutex);
    GSDebugSnapshot snapshot{};
    snapshot.ctx[0] = m_ctx[0];
    snapshot.ctx[1] = m_ctx[1];
    snapshot.texa = {0u, false, 0u};
    return snapshot;
}

GSPresentationRequest GS::buildPresentationRequestUnlocked() const
{
    GSPresentationRequest request{};
    if (!m_privRegs)
        return request;
    request.pmode = m_privRegs->pmode;
    request.smode2 = m_privRegs->smode2;
    request.dispfb1 = m_privRegs->dispfb1;
    request.display1 = m_privRegs->display1;
    request.dispfb2 = m_privRegs->dispfb2;
    request.display2 = m_privRegs->display2;
    request.bgcolor = m_privRegs->bgcolor;
    request.vsyncTick = m_privRegs->vsyncTick.load(std::memory_order_acquire);
    request.contextFrames[0] = m_ctx[0].frame;
    request.contextFrames[1] = m_ctx[1].frame;
    return request;
}

void GS::latchHostPresentationFrame()
{
    GSPresentationRequest request{};
    {
        std::lock_guard<std::recursive_mutex> lock(m_stateMutex);
        if (!m_backend || !m_privRegs)
            return;
        request = buildPresentationRequestUnlocked();
    }
    std::lock_guard<std::mutex> backendLock(m_backendLifetimeMutex);
    if (!m_backend)
        return;
    m_backend->Flush();
    m_backend->Sync(GSSyncReason::Presentation);
    (void)m_backend->Present(request); // V80qk: o renderizador apresenta direto (sem pixels na CPU)
}

bool GS::clearFramebufferContext(uint32_t contextIndex, uint32_t rgba)
{
    std::lock_guard<std::recursive_mutex> lock(m_stateMutex);
    if (!m_backend)
        return false;
    return m_backend->ClearFramebuffer(m_ctx[(contextIndex != 0u) ? 1 : 0], rgba);
}

void GS::setRasterBackend(std::unique_ptr<GSRasterBackend> backend)
{
    if (!backend)
        backend = std::make_unique<GSNullBackend>();
    std::lock_guard<std::recursive_mutex> lock(m_stateMutex);
    std::lock_guard<std::mutex> backendLock(m_backendLifetimeMutex);
    if (m_backend)
    {
        m_backend->Flush();
        m_backend->Sync(GSSyncReason::Reset);
    }
    m_backend = std::move(backend);
    m_backend->Initialize();
    px21marcaspc::backend().store(m_backend.get(), std::memory_order_release); // PX21 V80nk
}
