#define PX21_WINDOWS_INTEIRO 1 // V81w: antes de qualquer cabecalho
// PX21 V80qo (etapa 9b, passo d): BACKEND DIRECT3D 12 DA INTERFACE NOVA (px21rhi). Integrado no codigo; so compila no Windows (conferido
// aqui com o MinGW; teste de verdade depois da etapa 20). Mesmo modelo do backend Vulkan:
//  - 3 quadros em voo (alocador + lista de comandos por quadro, cerca), memoria do quadro num heap de ENVIO mapeado (vertices, indices,
//    constantes e armazenamento pelo endereco da placa: root descriptors, sem criar vistas por desenho);
//  - root signature: b7 = root constants (as "constantes empurradas", 32 dwords), b0 = CBV raiz, t4/t5 = SRV raiz (so leitura),
//    t0..t3 + s0..s3 = tabelas de descritores (as 4 texturas dos slots do desenho, copiadas para o heap visivel do quadro);
//  - estados das imagens com barreiras explicitas (como no Vulkan); desenho indireto em lote = ExecuteIndirect;
//  - apresentacao: swapchain DXGI flip; VSync do menu na hora (Present(1|0), V80ro).
// Shaders: corpo do contrato -> HLSL 5.1 (px21_rhi_hlsl.cpp) -> D3DCompile (vs/ps/gs_5_1).
#if defined(_WIN32)
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_menu.h" // V80rl
#include "runtime/reescrita/px21_janela.h"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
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

#include "px21_xess_d3d12.h" // V80zn
#include "px21_ampl_dx12.h" // V80zq: FSR 3.1/4, DLSS e Reflex
#include "px21_ponte_dx.h"
#include <chrono>
#include <condition_variable>
#include <deque>
#include "runtime/reescrita/px21_reflex.h"
#include <atomic>
#include <thread>

namespace px21rhi {
std::string paraHlsl(const std::string &corpo, Estagio e, unsigned modelo, bool inverterY, const std::vector<Especializacao> &esp, std::string &erro);
std::string casarEstagios(const std::string &vs, const std::string &ps, std::string &aviso); // V81w
namespace {

template <class T> void soltar(T *&p) { if (p) { p->Release(); p = nullptr; } }
constexpr UINT kQuadros = 3;
constexpr UINT kTexVisiveis = 4 * 4096; // descritores de textura visiveis por quadro (4 por desenho)

DXGI_FORMAT dx12Formato(Formato f) {
    switch (f) { case Formato::BC7: return DXGI_FORMAT_BC7_UNORM; /* V80ws */ case Formato::RGBA8: return DXGI_FORMAT_R8G8B8A8_UNORM; case Formato::BGRA8: return DXGI_FORMAT_B8G8R8A8_UNORM;
                 case Formato::D32F: return DXGI_FORMAT_R32_TYPELESS; case Formato::RG16F: return DXGI_FORMAT_R16G16_FLOAT;
                 case Formato::RGBA16F: return DXGI_FORMAT_R16G16B16A16_FLOAT; case Formato::R32U: return DXGI_FORMAT_R32_UINT; }
    return DXGI_FORMAT_R8G8B8A8_UNORM;
}
D3D12_BLEND dx12Fator(Fator f) {
    switch (f) { case Fator::Zero: return D3D12_BLEND_ZERO; case Fator::Um: return D3D12_BLEND_ONE; case Fator::AlfaFonte: return D3D12_BLEND_SRC_ALPHA;
                 case Fator::UmMenosAlfaFonte: return D3D12_BLEND_INV_SRC_ALPHA; case Fator::AlfaDestino: return D3D12_BLEND_DEST_ALPHA;
                 case Fator::UmMenosAlfaDestino: return D3D12_BLEND_INV_DEST_ALPHA; case Fator::Alfa1Fonte: return D3D12_BLEND_SRC1_ALPHA;
                 case Fator::UmMenosAlfa1Fonte: return D3D12_BLEND_INV_SRC1_ALPHA; case Fator::CorFonte: return D3D12_BLEND_SRC_COLOR; case Fator::CorDestino: return D3D12_BLEND_DEST_COLOR; }
    return D3D12_BLEND_ONE;
}
D3D12_BLEND_OP dx12Op(Operacao o) {
    switch (o) { case Operacao::Soma: return D3D12_BLEND_OP_ADD; case Operacao::Subtrai: return D3D12_BLEND_OP_SUBTRACT; case Operacao::SubtraiInverso: return D3D12_BLEND_OP_REV_SUBTRACT;
                 case Operacao::Min: return D3D12_BLEND_OP_MIN; case Operacao::Max: return D3D12_BLEND_OP_MAX; }
    return D3D12_BLEND_OP_ADD;
}
D3D12_COMPARISON_FUNC dx12Cmp(Comparacao c) {
    switch (c) { case Comparacao::Nunca: return D3D12_COMPARISON_FUNC_NEVER; case Comparacao::Sempre: return D3D12_COMPARISON_FUNC_ALWAYS; case Comparacao::Menor: return D3D12_COMPARISON_FUNC_LESS;
                 case Comparacao::MenorIgual: return D3D12_COMPARISON_FUNC_LESS_EQUAL; case Comparacao::Maior: return D3D12_COMPARISON_FUNC_GREATER;
                 case Comparacao::MaiorIgual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL; case Comparacao::Igual: return D3D12_COMPARISON_FUNC_EQUAL; }
    return D3D12_COMPARISON_FUNC_ALWAYS;
}
DXGI_FORMAT dx12Atributo(FormatoAtributo f) {
    switch (f) { case FormatoAtributo::F1: return DXGI_FORMAT_R32_FLOAT; case FormatoAtributo::F2: return DXGI_FORMAT_R32G32_FLOAT;
                 case FormatoAtributo::F3: return DXGI_FORMAT_R32G32B32_FLOAT; case FormatoAtributo::F4: return DXGI_FORMAT_R32G32B32A32_FLOAT;
                 case FormatoAtributo::U8x4: return DXGI_FORMAT_R8G8B8A8_UINT; case FormatoAtributo::U8x4Norm: return DXGI_FORMAT_R8G8B8A8_UNORM;
                 case FormatoAtributo::I16x4Norm: return DXGI_FORMAT_R16G16B16A16_SNORM; case FormatoAtributo::U32x4: return DXGI_FORMAT_R32G32B32A32_UINT;
                 case FormatoAtributo::I32x4: return DXGI_FORMAT_R32G32B32A32_SINT; case FormatoAtributo::U16x2: return DXGI_FORMAT_R16G16_UINT; }
    return DXGI_FORMAT_R32G32B32A32_FLOAT;
}

struct ImgD12 { ImagemDesc d; ID3D12Resource *res = nullptr; D3D12_RESOURCE_STATES est = D3D12_RESOURCE_STATE_COMMON; UINT srv = ~0u, rtv = ~0u, dsv = ~0u; bool partilhada = false; /* V80zq */ };
struct BufD12 { BufferDesc d; ID3D12Resource *res = nullptr; uint8_t *ptr = nullptr; D3D12_RESOURCE_STATES est = D3D12_RESOURCE_STATE_COMMON; };
struct PipeD12 { PipelineGraficoDesc g; PipelineComputeDesc c; bool compute = false, pronto = false, falhou = false; ID3D12PipelineState *pso = nullptr; };

class DispositivoD12;
class ListaD12 final : public Lista {
public:
    explicit ListaD12(DispositivoD12 &d) : m_d(d) {}
    void abrirPasse(const PasseDesc &p) override;
    void fecharPasse() override {}
    void pipeline(PipelineId p) override;
    void ligar(const Ligacao &l) override;
    void recorte(const Retangulo &r) override;
    void desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) override;
    void desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) override;
    void desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) override;
    void despachar(uint32_t x, uint32_t y, uint32_t z) override;
    void copiarImagem(ImagemId de, ImagemId para, const Retangulo &src, int32_t dx, int32_t dy) override;
    void copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) override;
    void enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t escala) override;
    void enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) override; // V80ws
    void enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) override; // V80zi
    PipeD12 *m_atual = nullptr; D3D12_VERTEX_BUFFER_VIEW m_vb[2] = {}; bool m_temVb[2] = {false, false};
private:
    DispositivoD12 &m_d;
};

class DispositivoD12 final : public Dispositivo {
public:
    ~DispositivoD12() override;
    bool iniciar(std::string &motivo, const LUID *so = nullptr, HWND janela = nullptr); // V80zq: so = placa do Direct3D 11 (dispositivo auxiliar: sem tela ate a geracao ligar)
    Api api() const override { return Api::D3D12; }
    const char *placa() const override { return m_placa.c_str(); }
    const Capacidades &capacidades() const override { return m_cap; }
    BufferId criarBuffer(const BufferDesc &d) override;
    ImagemId criarImagem(const ImagemDesc &d) override;
    void destruir(BufferId b) override;
    void destruirImagem(ImagemId i) override;
    void *mapear(BufferId b) override { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); return it == m_bufs.end() ? nullptr : it->second.ptr; }
    TexturaIndice indiceTextura(ImagemId i, const Amostragem &a) override {
        const uint8_t s = uint8_t((a.filtro == Filtro::Linear ? 1 | (px21menu::anisotropia() << 3) /* V80xk4 */ : 0) | (a.u == Borda::Repete ? 2 : 0) | (a.v == Borda::Repete ? 4 : 0));
        std::lock_guard<std::mutex> lk(m_mx);
        auto it = m_indices.find({i, s}); if (it != m_indices.end()) return it->second;
        m_tabela.push_back({i, s}); const TexturaIndice idx = TexturaIndice(m_tabela.size() - 1); m_indices[{i, s}] = idx; return idx;
    }
    PipelineId criarPipeline(const PipelineGraficoDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].g = d; return id; }
    PipelineId criarPipeline(const PipelineComputeDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].c = d; m_pipes[id].compute = true; return id; }
    void comecarQuadro(const QuadroDesc &) override { garantirQuadro(); }
    Lista &lista() override { garantirQuadro(); return m_lista; }
    Lista &listaCompute() override { garantirQuadro(); return m_lista; }
    Lista &listaOrdenada() override { garantirQuadro(); return m_lista; }
    Transiente transiente(uint64_t bytes, uint32_t alinh) override;
    void esperarOcioso() override { enviar(); esperarTudo(); garantirQuadro(); }
    void lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) override;
    void apresentar(ImagemId origem, const Retangulo &area, Escala escala) override;
    // PX21 V80zq: AMPLIACAO TEMPORAL E GERACAO DE QUADROS, o mesmo contrato do Vulkan. FSR 3.1/4 e DLSS: px21_ampl_dx12.h; XeSS: px21_xess_d3d12.h.
    // FSR e DLSS so calculam o quadro do meio: quem mostra no ritmo certo e a thread ritmar(). No XeSS quem mostra e a tela da Intel (V80zn).
    uint32_t escalasExtras() const override { return m_extras.load(std::memory_order_acquire); }
    bool escolherTemporal(Escala e) override { if (!((escalasExtras() >> int(e)) & 1u)) return false; m_tipo = e; return true; }
    uint32_t geradores() const override { uint32_t b = m_gers.load(std::memory_order_acquire) & ~m_gFalhou;
#ifdef PX21_TEM_XESS12
        if (!m_xfFalhou) b |= ((1u << std::min(m_xfMax.load(std::memory_order_acquire), 3u)) - 1u) << 6; // bits 6 a 8 = 2x a 4x
#endif
        return b; }
    int temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override;
    void tremorTemporal(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) override;
    bool ampliarTemporal(const AmpliacaoTemporal &a) override;
    void pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) override;
    void idDoQuadro(uint64_t id) override { m_xfQuadro = id; }
    void enviarSemMostrar() override { enviar(); }
    // dispositivo auxiliar do Direct3D 11 (px21_ponte_dx.h)
    ImagemId partilhar(uint32_t w, uint32_t h, Partilha p, HANDLE &alca);
    HANDLE alcaCerca() { HANDLE h = nullptr; if (!m_cerca11 && FAILED(m_dev->CreateFence(0, D3D12_FENCE_FLAG_SHARED, __uuidof(ID3D12Fence), reinterpret_cast<void **>(&m_cerca11)))) return nullptr; m_dev->CreateSharedHandle(m_cerca11, nullptr, GENERIC_ALL, nullptr, &h); return h; }
    void esperar11(uint64_t v) { enviar(); m_fila->Wait(m_cerca11, v); }
    void sinalizar11(uint64_t v) { enviar(); m_fila->Signal(m_cerca11, v); }
    void largarTela();

    // usados pela lista
    ID3D12GraphicsCommandList *cl() { return m_q[m_qi].cl; }
    ImgD12 *img(ImagemId i);
    BufD12 *buf(BufferId b);
    PipeD12 *pipe(PipelineId p);
    void estado(ID3D12Resource *r, D3D12_RESOURCE_STATES &atual, D3D12_RESOURCE_STATES novo);
    D3D12_CPU_DESCRIPTOR_HANDLE cpuSrv(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = m_heapSrvCpu->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * m_tamSrv; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE cpuRtv(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = m_heapRtv->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * m_tamRtv; return h; }
    D3D12_CPU_DESCRIPTOR_HANDLE cpuDsv(UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = m_heapDsv->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * m_tamDsv; return h; }
    D3D12_GPU_DESCRIPTOR_HANDLE ligarTexturas(const TexturaIndice t[4], D3D12_GPU_DESCRIPTOR_HANDLE &amostras);
    ID3D12RootSignature *m_raiz = nullptr; ID3D12CommandSignature *m_assinIdx = nullptr, *m_assinSemIdx = nullptr;
    struct Entrada { ImagemId img; uint8_t s; };
    std::vector<Entrada> m_tabela; std::mutex m_mx;
    ID3D12Device *m_dev = nullptr;
private:
    struct Quadro { ID3D12CommandAllocator *aloc = nullptr; ID3D12GraphicsCommandList *cl = nullptr; UINT64 cerca = 0; ID3D12Resource *envio = nullptr; uint8_t *envioPtr = nullptr;
                    UINT64 envioUso = 0; UINT texUso = 0; std::vector<ID3D12Resource *> lixo; std::vector<BufferId> avulsos; /* V81w */ };
    void garantirQuadro();
    void enviar();
    void ligarRaiz(); // V80zn: heaps e root signature (o XeSS troca os dois ao gravar)
    bool criarTela(bool gerada, std::string &motivo); // V80zn: a tela comum ou a da Intel (geracao de quadros)
    void vistasDaTela(); HWND m_janela = nullptr; bool m_meio = false; void mostrarComMeio(ImagemId origem, const Retangulo &area); // V80zq
    void prepararMostrador(); void pintar(const D3D12_CPU_DESCRIPTOR_HANDLE &rtv, ImagemId origem, const Retangulo &area, UINT telaW, UINT telaH, int32_t &x, int32_t &y, uint32_t &w, uint32_t &h);
    // V80zq: ampliador (FSR 3.1, FSR 4, DLSS ou XeSS) e gerador, preparados em outra thread (compilar os programas demora)
    std::atomic<uint32_t> m_extras{0}, m_gers{0}; std::thread m_prova; Escala m_tipo = Escala::Desligada;
    std::unique_ptr<px21dx12::Ampliador> m_amp, m_ampNovo; std::thread m_ampTh; std::atomic<int> m_ampEst{0}; Escala m_ampQual = Escala::Desligada, m_ampQualNovo = Escala::Desligada; uint32_t m_ampFalhou = 0; // 1 = preparando, 2 = pronto, 3 = falhou
    std::unique_ptr<px21dx12::Gerador> m_ger, m_gerNovo; std::thread m_gerTh; std::atomic<int> m_gerEst{0}; uint32_t m_gerQual = 0, m_gerQualNovo = 0, m_gFalhou = 0; // qual: 1 FSR 3, 2 FSR 4, 3 DLSS
    static uint32_t tipoFg(uint32_t q) { return q >= 3u && q <= 5u ? 3u : q; } static uint32_t bitsFg(uint32_t t) { return t == 3u ? 7u << 3 : 1u << t; }
    AmpliacaoTemporal m_xfA; ImagemId m_xfSem = 0, m_sai[3] = {0, 0, 0}; uint32_t m_xfW = 0, m_xfH = 0; float m_antes[16]{}; bool m_xfPedido = false; uint32_t m_pedQual = 0; uint64_t m_xfQuadro = 0, m_fgNum = 0;
    uint32_t gravarMeio(ImagemId final_, uint32_t total);
    ID3D12Fence *m_cerca11 = nullptr; std::vector<ImagemId> m_partilhadas; bool m_auxiliar = false; uint64_t m_tamEnvio = 32ull << 20;
    // ritmo: o jogo compoe cada quadro (do meio e verdadeiro) numa imagem do tamanho da tela; esta thread copia para a tela e mostra na hora marcada. O Direct3D 12
    // so deixa escrever na imagem ATUAL da tela, por isso a copia e a troca ficam as duas aqui.
    static constexpr uint32_t kVagas = 3;
    struct Vaga { ImagemId img[4] = {0, 0, 0, 0}; uint32_t naFila = 0; UINT64 cerca = 0; };
    struct Pendente { ID3D12Resource *de; uint32_t vaga; std::chrono::steady_clock::time_point quando; uint64_t id; bool verdadeiro, vsync; };
    Vaga m_vagas[kVagas]; uint32_t m_vaga = 0; UINT m_vagaW = 0, m_vagaH = 0; std::deque<Pendente> m_pend; bool m_mostrando = false, m_ritmoFim = false; std::mutex m_ritmoMx; std::condition_variable m_ritmoCv; std::thread m_ritmoTh;
    ID3D12CommandAllocator *m_rAloc[4] = {}; ID3D12GraphicsCommandList *m_rCl = nullptr; ID3D12Fence *m_rCerca = nullptr; HANDLE m_rEvento = nullptr, m_vagaEvento = nullptr; UINT64 m_rValor = 0, m_rUso[4] = {}; UINT m_rI = 0;
    std::chrono::steady_clock::time_point m_fgUlt{}; double m_fgInt = 0.0; uint64_t m_fgFeitos = 0, m_fgSemEspaco = 0;
    void ritmar(); void drenar(); // drenar: tudo o que estava na fila foi mostrado e a placa terminou
    px21dx12::Reflex m_reflex; bool m_rxLigado = false; std::mutex m_rxMx;
    static void rxInicio(void *eu, uint64_t terminou) { auto &d = *static_cast<DispositivoD12 *>(eu); std::lock_guard<std::mutex> lk(d.m_rxMx); if (d.m_rxLigado) d.m_reflex.virada(terminou); }
    void ajustarReflex(bool quer) { if (quer == m_rxLigado || (quer && m_rxRecusou)) return; if (quer) { if (!m_reflex.ligar(m_dev)) { m_rxRecusou = true; return; } { std::lock_guard<std::mutex> lk(m_rxMx); m_rxLigado = true; } px21reflex::ligar(&DispositivoD12::rxInicio, this); }
        else { px21reflex::ligar(nullptr, nullptr); std::lock_guard<std::mutex> lk(m_rxMx); m_rxLigado = false; m_reflex.desligar(); }
        std::fprintf(stderr, "[PX21-REFLEX-V80zq] Direct3D 12: %s\n", quer ? "ligado" : "desligado"); } bool m_rxRecusou = false;
#ifdef PX21_TEM_XESS12
    std::atomic<uint32_t> m_xfMax{0};
    std::unique_ptr<px21xe12::Gerador> m_xf; bool m_xfFalhou = false; uint32_t m_xfUltimo = 0; std::mutex m_xfMx; // m_xfMx: a thread do jogo espera no XeLL
    static void xellInicio(void *eu, uint64_t terminou) { auto &d = *static_cast<DispositivoD12 *>(eu); std::lock_guard<std::mutex> lk(d.m_xfMx); if (!d.m_xf) return;
        d.m_xf->marcar(uint32_t(terminou), XELL_SIMULATION_END); d.m_xf->dormir(uint32_t(terminou + 1u)); d.m_xf->marcar(uint32_t(terminou + 1u), XELL_SIMULATION_START); d.m_xf->marcar(uint32_t(terminou + 1u), XELL_INPUT_SAMPLE); }
#endif
    void esperarTudo();
    // V80wt: o lugar de uma imagem destruida volta para a lista (os heaps sao lidos na hora de gravar a lista de comandos: nada em voo
    // aponta para eles). Sem isso o descarte de texturas HD gastava os 16384 lugares.
    UINT novoDescritor(UINT &prox, UINT max, std::vector<UINT> &livres) { if (!livres.empty()) { const UINT i = livres.back(); livres.pop_back(); return i; } return prox < max ? prox++ : (max - 1); }
    std::vector<UINT> m_livSrv, m_livRtv, m_livDsv;
    IDXGISwapChain3 *m_sc = nullptr; ID3D12CommandQueue *m_fila = nullptr; ID3D12Fence *m_cerca = nullptr; HANDLE m_evento = nullptr; UINT64 m_valor = 0;
    ID3D12DescriptorHeap *m_heapSrvCpu = nullptr, *m_heapSrvGpu = nullptr, *m_heapAmostr = nullptr, *m_heapRtv = nullptr, *m_heapDsv = nullptr;
    UINT m_tamSrv = 0, m_tamRtv = 0, m_tamDsv = 0, m_proxSrv = 0, m_proxRtv = 2, m_proxDsv = 0; // rtv 0..1 = swapchain
    Quadro m_q[kQuadros]; UINT m_qi = 0; bool m_aberto = false;
    std::string m_placa; Capacidades m_cap;
    std::unordered_map<ImagemId, ImgD12> m_imgs; std::unordered_map<BufferId, BufD12> m_bufs; std::unordered_map<PipelineId, PipeD12> m_pipes;
    std::map<std::pair<ImagemId, uint8_t>, TexturaIndice> m_indices; std::unordered_map<ID3D12Resource *, BufferId> m_envioIds;
    uint32_t m_proxBuf = 1, m_proxImg = 1, m_proxPipe = 1;
    ID3D12Resource *m_seq = nullptr; ID3D12PipelineState *m_psoApres = nullptr;
    ListaD12 m_lista{*this};
    friend class ListaD12;
};

// =====================================================================================================================
bool DispositivoD12::iniciar(std::string &motivo, const LUID *so, HWND janela) {
    m_auxiliar = so != nullptr; if (m_auxiliar) m_tamEnvio = 1ull << 20; // V80zq: o auxiliar nao recebe vertices nem texturas
    SDL_Window *jan = static_cast<SDL_Window *>(px21janela::janelaSdlV80qc());
    SDL_SysWMinfo wi; SDL_VERSION(&wi.version);
    if (!janela && (!jan || !SDL_GetWindowWMInfo(jan, &wi))) { motivo = "janela SDL sem HWND"; return false; }
    IDXGIFactory4 *fab = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory4), reinterpret_cast<void **>(&fab)))) { motivo = "DXGI 1.4"; return false; }
    IDXGIAdapter1 *ad = nullptr;
    for (UINT i = 0; fab->EnumAdapters1(i, &ad) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d; ad->GetDesc1(&d);
        const bool serve = !so || (d.AdapterLuid.LowPart == so->LowPart && d.AdapterLuid.HighPart == so->HighPart); // V80zq
        if (serve && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && SUCCEEDED(D3D12CreateDevice(ad, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), reinterpret_cast<void **>(&m_dev)))) {
            char nome[128] = {}; WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, nome, sizeof nome, nullptr, nullptr); m_placa = nome; break; }
        soltar(ad);
    }
    soltar(ad);
    if (!m_dev) { soltar(fab); motivo = "nenhuma placa com Direct3D 12"; return false; }
    D3D12_COMMAND_QUEUE_DESC qd = {}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    m_dev->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), reinterpret_cast<void **>(&m_fila));
    soltar(fab); m_janela = janela ? janela : wi.info.win.window; // V80zn: a tela e criada no fim, junto com as vistas dela
    m_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), reinterpret_cast<void **>(&m_cerca)); m_evento = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    // heaps de descritores
    auto heap = [&](D3D12_DESCRIPTOR_HEAP_TYPE t, UINT n, bool visivel, ID3D12DescriptorHeap *&h) {
        D3D12_DESCRIPTOR_HEAP_DESC d = {}; d.Type = t; d.NumDescriptors = n; d.Flags = visivel ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        m_dev->CreateDescriptorHeap(&d, __uuidof(ID3D12DescriptorHeap), reinterpret_cast<void **>(&h)); };
    heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 16384, false, m_heapSrvCpu); heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kTexVisiveis * kQuadros, true, m_heapSrvGpu);
    heap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, 36, true, m_heapAmostr); heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 4096, false, m_heapRtv); heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1024, false, m_heapDsv);
    m_tamSrv = m_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); m_tamRtv = m_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    m_tamDsv = m_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    const UINT tamAmostr = m_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
    // V80xk4: 8 amostradores (filtro e bordas) x 4 niveis do filtro anisotropico (bits 3-4: desligado, 4x, 8x, 16x): trocar no menu e so escolher outro
    for (int n = 0; n < 36; ++n) { const int i = n & 31; // (os 4 ultimos: folga da tabela s0..s3)
        D3D12_SAMPLER_DESC s = {}; s.Filter = (i & 1) ? D3D12_FILTER_MIN_MAG_MIP_LINEAR : D3D12_FILTER_MIN_MAG_MIP_POINT;
        s.AddressU = (i & 2) ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s.AddressV = (i & 4) ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s.MaxLOD = (i & 1) ? 1000.0f : 0.0f; /* V80ws */ s.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        D3D12_CPU_DESCRIPTOR_HANDLE h = m_heapAmostr->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(n) * tamAmostr;
        if ((i & 1) && i >= 8) { s.Filter = D3D12_FILTER_ANISOTROPIC; s.MaxAnisotropy = UINT(2 << (i >> 3)); }
        m_dev->CreateSampler(&s, h);
    }
    // root signature: 0 = 32 constantes (b7), 1 = CBV raiz (b0), 2/3 = SRV raiz (t4/t5), 4 = tabela t0..t3, 5 = tabela s0..s3
    D3D12_DESCRIPTOR_RANGE rt = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 0, 0}, rs = {D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 4, 0, 0, 0};
    D3D12_ROOT_PARAMETER rp[6] = {};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants = {7, 0, 32};
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].Descriptor = {0, 0};
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; rp[2].Descriptor = {4, 0};
    rp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; rp[3].Descriptor = {5, 0};
    rp[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[4].DescriptorTable = {1, &rt};
    rp[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[5].DescriptorTable = {1, &rs};
    for (auto &p : rp) p.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rsd = {6, rp, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ID3DBlob *b = nullptr, *e = nullptr;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e))) { soltar(e); motivo = "root signature"; return false; }
    m_dev->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), __uuidof(ID3D12RootSignature), reinterpret_cast<void **>(&m_raiz)); soltar(b); soltar(e);
    // assinaturas do desenho indireto (um comando por lote)
    D3D12_INDIRECT_ARGUMENT_DESC ai = {}; ai.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
    D3D12_COMMAND_SIGNATURE_DESC cs = {sizeof(D3D12_DRAW_INDEXED_ARGUMENTS), 1, &ai, 0};
    m_dev->CreateCommandSignature(&cs, nullptr, __uuidof(ID3D12CommandSignature), reinterpret_cast<void **>(&m_assinIdx));
    ai.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW; cs.ByteStride = sizeof(D3D12_DRAW_ARGUMENTS);
    m_dev->CreateCommandSignature(&cs, nullptr, __uuidof(ID3D12CommandSignature), reinterpret_cast<void **>(&m_assinSemIdx));
    // quadros: alocador, lista e 32 MB de envio mapeado cada
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = m_tamEnvio; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    for (Quadro &q : m_q) {
        m_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), reinterpret_cast<void **>(&q.aloc));
        m_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, q.aloc, nullptr, __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void **>(&q.cl)); q.cl->Close();
        m_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&q.envio));
        q.envio->Map(0, nullptr, reinterpret_cast<void **>(&q.envioPtr));
        BufD12 bd; bd.d.bytes = rd.Width; bd.res = q.envio; bd.ptr = q.envioPtr; bd.est = D3D12_RESOURCE_STATE_GENERIC_READ;
        const BufferId id = m_proxBuf++; m_bufs[id] = bd; m_envioIds[q.envio] = id;
    }
    // sequencia 0..65535 (instancia base por atributo, local 15)
    rd.Width = 65536 * 4; m_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&m_seq));
    { int32_t *p = nullptr; m_seq->Map(0, nullptr, reinterpret_cast<void **>(&p)); for (int32_t i = 0; i < 65536; ++i) p[i] = i; m_seq->Unmap(0, nullptr); }
    if (!m_auxiliar && !criarTela(false, motivo)) return false;
    m_prova = std::thread([this] { const px21dx12::Aceitos a = px21dx12::aceitos(m_dev); // V80zq: pergunta as DLLs fora do quadro; o menu mostra quando a resposta chega
        uint32_t e = (a.fsr31 ? 1u << int(Escala::FSR31) : 0u) | (a.fsr4 ? 1u << int(Escala::FSR4) : 0u) | (a.dlss ? 1u << int(Escala::DLSS) : 0u);
        m_gers.store((a.gFsr3 ? 2u : 0u) | (a.gFsr4 ? 4u : 0u) | ((1u << std::min(a.gDlss, 3u)) - 1u) << 3, std::memory_order_release);
#ifdef PX21_TEM_XESS12
        const uint32_t q = px21xe12::Gerador::maximo(m_dev); m_xfMax.store(q, std::memory_order_release); const bool x = px21xe12::Ampliador::serve(m_dev); if (x) e |= 1u << int(Escala::XeSS);
        std::fprintf(stderr, "[PX21-XESS12-V80zn] ampliacao: %s; geracao: %s (ate %ux)\n", x ? "disponivel" : "nao", q ? "disponivel" : "nao", q + 1u);
#endif
        m_extras.store(e, std::memory_order_release); });
    m_cap.computeAssincrono = false; m_cap.indiretoMultiplo = true; m_cap.bc7 = true; /* V80ws: todo nivel 11_0 tem */ m_cap.tabelaTexturas = true; m_cap.geometria = false; /* V80zq: o SPIRV-Cross nao traduz o estagio de geometria para HLSL: recorte pelo caminho do Mac */ m_cap.misturaDupla = true;
    m_cap.escalas[m_cap.nEscalas++] = Escala::Desligada;
    std::fprintf(stderr, "[PX21-RHI-V80qo] Direct3D 12: %s\n", m_placa.c_str());
    return true;
}
void DispositivoD12::vistasDaTela() { for (UINT i = 0; i < 2; ++i) { ID3D12Resource *bb = nullptr; m_sc->GetBuffer(i, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&bb)); m_dev->CreateRenderTargetView(bb, nullptr, cpuRtv(i)); soltar(bb); } }
// PX21 V80zn: uma janela so pode ter UMA tela deste tipo: a antiga sai inteira (com a placa parada) antes de a nova entrar
bool DispositivoD12::criarTela(bool gerada, std::string &motivo) {
    if (m_ritmoTh.joinable()) drenar(); // V80zq
    if (m_cerca) esperarTudo();
    soltar(m_sc);
#ifdef PX21_TEM_XESS12
    std::lock_guard<std::mutex> lk(m_xfMx); if (m_xf) { px21reflex::ligar(nullptr, nullptr); m_xf.reset(); }
#endif
    IDXGIFactory4 *fab = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory4), reinterpret_cast<void **>(&fab)))) { motivo = "DXGI 1.4"; return false; }
    RECT r{}; GetClientRect(m_janela, &r); DXGI_SWAP_CHAIN_DESC1 sd = {}; sd.Width = UINT(std::max<LONG>(r.right, 1)); sd.Height = UINT(std::max<LONG>(r.bottom, 1)); sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.Scaling = DXGI_SCALING_STRETCH;
#ifdef PX21_TEM_XESS12
    if (gerada) { std::string m; auto g = std::make_unique<px21xe12::Gerador>(); if (g->abrir(m_dev, m_fila, fab, m_janela, sd, &m_sc, m)) { m_xf = std::move(g); m_xfUltimo = 0; px21reflex::ligar(&DispositivoD12::xellInicio, this); }
        else { soltar(m_sc); g.reset(); m_xfFalhou = true; std::fprintf(stderr, "[PX21-XESS12-V80zn] geracao recusada: %s\n", m.c_str()); } }
#else
    (void)gerada;
#endif
    if (!m_sc) { IDXGISwapChain1 *sc1 = nullptr;
        if (FAILED(fab->CreateSwapChainForHwnd(m_fila, m_janela, &sd, nullptr, nullptr, &sc1))) { soltar(fab); motivo = "swapchain"; return false; }
        sc1->QueryInterface(__uuidof(IDXGISwapChain3), reinterpret_cast<void **>(&m_sc)); soltar(sc1); }
    soltar(fab); if (!m_sc) { motivo = "swapchain 3"; return false; }
    vistasDaTela(); return true;
}
#ifdef PX21_TEM_XESS12
struct AmplXe final : px21dx12::Ampliador { // V80zq: o XeSS no molde comum
    ID3D12Device *d; px21xe12::Ampliador x; explicit AmplXe(ID3D12Device *dev) : d(dev) {}
    bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) override { if (!x.preparar(d, w, h, sw, sh)) return false; guardar(w, h, sw, sh); return true; }
    bool gravar(ID3D12GraphicsCommandList *cl, const px21dx12::Entradas &e, const AmpliacaoTemporal &a) override { return x.gravar(cl, e.cor, e.profundidade, e.movimento, e.saida, a.tremor, a.recomecar); } };
#endif
int DispositivoD12::temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) { // o preparo compila programas: vai em outra thread, como no Vulkan
    const Escala t = m_tipo; if ((m_ampFalhou >> int(t)) & 1u) return -1;
    const auto serve = [&] { return m_amp && m_ampQual == t && m_amp->tamanho(w, h, sw, sh); }; if (serve()) return 1;
    const int e = m_ampEst.load(std::memory_order_acquire); if (e == 1) return 0;
    if (e >= 2) { m_ampTh.join(); m_ampEst.store(0); if (e == 3) { m_ampNovo.reset(); m_ampFalhou |= 1u << int(m_ampQualNovo); return m_ampQualNovo == t ? -1 : 0; }
        if (m_amp) esperarOcioso(); // o antigo pode estar em uso na placa
        m_amp = std::move(m_ampNovo); m_ampQual = m_ampQualNovo; if (serve()) return 1; }
    m_ampEst.store(1); m_ampQualNovo = t; m_ampTh = std::thread([this, t, w, h, sw, sh] { std::unique_ptr<px21dx12::Ampliador> n;
#ifdef PX21_TEM_XESS12
        if (t == Escala::XeSS) n = std::make_unique<AmplXe>(m_dev); else
#endif
        n = px21dx12::criarAmpliador(t, m_dev);
        const bool ok = n && n->preparar(w, h, sw, sh); if (ok) m_ampNovo = std::move(n); m_ampEst.store(ok ? 2 : 3, std::memory_order_release); });
    return 0;
}
void DispositivoD12::tremorTemporal(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) { // Halton 2 e 3, 8 passos por pixel da cena em cada pixel da tela (a mesma conta do FSR 3.1)
    const float k = w ? float(sw) / float(w) : 1.0f; const uint32_t n = std::max(1u, uint32_t(8.0f * k * k)), i = quadro % n + 1u;
    const auto halton = [](uint32_t v, uint32_t b) { float f = 1.0f, s = 0.0f; for (; v; v /= b) { f /= float(b); s += f * float(v % b); } return s; }; x = halton(i, 2) - 0.5f; y = halton(i, 3) - 0.5f;
}
constexpr D3D12_RESOURCE_STATES kLeitura12 = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
bool DispositivoD12::ampliarTemporal(const AmpliacaoTemporal &a) {
    if (!m_amp || m_ampQual != m_tipo || !m_amp->tamanho(a.w, a.h, a.sw, a.sh)) return false;
    garantirQuadro(); ImgD12 *c = img(a.cor), *p = img(a.profundidade), *m = img(a.movimento), *s = img(a.saida); if (!c || !p || !m || !s) return false;
    for (ImgD12 *x : {c, p, m}) estado(x->res, x->est, kLeitura12);
    estado(s->res, s->est, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    const bool ok = m_amp->gravar(cl(), px21dx12::Entradas{c->res, p->res, m->res, s->res}, a); if (!ok) m_ampFalhou |= 1u << int(m_ampQual);
    D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; b.UAV.pResource = s->res; cl()->ResourceBarrier(1, &b); ligarRaiz(); return ok;
}
void DispositivoD12::pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) { // logo depois da ampliacao, antes do HUD: guarda a cena sem HUD
    m_xfPedido = false; ++m_fgNum; if (!qual || !((geradores() >> qual) & 1u)) return; const uint32_t t = tipoFg(qual);
    if (qual >= 6u) {
#ifdef PX21_TEM_XESS12
        if (!m_xf) return;
#else
        return;
#endif
    } else {
        const auto serve = [&] { return m_ger && m_gerQual == t && m_ger->tamanho(a.w, a.h, a.sw, a.sh); };
        if (!serve()) { const int e = m_gerEst.load(std::memory_order_acquire); if (e == 1) return;
            if (e >= 2) { m_gerTh.join(); m_gerEst.store(0); if (e == 3) { m_gerNovo.reset(); m_gFalhou |= bitsFg(m_gerQualNovo); return; }
                if (m_ger) esperarOcioso();
                m_ger = std::move(m_gerNovo); m_gerQual = m_gerQualNovo; }
            if (!serve()) { m_gerEst.store(1); m_gerQualNovo = t; const uint32_t w = a.w, h = a.h, sw = a.sw, sh = a.sh;
                m_gerTh = std::thread([this, t, w, h, sw, sh] { auto n = px21dx12::criarGerador(t, m_dev); const bool ok = n && n->preparar(w, h, sw, sh); if (ok) m_gerNovo = std::move(n); m_gerEst.store(ok ? 2 : 3, std::memory_order_release); }); return; } }
    }
    if (!m_xfSem || m_xfW != a.sw || m_xfH != a.sh) { if (m_xfSem) destruirImagem(m_xfSem); for (ImagemId &x : m_sai) { if (x) destruirImagem(x); x = 0; }
        ImagemDesc d; d.largura = a.sw; d.altura = a.sh; d.formato = Formato::RGBA8; d.uso = Leitura | Copia; d.nome = "cena sem HUD"; m_xfSem = criarImagem(d); m_xfW = a.sw; m_xfH = a.sh; }
    m_lista.copiarImagem(a.saida, m_xfSem, Retangulo{0, 0, a.sw, a.sh}, 0, 0); m_xfA = a; std::memcpy(m_antes, antes, sizeof m_antes); m_pedQual = qual; m_xfPedido = true;
}
uint32_t DispositivoD12::gravarMeio(ImagemId final_, uint32_t total) { // V80zq: grava os quadros do meio (FSR 3/4, DLSS) em m_sai; devolve quantos
    const ImgD12 *fim = img(final_); if (!fim || fim->d.largura != m_xfA.sw || fim->d.altura != m_xfA.sh || fim->d.formato != Formato::RGBA8 || !m_ger || m_gerQual != tipoFg(m_pedQual)) return 0;
    total = std::min({total, m_ger->maximo(), 3u});
    for (uint32_t k = 0; k < total; ++k) if (!m_sai[k]) { ImagemDesc d; d.largura = m_xfA.sw; d.altura = m_xfA.sh; d.formato = Formato::RGBA8; d.uso = Leitura | ArmazenamentoImg | Copia; d.nome = "quadro do meio"; m_sai[k] = criarImagem(d); }
    ImgD12 *f = img(final_), *c = img(m_xfSem), *p = img(m_xfA.profundidade), *m = img(m_xfA.movimento); if (!f || !c || !p || !m) return 0;
    for (ImgD12 *x : {f, c, p, m}) estado(x->res, x->est, kLeitura12);
    px21dx12::QuadroMeio q; q.pronta = f->res; q.semHud = c->res; q.profundidade = p->res; q.movimento = m->res; q.a = m_xfA; std::memcpy(q.antes, m_antes, sizeof q.antes); q.total = total; q.numero = m_fgNum;
    for (uint32_t k = 0; k < total; ++k) { ImgD12 *s = img(m_sai[k]); estado(s->res, s->est, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); q.saida = s->res; q.indice = k + 1u;
        if (!m_ger->gravar(cl(), q)) { m_gFalhou |= bitsFg(m_gerQual); ligarRaiz(); return 0; } estado(s->res, s->est, kLeitura12); }
    ligarRaiz(); return total;
}
void DispositivoD12::ritmar() {
    std::unique_lock<std::mutex> lk(m_ritmoMx);
    for (;;) {
        if (m_pend.empty()) { if (m_ritmoFim) return; m_ritmoCv.wait(lk); continue; }
        const Pendente p = m_pend.front(); if (!m_ritmoFim && std::chrono::steady_clock::now() < p.quando) { m_ritmoCv.wait_until(lk, p.quando); continue; }
        m_pend.pop_front(); m_mostrando = true; lk.unlock();
        const UINT i = m_rI; m_rI = (m_rI + 1u) % 4u; if (m_rCerca->GetCompletedValue() < m_rUso[i]) { m_rCerca->SetEventOnCompletion(m_rUso[i], m_rEvento); WaitForSingleObject(m_rEvento, INFINITE); }
        ID3D12Resource *bb = nullptr; m_rAloc[i]->Reset(); m_rCl->Reset(m_rAloc[i], nullptr);
        if (SUCCEEDED(m_sc->GetBuffer(m_sc->GetCurrentBackBufferIndex(), __uuidof(ID3D12Resource), reinterpret_cast<void **>(&bb)))) {
            D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = bb; b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST; m_rCl->ResourceBarrier(1, &b);
            m_rCl->CopyResource(bb, p.de); std::swap(b.Transition.StateBefore, b.Transition.StateAfter); m_rCl->ResourceBarrier(1, &b); }
        m_rCl->Close(); ID3D12CommandList *l = m_rCl; m_fila->ExecuteCommandLists(1, &l); soltar(bb); const UINT64 v = ++m_rValor; m_rUso[i] = v; m_fila->Signal(m_rCerca, v);
        if (p.verdadeiro) m_reflex.marcar(px21dx12::Reflex::TrocaInicio, p.id);
        m_sc->Present(p.vsync ? 1u : 0u, 0);
        if (p.verdadeiro) m_reflex.marcar(px21dx12::Reflex::TrocaFim, p.id);
        lk.lock(); m_mostrando = false; m_vagas[p.vaga].cerca = v; --m_vagas[p.vaga].naFila; m_ritmoCv.notify_all();
    }
}
void DispositivoD12::drenar() {
    if (!m_ritmoTh.joinable()) return;
    { std::unique_lock<std::mutex> lk(m_ritmoMx); for (Pendente &p : m_pend) p.quando = {}; m_ritmoCv.notify_all(); m_ritmoCv.wait(lk, [this] { return m_pend.empty() && !m_mostrando; }); }
    m_fila->Signal(m_cerca, ++m_valor); esperarTudo();
}
void DispositivoD12::largarTela() { enviar(); drenar(); esperarTudo(); ajustarReflex(false);
    soltar(m_sc);
#ifdef PX21_TEM_XESS12
    std::lock_guard<std::mutex> lk(m_xfMx); if (m_xf) { px21reflex::ligar(nullptr, nullptr); m_xf.reset(); }
#endif
}
ImagemId DispositivoD12::partilhar(uint32_t w, uint32_t h, Partilha p, HANDLE &alca) {
    ImgD12 im; im.partilhada = true; im.d.largura = w; im.d.altura = h; im.d.formato = p == Partilha::Movimento ? Formato::RG16F : p == Partilha::Profundidade ? Formato::D32F : Formato::RGBA8; im.d.uso = Leitura | Copia;
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.SampleDesc.Count = 1;
    rd.Format = p == Partilha::Movimento ? DXGI_FORMAT_R16G16_FLOAT : p == Partilha::Profundidade ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | (p == Partilha::Saida ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE); // (alvo de cor: o 11 so abre textura compartilhada que possa ser alvo ou leitura)
    if (FAILED(m_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_SHARED, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&im.res)))) return 0;
    if (FAILED(m_dev->CreateSharedHandle(im.res, nullptr, GENERIC_ALL, nullptr, &alca))) { soltar(im.res); return 0; }
    std::lock_guard<std::mutex> lk(m_mx); im.srv = novoDescritor(m_proxSrv, 16384, m_livSrv); D3D12_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = rd.Format; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1; m_dev->CreateShaderResourceView(im.res, &sv, cpuSrv(im.srv));
    const ImagemId id = m_proxImg++; m_imgs[id] = im; m_partilhadas.push_back(id); return id;
}
DispositivoD12::~DispositivoD12() {
    if (!m_dev) return;
    for (std::thread *x : {&m_prova, &m_ampTh, &m_gerTh}) if (x->joinable()) x->join(); // V80zq
    ajustarReflex(false);
    if (m_aberto) enviar();
    if (m_ritmoTh.joinable()) { drenar(); { std::lock_guard<std::mutex> lk(m_ritmoMx); m_ritmoFim = true; } m_ritmoCv.notify_all(); m_ritmoTh.join(); }
    if (m_cerca) esperarTudo();
    m_amp.reset(); m_ampNovo.reset(); m_ger.reset(); m_gerNovo.reset(); for (auto *&x : m_rAloc) soltar(x); soltar(m_rCl); soltar(m_rCerca); soltar(m_cerca11); if (m_rEvento) CloseHandle(m_rEvento); if (m_vagaEvento) CloseHandle(m_vagaEvento);
#ifdef PX21_TEM_XESS12
    soltar(m_sc); { std::lock_guard<std::mutex> lk(m_xfMx); if (m_xf) px21reflex::ligar(nullptr, nullptr); m_xf.reset(); }
#endif
    for (Quadro &q : m_q) { for (auto *r : q.lixo) soltar(r); if (q.envio) q.envio->Unmap(0, nullptr); soltar(q.envio); soltar(q.cl); soltar(q.aloc); }
    for (auto &kv : m_imgs) soltar(kv.second.res);
    for (auto &kv : m_bufs) if (!m_envioIds.count(kv.second.res)) soltar(kv.second.res);
    for (auto &kv : m_pipes) soltar(kv.second.pso);
    soltar(m_psoApres); soltar(m_seq); soltar(m_assinIdx); soltar(m_assinSemIdx); soltar(m_raiz);
    soltar(m_heapSrvCpu); soltar(m_heapSrvGpu); soltar(m_heapAmostr); soltar(m_heapRtv); soltar(m_heapDsv);
    soltar(m_sc); soltar(m_cerca); soltar(m_fila); soltar(m_dev);
    if (m_evento) CloseHandle(m_evento);
}
void DispositivoD12::garantirQuadro() {
    if (m_aberto) return;
    Quadro &q = m_q[m_qi];
    if (m_cerca->GetCompletedValue() < q.cerca) { m_cerca->SetEventOnCompletion(q.cerca, m_evento); WaitForSingleObject(m_evento, INFINITE); }
    for (auto *r : q.lixo) soltar(r);
    q.lixo.clear();
    if (!q.avulsos.empty()) { std::lock_guard<std::mutex> lk(m_mx); for (BufferId id : q.avulsos) if (auto it = m_bufs.find(id); it != m_bufs.end()) { soltar(it->second.res); m_bufs.erase(it); } q.avulsos.clear(); } // V81w
    q.envioUso = 0; q.texUso = 0;
    q.aloc->Reset(); q.cl->Reset(q.aloc, nullptr);
    m_aberto = true; ligarRaiz();
}
void DispositivoD12::ligarRaiz() {
    ID3D12DescriptorHeap *hs[2] = {m_heapSrvGpu, m_heapAmostr}; cl()->SetDescriptorHeaps(2, hs);
    cl()->SetGraphicsRootSignature(m_raiz); cl()->SetComputeRootSignature(m_raiz); m_lista.m_atual = nullptr;
}
void DispositivoD12::enviar() {
    if (!m_aberto) return;
    Quadro &q = m_q[m_qi];
    q.cl->Close(); ID3D12CommandList *l = q.cl; m_fila->ExecuteCommandLists(1, &l);
    q.cerca = ++m_valor; m_fila->Signal(m_cerca, q.cerca);
    m_qi = (m_qi + 1) % kQuadros; m_aberto = false;
    for (ImagemId i : m_partilhadas) if (ImgD12 *x = img(i)) x->est = D3D12_RESOURCE_STATE_COMMON; // V80zq: acesso simultaneo: volta sozinha a COMMON no fim de cada envio
}
void DispositivoD12::esperarTudo() { if (m_cerca->GetCompletedValue() < m_valor) { m_cerca->SetEventOnCompletion(m_valor, m_evento); WaitForSingleObject(m_evento, INFINITE); } }
void DispositivoD12::estado(ID3D12Resource *r, D3D12_RESOURCE_STATES &atual, D3D12_RESOURCE_STATES novo) {
    if (atual == novo) return;
    D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; b.Transition.StateBefore = atual; b.Transition.StateAfter = novo;
    cl()->ResourceBarrier(1, &b); atual = novo;
}
BufferId DispositivoD12::criarBuffer(const BufferDesc &d) {
    BufD12 b; b.d = d;
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = d.memoria == Memoria::Placa ? D3D12_HEAP_TYPE_DEFAULT : d.memoria == Memoria::Envio ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = std::max<uint64_t>(d.bytes, 256); rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    b.est = d.memoria == Memoria::Placa ? D3D12_RESOURCE_STATE_COMMON : d.memoria == Memoria::Envio ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST;
    m_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, b.est, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&b.res));
    if (d.memoria != Memoria::Placa && b.res) b.res->Map(0, nullptr, reinterpret_cast<void **>(&b.ptr));
    std::lock_guard<std::mutex> lk(m_mx); const BufferId id = m_proxBuf++; m_bufs[id] = b; return id;
}
ImagemId DispositivoD12::criarImagem(const ImagemDesc &d) {
    ImgD12 im; im.d = d;
    const bool prof = d.formato == Formato::D32F;
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = std::max(1u, d.largura); rd.Height = std::max(1u, d.altura);
    rd.DepthOrArraySize = 1; rd.MipLevels = UINT16(std::max(1u, d.niveis)); /* V80ws */ rd.Format = dx12Formato(d.formato); rd.SampleDesc.Count = 1;
    rd.Flags = ((d.uso & AlvoCor) ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET : D3D12_RESOURCE_FLAG_NONE) | ((d.uso & AlvoProfundidade) ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_NONE) | ((d.uso & ArmazenamentoImg) ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE); // V80zn: saida do XeSS
    m_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&im.res));
    std::lock_guard<std::mutex> lk(m_mx);
    im.srv = novoDescritor(m_proxSrv, 16384, m_livSrv);
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = prof ? DXGI_FORMAT_R32_FLOAT : rd.Format; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = rd.MipLevels;
    m_dev->CreateShaderResourceView(im.res, &sv, cpuSrv(im.srv));
    if (d.uso & AlvoCor) { im.rtv = novoDescritor(m_proxRtv, 4096, m_livRtv); m_dev->CreateRenderTargetView(im.res, nullptr, cpuRtv(im.rtv)); }
    if (d.uso & AlvoProfundidade) { im.dsv = novoDescritor(m_proxDsv, 1024, m_livDsv); D3D12_DEPTH_STENCIL_VIEW_DESC dv = {}; dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D; m_dev->CreateDepthStencilView(im.res, &dv, cpuDsv(im.dsv)); }
    const ImagemId id = m_proxImg++; m_imgs[id] = im; return id;
}
void DispositivoD12::destruir(BufferId b) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); if (it == m_bufs.end()) return; m_q[m_qi].lixo.push_back(it->second.res); m_bufs.erase(it); }
void DispositivoD12::destruirImagem(ImagemId i) {
    std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); if (it == m_imgs.end()) return;
    m_livSrv.push_back(it->second.srv); if (it->second.d.uso & AlvoCor) m_livRtv.push_back(it->second.rtv); if (it->second.d.uso & AlvoProfundidade) m_livDsv.push_back(it->second.dsv); // V80wt
    m_q[m_qi].lixo.push_back(it->second.res); m_imgs.erase(it);
    for (auto &e : m_tabela) if (e.img == i) e.img = 0;
    std::erase(m_partilhadas, i); // V80zq
}
ImgD12 *DispositivoD12::img(ImagemId i) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); return it == m_imgs.end() ? nullptr : &it->second; }
BufD12 *DispositivoD12::buf(BufferId b) { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); return it == m_bufs.end() ? nullptr : &it->second; }
Dispositivo::Transiente DispositivoD12::transiente(uint64_t bytes, uint32_t alinh) {
    garantirQuadro();
    Quadro &q = m_q[m_qi];
    const uint64_t a = std::max<uint32_t>(alinh, 256u); // (CBV raiz pede 256)
    uint64_t o = (q.envioUso + a - 1) / a * a;
    if (o + bytes > m_tamEnvio) { // V81w: nao cabe: bloco so deste pedido, solto quando a placa terminar este quadro (antes: enviava no meio do passe e perdia desenhos)
        D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = std::max<uint64_t>((bytes + 255u) & ~255ull, 256u); rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
        rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        BufD12 b; b.d.bytes = rd.Width; b.est = D3D12_RESOURCE_STATE_GENERIC_READ;
        if (SUCCEEDED(m_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&b.res)))) {
            b.res->Map(0, nullptr, reinterpret_cast<void **>(&b.ptr));
            static unsigned n = 0; if (n++ < 3u) std::fprintf(stderr, "[PX21-RHI-V81w] memoria do quadro cheia: bloco extra de %llu bytes\n", (unsigned long long)rd.Width);
            std::lock_guard<std::mutex> lk(m_mx); const BufferId id = m_proxBuf++; m_bufs[id] = b; q.avulsos.push_back(id); return {id, 0, static_cast<uint8_t *>(b.ptr)};
        }
        if (bytes > m_tamEnvio) { std::fprintf(stderr, "[PX21-RHI-V81w] sem memoria para %llu bytes do quadro\n", (unsigned long long)bytes); std::abort(); }
        enviar(); esperarTudo(); garantirQuadro(); return transiente(bytes, alinh); // sem memoria nem para o bloco: como antes
    }
    q.envioUso = o + bytes;
    return {m_envioIds[q.envio], o, q.envioPtr + o};
}
D3D12_GPU_DESCRIPTOR_HANDLE DispositivoD12::ligarTexturas(const TexturaIndice t[4], D3D12_GPU_DESCRIPTOR_HANDLE &amostras) {
    Quadro &q = m_q[m_qi];
    const UINT base = m_qi * kTexVisiveis + (q.texUso % (kTexVisiveis / 4)) * 4; q.texUso++;
    uint8_t s0 = 0;
    for (int k = 0; k < 4; ++k) {
        Entrada e{0, 0}; { std::lock_guard<std::mutex> lk(m_mx); if (t[k] < m_tabela.size()) e = m_tabela[t[k]]; }
        ImgD12 *im = e.img ? img(e.img) : nullptr;
        D3D12_CPU_DESCRIPTOR_HANDLE dst = m_heapSrvGpu->GetCPUDescriptorHandleForHeapStart(); dst.ptr += SIZE_T(base + UINT(k)) * m_tamSrv;
        if (im) { estado(im->res, im->est, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); m_dev->CopyDescriptorsSimple(1, dst, cpuSrv(im->srv), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); }
        if (k == 0) s0 = e.s;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE g = m_heapSrvGpu->GetGPUDescriptorHandleForHeapStart(); g.ptr += UINT64(base) * m_tamSrv;
    amostras = m_heapAmostr->GetGPUDescriptorHandleForHeapStart(); amostras.ptr += UINT64(s0 & 31) * m_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
    // (a tabela de amostradores do slot 0 vale para os 4 slots nesta versao: o Gravador usa o slot 1 so com "proximo, prende")
    return g;
}
PipeD12 *DispositivoD12::pipe(PipelineId id) {
    PipeD12 *p;
    { std::lock_guard<std::mutex> lk(m_mx); auto it = m_pipes.find(id); if (it == m_pipes.end()) return nullptr; p = &it->second; }
    if (p->pronto || p->falhou) return p->falhou ? nullptr : p;
    std::string hv; // V81w: HLSL do vertice, para o pixel nascer com a mesma lista
    auto compilarHlsl = [&](const ShaderDesc &s, const std::vector<Especializacao> &esp, bool inverte, const char *alvo, ID3DBlob *&b) {
        static std::atomic<bool> modelo50{false}; // V81w: compilador de shaders antigo (o do Windows 8.1, que alguns programas trazem) nao conhece o 5_1: o 5_0 serve igual aqui
        const std::string alvo50 = std::string(alvo, 3) + "5_0";
        std::string erro;
        auto traduzir = [&](unsigned modelo) { // V81w
            std::string x = paraHlsl(s.fonte, s.estagio, modelo, inverte, esp, erro), av; if (x.empty()) return x;
            if (s.estagio == Estagio::Vertice) hv = x;
            else if (s.estagio == Estagio::Pixel && !hv.empty()) { x = casarEstagios(hv, x, av); if (!av.empty()) std::fprintf(stderr, "[PX21-RHI-V81w] '%s': %s\n", s.nome, av.c_str()); }
            return x;
        };
        const std::string h = traduzir(modelo50 ? 50u : 51u);
        if (h.empty()) { std::fprintf(stderr, "[PX21-RHI-V80qo] HLSL '%s': %s\n", s.nome, erro.substr(0, 400).c_str()); return false; }
        ID3DBlob *e = nullptr;
        HRESULT r = D3DCompile(h.data(), h.size(), s.nome, nullptr, nullptr, "main", modelo50 ? alvo50.c_str() : alvo, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e);
        if (FAILED(r) && !modelo50 && e && std::strstr(static_cast<const char *>(e->GetBufferPointer()), "X3506")) {
            soltar(e); e = nullptr; const std::string h5 = traduzir(50u);
            r = D3DCompile(h5.data(), h5.size(), s.nome, nullptr, nullptr, "main", alvo50.c_str(), D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e);
            if (SUCCEEDED(r)) { modelo50 = true; std::fprintf(stderr, "[PX21-RHI-V81w] compilador de shaders sem o modelo 5.1: usando o 5.0\n"); }
        }
        if (FAILED(r)) {
            std::fprintf(stderr, "[PX21-RHI-V80qo] D3DCompile '%s': %s\n", s.nome, e ? static_cast<const char *>(e->GetBufferPointer()) : "?"); soltar(e); return false; }
        soltar(e); return true;
    };
    if (p->compute) {
        ID3DBlob *cs = nullptr;
        if (!compilarHlsl(p->c.shader, p->c.especializacao, false, "cs_5_1", cs)) { p->falhou = true; return nullptr; }
        D3D12_COMPUTE_PIPELINE_STATE_DESC cd = {}; cd.pRootSignature = m_raiz; cd.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
        m_dev->CreateComputePipelineState(&cd, __uuidof(ID3D12PipelineState), reinterpret_cast<void **>(&p->pso)); soltar(cs);
        p->pronto = p->pso != nullptr; p->falhou = !p->pronto; return p->pronto ? p : nullptr;
    }
    bool temGs = false; for (auto &s : p->g.shaders) if (s.estagio == Estagio::Geometria) temGs = true;
    ID3DBlob *vs = nullptr, *gs = nullptr, *ps = nullptr; bool ok = true;
    for (const ShaderDesc &s : p->g.shaders) {
        const bool inverte = (s.estagio == Estagio::Geometria) || (s.estagio == Estagio::Vertice && !temGs);
        if (s.estagio == Estagio::Vertice) ok = ok && compilarHlsl(s, p->g.especializacao, inverte, "vs_5_1", vs);
        else if (s.estagio == Estagio::Geometria) ok = ok && compilarHlsl(s, p->g.especializacao, inverte, "gs_5_1", gs);
        else ok = ok && compilarHlsl(s, p->g.especializacao, false, "ps_5_1", ps);
    }
    if (!ok || !vs) { soltar(vs); soltar(gs); soltar(ps); p->falhou = true; return nullptr; }
    std::vector<D3D12_INPUT_ELEMENT_DESC> ie;
    for (const Atributo &a : p->g.atributos) {
        const bool inst = a.fluxo < p->g.fluxos.size() && p->g.fluxos[a.fluxo].porInstancia;
        ie.push_back({"TEXCOORD", a.local, dx12Atributo(a.formato), a.fluxo, a.deslocamento, inst ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, inst ? 1u : 0u});
    }
    ie.push_back({"TEXCOORD", 15, DXGI_FORMAT_R32_SINT, 3, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1});
    D3D12_GRAPHICS_PIPELINE_STATE_DESC gd = {};
    gd.pRootSignature = m_raiz; gd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()}; if (gs) gd.GS = {gs->GetBufferPointer(), gs->GetBufferSize()};
    if (ps) gd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    auto &rt = gd.BlendState.RenderTarget[0]; rt.RenderTargetWriteMask = p->g.mascaraCor & 0xF; rt.LogicOp = D3D12_LOGIC_OP_NOOP;
    if (p->g.mistura.liga) { rt.BlendEnable = TRUE; rt.BlendOp = dx12Op(p->g.mistura.op); rt.SrcBlend = dx12Fator(p->g.mistura.src); rt.DestBlend = dx12Fator(p->g.mistura.dst);
                             rt.BlendOpAlpha = dx12Op(p->g.mistura.opA); rt.SrcBlendAlpha = dx12Fator(p->g.mistura.srcA); rt.DestBlendAlpha = dx12Fator(p->g.mistura.dstA); }
    else { rt.SrcBlend = rt.SrcBlendAlpha = D3D12_BLEND_ONE; rt.DestBlend = rt.DestBlendAlpha = D3D12_BLEND_ZERO; rt.BlendOp = rt.BlendOpAlpha = D3D12_BLEND_OP_ADD; }
    gd.SampleMask = 0xFFFFFFFF;
    gd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; gd.RasterizerState.CullMode = p->g.descartaCostas ? D3D12_CULL_MODE_BACK : D3D12_CULL_MODE_NONE;
    gd.RasterizerState.FrontCounterClockwise = FALSE; gd.RasterizerState.DepthClipEnable = p->g.limitaProfundidade ? FALSE : TRUE;
    gd.DepthStencilState.DepthEnable = p->g.testeProf || p->g.escreveProf; gd.DepthStencilState.DepthWriteMask = p->g.escreveProf ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
    gd.DepthStencilState.DepthFunc = p->g.testeProf ? dx12Cmp(p->g.comparaProf) : D3D12_COMPARISON_FUNC_ALWAYS;
    gd.InputLayout = {ie.data(), UINT(ie.size())};
    gd.PrimitiveTopologyType = p->g.prim == Prim::Linhas ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : p->g.prim == Prim::Pontos ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    gd.NumRenderTargets = UINT(p->g.formatosCor.size()); for (size_t k = 0; k < p->g.formatosCor.size() && k < 8; ++k) gd.RTVFormats[k] = dx12Formato(p->g.formatosCor[k]);
    gd.DSVFormat = p->g.temProfundidade ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_UNKNOWN; gd.SampleDesc.Count = 1;
    if (const HRESULT r = m_dev->CreateGraphicsPipelineState(&gd, __uuidof(ID3D12PipelineState), reinterpret_cast<void **>(&p->pso)); FAILED(r)) std::fprintf(stderr, "[PX21-RHI-V81w] pipeline '%s' recusado: %08x\n", p->g.nome, unsigned(r));
    soltar(vs); soltar(gs); soltar(ps);
    p->pronto = p->pso != nullptr; p->falhou = !p->pronto;
    return p->pronto ? p : nullptr;
}

// ---- lista ----
void ListaD12::abrirPasse(const PasseDesc &p) {
    auto *c = m_d.cl();
    for (ImagemId i : p.le) if (ImgD12 *im = m_d.img(i)) m_d.estado(im->res, im->est, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    ImgD12 *cor = p.nCor ? m_d.img(p.cor[0].imagem) : nullptr, *prof = p.profundidade.imagem ? m_d.img(p.profundidade.imagem) : nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{}, dsv{};
    if (cor) { m_d.estado(cor->res, cor->est, D3D12_RESOURCE_STATE_RENDER_TARGET); rtv = m_d.cpuRtv(cor->rtv); }
    if (prof) { m_d.estado(prof->res, prof->est, D3D12_RESOURCE_STATE_DEPTH_WRITE); dsv = m_d.cpuDsv(prof->dsv); }
    c->OMSetRenderTargets(cor ? 1 : 0, cor ? &rtv : nullptr, FALSE, prof ? &dsv : nullptr);
    if (cor && p.cor[0].carregar == Carregar::Limpar) c->ClearRenderTargetView(rtv, p.cor[0].limpar, 0, nullptr);
    if (prof && p.profundidade.carregar == Carregar::Limpar) c->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, p.profundidade.limpar[0], 0, 0, nullptr);
    D3D12_VIEWPORT v = {0.0f, 0.0f, float(p.largura), float(p.altura), 0.0f, 1.0f}; c->RSSetViewports(1, &v);
    D3D12_RECT r = {0, 0, LONG(p.largura), LONG(p.altura)}; c->RSSetScissorRects(1, &r);
}
void ListaD12::pipeline(PipelineId id) {
    PipeD12 *p = m_d.pipe(id); m_atual = p; if (!p) return;
    auto *c = m_d.cl(); c->SetPipelineState(p->pso);
    if (p->compute) return;
    c->IASetPrimitiveTopology(p->g.prim == Prim::Triangulos ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST : p->g.prim == Prim::Faixa ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP :
                              p->g.prim == Prim::Linhas ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_POINTLIST);
    for (UINT k = 0; k < 2 && k < p->g.fluxos.size(); ++k) if (m_temVb[k]) { m_vb[k].StrideInBytes = p->g.fluxos[k].passo; c->IASetVertexBuffers(k, 1, &m_vb[k]); }
    D3D12_VERTEX_BUFFER_VIEW sv = {m_d.m_seq->GetGPUVirtualAddress(), 65536 * 4, 4}; c->IASetVertexBuffers(3, 1, &sv); // instancia base (local 15)
}
void ListaD12::ligar(const Ligacao &l) {
    auto *c = m_d.cl();
    for (int k = 0; k < 2; ++k) if (l.vertices[k]) if (BufD12 *b = m_d.buf(l.vertices[k])) {
        m_vb[k].BufferLocation = b->res->GetGPUVirtualAddress() + l.deslocVertices[k]; m_vb[k].SizeInBytes = UINT(b->d.bytes - l.deslocVertices[k]); m_temVb[k] = true;
        if (m_atual && !m_atual->compute && size_t(k) < m_atual->g.fluxos.size()) { m_vb[k].StrideInBytes = m_atual->g.fluxos[size_t(k)].passo; c->IASetVertexBuffers(UINT(k), 1, &m_vb[k]); } }
    if (l.indices) if (BufD12 *b = m_d.buf(l.indices)) {
        D3D12_INDEX_BUFFER_VIEW iv = {b->res->GetGPUVirtualAddress() + l.deslocIndices, UINT(b->d.bytes - l.deslocIndices), l.indices32 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT};
        if (b->d.memoria == Memoria::Placa) m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_INDEX_BUFFER | D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
        c->IASetIndexBuffer(&iv); }
    const bool comp = m_atual && m_atual->compute;
    if (l.constantes) if (BufD12 *b = m_d.buf(l.constantes)) { const auto va = b->res->GetGPUVirtualAddress() + l.deslocConstantes;
        if (comp) c->SetComputeRootConstantBufferView(1, va); else c->SetGraphicsRootConstantBufferView(1, va); }
    for (int k = 0; k < 2; ++k) if (l.armazenamento[k]) if (BufD12 *b = m_d.buf(l.armazenamento[k])) { const auto va = b->res->GetGPUVirtualAddress() + l.deslocArmazenamento[k];
        if (comp) c->SetComputeRootShaderResourceView(UINT(2 + k), va); else c->SetGraphicsRootShaderResourceView(UINT(2 + k), va); }
    if (l.ligaTexturas || l.nEmpurradas) {
        uint32_t pc[32] = {}; if (l.ligaTexturas) std::memcpy(pc, l.texturas, 16); if (l.nEmpurradas) std::memcpy(pc + 4, l.empurradas, l.nEmpurradas);
        if (comp) c->SetComputeRoot32BitConstants(0, 32, pc, 0); else c->SetGraphicsRoot32BitConstants(0, 32, pc, 0);
    }
    if (l.ligaTexturas && !comp) { D3D12_GPU_DESCRIPTOR_HANDLE am; const auto t = m_d.ligarTexturas(l.texturas, am); c->SetGraphicsRootDescriptorTable(4, t); c->SetGraphicsRootDescriptorTable(5, am); }
}
void ListaD12::recorte(const Retangulo &r) { D3D12_RECT d = {r.x, r.y, LONG(r.x + int32_t(r.w)), LONG(r.y + int32_t(r.h))}; m_d.cl()->RSSetScissorRects(1, &d); }
void ListaD12::desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) { m_d.cl()->DrawInstanced(v, i, p, pi); }
void ListaD12::desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) { m_d.cl()->DrawIndexedInstanced(n, i, p, bv, pi); }
void ListaD12::desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) {
    BufD12 *b = m_d.buf(args); if (!b) return;
    m_d.cl()->ExecuteIndirect(indexado ? m_d.m_assinIdx : m_d.m_assinSemIdx, quantos, b->res, desloc, nullptr, 0);
}
void ListaD12::despachar(uint32_t x, uint32_t y, uint32_t z) {
    m_d.cl()->Dispatch(x, y, z);
    D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; m_d.cl()->ResourceBarrier(1, &b);
}
void ListaD12::copiarImagem(ImagemId de, ImagemId para, const Retangulo &r, int32_t dx, int32_t dy) {
    ImgD12 *a = m_d.img(de), *b = m_d.img(para); if (!a || !b) return;
    m_d.estado(a->res, a->est, D3D12_RESOURCE_STATE_COPY_SOURCE); m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION s = {a->res, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, d = {b->res, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    D3D12_BOX bx = {UINT(r.x), UINT(r.y), 0, UINT(r.x) + r.w, UINT(r.y) + r.h, 1};
    m_d.cl()->CopyTextureRegion(&d, UINT(dx), UINT(dy), 0, &s, &bx);
}
void ListaD12::copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) {
    BufD12 *a = m_d.buf(de), *b = m_d.buf(para); if (!a || !b) return;
    if (b->d.memoria == Memoria::Placa) m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_COPY_DEST);
    m_d.cl()->CopyBufferRegion(b->res, dp, a->res, dd, bytes);
    if (b->d.memoria == Memoria::Placa) m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER |
                                                   D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
}
void ListaD12::enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) { // V80ws: cada nivel com linhas de 256 bytes e inicio em 512
    ImgD12 *b = m_d.img(para); if (!b || b->d.formato != Formato::BC7) return;
    uint32_t w = std::max(1u, b->d.largura), h = std::max(1u, b->d.altura); const uint8_t *p = static_cast<const uint8_t *>(dados); uint64_t pos = 0;
    for (uint32_t n = 0; n < b->d.niveis; ++n) {
        const uint32_t linha = (w + 3u) / 4u * 16u, nl = (h + 3u) / 4u, passo = (linha + 255u) & ~255u; if (pos + uint64_t(linha) * nl > bytes) return;
        auto t = m_d.transiente(uint64_t(passo) * nl, 512);
        for (uint32_t y = 0; y < nl; ++y) std::memcpy(static_cast<uint8_t *>(t.ptr) + size_t(y) * passo, p + pos + uint64_t(y) * linha, linha);
        BufD12 *src = m_d.buf(t.buffer); if (!src) return;
        m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION s = {}; s.pResource = src->res; s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        s.PlacedFootprint.Offset = t.desloc; s.PlacedFootprint.Footprint = {DXGI_FORMAT_BC7_UNORM, (w + 3u) & ~3u, (h + 3u) & ~3u, 1, passo};
        D3D12_TEXTURE_COPY_LOCATION d = {b->res, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; d.SubresourceIndex = n;
        m_d.cl()->CopyTextureRegion(&d, 0, 0, 0, &s, nullptr); pos += uint64_t(linha) * nl; w = std::max(1u, w / 2u); h = std::max(1u, h / 2u);
    }
}
void ListaD12::enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) { // V80zi
    ImgD12 *b = m_d.img(para); if (!b || b->d.formato != Formato::BC7 || nivel >= b->d.niveis) return;
    const uint32_t w = std::max(1u, b->d.largura >> nivel), h = std::max(1u, b->d.altura >> nivel), y = linha * 4u; if (y >= h) return;
    const uint32_t alt = std::min(linhas * 4u, h - y), nl = (alt + 3u) / 4u, passo = (w + 3u) / 4u * 16u;
    const uint32_t al = (passo + 255u) & ~255u; auto t = m_d.transiente(uint64_t(al) * nl, 512);
    for (uint32_t k = 0; k < nl; ++k) std::memcpy(static_cast<uint8_t *>(t.ptr) + size_t(k) * al, static_cast<const uint8_t *>(dados) + size_t(k) * passo, passo);
    BufD12 *src = m_d.buf(t.buffer); if (!src) return;
    m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION s = {}; s.pResource = src->res; s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    s.PlacedFootprint.Offset = t.desloc; s.PlacedFootprint.Footprint = {DXGI_FORMAT_BC7_UNORM, (w + 3u) & ~3u, nl * 4u, 1, al};
    D3D12_TEXTURE_COPY_LOCATION d = {b->res, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; d.SubresourceIndex = nivel;
    m_d.cl()->CopyTextureRegion(&d, 0, UINT(y), 0, &s, nullptr);
}
void ListaD12::enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t) {
    ImgD12 *b = m_d.img(para); if (!b) return;
    const UINT passo = (r.w * 4u + 255u) & ~255u; // (linhas alinhadas em 256 bytes)
    auto t = m_d.transiente(uint64_t(passo) * r.h, 512);
    for (uint32_t y = 0; y < r.h; ++y) std::memcpy(static_cast<uint8_t *>(t.ptr) + size_t(y) * passo, static_cast<const uint8_t *>(rgba) + size_t(y) * r.w * 4u, size_t(r.w) * 4u);
    BufD12 *src = m_d.buf(t.buffer); if (!src) return;
    m_d.estado(b->res, b->est, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION s = {}; s.pResource = src->res; s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    s.PlacedFootprint.Offset = t.desloc; s.PlacedFootprint.Footprint = {dx12Formato(b->d.formato), r.w, r.h, 1, passo};
    D3D12_TEXTURE_COPY_LOCATION d = {b->res, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    m_d.cl()->CopyTextureRegion(&d, UINT(r.x), UINT(r.y), 0, &s, nullptr);
}

void DispositivoD12::lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) {
    out.assign(size_t(r.w) * r.h, 0u);
    garantirQuadro();
    ImgD12 *im = img(i); if (!im) return;
    const UINT passo = (r.w * 4u + 255u) & ~255u;
    BufferDesc bd; bd.bytes = uint64_t(passo) * r.h; bd.memoria = Memoria::Leitura; const BufferId lb = criarBuffer(bd); BufD12 *b = buf(lb);
    estado(im->res, im->est, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION d = {}; d.pResource = b->res; d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; d.PlacedFootprint.Footprint = {dx12Formato(im->d.formato), r.w, r.h, 1, passo};
    D3D12_TEXTURE_COPY_LOCATION s = {im->res, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    D3D12_BOX bx = {UINT(r.x), UINT(r.y), 0, UINT(r.x) + r.w, UINT(r.y) + r.h, 1};
    cl()->CopyTextureRegion(&d, 0, 0, 0, &s, &bx);
    enviar(); esperarTudo();
    for (uint32_t y = 0; y < r.h; ++y) std::memcpy(out.data() + size_t(y) * r.w, b->ptr + size_t(y) * passo, size_t(r.w) * 4u);
    destruir(lb);
}
void DispositivoD12::apresentar(ImagemId origem, const Retangulo &area, Escala escala) {
    { // V80zn: a tela acompanha o tamanho da janela (antes o Windows esticava a do comeco) e troca de tipo com a geracao de quadros
        std::string mot;
        const int gq = px21menu::geracaoQuadros(); const bool meio = px21menu::geracaoAtiva() && gq >= 1 && gq <= 5 && ((geradores() >> gq) & 1u); // V80zq
        if (!meio && m_ritmoTh.joinable() && m_vagaW) { enviar(); drenar(); m_vagaW = m_vagaH = 0; m_fgInt = 0.0; for (Vaga &v : m_vagas) for (ImagemId &x : v.img) { if (x) destruirImagem(x); x = 0; } } // desligou: a tela volta para esta thread
        ajustarReflex(meio && gq >= 3); m_meio = meio;
#ifdef PX21_TEM_XESS12
        const bool quer = px21menu::geracaoAtiva() && px21menu::geracaoQuadros() >= 6 && !m_xfFalhou;
        if (quer != (m_xf != nullptr)) { m_xfPedido = false; enviar(); if (!criarTela(quer, mot)) { std::fprintf(stderr, "[PX21-RHI-V80zn] tela: %s\n", mot.c_str()); garantirQuadro(); return; } }
#endif
        if (!m_sc && !criarTela(false, mot)) { garantirQuadro(); return; }
        RECT r{}; DXGI_SWAP_CHAIN_DESC1 s0; m_sc->GetDesc1(&s0);
        if (GetClientRect(m_janela, &r) && r.right > 0 && r.bottom > 0 && (UINT(r.right) != s0.Width || UINT(r.bottom) != s0.Height)) {
            enviar(); drenar(); esperarTudo(); const HRESULT hr = m_sc->ResizeBuffers(0, UINT(r.right), UINT(r.bottom), DXGI_FORMAT_UNKNOWN, 0); if (FAILED(hr)) std::fprintf(stderr, "[PX21-RHI-V80zn] ResizeBuffers: %08lx\n", (unsigned long)hr);
            vistasDaTela(); }
    }
    prepararMostrador(); (void)escala; // V80yu: a imagem pronta (FSR 1) ja tem o tamanho do encaixe: igual = 1:1; tela 1 linha maior/menor = encaixa (antes andava 1 px)
    if (m_meio) { mostrarComMeio(origem, area); return; }
    garantirQuadro();
    const UINT idx = m_sc->GetCurrentBackBufferIndex();
    ID3D12Resource *bb = nullptr; m_sc->GetBuffer(idx, __uuidof(ID3D12Resource), reinterpret_cast<void **>(&bb));
    D3D12_RESOURCE_STATES ebb = D3D12_RESOURCE_STATE_PRESENT; estado(bb, ebb, D3D12_RESOURCE_STATE_RENDER_TARGET);
    int32_t imgX = 0, imgY = 0; uint32_t imgW = 0, imgH = 0; // V80zn: onde a imagem do jogo ficou na tela
    { DXGI_SWAP_CHAIN_DESC1 sd; m_sc->GetDesc1(&sd); pintar(cpuRtv(idx), origem, area, sd.Width, sd.Height, imgX, imgY, imgW, imgH); }
    estado(bb, ebb, D3D12_RESOURCE_STATE_PRESENT);
    soltar(bb);
#ifdef PX21_TEM_XESS12
    if (m_xf) {
        px21xe12::Quadro q; ImgD12 *p = nullptr, *m = nullptr, *c = nullptr;
        if (m_xfPedido && (p = img(m_xfA.profundidade)) && (m = img(m_xfA.movimento))) {
            for (ImgD12 *x : {p, m}) estado(x->res, x->est, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            if ((c = img(m_xfSem)) && m_xfW == imgW && m_xfH == imgH) estado(c->res, c->est, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); else c = nullptr; // so quando a cena vai ponto a ponto para a tela
            q.gerar = true; q.profundidade = p->res; q.movimento = m->res; q.semHud = c ? c->res : nullptr; q.estado = p->est; q.a = m_xfA; }
        m_xfPedido = false; q.x = uint32_t(std::max(imgX, 0)); q.y = uint32_t(std::max(imgY, 0)); q.w = imgW; q.h = imgH; q.quantos = uint32_t(px21menu::geracaoMultiplo()) - 1u;
        q.numero = m_xfUltimo = std::max(uint32_t(m_xfQuadro), m_xfUltimo + 1u); // tem de subir sempre, e ser o mesmo numero das marcas do XeLL
        m_xf->entregar(q, cl()); m_xf->marcar(q.numero, XELL_RENDERSUBMIT_START); enviar(); m_xf->marcar(q.numero, XELL_RENDERSUBMIT_END);
        m_xf->marcar(q.numero, XELL_PRESENT_START); m_sc->Present(px21menu::vsync() ? 1u : 0u, 0); m_xf->marcar(q.numero, XELL_PRESENT_END); m_xf->conferir(); return;
    }
#endif
    enviar();
    // V80ro: VSync vale na hora (menu): ligado = 1 (segue os Hz do monitor); desligado = 0 (flip sem esperar, sem rasgo)
    m_sc->Present(px21menu::vsync() ? 1u : 0u, 0);
}
void DispositivoD12::prepararMostrador() {
    if (!m_psoApres) {
        static const char *kV = "struct S { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
                                "S main(uint id : SV_VertexID) { S s; float2 q = float2((id << 1) & 2, id & 2); s.uv = q; s.p = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); return s; }\n";
        static const char *kP = "Texture2D t : register(t0); SamplerState a : register(s0); cbuffer C : register(b7) { float4 area; float2 tam; };\n"
                                "float4 main(float4 p : SV_Position, float2 uv : TEXCOORD0) : SV_Target { return float4(t.Sample(a, (area.xy + uv * area.zw) / tam).rgb, 1); }\n";
        ID3DBlob *v = nullptr, *f = nullptr;
        // V82h (29/12/2026: janela preta no DX12 do Wine): modelo 5.0, que todo DirectX 12 aceita; o 5.1 falta em alguns compiladores e aqui nada precisa dele
        D3DCompile(kV, std::strlen(kV), "apres_v", nullptr, nullptr, "main", "vs_5_0", 0, 0, &v, nullptr);
        D3DCompile(kP, std::strlen(kP), "apres_p", nullptr, nullptr, "main", "ps_5_0", 0, 0, &f, nullptr);
        if (v && f) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC gd = {}; gd.pRootSignature = m_raiz; gd.VS = {v->GetBufferPointer(), v->GetBufferSize()}; gd.PS = {f->GetBufferPointer(), f->GetBufferSize()};
            gd.BlendState.RenderTarget[0].RenderTargetWriteMask = 0xF; gd.BlendState.RenderTarget[0].SrcBlend = gd.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
            gd.BlendState.RenderTarget[0].DestBlend = gd.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
            gd.BlendState.RenderTarget[0].BlendOp = gd.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
            gd.SampleMask = 0xFFFFFFFF; gd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; gd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; gd.RasterizerState.DepthClipEnable = TRUE;
            gd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; gd.NumRenderTargets = 1; gd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; gd.SampleDesc.Count = 1;
            m_dev->CreateGraphicsPipelineState(&gd, __uuidof(ID3D12PipelineState), reinterpret_cast<void **>(&m_psoApres));
        }
        soltar(v); soltar(f);
        static bool avisou = false; if (!m_psoApres && !avisou) { avisou = true; std::fprintf(stderr, "[PX21-RHI-V82h] Direct3D 12: o programa que mostra a imagem na janela falhou\n"); }
    }
}
void DispositivoD12::pintar(const D3D12_CPU_DESCRIPTOR_HANDLE &rtv, ImagemId origem, const Retangulo &area, UINT telaW, UINT telaH, int32_t &imgX, int32_t &imgY, uint32_t &imgW, uint32_t &imgH) {
    ImgD12 *src = img(origem);
    const float W = float(telaW), H = float(telaH); const float preto[4] = {0, 0, 0, 1}; cl()->ClearRenderTargetView(rtv, preto, 0, nullptr);
    if (src && m_psoApres) {
        const float sw = float(std::max(1u, area.w)), sh = float(std::max(1u, area.h));
        uint32_t owXj = 0, ohXj = 0; px21menu::tamanhoImagem(float(W), float(H), sw, sh, owXj, ohXj); float dw = float(owXj), dh = float(ohXj); // V80xj: conta unica, em pixels inteiros
        cl()->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp = {std::floor((W - dw) * 0.5f), std::floor((H - dh) * 0.5f), dw, dh, 0.0f, 1.0f}; imgX = int32_t(vp.TopLeftX); imgY = int32_t(vp.TopLeftY); imgW = owXj; imgH = ohXj; cl()->RSSetViewports(1, &vp);
        D3D12_RECT rr = {0, 0, LONG(W), LONG(H)}; cl()->RSSetScissorRects(1, &rr);
        cl()->SetPipelineState(m_psoApres); cl()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const TexturaIndice ti = indiceTextura(origem, Amostragem{Filtro::Linear, Borda::Prende, Borda::Prende}); const TexturaIndice t4[4] = {ti, 0, 0, 0};
        D3D12_GPU_DESCRIPTOR_HANDLE am; const auto tb = ligarTexturas(t4, am); cl()->SetGraphicsRootDescriptorTable(4, tb); cl()->SetGraphicsRootDescriptorTable(5, am);
        const float c[8] = {float(area.x), float(area.y), sw, sh, float(src->d.largura), float(src->d.altura), 0, 0}; cl()->SetGraphicsRoot32BitConstants(0, 8, c, 0);
        cl()->DrawInstanced(3, 1, 0, 0);
    }
}
// PX21 V80zq: quadros do meio (FSR 3/4, DLSS) + verdadeiro, compostos em imagens do tamanho da tela e entregues a thread do ritmo com a hora de cada um
void DispositivoD12::mostrarComMeio(ImagemId origem, const Retangulo &area) {
    if (!m_ritmoTh.joinable()) {
        for (auto *&x : m_rAloc) m_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), reinterpret_cast<void **>(&x));
        m_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_rAloc[0], nullptr, __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void **>(&m_rCl)); m_rCl->Close();
        m_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), reinterpret_cast<void **>(&m_rCerca)); m_rEvento = CreateEventA(nullptr, FALSE, FALSE, nullptr); m_vagaEvento = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        m_ritmoTh = std::thread([this] { ritmar(); }); }
    DXGI_SWAP_CHAIN_DESC1 sd; m_sc->GetDesc1(&sd);
    if (m_vagaW != sd.Width || m_vagaH != sd.Height) { enviar(); drenar(); for (Vaga &v : m_vagas) for (ImagemId &x : v.img) { if (x) destruirImagem(x); x = 0; } m_vagaW = sd.Width; m_vagaH = sd.Height; }
    // quantos cabem no monitor (a mesma conta do Vulkan)
    const bool pedido = m_xfPedido; m_xfPedido = false; const auto ag = std::chrono::steady_clock::now(); uint32_t quantos = 0;
    if (pedido) { const double d = std::chrono::duration<double, std::milli>(ag - m_fgUlt).count(); m_fgUlt = ag; if (d < 100.0) m_fgInt = m_fgInt > 0.0 ? m_fgInt * 0.9 + d * 0.1 : d;
        const int hz = px21menu::hzMonitor(); quantos = m_fgInt > 0.0 ? uint32_t(px21menu::geracaoMultiplo()) - 1u : 0u; while (quantos && px21menu::vsync() && hz > 0 && m_fgInt * double(hz) <= 850.0 * double(quantos + 1u)) --quantos; if (!quantos) ++m_fgSemEspaco; }
    Vaga &v = m_vagas[m_vaga]; UINT64 falta = 0; { std::unique_lock<std::mutex> lk(m_ritmoMx); m_ritmoCv.wait(lk, [&] { return v.naFila == 0; }); falta = v.cerca; } // a copia anterior desta vaga ja saiu
    if (m_rCerca->GetCompletedValue() < falta) { m_rCerca->SetEventOnCompletion(falta, m_vagaEvento); WaitForSingleObject(m_vagaEvento, INFINITE); }
    garantirQuadro(); const uint32_t meios = quantos ? gravarMeio(origem, quantos) : 0u; Pendente ps[4];
    for (uint32_t k = 0; k <= meios; ++k) {
        if (!v.img[k]) { ImagemDesc d; d.largura = m_vagaW; d.altura = m_vagaH; d.formato = Formato::RGBA8; d.uso = Leitura | AlvoCor | Copia; d.nome = "quadro na espera"; v.img[k] = criarImagem(d); }
        ImgD12 *c = img(v.img[k]); estado(c->res, c->est, D3D12_RESOURCE_STATE_RENDER_TARGET); int32_t x, y; uint32_t w, h; const bool real = k == meios;
        pintar(cpuRtv(c->rtv), real ? origem : m_sai[k], real ? area : Retangulo{0, 0, m_xfA.sw, m_xfA.sh}, m_vagaW, m_vagaH, x, y, w, h);
        estado(c->res, c->est, D3D12_RESOURCE_STATE_COPY_SOURCE);
        ps[k] = {c->res, m_vaga, ag + std::chrono::nanoseconds(int64_t(m_fgInt * 1e6 * double(k) / double(meios + 1u))), m_xfQuadro, real, px21menu::vsync()}; }
    m_reflex.marcar(px21dx12::Reflex::EnvioInicio, m_xfQuadro); enviar(); m_reflex.marcar(px21dx12::Reflex::EnvioFim, m_xfQuadro);
    { std::lock_guard<std::mutex> lk(m_ritmoMx); v.naFila = meios + 1u; for (uint32_t k = 0; k <= meios; ++k) m_pend.push_back(ps[k]); } m_ritmoCv.notify_all(); m_vaga = (m_vaga + 1u) % kVagas;
    const uint64_t antes = m_fgFeitos; m_fgFeitos += meios;
}

} // namespace

// PX21 V80ui: ha placa de verdade com Direct3D 12? (dispositivo nulo = so a pergunta)
bool testarD3D12(std::string &motivo) {
    IDXGIFactory4 *fab = nullptr; bool ok = false;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory4), reinterpret_cast<void **>(&fab)))) { motivo = "DXGI 1.4 ausente"; return false; }
    IDXGIAdapter1 *ad = nullptr;
    for (UINT i = 0; !ok && fab->EnumAdapters1(i, &ad) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d; ad->GetDesc1(&d);
        ok = !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && SUCCEEDED(D3D12CreateDevice(ad, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr));
        ad->Release(); ad = nullptr;
    }
    fab->Release(); if (!ok) motivo = "nenhuma placa"; return ok;
}
// PX21 V80zq: o dispositivo auxiliar do Direct3D 11
struct Auxiliar final : Auxiliar12 { DispositivoD12 d;
    Dispositivo &disp() override { return d; }
    ImagemId partilhar(uint32_t w, uint32_t h, Partilha p, HANDLE &a) override { return d.partilhar(w, h, p, a); }
    HANDLE cerca() override { return d.alcaCerca(); }
    void esperar(uint64_t v) override { d.esperar11(v); }
    void sinalizar(uint64_t v) override { d.sinalizar11(v); }
    void largarTela() override { d.largarTela(); } };
std::unique_ptr<Auxiliar12> criarAuxiliar12(const LUID &placa, HWND janela, std::string &motivo) { auto a = std::make_unique<Auxiliar>(); if (!a->d.iniciar(motivo, &placa, janela)) return nullptr; return a; }
std::unique_ptr<Dispositivo> criarD3D12(std::string &motivo) {
    auto d = std::make_unique<DispositivoD12>();
    if (!d->iniciar(motivo)) return nullptr;
    return d;
}

} // namespace px21rhi
#endif
