// PX21 V80qt (etapa 9b): BACKEND METAL DA INTERFACE NOVA (px21rhi) — Mac, iPhone e iPad (a Apple nao tem Vulkan; MoltenVK seria uma
// camada de traducao, fora da regra "direto"). Integrado no codigo; so compila no Mac/iOS (CMake: if(APPLE)); o teste de verdade e na
// etapa 20, num Mac. Modelo:
//  - 3 quadros em voo (semaforo), memoria do quadro num MTLBuffer compartilhado (memoria unificada da Apple: sem copia);
//  - shaders: corpo do contrato -> SPIR-V (shaderc) -> MSL (SPIRV-Cross) -> MTLLibrary; constantes de especializacao = function constants;
//  - ligacoes: texturas dos slots 0..3 (texture/sampler 0..3), constantes empurradas = setBytes no buffer 7, bloco = buffer 0,
//    armazenamento = buffers 1 e 2, fluxos de vertices = buffers 20 e 21;
//  - sem geometry shader no Metal: capacidades().geometria = falso -> os modelos F5 usam o recorte de hardware (distancias aos planos);
//  - o Metal rastreia os perigos sozinho (sem barreiras manuais); passes = MTLRenderPassDescriptor; copias = blit encoder;
//  - Y como no D3D (o NDC +1 e o topo): o ultimo estagio antes do raster inverte o Y; profundidade presa = depthClipMode Clamp.
#if defined(__APPLE__)
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_menu.h" // V80rl
#include "runtime/reescrita/px21_janela.h"
#include "px21_metalfx.h" // V80zp
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <SDL.h>
#include <SDL_metal.h>
#include <shaderc/shaderc.h>
#include <spirv_cross/spirv_cross_c.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath> // V80ro
#include <condition_variable>
#include <deque>
#include <memory>
#include <thread>
#include <vector>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <unordered_map>


namespace px21rhi {
namespace {

constexpr int kQuadros = 3;
constexpr uint64_t kAnel = 32ull << 20;

MTLPixelFormat mtlFormato(Formato f) {
    switch (f) { case Formato::RGBA8: return MTLPixelFormatRGBA8Unorm; case Formato::BGRA8: return MTLPixelFormatBGRA8Unorm; case Formato::D32F: return MTLPixelFormatDepth32Float;
                 case Formato::RG16F: return MTLPixelFormatRG16Float; case Formato::RGBA16F: return MTLPixelFormatRGBA16Float; case Formato::R32U: return MTLPixelFormatR32Uint; case Formato::BC7: if (@available(macOS 10.11, iOS 16.4, *)) return MTLPixelFormatBC7_RGBAUnorm; break; /* V80zs (so com capacidades.bc7) */ }
    return MTLPixelFormatRGBA8Unorm;
}
MTLBlendFactor mtlFator(Fator f) {
    switch (f) { case Fator::Zero: return MTLBlendFactorZero; case Fator::Um: return MTLBlendFactorOne; case Fator::AlfaFonte: return MTLBlendFactorSourceAlpha;
                 case Fator::UmMenosAlfaFonte: return MTLBlendFactorOneMinusSourceAlpha; case Fator::AlfaDestino: return MTLBlendFactorDestinationAlpha;
                 case Fator::UmMenosAlfaDestino: return MTLBlendFactorOneMinusDestinationAlpha; case Fator::Alfa1Fonte: return MTLBlendFactorSource1Alpha;
                 case Fator::UmMenosAlfa1Fonte: return MTLBlendFactorOneMinusSource1Alpha; case Fator::CorFonte: return MTLBlendFactorSourceColor; case Fator::CorDestino: return MTLBlendFactorDestinationColor; }
    return MTLBlendFactorOne;
}
MTLBlendOperation mtlOp(Operacao o) {
    switch (o) { case Operacao::Soma: return MTLBlendOperationAdd; case Operacao::Subtrai: return MTLBlendOperationSubtract; case Operacao::SubtraiInverso: return MTLBlendOperationReverseSubtract;
                 case Operacao::Min: return MTLBlendOperationMin; case Operacao::Max: return MTLBlendOperationMax; }
    return MTLBlendOperationAdd;
}
MTLCompareFunction mtlCmp(Comparacao c) {
    switch (c) { case Comparacao::Nunca: return MTLCompareFunctionNever; case Comparacao::Sempre: return MTLCompareFunctionAlways; case Comparacao::Menor: return MTLCompareFunctionLess;
                 case Comparacao::MenorIgual: return MTLCompareFunctionLessEqual; case Comparacao::Maior: return MTLCompareFunctionGreater;
                 case Comparacao::MaiorIgual: return MTLCompareFunctionGreaterEqual; case Comparacao::Igual: return MTLCompareFunctionEqual; }
    return MTLCompareFunctionAlways;
}
MTLVertexFormat mtlAtributo(FormatoAtributo f) {
    switch (f) { case FormatoAtributo::F1: return MTLVertexFormatFloat; case FormatoAtributo::F2: return MTLVertexFormatFloat2; case FormatoAtributo::F3: return MTLVertexFormatFloat3;
                 case FormatoAtributo::F4: return MTLVertexFormatFloat4; case FormatoAtributo::U8x4: return MTLVertexFormatUChar4; case FormatoAtributo::U8x4Norm: return MTLVertexFormatUChar4Normalized;
                 case FormatoAtributo::I16x4Norm: return MTLVertexFormatShort4Normalized; case FormatoAtributo::U32x4: return MTLVertexFormatUInt4; case FormatoAtributo::I32x4: return MTLVertexFormatInt4;
                 case FormatoAtributo::U16x2: return MTLVertexFormatUShort2; }
    return MTLVertexFormatFloat4;
}

// cabecalho do Metal para o contrato (vai ao SPIR-V e o SPIRV-Cross faz o MSL)
std::string cabecalhoMetal() {
    return "#version 450\n"
           "layout(set = 0, binding = 0) uniform sampler2D px21Slot0;\nlayout(set = 0, binding = 1) uniform sampler2D px21Slot1;\n"
           "layout(set = 0, binding = 2) uniform sampler2D px21Slot2;\nlayout(set = 0, binding = 3) uniform sampler2D px21Slot3;\n"
           "#define PX21_TEXTURA(k) px21Slot##k\n#define PX21_LAYOUT_CONSTANTES layout(push_constant)\n"
           "#define PX21_LAYOUT_BLOCO layout(std140, set = 1, binding = 0)\n#define PX21_LAYOUT_ARMAZ(n) layout(std430, set = 1, binding = n)\n"
           "#define PX21_ARMAZ_SO_LEITURA readonly buffer\n#define PX21_N_DESENHOS\n#define PX21_N_LOTES\n"
           "#define PX21_VARYING(l, c) layout(location = l * 4 + c)\n#define PX21_VERTICE gl_VertexIndex\n#define PX21_INSTANCIA gl_InstanceIndex\n";
}
// corpo -> MSL (com as ligacoes fixas acima); inverterY no ultimo estagio antes do raster
std::string paraMsl(const std::string &corpo, Estagio e, bool inverterY, std::string &erro) {
    const std::string fonte = corpo.rfind("#version", 0) == 0 ? corpo : cabecalhoMetal() + corpo;
    shaderc_compiler_t c = shaderc_compiler_initialize(); shaderc_compile_options_t o = shaderc_compile_options_initialize();
    shaderc_compile_options_set_target_env(o, shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_1);
    shaderc_compile_options_set_optimization_level(o, shaderc_optimization_level_performance);
    const shaderc_shader_kind k = e == Estagio::Vertice ? shaderc_vertex_shader : e == Estagio::Pixel ? shaderc_fragment_shader : shaderc_compute_shader;
    shaderc_compilation_result_t r = shaderc_compile_into_spv(c, fonte.data(), fonte.size(), k, "px21", "main", o);
    std::string msl;
    if (shaderc_result_get_compilation_status(r) != shaderc_compilation_status_success) erro = shaderc_result_get_error_message(r);
    else {
        spvc_context ctx = nullptr; spvc_context_create(&ctx); spvc_parsed_ir ir = nullptr; spvc_compiler comp = nullptr; spvc_compiler_options op = nullptr;
        if (spvc_context_parse_spirv(ctx, reinterpret_cast<const SpvId *>(shaderc_result_get_bytes(r)), shaderc_result_get_length(r) / 4, &ir) == SPVC_SUCCESS &&
            spvc_context_create_compiler(ctx, SPVC_BACKEND_MSL, ir, SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &comp) == SPVC_SUCCESS) {
            spvc_compiler_create_compiler_options(comp, &op);
            spvc_compiler_options_set_uint(op, SPVC_COMPILER_OPTION_MSL_VERSION, SPVC_MAKE_MSL_VERSION(2, 1, 0));
            spvc_compiler_options_set_bool(op, SPVC_COMPILER_OPTION_FLIP_VERTEX_Y, inverterY ? SPVC_TRUE : SPVC_FALSE);
            spvc_compiler_install_compiler_options(comp, op);
            const SpvExecutionModel st = e == Estagio::Vertice ? SpvExecutionModelVertex : e == Estagio::Pixel ? SpvExecutionModelFragment : SpvExecutionModelGLCompute;
            auto ligar = [&](unsigned set, unsigned bind, unsigned buf, unsigned tex, unsigned smp) {
                spvc_msl_resource_binding b; spvc_msl_resource_binding_init(&b);
                b.stage = st; b.desc_set = set; b.binding = bind; b.msl_buffer = buf; b.msl_texture = tex; b.msl_sampler = smp;
                spvc_compiler_msl_add_resource_binding(comp, &b);
            };
            for (unsigned i = 0; i < 4; ++i) ligar(0, i, 0, i, i);
            ligar(1, 0, 0, 0, 0); ligar(1, 1, 1, 0, 0); ligar(1, 2, 2, 0, 0);
            ligar(SPVC_MSL_PUSH_CONSTANT_DESC_SET, SPVC_MSL_PUSH_CONSTANT_BINDING, 7, 0, 0);
            const char *out = nullptr;
            if (spvc_compiler_compile(comp, &out) == SPVC_SUCCESS && out) msl = out; else erro = spvc_context_get_last_error_string(ctx);
        } else erro = spvc_context_get_last_error_string(ctx);
        spvc_context_destroy(ctx);
    }
    shaderc_result_release(r); shaderc_compile_options_release(o); shaderc_compiler_release(c);
    return msl;
}

struct ImgMtl { ImagemDesc d; id<MTLTexture> tex = nil; };
struct BufMtl { BufferDesc d; id<MTLBuffer> buf = nil; };
struct PipeMtl { PipelineGraficoDesc g; PipelineComputeDesc c; bool compute = false, pronto = false, falhou = false;
                 id<MTLRenderPipelineState> rps = nil; id<MTLComputePipelineState> cps = nil; id<MTLDepthStencilState> dss = nil; };

class DispositivoMtl;
class ListaMtl final : public Lista {
public:
    explicit ListaMtl(DispositivoMtl &d) : m_d(d) {}
    void abrirPasse(const PasseDesc &p) override;
    void fecharPasse() override;
    void pipeline(PipelineId p) override;
    void ligar(const Ligacao &l) override;
    void recorte(const Retangulo &r) override;
    void desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) override;
    void desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) override;
    void desenharIndireto(BufferId, uint64_t, uint32_t, bool) override {} // (capacidades: indiretoMultiplo = falso)
    void despachar(uint32_t x, uint32_t y, uint32_t z) override;
    void copiarImagem(ImagemId de, ImagemId para, const Retangulo &src, int32_t dx, int32_t dy) override;
    void copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) override;
    void enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t escala) override;
    void enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) override; // V80zs
    void enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) override; // V80zs
    id<MTLRenderCommandEncoder> m_re = nil; PipeMtl *m_atual = nullptr; id<MTLBuffer> m_ib = nil; uint64_t m_ibDesloc = 0; bool m_idx32 = true;
    MTLPrimitiveType m_prim = MTLPrimitiveTypeTriangle; uint32_t m_pw = 0, m_ph = 0; // V80zp: tamanho do passe
private:
    DispositivoMtl &m_d;
};

class DispositivoMtl final : public Dispositivo {
public:
    ~DispositivoMtl() override;
    bool iniciar(std::string &motivo);
    Api api() const override { return Api::Metal; }
    const char *placa() const override { return m_placa.c_str(); }
    const Capacidades &capacidades() const override { return m_cap; }
    BufferId criarBuffer(const BufferDesc &d) override {
        BufMtl b; b.d = d; b.buf = [m_dev newBufferWithLength:std::max<uint64_t>(d.bytes, 16) options:d.memoria == Memoria::Placa ? MTLResourceStorageModePrivate : MTLResourceStorageModeShared];
        std::lock_guard<std::mutex> lk(m_mx); const BufferId id = m_proxBuf++; m_bufs[id] = b; return id; }
    ImagemId criarImagem(const ImagemDesc &d) override {
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:mtlFormato(d.formato) width:std::max(1u, d.largura) height:std::max(1u, d.altura) mipmapped:NO];
        td.usage = MTLTextureUsageShaderRead | ((d.uso & (AlvoCor | AlvoProfundidade)) ? MTLTextureUsageRenderTarget : 0) | ((d.uso & ArmazenamentoImg) ? MTLTextureUsageShaderWrite : 0) /* V80zp */; td.storageMode = MTLStorageModePrivate;
        if (d.formato == Formato::BC7) td.mipmapLevelCount = std::max(1u, d.niveis); // V80zs: o pacote traz os niveis menores prontos
        ImgMtl im; im.d = d; im.tex = [m_dev newTextureWithDescriptor:td];
        std::lock_guard<std::mutex> lk(m_mx); const ImagemId id = m_proxImg++; m_imgs[id] = im; return id; }
    void destruir(BufferId b) override { std::lock_guard<std::mutex> lk(m_mx); m_bufs.erase(b); } // (o Metal segura o objeto ate o fim do uso)
    void destruirImagem(ImagemId i) override { std::lock_guard<std::mutex> lk(m_mx); m_imgs.erase(i); for (auto &e : m_tabela) if (e.img == i) e.img = 0; }
    void *mapear(BufferId b) override { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); return (it != m_bufs.end() && it->second.buf.storageMode == MTLStorageModeShared) ? it->second.buf.contents : nullptr; }
    TexturaIndice indiceTextura(ImagemId i, const Amostragem &a) override {
        const uint8_t s = uint8_t((a.filtro == Filtro::Linear ? 1 | (px21menu::anisotropia() << 3) /* V80xk4 */ : 0) | (a.u == Borda::Repete ? 2 : 0) | (a.v == Borda::Repete ? 4 : 0));
        std::lock_guard<std::mutex> lk(m_mx); auto it = m_indices.find({i, s}); if (it != m_indices.end()) return it->second;
        m_tabela.push_back({i, s}); const TexturaIndice idx = TexturaIndice(m_tabela.size() - 1); m_indices[{i, s}] = idx; return idx; }
    PipelineId criarPipeline(const PipelineGraficoDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].g = d; return id; }
    PipelineId criarPipeline(const PipelineComputeDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].c = d; m_pipes[id].compute = true; return id; }
    void comecarQuadro(const QuadroDesc &) override { garantirQuadro(); }
    Lista &lista() override { garantirQuadro(); return m_lista; }
    Lista &listaCompute() override { garantirQuadro(); return m_lista; }
    Lista &listaOrdenada() override { garantirQuadro(); return m_lista; }
    Transiente transiente(uint64_t bytes, uint32_t alinh) override {
        garantirQuadro(); const uint64_t a = std::max<uint32_t>(alinh, 256u); uint64_t o = (m_uso + a - 1) / a * a;
        if (o + bytes > kAnel) { // V80zp: nao cabe no anel: memoria avulsa deste quadro (antes: fechava o passe no meio, perdia desenhos, e um envio maior que o anel escrevia fora dele)
            BufferDesc d; d.bytes = bytes; d.memoria = Memoria::Envio; const BufferId id = criarBuffer(d); m_avulsos.push_back(id); return {id, 0, mapear(id)}; }
        m_uso = o + bytes; return {m_anelIds[m_qi], o, static_cast<uint8_t *>(m_anel[m_qi].contents) + o}; }
    void esperarOcioso() override { enviar(true); garantirQuadro(); }
    void lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) override;
    void apresentar(ImagemId origem, const Retangulo &area, Escala escala) override;
    void enviarSemMostrar() override { enviar(false); } // V80zp: o quadro pulado vai a placa ja, como no Vulkan
#ifdef PX21_TEM_METALFX
    // PX21 V80zp: MetalFX. Mesmo contrato do Vulkan (ver px21_metalfx.h); 9 = valor "MetalFX" da geracao no menu
    static constexpr uint32_t kGerador = 9;
    uint32_t escalasExtras() const override { return m_temAmp ? 1u << int(Escala::MetalFX) : 0u; }
    bool escolherTemporal(Escala e) override { return e == Escala::MetalFX && m_temAmp; }
    uint32_t geradores() const override { return m_temGer && !m_gFalhou ? 1u << kGerador : 0u; }
    int temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override;
    void tremorTemporal(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) override;
    bool ampliarTemporal(const AmpliacaoTemporal &a) override;
    void pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) override;
#endif

    id<MTLTexture> tex(ImagemId i) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); return it == m_imgs.end() ? nil : it->second.tex; }
    ImgMtl *img(ImagemId i) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); return it == m_imgs.end() ? nullptr : &it->second; }
    id<MTLBuffer> buf(BufferId b) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); return it == m_bufs.end() ? nil : it->second.buf; }
    PipeMtl *pipe(PipelineId p);
    id<MTLCommandBuffer> cb() { return m_cb; }
    id<MTLSamplerState> m_amostr[32] = {}; // V80xk4
    struct Entrada { ImagemId img; uint8_t s; };
    std::vector<Entrada> m_tabela; std::mutex m_mx;
private:
    void garantirQuadro();
    void enviar(bool esperar);
    id<MTLDevice> m_dev = nil; id<MTLCommandQueue> m_fila = nil; CAMetalLayer *m_camada = nil; SDL_MetalView m_vista = nullptr;
    dispatch_semaphore_t m_sem = nullptr; id<MTLCommandBuffer> m_cb = nil; bool m_aberto = false;
    id<MTLBuffer> m_anel[kQuadros] = {}; BufferId m_anelIds[kQuadros] = {}; int m_qi = 0; uint64_t m_uso = 0;
    std::string m_placa; Capacidades m_cap;
    std::unordered_map<ImagemId, ImgMtl> m_imgs; std::unordered_map<BufferId, BufMtl> m_bufs; std::unordered_map<PipelineId, PipeMtl> m_pipes;
    std::map<std::pair<ImagemId, uint8_t>, TexturaIndice> m_indices;
    uint32_t m_proxBuf = 1, m_proxImg = 1, m_proxPipe = 1;
    id<MTLRenderPipelineState> m_apres = nil;
    ListaMtl m_lista{*this};
    friend class ListaMtl;
    std::vector<BufferId> m_avulsos; // V80zp
    bool prepararPintura();
    void pintar(id<MTLCommandBuffer> cb, id<MTLTexture> para, id<MTLTexture> de, const float area[4], const MTLViewport &vp);
#ifdef PX21_TEM_METALFX
    bool gravarMeio(ImagemId final_, bool &cabe);
    bool m_temAmp = false, m_temGer = false, m_gFalhou = false;
    std::unique_ptr<px21mfx::Par> m_par, m_parNovo; std::thread m_parTh; std::atomic<int> m_parEst{0}; // 1 = preparando, 2 = pronto, 3 = falhou
    uint32_t m_naoServe[4] = {0, 0, 0, 0}, m_parPedido[4] = {0, 0, 0, 0};
    // geracao: duas copias da cena sem HUD (esta e a anterior) e o quadro do meio
    id<MTLTexture> m_gSem[2] = {}, m_gSai = nil; uint32_t m_gI = 0; uint64_t m_gNum = 0, m_gUltimo = kNunca; static constexpr uint64_t kNunca = ~1ull; /* o proximo recomeca o historico */ bool m_gPedido = false; AmpliacaoTemporal m_gA;
    std::chrono::steady_clock::time_point m_gQuando{}; double m_gInt = 0.0; uint64_t m_gFeitos = 0, m_gCheio = 0;
    // thread que mostra: pedir a imagem da tela pode esperar o monitor, e a gravacao nao pode parar por isso (como no exemplo da Apple)
    struct Vaga { id<MTLTexture> meio = nil, verdadeiro = nil; bool ocupada = false; };
    struct Entrega { int vaga; double parte; };
    void mostrar(); void drenar();
    Vaga m_vaga[2]; int m_vagaI = 0; std::deque<Entrega> m_entregas; bool m_mostrando = false, m_fimTela = false; std::mutex m_telaMx; std::condition_variable m_telaCv; std::thread m_telaTh;
#endif
};

bool DispositivoMtl::iniciar(std::string &motivo) {
    SDL_Window *jan = static_cast<SDL_Window *>(px21janela::janelaSdlV80qc());
    if (!jan) { motivo = "janela SDL ausente"; return false; }
    m_vista = px21janela::vistaMetalV80zs(); if (!m_vista) { motivo = "janela sem vista Metal"; return false; } // V80zs: criada na thread da janela
    m_camada = (__bridge CAMetalLayer *)SDL_Metal_GetLayer(m_vista);
    m_dev = MTLCreateSystemDefaultDevice(); if (!m_dev || !m_camada) { motivo = "Metal ausente"; return false; }
    m_camada.device = m_dev; m_camada.pixelFormat = MTLPixelFormatBGRA8Unorm; m_camada.framebufferOnly = NO;
    m_fila = [m_dev newCommandQueue]; m_sem = dispatch_semaphore_create(kQuadros);
    m_placa = m_dev.name.UTF8String;
    for (int i = 0; i < kQuadros; ++i) { m_anel[i] = [m_dev newBufferWithLength:kAnel options:MTLResourceStorageModeShared];
        BufMtl b; b.d.bytes = kAnel; b.buf = m_anel[i]; m_anelIds[i] = m_proxBuf++; m_bufs[m_anelIds[i]] = b; }
    // V80xk4: 8 amostradores (filtro e bordas) x 4 niveis do filtro anisotropico (bits 3-4: desligado, 4x, 8x, 16x): trocar no menu e so escolher outro
    for (int i = 0; i < 32; ++i) {
        MTLSamplerDescriptor *s = [MTLSamplerDescriptor new];
        s.minFilter = s.magFilter = (i & 1) ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
        s.sAddressMode = (i & 2) ? MTLSamplerAddressModeRepeat : MTLSamplerAddressModeClampToEdge; s.tAddressMode = (i & 4) ? MTLSamplerAddressModeRepeat : MTLSamplerAddressModeClampToEdge;
        if (i & 1) s.mipFilter = MTLSamplerMipFilterLinear; // V80xk4: sem isto o Metal ignorava os niveis menores do pacote
        if ((i & 1) && i >= 8) s.maxAnisotropy = NSUInteger(2 << (i >> 3));
        m_amostr[i] = [m_dev newSamplerStateWithDescriptor:s];
    }
    m_cap.computeAssincrono = false; m_cap.indiretoMultiplo = false; m_cap.tabelaTexturas = false; m_cap.geometria = false; m_cap.misturaDupla = true;
    if (@available(macOS 11.0, iOS 16.4, *)) m_cap.bc7 = m_dev.supportsBCTextureCompression; // V80zs: texturas HD em bloco (sem isso o jogo as abre em RGBA)
    m_cap.escalas[m_cap.nEscalas++] = Escala::Desligada;
#ifdef PX21_TEM_METALFX
    m_temAmp = px21mfx::temAmpliacao(m_dev); m_temGer = m_temAmp && px21mfx::temGeracao(m_dev); // V80zp
    std::fprintf(stderr, "[PX21-METALFX-V80zp] ampliacao: %s; geracao: %s\n", m_temAmp ? "disponivel" : "nao", m_temGer ? "disponivel" : "nao");
#endif
    std::fprintf(stderr, "[PX21-RHI-V80qt] Metal: %s\n", m_placa.c_str());
    return true;
}
DispositivoMtl::~DispositivoMtl() {
#ifdef PX21_TEM_METALFX
    if (m_parTh.joinable()) m_parTh.join();
    { std::lock_guard<std::mutex> lk(m_telaMx); m_fimTela = true; } m_telaCv.notify_all(); if (m_telaTh.joinable()) m_telaTh.join(); // V80zp
#endif
    if (m_aberto) enviar(true); } // V80zs: a vista e da janela
void DispositivoMtl::garantirQuadro() {
    if (m_aberto) return;
    dispatch_semaphore_wait(m_sem, DISPATCH_TIME_FOREVER);
    @autoreleasepool { m_cb = [m_fila commandBuffer]; m_uso = 0; m_aberto = true;
    dispatch_semaphore_t sem = m_sem; [m_cb addCompletedHandler:^(id<MTLCommandBuffer>) { dispatch_semaphore_signal(sem); }]; } // V80zp
}
void DispositivoMtl::enviar(bool esperar) {
    if (!m_aberto) return;
    m_lista.fecharPasse();
    [m_cb commit]; if (esperar) [m_cb waitUntilCompleted];
    m_cb = nil; m_aberto = false; m_qi = (m_qi + 1) % kQuadros;
    for (BufferId b : m_avulsos) destruir(b); m_avulsos.clear(); // V80zp (o Metal segura a memoria ate a placa terminar)
}
PipeMtl *DispositivoMtl::pipe(PipelineId qual) { // V80zp: o nome "id" escondia o tipo id da Apple (nao compilava)
    PipeMtl *p; { std::lock_guard<std::mutex> lk(m_mx); auto it = m_pipes.find(qual); if (it == m_pipes.end()) return nullptr; p = &it->second; }
    if (p->pronto || p->falhou) return p->falhou ? nullptr : p;
    auto funcao = [&](const ShaderDesc &s, bool inverte, const std::vector<Especializacao> &esp) -> id<MTLFunction> {
        std::string erro; const std::string msl = paraMsl(s.fonte, s.estagio, inverte, erro);
        if (msl.empty()) { std::fprintf(stderr, "[PX21-RHI-V80qt] MSL '%s': %s\n", s.nome, erro.substr(0, 400).c_str()); return nil; }
        NSError *e = nil; id<MTLLibrary> lib = [m_dev newLibraryWithSource:[NSString stringWithUTF8String:msl.c_str()] options:nil error:&e];
        if (!lib) { std::fprintf(stderr, "[PX21-RHI-V80qt] biblioteca '%s': %s\n", s.nome, e.localizedDescription.UTF8String); return nil; }
        MTLFunctionConstantValues *cv = [MTLFunctionConstantValues new];
        for (const Especializacao &x : esp) { uint32_t v = x.valor; [cv setConstantValue:&v type:MTLDataTypeUInt atIndex:x.id]; }
        return [lib newFunctionWithName:@"main0" constantValues:cv error:&e];
    };
    if (p->compute) {
        id<MTLFunction> f = funcao(p->c.shader, false, p->c.especializacao); NSError *e = nil;
        if (f) p->cps = [m_dev newComputePipelineStateWithFunction:f error:&e];
        p->pronto = p->cps != nil; p->falhou = !p->pronto; return p->pronto ? p : nullptr;
    }
    MTLRenderPipelineDescriptor *rd = [MTLRenderPipelineDescriptor new];
    for (const ShaderDesc &s : p->g.shaders) {
        if (s.estagio == Estagio::Geometria) continue; // (o Metal nao tem; o Gravador nao pede GS quando geometria = falso)
        id<MTLFunction> f = funcao(s, s.estagio == Estagio::Vertice, p->g.especializacao);
        if (!f) { p->falhou = true; return nullptr; }
        if (s.estagio == Estagio::Vertice) rd.vertexFunction = f; else rd.fragmentFunction = f;
    }
    MTLVertexDescriptor *vd = [MTLVertexDescriptor new];
    for (const Atributo &a : p->g.atributos) { vd.attributes[a.local].format = mtlAtributo(a.formato); vd.attributes[a.local].offset = a.deslocamento; vd.attributes[a.local].bufferIndex = 20 + a.fluxo; }
    for (size_t k = 0; k < p->g.fluxos.size(); ++k) { vd.layouts[20 + k].stride = p->g.fluxos[k].passo; vd.layouts[20 + k].stepFunction = p->g.fluxos[k].porInstancia ? MTLVertexStepFunctionPerInstance : MTLVertexStepFunctionPerVertex; }
    rd.vertexDescriptor = vd;
    for (size_t k = 0; k < p->g.formatosCor.size(); ++k) {
        auto *c = rd.colorAttachments[k]; c.pixelFormat = mtlFormato(p->g.formatosCor[k]); c.writeMask = MTLColorWriteMask(p->g.mascaraCor & 0xF);
        if (p->g.mistura.liga) { c.blendingEnabled = YES; c.rgbBlendOperation = mtlOp(p->g.mistura.op); c.sourceRGBBlendFactor = mtlFator(p->g.mistura.src); c.destinationRGBBlendFactor = mtlFator(p->g.mistura.dst);
                                 c.alphaBlendOperation = mtlOp(p->g.mistura.opA); c.sourceAlphaBlendFactor = mtlFator(p->g.mistura.srcA); c.destinationAlphaBlendFactor = mtlFator(p->g.mistura.dstA); }
    }
    if (p->g.temProfundidade) rd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
    rd.inputPrimitiveTopology = p->g.prim == Prim::Linhas ? MTLPrimitiveTopologyClassLine : p->g.prim == Prim::Pontos ? MTLPrimitiveTopologyClassPoint : MTLPrimitiveTopologyClassTriangle;
    NSError *e = nil; p->rps = [m_dev newRenderPipelineStateWithDescriptor:rd error:&e];
    if (!p->rps) { std::fprintf(stderr, "[PX21-RHI-V80qt] pipeline: %s\n", e.localizedDescription.UTF8String); p->falhou = true; return nullptr; }
    MTLDepthStencilDescriptor *dd = [MTLDepthStencilDescriptor new];
    dd.depthCompareFunction = p->g.testeProf ? mtlCmp(p->g.comparaProf) : MTLCompareFunctionAlways; dd.depthWriteEnabled = p->g.escreveProf;
    p->dss = [m_dev newDepthStencilStateWithDescriptor:dd];
    p->pronto = true; return p;
}

// ---- lista ----
void ListaMtl::fecharPasse() { if (m_re) { [m_re endEncoding]; m_re = nil; } }
void ListaMtl::abrirPasse(const PasseDesc &p) {
    fecharPasse();
    @autoreleasepool { // V80zp: a thread de gravacao e do C++ (sem coleta propria): sem isto cada passe deixava objetos para sempre
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    if (p.nCor) { auto *c = rp.colorAttachments[0]; c.texture = m_d.tex(p.cor[0].imagem);
        c.loadAction = p.cor[0].carregar == Carregar::Limpar ? MTLLoadActionClear : p.cor[0].carregar == Carregar::Descartar ? MTLLoadActionDontCare : MTLLoadActionLoad;
        c.storeAction = p.cor[0].guardar == Guardar::Guardar ? MTLStoreActionStore : MTLStoreActionDontCare;
        c.clearColor = MTLClearColorMake(p.cor[0].limpar[0], p.cor[0].limpar[1], p.cor[0].limpar[2], p.cor[0].limpar[3]); }
    if (p.profundidade.imagem) { auto *d = rp.depthAttachment; d.texture = m_d.tex(p.profundidade.imagem);
        d.loadAction = p.profundidade.carregar == Carregar::Limpar ? MTLLoadActionClear : MTLLoadActionLoad; d.storeAction = MTLStoreActionStore; d.clearDepth = p.profundidade.limpar[0]; }
    m_re = [m_d.cb() renderCommandEncoderWithDescriptor:rp];
    [m_re setViewport:(MTLViewport){0, 0, double(p.largura), double(p.altura), 0, 1}];
    [m_re setScissorRect:(MTLScissorRect){0, 0, p.largura, p.altura}];
    [m_re setFrontFacingWinding:MTLWindingClockwise]; // (como o Vulkan: o Y ja foi invertido no shader)
    m_atual = nullptr; m_pw = p.largura; m_ph = p.altura;
    } // V80zp
}
void ListaMtl::pipeline(PipelineId id) {
    PipeMtl *p = m_d.pipe(id); m_atual = p; if (!p || p->compute || !m_re) return;
    [m_re setRenderPipelineState:p->rps]; [m_re setDepthStencilState:p->dss];
    [m_re setCullMode:p->g.descartaCostas ? MTLCullModeBack : MTLCullModeNone];
    [m_re setDepthClipMode:p->g.limitaProfundidade ? MTLDepthClipModeClamp : MTLDepthClipModeClip];
    m_prim = p->g.prim == Prim::Triangulos ? MTLPrimitiveTypeTriangle : p->g.prim == Prim::Faixa ? MTLPrimitiveTypeTriangleStrip : p->g.prim == Prim::Linhas ? MTLPrimitiveTypeLine : MTLPrimitiveTypePoint;
}
void ListaMtl::ligar(const Ligacao &l) {
    if (!m_re) return;
    for (int k = 0; k < 2; ++k) if (l.vertices[k]) [m_re setVertexBuffer:m_d.buf(l.vertices[k]) offset:l.deslocVertices[k] atIndex:20 + k];
    if (l.indices) { m_ib = m_d.buf(l.indices); m_ibDesloc = l.deslocIndices; m_idx32 = l.indices32; }
    if (l.constantes) { [m_re setVertexBuffer:m_d.buf(l.constantes) offset:l.deslocConstantes atIndex:0]; [m_re setFragmentBuffer:m_d.buf(l.constantes) offset:l.deslocConstantes atIndex:0]; }
    for (int k = 0; k < 2; ++k) if (l.armazenamento[k]) { [m_re setVertexBuffer:m_d.buf(l.armazenamento[k]) offset:l.deslocArmazenamento[k] atIndex:1 + k];
                                                         [m_re setFragmentBuffer:m_d.buf(l.armazenamento[k]) offset:l.deslocArmazenamento[k] atIndex:1 + k]; }
    if (l.ligaTexturas || l.nEmpurradas) { uint8_t pc[128] = {}; if (l.ligaTexturas) std::memcpy(pc, l.texturas, 16); if (l.nEmpurradas) std::memcpy(pc + 16, l.empurradas, l.nEmpurradas);
        [m_re setVertexBytes:pc length:128 atIndex:7]; [m_re setFragmentBytes:pc length:128 atIndex:7]; }
    if (l.ligaTexturas) for (int k = 0; k < 4; ++k) {
        DispositivoMtl::Entrada e{0, 0}; { std::lock_guard<std::mutex> lk(m_d.m_mx); if (l.texturas[k] < m_d.m_tabela.size()) e = m_d.m_tabela[l.texturas[k]]; }
        [m_re setFragmentTexture:(e.img ? m_d.tex(e.img) : nil) atIndex:k]; [m_re setFragmentSamplerState:m_d.m_amostr[e.s & 31] atIndex:k];
    }
}
void ListaMtl::recorte(const Retangulo &r) { // V80zp: cortado no tamanho do passe (o Metal derruba o jogo com um recorte para fora)
    if (!m_re) return;
    const int64_t x0 = std::clamp<int64_t>(r.x, 0, m_pw), y0 = std::clamp<int64_t>(r.y, 0, m_ph), x1 = std::clamp<int64_t>(int64_t(r.x) + r.w, x0, m_pw), y1 = std::clamp<int64_t>(int64_t(r.y) + r.h, y0, m_ph);
    [m_re setScissorRect:(MTLScissorRect){NSUInteger(x0), NSUInteger(y0), NSUInteger(x1 - x0), NSUInteger(y1 - y0)}];
}
void ListaMtl::desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) { if (m_re && m_atual) [m_re drawPrimitives:m_prim vertexStart:p vertexCount:v instanceCount:i baseInstance:pi]; }
void ListaMtl::desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) {
    if (!m_re || !m_atual || !m_ib) return;
    [m_re drawIndexedPrimitives:m_prim indexCount:n indexType:m_idx32 ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16 indexBuffer:m_ib
              indexBufferOffset:m_ibDesloc + uint64_t(p) * (m_idx32 ? 4 : 2) instanceCount:i baseVertex:bv baseInstance:pi];
}
void ListaMtl::despachar(uint32_t x, uint32_t y, uint32_t z) {
    fecharPasse(); if (!m_atual || !m_atual->compute) return;
    id<MTLComputeCommandEncoder> ce = [m_d.cb() computeCommandEncoder]; [ce setComputePipelineState:m_atual->cps];
    [ce dispatchThreadgroups:MTLSizeMake(x, y, z) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [ce endEncoding];
}
void ListaMtl::copiarImagem(ImagemId de, ImagemId para, const Retangulo &r, int32_t dx, int32_t dy) {
    fecharPasse(); @autoreleasepool { id<MTLBlitCommandEncoder> be = [m_d.cb() blitCommandEncoder];
    [be copyFromTexture:m_d.tex(de) sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(r.x, r.y, 0) sourceSize:MTLSizeMake(r.w, r.h, 1)
              toTexture:m_d.tex(para) destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(dx, dy, 0)];
    [be endEncoding]; }
}
void ListaMtl::copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) {
    fecharPasse(); @autoreleasepool { id<MTLBlitCommandEncoder> be = [m_d.cb() blitCommandEncoder];
    [be copyFromBuffer:m_d.buf(de) sourceOffset:dd toBuffer:m_d.buf(para) destinationOffset:dp size:bytes]; [be endEncoding]; }
}
void ListaMtl::enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t) {
    fecharPasse();
    auto t = m_d.transiente(uint64_t(r.w) * r.h * 4u, 256); std::memcpy(t.ptr, rgba, size_t(r.w) * r.h * 4u);
    @autoreleasepool { id<MTLBlitCommandEncoder> be = [m_d.cb() blitCommandEncoder];
    [be copyFromBuffer:m_d.buf(t.buffer) sourceOffset:t.desloc sourceBytesPerRow:r.w * 4u sourceBytesPerImage:r.w * 4u * r.h sourceSize:MTLSizeMake(r.w, r.h, 1)
             toTexture:m_d.tex(para) destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(r.x, r.y, 0)];
    [be endEncoding]; }
}

// V80zs: BC7. No Metal "bytes por linha" de textura em bloco e uma linha de BLOCOS (4 pontos de altura, 16 bytes por bloco); na borda da imagem o tamanho pode nao ser multiplo de 4
void ListaMtl::enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) {
    ImagemDesc d; { std::lock_guard<std::mutex> lk(m_d.m_mx); auto it = m_d.m_imgs.find(para); if (it == m_d.m_imgs.end()) return; d = it->second.d; }
    if (d.formato != Formato::BC7) return;
    uint64_t total = 0; uint32_t n = 0; for (; n < std::max(1u, d.niveis); ++n) { const uint64_t t = uint64_t((std::max(1u, d.largura >> n) + 3u) / 4u) * ((std::max(1u, d.altura >> n) + 3u) / 4u) * 16u; if (total + t > bytes) return; total += t; }
    fecharPasse(); auto t = m_d.transiente(total, 256); std::memcpy(t.ptr, dados, size_t(total)); uint64_t pos = 0;
    @autoreleasepool { id<MTLBlitCommandEncoder> be = [m_d.cb() blitCommandEncoder];
    for (uint32_t k = 0; k < n; ++k) { const uint32_t w = std::max(1u, d.largura >> k), h = std::max(1u, d.altura >> k), passo = (w + 3u) / 4u * 16u, nl = (h + 3u) / 4u;
        [be copyFromBuffer:m_d.buf(t.buffer) sourceOffset:t.desloc + pos sourceBytesPerRow:passo sourceBytesPerImage:NSUInteger(passo) * nl sourceSize:MTLSizeMake(w, h, 1)
                 toTexture:m_d.tex(para) destinationSlice:0 destinationLevel:k destinationOrigin:MTLOriginMake(0, 0, 0)]; pos += uint64_t(passo) * nl; }
    [be endEncoding]; }
}
void ListaMtl::enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) {
    ImagemDesc d; { std::lock_guard<std::mutex> lk(m_d.m_mx); auto it = m_d.m_imgs.find(para); if (it == m_d.m_imgs.end()) return; d = it->second.d; }
    if (d.formato != Formato::BC7 || nivel >= std::max(1u, d.niveis)) return;
    const uint32_t w = std::max(1u, d.largura >> nivel), h = std::max(1u, d.altura >> nivel), y = linha * 4u; if (y >= h) return;
    const uint32_t alt = std::min(linhas * 4u, h - y), nl = (alt + 3u) / 4u, passo = (w + 3u) / 4u * 16u; if (!alt) return;
    fecharPasse(); auto t = m_d.transiente(uint64_t(passo) * nl, 256); std::memcpy(t.ptr, dados, size_t(passo) * nl);
    @autoreleasepool { id<MTLBlitCommandEncoder> be = [m_d.cb() blitCommandEncoder];
    [be copyFromBuffer:m_d.buf(t.buffer) sourceOffset:t.desloc sourceBytesPerRow:passo sourceBytesPerImage:NSUInteger(passo) * nl sourceSize:MTLSizeMake(w, alt, 1)
             toTexture:m_d.tex(para) destinationSlice:0 destinationLevel:nivel destinationOrigin:MTLOriginMake(0, y, 0)];
    [be endEncoding]; }
}

void DispositivoMtl::lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) {
    out.assign(size_t(r.w) * r.h, 0u); garantirQuadro(); m_lista.fecharPasse();
    id<MTLBuffer> b = [m_dev newBufferWithLength:size_t(r.w) * r.h * 4u options:MTLResourceStorageModeShared];
    id<MTLBlitCommandEncoder> be = [m_cb blitCommandEncoder];
    [be copyFromTexture:tex(i) sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(r.x, r.y, 0) sourceSize:MTLSizeMake(r.w, r.h, 1)
               toBuffer:b destinationOffset:0 destinationBytesPerRow:r.w * 4u destinationBytesPerImage:r.w * 4u * r.h];
    [be endEncoding]; enviar(true);
    std::memcpy(out.data(), b.contents, out.size() * 4u);
}
// V80zp: a mesma pintura para a tela, para as imagens da thread que mostra e para o quadro do meio
bool DispositivoMtl::prepararPintura() {
    if (m_apres) return true;
    static const char *kMsl = "#include <metal_stdlib>\nusing namespace metal;\nstruct S { float4 p [[position]]; float2 uv; };\n"
        "vertex S v(uint id [[vertex_id]]) { S s; float2 q = float2((id << 1) & 2, id & 2); s.uv = q; s.p = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); return s; }\n"
        "struct P { float4 area; float2 tam; };\n"
        "fragment float4 f(S s [[stage_in]], texture2d<float> t [[texture(0)]], sampler a [[sampler(0)]], constant P &p [[buffer(0)]]) {\n"
        "  return float4(t.sample(a, (p.area.xy + s.uv * p.area.zw) / p.tam).rgb, 1); }\n";
    NSError *e = nil; id<MTLLibrary> lib = [m_dev newLibraryWithSource:[NSString stringWithUTF8String:kMsl] options:nil error:&e];
    if (!lib) { std::fprintf(stderr, "[PX21-RHI-V80qt] apresentacao: %s\n", e.localizedDescription.UTF8String); return false; }
    MTLRenderPipelineDescriptor *rd = [MTLRenderPipelineDescriptor new]; rd.vertexFunction = [lib newFunctionWithName:@"v"]; rd.fragmentFunction = [lib newFunctionWithName:@"f"];
    rd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm; m_apres = [m_dev newRenderPipelineStateWithDescriptor:rd error:&e];
    if (!m_apres) std::fprintf(stderr, "[PX21-RHI-V80qt] apresentacao: %s\n", e.localizedDescription.UTF8String);
    return m_apres != nil;
}
void DispositivoMtl::pintar(id<MTLCommandBuffer> cb, id<MTLTexture> para, id<MTLTexture> de, const float area[4], const MTLViewport &vp) {
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = para; rp.colorAttachments[0].loadAction = MTLLoadActionClear; rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    id<MTLRenderCommandEncoder> re = [cb renderCommandEncoderWithDescriptor:rp];
    if (de && m_apres) {
        [re setViewport:vp]; [re setRenderPipelineState:m_apres]; [re setFragmentTexture:de atIndex:0]; [re setFragmentSamplerState:m_amostr[1] atIndex:0];
        const float c[8] = {area[0], area[1], area[2], area[3], float(de.width), float(de.height), 0, 0}; [re setFragmentBytes:c length:32 atIndex:0];
        [re drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    }
    [re endEncoding];
}
#ifdef PX21_TEM_METALFX
// ---- PX21 V80zp: MetalFX ----
int DispositivoMtl::temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) { // o preparo compila programas: vai em outra thread, como no Vulkan e no Direct3D 12
    const uint32_t t[4] = {w, h, sw, sh}; if (std::memcmp(t, m_naoServe, sizeof t) == 0) return -1;
    const bool querGer = m_temGer && !m_gFalhou && px21menu::geracaoQuadros() == int(kGerador);
    int e = m_parEst.load(std::memory_order_acquire);
    if (e >= 2) { // terminou: troca (os comandos ja enviados seguram o par antigo)
        m_parTh.join(); m_parEst.store(0); if (e == 2) { m_par = std::move(m_parNovo); m_gUltimo = kNunca; } m_parNovo.reset();
        if (e == 3 && m_par && m_par->tamanho(m_parPedido[0], m_parPedido[1], m_parPedido[2], m_parPedido[3])) m_gFalhou = true; // so o par com gerador falhou: a ampliacao de agora continua
        else if (e == 3) { std::memcpy(m_naoServe, m_parPedido, sizeof m_naoServe); if (std::memcmp(t, m_naoServe, sizeof t) == 0) return -1; }
        else if (m_par->tentouGerador() && !m_par->comGerador()) m_gFalhou = true; // a opcao some do menu; a ampliacao continua
        e = 0;
    }
    const bool serve = m_par && m_par->tamanho(w, h, sw, sh);
    if (e == 0 && (!serve || (querGer && !m_gFalhou && !m_par->tentouGerador()))) { // ligou a geracao: um par NOVO nasce ao lado e o de agora segue ampliando
        std::memcpy(m_parPedido, t, sizeof t); m_parEst.store(1);
        m_parTh = std::thread([this, w, h, sw, sh, querGer] { @autoreleasepool { auto n = std::make_unique<px21mfx::Par>(); const bool ok = n->preparar(m_dev, w, h, sw, sh, querGer); if (ok) m_parNovo = std::move(n);
            m_parEst.store(ok ? 2 : 3, std::memory_order_release); } });
    }
    return serve ? 1 : 0;
}
void DispositivoMtl::tremorTemporal(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) { // Halton 2 e 3 com 8 x escala^2 passos: a mesma conta do FSR 3.1 e a do guia da Apple
    const float k = w ? float(sw) / float(w) : 1.0f; const uint32_t n = std::max(1u, uint32_t(std::ceil(8.0f * k * k))), i = quadro % n + 1u;
    const auto halton = [](uint32_t v, uint32_t b) { float f = 1.0f, s = 0.0f; for (; v; v /= b) { f /= float(b); s += f * float(v % b); } return s; }; x = halton(i, 2) - 0.5f; y = halton(i, 3) - 0.5f;
}
bool DispositivoMtl::ampliarTemporal(const AmpliacaoTemporal &a) {
    if (!m_par || !m_par->tamanho(a.w, a.h, a.sw, a.sh)) return false;
    garantirQuadro(); m_lista.fecharPasse(); ++m_gNum;
    @autoreleasepool { return m_par->ampliar(m_cb, tex(a.cor), tex(a.profundidade), tex(a.movimento), tex(a.saida), a.tremor, a.recomecar); }
}
void DispositivoMtl::pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) { // logo depois da ampliacao, antes do HUD: guarda a cena sem HUD
    (void)antes; m_gPedido = false; if (qual != kGerador || !m_temGer || m_gFalhou || !m_par || !m_par->comGerador() || !m_par->tamanho(a.w, a.h, a.sw, a.sh)) return;
    @autoreleasepool {
        if (!px21mfx::mede(m_gSem[0], a.sw, a.sh)) {
            MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:a.sw height:a.sh mipmapped:NO]; td.storageMode = MTLStorageModePrivate;
            td.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget | m_par->usoCor(); for (auto &x : m_gSem) x = [m_dev newTextureWithDescriptor:td];
            td.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget | m_par->usoSaida(); m_gSai = [m_dev newTextureWithDescriptor:td]; m_gUltimo = kNunca; }
        id<MTLTexture> s = tex(a.saida); if (!m_gSem[0] || !m_gSem[1] || !m_gSai || !px21mfx::mede(s, a.sw, a.sh)) return;
        garantirQuadro(); m_lista.fecharPasse(); m_gI ^= 1u;
        id<MTLBlitCommandEncoder> be = [m_cb blitCommandEncoder];
        [be copyFromTexture:s sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(a.sw, a.sh, 1) toTexture:m_gSem[m_gI] destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
        [be endEncoding]; m_gA = a; m_gPedido = true;
    }
}
bool DispositivoMtl::gravarMeio(ImagemId final_, bool &cabe) {
    cabe = false; if (!m_gPedido) return false;
    m_gPedido = false;
    const auto ag = std::chrono::steady_clock::now(); const double d = std::chrono::duration<double, std::milli>(ag - m_gQuando).count(); m_gQuando = ag;
    if (d < 100.0) m_gInt = m_gInt > 0.0 ? m_gInt * 0.9 + d * 0.1 : d;
    const int hz = px21menu::hzMonitor(); cabe = m_gInt > 0.0 && !(px21menu::vsync() && hz > 0 && m_gInt * double(hz) <= 1700.0); // V80zl: so quando a tela tem tempo de mostrar os dois
    if (!cabe) { ++m_gCheio; return false; }
    if (!m_par || !m_par->comGerador() || !m_par->tamanho(m_gA.w, m_gA.h, m_gA.sw, m_gA.sh)) return false;
    px21mfx::Meio q; q.semHud = m_gSem[m_gI]; q.semHudAntes = m_gSem[m_gI ^ 1u]; q.comHud = tex(final_); q.profundidade = tex(m_gA.profundidade); q.movimento = tex(m_gA.movimento); q.saida = m_gSai;
    if (!px21mfx::mede(q.comHud, m_gA.sw, m_gA.sh) || q.comHud.pixelFormat != MTLPixelFormatRGBA8Unorm) return false; // outra imagem na tela (menu, CG)
    q.ms = m_gA.ms; q.perto = m_gA.perto; q.longe = m_gA.longe; q.campoV = m_gA.campoV; q.proporcao = px21menu::proporcaoAtual();
    q.recomecar = m_gA.recomecar || m_gUltimo + 1u != m_gNum; // o anterior tem que ser o da ultima geracao
    if (!m_par->gerar(m_cb, q)) { m_gFalhou = true; std::fprintf(stderr, "[PX21-METALFX-V80zp] geracao desligada: o jogo segue so com os quadros dele\n"); return false; }
    m_gUltimo = m_gNum; return true;
}
// Mostra o quadro do meio e depois o verdadeiro, cada um so depois de o anterior ficar na tela pela parte dele. Mesma fila da gravacao: a ordem dos envios
// garante que a imagem ja foi desenhada, e a vaga so volta a ser escrita depois que estas copias entraram na fila.
void DispositivoMtl::mostrar() {
    std::unique_lock<std::mutex> lk(m_telaMx);
    for (;;) {
        m_telaCv.wait(lk, [this] { return m_fimTela || !m_entregas.empty(); }); if (m_fimTela) return;
        const Entrega e = m_entregas.front(); m_entregas.pop_front(); m_mostrando = true; id<MTLTexture> im[2] = {m_vaga[e.vaga].meio, m_vaga[e.vaga].verdadeiro}; lk.unlock();
        for (id<MTLTexture> t : im) @autoreleasepool {
            id<CAMetalDrawable> dr = [m_camada nextDrawable]; if (!dr) continue; // (janela escondida: o sistema desiste em 1 s)
            id<MTLCommandBuffer> cb = [m_fila commandBuffer]; const float area[4] = {0, 0, float(t.width), float(t.height)};
            pintar(cb, dr.texture, t, area, (MTLViewport){0, 0, double(dr.texture.width), double(dr.texture.height), 0, 1});
            [cb presentDrawable:dr afterMinimumDuration:e.parte]; [cb commit];
        }
        lk.lock(); m_vaga[e.vaga].ocupada = false; m_mostrando = false; m_telaCv.notify_all();
    }
}
void DispositivoMtl::drenar() { std::unique_lock<std::mutex> lk(m_telaMx); m_telaCv.wait(lk, [this] { return m_entregas.empty() && !m_mostrando; }); }
#endif
void DispositivoMtl::apresentar(ImagemId origem, const Retangulo &area, Escala escala) {
    @autoreleasepool {
    (void)escala; // V80yu: a imagem pronta (FSR 1) ja tem o tamanho do encaixe: igual = 1:1; tela 1 linha maior/menor = encaixa (antes andava 1 px)
    garantirQuadro(); m_lista.fecharPasse();
    int W = 0, H = 0; px21janela::tamanhoPixels(W, H); // V80zp: a mesma medida que o Gravador usa (antes: a da camada, que so nos mudamos)
    id<MTLTexture> src = tex(origem);
    if (W <= 0 || H <= 0 || !src || !prepararPintura()) { enviar(false); return; }
    bool gerado = false;
#ifdef PX21_TEM_METALFX
    { bool cabe = false; gerado = gravarMeio(origem, cabe); }
    const bool mudou = m_camada.drawableSize.width != W || m_camada.drawableSize.height != H;
    if (!gerado || mudou) drenar(); // a tela volta a ser so desta thread
#endif
    if (m_camada.drawableSize.width != W || m_camada.drawableSize.height != H) m_camada.drawableSize = CGSizeMake(W, H);
#if TARGET_OS_OSX
    if (bool(m_camada.displaySyncEnabled) != px21menu::vsync()) m_camada.displaySyncEnabled = px21menu::vsync() ? YES : NO; // V80ro: VSync do menu na hora (no iOS o sistema sempre sincroniza)
#endif
    const float sw = float(std::max(1u, area.w)), sh = float(std::max(1u, area.h)), ar[4] = {float(area.x), float(area.y), sw, sh};
    uint32_t ow = 0, oh = 0; px21menu::tamanhoImagem(float(W), float(H), sw, sh, ow, oh); // V80xj
    const MTLViewport vp = {std::floor((W - double(ow)) * 0.5), std::floor((H - double(oh)) * 0.5), double(ow), double(oh), 0, 1};
    id<CAMetalDrawable> dr = nil; id<MTLTexture> alvo = nil; int vaga = -1;
#ifdef PX21_TEM_METALFX
    if (gerado) {
        vaga = m_vagaI; m_vagaI ^= 1; Vaga &v = m_vaga[vaga];
        { std::unique_lock<std::mutex> lk(m_telaMx); m_telaCv.wait(lk, [&v] { return !v.ocupada; }); }
        if (!px21mfx::mede(v.meio, uint32_t(W), uint32_t(H))) {
            MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:NSUInteger(W) height:NSUInteger(H) mipmapped:NO];
            td.storageMode = MTLStorageModePrivate; td.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget; v.meio = [m_dev newTextureWithDescriptor:td]; v.verdadeiro = [m_dev newTextureWithDescriptor:td]; }
        if (v.meio && v.verdadeiro) { pintar(m_cb, v.meio, m_gSai, ar, vp); alvo = v.verdadeiro; }
        else { v.meio = v.verdadeiro = nil; vaga = -1; drenar(); }
    }
#endif
    if (!alvo) { dr = [m_camada nextDrawable]; if (!dr) { enviar(false); return; } alvo = dr.texture; }
    pintar(m_cb, alvo, src, ar, vp);
    if (dr) [m_cb presentDrawable:dr];
    enviar(false);
#ifdef PX21_TEM_METALFX
    if (vaga >= 0) { // depois do envio: a copia para a tela entra na fila atras deste quadro
        if (!m_telaTh.joinable()) m_telaTh = std::thread([this] { mostrar(); });
        { std::lock_guard<std::mutex> lk(m_telaMx); m_vaga[vaga].ocupada = true; m_entregas.push_back({vaga, m_gInt * 0.0005 * 0.95}); } // metade do intervalo, com 5% de folga: o minimo nunca acumula atraso
        m_telaCv.notify_all();
        if (++m_gFeitos == 1u || m_gFeitos % 300u == 0u) std::fprintf(stderr, "[PX21-METALFX-V80zp] quadros gerados=%llu | monitor ja cheio=%llu | jogo a %.1f ms por quadro, monitor %d Hz\n",
            (unsigned long long)m_gFeitos, (unsigned long long)m_gCheio, m_gInt, px21menu::hzMonitor());
    }
#endif
    }
}

} // namespace

std::unique_ptr<Dispositivo> criarMetal(std::string &motivo) {
    auto d = std::make_unique<DispositivoMtl>();
    if (!d->iniciar(motivo)) return nullptr;
    return d;
}

} // namespace px21rhi
#endif
