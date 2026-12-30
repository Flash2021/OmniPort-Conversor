#define PX21_WINDOWS_INTEIRO 1 // V81w: antes de qualquer cabecalho
// PX21 V80qm (etapa 9b, passo d): BACKEND DIRECT3D 11 DA INTERFACE NOVA (px21rhi), niveis 10_0 e 11_0. Integrado no codigo; so compila
// no Windows (conferido aqui com o MinGW; o teste de verdade e depois da etapa 20). Como o OpenGL, o D3D11 se adapta ao modelo:
//  - "lista" = contexto imediato, usado pela thread de gravacao do Gravador de desenhos; recursos criados de outra thread so registram
//    (o objeto nasce no primeiro uso, na thread certa — o dispositivo D3D11 aceita criar em qualquer thread, mas mantem a ordem igual aos
//    outros backends);
//  - tabela de texturas -> o desenho liga as 4 texturas dos seus slots (t0..t3/s0..s3);
//  - constantes empurradas -> buffer de constantes b7 (anel de constantes, offsets do D3D11.1);
//  - armazenamento -> SRV "raw" t4/t5 (ByteAddressBuffer); bloco -> b0;
//  - instancia base -> atributo por instancia (local 15) com StartInstanceLocation;
//  - nivel 10_0: sem desenho indireto (o Gravador usa o laco) e sem compute;
//  - apresentacao: swapchain DXGI "flip"; VSync do menu na hora (Present(1|0), V80ro), foto pela copia do back buffer.
// Shaders: corpo do contrato -> HLSL (px21_rhi_hlsl.cpp) -> D3DCompile (vs_5_0/ps_5_0/gs_5_0; 4_0 no nivel 10_0).
#if defined(_WIN32)
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_chaves.h" // V81w
#include "runtime/reescrita/px21_menu.h" // V80rl
#include "runtime/reescrita/px21_janela.h"
#include <windows.h>
#include <d3d11_4.h> // V80zq: cerca compartilhada com o Direct3D 12
#include "px21_ponte_dx.h"
#include <atomic>
#include <thread>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <algorithm>
#include <cmath> // V80ro
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <unordered_map>


namespace px21rhi {
std::string paraHlsl(const std::string &corpo, Estagio e, unsigned modelo, bool inverterY, const std::vector<Especializacao> &esp, std::string &erro);
std::string casarEstagios(const std::string &vs, const std::string &ps, std::string &aviso); // V81w
namespace {

template <class T> void soltar(T *&p) { if (p) { p->Release(); p = nullptr; } }

DXGI_FORMAT dxFormato(Formato f) {
    switch (f) { case Formato::BC7: return DXGI_FORMAT_BC7_UNORM; /* V80ws */ case Formato::RGBA8: return DXGI_FORMAT_R8G8B8A8_UNORM; case Formato::BGRA8: return DXGI_FORMAT_B8G8R8A8_UNORM;
                 case Formato::D32F: return DXGI_FORMAT_R32_TYPELESS; case Formato::RG16F: return DXGI_FORMAT_R16G16_FLOAT;
                 case Formato::RGBA16F: return DXGI_FORMAT_R16G16B16A16_FLOAT; case Formato::R32U: return DXGI_FORMAT_R32_UINT; }
    return DXGI_FORMAT_R8G8B8A8_UNORM;
}
D3D11_BLEND dxFator(Fator f) {
    switch (f) { case Fator::Zero: return D3D11_BLEND_ZERO; case Fator::Um: return D3D11_BLEND_ONE; case Fator::AlfaFonte: return D3D11_BLEND_SRC_ALPHA;
                 case Fator::UmMenosAlfaFonte: return D3D11_BLEND_INV_SRC_ALPHA; case Fator::AlfaDestino: return D3D11_BLEND_DEST_ALPHA;
                 case Fator::UmMenosAlfaDestino: return D3D11_BLEND_INV_DEST_ALPHA; case Fator::Alfa1Fonte: return D3D11_BLEND_SRC1_ALPHA;
                 case Fator::UmMenosAlfa1Fonte: return D3D11_BLEND_INV_SRC1_ALPHA; case Fator::CorFonte: return D3D11_BLEND_SRC_COLOR;
                 case Fator::CorDestino: return D3D11_BLEND_DEST_COLOR; }
    return D3D11_BLEND_ONE;
}
D3D11_BLEND_OP dxOp(Operacao o) {
    switch (o) { case Operacao::Soma: return D3D11_BLEND_OP_ADD; case Operacao::Subtrai: return D3D11_BLEND_OP_SUBTRACT;
                 case Operacao::SubtraiInverso: return D3D11_BLEND_OP_REV_SUBTRACT; case Operacao::Min: return D3D11_BLEND_OP_MIN; case Operacao::Max: return D3D11_BLEND_OP_MAX; }
    return D3D11_BLEND_OP_ADD;
}
D3D11_COMPARISON_FUNC dxCmp(Comparacao c) {
    switch (c) { case Comparacao::Nunca: return D3D11_COMPARISON_NEVER; case Comparacao::Sempre: return D3D11_COMPARISON_ALWAYS; case Comparacao::Menor: return D3D11_COMPARISON_LESS;
                 case Comparacao::MenorIgual: return D3D11_COMPARISON_LESS_EQUAL; case Comparacao::Maior: return D3D11_COMPARISON_GREATER;
                 case Comparacao::MaiorIgual: return D3D11_COMPARISON_GREATER_EQUAL; case Comparacao::Igual: return D3D11_COMPARISON_EQUAL; }
    return D3D11_COMPARISON_ALWAYS;
}
DXGI_FORMAT dxAtributo(FormatoAtributo f) {
    switch (f) { case FormatoAtributo::F1: return DXGI_FORMAT_R32_FLOAT; case FormatoAtributo::F2: return DXGI_FORMAT_R32G32_FLOAT;
                 case FormatoAtributo::F3: return DXGI_FORMAT_R32G32B32_FLOAT; case FormatoAtributo::F4: return DXGI_FORMAT_R32G32B32A32_FLOAT;
                 case FormatoAtributo::U8x4: return DXGI_FORMAT_R8G8B8A8_UINT; case FormatoAtributo::U8x4Norm: return DXGI_FORMAT_R8G8B8A8_UNORM;
                 case FormatoAtributo::I16x4Norm: return DXGI_FORMAT_R16G16B16A16_SNORM; case FormatoAtributo::U32x4: return DXGI_FORMAT_R32G32B32A32_UINT;
                 case FormatoAtributo::I32x4: return DXGI_FORMAT_R32G32B32A32_SINT; case FormatoAtributo::U16x2: return DXGI_FORMAT_R16G16_UINT; }
    return DXGI_FORMAT_R32G32B32A32_FLOAT;
}

struct ImgDx { ImagemDesc d; ID3D11Texture2D *tex = nullptr; ID3D11ShaderResourceView *srv = nullptr; ID3D11RenderTargetView *rtv = nullptr; ID3D11DepthStencilView *dsv = nullptr; };
struct BufDx { BufferDesc d; ID3D11Buffer *buf = nullptr; };
struct PipeDx {
    PipelineGraficoDesc g; bool pronto = false, falhou = false;
    ID3D11VertexShader *vs = nullptr; ID3D11GeometryShader *gs = nullptr; ID3D11PixelShader *ps = nullptr; ID3D11InputLayout *il = nullptr;
    ID3D11BlendState *bs = nullptr; ID3D11DepthStencilState *ds = nullptr; ID3D11RasterizerState *rs = nullptr;
};

class DispositivoDx11;
class ListaDx11 final : public Lista {
public:
    explicit ListaDx11(DispositivoDx11 &d) : m_d(d) {}
    void abrirPasse(const PasseDesc &p) override;
    void fecharPasse() override {}
    void pipeline(PipelineId p) override;
    void ligar(const Ligacao &l) override;
    void recorte(const Retangulo &r) override;
    void desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) override;
    void desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) override;
    void desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) override;
    void despachar(uint32_t, uint32_t, uint32_t) override {}
    void copiarImagem(ImagemId de, ImagemId para, const Retangulo &src, int32_t dx, int32_t dy) override;
    void copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) override;
    void enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t escala) override;
    void enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) override; // V80ws
    void enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) override; // V80zi
    void esquecer(ID3D11Buffer *b) { for (auto &v : m_vb) if (v == b) v = nullptr; } // V81w: o bloco vai sair
private:
    DispositivoDx11 &m_d; PipeDx *m_atual = nullptr; DXGI_FORMAT m_idxFmt = DXGI_FORMAT_R32_UINT; UINT m_idxDesloc = 0;
    ID3D11Buffer *m_vb[2] = {}; UINT m_vbDesloc[2] = {};
};

class DispositivoDx11 final : public Dispositivo {
public:
    ~DispositivoDx11() override;
    bool iniciar(std::string &motivo);
    Api api() const override { return Api::D3D11; }
    const char *placa() const override { return m_placa.c_str(); }
    const Capacidades &capacidades() const override { return m_cap; }
    BufferId criarBuffer(const BufferDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const BufferId id = m_proxBuf++; m_bufs[id].d = d; return id; }
    ImagemId criarImagem(const ImagemDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const ImagemId id = m_proxImg++; m_imgs[id].d = d; return id; }
    void destruir(BufferId b) override { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); if (it != m_bufs.end()) { soltar(it->second.buf); m_bufs.erase(it); } }
    void destruirImagem(ImagemId i) override {
        std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); if (it == m_imgs.end()) return;
        soltar(it->second.srv); soltar(it->second.rtv); soltar(it->second.dsv); soltar(it->second.tex); m_imgs.erase(it);
        for (auto &e : m_tabela) if (e.img == i) e.img = 0;
    }
    void *mapear(BufferId) override { return nullptr; }
    TexturaIndice indiceTextura(ImagemId i, const Amostragem &a) override {
        const uint8_t s = uint8_t((a.filtro == Filtro::Linear ? 1 | (px21menu::anisotropia() << 3) /* V80xk4 */ : 0) | (a.u == Borda::Repete ? 2 : 0) | (a.v == Borda::Repete ? 4 : 0));
        std::lock_guard<std::mutex> lk(m_mx);
        auto it = m_indices.find({i, s}); if (it != m_indices.end()) return it->second;
        m_tabela.push_back({i, s}); const TexturaIndice idx = TexturaIndice(m_tabela.size() - 1); m_indices[{i, s}] = idx; return idx;
    }
    PipelineId criarPipeline(const PipelineGraficoDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].g = d; return id; }
    PipelineId criarPipeline(const PipelineComputeDesc &) override { return 0; } // (compute: so pelo D3D12/Vulkan/GL 4.3)
    void comecarQuadro(const QuadroDesc &) override {}
    Lista &lista() override { return m_lista; }
    Lista &listaCompute() override { return m_lista; }
    Lista &listaOrdenada() override { return m_lista; }
    Transiente transiente(uint64_t bytes, uint32_t alinh) override;
    void esperarOcioso() override { m_ctx->Flush(); }
    void lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) override;
    void apresentar(ImagemId origem, const Retangulo &area, Escala escala) override;
    // PX21 V80zq: ampliacao temporal e geracao de quadros pelo dispositivo 12 auxiliar (px21_ponte_dx.h)
    uint32_t escalasExtras() const override { Auxiliar12 *a = m_auxPronto.load(std::memory_order_acquire); return a && !m_ponteFalhou ? a->disp().escalasExtras() : 0u; }
    uint32_t geradores() const override { Auxiliar12 *a = m_auxPronto.load(std::memory_order_acquire); return a && !m_ponteFalhou ? a->disp().geradores() : 0u; }
    bool escolherTemporal(Escala e) override { return escalasExtras() && m_auxPronto.load()->disp().escolherTemporal(e); }
    int temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { return escalasExtras() ? m_auxPronto.load()->disp().temporalPronto(w, h, sw, sh) : -1; }
    void tremorTemporal(uint32_t q, uint32_t w, uint32_t sw, float &x, float &y) override { if (Auxiliar12 *a = m_auxPronto.load()) a->disp().tremorTemporal(q, w, sw, x, y); else x = y = 0.0f; }
    void idDoQuadro(uint64_t id) override { if (Auxiliar12 *a = m_auxPronto.load()) a->disp().idDoQuadro(id); }
    bool ampliarTemporal(const AmpliacaoTemporal &a) override;
    void pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) override;

    // usados pela lista
    ImgDx *img(ImagemId i);
    ID3D11Buffer *buf(BufferId b);
    PipeDx *pipe(PipelineId p);
    ID3D11DeviceContext1 *m_ctx = nullptr;
    ID3D11SamplerState *m_amostr[32] = {}; // V80xk4
    ID3D11Buffer *m_seq = nullptr;
    struct Entrada { ImagemId img; uint8_t s; };
    std::vector<Entrada> m_tabela; std::mutex m_mx;
    bool m_blocos = false; UINT m_tamConst = 4u << 20; /* V80zq */ ID3D11Buffer *m_constantes = nullptr; UINT m_constUso = 0; // anel de constantes (b7 e b0), offsets em 16 constantes (256 bytes)
    void enviarAnel();
private:
    ID3D11Device1 *m_dev = nullptr; IDXGISwapChain1 *m_sc = nullptr; HWND m_hwnd = nullptr; D3D_FEATURE_LEVEL m_nivel = D3D_FEATURE_LEVEL_10_0;
    // V80zq: ponte com o Direct3D 12
    struct Comum { ImagemId id = 0; ID3D11Texture2D *tex = nullptr; uint32_t w = 0, h = 0; };
    std::unique_ptr<Auxiliar12> m_aux; std::atomic<Auxiliar12 *> m_auxPronto{nullptr}; std::thread m_auxTh; bool m_ponteFalhou = false, m_telaNo12 = false;
    Comum m_cCor, m_cProf, m_cMov, m_cSaida, m_cFinal; ID3D11Device5 *m_dev5 = nullptr; ID3D11DeviceContext4 *m_ctx4 = nullptr; ID3D11Fence *m_cerca = nullptr; uint64_t m_valor = 0;
    bool comum(Comum &c, uint32_t w, uint32_t h, Partilha p); bool criarTela(std::string &motivo);
    std::string m_placa; Capacidades m_cap;
    std::unordered_map<ImagemId, ImgDx> m_imgs; std::unordered_map<BufferId, BufDx> m_bufs; std::unordered_map<PipelineId, PipeDx> m_pipes;
    std::map<std::pair<ImagemId, uint8_t>, TexturaIndice> m_indices;
    uint32_t m_proxBuf = 1, m_proxImg = 1, m_proxPipe = 1;
    // memoria do quadro: uma copia na CPU, enviada ao buffer da placa antes de cada uso (Map DISCARD por quadro)
    BufferId m_anelId = 0; ID3D11Buffer *m_anel = nullptr; std::vector<uint8_t> m_anelCpu; uint64_t m_anelUso = 0, m_anelEnviado = 0;
    // PX21 V81w: pedido que nao cabe na memoria do quadro ganha um bloco so dele ate o fim do quadro (antes o anel recomecava e perdia o que estava ligado)
    struct Avulso { BufferId id = 0; ID3D11Buffer *buf = nullptr; std::vector<uint8_t> cpu; bool enviado = false; };
    std::vector<std::unique_ptr<Avulso>> m_avulsos; D3D11_BUFFER_DESC m_descAnel = {};
    const uint8_t *daMemoria(BufferId b) const { // copia do processador da memoria do quadro (anel ou avulsa); nulo = outro buffer
        if (b == m_anelId) return m_anelCpu.data();
        for (const auto &a : m_avulsos) if (a->id == b) return a->cpu.data();
        return nullptr;
    }
    void zerarAnel(); // fim do quadro
    ID3D11VertexShader *m_vsApres = nullptr; ID3D11PixelShader *m_psApres = nullptr; ID3D11Buffer *m_cbApres = nullptr;
    ListaDx11 m_lista{*this};
    friend class ListaDx11;
};

// =====================================================================================================================
bool DispositivoDx11::criarTela(std::string &motivo) { // V80zq: separada: volta quando a geracao de quadros desliga
    IDXGIDevice *gd = nullptr; IDXGIAdapter *ad = nullptr; IDXGIFactory2 *fab = nullptr;
    m_dev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void **>(&gd)); gd->GetAdapter(&ad); ad->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void **>(&fab));
    DXGI_SWAP_CHAIN_DESC1 sd = {}; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.Scaling = DXGI_SCALING_STRETCH;
    if (FAILED(fab->CreateSwapChainForHwnd(m_dev, m_hwnd, &sd, nullptr, nullptr, &m_sc))) { sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sd.BufferCount = 1; // (Windows 7)
        if (FAILED(fab->CreateSwapChainForHwnd(m_dev, m_hwnd, &sd, nullptr, nullptr, &m_sc))) { soltar(fab); soltar(ad); soltar(gd); motivo = "swapchain"; return false; } }
    soltar(fab); soltar(ad); soltar(gd); return true;
}
// PX21 V80zq: imagem comum aos dois dispositivos (nasce no 12, o 11 abre pela alca)
bool DispositivoDx11::comum(Comum &c, uint32_t w, uint32_t h, Partilha p) {
    if (m_ponteFalhou || !m_auxPronto.load(std::memory_order_acquire)) return false;
    if (c.tex && c.w == w && c.h == h) return true;
    const auto falha = [&](const char *o) { m_ponteFalhou = true; return false; }; HANDLE a = nullptr; bool ok;
    if (!m_cerca) { a = m_aux->cerca(); ok = a && SUCCEEDED(m_dev5->OpenSharedFence(a, __uuidof(ID3D11Fence), reinterpret_cast<void **>(&m_cerca))); if (a) CloseHandle(a); a = nullptr; if (!ok) return falha("cerca comum"); }
    if (c.id) { m_ctx->Flush(); m_aux->disp().esperarOcioso(); m_aux->disp().destruirImagem(c.id); c.id = 0; } soltar(c.tex);
    c.id = m_aux->partilhar(w, h, p, a); ok = c.id && SUCCEEDED(m_dev->OpenSharedResource1(a, __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&c.tex))); if (a) CloseHandle(a); if (!ok) return falha("imagem comum");
    c.w = w; c.h = h; return true;
}
bool DispositivoDx11::ampliarTemporal(const AmpliacaoTemporal &a) {
    ImgDx *c = img(a.cor), *p = img(a.profundidade), *m = img(a.movimento), *s = img(a.saida); if (!c || !p || !m || !s || c->d.formato != Formato::RGBA8 || s->d.formato != Formato::RGBA8) return false;
    if (!comum(m_cCor, c->d.largura, c->d.altura, Partilha::Cor) || !comum(m_cProf, p->d.largura, p->d.altura, Partilha::Profundidade) || !comum(m_cMov, m->d.largura, m->d.altura, Partilha::Movimento) || !comum(m_cSaida, s->d.largura, s->d.altura, Partilha::Saida)) return false;
    enviarAnel(); m_ctx->OMSetRenderTargets(0, nullptr, nullptr); m_ctx->CopyResource(m_cCor.tex, c->tex); m_ctx->CopyResource(m_cProf.tex, p->tex); m_ctx->CopyResource(m_cMov.tex, m->tex); // (profundidade: R32_TYPELESS -> R32_FLOAT, mesma familia)
    m_ctx4->Signal(m_cerca, ++m_valor); m_ctx->Flush(); m_aux->esperar(m_valor);
    AmpliacaoTemporal b = a; b.cor = m_cCor.id; b.profundidade = m_cProf.id; b.movimento = m_cMov.id; b.saida = m_cSaida.id; const bool ok = m_aux->disp().ampliarTemporal(b);
    m_aux->sinalizar(++m_valor); m_ctx4->Wait(m_cerca, m_valor); if (ok) m_ctx->CopyResource(s->tex, m_cSaida.tex); return ok;
}
void DispositivoDx11::pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) { // as entradas ja estao nas imagens comuns: vem logo depois da ampliacao
    if (!geradores() || !m_cSaida.id || !m_cProf.id || !m_cMov.id) return;
    AmpliacaoTemporal b = a; b.cor = m_cCor.id; b.profundidade = m_cProf.id; b.movimento = m_cMov.id; b.saida = m_cSaida.id; m_aux->disp().pedirIntermediario(qual, b, antes); m_aux->sinalizar(++m_valor); m_ctx4->Wait(m_cerca, m_valor);
}
bool DispositivoDx11::iniciar(std::string &motivo) {
    SDL_Window *jan = static_cast<SDL_Window *>(px21janela::janelaSdlV80qc());
    SDL_SysWMinfo wi; SDL_VERSION(&wi.version);
    if (!jan || !SDL_GetWindowWMInfo(jan, &wi)) { motivo = "janela SDL sem HWND"; return false; }
    m_hwnd = wi.info.win.window;
    const D3D_FEATURE_LEVEL niveis[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    ID3D11Device *d0 = nullptr; ID3D11DeviceContext *c0 = nullptr;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, niveis, 3, D3D11_SDK_VERSION, &d0, &m_nivel, &c0))) { motivo = "D3D11CreateDevice"; return false; }
    if (FAILED(d0->QueryInterface(__uuidof(ID3D11Device1), reinterpret_cast<void **>(&m_dev))) ||
        FAILED(c0->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void **>(&m_ctx)))) { soltar(d0); soltar(c0); motivo = "D3D11.1 ausente (Windows 7 sem a atualizacao de plataforma)"; return false; }
    soltar(d0); soltar(c0);
    IDXGIDevice *gd = nullptr; IDXGIAdapter *ad = nullptr; IDXGIFactory2 *fab = nullptr;
    m_dev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void **>(&gd)); gd->GetAdapter(&ad); ad->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void **>(&fab));
    DXGI_ADAPTER_DESC ade; ad->GetDesc(&ade); m_cap.memoriaPlaca = ade.DedicatedVideoMemory; m_cap.memoriaUnificada = ade.DedicatedVideoMemory < (1024ull << 20); /* V80wc */ char nome[128] = {}; WideCharToMultiByte(CP_UTF8, 0, ade.Description, -1, nome, sizeof nome, nullptr, nullptr); m_placa = nome;
    const LUID luid = ade.AdapterLuid; soltar(fab); soltar(ad); soltar(gd);
    // V80zq: NIVEL 10_x: a memoria "crua" lida pelos programas de vertice e opcional nessas placas: ali os registros vao em blocos de constantes, em fatias (o caminho do
    // OpenGL 3.3, com as mesmas contas). O que toda placa precisa ter aqui: constantes com deslocamento (Direct3D 11.1).
    D3D11_FEATURE_DATA_D3D11_OPTIONS op = {}; if (FAILED(m_dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &op, sizeof op)) || !op.ConstantBufferOffsetting || !op.MapNoOverwriteOnDynamicConstantBuffer) { motivo = "o driver nao tem constantes com deslocamento (Direct3D 11.1)"; return false; }
    if (m_nivel < D3D_FEATURE_LEVEL_11_0) { m_blocos = true; m_cap.maxRegistros = 96; m_cap.maxLotes = 80; m_tamConst = 16u << 20; }
    if (!criarTela(motivo)) return false;
    if (!m_blocos && SUCCEEDED(m_dev->QueryInterface(__uuidof(ID3D11Device5), reinterpret_cast<void **>(&m_dev5))) && SUCCEEDED(m_ctx->QueryInterface(__uuidof(ID3D11DeviceContext4), reinterpret_cast<void **>(&m_ctx4))))
        m_auxTh = std::thread([this, luid] { std::string m; m_aux = criarAuxiliar12(luid, m_hwnd, m); if (m_aux) m_auxPronto.store(m_aux.get(), std::memory_order_release); });
    m_cap.computeAssincrono = false; m_cap.indiretoMultiplo = false; m_cap.bc7 = m_nivel >= D3D_FEATURE_LEVEL_11_0; /* V80ws */ m_cap.tabelaTexturas = false; m_cap.geometria = false; /* V80zq: o SPIRV-Cross nao traduz o estagio de geometria para HLSL: recorte pelo caminho do Mac */ m_cap.misturaDupla = true;
    m_cap.escalas[m_cap.nEscalas++] = Escala::Desligada;
    // V80xk4: 8 amostradores (filtro e bordas) x 4 niveis do filtro anisotropico (bits 3-4: desligado, 4x, 8x, 16x): trocar no menu e so escolher outro
    for (int i = 0; i < 32; ++i) {
        D3D11_SAMPLER_DESC s = {}; s.Filter = (i & 1) ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
        s.AddressU = (i & 2) ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP; s.AddressV = (i & 4) ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
        s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; s.MaxLOD = (i & 1) ? 1000.0f : 0.0f; /* V80ws */ s.ComparisonFunc = D3D11_COMPARISON_NEVER;
        if ((i & 1) && i >= 8) { s.Filter = D3D11_FILTER_ANISOTROPIC; s.MaxAnisotropy = UINT(2 << (i >> 3)); }
        m_dev->CreateSamplerState(&s, &m_amostr[i]);
    }
    // memoria do quadro (vertices/indices/armazenamento) e anel de constantes
    const uint64_t tamAnel = 32ull << 20;
    D3D11_BUFFER_DESC bd = {}; bd.ByteWidth = UINT(tamAnel); bd.Usage = D3D11_USAGE_DYNAMIC; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER; if (!m_blocos) { bd.BindFlags |= D3D11_BIND_SHADER_RESOURCE; bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS; } // V80zq
    m_descAnel = bd; m_dev->CreateBuffer(&bd, nullptr, &m_anel); m_anelCpu.resize(tamAnel);
    { BufDx b; b.d.bytes = tamAnel; b.buf = m_anel; m_anelId = m_proxBuf++; m_bufs[m_anelId] = b; }
    D3D11_BUFFER_DESC cd = {}; cd.ByteWidth = m_tamConst; cd.Usage = D3D11_USAGE_DYNAMIC; cd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; cd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    m_dev->CreateBuffer(&cd, nullptr, &m_constantes);
    std::vector<int32_t> seq(65536); for (int32_t i = 0; i < 65536; ++i) seq[size_t(i)] = i;
    D3D11_BUFFER_DESC qd = {}; qd.ByteWidth = UINT(seq.size() * 4); qd.Usage = D3D11_USAGE_IMMUTABLE; qd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA qi = {}; qi.pSysMem = seq.data(); m_dev->CreateBuffer(&qd, &qi, &m_seq);
    std::fprintf(stderr, "[PX21-RHI-V80qm] Direct3D 11 (nivel %x): %s\n", unsigned(m_nivel), m_placa.c_str());
    return true;
}
DispositivoDx11::~DispositivoDx11() {
    if (m_auxTh.joinable()) m_auxTh.join();
    m_auxPronto.store(nullptr); for (Comum *c : {&m_cCor, &m_cProf, &m_cMov, &m_cSaida, &m_cFinal}) soltar(c->tex);
    if (m_ctx) m_ctx->Flush(); m_aux.reset(); soltar(m_cerca); soltar(m_ctx4); soltar(m_dev5); // V80zq
    for (auto &kv : m_imgs) { soltar(kv.second.srv); soltar(kv.second.rtv); soltar(kv.second.dsv); soltar(kv.second.tex); }
    for (auto &kv : m_bufs) if (kv.second.buf != m_anel) soltar(kv.second.buf);
    for (auto &kv : m_pipes) { soltar(kv.second.vs); soltar(kv.second.gs); soltar(kv.second.ps); soltar(kv.second.il); soltar(kv.second.bs); soltar(kv.second.ds); soltar(kv.second.rs); }
    for (auto &s : m_amostr) soltar(s);
    soltar(m_anel); soltar(m_constantes); soltar(m_seq); soltar(m_vsApres); soltar(m_psApres); soltar(m_cbApres);
    soltar(m_sc); soltar(m_ctx); soltar(m_dev);
}
ImgDx *DispositivoDx11::img(ImagemId i) {
    std::lock_guard<std::mutex> lk(m_mx);
    auto it = m_imgs.find(i); if (it == m_imgs.end()) return nullptr;
    ImgDx &im = it->second;
    if (!im.tex) {
        const bool prof = im.d.formato == Formato::D32F;
        D3D11_TEXTURE2D_DESC td = {}; td.Width = std::max(1u, im.d.largura); td.Height = std::max(1u, im.d.altura); td.MipLevels = std::max(1u, im.d.niveis); td.ArraySize = 1; // V80ws
        td.Format = dxFormato(im.d.formato); td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | ((im.d.uso & AlvoCor) ? D3D11_BIND_RENDER_TARGET : 0) | ((im.d.uso & AlvoProfundidade) ? D3D11_BIND_DEPTH_STENCIL : 0);
        m_dev->CreateTexture2D(&td, nullptr, &im.tex);
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = prof ? DXGI_FORMAT_R32_FLOAT : td.Format; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = td.MipLevels;
        m_dev->CreateShaderResourceView(im.tex, &sv, &im.srv);
        if (im.d.uso & AlvoCor) m_dev->CreateRenderTargetView(im.tex, nullptr, &im.rtv);
        if (im.d.uso & AlvoProfundidade) { D3D11_DEPTH_STENCIL_VIEW_DESC dv = {}; dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D; m_dev->CreateDepthStencilView(im.tex, &dv, &im.dsv); }
    }
    return &im;
}
ID3D11Buffer *DispositivoDx11::buf(BufferId b) {
    std::lock_guard<std::mutex> lk(m_mx);
    auto it = m_bufs.find(b); if (it == m_bufs.end()) return nullptr;
    BufDx &bd = it->second;
    if (!bd.buf) {
        D3D11_BUFFER_DESC d = {}; d.ByteWidth = UINT(std::max<uint64_t>((bd.d.bytes + 15) & ~15ull, 16)); d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = ((bd.d.uso & Vertices) ? D3D11_BIND_VERTEX_BUFFER : 0) | ((bd.d.uso & Indices) ? D3D11_BIND_INDEX_BUFFER : 0) |
                      ((bd.d.uso & Armazenamento) && !m_blocos ? D3D11_BIND_SHADER_RESOURCE : 0);
        if ((bd.d.uso & Armazenamento) && !m_blocos) d.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        if (bd.d.uso & Indireto) d.MiscFlags |= D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
        m_dev->CreateBuffer(&d, nullptr, &bd.buf);
    }
    return bd.buf;
}
Dispositivo::Transiente DispositivoDx11::transiente(uint64_t bytes, uint32_t alinh) {
    const uint64_t a = std::max<uint32_t>(alinh, 16u);
    uint64_t o = (m_anelUso + a - 1) / a * a;
    if (o + bytes > m_anelCpu.size()) { // V81w: nao cabe: bloco so deste pedido
        auto av = std::make_unique<Avulso>(); D3D11_BUFFER_DESC d = m_descAnel; d.ByteWidth = UINT(std::max<uint64_t>((bytes + 15u) & ~15ull, 16u));
        if (FAILED(m_dev->CreateBuffer(&d, nullptr, &av->buf))) std::fprintf(stderr, "[PX21-RHI-V81w] sem memoria para %llu bytes do quadro\n", (unsigned long long)bytes);
        av->cpu.resize(d.ByteWidth); BufDx b; b.d.bytes = d.ByteWidth; b.buf = av->buf;
        { std::lock_guard<std::mutex> lk(m_mx); av->id = m_proxBuf++; m_bufs[av->id] = b; }
        static unsigned n = 0; if (n++ < 3u) std::fprintf(stderr, "[PX21-RHI-V81w] memoria do quadro cheia: bloco extra de %u bytes\n", d.ByteWidth);
        m_avulsos.push_back(std::move(av)); return {m_avulsos.back()->id, 0, m_avulsos.back()->cpu.data()};
    }
    m_anelUso = o + bytes;
    return {m_anelId, o, m_anelCpu.data() + o};
}
void DispositivoDx11::enviarAnel() { // sobe o que foi escrito desde o ultimo envio (NO_OVERWRITE: o que ja foi desenhado fica intacto)
    for (auto &a : m_avulsos) if (!a->enviado && a->buf) { D3D11_MAPPED_SUBRESOURCE m; // V81w
        if (SUCCEEDED(m_ctx->Map(a->buf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { std::memcpy(m.pData, a->cpu.data(), a->cpu.size()); m_ctx->Unmap(a->buf, 0); }
        a->enviado = true; }
    if (m_anelUso <= m_anelEnviado) return;
    D3D11_MAPPED_SUBRESOURCE ms;
    if (SUCCEEDED(m_ctx->Map(m_anel, 0, m_anelEnviado == 0 ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &ms))) {
        std::memcpy(static_cast<uint8_t *>(ms.pData) + m_anelEnviado, m_anelCpu.data() + m_anelEnviado, size_t(m_anelUso - m_anelEnviado));
        m_ctx->Unmap(m_anel, 0);
    }
    m_anelEnviado = m_anelUso;
}
void DispositivoDx11::zerarAnel() { // V81w: fim do quadro: o anel recomeca e os blocos avulsos saem (o Direct3D 11 segura os que a placa ainda le)
    m_anelUso = m_anelEnviado = 0; m_constUso = 0; if (m_avulsos.empty()) return;
    std::lock_guard<std::mutex> lk(m_mx);
    for (auto &a : m_avulsos) { m_lista.esquecer(a->buf); m_bufs.erase(a->id); soltar(a->buf); }
    m_avulsos.clear();
}
PipeDx *DispositivoDx11::pipe(PipelineId id) {
    PipeDx *p;
    { std::lock_guard<std::mutex> lk(m_mx); auto it = m_pipes.find(id); if (it == m_pipes.end()) return nullptr; p = &it->second; }
    if (p->pronto || p->falhou) return p->falhou ? nullptr : p;
    const bool nivel11 = m_nivel >= D3D_FEATURE_LEVEL_11_0;
    bool temGs = false; for (auto &s : p->g.shaders) if (s.estagio == Estagio::Geometria) temGs = true;
    ID3DBlob *vsBlob = nullptr; std::string hv; // V81w
    for (const ShaderDesc &s : p->g.shaders) {
        std::string erro;
        const bool inverte = (s.estagio == Estagio::Geometria) || (s.estagio == Estagio::Vertice && !temGs);
        std::string hlsl = paraHlsl(s.fonte, s.estagio, nivel11 ? 50 : 40, inverte, p->g.especializacao, erro);
        if (hlsl.empty()) { std::fprintf(stderr, "[PX21-RHI-V80qm] HLSL '%s': %s\n", s.nome, erro.substr(0, 400).c_str()); p->falhou = true; return nullptr; }
        if (s.estagio == Estagio::Vertice) hv = hlsl;
        else if (s.estagio == Estagio::Pixel && !temGs) { std::string av; hlsl = casarEstagios(hv, hlsl, av); if (hv.empty()) av = "pixel antes do vertice"; if (!av.empty()) std::fprintf(stderr, "[PX21-RHI-V81w] '%s': %s\n", s.nome, av.c_str()); } // V81w
        const char *alvo = s.estagio == Estagio::Vertice ? (nivel11 ? "vs_5_0" : "vs_4_0") : s.estagio == Estagio::Pixel ? (nivel11 ? "ps_5_0" : "ps_4_0") : (nivel11 ? "gs_5_0" : "gs_4_0");
        ID3DBlob *b = nullptr, *e = nullptr;
        if (FAILED(D3DCompile(hlsl.data(), hlsl.size(), s.nome, nullptr, nullptr, "main", alvo, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e))) {
            std::fprintf(stderr, "[PX21-RHI-V80qm] D3DCompile '%s': %s\n", s.nome, e ? static_cast<const char *>(e->GetBufferPointer()) : "?"); soltar(e); p->falhou = true; return nullptr;
        }
        soltar(e);
        if (s.estagio == Estagio::Vertice) { m_dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &p->vs); vsBlob = b; continue; }
        if (s.estagio == Estagio::Geometria) m_dev->CreateGeometryShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &p->gs);
        else m_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &p->ps);
        soltar(b);
    }
    // entrada de vertices: TEXCOORD{local} (o SPIRV-Cross nomeia assim) + instancia base no local 15 (fluxo 3, por instancia)
    std::vector<D3D11_INPUT_ELEMENT_DESC> ie;
    for (const Atributo &a : p->g.atributos)
        ie.push_back({"TEXCOORD", a.local, dxAtributo(a.formato), a.fluxo, a.deslocamento,
                      (a.fluxo < p->g.fluxos.size() && p->g.fluxos[a.fluxo].porInstancia) ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA,
                      (a.fluxo < p->g.fluxos.size() && p->g.fluxos[a.fluxo].porInstancia) ? 1u : 0u});
    ie.push_back({"TEXCOORD", 15, DXGI_FORMAT_R32_SINT, 3, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1});
    if (vsBlob) { if (const HRESULT r = m_dev->CreateInputLayout(ie.data(), UINT(ie.size()), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &p->il); FAILED(r)) std::fprintf(stderr, "[PX21-RHI-V81w] entrada de vertices de '%s' recusada: %08x\n", p->g.nome, unsigned(r)); soltar(vsBlob); }
    D3D11_BLEND_DESC bd = {}; auto &rt = bd.RenderTarget[0];
    rt.RenderTargetWriteMask = p->g.mascaraCor & 0xF;
    if (p->g.mistura.liga) { rt.BlendEnable = TRUE; rt.BlendOp = dxOp(p->g.mistura.op); rt.SrcBlend = dxFator(p->g.mistura.src); rt.DestBlend = dxFator(p->g.mistura.dst);
                             rt.BlendOpAlpha = dxOp(p->g.mistura.opA); rt.SrcBlendAlpha = dxFator(p->g.mistura.srcA); rt.DestBlendAlpha = dxFator(p->g.mistura.dstA); }
    else { rt.SrcBlend = rt.SrcBlendAlpha = D3D11_BLEND_ONE; rt.DestBlend = rt.DestBlendAlpha = D3D11_BLEND_ZERO; rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD; }
    m_dev->CreateBlendState(&bd, &p->bs);
    D3D11_DEPTH_STENCIL_DESC dd = {}; dd.DepthEnable = p->g.testeProf || p->g.escreveProf; dd.DepthWriteMask = p->g.escreveProf ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc = p->g.testeProf ? dxCmp(p->g.comparaProf) : D3D11_COMPARISON_ALWAYS;
    m_dev->CreateDepthStencilState(&dd, &p->ds);
    D3D11_RASTERIZER_DESC rd = {}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = p->g.descartaCostas ? D3D11_CULL_BACK : D3D11_CULL_NONE;
    rd.FrontCounterClockwise = FALSE; // (como o Vulkan: o Y ja foi invertido no shader)
    rd.DepthClipEnable = p->g.limitaProfundidade ? FALSE : TRUE; rd.ScissorEnable = TRUE;
    m_dev->CreateRasterizerState(&rd, &p->rs);
    p->pronto = true;
    return p;
}

// ---- lista (contexto imediato) ----
void ListaDx11::abrirPasse(const PasseDesc &p) {
    auto *ctx = m_d.m_ctx;
    m_d.enviarAnel();
    ID3D11ShaderResourceView *nulos[6] = {}; ctx->PSSetShaderResources(0, 6, nulos); ctx->VSSetShaderResources(0, 6, nulos); ctx->GSSetShaderResources(0, 6, nulos); // alvo nao pode estar ligado como leitura
    ImgDx *cor = p.nCor ? m_d.img(p.cor[0].imagem) : nullptr, *prof = p.profundidade.imagem ? m_d.img(p.profundidade.imagem) : nullptr;
    ID3D11RenderTargetView *rtv = cor ? cor->rtv : nullptr;
    ctx->OMSetRenderTargets(rtv ? 1 : 0, rtv ? &rtv : nullptr, prof ? prof->dsv : nullptr);
    if (cor && p.cor[0].carregar == Carregar::Limpar) ctx->ClearRenderTargetView(cor->rtv, p.cor[0].limpar);
    if (prof && p.profundidade.carregar == Carregar::Limpar) ctx->ClearDepthStencilView(prof->dsv, D3D11_CLEAR_DEPTH, p.profundidade.limpar[0], 0);
    D3D11_VIEWPORT v = {0.0f, 0.0f, float(p.largura), float(p.altura), 0.0f, 1.0f}; ctx->RSSetViewports(1, &v);
    D3D11_RECT r = {0, 0, LONG(p.largura), LONG(p.altura)}; ctx->RSSetScissorRects(1, &r);
}
void ListaDx11::pipeline(PipelineId id) {
    auto *ctx = m_d.m_ctx; PipeDx *p = m_d.pipe(id); m_atual = p; if (!p) return;
    ctx->VSSetShader(p->vs, nullptr, 0); ctx->GSSetShader(p->gs, nullptr, 0); ctx->PSSetShader(p->ps, nullptr, 0);
    ctx->IASetInputLayout(p->il);
    ctx->IASetPrimitiveTopology(p->g.prim == Prim::Triangulos ? D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST : p->g.prim == Prim::Faixa ? D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP :
                                p->g.prim == Prim::Linhas ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST : D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    const float fator[4] = {0, 0, 0, 0}; ctx->OMSetBlendState(p->bs, fator, 0xFFFFFFFF); ctx->OMSetDepthStencilState(p->ds, 0); ctx->RSSetState(p->rs);
    // os fluxos de vertices valem para qualquer pipeline (contrato): religa com o passo deste pipeline
    for (UINT k = 0; k < 2 && k < p->g.fluxos.size(); ++k) if (m_vb[k]) { const UINT passo = p->g.fluxos[k].passo; ctx->IASetVertexBuffers(k, 1, &m_vb[k], &passo, &m_vbDesloc[k]); }
    const UINT passoSeq = 4, zero = 0; ctx->IASetVertexBuffers(3, 1, &m_d.m_seq, &passoSeq, &zero);
}
void ListaDx11::ligar(const Ligacao &l) {
    auto *ctx = m_d.m_ctx;
    m_d.enviarAnel();
    for (int k = 0; k < 2; ++k) if (l.vertices[k]) { m_vb[k] = m_d.buf(l.vertices[k]); m_vbDesloc[k] = UINT(l.deslocVertices[k]);
        if (m_atual && size_t(k) < m_atual->g.fluxos.size()) { const UINT passo = m_atual->g.fluxos[size_t(k)].passo; ctx->IASetVertexBuffers(UINT(k), 1, &m_vb[k], &passo, &m_vbDesloc[k]); } }
    if (l.indices) { m_idxFmt = l.indices32 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT; m_idxDesloc = UINT(l.deslocIndices); ctx->IASetIndexBuffer(m_d.buf(l.indices), m_idxFmt, m_idxDesloc); }
    // constantes (b0 do lote, b7 empurradas): copiadas no anel de constantes (offsets de 256 bytes do D3D11.1)
    auto colocar = [&](const void *dados, UINT bytes, UINT slot) {
        const UINT n16 = (bytes + 255u) / 256u * 16u; // em constantes de 16 bytes, multiplo de 16
        D3D11_MAPPED_SUBRESOURCE ms;
        if (SUCCEEDED(ctx->Map(m_d.m_constantes, 0, m_d.m_constUso == 0 ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &ms))) {
            std::memcpy(static_cast<uint8_t *>(ms.pData) + size_t(m_d.m_constUso) * 16u, dados, bytes); ctx->Unmap(m_d.m_constantes, 0); }
        const UINT primeira = m_d.m_constUso; m_d.m_constUso += n16;
        ctx->VSSetConstantBuffers1(slot, 1, &m_d.m_constantes, &primeira, &n16); ctx->GSSetConstantBuffers1(slot, 1, &m_d.m_constantes, &primeira, &n16);
        ctx->PSSetConstantBuffers1(slot, 1, &m_d.m_constantes, &primeira, &n16);
    };
    // V80zq: o anel so recomeca ANTES de uma ligacao inteira (recomecar no meio trocaria o conteudo do que acabou de ser ligado); no nivel 10 os registros entram aqui
    UINT bloco[2] = {0, 0}; if (m_d.m_blocos) for (int k = 0; k < 2; ++k) if (m_d.daMemoria(l.armazenamento[k])) bloco[k] = std::min<UINT>(l.bytesArmazenamento[k] ? UINT(l.bytesArmazenamento[k]) : 16u, 65536u);
    const bool recomeca = (m_d.m_constUso + 64u) * 16u + l.bytesConstantes + bloco[0] + bloco[1] + 1024u > m_d.m_tamConst; if (recomeca) m_d.m_constUso = 0;
    for (int k = 0; k < 2; ++k) if (bloco[k]) colocar(m_d.daMemoria(l.armazenamento[k]) + l.deslocArmazenamento[k], bloco[k], UINT(1 + k)); // b1 = registros, b2 = lotes
    if (const uint8_t *cpu = l.constantes ? m_d.daMemoria(l.constantes) : nullptr) // o bloco do lote vem na memoria do quadro (o Gravador usa um transiente): vai para o anel de constantes (b0)
        colocar(cpu + l.deslocConstantes, l.bytesConstantes ? l.bytesConstantes : 16u, 0);
    if (l.ligaTexturas || l.nEmpurradas) { uint8_t pc[128] = {}; if (l.ligaTexturas) std::memcpy(pc, l.texturas, 16); if (l.nEmpurradas) std::memcpy(pc + 16, l.empurradas, l.nEmpurradas); colocar(pc, 128, 7); }
    if (!m_d.m_blocos) for (int k = 0; k < 2; ++k) if (l.armazenamento[k]) { // SRV "raw" sobre a fatia (criada por uso; o D3D11 nao tem descritor sem objeto)
        ID3D11Buffer *b = m_d.buf(l.armazenamento[k]); if (!b) continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = DXGI_FORMAT_R32_TYPELESS; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
        sv.BufferEx.FirstElement = UINT(l.deslocArmazenamento[k] / 4); sv.BufferEx.NumElements = UINT((l.bytesArmazenamento[k] ? l.bytesArmazenamento[k] : 16) / 4); sv.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
        ID3D11Device *dev = nullptr; ctx->GetDevice(&dev); ID3D11ShaderResourceView *v = nullptr; dev->CreateShaderResourceView(b, &sv, &v); dev->Release();
        ctx->VSSetShaderResources(UINT(4 + k), 1, &v); ctx->GSSetShaderResources(UINT(4 + k), 1, &v); ctx->PSSetShaderResources(UINT(4 + k), 1, &v); soltar(v);
    }
    if (l.ligaTexturas) for (int k = 0; k < 4; ++k) {
        DispositivoDx11::Entrada e{0, 0};
        { std::lock_guard<std::mutex> lk(m_d.m_mx); if (l.texturas[k] < m_d.m_tabela.size()) e = m_d.m_tabela[l.texturas[k]]; }
        ImgDx *im = e.img ? m_d.img(e.img) : nullptr; ID3D11ShaderResourceView *v = im ? im->srv : nullptr;
        ctx->PSSetShaderResources(UINT(k), 1, &v); ctx->PSSetSamplers(UINT(k), 1, &m_d.m_amostr[e.s & 31]);
    }
}
void ListaDx11::recorte(const Retangulo &r) { D3D11_RECT d = {r.x, r.y, LONG(r.x + int32_t(r.w)), LONG(r.y + int32_t(r.h))}; m_d.m_ctx->RSSetScissorRects(1, &d); }
void ListaDx11::desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) { m_d.enviarAnel(); m_d.m_ctx->DrawInstanced(v, i, p, pi); }
void ListaDx11::desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) { m_d.enviarAnel(); m_d.m_ctx->DrawIndexedInstanced(n, i, p, bv, pi); }
void ListaDx11::desenharIndireto(BufferId, uint64_t, uint32_t, bool) {} // (capacidades: indiretoMultiplo = falso -> o Gravador usa o laco)
void ListaDx11::copiarImagem(ImagemId de, ImagemId para, const Retangulo &r, int32_t dx, int32_t dy) {
    ImgDx *a = m_d.img(de), *b = m_d.img(para); if (!a || !b) return;
    D3D11_BOX bx = {UINT(r.x), UINT(r.y), 0, UINT(r.x) + r.w, UINT(r.y) + r.h, 1};
    m_d.m_ctx->CopySubresourceRegion(b->tex, 0, UINT(dx), UINT(dy), 0, a->tex, 0, &bx);
}
void ListaDx11::copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) {
    m_d.enviarAnel();
    D3D11_BOX bx = {UINT(dd), 0, 0, UINT(dd + bytes), 1, 1};
    m_d.m_ctx->CopySubresourceRegion(m_d.buf(para), 0, UINT(dp), 0, 0, m_d.buf(de), 0, &bx);
}
void ListaDx11::enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) { // V80ws
    ImgDx *b = m_d.img(para); if (!b || !b->tex || b->d.formato != Formato::BC7) return;
    uint32_t w = std::max(1u, b->d.largura), h = std::max(1u, b->d.altura); const uint8_t *p = static_cast<const uint8_t *>(dados); uint64_t pos = 0;
    for (uint32_t n = 0; n < b->d.niveis; ++n) {
        const uint32_t passo = (w + 3u) / 4u * 16u; const uint64_t tam = uint64_t(passo) * ((h + 3u) / 4u); if (pos + tam > bytes) return;
        m_d.m_ctx->UpdateSubresource(b->tex, n, nullptr, p + pos, passo, 0); pos += tam; w = std::max(1u, w / 2u); h = std::max(1u, h / 2u);
    }
}
void ListaDx11::enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) { // V80zi
    ImgDx *b = m_d.img(para); if (!b || !b->tex || b->d.formato != Formato::BC7 || nivel >= b->d.niveis) return;
    const uint32_t w = std::max(1u, b->d.largura >> nivel), h = std::max(1u, b->d.altura >> nivel), y = linha * 4u; if (y >= h) return;
    const uint32_t alt = std::min(linhas * 4u, h - y), nl = (alt + 3u) / 4u, passo = (w + 3u) / 4u * 16u;
    D3D11_BOX bx = {0, UINT(y), 0, UINT((w + 3u) & ~3u), UINT(y + ((alt + 3u) & ~3u)), 1}; // (nivel inteiro: sem caixa, para os menores que um bloco)
    m_d.m_ctx->UpdateSubresource(b->tex, nivel, y == 0u && alt == h ? nullptr : &bx, dados, passo, 0); (void)nl;
}
void ListaDx11::enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t) {
    ImgDx *b = m_d.img(para); if (!b) return;
    D3D11_BOX bx = {UINT(r.x), UINT(r.y), 0, UINT(r.x) + r.w, UINT(r.y) + r.h, 1};
    m_d.m_ctx->UpdateSubresource(b->tex, 0, &bx, rgba, r.w * 4u, 0);
}

void DispositivoDx11::lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) {
    out.assign(size_t(r.w) * r.h, 0u);
    ImgDx *im = img(i); if (!im) return;
    D3D11_TEXTURE2D_DESC td = {}; td.Width = r.w; td.Height = r.h; td.MipLevels = 1; td.ArraySize = 1; td.Format = dxFormato(im->d.formato); td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *st = nullptr; if (FAILED(m_dev->CreateTexture2D(&td, nullptr, &st))) return;
    D3D11_BOX bx = {UINT(r.x), UINT(r.y), 0, UINT(r.x) + r.w, UINT(r.y) + r.h, 1};
    m_ctx->CopySubresourceRegion(st, 0, 0, 0, 0, im->tex, 0, &bx);
    D3D11_MAPPED_SUBRESOURCE ms;
    if (SUCCEEDED(m_ctx->Map(st, 0, D3D11_MAP_READ, 0, &ms))) {
        for (uint32_t y = 0; y < r.h; ++y) std::memcpy(out.data() + size_t(y) * r.w, static_cast<const uint8_t *>(ms.pData) + size_t(y) * ms.RowPitch, size_t(r.w) * 4u);
        m_ctx->Unmap(st, 0);
    }
    soltar(st);
}
void DispositivoDx11::apresentar(ImagemId origem, const Retangulo &area, Escala escala) {
    enviarAnel();
    { const bool meio = px21menu::geracaoAtiva() && ((geradores() >> px21menu::geracaoQuadros()) & 1u); std::string mot; // V80zq: com a geracao de quadros quem mostra e o Direct3D 12
      ImgDx *o = img(origem); const bool pode = meio && o && o->d.formato == Formato::RGBA8 && comum(m_cFinal, o->d.largura, o->d.altura, Partilha::Cor);
      if (pode) {
          if (!m_telaNo12) { m_ctx->ClearState(); soltar(m_sc); m_ctx->Flush(); m_telaNo12 = true; } // uma janela so pode ter uma tela
          m_ctx->CopyResource(m_cFinal.tex, o->tex); m_ctx4->Signal(m_cerca, ++m_valor); m_ctx->Flush(); m_aux->esperar(m_valor);
          m_aux->disp().apresentar(m_cFinal.id, area, escala); m_aux->sinalizar(++m_valor); m_ctx4->Wait(m_cerca, m_valor); // o 11 so volta a escrever nas imagens comuns depois da leitura
          zerarAnel(); return; }
      if (m_telaNo12) { m_aux->largarTela(); m_telaNo12 = false; }
      if (!m_sc && !criarTela(mot)) { zerarAnel(); return; } }
    int W = 0, H = 0; SDL_GetWindowSizeInPixels(static_cast<SDL_Window *>(px21janela::janelaSdlV80qc()), &W, &H);
    DXGI_SWAP_CHAIN_DESC1 sd; m_sc->GetDesc1(&sd);
    if (W > 0 && H > 0 && (UINT(W) != sd.Width || UINT(H) != sd.Height)) { m_ctx->OMSetRenderTargets(0, nullptr, nullptr); m_sc->ResizeBuffers(0, UINT(W), UINT(H), DXGI_FORMAT_UNKNOWN, 0); }
    ID3D11Texture2D *bb = nullptr; m_sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&bb));
    ID3D11RenderTargetView *rtv = nullptr; m_dev->CreateRenderTargetView(bb, nullptr, &rtv);
    const float preto[4] = {0, 0, 0, 1}; m_ctx->ClearRenderTargetView(rtv, preto);
    if (!m_vsApres) {
        static const char *kV = "struct S { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
                                "S main(uint id : SV_VertexID) { S s; float2 q = float2((id << 1) & 2, id & 2); s.uv = q; s.p = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); return s; }\n";
        static const char *kP = "Texture2D t : register(t0); SamplerState a : register(s0); cbuffer C : register(b0) { float4 area; float2 tam; };\n"
                                "float4 main(float4 p : SV_Position, float2 uv : TEXCOORD0) : SV_Target { return float4(t.Sample(a, (area.xy + uv * area.zw) / tam).rgb, 1); }\n";
        ID3DBlob *b = nullptr;
        if (SUCCEEDED(D3DCompile(kV, std::strlen(kV), "apres_v", nullptr, nullptr, "main", "vs_4_0", 0, 0, &b, nullptr))) { m_dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &m_vsApres); soltar(b); }
        if (SUCCEEDED(D3DCompile(kP, std::strlen(kP), "apres_p", nullptr, nullptr, "main", "ps_4_0", 0, 0, &b, nullptr))) { m_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &m_psApres); soltar(b); }
        D3D11_BUFFER_DESC cd = {}; cd.ByteWidth = 32; cd.Usage = D3D11_USAGE_DYNAMIC; cd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; cd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        m_dev->CreateBuffer(&cd, nullptr, &m_cbApres);
    }
    ImgDx *src = img(origem);
    if (src && m_vsApres && m_psApres) {
        const float sw = float(std::max(1u, area.w)), sh = float(std::max(1u, area.h));
        uint32_t owXj = 0, ohXj = 0; px21menu::tamanhoImagem(float(W), float(H), sw, sh, owXj, ohXj); float dw = float(owXj), dh = float(ohXj); // V80xj: conta unica, em pixels inteiros
        (void)escala; // V80yu: a imagem pronta (FSR 1) ja tem o tamanho do encaixe: igual = 1:1; tela 1 linha maior/menor = encaixa (antes andava 1 px)
        D3D11_MAPPED_SUBRESOURCE ms;
        if (SUCCEEDED(m_ctx->Map(m_cbApres, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { const float c[8] = {float(area.x), float(area.y), sw, sh, float(src->d.largura), float(src->d.altura), 0, 0}; std::memcpy(ms.pData, c, 32); m_ctx->Unmap(m_cbApres, 0); }
        m_ctx->OMSetRenderTargets(1, &rtv, nullptr);
        D3D11_VIEWPORT v = {std::floor((float(W) - dw) * 0.5f), std::floor((float(H) - dh) * 0.5f), dw, dh, 0.0f, 1.0f}; m_ctx->RSSetViewports(1, &v);
        D3D11_RECT rr = {0, 0, W, H}; m_ctx->RSSetScissorRects(1, &rr); m_ctx->RSSetState(nullptr); m_ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF); m_ctx->OMSetDepthStencilState(nullptr, 0);
        m_ctx->IASetInputLayout(nullptr); m_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_ctx->VSSetShader(m_vsApres, nullptr, 0); m_ctx->GSSetShader(nullptr, nullptr, 0); m_ctx->PSSetShader(m_psApres, nullptr, 0);
        m_ctx->PSSetShaderResources(0, 1, &src->srv); m_ctx->PSSetSamplers(0, 1, &m_amostr[1]); m_ctx->PSSetConstantBuffers(0, 1, &m_cbApres);
        m_ctx->Draw(3, 0);
        ID3D11ShaderResourceView *nulo = nullptr; m_ctx->PSSetShaderResources(0, 1, &nulo);
    }
    soltar(rtv); soltar(bb);
    // V80ro: VSync vale na hora (menu): ligado = 1 (segue os Hz do monitor); desligado = 0 (flip sem esperar, sem rasgo)
    m_sc->Present(px21menu::vsync() ? 1u : 0u, 0);
    zerarAnel(); // (a proxima escrita usa DISCARD: o driver cuida da memoria em voo)
}

} // namespace

// PX21 V80ui: ha placa com Direct3D 11 (mesmos niveis de iniciar)?
bool testarD3D11(std::string &motivo) {
    const D3D_FEATURE_LEVEL niveis[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    ID3D11Device *d = nullptr; ID3D11DeviceContext *c = nullptr; D3D_FEATURE_LEVEL n{};
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, niveis, 3, D3D11_SDK_VERSION, &d, &n, &c))) { motivo = "nenhuma placa"; return false; }
    if (c) c->Release(); if (d) d->Release();
    return true;
}
std::unique_ptr<Dispositivo> criarD3D11(std::string &motivo) {
    auto d = std::make_unique<DispositivoDx11>();
    if (!d->iniciar(motivo)) return nullptr;
    return d;
}

} // namespace px21rhi
#endif
