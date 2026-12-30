// PX21 V80zn: XeSS 3.0.2 no Direct3D 12: ampliacao temporal, geracao de quadros (XeSS-FG, 2x a 4x) e XeLL (menos atraso; a Intel obriga junto
// com a geracao). DLLs oficiais abertas da pasta "bibliotecas" ao lado do jogo; sem elas tudo responde "nao tem". NAO TESTADO em placa: escrito
// pelos cabecalhos oficiais, so a sintaxe foi conferida (MinGW).
// Convencoes iguais as do Vulkan: movimento = posicao anterior - atual em pixels da cena; tremor em pixels; profundidade invertida.
#pragma once
#if defined(_WIN32) && defined(PX21_TEM_XESS12)
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_menu.h"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <cmath>
#include <cstdio>
#include <string>
#include "xess/xess_d3d12.h"
#include "xess_fg/xefg_swapchain_d3d12.h"
#include "xell/xell.h"
#include "xell/xell_d3d12.h"
namespace px21xe12 {
inline HMODULE abrir(const wchar_t *nome) { // so da pasta do jogo, nunca do PATH
    wchar_t b[4096]; const DWORD n = GetModuleFileNameW(nullptr, b, 4096); std::wstring p(b, n); const size_t k = p.find_last_of(L"\\/"); p = p.substr(0, k == std::wstring::npos ? 0 : k + 1) + L"bibliotecas\\" + nome;
    return LoadLibraryExW(p.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); }
#define PX21_X_XESS(X) X(xessD3D12CreateContext) X(xessD3D12Init) X(xessD3D12Execute) X(xessDestroyContext) X(xessGetOptimalInputResolution)
#define PX21_X_XEFG(X) X(xefgSwapChainD3D12CreateContext) X(xefgSwapChainD3D12InitFromSwapChainDesc) X(xefgSwapChainD3D12GetSwapChainPtr) X(xefgSwapChainD3D12TagFrameResource) X(xefgSwapChainGetProperties) \
    X(xefgSwapChainTagFrameConstants) X(xefgSwapChainSetEnabled) X(xefgSwapChainSetPresentId) X(xefgSwapChainGetLastPresentStatus) X(xefgSwapChainDestroy) X(xefgSwapChainSetLatencyReduction) \
    X(xefgSwapChainSetNumInterpolatedFrames) X(xefgSwapChainSetUiCompositionState)
#define PX21_X_XELL(X) X(xellD3D12CreateContext) X(xellDestroyContext) X(xellSetSleepMode) X(xellSleep) X(xellAddMarkerData)
struct Dlls {
    bool xess = false, fg = false;
#define X(f) decltype(&::f) f = nullptr;
    PX21_X_XESS(X) PX21_X_XEFG(X) PX21_X_XELL(X)
#undef X
    Dlls() {
        bool ok; HMODULE h;
#define X(f) ok = (f = reinterpret_cast<decltype(f)>(reinterpret_cast<void *>(GetProcAddress(h, #f)))) != nullptr && ok;
        if ((h = abrir(L"libxess.dll"))) { ok = true; PX21_X_XESS(X) xess = ok; }
        bool ll = false; if ((h = abrir(L"libxell.dll"))) { ok = true; PX21_X_XELL(X) ll = ok; }
        if (ll && (h = abrir(L"libxess_fg.dll"))) { ok = true; PX21_X_XEFG(X) fg = ok; }
#undef X
    }
};
inline Dlls &dlls() { static Dlls d; return d; }

class Ampliador {
public:
    ~Ampliador() { if (c) dlls().xessDestroyContext(c); }
    static bool serve(ID3D12Device *d) { if (!dlls().xess) return false; xess_context_handle_t c = nullptr; const bool ok = int(dlls().xessD3D12CreateContext(d, &c)) >= 0 && c; if (c) dlls().xessDestroyContext(c); return ok; }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) const { return w == m_w && h == m_h && sw == m_sw && sh == m_sh; }
    bool preparar(ID3D12Device *d, uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) {
        if (!dlls().xess || int(dlls().xessD3D12CreateContext(d, &c)) < 0 || !c) return false;
        const xess_2d_t alvo{sw, sh}; // so aceita a cena dentro da faixa de um dos modos: do mais nitido para o mais leve
        for (auto q : {XESS_QUALITY_SETTING_AA, XESS_QUALITY_SETTING_ULTRA_QUALITY_PLUS, XESS_QUALITY_SETTING_ULTRA_QUALITY, XESS_QUALITY_SETTING_QUALITY, XESS_QUALITY_SETTING_BALANCED, XESS_QUALITY_SETTING_PERFORMANCE, XESS_QUALITY_SETTING_ULTRA_PERFORMANCE}) {
            xess_2d_t bom{}, menor{}, maior{}; if (int(dlls().xessGetOptimalInputResolution(c, &alvo, q, &bom, &menor, &maior)) < 0 || w < menor.x || h < menor.y || w > maior.x || h > maior.y) continue;
            xess_d3d12_init_params_t p{}; p.outputResolution = alvo; p.qualitySetting = q; p.initFlags = XESS_INIT_FLAG_INVERTED_DEPTH | XESS_INIT_FLAG_LDR_INPUT_COLOR; const int r = int(dlls().xessD3D12Init(c, &p));
            std::fprintf(stderr, "[PX21-XESS12-V80zn] %ux%u -> %ux%u modo %d: %d\n", w, h, sw, sh, int(q), r); if (r < 0) return false; m_w = w; m_h = h; m_sw = sw; m_sh = sh; return true; }
        std::fprintf(stderr, "[PX21-XESS12-V80zn] %ux%u -> %ux%u: fora das faixas aceitas\n", w, h, sw, sh); return false; }
    bool gravar(ID3D12GraphicsCommandList *cl, ID3D12Resource *cor, ID3D12Resource *prof, ID3D12Resource *mov, ID3D12Resource *saida, const float tremor[2], bool recomecar) {
        xess_d3d12_execute_params_t p{}; p.pColorTexture = cor; p.pVelocityTexture = mov; p.pDepthTexture = prof; p.pOutputTexture = saida; p.jitterOffsetX = tremor[0]; p.jitterOffsetY = tremor[1]; p.exposureScale = 1.0f;
        p.resetHistory = recomecar; p.inputWidth = m_w; p.inputHeight = m_h; const int r = int(dlls().xessD3D12Execute(c, cl, &p));
        if (r < 0) { static int n = 0; if (n++ < 5) std::fprintf(stderr, "[PX21-XESS12-V80zn] quadro falhou (%d)\n", r); } return r >= 0; } // positivos = avisos
private:
    xess_context_handle_t c = nullptr; uint32_t m_w = 0, m_h = 0, m_sw = 0, m_sh = 0;
};

struct Quadro { bool gerar = false; ID3D12Resource *profundidade = nullptr, *movimento = nullptr, *semHud = nullptr; D3D12_RESOURCE_STATES estado = D3D12_RESOURCE_STATE_COMMON; px21rhi::AmpliacaoTemporal a;
                uint32_t x = 0, y = 0, w = 0, h = 0, quantos = 1, numero = 0; }; // x,y,w,h = onde a imagem do jogo ficou na tela
// A tela da Intel fica no lugar da comum: o jogo chama Present uma vez e ela mostra os gerados e o verdadeiro no ritmo certo.
class Gerador {
public:
    static uint32_t maximo(ID3D12Device *d) { // intermediarios por quadro que a placa faz (0 = nao tem)
        if (!dlls().fg) return 0; xell_context_handle_t l = nullptr; if (int(dlls().xellD3D12CreateContext(d, &l)) < 0 || !l) return 0;
        xefg_swapchain_handle_t f = nullptr; uint32_t q = 0; if (int(dlls().xefgSwapChainD3D12CreateContext(d, &f)) >= 0 && f) { xefg_swapchain_properties_t p{}; if (int(dlls().xefgSwapChainGetProperties(f, &p)) >= 0) q = p.maxSupportedInterpolations; dlls().xefgSwapChainDestroy(f); }
        dlls().xellDestroyContext(l); return q; }
    ~Gerador() { if (f) dlls().xefgSwapChainDestroy(f); if (l) dlls().xellDestroyContext(l); } // (quem chama ja soltou a tela)
    bool abrir(ID3D12Device *d, ID3D12CommandQueue *fila, IDXGIFactory2 *fab, HWND jan, const DXGI_SWAP_CHAIN_DESC1 &sd, IDXGISwapChain3 **tela, std::string &motivo) {
        const auto deu = [&](const char *o, int r) { if (r >= 0) return true; motivo = std::string(o) + " " + std::to_string(r); return false; };
        if (!deu("XeLL", int(dlls().xellD3D12CreateContext(d, &l)))) return false;
        xell_sleep_params_t s{}; s.bLowLatencyMode = 1; if (!deu("modo do XeLL", int(dlls().xellSetSleepMode(l, &s)))) return false;
        if (!deu("contexto", int(dlls().xefgSwapChainD3D12CreateContext(d, &f))) || !deu("ligacao com o XeLL", int(dlls().xefgSwapChainSetLatencyReduction(f, l)))) return false;
        xefg_swapchain_d3d12_init_params_t p{}; p.initFlags = XEFG_SWAPCHAIN_INIT_FLAG_INVERTED_DEPTH; p.maxInterpolatedFrames = XEFG_SWAPCHAIN_USE_MAX_SUPPORTED_INTERPOLATED_FRAMES; p.uiMode = XEFG_SWAPCHAIN_UI_MODE_AUTO;
        if (!deu("tela", int(dlls().xefgSwapChainD3D12InitFromSwapChainDesc(f, jan, &sd, nullptr, fila, fab, &p))) || !deu("ponteiro da tela", int(dlls().xefgSwapChainD3D12GetSwapChainPtr(f, __uuidof(IDXGISwapChain3), reinterpret_cast<void **>(tela))))) return false;
        return *tela != nullptr; }
    void marcar(uint32_t id, xell_latency_marker_type_t m) { dlls().xellAddMarkerData(l, id, m); }
    void dormir(uint32_t id) { dlls().xellSleep(l, id); }
    void entregar(const Quadro &q, ID3D12GraphicsCommandList *cl) { lista = cl; // V80zq: na lista do quadro, antes de mandar a placa: a Intel copia ali o que precisa (o jogo reescreve essas imagens no quadro seguinte)
        bool ok = q.gerar;
        if (ok && q.quantos != quantos) { const int r = int(dlls().xefgSwapChainSetNumInterpolatedFrames(f, q.quantos)); if (r >= 0) quantos = q.quantos; else avisar("quantidade", r); }
        if (ok) {
            xefg_swapchain_frame_constant_data_t k{}; k.viewMatrix[0] = k.viewMatrix[5] = k.viewMatrix[10] = k.viewMatrix[15] = 1.0f; // o jogo so da a passagem tela -> tela: camera parada, o movimento vai nos vetores
            const float n = q.a.perto, z = q.a.longe, fy = 1.0f / std::tan(q.a.campoV * 0.5f); // projecao invertida: perto = 1, longe = 0
            k.projectionMatrix[0] = fy / px21menu::proporcaoAtual(); k.projectionMatrix[5] = fy; k.projectionMatrix[10] = n / (n - z); k.projectionMatrix[11] = 1.0f; k.projectionMatrix[14] = -z * n / (n - z);
            k.jitterOffsetX = q.a.tremor[0]; k.jitterOffsetY = q.a.tremor[1]; k.motionVectorScaleX = k.motionVectorScaleY = 1.0f; k.resetHistory = q.a.recomecar; k.frameRenderTime = q.a.ms;
            ok = certo("constantes", int(dlls().xefgSwapChainTagFrameConstants(f, q.numero, &k))) && imagem(q, XEFG_SWAPCHAIN_RES_DEPTH, q.profundidade, 0, 0, q.a.w, q.a.h) && imagem(q, XEFG_SWAPCHAIN_RES_MOTION_VECTOR, q.movimento, 0, 0, q.a.w, q.a.h)
                 && imagem(q, XEFG_SWAPCHAIN_RES_BACKBUFFER, nullptr, q.x, q.y, q.w, q.h) && (!q.semHud || imagem(q, XEFG_SWAPCHAIN_RES_HUDLESS_COLOR, q.semHud, 0, 0, q.a.sw, q.a.sh)); }
        const bool h = ok && q.semHud; if (h != hud) { hud = h; dlls().xefgSwapChainSetUiCompositionState(f, h ? XEFG_SWAPCHAIN_UI_COMPOSITION_STATE_ENABLED : XEFG_SWAPCHAIN_UI_COMPOSITION_STATE_DISABLED); } // HUD tirado da propria imagem final
        if (ok != ligado) { ligado = ok; certo("liga/desliga", int(dlls().xefgSwapChainSetEnabled(f, ok ? 1u : 0u))); }
        certo("numero", int(dlls().xefgSwapChainSetPresentId(f, q.numero))); }
    void conferir() { xefg_swapchain_present_status_t s{}; if (int(dlls().xefgSwapChainGetLastPresentStatus(f, &s)) < 0) return; ++feitos; mostrados += s.framesPresented; if (int(s.frameGenResult) < 0) avisar("geracao", int(s.frameGenResult));
        if (feitos % 300u == 0u) std::fprintf(stderr, "[PX21-XESS12-V80zn] quadros do jogo=%llu mostrados=%llu\n", (unsigned long long)feitos, (unsigned long long)mostrados); }
private:
    void avisar(const char *o, int r) { if (avisos++ < 8) std::fprintf(stderr, "[PX21-XESS12-V80zn] %s: %d\n", o, r); }
    bool certo(const char *o, int r) { if (r < 0) avisar(o, r); return r >= 0; }
    bool imagem(const Quadro &q, xefg_swapchain_resource_type_t t, ID3D12Resource *r, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
        xefg_swapchain_d3d12_resource_data_t d{}; d.type = t; d.validity = r ? XEFG_SWAPCHAIN_RV_ONLY_NOW : XEFG_SWAPCHAIN_RV_UNTIL_NEXT_PRESENT; d.resourceBase = {x, y}; d.resourceSize = {w, h}; d.pResource = r; d.incomingState = r ? q.estado : D3D12_RESOURCE_STATE_PRESENT;
        return certo("imagem", int(dlls().xefgSwapChainD3D12TagFrameResource(f, r ? lista : nullptr, q.numero, &d))); }
    ID3D12GraphicsCommandList *lista = nullptr; xell_context_handle_t l = nullptr; xefg_swapchain_handle_t f = nullptr; uint32_t quantos = 0, avisos = 0; bool ligado = false, hud = false; uint64_t feitos = 0, mostrados = 0;
};
}
#endif
