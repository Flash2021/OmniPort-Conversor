// PX21 V80px (etapa 9b, passo a): BACKEND VULKAN DA INTERFACE NOVA (px21rhi). Reaproveita as pecas da 2a (V80pv): sub-alocador,
// aneis por quadro, quadros em voo, renderizacao dinamica, swapchain. Acrescenta o que a interface pede no modelo Vulkan/DX12:
//  - tabela UNICA de texturas (descriptor indexing, set 0, "update after bind"): o desenho so leva o indice (constante empurrada);
//  - buffers por desenho em descritores empurrados (set 1: constantes binding 0, armazenamento binding 1);
//  - constantes empurradas (128 bytes) por desenho;
//  - pipelines com constantes de especializacao e CACHE NO DISCO (~/.cache/px21/vulkan_pipelines.bin);
//  - BARREIRAS FINAS calculadas pelo estado de cada imagem (etapa/acesso certos, nada de "todas as etapas");
//  - uma lista de comandos por thread de gravacao; fila compute assincrona (se a placa tiver) sincronizada por semaforo;
//  - apresentacao opcional.
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#if defined(PX21_TEM_VULKAN)
#include "runtime/reescrita/px21_reflex.h" // V80zm
#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include "runtime/reescrita/px21_menu.h" // V80rk: VSync vivo
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_janela.h"
#include "runtime/reescrita/px21_ritmo_quadros.h" // V80xi: relogio preso a tela
#include "runtime/reescrita/px21_imagem_reserva.h" // V81h
#include <condition_variable>
#define VK_NO_PROTOTYPES 1 // PX21 V80ui: funcoes por ponteiro (ver vkAbrirBiblioteca)
#include <vulkan/vulkan.h>
#ifdef PX21_TEM_FSR31
#include "px21_fsr31_vk.h" // PX21 V80zj
#include "px21_fg_vk.h" // PX21 V80zl
#ifdef PX21_TEM_AMPL_WIN
#include "px21_ampliadores_win.h" // PX21 V80zk: XeSS, DLSS e FSR 4 (Windows)
#endif
#endif
#include <SDL.h>
#include <shaderc/shaderc.hpp>
#include <algorithm>
#include <cmath> // V80ro
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <deque>
#include <thread>
#include <unordered_map>

// PX21 V80ui: o Vulkan e carregado em tempo de execucao. Ligado na compilacao, o jogo nem abria num PC sem a libvulkan (mesmo com OpenGL).
#define PX21_VK_FUNCOES(X) X(vkAcquireNextImageKHR) X(vkAllocateCommandBuffers) X(vkAllocateDescriptorSets) X(vkAllocateMemory) X(vkBeginCommandBuffer) X(vkBindBufferMemory) X(vkBindImageMemory) X(vkCmdBeginRendering) X(vkCmdBindDescriptorSets) X(vkCmdBindIndexBuffer) X(vkCmdBindPipeline) X(vkCmdBindVertexBuffers) X(vkCmdCopyBuffer) X(vkCmdCopyBufferToImage) X(vkCmdCopyImage) X(vkCmdCopyImageToBuffer) X(vkCmdDispatch) X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdDrawIndexedIndirect) X(vkCmdDrawIndirect) X(vkCmdEndRendering) X(vkCmdPipelineBarrier) X(vkCmdPushConstants) X(vkCmdResetQueryPool) X(vkCmdSetScissor) X(vkCmdSetViewport) X(vkCmdWriteTimestamp) X(vkCreateBuffer) X(vkCreateCommandPool) X(vkCreateComputePipelines) X(vkCreateDescriptorPool) X(vkCreateDescriptorSetLayout) X(vkCreateDevice) X(vkCreateFence) X(vkCreateGraphicsPipelines) X(vkCreateImage) X(vkCreateImageView) X(vkCreatePipelineCache) X(vkCreatePipelineLayout) X(vkCreateQueryPool) X(vkCreateSampler) X(vkCreateSemaphore) X(vkCreateShaderModule) X(vkCreateSwapchainKHR) X(vkDestroyBuffer) X(vkDestroyCommandPool) X(vkDestroyDescriptorPool) X(vkDestroyDescriptorSetLayout) X(vkDestroyDevice) X(vkDestroyFence) X(vkDestroyImage) X(vkDestroyImageView) X(vkDestroyInstance) X(vkDestroyPipeline) X(vkDestroyPipelineCache) X(vkDestroyPipelineLayout) X(vkDestroyQueryPool) X(vkDestroySampler) X(vkDestroySemaphore) X(vkDestroyShaderModule) X(vkDestroySurfaceKHR) X(vkDestroySwapchainKHR) X(vkDeviceWaitIdle) X(vkEndCommandBuffer) X(vkEnumerateDeviceExtensionProperties) X(vkEnumeratePhysicalDevices) X(vkFreeMemory) X(vkGetBufferMemoryRequirements) X(vkGetDeviceProcAddr) X(vkGetDeviceQueue) X(vkGetImageMemoryRequirements) X(vkGetPhysicalDeviceFeatures) X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR) X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPipelineCacheData) X(vkGetQueryPoolResults) X(vkGetSwapchainImagesKHR) X(vkMapMemory) X(vkQueuePresentKHR) X(vkQueueSubmit) X(vkResetCommandPool) X(vkResetFences) X(vkUpdateDescriptorSets) X(vkWaitForFences)
namespace {
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
PFN_vkCreateInstance vkCreateInstance = nullptr;
#define X(n) PFN_##n n = nullptr;
PX21_VK_FUNCOES(X)
#undef X
bool vkAbrirBiblioteca() {
    if (vkCreateInstance) return true;
#if defined(_WIN32)
    const char *nomes[] = {"vulkan-1.dll"};
#elif defined(__ANDROID__)
    const char *nomes[] = {"libvulkan.so"};
#else
    const char *nomes[] = {"libvulkan.so.1", "libvulkan.so"};
#endif
    for (const char *n : nomes) if (void *b = SDL_LoadObject(n)) {
        vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_LoadFunction(b, "vkGetInstanceProcAddr"));
        if (vkGetInstanceProcAddr) vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(vkGetInstanceProcAddr(nullptr, "vkCreateInstance"));
        if (vkCreateInstance) return true; // a biblioteca fica aberta ate o fim do programa
        SDL_UnloadObject(b);
    }
    return false;
}
// funcoes da instancia (as da placa tambem vem por aqui). As de janela faltam numa instancia sem superficie: so as outras sao exigidas
const char *vkCarregarFuncoes(VkInstance i) {
    const char *faltou = nullptr;
#define X(n) n = reinterpret_cast<PFN_##n>(vkGetInstanceProcAddr(i, #n)); if (!n && !std::strstr(#n, "Surface") && !std::strstr(#n, "Swapchain") && !std::strstr(#n, "Present") && !std::strstr(#n, "NextImage")) faltou = #n;
    PX21_VK_FUNCOES(X)
#undef X
    return faltou;
}
} // namespace

namespace px21vk {
// GLSL -> SPIR-V (shaderc, otimizacao de desempenho, alvo Vulkan 1.3). Vazio = erro (mensagem em 'erro'). V80qk: veio do modulo V80pt.
std::vector<uint32_t> compilar(const std::string &fonte, shaderc_shader_kind tipo, const char *nome, std::string &erro) {
    shaderc::Compiler c;
    shaderc::CompileOptions o;
    o.SetOptimizationLevel(shaderc_optimization_level_performance);
    o.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_3);
    const auto r = c.CompileGlslToSpv(fonte, tipo, nome, o);
    if (r.GetCompilationStatus() != shaderc_compilation_status_success) { erro = r.GetErrorMessage(); return {}; }
    return {r.cbegin(), r.cend()};
}
}

namespace px21rhi {
namespace {

#define VKR(x) do { const VkResult r_ = (x); if (r_ != VK_SUCCESS) std::fprintf(stderr, "[PX21-RHI-V80px] %s = %d (linha %d)\n", #x, int(r_), __LINE__); } while (0)

constexpr uint32_t kQuadros = 3;
constexpr uint32_t kMarcas = 2; // V80rs/V81b: marcas de tempo por quadro (comeco e fim)
constexpr uint32_t kTexturas = 4096;  // tamanho da tabela unica

VkFormat vkFormato(Formato f) {
    switch (f) {
    case Formato::RGBA8: return VK_FORMAT_R8G8B8A8_UNORM;
    case Formato::BGRA8: return VK_FORMAT_B8G8R8A8_UNORM;
    case Formato::D32F: return VK_FORMAT_D32_SFLOAT;
    case Formato::RG16F: return VK_FORMAT_R16G16_SFLOAT;
    case Formato::RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case Formato::R32U: return VK_FORMAT_R32_UINT;
    case Formato::BC7: return VK_FORMAT_BC7_UNORM_BLOCK; // V80ws
    }
    return VK_FORMAT_R8G8B8A8_UNORM;
}
uint32_t bytesTexel(Formato f) { return f == Formato::RGBA16F ? 8u : 4u; }

// ---- estados das imagens -> layout, etapa e acesso (barreiras finas) ----
enum class Est : uint8_t { Indef, Leitura, AlvoCor, AlvoProf, CopiaDe, CopiaPara, Armaz, Apresentar };
struct EstVk { VkImageLayout layout; VkPipelineStageFlags etapa; VkAccessFlags acesso; };
EstVk estVk(Est e, bool prof) {
    switch (e) {
    case Est::Indef: return {VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0};
    case Est::Leitura: return {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT};
    case Est::AlvoCor: return {VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
    case Est::AlvoProf: return {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    case Est::CopiaDe: return {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT};
    case Est::CopiaPara: return {VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    case Est::Armaz: return {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    case Est::Apresentar: return {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0};
    }
    (void)prof;
    return {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
}
bool escreve(Est e) { return e == Est::AlvoCor || e == Est::AlvoProf || e == Est::CopiaPara || e == Est::Armaz; }

// ---- memoria: sub-alocador simples (blocos de 64 MB, primeiro encaixe) ----
struct Aloc { VkDeviceMemory mem = VK_NULL_HANDLE; VkDeviceSize ofs = 0, tam = 0; int bloco = -1; uint8_t *ptr = nullptr; };
class Memorias {
public:
    void iniciar(VkDevice d, const VkPhysicalDeviceMemoryProperties &p) { m_d = d; m_p = p; }
    uint32_t tipo(uint32_t bits, VkMemoryPropertyFlags quer) const {
        for (uint32_t i = 0; i < m_p.memoryTypeCount; ++i) if ((bits & (1u << i)) && (m_p.memoryTypes[i].propertyFlags & quer) == quer) return i;
        return ~0u;
    }
    Aloc alocar(const VkMemoryRequirements &r, VkMemoryPropertyFlags quer) {
        std::lock_guard<std::mutex> lk(m_mx);
        Aloc a; uint32_t t = tipo(r.memoryTypeBits, quer);
        if (t == ~0u && (quer & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) t = tipo(r.memoryTypeBits, quer & ~VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (t == ~0u) return a;
        const bool mapear = (m_p.memoryTypes[t].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
        const VkDeviceSize kBloco = 64ull << 20;
        if (r.size > kBloco / 2) {
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, t};
            VKR(vkAllocateMemory(m_d, &ai, nullptr, &a.mem)); a.tam = r.size;
            if (mapear) vkMapMemory(m_d, a.mem, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void **>(&a.ptr));
            return a;
        }
        for (int volta = 0; volta < 2; ++volta) {
            for (size_t i = 0; i < m_b.size(); ++i) {
                Bloco &b = m_b[i];
                if (b.tipo != t) continue;
                for (size_t k = 0; k < b.livres.size(); ++k) {
                    const VkDeviceSize f0 = b.livres[k].first, fim = f0 + b.livres[k].second;
                    const VkDeviceSize ini = (f0 + r.alignment - 1) / r.alignment * r.alignment;
                    if (ini + r.size > fim) continue;
                    b.livres.erase(b.livres.begin() + long(k));
                    if (ini > f0) b.livres.push_back({f0, ini - f0});
                    if (fim > ini + r.size) b.livres.push_back({ini + r.size, fim - ini - r.size});
                    std::sort(b.livres.begin(), b.livres.end());
                    a.mem = b.mem; a.ofs = ini; a.tam = r.size; a.bloco = int(i); a.ptr = b.ptr ? b.ptr + ini : nullptr;
                    return a;
                }
            }
            Bloco nb; nb.tipo = t;
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, kBloco, t};
            if (vkAllocateMemory(m_d, &ai, nullptr, &nb.mem) != VK_SUCCESS) return a;
            if (mapear) vkMapMemory(m_d, nb.mem, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void **>(&nb.ptr));
            nb.livres.push_back({0, kBloco});
            m_b.push_back(nb);
        }
        return a;
    }
    void liberar(const Aloc &a) {
        if (!a.mem) return;
        std::lock_guard<std::mutex> lk(m_mx);
        if (a.bloco < 0) { vkFreeMemory(m_d, a.mem, nullptr); return; }
        auto &l = m_b[size_t(a.bloco)].livres;
        l.push_back({a.ofs, a.tam}); std::sort(l.begin(), l.end());
        for (size_t i = 0; i + 1 < l.size();) { if (l[i].first + l[i].second == l[i + 1].first) { l[i].second += l[i + 1].second; l.erase(l.begin() + long(i + 1)); } else ++i; }
    }
    void destruir() { for (auto &b : m_b) vkFreeMemory(m_d, b.mem, nullptr); m_b.clear(); }
private:
    struct Bloco { VkDeviceMemory mem = VK_NULL_HANDLE; uint32_t tipo = 0; uint8_t *ptr = nullptr; std::vector<std::pair<VkDeviceSize, VkDeviceSize>> livres; };
    VkDevice m_d = VK_NULL_HANDLE; VkPhysicalDeviceMemoryProperties m_p{}; std::vector<Bloco> m_b; std::mutex m_mx;
};

struct BufVk { VkBuffer buf = VK_NULL_HANDLE; Aloc al; BufferDesc d; };
struct ImgVk { VkImage img = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; Aloc al; ImagemDesc d; Est est = Est::Indef; bool prof = false; };
struct PipeVk { VkPipeline p = VK_NULL_HANDLE; VkPipelineBindPoint ponto = VK_PIPELINE_BIND_POINT_GRAPHICS; };

class DispositivoVk;

// ---- lista de comandos (uma por thread e por quadro) ----
class ListaVk final : public Lista {
public:
    ListaVk(DispositivoVk &d, bool compute) : m_d(d), m_compute(compute) {}
    void abrirPasse(const PasseDesc &p) override;
    void fecharPasse() override;
    void pipeline(PipelineId p) override;
    void ligar(const Ligacao &l) override;
    void recorte(const Retangulo &r) override { VkRect2D s{{r.x, r.y}, {r.w, r.h}}; vkCmdSetScissor(cb, 0, 1, &s); }
    void desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) override { vkCmdDraw(cb, v, i, p, pi); }
    void desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) override { vkCmdDrawIndexed(cb, n, i, p, bv, pi); }
    void desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) override;
    void despachar(uint32_t x, uint32_t y, uint32_t z) override { vkCmdDispatch(cb, x, y, z); }
    void copiarImagem(ImagemId de, ImagemId para, const Retangulo &src, int32_t dx, int32_t dy) override;
    void copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) override;
    void enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t escala) override;
    void enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) override; // V80ws
    void enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) override; // V80zi
    void marcaTempo(Trecho t) override; // V80rs

    void comecar(VkCommandPool pool);
    void transicao(ImgVk &im, Est novo);
    VkCommandBuffer cb = VK_NULL_HANDLE;
    bool aberta = false, temTrabalho = false;
private:
    DispositivoVk &m_d; bool m_compute; bool m_passe = false; VkPipelineLayout m_layout = VK_NULL_HANDLE; VkPipelineBindPoint m_ponto = VK_PIPELINE_BIND_POINT_GRAPHICS;
    // V81s: o que ja esta ligado neste passe (todos os modelos usam a mesma arena); zerado a cada passe
    struct Ligado { VkPipeline p = VK_NULL_HANDLE; VkBuffer v[2] = {}, i = VK_NULL_HANDLE; VkDeviceSize vo[2] = {}, io = 0; bool i32 = false; } m_lig;
};

class DispositivoVk final : public Dispositivo {
public:
    ~DispositivoVk() override;
    bool iniciar(std::string &motivo, bool comJanela);
    Api api() const override { return Api::Vulkan; }
    const char *placa() const override { return m_props.deviceName; }
    const Capacidades &capacidades() const override { return m_cap; }
    BufferId criarBuffer(const BufferDesc &d) override;
    ImagemId criarImagem(const ImagemDesc &d) override;
    void destruir(BufferId b) override;
    void destruirImagem(ImagemId i) override;
    void *mapear(BufferId b) override { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); return it == m_bufs.end() ? nullptr : it->second.al.ptr; }
    TexturaIndice indiceTextura(ImagemId i, const Amostragem &a) override;
    PipelineId criarPipeline(const PipelineGraficoDesc &d) override;
    PipelineId criarPipeline(const PipelineComputeDesc &d) override;
    void comecarQuadro(const QuadroDesc &q) override;
    Lista &lista() override;
    Lista &listaCompute() override;
    Lista &listaOrdenada() override { return listaDe(std::thread::id()); }
    Transiente transiente(uint64_t bytes, uint32_t alinh) override {
        const Fatia f = envio(bytes, std::max<uint32_t>(alinh, 16u));
        return {f.id, f.ofs, f.ptr}; // V81s
    }
    void prepararShaders(const std::vector<ShaderDesc> &ss) override { // em paralelo (o shaderc aceita uma instancia por thread)
        std::atomic<size_t> prox{0}; const unsigned n = std::max(1u, std::thread::hardware_concurrency() - 1u);
        std::vector<std::thread> ts;
        for (unsigned t = 0; t < n; ++t) ts.emplace_back([&] { std::string e; for (size_t i; (i = prox++) < ss.size();) modulo(ss[i], e); });
        for (auto &t : ts) t.join();
    }
    void esperarOcioso() override { entregarPendente(); std::lock_guard<std::recursive_mutex> lk(m_filaMx); if (m_aberto) enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE); vkDeviceWaitIdle(m_dev); } // envia o gravado antes
    Lista &listaDe(std::thread::id tid);
    // PX21 V80zq: o driver monta alguns programas internos (limpar, copiar, ampliar) so no 1o uso, no meio do quadro: 35 ms na 1a CG e 67 ms ao
    // entrar o FSR 3.1, na 1a abertura do jogo ou depois de atualizar o driver. Aqui os mesmos comandos sao gravados antes, em outra thread, numa
    // lista que nunca vai para a placa.
    template <class F> void gravarSemEnviar(F f) {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; pci.queueFamilyIndex = m_famG;
        VkCommandPool pool = VK_NULL_HANDLE; if (vkCreateCommandPool(m_dev, &pci, nullptr, &pool) != VK_SUCCESS) return;
        { ListaVk l(*this, false); l.comecar(pool); f(l); l.fecharPasse(); vkEndCommandBuffer(l.cb); }
        vkDestroyCommandPool(m_dev, pool, nullptr);
    }
    void soltarNunca(ImagemId i) { std::lock_guard<std::mutex> lk(m_mx); if (auto it = m_imgs.find(i); it != m_imgs.end()) { destruirJa(it->second); esquecerV81s(); m_imgs.erase(it); } } // (a placa nunca viu esta imagem)
    ImagemId imagemDe(uint32_t w, uint32_t h, Formato f, uint32_t uso) { ImagemDesc d; d.largura = w; d.altura = h; d.formato = f; d.uso = uso; d.nome = "preparo"; return criarImagem(d); }
    std::thread m_preparoTh; void prepararDriver();
#ifdef PX21_TEM_FSR31 // PX21 V80zj
    std::unique_ptr<px21fsr31::Ampliador> m_fsr31; uint32_t m_temporalFalhou = 0; Escala m_tipo = Escala::FSR31, m_tipoFeito = Escala::FSR31, m_tipoNovo = Escala::FSR31; // V80zk: um so lugar para FSR 3.1, FSR 4, DLSS e XeSS (bit por tipo que falhou)
    std::atomic<uint32_t> m_extras{0}; std::thread m_extrasTh;
    bool escolherTemporal(Escala e) override { bool ok = (m_extras.load(std::memory_order_acquire) >> int(e)) & 1u; if (e == Escala::FSR31) for (uint8_t i = 0; i < m_cap.nEscalas; ++i) ok |= m_cap.escalas[i] == e; if (ok) m_tipo = e; return ok; }
    // V80zl: geracao de quadros
    std::unique_ptr<px21fg::Gerador> m_fg, m_fgNovo; std::atomic<int> m_fgEst{0}; std::thread m_fgTh; uint32_t m_fgQual = 0, m_fgQualNovo = 0, m_fgFalhou = 0; std::atomic<bool> m_temFsr4g{false}; std::atomic<uint32_t> m_dlssgMax{0}; // V80zm: 0 = sem DLSS-G; senao intermediarios por quadro
    static uint32_t tipoFg(uint32_t v) { return v < 3u ? v : v < 6u ? 3u : 6u; } // V80zm: valor do menu -> qual gerador (1 FSR 3, 2 FSR 4, 3 DLSS, 6 XeSS)
    static uint32_t bitsFg(uint32_t tipo) { return tipo < 3u ? 1u << tipo : 7u << tipo; }
    ImagemId m_fgSem = 0, m_fgSai[3] = {0, 0, 0}, m_fgFinal = 0; uint32_t m_fgW = 0, m_fgH = 0; bool m_fgPedido = false; AmpliacaoTemporal m_fgA; float m_fgAntes[16]{}; uint64_t m_fgNum = 0; uint32_t m_fgPedQual = 0;
    std::chrono::steady_clock::time_point m_fgUlt{}; double m_fgInt = 0.0; uint64_t m_fgFeitos = 0, m_fgSemVaga = 0, m_fgSemEspaco = 0;
    uint32_t geradores() const override { uint32_t b = 0; for (uint8_t i = 0; i < m_cap.nEscalas; ++i) if (m_cap.escalas[i] == Escala::FSR31) b |= 2u; if (m_temFsr4g.load(std::memory_order_acquire)) b |= 4u; if (const uint32_t q = m_dlssgMax.load(std::memory_order_acquire)) b |= ((1u << std::min(q, 3u)) - 1u) << 3; return b & ~m_fgFalhou; }
    void pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) override;
    uint32_t gravarIntermediario(ImagemId final_, uint32_t total); // na lista ordenada; quantas m_fgSai ficaram prontas (0 = nenhuma)
    uint32_t escalasExtras() const override { return m_extras.load(std::memory_order_acquire); }
    bool ampliarTemporal(const AmpliacaoTemporal &a) override;
    std::unique_ptr<px21fsr31::Ampliador> m_fsr31Novo; std::thread m_fsr31Th; std::atomic<int> m_fsr31Est{0}; // 0 parado, 1 preparando, 2 pronto, 3 falhou
    int temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override;
    void tremorTemporal(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) override { px21fsr31::tremor(quadro, w, sw, x, y); }
#else // V80zl: sem a biblioteca da AMD nao ha geracao
    bool m_fgPedido = false; ImagemId m_fgSai[3] = {0, 0, 0}; uint64_t m_fgFeitos = 0, m_fgSemVaga = 0, m_fgSemEspaco = 0; double m_fgInt = 0.0; std::chrono::steady_clock::time_point m_fgUlt{}; uint32_t gravarIntermediario(ImagemId, uint32_t) { return 0; }
#endif
    void lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) override;
    void apresentar(ImagemId origem, const Retangulo &area, Escala escala) override;
    void enviarSemMostrar() override; // V80xh

    // usados pela lista
    // PX21 V81s: ATALHO SEM TRAVA. Cada grupo de modelos procurava ~10 vezes buffer, imagem e pipeline, sempre com a mesma trava; soltar a trava logo depois de
    // escrever na memoria da placa espera essa escrita terminar (medido na 33_03: 15% da thread de desenho). Cada thread guarda os ultimos achados: os numeros nunca se
    // repetem e o registro nao muda de lugar enquanto existe; quando algum e apagado, a geracao muda (dentro da trava) e os atalhos sao esquecidos.
    static std::atomic<uint64_t> &geracaoV81s() { static std::atomic<uint64_t> g{1}; return g; }
    static void esquecerV81s() { geracaoV81s().fetch_add(1u, std::memory_order_acq_rel); }
    template <class M> auto achar(M &m, uint32_t id) -> decltype(&m.begin()->second) {
        using V = decltype(&m.begin()->second); constexpr size_t kN = 128;
        struct Atalho { uint64_t ger = 0; const void *mapa = nullptr; uint32_t id[kN] = {}; V v[kN] = {}; };
        thread_local Atalho A; const uint64_t g = geracaoV81s().load(std::memory_order_acquire);
        if (A.ger != g || A.mapa != &m) { std::fill(std::begin(A.id), std::end(A.id), 0u); A.ger = g; A.mapa = &m; }
        const size_t k = id % kN; if (id && A.id[k] == id) return A.v[k];
        std::lock_guard<std::mutex> lk(m_mx); const auto it = m.find(id); if (it == m.end()) return nullptr;
        A.id[k] = id; A.v[k] = &it->second; return A.v[k];
    }
    ImgVk *img(ImagemId i) { return achar(m_imgs, i); }
    BufVk *buf(BufferId b) { return achar(m_bufs, b); }
    PipeVk *pipe(PipelineId p) { return achar(m_pipes, p); }
    struct Fatia { VkBuffer buf; VkDeviceSize ofs; uint8_t *ptr; BufferId id = 0; }; // V81s: id do anel (antes: outra trava so para achar)
    Fatia envio(VkDeviceSize n, VkDeviceSize alinh);
    VkPipelineLayout layout() const { return m_layout; }
    VkDescriptorSet tabela() const { return m_tabela; }
    PFN_vkCmdPushDescriptorSetKHR push = nullptr;
    std::mutex m_estMx; // estado das imagens entre listas (gravacao em varias threads)

private:
    friend class ListaVk;
    struct Anel { VkBuffer buf = VK_NULL_HANDLE; Aloc al; VkDeviceSize tam = 0, usado = 0; BufferId id = 0; /* V81s */ };
    struct Quadro {
        VkFence cerca = VK_NULL_HANDLE; VkSemaphore adquiridaMais[3]{}, adquirida = VK_NULL_HANDLE, /* V80zl: a 2a imagem da tela */ computePronto = VK_NULL_HANDLE;
        std::vector<std::pair<std::thread::id, std::pair<VkCommandPool, std::unique_ptr<ListaVk>>>> listas;
        VkCommandPool poolCompute = VK_NULL_HANDLE; std::unique_ptr<ListaVk> compute;
        std::vector<Anel> aneis; size_t anelAtual = 0;
        std::vector<BufVk> lixoBuf; std::vector<ImgVk> lixoImg;
        std::vector<TexturaIndice> lixoIndices; // V80qh: indices da tabela so voltam quando a placa terminar este quadro
        // V80rs: consultas de tempo do quadro (PX21_TEMPO_GPU=1): marca i = comeco do trecho trechos[i]
        VkQueryPool consultas = VK_NULL_HANDLE; uint32_t nMarcas = 0; bool consultasZeradas = false;
    };
    // V80rs: tempo na placa por trecho (soma dos quadros desde o ultimo relatorio)
    bool m_tempoGpu = false; // V81b
    double m_nsPorTique = 1.0; uint64_t m_mascaraTique = ~0ull;
    void lerTempos(Quadro &q);
    void destruirJa(BufVk &b) { if (b.buf) vkDestroyBuffer(m_dev, b.buf, nullptr); m_mem.liberar(b.al); b = BufVk{}; }
    void destruirJa(ImgVk &i) { if (i.view) vkDestroyImageView(m_dev, i.view, nullptr); if (i.img) vkDestroyImage(m_dev, i.img, nullptr); m_mem.liberar(i.al); i = ImgVk{}; }
    void enviarQuadro(VkSemaphore esperarAquisicao, VkSemaphore sinalizarPronta, uint32_t nMais = 0, const VkSemaphore *esperarMais = nullptr, const VkSemaphore *prontasMais = nullptr); // V80zm: ate 4 imagens da tela por quadro
    bool criarSwapchain();
    bool m_vsyncAtual = true; // V80rk: modo da swapchain atual (FIFO = ligado)
    void destruirSwapchain();
    VkShaderModule modulo(const ShaderDesc &s, std::string &erro);
    void salvarCache();

    VkInstance m_inst = VK_NULL_HANDLE; VkPhysicalDevice m_pd = VK_NULL_HANDLE; VkDevice m_dev = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties m_props{}; Capacidades m_cap;
    uint32_t m_famG = 0, m_famC = ~0u; VkQueue m_filaG = VK_NULL_HANDLE, m_filaC = VK_NULL_HANDLE;
    Memorias m_mem;
    std::mutex m_mx;
    std::unordered_map<BufferId, BufVk> m_bufs; std::unordered_map<ImagemId, ImgVk> m_imgs; std::unordered_map<PipelineId, PipeVk> m_pipes;
    std::atomic<uint32_t> m_proxBuf{1}, m_proxImg{1}, m_proxPipe{1};
    VkDescriptorSetLayout m_dslTabela = VK_NULL_HANDLE, m_dslPush = VK_NULL_HANDLE; VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_poolTabela = VK_NULL_HANDLE; VkDescriptorSet m_tabela = VK_NULL_HANDLE;
    std::map<std::pair<ImagemId, uint8_t>, TexturaIndice> m_indices; std::vector<TexturaIndice> m_indicesLivres; uint32_t m_proxIndice = 1; // 0 = vazia
    VkSampler m_amostr[32] = {}; uint8_t m_anis = 0; // V80xk4
    VkPipelineCache m_cache = VK_NULL_HANDLE; std::string m_cacheArq;
    std::unordered_map<size_t, VkShaderModule> m_mods;
    Quadro m_q[kQuadros]; uint32_t m_qi = 0;
     // V80qz: apresentacoes de sobra descartadas (PX21_APRES_SEM_ESPERA=1)
    // PX21 V80xi: OLHO DA TELA (VK_KHR_present_wait, opcional): uma thread espera cada imagem aparecer e anota a hora. Conta o que o
    // medidor do jogo nao ve: imagem repetida na tela (> 1,5 periodo) ou trocada cedo demais. PX21_DIAG_TELA=1 imprime.
    // V80zl: o quadro verdadeiro espera meio intervalo depois do gerado. Quem o entrega e outra thread: tudo que toca as filas da placa passa por m_filaMx.
    std::recursive_mutex m_filaMx; std::thread m_ritmoTh; std::condition_variable_any m_ritmoCv; bool m_ritmoFim = false; struct Pendente { uint32_t idx; std::chrono::steady_clock::time_point quando; bool verdadeiro; }; std::deque<Pendente> m_pend; // V80zm: ate 3 na espera
    std::atomic<bool> m_scRefazer{false}; uint32_t m_scMais = 0, m_fgTela = 0; /* V80zm: imagens da tela a mais por quadro */  // V80zl: onde o quadro do meio para (diagnostico, PX21_FG_DIAG=1)
    void entregarPendente() { std::lock_guard<std::recursive_mutex> lk(m_filaMx); while (!m_pend.empty()) { const Pendente p = m_pend.front(); m_pend.pop_front(); entregar(p.idx, p.verdadeiro); } }
    // PX21 V80zm: REFLEX (VK_NV_low_latency2). Liga sozinho com a geracao do DLSS e desliga com ela. O driver diz quando o jogo deve comecar o quadro
    // (reflexInicio, chamado pela thread do jogo logo apos a troca de tela); as marcas dizem a ele onde cada parte comeca e termina.
    bool m_rxTem = false, m_rxLigado = false; uint64_t m_rxQuadro = 0, m_rxValor = 0; VkSemaphore m_rxSem = VK_NULL_HANDLE; std::mutex m_rxMx;
    PFN_vkSetLatencySleepModeNV m_rxModo = nullptr; PFN_vkLatencySleepNV m_rxDormir = nullptr; PFN_vkSetLatencyMarkerNV m_rxMarca = nullptr;
    bool reflexQuer() const { return m_rxTem && m_fgTela && tipoFg(uint32_t(px21menu::geracaoQuadros())) == 3u; }
    void idDoQuadro(uint64_t id) override { m_rxQuadro = id; }
    void marcar(VkLatencyMarkerNV m, uint64_t id) { if (!m_rxLigado || !m_sc || !id) return; VkSetLatencyMarkerInfoNV i{VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV}; i.presentID = id; i.marker = m; m_rxMarca(m_dev, m_sc, &i); }
    static void reflexInicio(void *eu, uint64_t terminou) { auto &d = *static_cast<DispositivoVk *>(eu); std::lock_guard<std::mutex> lk(d.m_rxMx); if (!d.m_rxLigado || !d.m_sc) return;
        d.marcar(VK_LATENCY_MARKER_SIMULATION_END_NV, terminou);
        VkLatencySleepInfoNV s{VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV}; s.signalSemaphore = d.m_rxSem; s.value = ++d.m_rxValor;
        if (d.m_rxDormir(d.m_dev, d.m_sc, &s) == VK_SUCCESS) { VkSemaphoreWaitInfo w{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO}; w.semaphoreCount = 1; w.pSemaphores = &d.m_rxSem; w.pValues = &s.value; d.m_rxEsperar(d.m_dev, &w, 50000000ull); } // no maximo 50 ms
        d.marcar(VK_LATENCY_MARKER_SIMULATION_START_NV, terminou + 1u); d.marcar(VK_LATENCY_MARKER_INPUT_SAMPLE_NV, terminou + 1u); }
    PFN_vkWaitSemaphores m_rxEsperar = nullptr; uint64_t m_rxMostrado = 0;
    void entregar(uint32_t idx, bool verdadeiro) { VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; p.waitSemaphoreCount = 1; p.pWaitSemaphores = &m_scProntas[idx]; p.swapchainCount = 1; p.pSwapchains = &m_sc; p.pImageIndices = &idx;
        VkPresentIdKHR pid{VK_STRUCTURE_TYPE_PRESENT_ID_KHR}; const uint64_t id = verdadeiro && m_rxLigado ? m_rxQuadro : 0u; if (id > m_rxMostrado) { m_rxMostrado = id; pid.swapchainCount = 1; pid.pPresentIds = &id; p.pNext = &pid; marcar(VK_LATENCY_MARKER_PRESENT_START_NV, id); }
        const VkResult r = vkQueuePresentKHR(m_filaG, &p); if (p.pNext) marcar(VK_LATENCY_MARKER_PRESENT_END_NV, id); if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) m_scRefazer = true; } // (com m_filaMx)
    void ritmar() { std::unique_lock<std::recursive_mutex> lk(m_filaMx);
        while (!m_ritmoFim) { if (m_pend.empty()) { m_ritmoCv.wait(lk); continue; } const Pendente q = m_pend.front();
            if (std::chrono::steady_clock::now() < q.quando) { m_ritmoCv.wait_until(lk, q.quando); continue; } m_pend.pop_front(); entregar(q.idx, q.verdadeiro); } }
    PFN_vkWaitForPresentKHR m_esperarApres = nullptr; uint64_t m_apresId = 0;
    struct Entrega { uint64_t id; std::chrono::steady_clock::time_point t; };
    std::mutex m_olhoMx, m_olhoScMx; std::condition_variable m_olhoCv; std::deque<Entrega> m_olhoFila; std::thread m_olho; bool m_olhoFim = false; std::atomic<bool> m_olhoTroca{false};
    void olhar();
    std::mutex m_vistoMx; std::condition_variable m_vistoCv; uint64_t m_vistoId = 0;  double m_filaEsperaMs = 0; // V80yl
    // apresentacao
    VkSurfaceKHR m_sup = VK_NULL_HANDLE; VkSwapchainKHR m_sc = VK_NULL_HANDLE; VkFormat m_scFmt = VK_FORMAT_UNDEFINED; VkExtent2D m_scTam{};
    std::vector<VkImage> m_scImgs; std::vector<VkImageView> m_scViews; std::vector<VkSemaphore> m_scProntas;
    VkPipeline m_pipeApres = VK_NULL_HANDLE; PipelineId m_pipeApresId = 0; // V80qb: o pipeline mora em m_pipes (dono unico)
    ImagemId m_vazia = 0;
    std::unordered_map<VkBuffer, BufferId> m_anelIds; // aneis do quadro tambem tem id (para a Ligacao)
    bool m_aberto = false; // quadro atual aberto (cerca esperada, aneis e listas zerados)
    void garantirQuadro() { if (!m_aberto) comecarQuadro(QuadroDesc{}); }
};

// =====================================================================================================================
// lista
void ListaVk::comecar(VkCommandPool pool) {
    if (!cb) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ai.commandPool = pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
        VKR(vkAllocateCommandBuffers(m_d.m_dev, &ai, &cb));
    }
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VKR(vkBeginCommandBuffer(cb, &bi));
    aberta = true; temTrabalho = false; m_passe = false; m_lig = {}; m_layout = VK_NULL_HANDLE;
    if (m_d.m_tempoGpu && !m_compute) { // V80rs: zera as consultas do quadro uma vez (fora de passe, no comeco da primeira lista)
        auto &q = m_d.m_q[m_d.m_qi];
        if (!q.consultasZeradas) { vkCmdResetQueryPool(cb, q.consultas, 0, kMarcas); q.consultasZeradas = true; q.nMarcas = 0; }
    }
    // a tabela unica fica ligada a lista inteira (set 0); a lista da fila compute so tem o ponto de compute
    if (!m_compute) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, m_d.m_layout, 0, 1, &m_d.m_tabela, 0, nullptr);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, m_d.m_layout, 0, 1, &m_d.m_tabela, 0, nullptr);
}
void ListaVk::transicao(ImgVk &im, Est novo) {
    std::lock_guard<std::mutex> lk(m_d.m_estMx);
    if (im.est == novo && !escreve(novo)) return;          // leitura apos leitura: nada
    // V80qd: alvo reaberto num passe NOVO: a ordem do raster so vale dentro do mesmo passe; entre passes precisa de dependencia
    // (escrita do passe anterior -> carregar/escrever do seguinte). Sem ela a AMD comecava o passe seguinte antes e sobravam blocos
    // velhos (o clarao dos golpes aparecia "em pedacos"). Barreira de memoria de alvo para alvo (barata, sem trocar layout).
    const EstVk a = estVk(im.est, im.prof), b = estVk(novo, im.prof);
    VkImageMemoryBarrier br{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    br.srcAccessMask = escreve(im.est) ? a.acesso : 0; br.dstAccessMask = b.acesso;
    br.oldLayout = a.layout; br.newLayout = b.layout; br.srcQueueFamilyIndex = br.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    br.image = im.img; br.subresourceRange = {VkImageAspectFlags(im.prof ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    VkPipelineStageFlags src = a.etapa, dst = b.etapa;
    if (m_compute) { src &= ~VkPipelineStageFlags(VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT); if (!src) src = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
                     dst &= VkPipelineStageFlags(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT); if (!dst) dst = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT; }
    vkCmdPipelineBarrier(cb, src, dst, 0, 0, nullptr, 0, nullptr, 1, &br);
    im.est = novo;
}
void ListaVk::abrirPasse(const PasseDesc &p) {
    if (m_passe) fecharPasse();
    for (ImagemId i : p.le) if (ImgVk *im = m_d.img(i)) transicao(*im, Est::Leitura);
    VkRenderingAttachmentInfo ac[4]{}, ad{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    auto load = [](Carregar c) { return c == Carregar::Limpar ? VK_ATTACHMENT_LOAD_OP_CLEAR : c == Carregar::Descartar ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD; };
    for (uint8_t k = 0; k < p.nCor; ++k) {
        ImgVk *im = m_d.img(p.cor[k].imagem); if (!im) continue;
        transicao(*im, Est::AlvoCor);
        ac[k] = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; ac[k].imageView = im->view; ac[k].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ac[k].loadOp = load(p.cor[k].carregar); ac[k].storeOp = p.cor[k].guardar == Guardar::Guardar ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        std::memcpy(ac[k].clearValue.color.float32, p.cor[k].limpar, 16);
    }
    ImgVk *pr = p.profundidade.imagem ? m_d.img(p.profundidade.imagem) : nullptr;
    if (pr) {
        transicao(*pr, Est::AlvoProf);
        ad.imageView = pr->view; ad.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL; ad.loadOp = load(p.profundidade.carregar);
        ad.storeOp = p.profundidade.guardar == Guardar::Guardar ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        ad.clearValue.depthStencil = {p.profundidade.limpar[0], 0};
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea = {{0, 0}, {p.largura, p.altura}}; ri.layerCount = 1;
    ri.colorAttachmentCount = p.nCor; ri.pColorAttachments = ac; ri.pDepthAttachment = pr ? &ad : nullptr;
    vkCmdBeginRendering(cb, &ri);
    VkViewport v{0.0f, 0.0f, float(p.largura), float(p.altura), 0.0f, 1.0f}; vkCmdSetViewport(cb, 0, 1, &v);
    VkRect2D s{{0, 0}, {p.largura, p.altura}}; vkCmdSetScissor(cb, 0, 1, &s);
    m_passe = true; temTrabalho = true; m_lig = {}; // V81s
}
void ListaVk::fecharPasse() { if (m_passe) { vkCmdEndRendering(cb); m_passe = false; } }
void ListaVk::pipeline(PipelineId id) {
    PipeVk *p = m_d.pipe(id); if (!p || !p->p) return;
    if (!m_passe || m_lig.p != p->p) vkCmdBindPipeline(cb, p->ponto, p->p); // V81s
    m_lig.p = p->p; m_ponto = p->ponto; m_layout = m_d.m_layout; temTrabalho = true;
}
void ListaVk::ligar(const Ligacao &l) {
    for (int k = 0; k < 2; ++k) if (l.vertices[k]) if (BufVk *b = m_d.buf(l.vertices[k])) { VkDeviceSize o = l.deslocVertices[k]; if (m_passe && m_lig.v[k] == b->buf && m_lig.vo[k] == o) continue; vkCmdBindVertexBuffers(cb, uint32_t(k), 1, &b->buf, &o); m_lig.v[k] = b->buf; m_lig.vo[k] = o; } // V81s
    if (l.indices) if (BufVk *b = m_d.buf(l.indices); b && !(m_passe && m_lig.i == b->buf && m_lig.io == l.deslocIndices && m_lig.i32 == l.indices32)) { m_lig.i = b->buf; m_lig.io = l.deslocIndices; m_lig.i32 = l.indices32; vkCmdBindIndexBuffer(cb, b->buf, l.deslocIndices, l.indices32 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16); }
    VkDescriptorBufferInfo bc{}, bs[2]{}; VkWriteDescriptorSet w[3]{}; uint32_t n = 0;
    if (l.constantes) if (BufVk *b = m_d.buf(l.constantes)) {
        bc = {b->buf, l.deslocConstantes, l.bytesConstantes ? l.bytesConstantes : VK_WHOLE_SIZE};
        w[n] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w[n].dstBinding = 0; w[n].descriptorCount = 1; w[n].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w[n].pBufferInfo = &bc; ++n; }
    for (int k = 0; k < 2; ++k) if (l.armazenamento[k]) if (BufVk *b = m_d.buf(l.armazenamento[k])) {
        bs[k] = {b->buf, l.deslocArmazenamento[k], l.bytesArmazenamento[k] ? l.bytesArmazenamento[k] : VK_WHOLE_SIZE};
        w[n] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w[n].dstBinding = uint32_t(1 + k); w[n].descriptorCount = 1; w[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[n].pBufferInfo = &bs[k]; ++n; }
    if (n) m_d.push(cb, m_ponto, m_d.m_layout, 1, n, w);
    if (l.ligaTexturas) vkCmdPushConstants(cb, m_d.m_layout, VK_SHADER_STAGE_ALL, 0, 16, l.texturas); // indices na tabela unica
    if (l.nEmpurradas) vkCmdPushConstants(cb, m_d.m_layout, VK_SHADER_STAGE_ALL, 16, (uint32_t(l.nEmpurradas) + 3u) & ~3u, l.empurradas);
}
void ListaVk::desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) {
    BufVk *b = m_d.buf(args); if (!b) return;
    if (indexado) vkCmdDrawIndexedIndirect(cb, b->buf, desloc, quantos, sizeof(VkDrawIndexedIndirectCommand));
    else vkCmdDrawIndirect(cb, b->buf, desloc, quantos, sizeof(VkDrawIndirectCommand));
}
void ListaVk::copiarImagem(ImagemId de, ImagemId para, const Retangulo &r, int32_t dx, int32_t dy) {
    ImgVk *a = m_d.img(de), *b = m_d.img(para); if (!a || !b || a == b) return;
    fecharPasse(); transicao(*a, Est::CopiaDe); transicao(*b, Est::CopiaPara);
    VkImageCopy c{}; const VkImageAspectFlags as = a->prof ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    c.srcSubresource = c.dstSubresource = {as, 0, 0, 1}; c.srcOffset = {r.x, r.y, 0}; c.dstOffset = {dx, dy, 0}; c.extent = {r.w, r.h, 1};
    vkCmdCopyImage(cb, a->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); temTrabalho = true;
}
void ListaVk::copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) {
    BufVk *a = m_d.buf(de), *b = m_d.buf(para); if (!a || !b) return;
    fecharPasse();
    VkBufferCopy c{dd, dp, bytes}; vkCmdCopyBuffer(cb, a->buf, b->buf, 1, &c);
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER}; mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &mb, 0, nullptr, 0, nullptr);
    temTrabalho = true;
}
void ListaVk::enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) { // V80ws
    ImgVk *b = m_d.img(para); if (!b || b->d.formato != Formato::BC7) return;
    uint32_t w = std::max(1u, b->d.largura), h = std::max(1u, b->d.altura); uint64_t pos = 0; VkBufferImageCopy c[16]{}; uint32_t n = 0;
    for (; n < b->d.niveis && n < 16u; ++n) {
        const uint64_t t = uint64_t((w + 3u) / 4u) * ((h + 3u) / 4u) * 16u; if (pos + t > bytes) return;
        c[n].bufferOffset = pos; c[n].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, n, 0, 1}; c[n].imageExtent = {w, h, 1}; pos += t; w = std::max(1u, w / 2u); h = std::max(1u, h / 2u);
    }
    fecharPasse(); auto f = m_d.envio(pos, 16); std::memcpy(f.ptr, dados, size_t(pos)); for (uint32_t i = 0; i < n; ++i) c[i].bufferOffset += f.ofs;
    transicao(*b, Est::CopiaPara); vkCmdCopyBufferToImage(cb, f.buf, b->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, n, c); temTrabalho = true;
}
void ListaVk::enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) { // V80zi
    ImgVk *b = m_d.img(para); if (!b || b->d.formato != Formato::BC7 || nivel >= b->d.niveis) return;
    const uint32_t w = std::max(1u, b->d.largura >> nivel), h = std::max(1u, b->d.altura >> nivel), y = linha * 4u; if (y >= h) return;
    const uint32_t alt = std::min(linhas * 4u, h - y), nl = (alt + 3u) / 4u, passo = (w + 3u) / 4u * 16u;
    fecharPasse(); auto f = m_d.envio(uint64_t(passo) * nl, 16); std::memcpy(f.ptr, dados, size_t(passo) * nl);
    VkBufferImageCopy c{}; c.bufferOffset = f.ofs; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, nivel, 0, 1}; c.imageOffset = {0, int32_t(y), 0}; c.imageExtent = {w, alt, 1};
    transicao(*b, Est::CopiaPara); vkCmdCopyBufferToImage(cb, f.buf, b->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); temTrabalho = true;
}
void ListaVk::enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t escala) {
    ImgVk *b = m_d.img(para); if (!b || !r.w || !r.h) return;
    (void)escala; // ampliacao no envio: no caminho do GS (passo b), por desenho de um retangulo (sem imagem de estagio)
    fecharPasse();
    const VkDeviceSize n = VkDeviceSize(r.w) * r.h * bytesTexel(b->d.formato);
    auto f = m_d.envio(n, 16); std::memcpy(f.ptr, rgba, size_t(n));
    transicao(*b, Est::CopiaPara);
    VkBufferImageCopy c{}; c.bufferOffset = f.ofs; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageOffset = {r.x, r.y, 0}; c.imageExtent = {r.w, r.h, 1};
    vkCmdCopyBufferToImage(cb, f.buf, b->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); temTrabalho = true;
}

// =====================================================================================================================
// dispositivo
bool DispositivoVk::iniciar(std::string &motivo, bool comJanela) {
    if (!vkAbrirBiblioteca()) { motivo = "biblioteca do Vulkan ausente"; return false; } // PX21 V80ui
    std::vector<const char *> extI;
    if (comJanela && !px21janela::extensoesVulkan(extI)) comJanela = false;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.pApplicationName = px21jogo::kNome; app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ci.pApplicationInfo = &app;
    const uint32_t extIProprias = uint32_t(extI.size()); (void)extIProprias;
#ifdef PX21_TEM_AMPL_WIN
    px21ampl::pedirInstancia(extI); // V80zk
#endif
    ci.enabledExtensionCount = uint32_t(extI.size()); ci.ppEnabledExtensionNames = extI.data();
    
    VkResult rI = vkCreateInstance(&ci, nullptr, &m_inst);
    if (rI != VK_SUCCESS && ci.enabledExtensionCount > extIProprias) { ci.enabledExtensionCount = extIProprias; rI = vkCreateInstance(&ci, nullptr, &m_inst); } // V80zk: sem os pedidos dos ampliadores
    if (rI != VK_SUCCESS) { m_inst = VK_NULL_HANDLE; motivo = "vkCreateInstance"; return false; }
    if (const char *f = vkCarregarFuncoes(m_inst)) { motivo = std::string("funcao ausente: ") + f; if (!vkDestroyInstance) m_inst = VK_NULL_HANDLE; return false; } // PX21 V80ui
    if (comJanela) { uint64_t s = 0; if (px21janela::criarSuperficieVulkan(m_inst, s)) std::memcpy(&m_sup, &s, sizeof m_sup); }
    uint32_t n = 0; vkEnumeratePhysicalDevices(m_inst, &n, nullptr);
    std::vector<VkPhysicalDevice> ps(n); vkEnumeratePhysicalDevices(m_inst, &n, ps.data());
    int nota = -1;
    for (VkPhysicalDevice p : ps) {
        VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(p, &pr);
        if (pr.apiVersion < VK_API_VERSION_1_3) continue;
        uint32_t ne = 0; vkEnumerateDeviceExtensionProperties(p, nullptr, &ne, nullptr);
        std::vector<VkExtensionProperties> ex(ne); vkEnumerateDeviceExtensionProperties(p, nullptr, &ne, ex.data());
        bool pu = false, sw = !m_sup; for (auto &e : ex) { if (!std::strcmp(e.extensionName, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) pu = true; if (!std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) sw = true; }
        if (!pu || !sw) continue;
        uint32_t nf = 0; vkGetPhysicalDeviceQueueFamilyProperties(p, &nf, nullptr);
        std::vector<VkQueueFamilyProperties> fs(nf); vkGetPhysicalDeviceQueueFamilyProperties(p, &nf, fs.data());
        int g = -1;
        for (uint32_t i = 0; i < nf; ++i) { VkBool32 ap = VK_TRUE; if (m_sup) vkGetPhysicalDeviceSurfaceSupportKHR(p, i, m_sup, &ap);
            if ((fs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (fs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && ap) { g = int(i); break; } }
        if (g < 0) continue;
        const int s = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1;
        if (s > nota) {
            nota = s; m_pd = p; m_props = pr; m_famG = uint32_t(g); m_famC = ~0u;
            for (uint32_t i = 0; i < nf; ++i) if ((fs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && !(fs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { m_famC = i; break; }
        }
    }
    if (!m_pd) { motivo = "nenhuma placa com Vulkan 1.3 + push_descriptor"; return false; }
    VkPhysicalDeviceFeatures tem{}; vkGetPhysicalDeviceFeatures(m_pd, &tem);
    VkPhysicalDeviceVulkan13Features t13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; // V80zi
    VkPhysicalDeviceVulkan12Features t12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}; t12.pNext = &t13;
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; f2.pNext = &t12; vkGetPhysicalDeviceFeatures2(m_pd, &f2);
    if (!t12.descriptorIndexing || !t12.shaderSampledImageArrayNonUniformIndexing || !t12.descriptorBindingSampledImageUpdateAfterBind || !t12.descriptorBindingPartiallyBound || !t12.runtimeDescriptorArray) {
        motivo = "placa sem descriptor indexing (tabela unica de texturas)"; return false; }
    VkPhysicalDeviceFeatures quer{}; quer.dualSrcBlend = tem.dualSrcBlend; quer.geometryShader = tem.geometryShader; quer.shaderClipDistance = tem.shaderClipDistance;
    quer.samplerAnisotropy = tem.samplerAnisotropy; /* V80xk4 */ quer.textureCompressionBC = tem.textureCompressionBC; m_cap.bc7 = tem.textureCompressionBC; /* V80ws */ quer.largePoints = tem.largePoints; quer.multiDrawIndirect = tem.multiDrawIndirect; quer.depthClamp = tem.depthClamp; quer.shaderStorageImageExtendedFormats = tem.shaderStorageImageExtendedFormats; quer.shaderStorageImageWriteWithoutFormat = tem.shaderStorageImageWriteWithoutFormat; /* V80zj */ quer.drawIndirectFirstInstance = tem.drawIndirectFirstInstance;
    VkPhysicalDeviceVulkan13Features q13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; q13.dynamicRendering = VK_TRUE; q13.shaderDemoteToHelperInvocation = t13.shaderDemoteToHelperInvocation; /* V80zi: o discard dos shaders usa */
    VkPhysicalDeviceVulkan12Features q12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}; q12.pNext = &q13;
    q12.descriptorIndexing = VK_TRUE; q12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE; q12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
    q12.descriptorBindingPartiallyBound = VK_TRUE; q12.runtimeDescriptorArray = VK_TRUE; q12.timelineSemaphore = t12.timelineSemaphore;
    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qi[2]{{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}, {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}};
    qi[0].queueFamilyIndex = m_famG; qi[0].queueCount = 1; qi[0].pQueuePriorities = &prio;
    qi[1].queueFamilyIndex = m_famC; qi[1].queueCount = 1; qi[1].pQueuePriorities = &prio;
    std::vector<const char *> extD{VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME}; if (m_sup) extD.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    VkPhysicalDevicePresentIdFeaturesKHR pId{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR}; VkPhysicalDevicePresentWaitFeaturesKHR pWait{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
    bool olho = false; // V80xi: so quando pedido (medidor ou relogio preso a tela) e se o driver tiver as duas
    if (m_sup ) {
        uint32_t ne = 0; vkEnumerateDeviceExtensionProperties(m_pd, nullptr, &ne, nullptr); std::vector<VkExtensionProperties> ex(ne); vkEnumerateDeviceExtensionProperties(m_pd, nullptr, &ne, ex.data());
        int n = 0; for (auto &e : ex) n += !std::strcmp(e.extensionName, VK_KHR_PRESENT_ID_EXTENSION_NAME) || !std::strcmp(e.extensionName, VK_KHR_PRESENT_WAIT_EXTENSION_NAME);
        if (n == 2) { pId.pNext = &pWait; VkPhysicalDeviceFeatures2 fo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; fo.pNext = &pId; vkGetPhysicalDeviceFeatures2(m_pd, &fo); olho = pId.presentId && pWait.presentWait; }
        if (olho) { pWait.pNext = q12.pNext; q12.pNext = &pId; extD.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME); extD.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME); }
    }
    { // V80zm: Reflex. Precisa do numero da apresentacao (present_id), ligado acima
        uint32_t ne = 0; vkEnumerateDeviceExtensionProperties(m_pd, nullptr, &ne, nullptr); std::vector<VkExtensionProperties> ex(ne); vkEnumerateDeviceExtensionProperties(m_pd, nullptr, &ne, ex.data());
        for (auto &e : ex) if (olho && t12.timelineSemaphore && !std::strcmp(e.extensionName, VK_NV_LOW_LATENCY_2_EXTENSION_NAME)) { m_rxTem = true; extD.push_back(VK_NV_LOW_LATENCY_2_EXTENSION_NAME); break; } }
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; di.pNext = &q12; di.queueCreateInfoCount = m_famC != ~0u ? 2u : 1u; di.pQueueCreateInfos = qi;
    di.enabledExtensionCount = uint32_t(extD.size()); di.ppEnabledExtensionNames = extD.data(); di.pEnabledFeatures = &quer;
    VkResult rD = VK_ERROR_UNKNOWN;
#ifdef PX21_TEM_AMPL_WIN
    { // PX21 V80zk: o que XeSS, DLSS e FSR 4 pedem da placa; se ela recusar, abre como sempre (sem eles)
        const auto g12 = q12; const auto g13 = q13; const auto gId = pId; const auto gWait = pWait; std::vector<const char *> extA = extD; VkDeviceCreateInfo dx = di;
        VkPhysicalDeviceFeatures2 fq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; fq.features = quer; fq.pNext = const_cast<void *>(di.pNext);
        dx.pNext = px21ampl::pedirPlaca(vkGetInstanceProcAddr, m_inst, m_pd, extA, fq, q12, q13, t12, t13); dx.pEnabledFeatures = nullptr;
        dx.enabledExtensionCount = uint32_t(extA.size()); dx.ppEnabledExtensionNames = extA.data(); rD = vkCreateDevice(m_pd, &dx, nullptr, &m_dev);
        if (rD == VK_SUCCESS) m_extrasTh = std::thread([this] { m_extras.store(px21ampl::aceitos(vkGetInstanceProcAddr, m_inst, m_pd, m_dev), std::memory_order_release);
            { std::string m4; const bool g4 = px21ampl::criarGeradorFsr4(vkGetInstanceProcAddr, m_inst, m_pd, m_dev, m4) != nullptr; m_temFsr4g.store(g4, std::memory_order_release); }
            std::string mot; const auto g = px21ampl::criarGeradorDlss(vkGetInstanceProcAddr, m_inst, m_pd, m_dev, mot); const uint32_t mx = g ? g->maximo() : 0u; m_dlssgMax.store(mx, std::memory_order_release); });
        else { std::fprintf(stderr, "[PX21-AMPLIADORES-V80zk] a placa recusou os pedidos (%d): sem XeSS, DLSS e FSR 4\n", int(rD)); q12 = g12; q13 = g13; pId = gId; pWait = gWait; }
    }
#endif
    if (rD != VK_SUCCESS) rD = vkCreateDevice(m_pd, &di, nullptr, &m_dev);
    if (rD != VK_SUCCESS) { motivo = "vkCreateDevice"; return false; }
    vkGetDeviceQueue(m_dev, m_famG, 0, &m_filaG);
    if (olho) { m_esperarApres = reinterpret_cast<PFN_vkWaitForPresentKHR>(vkGetDeviceProcAddr(m_dev, "vkWaitForPresentKHR")); if (m_esperarApres) m_olho = std::thread([this] { olhar(); }); } // V80xi
    if (m_famC != ~0u) vkGetDeviceQueue(m_dev, m_famC, 0, &m_filaC);
    if (m_rxTem) { m_rxModo = reinterpret_cast<PFN_vkSetLatencySleepModeNV>(vkGetDeviceProcAddr(m_dev, "vkSetLatencySleepModeNV")); m_rxDormir = reinterpret_cast<PFN_vkLatencySleepNV>(vkGetDeviceProcAddr(m_dev, "vkLatencySleepNV")); // V80zm
        m_rxMarca = reinterpret_cast<PFN_vkSetLatencyMarkerNV>(vkGetDeviceProcAddr(m_dev, "vkSetLatencyMarkerNV")); m_rxEsperar = reinterpret_cast<PFN_vkWaitSemaphores>(vkGetDeviceProcAddr(m_dev, "vkWaitSemaphores"));
        VkSemaphoreTypeCreateInfo tl{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO}; tl.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE; VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; sc.pNext = &tl;
        m_rxTem = m_rxModo && m_rxDormir && m_rxMarca && m_rxEsperar && vkCreateSemaphore(m_dev, &sc, nullptr, &m_rxSem) == VK_SUCCESS;
        if (m_rxTem) px21reflex::ligar(&DispositivoVk::reflexInicio, this); std::fprintf(stderr, "[PX21-REFLEX-V80zm] %s\n", m_rxTem ? "a placa tem (liga com a geracao do DLSS)" : "o driver nao entregou as funcoes"); }
    push = reinterpret_cast<PFN_vkCmdPushDescriptorSetKHR>(vkGetDeviceProcAddr(m_dev, "vkCmdPushDescriptorSetKHR"));
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(m_pd, &mp); m_mem.iniciar(m_dev, mp);
    { // PX21 V80wc: memoria local da placa (a maior regiao local); integrada/CPU = a mesma RAM do computador
        for (uint32_t i = 0; i < mp.memoryHeapCount; ++i) if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) m_cap.memoriaPlaca = std::max<uint64_t>(m_cap.memoriaPlaca, mp.memoryHeaps[i].size);
        VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(m_pd, &pr); m_cap.memoriaUnificada = pr.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    }
    m_cap.computeAssincrono = m_famC != ~0u; m_cap.indiretoMultiplo = tem.multiDrawIndirect; m_cap.tabelaTexturas = true;
    m_cap.geometria = tem.geometryShader; m_cap.misturaDupla = tem.dualSrcBlend; m_cap.recortePlaca = tem.shaderClipDistance && m_props.limits.maxClipDistances >= 5u; // V81w
    m_cap.escalas[m_cap.nEscalas++] = Escala::Desligada;
#ifdef PX21_TEM_FSR31
    if (quer.shaderStorageImageExtendedFormats && quer.shaderStorageImageWriteWithoutFormat) m_cap.escalas[m_cap.nEscalas++] = Escala::FSR31; // V80zj
#endif
    // amostradores
    // V80xk4: 8 amostradores (filtro e bordas) x 4 niveis do filtro anisotropico (bits 3-4: desligado, 4x, 8x, 16x): trocar no menu e so escolher outro
    for (int i = 0; i < 32; ++i) {
        VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; s.magFilter = s.minFilter = (i & 1) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        if (i & 1) { s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.maxLod = VK_LOD_CLAMP_NONE; } // V80ws: so muda em imagem com mais de um nivel
        s.addressModeU = (i & 2) ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        s.addressModeV = (i & 4) ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if ((i & 1) && i >= 8 && tem.samplerAnisotropy) { s.anisotropyEnable = VK_TRUE; s.maxAnisotropy = std::min(float(2 << (i >> 3)), m_props.limits.maxSamplerAnisotropy); }
        VKR(vkCreateSampler(m_dev, &s, nullptr, &m_amostr[i]));
    }
    // set 0: tabela unica (atualiza depois de ligada, parcialmente preenchida)
    VkDescriptorSetLayoutBinding tb{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kTexturas, VK_SHADER_STAGE_ALL, nullptr};
    const VkDescriptorBindingFlags fl = VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
    VkDescriptorSetLayoutBindingFlagsCreateInfo bfi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO}; bfi.bindingCount = 1; bfi.pBindingFlags = &fl;
    VkDescriptorSetLayoutCreateInfo tli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; tli.pNext = &bfi; tli.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    tli.bindingCount = 1; tli.pBindings = &tb;
    VKR(vkCreateDescriptorSetLayout(m_dev, &tli, nullptr, &m_dslTabela));
    VkDescriptorPoolSize ps0{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kTexturas};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; pci.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT; pci.maxSets = 1; pci.poolSizeCount = 1; pci.pPoolSizes = &ps0;
    VKR(vkCreateDescriptorPool(m_dev, &pci, nullptr, &m_poolTabela));
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; dai.descriptorPool = m_poolTabela; dai.descriptorSetCount = 1; dai.pSetLayouts = &m_dslTabela;
    VKR(vkAllocateDescriptorSets(m_dev, &dai, &m_tabela));
    // set 1: empurrado (constantes do lote, armazenamento)
    VkDescriptorSetLayoutBinding pb[3] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr}, {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr},
                                          {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr}};
    VkDescriptorSetLayoutCreateInfo pli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; pli.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; pli.bindingCount = 3; pli.pBindings = pb;
    VKR(vkCreateDescriptorSetLayout(m_dev, &pli, nullptr, &m_dslPush));
    VkDescriptorSetLayout sets[2] = {m_dslTabela, m_dslPush};
    VkPushConstantRange pcr{VK_SHADER_STAGE_ALL, 0, 128};
    VkPipelineLayoutCreateInfo lci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; lci.setLayoutCount = 2; lci.pSetLayouts = sets; lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pcr;
    VKR(vkCreatePipelineLayout(m_dev, &lci, nullptr, &m_layout));
    // cache de pipelines no disco
    std::vector<char> dados;
    if (!px21pastas::cache().empty()) { // V80wg
        m_cacheArq = px21pastas::noCache("vulkan_pipelines.bin");
        std::ifstream f(m_cacheArq, std::ios::binary); if (f) dados.assign(std::istreambuf_iterator<char>(f), {});
    }
    VkPipelineCacheCreateInfo pcc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO}; pcc.initialDataSize = dados.size(); pcc.pInitialData = dados.empty() ? nullptr : dados.data();
    if (vkCreatePipelineCache(m_dev, &pcc, nullptr, &m_cache) != VK_SUCCESS) { pcc.initialDataSize = 0; pcc.pInitialData = nullptr; VKR(vkCreatePipelineCache(m_dev, &pcc, nullptr, &m_cache)); }
    // quadros
    for (Quadro &q : m_q) {
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fi.flags = VK_FENCE_CREATE_SIGNALED_BIT; VKR(vkCreateFence(m_dev, &fi, nullptr, &q.cerca));
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VKR(vkCreateSemaphore(m_dev, &si, nullptr, &q.adquirida)); for (VkSemaphore &x : q.adquiridaMais) VKR(vkCreateSemaphore(m_dev, &si, nullptr, &x)); VKR(vkCreateSemaphore(m_dev, &si, nullptr, &q.computePronto));
    }
    { // V80rs/V81b: tempo do quadro na placa (duas marcas), para a mira da entrega
        uint32_t nf = 0; vkGetPhysicalDeviceQueueFamilyProperties(m_pd, &nf, nullptr);
        std::vector<VkQueueFamilyProperties> fp(nf); vkGetPhysicalDeviceQueueFamilyProperties(m_pd, &nf, fp.data());
        const uint32_t bits = m_famG < nf ? fp[m_famG].timestampValidBits : 0u;
        if (bits && m_props.limits.timestampPeriod > 0.0f) {
            m_tempoGpu = true; m_nsPorTique = double(m_props.limits.timestampPeriod); m_mascaraTique = bits >= 64 ? ~0ull : ((1ull << bits) - 1ull);
            for (Quadro &q : m_q) { VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = kMarcas; VKR(vkCreateQueryPool(m_dev, &qi, nullptr, &q.consultas)); }
        }
    }
    if (m_sup && !criarSwapchain()) { motivo = "swapchain"; return false; }
    // textura vazia (indice 0 da tabela)
    ImagemDesc vd; vd.largura = vd.altura = 1; vd.uso = Leitura | Copia; vd.nome = "vazia";
    m_vazia = criarImagem(vd);
    { const uint32_t z = 0; listaOrdenada().enviarImagem(m_vazia, Retangulo{0, 0, 1, 1}, &z, 1); static_cast<ListaVk &>(listaOrdenada()).transicao(m_imgs[m_vazia], Est::Leitura); }
    enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE);
    VkDescriptorImageInfo ii{m_amostr[0], m_imgs[m_vazia].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = m_tabela; w.dstBinding = 0; w.dstArrayElement = 0; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii; vkUpdateDescriptorSets(m_dev, 1, &w, 0, nullptr);
    std::fprintf(stderr, "[PX21-RHI-V80px] Vulkan: %s | compute assincrona %s | indireto multiplo %s | tabela de texturas %u | cache de pipelines %zu bytes | %s\n",
                 m_props.deviceName, m_cap.computeAssincrono ? "sim" : "nao", m_cap.indiretoMultiplo ? "sim" : "nao", kTexturas, dados.size(), m_sup ? "com janela" : "sem janela");
    m_preparoTh = std::thread([this] { prepararDriver(); }); // V80zq
    return true;
}

DispositivoVk::~DispositivoVk() {
    if (!m_dev) { if (m_sup && m_inst) vkDestroySurfaceKHR(m_inst, m_sup, nullptr); if (m_inst) vkDestroyInstance(m_inst, nullptr); return; } // V80ui: a janela fecha em seguida
    if (m_rxTem) { px21reflex::ligar(nullptr, nullptr); std::lock_guard<std::mutex> lk(m_rxMx); m_rxLigado = false; } // V80zm
    if (m_olho.joinable()) { { std::lock_guard<std::mutex> lk(m_olhoMx); m_olhoFim = true; } m_olhoCv.notify_all(); m_olho.join(); } // V80xi
    if (m_ritmoTh.joinable()) { { std::lock_guard<std::recursive_mutex> lk(m_filaMx); m_ritmoFim = true; } m_ritmoCv.notify_all(); m_ritmoTh.join(); entregarPendente(); } // V80zl
    vkDeviceWaitIdle(m_dev);
    if (m_preparoTh.joinable()) m_preparoTh.join(); // V80zq
#ifdef PX21_TEM_FSR31
    if (m_extrasTh.joinable()) m_extrasTh.join(); // V80zk
    if (m_fsr31Th.joinable()) m_fsr31Th.join();
    if (m_fgTh.joinable()) m_fgTh.join();
    m_fg.reset(); m_fgNovo.reset(); // V80zl
    if (m_rxSem) { vkDestroySemaphore(m_dev, m_rxSem, nullptr); m_rxSem = VK_NULL_HANDLE; } // V80zm
    m_fsr31.reset(); m_fsr31Novo.reset(); // V80zj (a placa ja parou)
#endif
    salvarCache();
    for (Quadro &q : m_q) {
        for (auto &l : q.listas) vkDestroyCommandPool(m_dev, l.second.first, nullptr);
        if (q.poolCompute) vkDestroyCommandPool(m_dev, q.poolCompute, nullptr);
        for (auto &a : q.aneis) { vkDestroyBuffer(m_dev, a.buf, nullptr); m_mem.liberar(a.al); }
        for (auto &b : q.lixoBuf) destruirJa(b);
        for (auto &i : q.lixoImg) destruirJa(i);
        if (q.consultas) vkDestroyQueryPool(m_dev, q.consultas, nullptr); // V80rs
        vkDestroyFence(m_dev, q.cerca, nullptr); vkDestroySemaphore(m_dev, q.adquirida, nullptr); for (VkSemaphore x : q.adquiridaMais) vkDestroySemaphore(m_dev, x, nullptr); vkDestroySemaphore(m_dev, q.computePronto, nullptr);
    }
    esquecerV81s(); // V81s
    for (auto &kv : m_bufs) if (!m_anelIds.count(kv.second.buf)) destruirJa(kv.second);
    for (auto &kv : m_imgs) destruirJa(kv.second);
    for (auto &kv : m_pipes) vkDestroyPipeline(m_dev, kv.second.p, nullptr);
    for (auto &kv : m_mods) vkDestroyShaderModule(m_dev, kv.second, nullptr);
    for (auto s : m_amostr) vkDestroySampler(m_dev, s, nullptr);
    vkDestroyPipelineCache(m_dev, m_cache, nullptr);
    vkDestroyPipelineLayout(m_dev, m_layout, nullptr);
    vkDestroyDescriptorSetLayout(m_dev, m_dslPush, nullptr); vkDestroyDescriptorSetLayout(m_dev, m_dslTabela, nullptr);
    vkDestroyDescriptorPool(m_dev, m_poolTabela, nullptr);
    destruirSwapchain();
    m_mem.destruir();
    vkDestroyDevice(m_dev, nullptr);
    if (m_sup) vkDestroySurfaceKHR(m_inst, m_sup, nullptr);
    vkDestroyInstance(m_inst, nullptr);
}
void DispositivoVk::salvarCache() {
    if (m_cacheArq.empty() || !m_cache) return;
    size_t n = 0; vkGetPipelineCacheData(m_dev, m_cache, &n, nullptr);
    std::vector<char> d(n); if (vkGetPipelineCacheData(m_dev, m_cache, &n, d.data()) != VK_SUCCESS) return;
    std::error_code ec; std::filesystem::create_directories(std::filesystem::path(m_cacheArq).parent_path(), ec);
    std::ofstream f(m_cacheArq, std::ios::binary); f.write(d.data(), std::streamsize(n));
}

BufferId DispositivoVk::criarBuffer(const BufferDesc &d) {
    BufVk b; b.d = d;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = std::max<uint64_t>(d.bytes, 16);
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
               ((d.uso & Vertices) ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT : 0) | ((d.uso & Indices) ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT : 0) |
               ((d.uso & Constantes) ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT : 0) | ((d.uso & Armazenamento) ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0) |
               ((d.uso & Indireto) ? VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT : 0);
    const uint32_t fams[2] = {m_famG, m_famC};
    if (m_famC != ~0u) { bi.sharingMode = VK_SHARING_MODE_CONCURRENT; bi.queueFamilyIndexCount = 2; bi.pQueueFamilyIndices = fams; } // usado pelas duas filas
    VKR(vkCreateBuffer(m_dev, &bi, nullptr, &b.buf));
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(m_dev, b.buf, &mr);
    const VkMemoryPropertyFlags quer = d.memoria == Memoria::Placa ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT :
                                       d.memoria == Memoria::Envio ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) :
                                       (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    b.al = m_mem.alocar(mr, quer);
    if (!b.al.mem && d.memoria == Memoria::Leitura) b.al = m_mem.alocar(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VKR(vkBindBufferMemory(m_dev, b.buf, b.al.mem, b.al.ofs));
    const BufferId id = m_proxBuf++;
    std::lock_guard<std::mutex> lk(m_mx); m_bufs[id] = b; return id;
}
void DispositivoVk::prepararDriver() { // V80zq (na thread m_preparoTh)
    const auto t0 = std::chrono::steady_clock::now(); std::vector<ImagemId> is; BufferDesc bd; bd.bytes = 64u * 64u * 4u; bd.uso = Vertices; bd.memoria = Memoria::Envio; bd.nome = "preparo"; const BufferId b = criarBuffer(bd);
    gravarSemEnviar([&](ListaVk &l) {
        for (const auto &t : {std::pair<uint32_t, uint32_t>{64u, 64u}, {640u, 448u}, {1280u, 896u}}) {
            const ImagemId c = imagemDe(t.first, t.second, Formato::RGBA8, Leitura | Copia | AlvoCor), p = imagemDe(t.first, t.second, Formato::D32F, Leitura | Copia | AlvoProfundidade),
                           m = imagemDe(t.first, t.second, Formato::RG16F, Leitura | AlvoCor); is.insert(is.end(), {c, p, m});
            for (const Carregar k : {Carregar::Limpar, Carregar::Manter}) { // so cor, so profundidade, os dois
                for (int q = 0; q < 4; ++q) { PasseDesc d; d.largura = t.first; d.altura = t.second; if (q != 1) { d.cor[0].imagem = q == 3 ? m : c; d.cor[0].carregar = k; d.nCor = 1; } if (q == 1 || q == 2) { d.profundidade.imagem = p; d.profundidade.carregar = k; } l.abrirPasse(d); l.fecharPasse(); } }
            l.copiarImagem(c, m, Retangulo{0, 0, 64, 64}, 0, 0); l.transicao(*img(c), Est::Leitura); l.transicao(*img(p), Est::Leitura);
            VkBufferImageCopy k{}; k.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; k.imageExtent = {64, 64, 1};
            l.transicao(*img(c), Est::CopiaPara); vkCmdCopyBufferToImage(l.cb, buf(b)->buf, img(c)->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &k); l.transicao(*img(c), Est::Leitura);
        }
        if (m_cap.bc7) { const ImagemId x = imagemDe(64, 64, Formato::BC7, Leitura | Copia); is.push_back(x); VkBufferImageCopy k{}; k.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; k.imageExtent = {64, 64, 1};
            l.transicao(*img(x), Est::CopiaPara); vkCmdCopyBufferToImage(l.cb, buf(b)->buf, img(x)->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &k); l.transicao(*img(x), Est::Leitura); }
    });
    for (ImagemId i : is) soltarNunca(i);
    { std::lock_guard<std::mutex> lk(m_mx); if (auto it = m_bufs.find(b); it != m_bufs.end()) { destruirJa(it->second); esquecerV81s(); m_bufs.erase(it); } }
}
#ifdef PX21_TEM_FSR31
// PX21 V80zj: FSR 3.1. Gravado na MESMA lista ordenada da cena e do HUD (a falha do FSR 1 na V80zh era a lista errada), com as entradas em
// leitura e a saida em GENERAL; a biblioteca devolve cada imagem no estado em que recebeu.
// O preparo (compilar os programas da AMD) levava 0,4 s no meio do quadro: vai em outra thread; enquanto isso quem chama usa o FSR 1.
int DispositivoVk::temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) {
    const auto falhou = [this] { return ((m_temporalFalhou >> int(m_tipo)) & 1u) != 0; }; // V80zk
    if (falhou()) return -1;
    if (m_fsr31 && m_tipoFeito == m_tipo && m_fsr31->tamanho(w, h, sw, sh)) return 1;
    const int e = m_fsr31Est.load(std::memory_order_acquire);
    if (e == 1) return 0;
    if (e >= 2) {
        m_fsr31Th.join(); m_fsr31Est.store(0);
        if (e == 3) { m_temporalFalhou |= 1u << int(m_tipoNovo); m_fsr31Novo.reset(); if (falhou()) return -1; }
        else {
        if (m_fsr31) esperarOcioso(); // o antigo pode estar em uso na placa (so ao mudar de tamanho)
        m_fsr31 = std::move(m_fsr31Novo); m_tipoFeito = m_tipoNovo;
        if (m_tipoFeito == m_tipo && m_fsr31->tamanho(w, h, sw, sh)) { std::fprintf(stderr, "[PX21-FSR31-V80zj] %s: %ux%u -> %ux%u\n", m_tipo == Escala::FSR31 ? "FSR 3.1" : m_tipo == Escala::FSR4 ? "FSR 4" : m_tipo == Escala::DLSS ? "DLSS" : "XeSS", w, h, sw, sh); return 1; }
        }
    }
    m_fsr31Est.store(1); m_tipoNovo = m_tipo;
    m_fsr31Th = std::thread([this, w, h, sw, sh] {
        std::string mot;
#ifdef PX21_TEM_AMPL_WIN
        if (m_tipoNovo != Escala::FSR31) m_fsr31Novo = px21ampl::criar(px21ampl::Tipo(int(m_tipoNovo)), vkGetInstanceProcAddr, m_inst, m_pd, m_dev, mot); else
#endif
        m_fsr31Novo = px21fsr31::Ampliador::criar(vkGetInstanceProcAddr, m_inst, m_pd, m_dev, mot);
        bool ok = m_fsr31Novo && m_fsr31Novo->preparar(w, h, sw, sh);
        if (ok && m_tipoNovo == Escala::FSR31) { // V80zq: um quadro de mentira (nao vai para a placa) e o contexto refeito, para o 1o de verdade nao esperar o driver
            const ImagemId c = imagemDe(w, h, Formato::RGBA8, Leitura | Copia | AlvoCor), p = imagemDe(w, h, Formato::D32F, Leitura | Copia | AlvoProfundidade), m = imagemDe(w, h, Formato::RG16F, Leitura | AlvoCor), s = imagemDe(sw, sh, Formato::RGBA8, Leitura | AlvoCor | Copia | ArmazenamentoImg);
            gravarSemEnviar([&](ListaVk &l) { ImgVk *ic = img(c), *ip = img(p), *im = img(m), *is = img(s); l.transicao(*ic, Est::Leitura); l.transicao(*ip, Est::Leitura); l.transicao(*im, Est::Leitura); l.transicao(*is, Est::Armaz);
                px21fsr31::Quadro q; q.cor = ic->img; q.profundidade = ip->img; q.movimento = im->img; q.saida = is->img; q.vCor = ic->view; q.vProfundidade = ip->view; q.vMovimento = im->view; q.vSaida = is->view; q.w = w; q.h = h; q.sw = sw; q.sh = sh; q.nitidez = 0.6f;
                for (const bool r : {true, false}) { q.recomecar = r; m_fsr31Novo->gravar(l.cb, q); } l.transicao(*is, Est::Leitura); });
            for (const ImagemId i : {c, p, m, s}) soltarNunca(i);
            ok = m_fsr31Novo->preparar(w, h, sw, sh);
        }
        if (!ok) std::fprintf(stderr, "[PX21-FSR31-V80zj] indisponivel %s\n", mot.c_str());
        m_fsr31Est.store(ok ? 2 : 3, std::memory_order_release); });
    return 0;
}
bool DispositivoVk::ampliarTemporal(const AmpliacaoTemporal &a) {
    if (!m_fsr31 || m_tipoFeito != m_tipo || !m_fsr31->tamanho(a.w, a.h, a.sw, a.sh)) return false;
    ImgVk *c = img(a.cor), *p = img(a.profundidade), *m = img(a.movimento), *s = img(a.saida); if (!c || !p || !m || !s) return false;
    ListaVk &l = static_cast<ListaVk &>(listaOrdenada()); l.fecharPasse();
    l.transicao(*c, Est::Leitura); l.transicao(*p, Est::Leitura); l.transicao(*m, Est::Leitura); l.transicao(*s, Est::Armaz);
    px21fsr31::Quadro q; q.cor = c->img; q.profundidade = p->img; q.movimento = m->img; q.saida = s->img; q.vCor = c->view; q.vProfundidade = p->view; q.vMovimento = m->view; q.vSaida = s->view; q.w = a.w; q.h = a.h; q.sw = a.sw; q.sh = a.sh;
    q.tremor[0] = a.tremor[0]; q.tremor[1] = a.tremor[1]; q.ms = a.ms; q.perto = a.perto; q.longe = a.longe; q.campoV = a.campoV; q.recomecar = a.recomecar;
    static const float nit = 0.6f; q.nitidez = nit; // RCAS da propria AMD (0 = sem)
    const bool ok = m_fsr31->gravar(l.cb, q); l.temTrabalho = true; return ok;
}
#endif
#ifdef PX21_TEM_FSR31
// PX21 V80zl: GERACAO DE QUADROS. O preparo (compilar os programas) vai em outra thread, como o ampliador; ate ficar pronto o jogo mostra so os quadros dele.
void DispositivoVk::pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) {
    m_fgPedido = false; ++m_fgNum; if (!qual || ((geradores() >> qual) & 1u) == 0) return; qual = tipoFg(qual); // V80zm
    const VkFormat f = VK_FORMAT_R8G8B8A8_UNORM;
    if (!m_fg || m_fgQual != qual || !m_fg->tamanho(a.w, a.h, a.sw, a.sh, f)) {
        const int e = m_fgEst.load(std::memory_order_acquire); if (e == 1) return;
        if (e >= 2) { m_fgTh.join(); m_fgEst.store(0); if (e == 3) { m_fgFalhou |= bitsFg(m_fgQualNovo); m_fgNovo.reset(); return; }
            if (m_fg) esperarOcioso();
            m_fg = std::move(m_fgNovo); m_fgQual = m_fgQualNovo; }
        if (!m_fg || m_fgQual != qual || !m_fg->tamanho(a.w, a.h, a.sw, a.sh, f)) {
            m_fgEst.store(1); m_fgQualNovo = qual; const uint32_t w = a.w, h = a.h, sw = a.sw, sh = a.sh;
            m_fgTh = std::thread([this, qual, w, h, sw, sh, f] { std::string mot;
#ifdef PX21_TEM_AMPL_WIN
                if (qual == 2u) m_fgNovo = px21ampl::criarGeradorFsr4(vkGetInstanceProcAddr, m_inst, m_pd, m_dev, mot); else if (qual == 3u) m_fgNovo = px21ampl::criarGeradorDlss(vkGetInstanceProcAddr, m_inst, m_pd, m_dev, mot); else
#endif
                m_fgNovo = px21fg::Gerador::criarFsr(vkGetInstanceProcAddr, m_inst, m_pd, m_dev, mot);
                const bool ok = m_fgNovo && m_fgNovo->preparar(w, h, sw, sh, f); m_fgEst.store(ok ? 2 : 3, std::memory_order_release); });
            return; }
    }
    if (m_fgW != a.sw || m_fgH != a.sh) {
        if (m_fgSem) { destruirImagem(m_fgSem); for (ImagemId &x : m_fgSai) { if (x) destruirImagem(x); x = 0; } } ImagemDesc d; d.largura = a.sw; d.altura = a.sh; d.formato = Formato::RGBA8; d.uso = Leitura | Copia; d.nome = "cena sem HUD"; m_fgSem = criarImagem(d);
        m_fgW = a.sw; m_fgH = a.sh; }
    ImgVk *s = img(a.saida), *c = img(m_fgSem); if (!s || !c) return;
    ListaVk &l = static_cast<ListaVk &>(listaOrdenada()); l.fecharPasse(); l.transicao(*s, Est::CopiaDe); l.transicao(*c, Est::CopiaPara);
    VkImageCopy k{}; k.srcSubresource = k.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; k.extent = {a.sw, a.sh, 1};
    vkCmdCopyImage(l.cb, s->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, c->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &k); l.temTrabalho = true;
    m_fgFinal = a.saida; m_fgA = a; std::memcpy(m_fgAntes, antes, sizeof m_fgAntes); m_fgPedQual = qual; m_fgPedido = true; 
}
uint32_t DispositivoVk::gravarIntermediario(ImagemId final_, uint32_t total) {
    if (!m_fgPedido) return 0;
    m_fgPedido = false; { const ImgVk *fim = img(final_); // V80zl: a cena ampliada ou a copia dela na imagem da tela (mesmo tamanho)
    if (!fim || fim->d.largura != m_fgA.sw || fim->d.altura != m_fgA.sh || fim->d.formato != Formato::RGBA8 || !m_fg || m_fgQual != m_fgPedQual) {  return 0; } }
    total = std::min(total, m_fg->maximo());
    total = std::min(total, 3u); if (!total) return 0;
    for (uint32_t k = 0; k < total; ++k) if (!m_fgSai[k]) { ImagemDesc d; d.largura = m_fgA.sw; d.altura = m_fgA.sh; d.formato = Formato::RGBA8; d.uso = Leitura | ArmazenamentoImg | Copia; d.nome = "quadro intermediario"; m_fgSai[k] = criarImagem(d); }
    ImgVk *f = img(final_), *c = img(m_fgSem), *p = img(m_fgA.profundidade), *m = img(m_fgA.movimento); if (!f || !c || !p || !m) {  return 0; }
    ListaVk &l = static_cast<ListaVk &>(listaOrdenada()); l.fecharPasse(); for (ImgVk *x : {f, c, p, m}) l.transicao(*x, Est::Leitura);
    px21fg::Quadro q; q.pronta = f->img; q.vPronta = f->view; q.semHud = c->img; q.vSemHud = c->view; q.profundidade = p->img; q.vProfundidade = p->view; q.movimento = m->img; q.vMovimento = m->view;
    q.tremor[0] = m_fgA.tremor[0]; q.tremor[1] = m_fgA.tremor[1]; q.ms = m_fgA.ms; q.perto = m_fgA.perto; q.longe = m_fgA.longe; q.campoV = m_fgA.campoV; q.recomecar = m_fgA.recomecar; q.numero = m_fgNum; q.largura = px21menu::proporcaoAtual() * 0.75f;
    std::memcpy(q.paraAntes, m_fgAntes, sizeof q.paraAntes); q.total = std::min(total, m_fg->maximo());
    for (uint32_t k = 0; k < total; ++k) {
        ImgVk *s = img(m_fgSai[k]); if (!s) {  return 0; }
        if (k >= q.total) { ImgVk *s0 = img(m_fgSai[0]); l.transicao(*s0, Est::CopiaDe); l.transicao(*s, Est::CopiaPara); VkImageCopy ci{}; ci.srcSubresource = ci.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; ci.extent = {m_fgA.sw, m_fgA.sh, 1}; // (so no teste)
            vkCmdCopyImage(l.cb, s0->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ci); l.transicao(*s0, Est::Leitura); l.transicao(*s, Est::Leitura); continue; }
        l.transicao(*s, Est::Armaz); q.saida = s->img; q.vSaida = s->view; q.indice = k + 1u;
        const bool ok = m_fg->gravar(l.cb, q); l.temTrabalho = true; if (!ok) {  m_fgFalhou |= bitsFg(m_fgQual); return 0; }
        l.transicao(*s, Est::Leitura);
    }
    return total;
}
#endif
ImagemId DispositivoVk::criarImagem(const ImagemDesc &d) {
    ImgVk im; im.d = d; im.prof = d.formato == Formato::D32F;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ii.imageType = VK_IMAGE_TYPE_2D; ii.format = vkFormato(d.formato);
    ii.extent = {std::max(1u, d.largura), std::max(1u, d.altura), 1}; ii.mipLevels = std::max(1u, d.niveis); /* V80ws */ ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = ((d.uso & Leitura) ? VK_IMAGE_USAGE_SAMPLED_BIT : 0) | ((d.uso & AlvoCor) ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0) |
               ((d.uso & AlvoProfundidade) ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : 0) | ((d.uso & ArmazenamentoImg) ? VK_IMAGE_USAGE_STORAGE_BIT : 0) |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VKR(vkCreateImage(m_dev, &ii, nullptr, &im.img));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(m_dev, im.img, &mr);
    im.al = m_mem.alocar(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VKR(vkBindImageMemory(m_dev, im.img, im.al.mem, im.al.ofs));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = im.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = ii.format;
    vi.subresourceRange = {VkImageAspectFlags(im.prof ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    VKR(vkCreateImageView(m_dev, &vi, nullptr, &im.view));
    const ImagemId id = m_proxImg++;
    std::lock_guard<std::mutex> lk(m_mx); m_imgs[id] = im; return id;
}
void DispositivoVk::destruir(BufferId b) {
    garantirQuadro(); // o lixo entra no quadro aberto (destruido quando a placa terminar ESTE quadro)
    std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); if (it == m_bufs.end()) return;
    m_q[m_qi].lixoBuf.push_back(it->second); esquecerV81s(); m_bufs.erase(it);
}
void DispositivoVk::destruirImagem(ImagemId i) {
    garantirQuadro();
    std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); if (it == m_imgs.end()) return;
    // V80qh: o indice NAO volta na hora: o quadro em voo ainda pode ler esta entrada da tabela (reusar antes trocava a textura no meio
    // do desenho: o clarao dos golpes "pipocava" no Vulkan). Volta quando a placa terminar o quadro atual.
    for (auto k = m_indices.begin(); k != m_indices.end();) { if (k->first.first == i) { m_q[m_qi].lixoIndices.push_back(k->second); k = m_indices.erase(k); } else ++k; }
    m_q[m_qi].lixoImg.push_back(it->second); esquecerV81s(); m_imgs.erase(it);
}
TexturaIndice DispositivoVk::indiceTextura(ImagemId i, const Amostragem &a) {
    const uint8_t s = uint8_t((a.filtro == Filtro::Linear ? 1 | (px21menu::anisotropia() << 3) /* V80xk4 */ : 0) | (a.u == Borda::Repete ? 2 : 0) | (a.v == Borda::Repete ? 4 : 0));
    std::lock_guard<std::mutex> lk(m_mx);
    if (const uint8_t n = uint8_t(px21menu::anisotropia()); n != m_anis) { // V80xk4: trocou no menu: as entradas do nivel antigo voltam quando a placa acabar o quadro
        m_anis = n; for (auto k = m_indices.begin(); k != m_indices.end();) { if ((k->first.second & 1u) && (k->first.second >> 3) != n) { m_q[m_qi].lixoIndices.push_back(k->second); k = m_indices.erase(k); } else ++k; }
    }
    auto it = m_indices.find({i, s}); if (it != m_indices.end()) return it->second;
    auto im = m_imgs.find(i); if (im == m_imgs.end()) return 0;
    TexturaIndice idx;
    if (!m_indicesLivres.empty()) { idx = m_indicesLivres.back(); m_indicesLivres.pop_back(); }
    else if (m_proxIndice < kTexturas) idx = m_proxIndice++;
    else return 0;
    VkDescriptorImageInfo ii{m_amostr[s], im->second.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = m_tabela; w.dstBinding = 0; w.dstArrayElement = idx; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii; vkUpdateDescriptorSets(m_dev, 1, &w, 0, nullptr);
    m_indices[{i, s}] = idx; return idx;
}

// V80qb: CABECALHO DO VULKAN para o contrato dos shaders da px21rhi (o corpo e o mesmo em todas as APIs)
const char *kCabecalhoVk =
    "#version 450\n#extension GL_EXT_nonuniform_qualifier : require\n"
    "layout(set = 0, binding = 0) uniform sampler2D px21Tabela[];\n"
    "#define PX21_LAYOUT_CONSTANTES layout(push_constant)\n"               // bloco 'pc': uvec4 px21Tex (indices) + constantes do desenho
    "#define PX21_TEXTURA(k) px21Tabela[nonuniformEXT(pc.px21Tex[k])]\n"
    "#define PX21_LAYOUT_BLOCO layout(std140, set = 1, binding = 0)\n"
    "#define PX21_LAYOUT_ARMAZ(n) layout(std430, set = 1, binding = n)\n"
    "#define PX21_INSTANCIA gl_InstanceIndex\n#define PX21_VERTICE gl_VertexIndex\n"
    "#define PX21_VARYING(l, c) layout(location = l, component = c)\n"
    "#define PX21_ARMAZ_SO_LEITURA readonly buffer\n#define PX21_N_DESENHOS\n#define PX21_N_LOTES\n"; // V80qp
// V80qc: CACHE DE SPIR-V NO DISCO (~/.cache/px21/spirv/<hash>.spv): o shader compilado uma vez nunca mais passa pelo compilador
uint64_t fnv64(const std::string &s, uint64_t h = 1469598103934665603ull) { for (unsigned char c : s) h = (h ^ c) * 1099511628211ull; return h; }
std::string arqSpirv(uint64_t h) {
    if (px21pastas::cache().empty()) return {}; // V80wg
    char n[40]; std::snprintf(n, sizeof n, "%016llx.spv", (unsigned long long)h);
    return px21pastas::cache() + "/spirv/" + n;
}
VkShaderModule DispositivoVk::modulo(const ShaderDesc &s0, std::string &erro) {
    ShaderDesc s = s0;
    if (s.spirv.empty() && s.fonte.rfind("#version", 0) != 0) s.fonte = std::string(kCabecalhoVk) + s.fonte; // corpo do contrato
    std::vector<uint32_t> spv = s.spirv;
    const size_t h = size_t(fnv64(s.fonte, 1469598103934665603ull ^ uint64_t(s.estagio)) ^ spv.size());
    { std::lock_guard<std::mutex> lk(m_mx); auto it = m_mods.find(h); if (it != m_mods.end()) return it->second; }
    if (spv.empty()) {
        const std::string arq = arqSpirv(h);
        if (!arq.empty()) { std::ifstream f(arq, std::ios::binary); if (f) { f.seekg(0, std::ios::end); const auto n = f.tellg(); f.seekg(0);
                            if (n > 0 && n % 4 == 0) { spv.resize(size_t(n) / 4); f.read(reinterpret_cast<char *>(spv.data()), n); } } }
        if (spv.empty() || spv[0] != 0x07230203u) {
            const shaderc_shader_kind k = s.estagio == Estagio::Vertice ? shaderc_vertex_shader : s.estagio == Estagio::Pixel ? shaderc_fragment_shader :
                                          s.estagio == Estagio::Geometria ? shaderc_geometry_shader : shaderc_compute_shader;
            spv = px21vk::compilar(s.fonte, k, s.nome, erro);
            if (spv.empty()) return VK_NULL_HANDLE;
            if (!arq.empty()) { std::error_code ec; std::filesystem::create_directories(std::filesystem::path(arq).parent_path(), ec);
                                const std::string tmp = arq + ".tmp"; { std::ofstream o(tmp, std::ios::binary); o.write(reinterpret_cast<const char *>(spv.data()), std::streamsize(spv.size() * 4)); }
                                std::filesystem::rename(tmp, arq, ec); }
        }
    }
    VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; si.codeSize = spv.size() * 4; si.pCode = spv.data();
    VkShaderModule m = VK_NULL_HANDLE; VKR(vkCreateShaderModule(m_dev, &si, nullptr, &m));
    std::lock_guard<std::mutex> lk(m_mx); m_mods[h] = m; return m;
}
VkBlendFactor fator(Fator f) {
    switch (f) {
    case Fator::Zero: return VK_BLEND_FACTOR_ZERO; case Fator::Um: return VK_BLEND_FACTOR_ONE;
    case Fator::AlfaFonte: return VK_BLEND_FACTOR_SRC_ALPHA; case Fator::UmMenosAlfaFonte: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case Fator::AlfaDestino: return VK_BLEND_FACTOR_DST_ALPHA; case Fator::UmMenosAlfaDestino: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case Fator::Alfa1Fonte: return VK_BLEND_FACTOR_SRC1_ALPHA; case Fator::UmMenosAlfa1Fonte: return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
    case Fator::CorFonte: return VK_BLEND_FACTOR_SRC_COLOR; case Fator::CorDestino: return VK_BLEND_FACTOR_DST_COLOR;
    }
    return VK_BLEND_FACTOR_ONE;
}
VkBlendOp operacao(Operacao o) {
    switch (o) { case Operacao::Soma: return VK_BLEND_OP_ADD; case Operacao::Subtrai: return VK_BLEND_OP_SUBTRACT; case Operacao::SubtraiInverso: return VK_BLEND_OP_REVERSE_SUBTRACT;
                 case Operacao::Min: return VK_BLEND_OP_MIN; case Operacao::Max: return VK_BLEND_OP_MAX; }
    return VK_BLEND_OP_ADD;
}
VkCompareOp comparacao(Comparacao c) {
    switch (c) { case Comparacao::Nunca: return VK_COMPARE_OP_NEVER; case Comparacao::Sempre: return VK_COMPARE_OP_ALWAYS; case Comparacao::Menor: return VK_COMPARE_OP_LESS;
                 case Comparacao::MenorIgual: return VK_COMPARE_OP_LESS_OR_EQUAL; case Comparacao::Maior: return VK_COMPARE_OP_GREATER; case Comparacao::MaiorIgual: return VK_COMPARE_OP_GREATER_OR_EQUAL;
                 case Comparacao::Igual: return VK_COMPARE_OP_EQUAL; }
    return VK_COMPARE_OP_ALWAYS;
}
VkFormat formatoAtributo(FormatoAtributo f) {
    switch (f) { case FormatoAtributo::F1: return VK_FORMAT_R32_SFLOAT; case FormatoAtributo::F2: return VK_FORMAT_R32G32_SFLOAT; case FormatoAtributo::F3: return VK_FORMAT_R32G32B32_SFLOAT;
                 case FormatoAtributo::F4: return VK_FORMAT_R32G32B32A32_SFLOAT; case FormatoAtributo::U8x4: return VK_FORMAT_R8G8B8A8_UINT; case FormatoAtributo::U8x4Norm: return VK_FORMAT_R8G8B8A8_UNORM;
                 case FormatoAtributo::I16x4Norm: return VK_FORMAT_R16G16B16A16_SNORM; case FormatoAtributo::U32x4: return VK_FORMAT_R32G32B32A32_UINT; case FormatoAtributo::I32x4: return VK_FORMAT_R32G32B32A32_SINT;
                 case FormatoAtributo::U16x2: return VK_FORMAT_R16G16_UINT; }
    return VK_FORMAT_R32G32B32A32_SFLOAT;
}
struct EspVk { std::vector<VkSpecializationMapEntry> e; std::vector<uint32_t> v; VkSpecializationInfo i{};
    explicit EspVk(const std::vector<Especializacao> &s) {
        for (size_t k = 0; k < s.size(); ++k) { e.push_back({s[k].id, uint32_t(k * 4), 4}); v.push_back(s[k].valor); }
        i.mapEntryCount = uint32_t(e.size()); i.pMapEntries = e.data(); i.dataSize = v.size() * 4; i.pData = v.data(); } };

PipelineId DispositivoVk::criarPipeline(const PipelineGraficoDesc &d) {
    std::string erro; EspVk esp(d.especializacao);
    std::vector<VkPipelineShaderStageCreateInfo> st;
    for (const ShaderDesc &s : d.shaders) {
        VkShaderModule m = modulo(s, erro);
        if (!m) { std::fprintf(stderr, "[PX21-RHI-V80px] shader '%s' falhou: %s\n", s.nome, erro.substr(0, 400).c_str()); return 0; }
        const VkShaderStageFlagBits b = s.estagio == Estagio::Vertice ? VK_SHADER_STAGE_VERTEX_BIT : s.estagio == Estagio::Geometria ? VK_SHADER_STAGE_GEOMETRY_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        st.push_back({VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, b, m, "main", d.especializacao.empty() ? nullptr : &esp.i});
    }
    std::vector<VkVertexInputBindingDescription> vb; std::vector<VkVertexInputAttributeDescription> va;
    for (size_t k = 0; k < d.fluxos.size(); ++k) vb.push_back({uint32_t(k), d.fluxos[k].passo, d.fluxos[k].porInstancia ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX});
    for (const Atributo &a : d.atributos) va.push_back({a.local, a.fluxo, formatoAtributo(a.formato), a.deslocamento});
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = uint32_t(vb.size()); vi.pVertexBindingDescriptions = vb.data(); vi.vertexAttributeDescriptionCount = uint32_t(va.size()); vi.pVertexAttributeDescriptions = va.data();
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = d.prim == Prim::Triangulos ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST : d.prim == Prim::Faixa ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : d.prim == Prim::Linhas ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = 1; vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = d.descartaCostas ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE; rs.depthClampEnable = d.limitaProfundidade; rs.frontFace = VK_FRONT_FACE_CLOCKWISE; rs.lineWidth = 1.0f; // V80pz: a px21rhi fala em "frente = anti-horario" no NDC (y para cima); o Vulkan conta com y para baixo: anti-horario vira horario
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = d.testeProf || d.escreveProf; ds.depthWriteEnable = d.escreveProf; ds.depthCompareOp = d.testeProf ? comparacao(d.comparaProf) : VK_COMPARE_OP_ALWAYS;
    std::vector<VkPipelineColorBlendAttachmentState> ba(d.formatosCor.size());
    for (auto &b : ba) {
        b = {}; b.colorWriteMask = d.mascaraCor & 0xFu;
        if (d.mistura.liga) { b.blendEnable = VK_TRUE; b.colorBlendOp = operacao(d.mistura.op); b.srcColorBlendFactor = fator(d.mistura.src); b.dstColorBlendFactor = fator(d.mistura.dst);
                              b.alphaBlendOp = operacao(d.mistura.opA); b.srcAlphaBlendFactor = fator(d.mistura.srcA); b.dstAlphaBlendFactor = fator(d.mistura.dstA); }
    }
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cb.attachmentCount = uint32_t(ba.size()); cb.pAttachments = ba.data();
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dy.dynamicStateCount = 2; dy.pDynamicStates = dyn;
    std::vector<VkFormat> fc; for (Formato f : d.formatosCor) fc.push_back(vkFormato(f));
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; rci.colorAttachmentCount = uint32_t(fc.size()); rci.pColorAttachmentFormats = fc.data();
    rci.depthAttachmentFormat = d.temProfundidade ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_UNDEFINED;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; gp.pNext = &rci; gp.stageCount = uint32_t(st.size()); gp.pStages = st.data();
    gp.pVertexInputState = &vi; gp.pInputAssemblyState = &ia; gp.pViewportState = &vp; gp.pRasterizationState = &rs; gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds; gp.pColorBlendState = &cb; gp.pDynamicState = &dy; gp.layout = m_layout;
    PipeVk p;
    const auto t0 = std::chrono::steady_clock::now();
    if (vkCreateGraphicsPipelines(m_dev, m_cache, 1, &gp, nullptr, &p.p) != VK_SUCCESS) return 0;
    { // V80qd: tempo de cada pipeline criado (tranco no jogo se for longo)
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        static std::atomic<uint64_t> n{0}, lentos{0}; static std::atomic<double> total{0.0};
        ++n; total = total + ms; if (ms > 4.0) ++lentos;
    }
    const PipelineId id = m_proxPipe++;
    std::lock_guard<std::mutex> lk(m_mx); m_pipes[id] = p; return id;
}
PipelineId DispositivoVk::criarPipeline(const PipelineComputeDesc &d) {
    std::string erro; EspVk esp(d.especializacao);
    VkShaderModule m = modulo(d.shader, erro);
    if (!m) { std::fprintf(stderr, "[PX21-RHI-V80px] compute '%s' falhou: %s\n", d.nome, erro.substr(0, 400).c_str()); return 0; }
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", d.especializacao.empty() ? nullptr : &esp.i};
    ci.layout = m_layout;
    PipeVk p; p.ponto = VK_PIPELINE_BIND_POINT_COMPUTE;
    if (vkCreateComputePipelines(m_dev, m_cache, 1, &ci, nullptr, &p.p) != VK_SUCCESS) return 0;
    const PipelineId id = m_proxPipe++;
    std::lock_guard<std::mutex> lk(m_mx); m_pipes[id] = p; return id;
}

// ---- quadros ----
DispositivoVk::Fatia DispositivoVk::envio(VkDeviceSize n, VkDeviceSize alinh) {
    garantirQuadro();
    std::lock_guard<std::mutex> lk(m_mx);
    Quadro &q = m_q[m_qi];
    for (;; ++q.anelAtual) {
        if (q.anelAtual == q.aneis.size()) {
            Anel a; a.tam = std::max<VkDeviceSize>(n + alinh, q.aneis.empty() ? (8ull << 20) : q.aneis.back().tam * 2);
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = a.tam;
            bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                       VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
            VKR(vkCreateBuffer(m_dev, &bi, nullptr, &a.buf));
            VkMemoryRequirements mr; vkGetBufferMemoryRequirements(m_dev, a.buf, &mr);
            a.al = m_mem.alocar(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            VKR(vkBindBufferMemory(m_dev, a.buf, a.al.mem, a.al.ofs));
            q.aneis.push_back(a);
            BufVk bv; bv.buf = a.buf; bv.d.bytes = a.tam; // registro so para a Ligacao (a memoria e do anel)
            const BufferId id = m_proxBuf++; m_bufs[id] = bv; m_anelIds[a.buf] = id; q.aneis.back().id = id;
        }
        Anel &a = q.aneis[q.anelAtual];
        const VkDeviceSize o = (a.usado + alinh - 1) / alinh * alinh;
        if (o + n <= a.tam) { a.usado = o + n; return {a.buf, o, a.al.ptr + o, a.id}; }
    }
}
// V80rs/V81b: a primeira marca do quadro e a do fim
void ListaVk::marcaTempo(Trecho t) {
    if (!m_d.m_tempoGpu || m_compute) return;
    auto &q = m_d.m_q[m_d.m_qi];
    if (!q.consultasZeradas || q.nMarcas != (t == Trecho::Fim ? 1u : 0u)) return;
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, q.consultas, q.nMarcas++);
}
// V80rs: le o tempo do quadro que a placa terminou
void DispositivoVk::lerTempos(Quadro &q) {
    const uint32_t n = q.nMarcas;
    q.nMarcas = 0; q.consultasZeradas = false;
    if (n < 2) return;
    uint64_t t[kMarcas];
    if (vkGetQueryPoolResults(m_dev, q.consultas, 0, n, sizeof(uint64_t) * n, t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
    px21ritmo::placaTerminou(double((t[1] - t[0]) & m_mascaraTique) * m_nsPorTique * 1e-6); // V81b
}
// V80qv: esperas longas (> 20 ms; ate 16,7 ms e a espera normal do vsync) dentro do backend, com o nome de cada uma (para zerar as travadas nossas)
static void esperaLonga(const char *onde, std::chrono::steady_clock::time_point t0) {
    
}
void DispositivoVk::comecarQuadro(const QuadroDesc &) {
    if (m_aberto) return; // (as listas abrem o quadro sozinhas; chamar de novo nao zera o que ja foi gravado)
    Quadro &q = m_q[m_qi];
    { const auto t0 = std::chrono::steady_clock::now(); VKR(vkWaitForFences(m_dev, 1, &q.cerca, VK_TRUE, UINT64_MAX)); }
    if (m_tempoGpu) lerTempos(q); // V80rs: a cerca ja voltou (as consultas deste quadro estao prontas)
    std::lock_guard<std::mutex> lk(m_mx);
    for (auto &b : q.lixoBuf) destruirJa(b);
    for (auto &i : q.lixoImg) destruirJa(i);
    q.lixoBuf.clear(); q.lixoImg.clear();
    m_indicesLivres.insert(m_indicesLivres.end(), q.lixoIndices.begin(), q.lixoIndices.end()); q.lixoIndices.clear(); // V80qh
    for (auto &a : q.aneis) a.usado = 0;
    q.anelAtual = 0;
    for (auto &l : q.listas) { VKR(vkResetCommandPool(m_dev, l.second.first, 0)); l.second.second->aberta = false; }
    if (q.poolCompute) { VKR(vkResetCommandPool(m_dev, q.poolCompute, 0)); q.compute->aberta = false; }
    m_aberto = true;
}
Lista &DispositivoVk::lista() { return listaDe(std::this_thread::get_id()); }
Lista &DispositivoVk::listaDe(std::thread::id tid) {
    garantirQuadro();
    std::unique_lock<std::mutex> lk(m_mx);
    Quadro &q = m_q[m_qi];
    for (auto &l : q.listas) if (l.first == tid) { ListaVk &L = *l.second.second; if (!L.aberta) { lk.unlock(); L.comecar(l.second.first); } return L; }
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; pci.queueFamilyIndex = m_famG;
    VkCommandPool pool; VKR(vkCreateCommandPool(m_dev, &pci, nullptr, &pool));
    q.listas.emplace_back(tid, std::make_pair(pool, std::make_unique<ListaVk>(*this, false)));
    ListaVk &L = *q.listas.back().second.second;
    lk.unlock(); L.comecar(pool); return L;
}
Lista &DispositivoVk::listaCompute() {
    if (m_famC == ~0u) return lista();
    garantirQuadro();
    std::unique_lock<std::mutex> lk(m_mx);
    Quadro &q = m_q[m_qi];
    if (!q.poolCompute) {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; pci.queueFamilyIndex = m_famC;
        VKR(vkCreateCommandPool(m_dev, &pci, nullptr, &q.poolCompute)); q.compute = std::make_unique<ListaVk>(*this, true);
    }
    ListaVk &L = *q.compute; lk.unlock();
    if (!L.aberta) L.comecar(q.poolCompute);
    return L;
}
void DispositivoVk::enviarQuadro(VkSemaphore esperarAquisicao, VkSemaphore sinalizarPronta, uint32_t nMais, const VkSemaphore *esperarMais, const VkSemaphore *prontasMais) {
    std::lock_guard<std::recursive_mutex> filaV80zl(m_filaMx);
    Quadro &q = m_q[m_qi];
    bool computeEnviado = false;
    if (q.compute && q.compute->aberta) {
        VKR(vkEndCommandBuffer(q.compute->cb)); q.compute->aberta = false;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount = 1; si.pCommandBuffers = &q.compute->cb; si.signalSemaphoreCount = 1; si.pSignalSemaphores = &q.computePronto;
        VKR(vkQueueSubmit(m_filaC, 1, &si, VK_NULL_HANDLE)); computeEnviado = true;
    }
    std::vector<VkCommandBuffer> cbs;
    for (auto &l : q.listas) { ListaVk &L = *l.second.second; if (!L.aberta) continue; L.fecharPasse(); if (m_tempoGpu) L.marcaTempo(Trecho::Fim); VKR(vkEndCommandBuffer(L.cb)); L.aberta = false; cbs.push_back(L.cb); }
    std::vector<VkSemaphore> esp; std::vector<VkPipelineStageFlags> etp;
    if (computeEnviado) { esp.push_back(q.computePronto); etp.push_back(VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT); }
    if (esperarAquisicao) { esp.push_back(esperarAquisicao); etp.push_back(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT); }
    for (uint32_t k = 0; k < nMais; ++k) { esp.push_back(esperarMais[k]); etp.push_back(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT); } // V80zl
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount = uint32_t(cbs.size()); si.pCommandBuffers = cbs.data();
    si.waitSemaphoreCount = uint32_t(esp.size()); si.pWaitSemaphores = esp.data(); si.pWaitDstStageMask = etp.data();
    VkSemaphore avisos[4] = {sinalizarPronta}; for (uint32_t k = 0; k < nMais; ++k) avisos[k + 1u] = prontasMais[k];
    if (sinalizarPronta) { si.signalSemaphoreCount = 1u + nMais; si.pSignalSemaphores = avisos; }
    VkLatencySubmissionPresentIdNV idRx{VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV}; if (m_rxLigado && sinalizarPronta && m_rxQuadro) { idRx.presentID = m_rxQuadro; si.pNext = &idRx; } // V80zm: Reflex
    VKR(vkResetFences(m_dev, 1, &q.cerca));
    VKR(vkQueueSubmit(m_filaG, 1, &si, q.cerca));
    m_qi = (m_qi + 1) % kQuadros;
    m_aberto = false;
}
void DispositivoVk::lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) {
    out.assign(size_t(r.w) * r.h, 0u);
    ImgVk *im = img(i); if (!im || !r.w || !r.h) return;
    ListaVk &L = static_cast<ListaVk &>(listaOrdenada()); // V80zi
    L.fecharPasse();
    auto f = envio(VkDeviceSize(r.w) * r.h * 4u, 16);
    L.transicao(*im, Est::CopiaDe);
    VkBufferImageCopy c{}; c.bufferOffset = f.ofs; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageOffset = {r.x, r.y, 0}; c.imageExtent = {r.w, r.h, 1};
    vkCmdCopyImageToBuffer(L.cb, im->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, f.buf, 1, &c);
    const uint32_t enviado = m_qi;
    enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE);
    VKR(vkWaitForFences(m_dev, 1, &m_q[enviado].cerca, VK_TRUE, UINT64_MAX));
    std::memcpy(out.data(), f.ptr, out.size() * 4u);
}

// ---- apresentacao ----
bool DispositivoVk::criarSwapchain() {
    VkSurfaceCapabilitiesKHR cap; VKR(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_pd, m_sup, &cap));
    uint32_t nf = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(m_pd, m_sup, &nf, nullptr);
    std::vector<VkSurfaceFormatKHR> fs(nf); vkGetPhysicalDeviceSurfaceFormatsKHR(m_pd, m_sup, &nf, fs.data());
    VkSurfaceFormatKHR f = fs.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR} : fs[0];
    for (auto &x : fs) if ((x.format == VK_FORMAT_B8G8R8A8_UNORM || x.format == VK_FORMAT_R8G8B8A8_UNORM) && x.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { f = x; break; }
    // V80rk: VSync do menu do jogo VALE NA HORA (apresentar() recria a swapchain quando muda). Ligado = FIFO (todo driver tem);
    // desligado = IMMEDIATE (sem esperar o monitor), ou MAILBOX se o driver nao tiver o IMMEDIATE.
    m_vsyncAtual = px21menu::vsync();
    VkPresentModeKHR modo = VK_PRESENT_MODE_FIFO_KHR;
    if (!m_vsyncAtual) {
        uint32_t nm = 0; vkGetPhysicalDeviceSurfacePresentModesKHR(m_pd, m_sup, &nm, nullptr);
        std::vector<VkPresentModeKHR> ms(nm); vkGetPhysicalDeviceSurfacePresentModesKHR(m_pd, m_sup, &nm, ms.data());
        for (auto x : ms) if (x == VK_PRESENT_MODE_MAILBOX_KHR) modo = x;
        for (auto x : ms) if (x == VK_PRESENT_MODE_IMMEDIATE_KHR) modo = x;
    }
    // V80qi: FIFO (vsync de verdade), como a troca do OpenGL: cada apresentacao presa a uma atualizacao do monitor. O MAILBOX saiu: ele
    // soltava as imagens de 30/s fora do compasso (2,2,1,3... = movimento "bebado").
    int w = 0, h = 0; px21janela::tamanhoVulkan(w, h);
    VkExtent2D ext = cap.currentExtent; if (ext.width == 0xFFFFFFFFu) ext = {uint32_t(std::max(1, w)), uint32_t(std::max(1, h))};
    if (!ext.width || !ext.height) return false;
    m_scMais = m_fgTela; const bool rxQuer = reflexQuer(); /* V80zm */ uint32_t n = std::max(cap.minImageCount + 1, 3u) + m_scMais; if (cap.maxImageCount) n = std::min(n, cap.maxImageCount);
    VkSwapchainCreateInfoKHR si{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR}; si.surface = m_sup; si.minImageCount = n; si.imageFormat = f.format; si.imageColorSpace = f.colorSpace;
    si.imageExtent = ext; si.imageArrayLayers = 1; si.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    si.preTransform = cap.currentTransform; si.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; si.presentMode = modo; si.clipped = VK_TRUE; si.oldSwapchain = m_sc;
    VkSwapchainLatencyCreateInfoNV rxC{VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV}; rxC.latencyModeEnable = VK_TRUE; if (rxQuer) si.pNext = &rxC; // V80zm
    std::lock_guard<std::mutex> rxLk(m_rxMx); m_rxLigado = false; // a thread do jogo pode estar esperando nela
    VkSwapchainKHR novo; if (vkCreateSwapchainKHR(m_dev, &si, nullptr, &novo) != VK_SUCCESS) return false;
    destruirSwapchain(); m_sc = novo; m_scFmt = f.format; m_scTam = ext;
    if (rxQuer) { VkLatencySleepModeInfoNV md{VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV}; md.lowLatencyMode = VK_TRUE; const VkResult rr = m_rxModo(m_dev, m_sc, &md); m_rxLigado = rr == VK_SUCCESS; if (!m_rxLigado) m_rxTem = false; /* recusou: nao tenta a cada quadro */ m_rxMostrado = 0; std::fprintf(stderr, "[PX21-REFLEX-V80zm] %s\n", m_rxLigado ? "ligado" : "o driver recusou"); }
    uint32_t ni = 0; vkGetSwapchainImagesKHR(m_dev, m_sc, &ni, nullptr); m_scImgs.resize(ni); vkGetSwapchainImagesKHR(m_dev, m_sc, &ni, m_scImgs.data());
    for (VkImage im : m_scImgs) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = im; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = m_scFmt; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageView v; VKR(vkCreateImageView(m_dev, &vi, nullptr, &v)); m_scViews.push_back(v);
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore s; VKR(vkCreateSemaphore(m_dev, &sci, nullptr, &s)); m_scProntas.push_back(s);
    }
    if (m_pipeApresId) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_pipes.find(m_pipeApresId); if (it != m_pipes.end()) { vkDestroyPipeline(m_dev, it->second.p, nullptr); esquecerV81s(); m_pipes.erase(it); } m_pipeApres = VK_NULL_HANDLE; m_pipeApresId = 0; }
    return true;
}
// V80xi: thread do olho da tela
void DispositivoVk::olhar() {
    using R = std::chrono::steady_clock; R::time_point ant{}; uint64_t antId = 0; double per = 1000.0 / 60.0;
    uint64_t vistas = 0; double s1 = 0, s2 = 0, e1 = 0, eMin = 1e9, eMax = 0; uint64_t ns = 0;
    for (;;) {
        Entrega e; { std::unique_lock<std::mutex> lk(m_olhoMx); m_olhoCv.wait(lk, [&] { return m_olhoFim || !m_olhoFila.empty(); }); if (m_olhoFim) return; e = m_olhoFila.front(); m_olhoFila.pop_front(); }
        VkResult r = VK_TIMEOUT;
        { std::lock_guard<std::mutex> sc(m_olhoScMx); // a swapchain nao e destruida durante a espera
          for (int k = 0; k < 10 && r == VK_TIMEOUT && !m_olhoTroca.load(); ++k) r = m_sc ? m_esperarApres(m_dev, m_sc, e.id, 20000000ull) : VK_ERROR_OUT_OF_DATE_KHR; }
        const auto t = R::now(); if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { { std::lock_guard<std::mutex> lk(m_vistoMx); m_vistoId = std::max(m_vistoId, e.id); } m_vistoCv.notify_all(); /* V80yl */ antId = 0; if (m_olhoTroca.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1)); continue; }
        const double espera = std::chrono::duration<double, std::milli>(t - e.t).count();
        if (antId && e.id == antId + 1) {
            const double d = std::chrono::duration<double, std::milli>(t - ant).count(); ++vistas;
            if (d <= per * 1.5 && d >= per * 0.5) { per += (d - per) * 0.002; s1 += d; s2 += d * d; ++ns; }
            e1 += espera; eMin = std::min(eMin, espera); eMax = std::max(eMax, espera);
            px21ritmo::telaMostrou(px21reserva::apareceu(espera, per, d > per * 1.5), per); px21reserva::refinar(espera, per, d > per * 1.5); /* V81j */ // V81h: imagem de reserva nas cenas pesadas
        }
        ant = t; antId = e.id;
        { std::lock_guard<std::mutex> lk(m_vistoMx); m_vistoId = std::max(m_vistoId, e.id); } m_vistoCv.notify_all(); // V80yl
        if (vistas && vistas % 600u == 0u && ns) { 
            s1 = s2 = e1 = eMax = 0; eMin = 1e9; ns = 0; }
    }
}
void DispositivoVk::destruirSwapchain() {
    m_olhoTroca = true; std::lock_guard<std::mutex> olhoSc(m_olhoScMx); { std::lock_guard<std::mutex> lk(m_olhoMx); m_olhoFila.clear(); } m_olhoTroca = false; // V80xi
    { std::lock_guard<std::mutex> lk(m_vistoMx); m_vistoId = m_apresId; } m_vistoCv.notify_all(); // V80yl: o que estava na fila nao sera visto
    for (auto v : m_scViews) vkDestroyImageView(m_dev, v, nullptr);
    for (auto s : m_scProntas) vkDestroySemaphore(m_dev, s, nullptr);
    m_scViews.clear(); m_scProntas.clear(); m_scImgs.clear();
    if (m_sc) vkDestroySwapchainKHR(m_dev, m_sc, nullptr);
    m_sc = VK_NULL_HANDLE;
}
void DispositivoVk::enviarSemMostrar() { static_cast<ListaVk &>(listaOrdenada()).fecharPasse(); enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE); } // V80xh
// PX21 V80zi: a apresentacao, a leitura e as fotos gravam na MESMA lista dos desenhos (listaOrdenada). Antes usavam lista() (uma por thread): o
// quadro tinha duas listas, enviadas na ordem em que nasceram, e num dos 3 quadros em voo a ordem era a inversa: a tela lia a imagem ANTES do
// desenho (imagem anterior; com a imagem do FSR recem-criada, blocos trocados com pontos coloridos).
void DispositivoVk::apresentar(ImagemId origem, const Retangulo &area, Escala escala) {
    // V80ro: FSR 1 e feito antes, no Gravador (px21_fsr1.h); aqui a imagem pronta vai 1:1 para a tela
    ListaVk &L = static_cast<ListaVk &>(listaOrdenada()); // V80zi
    L.fecharPasse();
    entregarPendente(); std::lock_guard<std::recursive_mutex> filaV80zl(m_filaMx); // V80zl: o verdadeiro anterior sai antes; dai em diante a tela e so desta thread
    m_fgTela = px21menu::geracaoAtiva() ? (uint32_t(px21menu::geracaoMultiplo())) - 1u : 0u;
    ImgVk *src = img(origem);
    if (!m_sc || !src) { enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE); return; }
    int ww = 0, wh = 0; px21janela::tamanhoVulkan(ww, wh);
    if ((ww > 0 && wh > 0 && (uint32_t(ww) != m_scTam.width || uint32_t(wh) != m_scTam.height)) || px21menu::vsync() != m_vsyncAtual || m_fgTela != m_scMais || reflexQuer() != m_rxLigado || m_scRefazer.exchange(false)) { vkDeviceWaitIdle(m_dev); criarSwapchain(); } // V80rk: VSync na hora
    Quadro &q = m_q[m_qi];
    uint32_t idx = 0;
    // V80qz (travadas): depois de um quadro pesado o jogo recupera entregando 2 imagens seguidas; com as imagens da swapchain todas na
    // fila da tela (FIFO), a aquisicao bloqueava a thread de gravacao um vsync inteiro (20-25 ms), a fila lotava e o JOGO parava de novo
    // (uma travada puxando outra). Agora pede sem esperar; sem imagem livre, a tela ja tem uma imagem mais nova na fila, e so a
    // APRESENTACAO desta sobra e descartada (o quadro e enviado normalmente; a proxima imagem nova aparece no vsync seguinte).
    // Teste ceu_roxo (01/12/2026): travadas 13 -> 6, batidas atrasadas 7 -> 0, 43 sobras descartadas em 10 min. Padrao;
    // PX21_APRES_SEM_ESPERA=0 volta a esperar.
    const auto tAq = std::chrono::steady_clock::now();
    VkResult r = vkAcquireNextImageKHR(m_dev, m_sc, 0u , q.adquirida, VK_NULL_HANDLE, &idx);
    if ((r == VK_TIMEOUT || r == VK_NOT_READY)) {   enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE); return; }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { enviarQuadro(VK_NULL_HANDLE, VK_NULL_HANDLE); vkDeviceWaitIdle(m_dev); criarSwapchain(); return; }
    // V80zl: quadro do meio. So quando a tela tem lugar para ele (monitor com pelo menos ~o dobro dos quadros do jogo) e ha uma 2a imagem livre
    uint32_t idxs[4] = {idx, 0, 0, 0}, mais = 0, prontos = 0; double intervalo = 0.0; // V80zm: mais = imagens da tela alem da primeira
    if (m_fgPedido) {
        const auto ag = std::chrono::steady_clock::now(); const double d = std::chrono::duration<double, std::milli>(ag - m_fgUlt).count(); m_fgUlt = ag;
        if (d < 100.0) m_fgInt = m_fgInt > 0.0 ? m_fgInt * 0.9 + d * 0.1 : d;
        const int hz = px21menu::hzMonitor(); intervalo = m_fgInt; uint32_t quantos = m_fgInt > 0.0 ? m_fgTela : 0u; while (quantos && m_vsyncAtual && hz > 0 && m_fgInt * double(hz) <= 850.0 * double(quantos + 1u)) --quantos; const bool cabe = quantos > 0u; // V80zm: so os que a tela tem tempo de mostrar
        if (!cabe) { ++m_fgSemEspaco; m_fgPedido = false; }
        else if ((prontos = gravarIntermediario(origem, quantos)) != 0u) {
            while (mais < prontos) { const VkResult r2 = vkAcquireNextImageKHR(m_dev, m_sc, 0u, q.adquiridaMais[mais], VK_NULL_HANDLE, &idxs[mais + 1u]); if (r2 != VK_SUCCESS && r2 != VK_SUBOPTIMAL_KHR) break; ++mais; }
            m_fgFeitos += mais; m_fgSemVaga += prontos - mais;
            if (const uint64_t t = m_fgFeitos + m_fgSemVaga; t / 300u != (t - prontos) / 300u || t == prontos) // V80zl: conta durante o jogo (o encerramento rapido nao passa pelo destrutor)
                ; }
    }
    if (!m_pipeApres) {
        PipelineGraficoDesc d; d.nome = "apresentar";
        d.shaders.push_back({Estagio::Vertice, "#version 450\nlayout(location = 0) out vec2 vUv;\n"
                             "void main() { vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); vUv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n", {}, "apresentar_v"});
        d.shaders.push_back({Estagio::Pixel, "#version 450\n#extension GL_EXT_nonuniform_qualifier : require\nlayout(location = 0) in vec2 vUv;\nlayout(location = 0) out vec4 oColor;\n"
                             "layout(set = 0, binding = 0) uniform sampler2D uTex[];\n"
                             "layout(push_constant) uniform P { vec4 area; vec2 tam; uint tex; } p;\n"
                             "void main() { oColor = vec4(texture(uTex[nonuniformEXT(p.tex)], (p.area.xy + vUv * p.area.zw) / p.tam).rgb, 1.0); }\n", {}, "apresentar_p"});
        d.formatosCor.push_back(m_scFmt == VK_FORMAT_R8G8B8A8_UNORM ? Formato::RGBA8 : Formato::BGRA8);
        const PipelineId id = criarPipeline(d);
        if (PipeVk *p = pipe(id)) { m_pipeApres = p->p; m_pipeApresId = id; }
    }
    L.transicao(*src, Est::Leitura);
    const auto pintar = [&](uint32_t idx, ImagemId qual) { // V80zl: a mesma pintura para o quadro gerado e para o verdadeiro
    const TexturaIndice ti = indiceTextura(qual, Amostragem{Filtro::Linear, Borda::Prende, Borda::Prende});
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = m_scImgs[idx]; b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(L.cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkRenderingAttachmentInfo ac{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; ac.imageView = m_scViews[idx]; ac.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ac.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ac.storeOp = VK_ATTACHMENT_STORE_OP_STORE; ac.clearValue.color = {{0.0f, 0.0f, 0.0f, 1.0f}};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea = {{0, 0}, m_scTam}; ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ac;
    vkCmdBeginRendering(L.cb, &ri);
    const float sw = float(std::max(1u, area.w)), sh = float(std::max(1u, area.h)), W = float(m_scTam.width), H = float(m_scTam.height);
    uint32_t owXj = 0, ohXj = 0; px21menu::tamanhoImagem(float(W), float(H), sw, sh, owXj, ohXj); float dw = float(owXj), dh = float(ohXj); // V80xj: conta unica, em pixels inteiros
    (void)escala; // V80yu: a imagem pronta (FSR 1) ja tem o tamanho do encaixe: igual = 1:1; tela 1 linha maior/menor = encaixa (antes andava 1 px)
    VkViewport v{std::floor((W - dw) * 0.5f), std::floor((H - dh) * 0.5f), dw, dh, 0.0f, 1.0f}; VkRect2D sc{{0, 0}, m_scTam};
    if (m_pipeApres) {
        vkCmdBindPipeline(L.cb, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeApres); vkCmdSetViewport(L.cb, 0, 1, &v); vkCmdSetScissor(L.cb, 0, 1, &sc);
        struct { float area[4]; float tam[2]; uint32_t tex; uint32_t pad; } pc{{float(area.x), float(area.y), sw, sh}, {float(src->d.largura), float(src->d.altura)}, ti, 0};
        vkCmdPushConstants(L.cb, m_layout, VK_SHADER_STAGE_ALL, 0, sizeof pc, &pc);
        vkCmdDraw(L.cb, 3, 1, 0, 0);
    }
    vkCmdEndRendering(L.cb);
    b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; b.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.dstAccessMask = 0; b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkCmdPipelineBarrier(L.cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }; // pintar
    for (uint32_t k = 0; k < mais; ++k) pintar(idxs[k], m_fgSai[(2u * (k + 1u) * (prontos + 1u) + mais + 1u) / (2u * (mais + 1u)) - 1u]); // V80zm: faltando vaga na tela, os mais bem espalhados
    pintar(idxs[mais], origem);
    VkSemaphore prontasMais[3]{}; for (uint32_t k = 0; k < mais; ++k) prontasMais[k] = m_scProntas[idxs[k + 1u]];
    marcar(VK_LATENCY_MARKER_RENDERSUBMIT_START_NV, m_rxQuadro); enviarQuadro(q.adquirida, m_scProntas[idx], mais, q.adquiridaMais, prontasMais); marcar(VK_LATENCY_MARKER_RENDERSUBMIT_END_NV, m_rxQuadro);
    if (mais || m_rxLigado) { // o primeiro gerado vai ja; os outros e o verdadeiro, em partes iguais do intervalo. Com VSync e o monitor no multiplo certo a propria fila da tela espaca todos
        if (!m_ritmoTh.joinable()) m_ritmoTh = std::thread([this] { ritmar(); });
        const int hz = px21menu::hzMonitor(); entregar(idxs[0], mais == 0u); const auto ja = std::chrono::steady_clock::now();
        const bool fila = m_vsyncAtual && hz > 0 && intervalo * double(hz) < 1300.0 * double(mais + 1u);
        for (uint32_t k = 1; k <= mais; ++k) { if (fila) entregar(idxs[k], k == mais); else m_pend.push_back({idxs[k], ja + std::chrono::microseconds(int64_t(intervalo * 1000.0 * double(k) / double(mais + 1u))), k == mais}); }
        if (!m_pend.empty()) m_ritmoCv.notify_all();
        return;
    }
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &m_scProntas[idx];
    pi.swapchainCount = 1; pi.pSwapchains = &m_sc; pi.pImageIndices = &idx;
    VkPresentIdKHR pid{VK_STRUCTURE_TYPE_PRESENT_ID_KHR}; const uint64_t idOlho = m_esperarApres ? ++m_apresId : 0u; // V80xi
    if (idOlho) { pid.swapchainCount = 1; pid.pPresentIds = &idOlho; pi.pNext = &pid; }
    if (idOlho > 1 && m_vsyncAtual) { // V80yl: a imagem anterior ja apareceu? (no maximo uma esperando a tela)
        std::unique_lock<std::mutex> lk(m_vistoMx);
        const uint64_t podeV81h = 1u + px21reserva::aMais(); // V81h: com a cena pesada, mais uma de reserva
        if (m_vistoId + podeV81h < idOlho) {
            const auto t0 = std::chrono::steady_clock::now();
            m_vistoCv.wait_for(lk, std::chrono::milliseconds(20), [&] { return m_vistoId + podeV81h >= idOlho; });
             m_filaEsperaMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
    }
    const auto tEntrega = std::chrono::steady_clock::now();
    { const auto tPr = std::chrono::steady_clock::now(); r = vkQueuePresentKHR(m_filaG, &pi); esperaLonga("entrega da imagem (present)", tPr); }
    if (idOlho && (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)) { { std::lock_guard<std::mutex> lk(m_olhoMx); m_olhoFila.push_back({idOlho, tEntrega}); } m_olhoCv.notify_one(); } // V80xi
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) { vkDeviceWaitIdle(m_dev); criarSwapchain(); }
}

} // namespace

std::unique_ptr<Dispositivo> criarVulkan(std::string &motivo, bool comJanela) {
    auto d = std::make_unique<DispositivoVk>();
    if (!d->iniciar(motivo, comJanela)) return nullptr;
    return d;
}

// PX21 V80ui: ha uma placa que o jogo aceita? Mesmos requisitos de DispositivoVk::iniciar, sem criar janela nem dispositivo.
// Placa simulada pelo processador (lavapipe) nao conta: o OpenGL e a escolha melhor nesse caso.
bool testarVulkan(std::string &motivo) {
    if (!vkAbrirBiblioteca()) { motivo = "biblioteca ausente"; return false; }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ci.pApplicationInfo = &app;
    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ci, nullptr, &inst) != VK_SUCCESS) { motivo = "sem driver"; return false; }
    if (vkCarregarFuncoes(inst)) { motivo = "driver incompleto"; if (vkDestroyInstance) vkDestroyInstance(inst, nullptr); return false; }
    uint32_t n = 0; vkEnumeratePhysicalDevices(inst, &n, nullptr);
    std::vector<VkPhysicalDevice> ps(n); vkEnumeratePhysicalDevices(inst, &n, ps.data());
    bool ok = false;
    for (VkPhysicalDevice p : ps) {
        VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(p, &pr);
        if (pr.apiVersion < VK_API_VERSION_1_3 || pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) continue;
        uint32_t ne = 0; vkEnumerateDeviceExtensionProperties(p, nullptr, &ne, nullptr);
        std::vector<VkExtensionProperties> ex(ne); vkEnumerateDeviceExtensionProperties(p, nullptr, &ne, ex.data());
        bool pu = false, sw = false;
        for (auto &e : ex) { pu |= !std::strcmp(e.extensionName, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME); sw |= !std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME); }
        VkPhysicalDeviceVulkan12Features t{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; f2.pNext = &t; vkGetPhysicalDeviceFeatures2(p, &f2);
        uint32_t nf = 0; vkGetPhysicalDeviceQueueFamilyProperties(p, &nf, nullptr);
        std::vector<VkQueueFamilyProperties> fs(nf); vkGetPhysicalDeviceQueueFamilyProperties(p, &nf, fs.data());
        bool fila = false; for (auto &q : fs) fila |= (q.queueFlags & VK_QUEUE_GRAPHICS_BIT) && (q.queueFlags & VK_QUEUE_COMPUTE_BIT);
        if (pu && sw && fila && t.descriptorIndexing && t.shaderSampledImageArrayNonUniformIndexing && t.descriptorBindingSampledImageUpdateAfterBind && t.descriptorBindingPartiallyBound && t.runtimeDescriptorArray) { ok = true; break; }
    }
    vkDestroyInstance(inst, nullptr);
    if (!ok) motivo = "nenhuma placa com Vulkan 1.3 completo";
    return ok;
}

} // namespace px21rhi

#endif

