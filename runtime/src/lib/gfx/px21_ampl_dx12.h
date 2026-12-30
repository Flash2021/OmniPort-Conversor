// PX21 V80zq: FSR 3.1 / FSR 4 (AMD, SDK 2.4.0) e DLSS (NVIDIA, 310.9) no Direct3D 12: ampliacao temporal e quadro do meio, mais o Reflex (NVAPI).
// O Direct3D 11 usa este mesmo codigo por um dispositivo 12 auxiliar (px21_ponte_dx.h). O XeSS fica em px21_xess_d3d12.h.
// Aqui so se grava na lista de comandos recebida; a tela e o ritmo sao de quem chama. DLLs oficiais abertas de "bibliotecas", ao lado do jogo.
// Convencoes do jogo: movimento = anterior - atual em pixels da cena; tremor em pixels; profundidade invertida. Entradas em leitura (pixel + compute),
// saida em UNORDERED_ACCESS. NAO TESTADO em placa: escrito pelos cabecalhos oficiais, so a sintaxe foi conferida (MinGW).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#if defined(_WIN32)
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_menu.h"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#ifdef PX21_TEM_FFX12
#include "ffx_api.h"
#include "ffx_api_types.h"
#include "dx12/ffx_api_dx12.h"
#include "ffx_upscale.h"
#include "ffx_framegeneration.h"
#endif
#ifdef PX21_TEM_DLSS
#include "nvsdk_ngx.h"
#include "nvsdk_ngx_helpers.h"
#include "nvsdk_ngx_helpers_dlssg.h"
#endif
namespace px21dx12 {
using px21rhi::AmpliacaoTemporal;
struct Entradas { ID3D12Resource *cor = nullptr, *profundidade = nullptr, *movimento = nullptr, *saida = nullptr; };
class Ampliador { public: virtual ~Ampliador() = default; // a placa precisa ter terminado
    virtual bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) = 0;
    virtual bool gravar(ID3D12GraphicsCommandList *cl, const Entradas &e, const AmpliacaoTemporal &a) = 0;
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) const { return w == m_w && h == m_h && sw == m_sw && sh == m_sh; }
protected: void guardar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) { m_w = w; m_h = h; m_sw = sw; m_sh = sh; } uint32_t m_w = 0, m_h = 0, m_sw = 0, m_sh = 0; };
struct QuadroMeio { ID3D12Resource *pronta = nullptr, *semHud = nullptr, *profundidade = nullptr, *movimento = nullptr, *saida = nullptr; // pronta e semHud: mesmo tamanho e formato (RGBA8)
                    AmpliacaoTemporal a; float antes[16]{}; uint32_t indice = 1, total = 1; uint64_t numero = 0; };
class Gerador { public: virtual ~Gerador() = default;
    virtual uint32_t maximo() const { return 1; } // quadros do meio por quadro do jogo
    virtual bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) = 0;
    virtual bool gravar(ID3D12GraphicsCommandList *cl, const QuadroMeio &q) = 0;
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) const { return w == m_w && h == m_h && sw == m_sw && sh == m_sh; }
protected: void guardar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) { m_w = w; m_h = h; m_sw = sw; m_sh = sh; } uint32_t m_w = 0, m_h = 0, m_sw = 0, m_sh = 0; };

inline std::filesystem::path pasta() { wchar_t b[4096]; const DWORD n = GetModuleFileNameW(nullptr, b, 4096); return std::filesystem::path(std::wstring(b, n)).parent_path() / L"bibliotecas"; }
inline bool avisar(const char *o, unsigned r) { return false; }

// ---------------------------------------------------------------- AMD (a mesma DLL traz o FSR 3.1, para qualquer placa, e o 4, para a RX 9000)
#ifdef PX21_TEM_FFX12
struct Ffx { bool ok = false; PfnFfxCreateContext criar = nullptr; PfnFfxDestroyContext soltar = nullptr; PfnFfxQuery perguntar = nullptr; PfnFfxDispatch gravar = nullptr; PfnFfxConfigure ajustar = nullptr;
    Ffx() { const HMODULE h = LoadLibraryExW((pasta() / L"amd_fidelityfx_loader_dx12.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); if (!h) return;
        const auto a = [&](const char *n, auto &f) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void *>(GetProcAddress(h, n))); return f != nullptr; };
        ok = a("ffxCreateContext", criar) && a("ffxDestroyContext", soltar) && a("ffxQuery", perguntar) && a("ffxDispatch", gravar) && a("ffxConfigure", ajustar); } };
inline Ffx &ffx() { static Ffx f; return f; }
inline bool versaoFfx(ID3D12Device *d, uint64_t efeito, char qual, uint64_t &id) { // a mais nova da familia pedida ('3' ou '4') que ESTA placa roda
    if (!ffx().ok) return false; uint64_t n = 0; ffxQueryDescGetVersions v{}; v.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS; v.createDescType = efeito; v.device = d; v.outputCount = &n;
    if (ffx().perguntar(nullptr, &v.header) != FFX_API_RETURN_OK || !n) return false;
    std::vector<uint64_t> ids(n); std::vector<const char *> nomes(n); v.versionIds = ids.data(); v.versionNames = nomes.data();
    if (ffx().perguntar(nullptr, &v.header) != FFX_API_RETURN_OK) return false;
    for (uint64_t k = 0; k < n; ++k) if (nomes[k] && nomes[k][0] == qual) { id = ids[k]; return true; }
    return false; }
inline FfxApiResource le(ID3D12Resource *r) { return ffxApiGetResourceDX12(r, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ); }
class AmplFfx final : public Ampliador { public:
    AmplFfx(ID3D12Device *d, uint64_t v) : m_d(d), m_v(v) {}
    ~AmplFfx() override { if (c) ffx().soltar(&c, nullptr); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override {
        ffxOverrideVersion ov{}; ov.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; ov.versionId = m_v;
        ffxCreateBackendDX12Desc b{}; b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12; b.header.pNext = &ov.header; b.device = m_d;
        ffxCreateContextDescUpscale u{}; u.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; u.header.pNext = &b.header; u.maxRenderSize = {w, h}; u.maxUpscaleSize = {sw, sh};
        u.flags = FFX_UPSCALE_ENABLE_DEPTH_INVERTED | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE;
        const ffxReturnCode_t r = ffx().criar(&c, &u.header, nullptr); if (r != FFX_API_RETURN_OK) { c = nullptr; return avisar("FSR: criar", unsigned(r)); } guardar(w, h, sw, sh); return true; }
    bool gravar(ID3D12GraphicsCommandList *cl, const Entradas &e, const AmpliacaoTemporal &a) override {
        ffxDispatchDescUpscale p{}; p.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE; p.commandList = cl; p.color = le(e.cor); p.depth = le(e.profundidade); p.motionVectors = le(e.movimento);
        p.output = ffxApiGetResourceDX12(e.saida, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS); p.jitterOffset = {a.tremor[0], a.tremor[1]}; p.motionVectorScale = {1.0f, 1.0f};
        p.renderSize = {a.w, a.h}; p.upscaleSize = {a.sw, a.sh}; p.frameTimeDelta = a.ms; p.preExposure = 1.0f; p.reset = a.recomecar; p.cameraNear = a.longe; p.cameraFar = a.perto; // profundidade invertida: trocados, como no Vulkan
        p.cameraFovAngleVertical = a.campoV; p.viewSpaceToMetersFactor = 1.0f; p.flags = FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;
        const ffxReturnCode_t r = ffx().gravar(&c, &p.header); return r == FFX_API_RETURN_OK || avisar("FSR: quadro", unsigned(r)); }
private: ID3D12Device *m_d; uint64_t m_v; ffxContext c = nullptr; };
class GerFfx final : public Gerador { public: // so a conta do quadro (NO_SWAPCHAIN_CONTEXT_NOTIFY); ordem do guia: ajustar, preparar, gerar
    GerFfx(ID3D12Device *d, uint64_t v) : m_d(d), m_v(v) {}
    ~GerFfx() override { if (c) ffx().soltar(&c, nullptr); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override {
        ffxOverrideVersion ov{}; ov.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; ov.versionId = m_v;
        ffxCreateBackendDX12Desc b{}; b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12; b.header.pNext = &ov.header; b.device = m_d;
        ffxCreateContextDescFrameGenerationVersion vs{}; vs.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_VERSION; vs.header.pNext = &b.header; vs.version = FFX_FRAMEGENERATION_VERSION;
        ffxCreateContextDescFrameGeneration g{}; g.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION; g.header.pNext = &vs.header; g.displaySize = {sw, sh}; g.maxRenderSize = {w, h};
        g.flags = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED; g.backBufferFormat = ffxApiGetSurfaceFormatDX12(DXGI_FORMAT_R8G8B8A8_UNORM);
        const ffxReturnCode_t r = ffx().criar(&c, &g.header, nullptr); if (r != FFX_API_RETURN_OK) { c = nullptr; return avisar("geracao FSR: criar", unsigned(r)); } guardar(w, h, sw, sh); return true; }
    bool gravar(ID3D12GraphicsCommandList *cl, const QuadroMeio &q) override {
        const FfxApiRect2D tudo{0, 0, int32_t(m_sw), int32_t(m_sh)}; ffxReturnCode_t r;
        ffxConfigureDescFrameGeneration a{}; a.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION; a.frameGenerationEnabled = true; a.flags = FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
        if (q.semHud) a.HUDLessColor = le(q.semHud); a.generationRect = tudo; a.frameID = q.numero; if ((r = ffx().ajustar(&c, &a.header)) != FFX_API_RETURN_OK) return avisar("geracao FSR: ajuste", unsigned(r));
        ffxDispatchDescFrameGenerationPrepareV2 p{}; p.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2; p.frameID = q.numero; p.flags = a.flags; p.commandList = cl; p.renderSize = {m_w, m_h};
        p.jitterOffset = {q.a.tremor[0], q.a.tremor[1]}; p.motionVectorScale = {1.0f, 1.0f}; p.frameTimeDelta = q.a.ms; p.reset = q.a.recomecar; p.cameraNear = q.a.longe; p.cameraFar = q.a.perto; p.cameraFovAngleVertical = q.a.campoV;
        p.viewSpaceToMetersFactor = 1.0f; p.cameraUp[1] = p.cameraRight[0] = p.cameraForward[2] = 1.0f; p.depth = le(q.profundidade); p.motionVectors = le(q.movimento); // o jogo so da a passagem tela -> tela: camera parada
        if ((r = ffx().gravar(&c, &p.header)) != FFX_API_RETURN_OK) return avisar("geracao FSR: preparo", unsigned(r));
        ffxDispatchDescFrameGeneration g{}; g.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION; g.commandList = cl; g.presentColor = le(q.pronta); g.numGeneratedFrames = 1; g.reset = q.a.recomecar;
        g.outputs[0] = ffxApiGetResourceDX12(q.saida, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS); g.backbufferTransferFunction = FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB; g.minMaxLuminance[1] = 1.0f; g.generationRect = tudo; g.frameID = q.numero;
        r = ffx().gravar(&c, &g.header); return r == FFX_API_RETURN_OK || avisar("geracao FSR: quadro", unsigned(r)); }
private: ID3D12Device *m_d; uint64_t m_v; ffxContext c = nullptr; };
#endif

// ---------------------------------------------------------------- NVIDIA (so com -DPX21_DLSS=ON: a licenca pede a marca dela em quem distribui)
#ifdef PX21_TEM_DLSS
struct Ngx { // o NGX nao aceita duas chamadas ao mesmo tempo
    std::recursive_mutex mx; int usos = 0; NVSDK_NGX_Parameter *cap = nullptr; std::wstring dir, dados; const wchar_t *lista[1]{}; NVSDK_NGX_FeatureCommonInfo info{};
    Ngx() { std::error_code e; dir = pasta().wstring(); dados = std::filesystem::temp_directory_path(e).wstring(); lista[0] = dir.c_str(); info.PathListInfo.Path = lista; info.PathListInfo.Length = 1; }
    bool entrar(ID3D12Device *d) { std::lock_guard<std::recursive_mutex> lk(mx); if (usos) { if (cap) ++usos; return cap != nullptr; }
        if (NVSDK_NGX_FAILED(NVSDK_NGX_D3D12_Init_with_ProjectID("7d0b5a52-3c1e-4f0a-9b58-61c2f4a80e17", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", dados.c_str(), d, &info))) return false;
        if (NVSDK_NGX_FAILED(NVSDK_NGX_D3D12_GetCapabilityParameters(&cap)) || !cap) { cap = nullptr; NVSDK_NGX_D3D12_Shutdown1(d); return false; }
        usos = 1; return true; }
    void sair(ID3D12Device *d) { std::lock_guard<std::recursive_mutex> lk(mx); if (!usos || --usos) return; if (cap) NVSDK_NGX_D3D12_DestroyParameters(cap); cap = nullptr; NVSDK_NGX_D3D12_Shutdown1(d); }
    bool tem(const char *n) { int v = 0; return cap && NVSDK_NGX_SUCCEED(NVSDK_NGX_Parameter_GetI(cap, n, &v)) && v; } };
inline Ngx &ngx() { static Ngx n; return n; }
class AmplNgx final : public Ampliador { public:
    explicit AmplNgx(ID3D12Device *d) : m_d(d) { m_dentro = ngx().entrar(d); }
    ~AmplNgx() override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (c) NVSDK_NGX_D3D12_ReleaseFeature(c); if (m_dentro) ngx().sair(m_d); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (!m_dentro) return false;
        for (auto q : {NVSDK_NGX_PerfQuality_Value_DLAA, NVSDK_NGX_PerfQuality_Value_MaxQuality, NVSDK_NGX_PerfQuality_Value_Balanced, NVSDK_NGX_PerfQuality_Value_MaxPerf, NVSDK_NGX_PerfQuality_Value_UltraPerformance}) {
            unsigned bw = 0, bh = 0, Mw = 0, Mh = 0, mw = 0, mh = 0; float n = 0.0f; if (NVSDK_NGX_FAILED(NGX_DLSS_GET_OPTIMAL_SETTINGS(ngx().cap, sw, sh, q, &bw, &bh, &Mw, &Mh, &mw, &mh, &n)) || !bw || !bh) continue;
            if (w < std::min(bw, mw ? mw : bw) || h < std::min(bh, mh ? mh : bh) || w > std::max(bw, Mw) || h > std::max(bh, Mh)) continue;
            modo = q; guardar(w, h, sw, sh); return true; }
        return false; }
    bool gravar(ID3D12GraphicsCommandList *cl, const Entradas &e, const AmpliacaoTemporal &a) override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); NVSDK_NGX_Result r;
        if (!c) { // a criacao precisa de uma lista de comandos: vai na do proprio quadro, uma vez
            NVSDK_NGX_DLSS_Create_Params p{}; p.Feature.InWidth = a.w; p.Feature.InHeight = a.h; p.Feature.InTargetWidth = a.sw; p.Feature.InTargetHeight = a.sh; p.Feature.InPerfQualityValue = modo;
            p.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            if (NVSDK_NGX_FAILED(r = NGX_D3D12_CREATE_DLSS_EXT(cl, 1, 1, &c, ngx().cap, &p))) { c = nullptr; return avisar("DLSS: criar", unsigned(r)); } }
        NVSDK_NGX_D3D12_DLSS_Eval_Params p{}; p.Feature.pInColor = e.cor; p.Feature.pInOutput = e.saida; p.pInDepth = e.profundidade; p.pInMotionVectors = e.movimento; p.InJitterOffsetX = a.tremor[0]; p.InJitterOffsetY = a.tremor[1];
        p.InRenderSubrectDimensions = {a.w, a.h}; p.InReset = a.recomecar; p.InMVScaleX = p.InMVScaleY = 1.0f; p.InPreExposure = p.InExposureScale = 1.0f; p.InFrameTimeDeltaInMsec = a.ms;
        r = NGX_D3D12_EVALUATE_DLSS_EXT(cl, c, ngx().cap, &p); return NVSDK_NGX_SUCCEED(r) || avisar("DLSS: quadro", unsigned(r)); }
private: ID3D12Device *m_d; bool m_dentro = false; NVSDK_NGX_Handle *c = nullptr; NVSDK_NGX_PerfQuality_Value modo = NVSDK_NGX_PerfQuality_Value_MaxQuality; };
inline void inverter(const float *m, float *o) { // Gauss-Jordan; sem inversa = identidade
    double a[4][8]; for (int l = 0; l < 4; ++l) for (int k = 0; k < 4; ++k) { a[l][k] = m[l * 4 + k]; a[l][k + 4] = l == k; }
    for (int k = 0; k < 4; ++k) { int p = k; for (int l = k + 1; l < 4; ++l) if (std::abs(a[l][k]) > std::abs(a[p][k])) p = l;
        if (std::abs(a[p][k]) < 1e-12) { for (int i = 0; i < 16; ++i) o[i] = i % 5 == 0; return; }
        if (p != k) for (int i = 0; i < 8; ++i) std::swap(a[p][i], a[k][i]);
        const double v = a[k][k]; for (int i = 0; i < 8; ++i) a[k][i] /= v; for (int l = 0; l < 4; ++l) if (l != k) { const double x = a[l][k]; for (int i = 0; i < 8; ++i) a[l][i] -= x * a[k][i]; } }
    for (int l = 0; l < 4; ++l) for (int k = 0; k < 4; ++k) o[l * 4 + k] = float(a[l][k + 4]); }
class GerNgx final : public Gerador { public:
    explicit GerNgx(ID3D12Device *d) : m_d(d) { std::lock_guard<std::recursive_mutex> lk(ngx().mx); m_dentro = ngx().entrar(d); if (!m_dentro) return; if (NVSDK_NGX_FAILED(NVSDK_NGX_D3D12_AllocateParameters(&par))) par = nullptr; m_max = quantos(); }
    ~GerNgx() override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (c) NVSDK_NGX_D3D12_ReleaseFeature(c); if (par) NVSDK_NGX_D3D12_DestroyParameters(par); if (m_dentro) ngx().sair(m_d); }
    static uint32_t quantos() { if (!ngx().tem(NVSDK_NGX_Parameter_FrameGeneration_Available)) return 0; unsigned m = 0; return NVSDK_NGX_SUCCEED(NVSDK_NGX_Parameter_GetUI(ngx().cap, NVSDK_NGX_DLSSG_Parameter_MultiFrameCountMax, &m)) && m > 1 ? std::min(m, 3u) : 1u; }
    uint32_t maximo() const override { return std::max(m_max, 1u); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { if (!par || !m_max) return false; guardar(w, h, sw, sh); return true; }
    bool gravar(ID3D12GraphicsCommandList *cl, const QuadroMeio &q) override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); NVSDK_NGX_Result r;
        if (!c) { NVSDK_NGX_DLSSG_Create_Params p{}; p.Width = m_sw; p.Height = m_sh; p.NativeBackbufferFormat = unsigned(DXGI_FORMAT_R8G8B8A8_UNORM); p.RenderWidth = m_w; p.RenderHeight = m_h;
            if (NVSDK_NGX_FAILED(r = NGX_D3D12_CREATE_DLSSG(cl, 1, 1, &c, par, &p))) { c = nullptr; return avisar("geracao DLSS: criar", unsigned(r)); } }
        NVSDK_NGX_D3D12_DLSSG_Eval_Params e{}; e.pBackbuffer = q.pronta; e.pHudless = q.semHud; e.pDepth = q.profundidade; e.pMVecs = q.movimento; e.pOutputInterpFrame = q.saida;
        NVSDK_NGX_DLSSG_Opt_Eval_Params o{}; const float asp = px21menu::proporcaoAtual(), tg = std::tan(q.a.campoV * 0.5f), fn = std::max(q.a.longe - q.a.perto, 1e-3f);
        float (&P)[4][4] = o.cameraViewToClip; P[0][0] = 1.0f / (tg * asp); P[1][1] = 1.0f / tg; P[2][2] = -q.a.perto / fn; P[2][3] = 1.0f; P[3][2] = q.a.longe * q.a.perto / fn; // profundidade invertida, vetor em linha
        inverter(&P[0][0], &o.clipToCameraView[0][0]); std::memcpy(o.clipToPrevClip, q.antes, 64); inverter(q.antes, &o.prevClipToClip[0][0]); for (int i = 0; i < 4; ++i) o.clipToLensClip[i][i] = 1.0f;
        o.jitterOffset[0] = q.a.tremor[0]; o.jitterOffset[1] = q.a.tremor[1]; o.mvecScale[0] = o.mvecScale[1] = 1.0f; o.cameraUp[1] = o.cameraRight[0] = o.cameraFwd[2] = 1.0f; o.cameraNear = q.a.perto; o.cameraFar = q.a.longe;
        o.cameraFOV = q.a.campoV; o.cameraAspectRatio = asp; o.depthInverted = true; o.cameraMotionIncluded = true; o.multiFrameCount = q.total; o.multiFrameIndex = q.indice;
        o.reset = q.indice == 1 && (q.a.recomecar || q.numero != ultimo + 1); ultimo = q.numero; // (o guia: recomeco so no indice 1)
        r = NGX_D3D12_EVALUATE_DLSSG(cl, c, par, &e, &o); return NVSDK_NGX_SUCCEED(r) || avisar("geracao DLSS: quadro", unsigned(r)); }
private: ID3D12Device *m_d; bool m_dentro = false; NVSDK_NGX_Handle *c = nullptr; NVSDK_NGX_Parameter *par = nullptr; uint32_t m_max = 0; uint64_t ultimo = 0; };
#endif

// ---------------------------------------------------------------- escolha
struct Aceitos { bool fsr31 = false, fsr4 = false, dlss = false, gFsr3 = false, gFsr4 = false; uint32_t gDlss = 0; }; // gDlss = quadros do meio (0 = nao tem)
inline Aceitos aceitos(ID3D12Device *d) { // demora: chamar fora do quadro
    Aceitos a; (void)d;
#ifdef PX21_TEM_FFX12
    uint64_t v = 0; a.fsr31 = versaoFfx(d, FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE, '3', v); a.fsr4 = versaoFfx(d, FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE, '4', v);
    a.gFsr3 = versaoFfx(d, FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION, '3', v); a.gFsr4 = versaoFfx(d, FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION, '4', v);
#endif
#ifdef PX21_TEM_DLSS
    { std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (ngx().entrar(d)) { a.dlss = ngx().tem(NVSDK_NGX_Parameter_SuperSampling_Available); a.gDlss = GerNgx::quantos(); ngx().sair(d); } }
#endif
    return a; }
inline std::unique_ptr<Ampliador> criarAmpliador(px21rhi::Escala e, ID3D12Device *d) { (void)e; (void)d;
#ifdef PX21_TEM_FFX12
    if (uint64_t v = 0; (e == px21rhi::Escala::FSR31 || e == px21rhi::Escala::FSR4) && versaoFfx(d, FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE, e == px21rhi::Escala::FSR4 ? '4' : '3', v)) return std::make_unique<AmplFfx>(d, v);
#endif
#ifdef PX21_TEM_DLSS
    if (e == px21rhi::Escala::DLSS) return std::make_unique<AmplNgx>(d);
#endif
    return nullptr; }
inline std::unique_ptr<Gerador> criarGerador(uint32_t qual, ID3D12Device *d) { (void)qual; (void)d; // 1 FSR 3, 2 FSR 4, 3 a 5 DLSS (valores do menu)
#ifdef PX21_TEM_FFX12
    if (uint64_t v = 0; (qual == 1u || qual == 2u) && versaoFfx(d, FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION, qual == 2u ? '4' : '3', v)) return std::make_unique<GerFfx>(d, v);
#endif
#ifdef PX21_TEM_DLSS
    if (qual >= 3u && qual <= 5u) return std::make_unique<GerNgx>(d);
#endif
    return nullptr; }

// ---------------------------------------------------------------- Reflex (liga e desliga com a geracao do DLSS). A nvapi64.dll vem com o driver; os cabecalhos sao abertos (MIT)
// (so as tres funcoes usadas, declaradas aqui a partir da nvapi.h, para nao depender da biblioteca dela: struct com pack 8, versao = tamanho | 1 << 16)
class Reflex { public:
    struct Modo { uint32_t versao = 0; uint8_t baixa = 0, reforco = 0; uint32_t minimoUs = 0; uint8_t marcas = 0, fila = 0, rsvd[30]{}; };                 // NV_SET_SLEEP_MODE_PARAMS_V1
    struct Marca { uint32_t versao = 0; uint64_t quadro = 0; int32_t tipo = 0; uint64_t rsvd0 = 0; uint8_t rsvd[56]{}; };                                      // NV_LATENCY_MARKER_PARAMS_V1
    static_assert(sizeof(Modo) == 44 && sizeof(Marca) == 88);
    enum Tipo : int32_t { SimInicio = 0, SimFim = 1, EnvioInicio = 2, EnvioFim = 3, TrocaInicio = 4, TrocaFim = 5, Controle = 6 };                             // NV_LATENCY_MARKER_TYPE
    Reflex() { const HMODULE h = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!h) return; // vem com o driver da NVIDIA
        using P = void *(__cdecl *)(unsigned); const P pega = reinterpret_cast<P>(reinterpret_cast<void *>(GetProcAddress(h, "nvapi_QueryInterface"))); if (!pega) return;
        const auto ini = reinterpret_cast<int(__cdecl *)()>(pega(0x0150e828u)); m_modo = reinterpret_cast<decltype(m_modo)>(pega(0xac1ca9e0u)); m_dormir = reinterpret_cast<decltype(m_dormir)>(pega(0x852cd1d2u));
        m_marca = reinterpret_cast<decltype(m_marca)>(pega(0xd9984c05u)); m_ok = ini && m_modo && m_dormir && m_marca && ini() == 0; } // numeros da nvapi_interface.h
    bool ligar(ID3D12Device *d) { if (!m_ok || m_d) return m_d != nullptr; Modo p; p.versao = sizeof(Modo) | 1u << 16; p.baixa = p.marcas = 1; if (m_modo(d, &p) != 0) { m_ok = false; return false; } m_d = d; return true; }
    void desligar() { if (!m_d) return; Modo p; p.versao = sizeof(Modo) | 1u << 16; m_modo(m_d, &p); m_d = nullptr; }
    void marcar(Tipo t, uint64_t id) { ID3D12Device *d = m_d; if (!d || !id) return; Marca p; p.versao = sizeof(Marca) | 1u << 16; p.quadro = id; p.tipo = t; m_marca(d, &p); }
    void virada(uint64_t terminou) { ID3D12Device *d = m_d; if (!d) return; marcar(SimFim, terminou); m_dormir(d); marcar(SimInicio, terminou + 1u); marcar(Controle, terminou + 1u); }
private: bool m_ok = false; std::atomic<ID3D12Device *> m_d{nullptr}; int(__cdecl *m_modo)(IUnknown *, Modo *) = nullptr; int(__cdecl *m_dormir)(IUnknown *) = nullptr; int(__cdecl *m_marca)(IUnknown *, Marca *) = nullptr;
};
}
#endif
