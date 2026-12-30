// PX21 V80zk: ver px21_ampliadores_win.h. Convencoes (iguais nas tres e no FSR 3.1): movimento = posicao anterior - atual em pixels da cena;
// tremor = quanto a cena andou em pixels (direita/baixo positivos); profundidade invertida; entradas em leitura, saida em GENERAL.
// NAO TESTADO numa placa: escrito pelos guias oficiais (XeSS 3.0.2, DLSS 310.9.16, FSR SDK 2.4.0).
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "px21_ampliadores_win.h"
#include <algorithm>
#include <cmath> // V80zl
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#ifdef PX21_TEM_XESS
#include "xess/xess_vk.h"
#endif
#ifdef PX21_TEM_FSR4
#include "ffx_api.h"
#include "ffx_api_types.h"
#include "vk/ffx_api_vk.h"
#include "ffx_upscale.h"
#include "ffx_framegeneration.h" // V80zm
#endif
#ifdef PX21_TEM_DLSS
#include "nvsdk_ngx_vk.h"
#include "nvsdk_ngx_helpers.h"
#include "nvsdk_ngx_helpers_vk.h"
#include "nvsdk_ngx_helpers_dlssg_vk.h" // V80zl
#endif
namespace px21ampl {
using px21fsr31::Ampliador; using px21fsr31::Quadro;
namespace {
std::filesystem::path pastaBib() {
#ifdef _WIN32
    wchar_t b[4096]; const DWORD n = GetModuleFileNameW(nullptr, b, 4096); return std::filesystem::path(std::wstring(b, n)).parent_path() / L"bibliotecas";
#else
    std::error_code e; return std::filesystem::read_symlink("/proc/self/exe", e).parent_path() / "bibliotecas";
#endif
}
[[maybe_unused]] void *abrirDll(const char *nome) { // so da pasta do jogo (nunca do PATH); as dependencias saem da mesma pasta
    const auto p = pastaBib() / nome;
#ifdef _WIN32
    return reinterpret_cast<void *>(LoadLibraryExW(p.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH));
#else
    return dlopen(p.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}
template <class F> [[maybe_unused]] bool achar(void *dll, const char *nome, F &f) {
#ifdef _WIN32
    f = reinterpret_cast<F>(GetProcAddress(reinterpret_cast<HMODULE>(dll), nome));
#else
    f = reinterpret_cast<F>(dlsym(dll, nome));
#endif
    return f != nullptr;
}
[[maybe_unused]] void juntar(std::vector<const char *> &v, const char *e) { for (auto *x : v) if (!std::strcmp(x, e)) return; v.push_back(e); }
struct Tam { uint32_t w = 0, h = 0, sw = 0, sh = 0; bool igual(uint32_t a, uint32_t b, uint32_t c, uint32_t d) const { return w == a && h == b && sw == c && sh == d; } };

// ---------------------------------------------------------------- XeSS
#ifdef PX21_TEM_XESS
struct Xe {
    bool ok = false;
#define PX21_XE(X) X(xessVKGetRequiredInstanceExtensions) X(xessVKGetRequiredDeviceExtensions) X(xessVKGetRequiredDeviceFeatures) X(xessVKCreateContext) X(xessVKInit) X(xessVKExecute) X(xessDestroyContext) X(xessGetOptimalInputResolution)
#define X(f) decltype(&::f) f = nullptr;
    PX21_XE(X)
#undef X
    Xe() { void *h = abrirDll("libxess.dll"); if (!h) return; ok = true;
#define X(f) ok = achar(h, #f, f) && ok;
        PX21_XE(X)
#undef X
    }
};
Xe &xe() { static Xe x; return x; }
bool gXePlaca = false; // a placa foi criada com o que o XeSS pede
class AmplXe final : public Ampliador {
public:
    VkInstance i; VkPhysicalDevice pd; VkDevice d; xess_context_handle_t c = nullptr; Tam t; bool pronto = false;
    ~AmplXe() override { if (c) xe().xessDestroyContext(c); }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { return pronto && t.igual(w, h, sw, sh); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override {
        pronto = false; t = {w, h, sw, sh}; const xess_2d_t alvo{sw, sh};
        // o XeSS so aceita entradas dentro da faixa de um dos modos: procura do mais nitido para o mais leve
        static const xess_quality_settings_t modos[] = {XESS_QUALITY_SETTING_AA, XESS_QUALITY_SETTING_ULTRA_QUALITY_PLUS, XESS_QUALITY_SETTING_ULTRA_QUALITY, XESS_QUALITY_SETTING_QUALITY,
                                                        XESS_QUALITY_SETTING_BALANCED, XESS_QUALITY_SETTING_PERFORMANCE, XESS_QUALITY_SETTING_ULTRA_PERFORMANCE};
        for (auto q : modos) {
            xess_2d_t bom{}, menor{}, maior{}; if (int(xe().xessGetOptimalInputResolution(c, &alvo, q, &bom, &menor, &maior)) < 0) continue;
            if (w < menor.x || h < menor.y || w > maior.x || h > maior.y) continue;
            xess_vk_init_params_t p{}; p.outputResolution = alvo; p.qualitySetting = q; p.initFlags = XESS_INIT_FLAG_INVERTED_DEPTH | XESS_INIT_FLAG_LDR_INPUT_COLOR;
            const xess_result_t r = xe().xessVKInit(c, &p); pronto = r == XESS_RESULT_SUCCESS;
            std::fprintf(stderr, "[PX21-XESS-V80zk] %ux%u -> %ux%u modo %d: %d\n", w, h, sw, sh, int(q), int(r)); return pronto;
        }
        std::fprintf(stderr, "[PX21-XESS-V80zk] %ux%u -> %ux%u: fora das faixas aceitas\n", w, h, sw, sh); return false;
    }
    static xess_vk_image_view_info img(VkImage i, VkImageView v, VkFormat f, VkImageAspectFlags a, uint32_t w, uint32_t h) {
        xess_vk_image_view_info x{}; x.image = i; x.imageView = v; x.format = f; x.subresourceRange = {a, 0, 1, 0, 1}; x.width = w; x.height = h; return x; }
    bool gravar(VkCommandBuffer cb, const Quadro &q) override {
        if (!pronto) return false;
        xess_vk_execute_params_t p{}; p.colorTexture = img(q.cor, q.vCor, q.formatoCor, VK_IMAGE_ASPECT_COLOR_BIT, q.w, q.h);
        p.velocityTexture = img(q.movimento, q.vMovimento, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT, q.w, q.h);
        p.depthTexture = img(q.profundidade, q.vProfundidade, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT, q.w, q.h);
        p.outputTexture = img(q.saida, q.vSaida, q.formatoSaida, VK_IMAGE_ASPECT_COLOR_BIT, q.sw, q.sh);
        p.jitterOffsetX = q.tremor[0]; p.jitterOffsetY = q.tremor[1]; p.exposureScale = 1.0f; p.resetHistory = q.recomecar; p.inputWidth = q.w; p.inputHeight = q.h;
        const xess_result_t r = xe().xessVKExecute(c, cb, &p);
        if (int(r) < 0) { static int n = 0; if (n++ < 5) std::fprintf(stderr, "[PX21-XESS-V80zk] quadro falhou (%d)\n", int(r)); }
        return int(r) >= 0; // positivos = avisos (driver antigo)
    }
};
#endif
// ---------------------------------------------------------------- FSR 4
#ifdef PX21_TEM_FSR4
struct Ffx {
    bool ok = false; PfnFfxCreateContext criar = nullptr; PfnFfxDestroyContext soltar = nullptr; PfnFfxQuery perguntar = nullptr; PfnFfxDispatch gravar = nullptr; PfnFfxConfigure ajustar = nullptr; // V80zm
    Ffx() { void *h = abrirDll("amd_fidelityfx_loader_vk.dll"); // ele mesmo abre a amd_fidelityfx_upscaler_vk.dll da mesma pasta
        ok = h && achar(h, "ffxCreateContext", criar) && achar(h, "ffxDestroyContext", soltar) && achar(h, "ffxQuery", perguntar) && achar(h, "ffxDispatch", gravar) && achar(h, "ffxConfigure", ajustar); }
};
Ffx &ffx() { static Ffx x; return x; }
bool versao4(VkDeviceContext &dc, uint64_t &id, uint64_t efeito = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE) { // a DLL traz tambem o FSR 2 e o 3: so vale se a placa roda um 4.x
    uint64_t n = 0; ffxQueryDescGetVersions v{}; v.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS; v.createDescType = efeito; v.device = &dc; v.outputCount = &n;
    if (ffx().perguntar(nullptr, &v.header) != FFX_API_RETURN_OK || !n) return false;
    std::vector<uint64_t> ids(n); std::vector<const char *> nomes(n); v.versionIds = ids.data(); v.versionNames = nomes.data();
    if (ffx().perguntar(nullptr, &v.header) != FFX_API_RETURN_OK) return false;
    for (uint64_t k = 0; k < n; ++k) if (nomes[k] && nomes[k][0] == '4') { id = ids[k]; return true; } // a lista vem da mais nova para a mais antiga
    return false;
}
class Ampl4 final : public Ampliador {
public:
    VkDeviceContext dc{}; ffxContext c = nullptr; Tam t; uint64_t versao = 0; bool pronto = false;
    ~Ampl4() override { if (c) ffx().soltar(&c, nullptr); }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { return pronto && t.igual(w, h, sw, sh); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override {
        pronto = false; t = {w, h, sw, sh}; if (c) { ffx().soltar(&c, nullptr); c = nullptr; }
        ffxOverrideVersion ov{}; ov.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; ov.versionId = versao;
        ffxCreateBackendVKDesc b{}; b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK; b.header.pNext = &ov.header; b.deviceContext = dc;
        ffxCreateContextDescUpscale u{}; u.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; u.header.pNext = &b.header; u.maxRenderSize = {w, h}; u.maxUpscaleSize = {sw, sh};
        u.flags = FFX_UPSCALE_ENABLE_DEPTH_INVERTED | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE;
        const ffxReturnCode_t r = ffx().criar(&c, &u.header, nullptr); pronto = r == FFX_API_RETURN_OK;
        std::fprintf(stderr, "[PX21-FSR4-V80zk] %ux%u -> %ux%u: %u\n", w, h, sw, sh, unsigned(r)); return pronto;
    }
    static FfxApiResource img(VkImage i, VkFormat f, uint32_t w, uint32_t h, VkImageUsageFlags uso, uint32_t estado) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.imageType = VK_IMAGE_TYPE_2D; ci.format = f; ci.extent = {w, h, 1}; ci.mipLevels = ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.usage = uso;
        return ffxApiGetResourceVK(reinterpret_cast<void *>(i), ffxApiGetImageResourceDescriptionVK(i, ci, 0), estado); }
    bool gravar(VkCommandBuffer cb, const Quadro &q) override {
        if (!pronto) return false;
        ffxDispatchDescUpscale p{}; p.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE; p.commandList = cb;
        p.color = img(q.cor, q.formatoCor, q.w, q.h, VK_IMAGE_USAGE_SAMPLED_BIT, FFX_API_RESOURCE_STATE_COMPUTE_READ);
        p.depth = img(q.profundidade, VK_FORMAT_D32_SFLOAT, q.w, q.h, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, FFX_API_RESOURCE_STATE_COMPUTE_READ);
        p.motionVectors = img(q.movimento, VK_FORMAT_R16G16_SFLOAT, q.w, q.h, VK_IMAGE_USAGE_SAMPLED_BIT, FFX_API_RESOURCE_STATE_COMPUTE_READ);
        p.output = img(q.saida, q.formatoSaida, q.sw, q.sh, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        p.jitterOffset = {q.tremor[0], q.tremor[1]}; p.motionVectorScale = {1.0f, 1.0f}; p.renderSize = {q.w, q.h}; p.upscaleSize = {q.sw, q.sh};
        p.enableSharpening = q.nitidez > 0.0f; p.sharpness = q.nitidez; p.frameTimeDelta = q.ms; p.preExposure = 1.0f; p.reset = q.recomecar;
        p.cameraNear = q.longe; p.cameraFar = q.perto; // profundidade invertida: trocados, como no FSR 3.1
        p.cameraFovAngleVertical = q.campoV; p.viewSpaceToMetersFactor = q.metros; p.flags = FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;
        const ffxReturnCode_t r = ffx().gravar(&c, &p.header);
        if (r != FFX_API_RETURN_OK) { static int n = 0; if (n++ < 5) std::fprintf(stderr, "[PX21-FSR4-V80zk] quadro falhou (%u)\n", unsigned(r)); }
        return r == FFX_API_RETURN_OK;
    }
};
// PX21 V80zm: geracao de quadros do FSR 4 (rede neural da AMD, RX 9000). So a conta do quadro: a tela e o ritmo sao nossos (NO_SWAPCHAIN_CONTEXT_NOTIFY).
// Ordem obrigatoria do guia da 4.0.2, todo quadro: ajustar (Configure), preparar (PrepareV2), gerar (Dispatch). NAO TESTADO em placa.
class Ger4 final : public px21fg::Gerador {
public:
    VkDeviceContext dc{}; ffxContext c = nullptr; Tam t; VkFormat fmt = VK_FORMAT_UNDEFINED; uint64_t versao = 0; bool pronto = false;
    ~Ger4() override { if (c) ffx().soltar(&c, nullptr); }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) override { return pronto && t.igual(w, h, sw, sh) && f == fmt; }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) override {
        pronto = false; t = {w, h, sw, sh}; fmt = f; if (c) { ffx().soltar(&c, nullptr); c = nullptr; }
        ffxOverrideVersion ov{}; ov.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; ov.versionId = versao;
        ffxCreateBackendVKDesc b{}; b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK; b.header.pNext = &ov.header; b.deviceContext = dc;
        ffxCreateContextDescFrameGenerationVersion vs{}; vs.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_VERSION; vs.header.pNext = &b.header; vs.version = FFX_FRAMEGENERATION_VERSION;
        ffxCreateContextDescFrameGeneration g{}; g.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION; g.header.pNext = &vs.header; g.displaySize = {sw, sh}; g.maxRenderSize = {w, h};
        g.flags = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED; g.backBufferFormat = ffxApiGetSurfaceFormatVK(f);
        const ffxReturnCode_t r = ffx().criar(&c, &g.header, nullptr); pronto = r == FFX_API_RETURN_OK; if (!pronto) c = nullptr;
        std::fprintf(stderr, "[PX21-FSR4FG-V80zm] %ux%u -> %ux%u: %u\n", w, h, sw, sh, unsigned(r)); return pronto; }
    static bool falha(const char *o, ffxReturnCode_t r) { if (r == FFX_API_RETURN_OK) return false; static int n = 0; if (n++ < 6) std::fprintf(stderr, "[PX21-FSR4FG-V80zm] %s falhou (%u)\n", o, unsigned(r)); return true; }
    bool gravar(VkCommandBuffer cb, const px21fg::Quadro &q) override {
        if (!pronto) return false; const FfxApiRect2D tudo{0, 0, int32_t(t.sw), int32_t(t.sh)};
        const auto le = [&](VkImage i) { return Ampl4::img(i, fmt, t.sw, t.sh, VK_IMAGE_USAGE_SAMPLED_BIT, FFX_API_RESOURCE_STATE_COMPUTE_READ); };
        ffxConfigureDescFrameGeneration a{}; a.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION; a.frameGenerationEnabled = true; a.flags = FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
        if (q.semHud) a.HUDLessColor = le(q.semHud); a.generationRect = tudo; a.frameID = q.numero;
        if (falha("ajuste", ffx().ajustar(&c, &a.header))) return false;
        ffxDispatchDescFrameGenerationPrepareV2 p{}; p.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2; p.frameID = q.numero; p.flags = a.flags; p.commandList = cb; p.renderSize = {t.w, t.h};
        p.jitterOffset = {q.tremor[0], q.tremor[1]}; p.motionVectorScale = {1.0f, 1.0f}; p.frameTimeDelta = q.ms; p.reset = q.recomecar; p.cameraNear = q.longe; p.cameraFar = q.perto; // profundidade invertida: trocados, como no FSR 3.1
        p.cameraFovAngleVertical = q.campoV; p.viewSpaceToMetersFactor = q.metros; p.cameraUp[1] = p.cameraRight[0] = p.cameraForward[2] = 1.0f; // o jogo so da a transformacao tela -> tela: camera parada na origem
        p.depth = Ampl4::img(q.profundidade, VK_FORMAT_D32_SFLOAT, t.w, t.h, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, FFX_API_RESOURCE_STATE_COMPUTE_READ);
        p.motionVectors = Ampl4::img(q.movimento, VK_FORMAT_R16G16_SFLOAT, t.w, t.h, VK_IMAGE_USAGE_SAMPLED_BIT, FFX_API_RESOURCE_STATE_COMPUTE_READ);
        if (falha("preparo", ffx().gravar(&c, &p.header))) return false;
        ffxDispatchDescFrameGeneration g{}; g.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION; g.commandList = cb; g.presentColor = le(q.pronta); g.numGeneratedFrames = 1; g.reset = q.recomecar;
        g.outputs[0] = Ampl4::img(q.saida, fmt, t.sw, t.sh, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        g.backbufferTransferFunction = FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB; g.minMaxLuminance[1] = 1.0f; g.generationRect = tudo; g.frameID = q.numero;
        return !falha("geracao", ffx().gravar(&c, &g.header)); }
};
#endif
// ---------------------------------------------------------------- DLSS
#ifdef PX21_TEM_DLSS
// So entra com -DPX21_DLSS=ON: a licenca da NVIDIA pede a marca dela na abertura e nos creditos de quem distribui (decisao do usuario: sem logotipo).
constexpr const char *kProjeto = "7d0b5a52-3c1e-4f0a-9b58-61c2f4a80e17"; // identificador proprio, sem relacao com ninguem
struct Ngx { // o NGX nao aceita duas chamadas ao mesmo tempo
    std::recursive_mutex mx; int usos = 0; NVSDK_NGX_Parameter *cap = nullptr; bool tem = false; std::wstring pasta, dados; const wchar_t *lista[1]{}; NVSDK_NGX_FeatureCommonInfo info{};
    Ngx() { std::error_code e; pasta = pastaBib().wstring(); dados = std::filesystem::temp_directory_path(e).wstring(); lista[0] = pasta.c_str(); info.PathListInfo.Path = lista; info.PathListInfo.Length = 1; }
    NVSDK_NGX_FeatureDiscoveryInfo pergunta(NVSDK_NGX_Feature qual = NVSDK_NGX_Feature_SuperSampling) const {
        NVSDK_NGX_FeatureDiscoveryInfo f{}; f.SDKVersion = NVSDK_NGX_Version_API; f.FeatureID = qual; f.Identifier.IdentifierType = NVSDK_NGX_Application_Identifier_Type_Project_Id;
        f.Identifier.v.ProjectDesc.ProjectId = kProjeto; f.Identifier.v.ProjectDesc.EngineType = NVSDK_NGX_ENGINE_TYPE_CUSTOM; f.Identifier.v.ProjectDesc.EngineVersion = "1.0";
        f.ApplicationDataPath = dados.c_str(); f.FeatureInfo = &info; return f; }
    bool entrar(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d) {
        std::lock_guard<std::recursive_mutex> lk(mx); if (usos++) return tem;
        const auto gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(i, "vkGetDeviceProcAddr")); int ha = 0;
        if (NVSDK_NGX_FAILED(NVSDK_NGX_VULKAN_Init_with_ProjectID(kProjeto, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", dados.c_str(), i, pd, d, gipa, gdpa, &info))) { usos = 0; return tem = false; }
        tem = NVSDK_NGX_SUCCEED(NVSDK_NGX_VULKAN_GetCapabilityParameters(&cap)) && cap && NVSDK_NGX_SUCCEED(NVSDK_NGX_Parameter_GetI(cap, NVSDK_NGX_Parameter_SuperSampling_Available, &ha)) && ha;
        return tem; }
    void sair(VkDevice d) { std::lock_guard<std::recursive_mutex> lk(mx); if (!usos || --usos) return; if (cap) NVSDK_NGX_VULKAN_DestroyParameters(cap); cap = nullptr; tem = false; NVSDK_NGX_VULKAN_Shutdown1(d); }
};
Ngx &ngx() { static Ngx x; return x; }
// V80zl: geracao de quadros do DLSS. So grava comandos; quem mostra os dois quadros no ritmo certo e o jogo (como o guia da NVIDIA pede sem o Streamline).
class GerDlss final : public px21fg::Gerador {
public:
    VkDevice d = VK_NULL_HANDLE; bool dentro = false; NVSDK_NGX_Handle *c = nullptr; NVSDK_NGX_Parameter *par = nullptr; Tam t; VkFormat fmt = VK_FORMAT_UNDEFINED; bool pronto = false;
    ~GerDlss() override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (c) NVSDK_NGX_VULKAN_ReleaseFeature(c); if (par) NVSDK_NGX_VULKAN_DestroyParameters(par); if (dentro) ngx().sair(d); }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) override { return pronto && t.igual(w, h, sw, sh) && f == fmt; }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) override {
        std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (c) { NVSDK_NGX_VULKAN_ReleaseFeature(c); c = nullptr; }
        t = {w, h, sw, sh}; fmt = f; return pronto = par != nullptr; }
    static void inv4(const float *m, float *o) { // Gauss-Jordan (matrizes de camera: sempre invertiveis; se nao for, identidade)
        double a[4][8]; for (int l = 0; l < 4; ++l) for (int k = 0; k < 4; ++k) { a[l][k] = m[l * 4 + k]; a[l][k + 4] = l == k; }
        for (int k = 0; k < 4; ++k) { int p = k; for (int l = k + 1; l < 4; ++l) if (std::abs(a[l][k]) > std::abs(a[p][k])) p = l;
            if (std::abs(a[p][k]) < 1e-12) { for (int i = 0; i < 16; ++i) o[i] = i % 5 == 0; return; }
            if (p != k) for (int i = 0; i < 8; ++i) std::swap(a[p][i], a[k][i]);
            const double v = a[k][k]; for (int i = 0; i < 8; ++i) a[k][i] /= v; for (int l = 0; l < 4; ++l) if (l != k) { const double x = a[l][k]; for (int i = 0; i < 8; ++i) a[l][i] -= x * a[k][i]; } }
        for (int l = 0; l < 4; ++l) for (int k = 0; k < 4; ++k) o[l * 4 + k] = float(a[l][k + 4]); }
    bool gravar(VkCommandBuffer cb, const px21fg::Quadro &q) override {
        if (!pronto) return false; std::lock_guard<std::recursive_mutex> lk(ngx().mx);
        if (!c) { NVSDK_NGX_DLSSG_Create_Params p{}; p.Width = t.sw; p.Height = t.sh; p.NativeBackbufferFormat = unsigned(fmt); p.RenderWidth = t.w; p.RenderHeight = t.h;
            const NVSDK_NGX_Result r = NGX_VK_CREATE_DLSSG(cb, 1, 1, &c, par, &p); if (NVSDK_NGX_FAILED(r)) { c = nullptr; pronto = false; std::fprintf(stderr, "[PX21-DLSSG-V80zl] criacao falhou (%08x)\n", unsigned(r)); return false; } }
        const VkImageSubresourceRange rc{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, rp{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        NVSDK_NGX_Resource_VK pro = NVSDK_NGX_Create_ImageView_Resource_VK(q.vPronta, q.pronta, rc, fmt, t.sw, t.sh, false), sem = NVSDK_NGX_Create_ImageView_Resource_VK(q.vSemHud, q.semHud, rc, fmt, t.sw, t.sh, false),
            prof = NVSDK_NGX_Create_ImageView_Resource_VK(q.vProfundidade, q.profundidade, rp, VK_FORMAT_D32_SFLOAT, t.w, t.h, false), mov = NVSDK_NGX_Create_ImageView_Resource_VK(q.vMovimento, q.movimento, rc, VK_FORMAT_R16G16_SFLOAT, t.w, t.h, false),
            sai = NVSDK_NGX_Create_ImageView_Resource_VK(q.vSaida, q.saida, rc, fmt, t.sw, t.sh, true);
        NVSDK_NGX_VK_DLSSG_Eval_Params e{}; e.pBackbuffer = &pro; e.pHudless = q.semHud ? &sem : nullptr; e.pDepth = &prof; e.pMVecs = &mov; e.pOutputInterpFrame = &sai;
        NVSDK_NGX_DLSSG_Opt_Eval_Params o{}; const float asp = 4.0f / 3.0f * q.largura, tg = std::tan(q.campoV * 0.5f), fn = std::max(q.longe - q.perto, 1e-3f);
        float (&P)[4][4] = o.cameraViewToClip; P[0][0] = 1.0f / (tg * asp); P[1][1] = 1.0f / tg; P[2][2] = -q.perto / fn; P[2][3] = 1.0f; P[3][2] = q.longe * q.perto / fn; // profundidade invertida, vetor em linha
        inv4(&P[0][0], &o.clipToCameraView[0][0]); std::memcpy(o.clipToPrevClip, q.paraAntes, 64); inv4(q.paraAntes, &o.prevClipToClip[0][0]);
        for (int i = 0; i < 4; ++i) o.clipToLensClip[i][i] = 1.0f;
        o.jitterOffset[0] = q.tremor[0]; o.jitterOffset[1] = q.tremor[1]; o.mvecScale[0] = o.mvecScale[1] = 1.0f; o.cameraUp[1] = o.cameraRight[0] = o.cameraFwd[2] = 1.0f; // o jogo so da a transformacao tela -> tela: camera na origem
        o.cameraNear = q.perto; o.cameraFar = q.longe; o.cameraFOV = q.campoV; o.cameraAspectRatio = asp; o.depthInverted = true; o.cameraMotionIncluded = true; o.multiFrameCount = q.total; o.multiFrameIndex = q.indice; // V80zm
        o.reset = q.indice == 1 && (q.recomecar || q.numero != ultimo + 1); ultimo = q.numero; // (o guia: recomeco so no indice 1)
        const NVSDK_NGX_Result r = NGX_VK_EVALUATE_DLSSG(cb, c, par, &e, &o);
        if (NVSDK_NGX_FAILED(r)) { static int n = 0; if (n++ < 5) std::fprintf(stderr, "[PX21-DLSSG-V80zl] quadro falhou (%08x)\n", unsigned(r)); }
        return NVSDK_NGX_SUCCEED(r); }
    uint64_t ultimo = 0; uint32_t maxQ = 1; uint32_t maximo() const override { return maxQ; } // V80zm
};
class AmplDlss final : public Ampliador {
public:
    VkDevice d = VK_NULL_HANDLE; bool dentro = false, pronto = false; NVSDK_NGX_Handle *c = nullptr; Tam t; NVSDK_NGX_PerfQuality_Value modo = NVSDK_NGX_PerfQuality_Value_MaxQuality;
    ~AmplDlss() override { std::lock_guard<std::recursive_mutex> lk(ngx().mx); if (c) NVSDK_NGX_VULKAN_ReleaseFeature(c); if (dentro) ngx().sair(d); }
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { return pronto && t.igual(w, h, sw, sh); }
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override {
        std::lock_guard<std::recursive_mutex> lk(ngx().mx); pronto = false; t = {w, h, sw, sh}; if (c) { NVSDK_NGX_VULKAN_ReleaseFeature(c); c = nullptr; }
        static const NVSDK_NGX_PerfQuality_Value modos[] = {NVSDK_NGX_PerfQuality_Value_DLAA, NVSDK_NGX_PerfQuality_Value_MaxQuality, NVSDK_NGX_PerfQuality_Value_Balanced, NVSDK_NGX_PerfQuality_Value_MaxPerf, NVSDK_NGX_PerfQuality_Value_UltraPerformance};
        for (auto q : modos) {
            unsigned bw = 0, bh = 0, Mw = 0, Mh = 0, mw = 0, mh = 0; float n = 0.0f;
            if (NVSDK_NGX_FAILED(NGX_DLSS_GET_OPTIMAL_SETTINGS(ngx().cap, sw, sh, q, &bw, &bh, &Mw, &Mh, &mw, &mh, &n)) || !bw || !bh) continue;
            if (w < std::min(bw, mw ? mw : bw) || h < std::min(bh, mh ? mh : bh) || w > std::max(bw, Mw) || h > std::max(bh, Mh)) continue;
            modo = q; pronto = true; break; }
        std::fprintf(stderr, "[PX21-DLSS-V80zk] %ux%u -> %ux%u: %s (modo %d)\n", w, h, sw, sh, pronto ? "ok" : "fora das faixas aceitas", int(modo)); return pronto;
    }
    bool gravar(VkCommandBuffer cb, const Quadro &q) override {
        if (!pronto) return false; std::lock_guard<std::recursive_mutex> lk(ngx().mx);
        if (!c) { // a criacao precisa de uma lista de comandos: vai na do proprio quadro, uma vez
            if (const char *e = std::getenv("PX21_DLSS_MODELO"); e && *e) { // K = DLSS 4; L e M = DLSS 4.5; sem a variavel a NVIDIA escolhe pelo modo
                const unsigned m = e[0] == 'K' ? NVSDK_NGX_DLSS_Hint_Render_Preset_K : e[0] == 'L' ? NVSDK_NGX_DLSS_Hint_Render_Preset_L : e[0] == 'M' ? NVSDK_NGX_DLSS_Hint_Render_Preset_M : NVSDK_NGX_DLSS_Hint_Render_Preset_Default;
                for (const char *n : {NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced,
                                      NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance}) NVSDK_NGX_Parameter_SetUI(ngx().cap, n, m); }
            NVSDK_NGX_DLSS_Create_Params p{}; p.Feature.InWidth = q.w; p.Feature.InHeight = q.h; p.Feature.InTargetWidth = q.sw; p.Feature.InTargetHeight = q.sh; p.Feature.InPerfQualityValue = modo;
            p.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            const NVSDK_NGX_Result r = NGX_VULKAN_CREATE_DLSS_EXT1(d, cb, 1, 1, &c, ngx().cap, &p);
            if (NVSDK_NGX_FAILED(r)) { c = nullptr; pronto = false; std::fprintf(stderr, "[PX21-DLSS-V80zk] criacao falhou (%08x)\n", unsigned(r)); return false; }
        }
        const VkImageSubresourceRange rc{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, rp{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        NVSDK_NGX_Resource_VK cor = NVSDK_NGX_Create_ImageView_Resource_VK(q.vCor, q.cor, rc, q.formatoCor, q.w, q.h, false), prof = NVSDK_NGX_Create_ImageView_Resource_VK(q.vProfundidade, q.profundidade, rp, VK_FORMAT_D32_SFLOAT, q.w, q.h, false),
                              mov = NVSDK_NGX_Create_ImageView_Resource_VK(q.vMovimento, q.movimento, rc, VK_FORMAT_R16G16_SFLOAT, q.w, q.h, false), sai = NVSDK_NGX_Create_ImageView_Resource_VK(q.vSaida, q.saida, rc, q.formatoSaida, q.sw, q.sh, true);
        NVSDK_NGX_VK_DLSS_Eval_Params p{}; p.Feature.pInColor = &cor; p.Feature.pInOutput = &sai; p.pInDepth = &prof; p.pInMotionVectors = &mov; p.InJitterOffsetX = q.tremor[0]; p.InJitterOffsetY = q.tremor[1];
        p.InRenderSubrectDimensions = {q.w, q.h}; p.InReset = q.recomecar; p.InMVScaleX = p.InMVScaleY = 1.0f; p.InPreExposure = p.InExposureScale = 1.0f; p.InFrameTimeDeltaInMsec = q.ms;
        const NVSDK_NGX_Result r = NGX_VULKAN_EVALUATE_DLSS_EXT(cb, c, ngx().cap, &p);
        if (NVSDK_NGX_FAILED(r)) { static int n = 0; if (n++ < 5) std::fprintf(stderr, "[PX21-DLSS-V80zk] quadro falhou (%08x)\n", unsigned(r)); }
        return NVSDK_NGX_SUCCEED(r);
    }
};
#endif
} // namespace

void pedirInstancia(std::vector<const char *> &ext) {
    (void)ext;
#ifdef PX21_TEM_XESS
    if (xe().ok) { uint32_t n = 0, api = 0; const char *const *e = nullptr; if (xe().xessVKGetRequiredInstanceExtensions(&n, &e, &api) == XESS_RESULT_SUCCESS) for (uint32_t k = 0; k < n; ++k) juntar(ext, e[k]); }
#endif
#ifdef PX21_TEM_DLSS
    { std::lock_guard<std::recursive_mutex> lk(ngx().mx); const auto f = ngx().pergunta(); uint32_t n = 0; VkExtensionProperties *e = nullptr;
      if (NVSDK_NGX_SUCCEED(NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&f, &n, &e))) for (uint32_t k = 0; k < n; ++k) juntar(ext, e[k].extensionName); }
#endif
}
void *pedirPlaca(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, std::vector<const char *> &ext, VkPhysicalDeviceFeatures2 &f2,
                VkPhysicalDeviceVulkan12Features &q12, VkPhysicalDeviceVulkan13Features &q13, const VkPhysicalDeviceVulkan12Features &t12, const VkPhysicalDeviceVulkan13Features &t13) {
    (void)gipa; (void)i; (void)pd; (void)ext; (void)f2; (void)q12; (void)q13; (void)t12; (void)t13; void *corrente = &f2;
#ifdef PX21_TEM_FSR4
    if (ffx().ok) { // o guia da AMD nao lista os recursos: sao os que a DLL procura; so liga o que a placa tem
        q12.shaderFloat16 = t12.shaderFloat16; q12.shaderInt8 = t12.shaderInt8; q12.storageBuffer8BitAccess = t12.storageBuffer8BitAccess; q12.vulkanMemoryModel = t12.vulkanMemoryModel;
        q13.synchronization2 = t13.synchronization2; q13.subgroupSizeControl = t13.subgroupSizeControl; q13.computeFullSubgroups = t13.computeFullSubgroups; q13.shaderIntegerDotProduct = t13.shaderIntegerDotProduct; q13.maintenance4 = t13.maintenance4;
        const auto enumerar = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(gipa(i, "vkEnumerateDeviceExtensionProperties")); const auto recursos = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(gipa(i, "vkGetPhysicalDeviceFeatures2"));
        uint32_t n = 0; enumerar(pd, nullptr, &n, nullptr); std::vector<VkExtensionProperties> es(n); enumerar(pd, nullptr, &n, es.data());
        auto tem = [&](const char *x) { for (auto &e : es) if (!std::strcmp(e.extensionName, x)) return true; return false; };
#ifdef VK_KHR_cooperative_matrix
        static VkPhysicalDeviceCooperativeMatrixFeaturesKHR cm{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
        if (tem(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME)) { cm.pNext = nullptr; VkPhysicalDeviceFeatures2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; p.pNext = &cm; recursos(pd, &p);
            if (cm.cooperativeMatrix) { juntar(ext, VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME); cm.pNext = f2.pNext; f2.pNext = &cm; } }
#endif
#ifdef VK_EXT_shader_float8
        static VkPhysicalDeviceShaderFloat8FeaturesEXT f8{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT};
        if (tem(VK_EXT_SHADER_FLOAT8_EXTENSION_NAME)) { f8.pNext = nullptr; VkPhysicalDeviceFeatures2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; p.pNext = &f8; recursos(pd, &p);
            if (f8.shaderFloat8) { juntar(ext, VK_EXT_SHADER_FLOAT8_EXTENSION_NAME); f8.pNext = f2.pNext; f2.pNext = &f8; } }
#endif
        (void)tem; (void)recursos;
    }
#endif
#ifdef PX21_TEM_DLSS
    { std::lock_guard<std::recursive_mutex> lk(ngx().mx); const auto enumerar = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(gipa(i, "vkEnumerateDeviceExtensionProperties"));
      uint32_t m = 0; enumerar(pd, nullptr, &m, nullptr); std::vector<VkExtensionProperties> es(m); enumerar(pd, nullptr, &m, es.data());
      for (auto qual : {NVSDK_NGX_Feature_SuperSampling, NVSDK_NGX_Feature_FrameGeneration}) { // V80zl: um recurso que a placa nao tem nao leva o outro junto
          const auto f = ngx().pergunta(qual); uint32_t n = 0; VkExtensionProperties *e = nullptr; if (NVSDK_NGX_FAILED(NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(i, pd, &f, &n, &e))) continue;
          bool todas = true; for (uint32_t k = 0; k < n; ++k) { bool tem = false; for (const auto &x : es) tem |= !std::strcmp(x.extensionName, e[k].extensionName); todas &= tem; }
          if (todas) for (uint32_t k = 0; k < n; ++k) { juntar(ext, e[k].extensionName); if (!std::strcmp(e[k].extensionName, "VK_KHR_buffer_device_address")) q12.bufferDeviceAddress = t12.bufferDeviceAddress; }
      } }
#endif
#ifdef PX21_TEM_XESS
    if (xe().ok) { // por ultimo: ele ajusta a corrente inteira (acrescenta estruturas dele no fim)
        uint32_t n = 0; const char *const *e = nullptr;
        gXePlaca = xe().xessVKGetRequiredDeviceExtensions(i, pd, &n, &e) == XESS_RESULT_SUCCESS && xe().xessVKGetRequiredDeviceFeatures(i, pd, &corrente) == XESS_RESULT_SUCCESS && corrente;
        if (!corrente) corrente = &f2;
        if (gXePlaca) for (uint32_t k = 0; k < n; ++k) juntar(ext, e[k]); }
#endif
    return corrente;
}
uint32_t aceitos(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d) {
    uint32_t r = 0; std::string m;
    for (Tipo t : {Tipo::FSR4, Tipo::DLSS, Tipo::XeSS}) { m.clear(); const bool ok = criar(t, gipa, i, pd, d, m) != nullptr; if (ok) r |= 1u << int(t);
        std::fprintf(stderr, "[PX21-AMPLIADORES-V80zk] %s: %s\n", t == Tipo::FSR4 ? "FSR 4" : t == Tipo::DLSS ? "DLSS" : "XeSS", ok ? "disponivel" : m.c_str()); }
    return r;
}
std::unique_ptr<px21fg::Gerador> criarGeradorDlss(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo) { // V80zl
    (void)gipa; (void)i; (void)pd; (void)d; motivo = "fora desta compilacao";
#ifdef PX21_TEM_DLSS
    std::lock_guard<std::recursive_mutex> lk(ngx().mx); auto g = std::make_unique<GerDlss>(); g->d = d; ngx().entrar(gipa, i, pd, d); g->dentro = ngx().usos > 0; int ha = 0;
    if (!ngx().cap || NVSDK_NGX_FAILED(NVSDK_NGX_Parameter_GetI(ngx().cap, NVSDK_NGX_Parameter_FrameGeneration_Available, &ha)) || !ha) { motivo = "sem placa RTX 40 ou mais nova, driver ou nvngx_dlssg"; return nullptr; }
    if (NVSDK_NGX_FAILED(NVSDK_NGX_VULKAN_AllocateParameters(&g->par)) || !g->par) { g->par = nullptr; motivo = "parametros"; return nullptr; }
    { unsigned m = 0; if (NVSDK_NGX_SUCCEED(NVSDK_NGX_Parameter_GetUI(ngx().cap, NVSDK_NGX_DLSSG_Parameter_MultiFrameCountMax, &m)) && m > 1) g->maxQ = m > 3 ? 3u : m; } // V80zm: RTX 50 = 3 (4x)
    return g;
#else
    return nullptr;
#endif
}
std::unique_ptr<px21fg::Gerador> criarGeradorFsr4(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo) { // V80zm
    (void)gipa; (void)i; (void)pd; (void)d; motivo = "fora desta compilacao";
#ifdef PX21_TEM_FSR4
    if (!ffx().ok) { motivo = "sem as DLLs da AMD"; return nullptr; }
    auto g = std::make_unique<Ger4>(); g->dc.vkDevice = d; g->dc.vkPhysicalDevice = pd; g->dc.vkDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(i, "vkGetDeviceProcAddr"));
    if (!versao4(g->dc, g->versao, FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION)) { motivo = "a placa so roda a geracao do FSR 3"; return nullptr; }
    return g;
#else
    return nullptr;
#endif
}
std::unique_ptr<Ampliador> criar(Tipo t, PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo) {
    (void)gipa; (void)i; (void)pd; (void)d; motivo = "fora desta compilacao";
#ifdef PX21_TEM_XESS
    if (t == Tipo::XeSS) { if (!xe().ok) { motivo = "sem libxess.dll"; return nullptr; } if (!gXePlaca) { motivo = "a placa nao tem o que ele pede"; return nullptr; }
        auto a = std::make_unique<AmplXe>(); a->i = i; a->pd = pd; a->d = d; const xess_result_t r = xe().xessVKCreateContext(i, pd, d, &a->c);
        if (int(r) < 0 || !a->c) { a->c = nullptr; motivo = "erro " + std::to_string(int(r)); return nullptr; } return a; }
#endif
#ifdef PX21_TEM_FSR4
    if (t == Tipo::FSR4) { if (!ffx().ok) { motivo = "sem as DLLs da AMD"; return nullptr; }
        auto a = std::make_unique<Ampl4>(); a->dc.vkDevice = d; a->dc.vkPhysicalDevice = pd; a->dc.vkDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(i, "vkGetDeviceProcAddr"));
        if (!versao4(a->dc, a->versao)) { motivo = "a placa so roda o FSR 3"; return nullptr; } return a; }
#endif
#ifdef PX21_TEM_DLSS
    if (t == Tipo::DLSS) { auto a = std::make_unique<AmplDlss>(); a->d = d; if (!ngx().entrar(gipa, i, pd, d)) { ngx().sair(d); motivo = "sem placa RTX, driver ou nvngx_dlss.dll"; return nullptr; } a->dentro = true; return a; }
#endif
    return nullptr;
}
}
