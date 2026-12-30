// PX21 V80zl: ver px21_fg_vk.h. Fluxo otico + interpolacao do FSR 3 chamados direto (sem a troca de telas da AMD, que so existe para Windows).
// Compilado com -include px21_ffx_compat.h, como o codigo da AMD. Os ponteiros do Vulkan sao os do px21_fsr31_vk.cpp.
#include "px21_fg_vk.h"
#include <vector>
#include <FidelityFX/host/ffx_frameinterpolation.h>
#include <FidelityFX/host/ffx_opticalflow.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>
extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice d, const char *n);
namespace px21fsr31 { void ligarVulkan(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkDevice d); }
namespace px21fg {
namespace {
class Fsr final : public Gerador {
public:
    std::vector<uint64_t> rascunho; FfxInterface itf{}; VkDeviceContext dc{}; FfxFrameInterpolationContext fi{}; FfxOpticalflowContext of{};
    bool temFi = false, temOf = false, temComp = false; FfxUInt32 idComp = 0; FfxResourceInternal comp[5]{}; int nComp = 0;
    uint32_t W = 0, H = 0, SW = 0, SH = 0; VkFormat F = VK_FORMAT_UNDEFINED;
    ~Fsr() override { soltar(); }
    void soltar() {
        for (int i = 0; i < nComp; ++i) itf.fpDestroyResource(&itf, comp[i], idComp);
        nComp = 0; if (temComp) { itf.fpDestroyBackendContext(&itf, idComp); temComp = false; }
        if (temFi) { ffxFrameInterpolationContextDestroy(&fi); temFi = false; }
        if (temOf) { ffxOpticalflowContextDestroy(&of); temOf = false; }
        W = 0;
    }
    bool iniciar(VkPhysicalDevice pd, VkDevice d, std::string &motivo) {
        dc.vkDevice = d; dc.vkPhysicalDevice = pd; dc.vkDeviceProcAddr = vkGetDeviceProcAddr;
        const size_t n = ffxGetScratchMemorySizeVK(pd, 3); rascunho.assign(n / 8 + 1, 0);
        if (ffxGetInterfaceVK(&itf, ffxGetDeviceVK(&dc), rascunho.data(), n, 3) != FFX_OK) { motivo = "ffxGetInterfaceVK"; return false; }
        return true;
    }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) override { return W && w == W && h == H && sw == SW && sh == SH && f == F; }
    static bool falha(const char *o, FfxErrorCode e) { if (e == FFX_OK) return false; static int n = 0; if (n++ < 8) std::fprintf(stderr, "[PX21-FG-V80zl] %s falhou (%08x)\n", o, unsigned(e)); return true; }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) override {
        soltar();
        FfxFrameInterpolationContextDescription d{}; d.flags = FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INVERTED; d.maxRenderSize = {w, h}; d.displaySize = {sw, sh};
        d.backBufferFormat = d.previousInterpolationSourceFormat = ffxGetSurfaceFormatVK(f); d.backendInterface = itf;
        if (falha("contexto da interpolacao", ffxFrameInterpolationContextCreate(&fi, &d))) return false;
        temFi = true;
        FfxOpticalflowContextDescription o{}; o.backendInterface = itf; o.resolution = {sw, sh};
        if (falha("contexto do fluxo otico", ffxOpticalflowContextCreate(&of, &o))) return false;
        temOf = true;
        FfxFrameInterpolationSharedResourceDescriptions a{}; FfxOpticalflowSharedResourceDescriptions b{};
        if (falha("pecas", ffxFrameInterpolationGetSharedResourceDescriptions(&fi, &a)) || falha("pecas", ffxOpticalflowGetSharedResourceDescriptions(&of, &b))) return false;
        if (falha("contexto comum", itf.fpCreateBackendContext(&itf, FFX_EFFECT_SHAREDRESOURCES, nullptr, &idComp))) return false;
        temComp = true;
        for (const FfxCreateResourceDescription *r : {&a.dilatedDepth, &a.dilatedMotionVectors, &a.reconstructedPrevNearestDepth, &b.opticalFlowVector, &b.opticalFlowSCD}) {
            if (falha("imagem comum", itf.fpCreateResource(&itf, r, idComp, &comp[nComp]))) return false;
            ++nComp;
        }
        W = w; H = h; SW = sw; SH = sh; F = f; return true;
    }
    static FfxResource img(VkImage i, VkFormat f, uint32_t w, uint32_t h, FfxResourceUsage uso, FfxResourceStates e, const wchar_t *nome) {
        FfxResourceDescription d{}; d.type = FFX_RESOURCE_TYPE_TEXTURE2D; d.format = f == VK_FORMAT_D32_SFLOAT ? FFX_SURFACE_FORMAT_R32_FLOAT : ffxGetSurfaceFormatVK(f);
        d.width = w; d.height = h; d.depth = 1; d.mipCount = 1; d.usage = uso; return ffxGetResourceVK(reinterpret_cast<void *>(i), d, nome, e);
    }
    bool gravar(VkCommandBuffer cb, const Quadro &q) override {
        if (!W) return false;
        const FfxCommandList cl = ffxGetCommandListVK(cb); auto c = [&](int i) { return itf.fpGetResource(&itf, comp[i]); };
        const FfxResource pronta = img(q.pronta, F, SW, SH, FFX_RESOURCE_USAGE_READ_ONLY, FFX_RESOURCE_STATE_COMPUTE_READ, L"pronta");
        const FfxResource semHud = q.semHud ? img(q.semHud, F, SW, SH, FFX_RESOURCE_USAGE_READ_ONLY, FFX_RESOURCE_STATE_COMPUTE_READ, L"semHud") : FfxResource{};
        FfxOpticalflowDispatchDescription o{}; o.commandList = cl; o.color = q.semHud ? semHud : pronta; o.opticalFlowVector = c(3); o.opticalFlowSCD = c(4); o.reset = q.recomecar;
        o.backbufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB; o.minMaxLuminance = {0.0f, 1.0f};
        if (falha("fluxo otico", ffxOpticalflowContextDispatch(&of, &o))) return false;
        FfxFrameInterpolationPrepareDescription p{}; p.commandList = cl; p.renderSize = {W, H}; p.jitterOffset = {q.tremor[0], q.tremor[1]}; p.motionVectorScale = {1.0f, 1.0f};
        p.frameTimeDelta = q.ms; p.cameraNear = q.longe; p.cameraFar = q.perto; p.viewSpaceToMetersFactor = q.metros; p.cameraFovAngleVertical = q.campoV; p.frameID = q.numero; // invertida: trocados
        p.depth = img(q.profundidade, VK_FORMAT_D32_SFLOAT, W, H, FFX_RESOURCE_USAGE_DEPTHTARGET, FFX_RESOURCE_STATE_COMPUTE_READ, L"profundidade");
        p.motionVectors = img(q.movimento, VK_FORMAT_R16G16_SFLOAT, W, H, FFX_RESOURCE_USAGE_READ_ONLY, FFX_RESOURCE_STATE_COMPUTE_READ, L"movimento");
        p.dilatedDepth = c(0); p.dilatedMotionVectors = c(1); p.reconstructedPrevDepth = c(2);
        if (falha("preparo", ffxFrameInterpolationPrepare(&fi, &p))) return false;
        FfxFrameInterpolationDispatchDescription d{}; d.commandList = cl; d.displaySize = {SW, SH}; d.renderSize = {W, H}; d.currentBackBuffer = pronta; d.currentBackBuffer_HUDLess = semHud;
        d.output = img(q.saida, F, SW, SH, FFX_RESOURCE_USAGE_UAV, FFX_RESOURCE_STATE_UNORDERED_ACCESS, L"intermediaria"); d.interpolationRect = {0, 0, int32_t(SW), int32_t(SH)};
        d.opticalFlowVector = c(3); d.opticalFlowSceneChangeDetection = c(4); d.opticalFlowBlockSize = 8; d.opticalFlowScale = {1.0f / float(SW), 1.0f / float(SH)};
        d.opticalFlowBufferSize = {d.opticalFlowVector.description.width, d.opticalFlowVector.description.height};
        d.cameraNear = p.cameraNear; d.cameraFar = p.cameraFar; d.cameraFovAngleVertical = q.campoV; d.viewSpaceToMetersFactor = q.metros; d.frameTimeDelta = q.ms; d.reset = q.recomecar;
        d.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB; d.minMaxLuminance[1] = 1.0f; d.frameID = q.numero;
        d.dilatedDepth = c(0); d.dilatedMotionVectors = c(1); d.reconstructedPrevDepth = c(2);
        return !falha("interpolacao", ffxFrameInterpolationDispatch(&fi, &d));
    }
};
}
std::unique_ptr<Gerador> Gerador::criarFsr(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo) {
    px21fsr31::ligarVulkan(gipa, i, d); auto r = std::make_unique<Fsr>(); if (!r->iniciar(pd, d, motivo)) return nullptr; return r;
}
}
