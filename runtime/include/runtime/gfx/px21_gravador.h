// PX21 V80py (etapa 9b, passo b): GRAVADOR DE DESENHOS sobre a interface nova (px21rhi). Recebe os desenhos do jogo no vocabulario do
// jogo (estado do GS por desenho, lotes dos modelos F5, passes nativos do brilho, alvos e texturas) e grava direto na px21rhi,
// no modelo Vulkan/DX12: passes declarados, tabela unica de texturas (o desenho so leva o indice), registros de desenho num buffer
// de armazenamento (constante empurrada = indice), modelos F5 com malhas RESIDENTES numa arena e desenho INDIRETO em lote.
// Nada de OpenGL aqui; cada API (Vulkan, D3D12, D3D11, OpenGL) entra so pela px21rhi.
// Classe concreta (sem funcoes virtuais): o compilador liga as chamadas direto.
#pragma once
#include <array>
#include <map>
#include <unordered_map>
#include "runtime/gfx/px21_gfx.h"
#include "runtime/gfx/px21_rhi.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
class Px21OrderedJobsV19;

namespace px21gfx {

class Gravador {
public:
    Gravador(std::unique_ptr<px21rhi::Dispositivo> d, uint32_t escala);
    ~Gravador();
    Api api() const;
    uint32_t scale() const { return 1u; } // V80xj: o jogo trabalha em pixels de 640x448; a conversao para a placa e so aqui dentro
    // PX21 V80xj: ALVOS NO TAMANHO EXATO DA TELA. ex/ey = pixels da placa por pixel do jogo (fracionarios, diferentes em x e y). Os alvos
    // nascem por createTarget(largura, altura do jogo); passes, recortes e copias entre alvos continuam em pixels do jogo. Passes
    // NATIVOS (submit) sao em pixels da placa: real() da o tamanho e a escala do alvo.
    struct Real { uint32_t w = 1, h = 1; float ex = 1.0f, ey = 1.0f; };
    static uint32_t pixel(float v, float e) { const float p = v * e; return p <= 0.0f ? 0u : uint32_t(std::ceil(p - 0.002f)); } // 1o pixel cujo centro esta depois de v
    static Real real(uint32_t w, uint32_t h, float ex, float ey) { Real r; r.w = std::max(1u, pixel(float(w), ex)); r.h = std::max(1u, pixel(float(h), ey)); r.ex = float(r.w) / float(std::max(1u, w)); r.ey = float(r.h) / float(std::max(1u, h)); return r; }
    Real real(uint32_t w, uint32_t h) const { return real(w, h, m_ex.load(std::memory_order_relaxed), m_ey.load(std::memory_order_relaxed)); }
    float escalaX() const { return m_ex.load(std::memory_order_relaxed); }
    float escalaY() const { return m_ey.load(std::memory_order_relaxed); }
    uint32_t geracaoEscala() const { return m_geracao.load(std::memory_order_relaxed); }
    void escalaAlvos(float ex, float ey) { m_ex.store(ex, std::memory_order_relaxed); m_ey.store(ey, std::memory_order_relaxed); m_geracao.fetch_add(1u, std::memory_order_relaxed); }
    TextureId createTarget(uint32_t width, uint32_t height, Format format); // alvo (tamanho do jogo)
    px21rhi::Dispositivo &rhi() { return *m_d; }

    // texturas e alvos (os ids sao os da px21rhi)
    TextureId createTexture(uint32_t width, uint32_t height, Format format);
    // V80ws: textura BC7 pronta, com todos os niveis em sequencia (px21_bc7.h). So se rhi().capacidades().bc7
    struct FaixaBc7 { uint8_t lo = 0, hi = 255; bool sabe = false; };
    static FaixaBc7 medirAlfaBc7(const std::vector<uint8_t> &dados); // V80zi: percorre a imagem inteira: chamar na thread que leu o arquivo
    TextureId createTextureBC7(uint32_t width, uint32_t height, uint32_t niveis, std::vector<uint8_t> &&dados, const FaixaBc7 *medida = nullptr);
    // V80zi: imagem grande: nasce vazia e recebe faixas (linhas de blocos de um nivel); so pode ser desenhada depois da ultima
    TextureId criarBc7Vazia(uint32_t width, uint32_t height, uint32_t niveis, const FaixaBc7 &f);
    void enviarFaixaBc7(TextureId id, uint32_t nivel, uint32_t linha, uint32_t linhas, std::shared_ptr<const std::vector<uint8_t>> dados, size_t pos, size_t bytes);
    void destroyTexture(TextureId id);
    void writeTexture(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, std::vector<uint32_t> &&rgba, uint32_t scale);
    void copyTexture(TextureId src, TextureId dst, int32_t sx, int32_t sy, int32_t dx, int32_t dy, uint32_t w, uint32_t h);
    void clearColor(TextureId id, const float rgba[4]);
    void clearDepth(TextureId id, float depth);
    void readTexture(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t scale, std::vector<uint32_t> &out);

    // desenhos do GS (estado por desenho) e dos modelos F5 (lotes juntados num desenho indireto)
    void draw(const Pass &pass, std::vector<Vertex> &&vertices, std::vector<DrawCommand> &&commands);
    void drawFamilia5(const Pass &pass, std::vector<DrawCommand> &&commands, Familia5Draw &&lote);

    // passes nativos (brilho): programas com fonte GLSL; buffers de constantes atualizados por quadro
    BufferId createBuffer(BufferKind kind, uint32_t bytes);
    void updateBuffer(BufferId id, uint32_t offset, std::vector<uint8_t> &&bytes);
    void destroyBuffer(BufferId id);
    ProgramId createProgram(const ShaderSource &source);
    PipelineId createPipeline(const PipelineDesc &desc);
    void submit(const NativePass &pass, std::vector<NativeDraw> &&draws);

    // fim do quadro: mostra 'source' na janela (swapchain da px21rhi)
    void present(const PresentSource &source);
    void suavizar(TextureId cor); // V80xl: antialiasing da cena 3D (chamado logo antes do HUD; uma vez por quadro)
    void flush() {}

private:
    // V80qa: THREAD DE GRAVACAO. O jogo so entrega os pedidos (dados movidos) numa fila ordenada; esta thread grava as listas da
    // px21rhi (traducao, malhas na arena, registros, desenhos). Os lotes F5 se juntam do lado do jogo e vao num pedido so.
    struct Impl;
    struct Pend;
    void postar(std::function<void()> f, size_t bytes, const char *nome = "outro"); // V80qv: nome para PX21_TEMPO_TAREFAS
    void enviarPendLocked();
    void destroyTextureJa(TextureId id);
    void writeTextureJa(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, std::vector<uint32_t> &&rgba, uint32_t scale);
    void copyTextureJa(TextureId src, TextureId dst, int32_t sx, int32_t sy, int32_t dx, int32_t dy, uint32_t w, uint32_t h);
    void clearColorJa(TextureId id, const float rgba[4]);
    void clearDepthJa(TextureId id, float depth);
    void readTextureJa(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t scale, std::vector<uint32_t> &out);
    void drawJa(const Pass &pass, std::vector<Vertex> &&vertices, std::vector<DrawCommand> &&commands);
    void updateBufferJa(BufferId id, uint32_t offset, std::vector<uint8_t> &&bytes);
    void destroyBufferJa(BufferId id);
    void submitJa(const NativePass &pass, std::vector<NativeDraw> &&draws);
    void presentJa(const PresentSource &source);
    void suavizarJa(TextureId cor); // V80xl
    void contornarJa(TextureId cor); // V80xw: contorno do cel shading
    void ampliarJa(TextureId cor);   // V80zj: ampliacao temporal da cena, antes do HUD
    void prepararSuaviza(); // V80xn
    px21rhi::ImagemId fsr1(TextureId origem, const px21rhi::Retangulo &area); // V80ro: FSR 1 (EASU + RCAS) antes da apresentacao
    std::unique_ptr<px21rhi::Dispositivo> m_d;
    std::unique_ptr<Impl> m;
    std::atomic<float> m_ex{1.0f}, m_ey{1.0f}; std::atomic<uint32_t> m_geracao{1u}; // V80xj
    TextureId criarTextura(uint32_t width, uint32_t height, Format format, float ex, float ey);
    std::mutex m_pendMx; std::unique_ptr<Pend> m_pend;
    // PX21 V80xk: PASSADAS DO TESTE DE ALFA. O GS desenha quem passa no teste e, noutra passada, quem falha (AFAIL: so cor). Com textura e
    // vertices opacos ninguem falha, mas a placa calculava a segunda passada inteira para jogar fora (modelos a 2x; chefe robo: 10 ms por
    // quadro na Radeon 610M), e as passadas alternadas impediam juntar os lotes. Aqui fica o menor/maior alfa de cada textura (anotado ao
    // escrever; alvos e texturas copiadas nao entram): ninguem falha -> sem teste e sem a 2a passada; ninguem passa -> sem a 1a. Mesma
    // imagem. Conferencia: PX21_ALFA_PASSADAS=0 volta as duas.
    struct FaixaAlfa { uint32_t w = 0, h = 0; uint8_t lo = 0, hi = 255; bool cheia = false, vale = true, alvo = false; /* V80zzf */ };
    std::mutex m_alfaMx; std::unordered_map<TextureId, FaixaAlfa> m_alfa; std::map<std::array<uint32_t, 4>, uint64_t> m_alfaResumo; /* V80xk3: PX21_ALFA_RESUMO=1 */ uint64_t m_alfaContas[4] = {0, 0, 0, 0}; // sem teste, passadas tiradas, mantidas
    void alfaEscrita(TextureId id, uint32_t w, uint32_t h, bool inteira, uint8_t lo, uint8_t hi);
    void alfaDesenhada(const Pass &pass, const std::vector<Vertex> &verts, const std::vector<DrawCommand> &cmds); // V80zzf
    void alfaPerdida(TextureId id) { std::lock_guard<std::mutex> lk(m_alfaMx); if (auto it = m_alfa.find(id); it != m_alfa.end()) it->second.vale = false; }
    void tirarPassadas(std::vector<DrawCommand> &cmds, const std::vector<Vertex> *verts, const Familia5Draw *lote);
    std::atomic<uint32_t> m_proxBuf{1}, m_proxProg{1}, m_proxPipe{1};
    std::mutex m_aquecerMx; std::vector<std::thread> m_aquecer; // V80xk: pipelines nativos feitos na abertura
    std::thread m_preparo; // V80qc: preparo das variantes conhecidas na abertura
    Px21OrderedJobsV19 *m_fila = nullptr; // V80qy: a mesma fila, lida pela propria thread dela (vale ate o fim do encerramento)
    std::unique_ptr<Px21OrderedJobsV19> m_jobs; // por ultimo: termina primeiro
};

// criado pelo registro (gs_backend_registry): api escolhida no px21.ini / PX21_GFX_API
std::unique_ptr<Gravador> criarGravador(Api api, uint32_t escala, std::string &motivo);

} // namespace px21gfx
