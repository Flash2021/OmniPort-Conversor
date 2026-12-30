// PX21 V80zj: ver px21_fsr31_vk.h. Compilado com -include px21_ffx_compat.h, como o codigo da AMD.
#include "px21_fsr31_vk.h"
#include <vector>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

namespace { PFN_vkGetInstanceProcAddr gGipa = nullptr; VkInstance gInst = VK_NULL_HANDLE; VkDevice gDev = VK_NULL_HANDLE;
template <typename F> F pega(const char *n) { return reinterpret_cast<F>(gGipa(gInst, n)); } }
extern "C" { // nomes trocados no px21_ffx_compat.h
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice d, const char *n) { static auto f = pega<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr"); PFN_vkVoidFunction r = f(d, n);
    if (!r) if (const size_t c = std::strlen(n); c > 3 && !std::strcmp(n + c - 3, "KHR")) r = f(d, std::string(n, c - 3).c_str()); // extensao antiga que virou parte do Vulkan
    return r; }
VKAPI_ATTR VkResult VKAPI_CALL vkCreateBuffer(VkDevice d, const VkBufferCreateInfo *i, const VkAllocationCallbacks *a, VkBuffer *b) { return reinterpret_cast<PFN_vkCreateBuffer>(vkGetDeviceProcAddr(d, "vkCreateBuffer"))(d, i, a, b); }
VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateDeviceExtensionProperties(VkPhysicalDevice p, const char *l, uint32_t *n, VkExtensionProperties *e) { static auto f = pega<PFN_vkEnumerateDeviceExtensionProperties>("vkEnumerateDeviceExtensionProperties"); return f(p, l, n, e); }
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFeatures(VkPhysicalDevice p, VkPhysicalDeviceFeatures *x) { static auto f = pega<PFN_vkGetPhysicalDeviceFeatures>("vkGetPhysicalDeviceFeatures"); f(p, x); }
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFeatures2(VkPhysicalDevice p, VkPhysicalDeviceFeatures2 *x) { static auto f = pega<PFN_vkGetPhysicalDeviceFeatures2>("vkGetPhysicalDeviceFeatures2"); f(p, x); }
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice p, VkPhysicalDeviceMemoryProperties *x) { static auto f = pega<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties"); f(p, x);
    // a biblioteca da AMD escolhia a memoria "device coherent" (sem cache, mais lenta), que so vale com um recurso que o jogo nao liga: some da lista
    for (uint32_t i = 0; i < x->memoryTypeCount; ++i) if (x->memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD | VK_MEMORY_PROPERTY_DEVICE_UNCACHED_BIT_AMD)) x->memoryTypes[i].propertyFlags = 0; }
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceProperties(VkPhysicalDevice p, VkPhysicalDeviceProperties *x) { static auto f = pega<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties"); f(p, x); }
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceProperties2(VkPhysicalDevice p, VkPhysicalDeviceProperties2 *x) { static auto f = pega<PFN_vkGetPhysicalDeviceProperties2>("vkGetPhysicalDeviceProperties2"); f(p, x); }
}
// so a geracao de quadros (que nao entra) usa esta
FfxErrorCode ffxSetFrameGenerationConfigToSwapchainVK(FfxFrameGenerationConfig const *) { return FFX_ERROR_INVALID_ARGUMENT; }

namespace px21fsr31 {
namespace {
void mensagem(FfxMsgType t, const wchar_t *m) { std::fprintf(stderr, "[PX21-FSR31-V80zj] %s: %ls\n", t == FFX_MESSAGE_TYPE_ERROR ? "erro" : "aviso", m); }
class Real final : public Ampliador {
public:
    std::vector<uint64_t> rascunho; FfxInterface itf{}; VkDeviceContext dc{}; FfxFsr3UpscalerContext ctx{}; bool pronto = false; // (o contexto e grande: objeto sempre no monte)
    uint32_t W = 0, H = 0, SW = 0, SH = 0; FfxResourceInternal comp[3]{}; bool temComp = false; FfxUInt32 idComp = 0;
    ~Real() override { soltar(); }
    void soltar() {
        if (temComp) { for (auto &c : comp) itf.fpDestroyResource(&itf, c, idComp); itf.fpDestroyBackendContext(&itf, idComp); temComp = false; }
        if (pronto) { ffxFsr3UpscalerContextDestroy(&ctx); pronto = false; }
    }
    bool iniciar(VkPhysicalDevice pd, VkDevice d, std::string &motivo) {
        dc.vkDevice = d; dc.vkPhysicalDevice = pd; dc.vkDeviceProcAddr = vkGetDeviceProcAddr;
        const size_t n = ffxGetScratchMemorySizeVK(pd, 2); rascunho.assign(n / 8 + 1, 0);
        if (ffxGetInterfaceVK(&itf, ffxGetDeviceVK(&dc), rascunho.data(), n, 2) != FFX_OK) { motivo = "ffxGetInterfaceVK"; return false; }
        return true;
    }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { return pronto && w == W && h == H && sw == SW && sh == SH; }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override {
        soltar();
        FfxFsr3UpscalerContextDescription cd{}; cd.flags = FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED | FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE;
        cd.maxRenderSize = {w, h}; cd.maxUpscaleSize = {sw, sh}; cd.fpMessage = mensagem; cd.backendInterface = itf;
        if (const FfxErrorCode e = ffxFsr3UpscalerContextCreate(&ctx, &cd); e != FFX_OK) { std::fprintf(stderr, "[PX21-FSR31-V80zj] contexto falhou (%08x)\n", unsigned(e)); return false; }
        pronto = true;
        { // V80zr: ajustes oficiais da AMD (diagnostico): velocidade, reativo, mudanca de sombra, acumulo por quadro, minimo ao descobrir
            static const char *const nomes[5] = {"PX21_FSR31_VELOCIDADE", "PX21_FSR31_REATIVO", "PX21_FSR31_SOMBRA", "PX21_FSR31_ACUMULO", "PX21_FSR31_DESCOBERTO"};
            for (int i = 0; i < 5; ++i) if (const char *e = std::getenv(nomes[i])) { float v = std::strtof(e, nullptr); ffxFsr3UpscalerSetConstant(&ctx, FfxFsr3UpscalerConfigureKey(i), &v); }
        }
        FfxFsr3UpscalerSharedResourceDescriptions sd{};
        if (ffxFsr3UpscalerGetSharedResourceDescriptions(&ctx, &sd) != FFX_OK) return false;
        if (itf.fpCreateBackendContext(&itf, FFX_EFFECT_SHAREDRESOURCES, nullptr, &idComp) != FFX_OK) return false;
        temComp = true; const FfxCreateResourceDescription *ds[3] = {&sd.dilatedDepth, &sd.dilatedMotionVectors, &sd.reconstructedPrevNearestDepth};
        for (int i = 0; i < 3; ++i) if (itf.fpCreateResource(&itf, ds[i], idComp, &comp[i]) != FFX_OK) return false;
        W = w; H = h; SW = sw; SH = sh; return true;
    }
    static FfxResource img(VkImage i, VkFormat f, uint32_t w, uint32_t h, FfxResourceUsage uso, FfxResourceStates e, const wchar_t *nome) {
        FfxResourceDescription d{}; d.type = FFX_RESOURCE_TYPE_TEXTURE2D; d.format = f == VK_FORMAT_D32_SFLOAT ? FFX_SURFACE_FORMAT_R32_FLOAT : ffxGetSurfaceFormatVK(f);
        d.width = w; d.height = h; d.depth = 1; d.mipCount = 1; d.usage = uso;
        return ffxGetResourceVK(reinterpret_cast<void *>(i), d, nome, e);
    }
    bool gravar(VkCommandBuffer cb, const Quadro &q) override {
        if (!pronto || !temComp) return false;
        FfxFsr3UpscalerDispatchDescription d{}; d.commandList = ffxGetCommandListVK(cb);
        d.color = img(q.cor, q.formatoCor, q.w, q.h, FFX_RESOURCE_USAGE_READ_ONLY, FFX_RESOURCE_STATE_COMPUTE_READ, L"cor");
        d.depth = img(q.profundidade, VK_FORMAT_D32_SFLOAT, q.w, q.h, FFX_RESOURCE_USAGE_DEPTHTARGET, FFX_RESOURCE_STATE_COMPUTE_READ, L"profundidade");
        d.motionVectors = img(q.movimento, VK_FORMAT_R16G16_SFLOAT, q.w, q.h, FFX_RESOURCE_USAGE_READ_ONLY, FFX_RESOURCE_STATE_COMPUTE_READ, L"movimento");
        d.output = img(q.saida, q.formatoSaida, q.sw, q.sh, FFX_RESOURCE_USAGE_UAV, FFX_RESOURCE_STATE_UNORDERED_ACCESS, L"saida");
        d.dilatedDepth = itf.fpGetResource(&itf, comp[0]); d.dilatedMotionVectors = itf.fpGetResource(&itf, comp[1]); d.reconstructedPrevNearestDepth = itf.fpGetResource(&itf, comp[2]);
        d.jitterOffset = {q.tremor[0], q.tremor[1]}; d.motionVectorScale = {1.0f, 1.0f};
        d.renderSize = {q.w, q.h}; d.upscaleSize = {q.sw, q.sh}; d.enableSharpening = q.nitidez > 0.0f; d.sharpness = q.nitidez;
        d.frameTimeDelta = q.ms; d.preExposure = 1.0f; d.reset = q.recomecar;
        d.cameraNear = q.longe; d.cameraFar = q.perto; // profundidade invertida: a biblioteca espera os dois trocados
        d.cameraFovAngleVertical = q.campoV; d.viewSpaceToMetersFactor = q.metros;
        static const bool vista = std::getenv("PX21_FSR31_VISTA") != nullptr; if (vista) d.flags |= FFX_FSR3UPSCALER_DISPATCH_DRAW_DEBUG_VIEW; // V80zr: movimento, historico jogado fora etc.
        const FfxErrorCode e = ffxFsr3UpscalerContextDispatch(&ctx, &d);
        if (e != FFX_OK) { static int n = 0; if (n++ < 5) std::fprintf(stderr, "[PX21-FSR31-V80zj] quadro falhou (%08x)\n", unsigned(e)); }
        return e == FFX_OK;
    }
};
}
void ligarVulkan(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkDevice d) { gGipa = gipa; gInst = i; gDev = d; } // V80zl: a geracao de quadros usa os mesmos ponteiros
std::unique_ptr<Ampliador> Ampliador::criar(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo) {
    gGipa = gipa; gInst = i; gDev = d; auto r = std::make_unique<Real>(); if (!r->iniciar(pd, d, motivo)) return nullptr; return r;
}
void tremor(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) {
    const int32_t n = ffxFsr3UpscalerGetJitterPhaseCount(int32_t(w), int32_t(sw)); x = y = 0; ffxFsr3UpscalerGetJitterOffset(&x, &y, int32_t(quadro % uint32_t(n > 0 ? n : 1)), n);
}
}
