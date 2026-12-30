#pragma once
// PX21 V73: camada grafica independente da API (OpenGL hoje; Vulkan, D3D11 e D3D12 depois).
// O GS nativo (px21_renderizador.cpp) so fala com esta interface: alvos de desenho,
// texturas, lotes de vertices com estado de pipeline e a imagem final. Nenhum codigo
// fora de src/lib/gfx/ chama a API grafica diretamente.
//
// Convencoes:
// - Coordenadas de pixel "1x" sao as do GS; cada textura de alvo tem tamanho 1x * escala.
// - Linha 0 de toda textura = linha 0 do GS (topo da imagem).
// - Cores dos vertices e das texturas sao os valores crus do GS (0..255; alfa 0x80 = 1.0).
#include <cstdint>
#include <memory>
#include <mutex> // V80pf
#include <string>
#include <vector>
#include "runtime/reescrita/px21_skin_placa.h" // V80ti

namespace px21gfx {

enum class Api : uint8_t { OpenGL, Vulkan, D3D11, D3D12, Metal }; // V80qt: Metal (Apple)
const char *apiName(Api api);
bool parseApi(const std::string &name, Api &out);

using TextureId = uint32_t; // 0 = nenhuma

enum class Format : uint8_t { RGBA8, Depth32F, BC7 /* V80ws: so por createTextureBC7 */ };

enum class Prim : uint8_t { Triangles, Lines, Points, TriangleStrip }; // V80bg: TriangleStrip (so no renderizador nativo)
enum class BlendFactor : uint8_t { Zero, One, Src1Alpha, InvSrc1Alpha, DstAlpha, InvDstAlpha };
enum class BlendOp : uint8_t { Add, Subtract, RevSubtract };
enum class DepthFunc : uint8_t { Never, Always, GEqual, Greater, Less, LEqual }; // V80bg: Less/LEqual (renderizador nativo)
enum class Wrap : uint8_t { Repeat, Clamp };

// Bits do shader (o dispositivo compila uma variante por combinacao usada).
namespace shader {
constexpr uint64_t TME = 1ull << 0;
constexpr int TFX_SHIFT = 1;            // 2 bits: MODULATE, DECAL, HIGHLIGHT, HIGHLIGHT2
constexpr uint64_t TCC = 1ull << 3;
constexpr uint64_t FGE = 1ull << 4;
constexpr uint64_t ATE = 1ull << 5;
constexpr int ATST_SHIFT = 6;           // 3 bits
constexpr uint64_t ATST_INVERT = 1ull << 9;
constexpr uint64_t FBA = 1ull << 10;
constexpr int MUL_SHIFT = 11;           // 3 bits: 0 nada, 1 Cs*F, 2 Cs*(1+F), 3 Cs*(1-F), 4 zero
constexpr int FACTOR_SHIFT = 14;        // 2 bits: 0 As, 1 FIX, 2 (fator so no blend fixo)
constexpr uint64_t REGION = 1ull << 16; // busca manual (REGION_*, ou REPEAT sobre um alvo)
constexpr int WRAPU_SHIFT = 17;         // 2 bits (modo do GS)
constexpr int WRAPV_SHIFT = 19;         // 2 bits
constexpr int RTTEXA_SHIFT = 21;        // 2 bits: alfa de textura lida de alvo (0 nada, 1 CT24, 2 CT16) via TEXA
constexpr uint64_t PABE = 1ull << 23;   // PABE na mistura (Cs-Cd)*As+Cd: alfa < 0x80 nao mistura
constexpr int PALRT_SHIFT = 24;         // 3 bits (V80am/V80ao): textura lida de alvo na placa (1 T8, 2 T8H, 3 CT16 de alvo CT32, 4 CT32 de alvo CT16)
constexpr uint64_t PALGPU = 1ull << 27; // V80bb: paleta lida direto do alvo na placa (CSM1, CT32)
constexpr uint64_t FAMILIA5 = 1ull << 28; // V80bh: vertices calculados na placa pelo shader da familia 5 da VU1
constexpr uint64_t LUZPIXEL = 1ull << 30; // V80jc: luz dos modelos da familia 5 por pixel (PX21_LUZ_PIXEL=1)
constexpr uint64_t BLOOM_SOMA = 1ull << 31; // V80zzt: com BLOOM: o filtro da soma de volta a tela, feito no tamanho da fonte
constexpr uint64_t BLOOM = 1ull << 29;    // V80jb: filtro moderno do brilho (13 amostras ao reduzir, tenda 3x3 ao ampliar)
}

struct BlendState {
    bool enable = false;
    BlendOp op = BlendOp::Add;
    BlendFactor src = BlendFactor::One, dst = BlendFactor::Zero;
};

struct Pipeline {
    uint64_t shaderBits = 0;
    BlendState blend;
    bool depthTest = false, depthWrite = false;
    DepthFunc depthFunc = DepthFunc::Always;
    uint8_t colorMask = 0xF; // bit0 R, bit1 G, bit2 B, bit3 A
    Prim prim = Prim::Triangles;
    bool operator==(const Pipeline &o) const {
        return shaderBits == o.shaderBits && blend.enable == o.blend.enable && blend.op == o.blend.op &&
               blend.src == o.blend.src && blend.dst == o.blend.dst && depthTest == o.depthTest &&
               depthWrite == o.depthWrite && depthFunc == o.depthFunc && colorMask == o.colorMask && prim == o.prim;
    }
};

// 32 bytes. x/y em pixels 1x do alvo (ja sem XYOFFSET), z ja normalizado em 0..1,
// cor crua do GS, (s, t, q) com s/q e t/q em texels 1x da textura, neblina 0..255.
struct Vertex {
    float x, y, z;
    uint8_t r, g, b, a;
    float s, t, q;
    float fog;
};
static_assert(sizeof(Vertex) == 32, "Vertex com 32 bytes");

struct DrawUniforms {
    float texDim[2] = {1.0f, 1.0f};    // dimensoes 1x da fonte (para coordenadas normalizadas)
    float texOffset[2] = {0.0f, 0.0f}; // deslocamento em texels 1x dentro da fonte
    float texelScale = 1.0f;           // escala da fonte (1 decodificada, S para alvos)
    int32_t texSize[2] = {1, 1};       // TW, TH do GS
    int32_t region[4] = {0, 0, 0, 0};  // MINU, MAXU, MINV, MAXV
    float aref = 0.0f;
    float fix = 128.0f;
    float fogColor[3] = {0.0f, 0.0f, 0.0f};
    float texa[3] = {0.0f, 0.0f, 0.0f}; // TA0, TA1, AEM
    int32_t pal[4] = {0, 0, 0, 0};       // V80am: tbp (blocos), tbw, fbp e fbw do alvo lido como 8 bits
    int32_t clut[4] = {0, 0, 0, 0};      // V80bb: cbp da paleta, fbp e fbw do alvo onde ela esta
    bool operator==(const DrawUniforms &o) const;
};

struct DrawCommand {
    Pipeline pipeline;
    TextureId texture = 0;
    TextureId palette = 0; // V80am: paleta (256x1) da leitura de 8 bits no alvo
    bool linear = false;
    Wrap wrapU = Wrap::Clamp, wrapV = Wrap::Clamp;
    DrawUniforms uniforms;
    int32_t scissor[4] = {0, 0, 0, 0}; // x, y, largura, altura em pixels da textura do alvo
    uint32_t firstVertex = 0, vertexCount = 0;
};

struct Pass {
    TextureId color = 0, depth = 0;
    uint32_t width = 0, height = 0; // tamanho real (ja escalado)
    float scale = 1.0f;
};

struct PresentSource {
    TextureId texture = 0;
    float sourceScale = 1.0f;   // escala da textura de origem
    int32_t x = 0, y = 0;       // origem em pixels 1x
    uint32_t width = 640, height = 448; // area mostrada, em pixels 1x
    uint64_t tick = 0;
    uint32_t displayFbp = 0, sourceFbp = 0;
    bool usedPreferred = false;
};

// =============================================================================================
// V80bg — Reescrita para PC, etapa 2: recursos do RENDERIZADOR NATIVO.
// Modelo das APIs modernas (Vulkan/D3D12), nao do OpenGL (REESCRITA_PC/PLANO.md, regras 7 e 8):
//  - recursos ficam na placa e sao criados uma vez (buffers, programas, pipelines);
//  - o estado de desenho e um bloco pronto e imutavel (PipelineDesc -> PipelineId);
//  - cada desenho e um pedido completo e independente (NativeDraw), entregue em lista (submit);
//  - nada de estado global: o que um desenho usa esta todo no proprio NativeDraw.
// Cada API implementa estes conceitos do seu jeito (OpenGL: VAO/UBO/programa por dentro; Vulkan:
// VkPipeline/VkBuffer/VkCommandBuffer; D3D12: PSO/recursos/listas de comandos).
// Ids: valem na hora; a criacao segue a ordem da fila do dispositivo (como as texturas).
// =============================================================================================
using BufferId = uint32_t;   // 0 = nenhum
using ProgramId = uint32_t;  // 0 = nenhum
using PipelineId = uint32_t; // 0 = nenhum

enum class BufferKind : uint8_t { Vertex, Index, Constant };

// Formatos de entrada de vertice (os que os UNPACK do jogo produzem: V4-32, V3-32, V2-32, V4-8, V4-16...).
enum class AttribFormat : uint8_t {
    Float1, Float2, Float3, Float4,
    UByte4Norm,  // 0..255 -> 0..1
    UByte4,      // inteiro sem sinal
    Short4Norm,  // -32768..32767 -> -1..1
    Short4,      // inteiro com sinal
    UInt1, UInt4 // inteiros de 32 bits
};

struct VertexAttrib {
    uint8_t location = 0;  // posicao no shader
    uint8_t binding = 0;   // de qual fluxo de vertices (0 ou 1)
    AttribFormat format = AttribFormat::Float4;
    uint16_t offset = 0;   // bytes dentro do vertice
};

struct VertexLayout {
    uint16_t stride[2] = {0, 0};          // bytes por vertice em cada fluxo
    bool perInstance[2] = {false, false}; // fluxo avanca por instancia
    std::vector<VertexAttrib> attribs;
};

enum class CullMode : uint8_t { None, Front, Back };
enum class IndexType : uint8_t { U16, U32 };

// Shaders de um programa. A fonte e escrita uma vez e convertida na compilacao do projeto para a
// linguagem de cada API; cada dispositivo usa o campo da sua API. Convencoes para todas as APIs:
//  - blocos de constantes nos slots 0..3 (GLSL: layout(std140, binding = N) uniform ...);
//  - texturas nos slots 0..3 (GLSL: layout(binding = N) uniform sampler2D ...);
//  - entradas de vertice pelas locations do VertexLayout.
struct ShaderSource {
    const char *name = "";
    const char *glslVertex = nullptr;   // OpenGL 4.3 core
    const char *glslFragment = nullptr;
    // futuros: SPIR-V (Vulkan) e DXBC/DXIL (D3D11/12), gerados na compilacao a partir da mesma fonte
    const void *spirvVertex = nullptr; size_t spirvVertexBytes = 0;
    const void *spirvFragment = nullptr; size_t spirvFragmentBytes = 0;
    const void *dxVertex = nullptr; size_t dxVertexBytes = 0;
    const void *dxPixel = nullptr; size_t dxPixelBytes = 0;
};

struct BlendDesc {               // mistura comum de PC (o BlendState acima e o do GS)
    bool enable = false;
    BlendOp op = BlendOp::Add;
    enum class Factor : uint8_t { Zero, One, SrcAlpha, InvSrcAlpha, DstAlpha, InvDstAlpha, SrcColor, InvSrcColor, DstColor, InvDstColor };
    Factor src = Factor::One, dst = Factor::Zero;
    Factor srcAlpha = Factor::One, dstAlpha = Factor::Zero;
};

struct PipelineDesc {
    ProgramId program = 0;
    VertexLayout layout;
    Prim prim = Prim::Triangles;
    BlendDesc blend;
    bool depthTest = false, depthWrite = false;
    DepthFunc depthFunc = DepthFunc::LEqual;
    CullMode cull = CullMode::None;
    bool frontCounterClockwise = true;
    uint8_t colorMask = 0xF;
};

struct ConstantBinding { uint8_t slot = 0; BufferId buffer = 0; uint32_t offset = 0, size = 0; };
struct TextureBinding  { uint8_t slot = 0; TextureId texture = 0; bool linear = true; Wrap wrapU = Wrap::Repeat, wrapV = Wrap::Repeat; };

// Um desenho completo. offset de constantes: multiplo de 256 bytes (exigencia comum a todas as APIs).
struct NativeDraw {
    PipelineId pipeline = 0;
    BufferId vertexBuffer[2] = {0, 0};
    uint32_t vertexOffset[2] = {0, 0};  // bytes
    BufferId indexBuffer = 0;           // 0 = desenho sem indices
    IndexType indexType = IndexType::U16;
    uint32_t indexOffset = 0;           // bytes
    uint32_t first = 0, count = 0;      // primeiro indice/vertice e quantidade
    int32_t baseVertex = 0;
    uint32_t instances = 1;
    ConstantBinding constants[4];
    uint8_t constantCount = 0;
    TextureBinding textures[4];
    uint8_t textureCount = 0;
    int32_t scissor[4] = {0, 0, 0, 0}; // x, y, largura, altura em pixels reais; largura 0 = sem recorte
};

// Destino de uma lista de desenhos nativos: as mesmas texturas de alvo do GS nativo (tamanho real).
struct NativePass {
    TextureId color = 0, depth = 0;
    uint32_t width = 0, height = 0;
    bool clearColor = false, clearDepth = false;
    float clearRgba[4] = {0, 0, 0, 0};
    float clearDepthValue = 1.0f;
};

// PX21 V80py (etapa 9b): o antigo px21gfx::Gravador saiu. Os desenhos vao pela GRAVADOR DE DESENHOS (px21gfx::Gravador, px21_gravador.h),
// que grava direto na interface nova (px21rhi, modelo Vulkan/DX12). Ficam aqui so os tipos do jogo (estado do GS, lotes F5).

// PX21 V80pf (etapa 17, otimizacao: malloc/free): os vetores de cada lote vem de uma RESERVA: o destrutor devolve a capacidade e o
// proximo lote reaproveita (assign/clear nao realocam). Limite de 2048 buffers e 4 MB cada.
template <typename T> struct ReservaV80pf {
    std::mutex mx; std::vector<std::vector<T>> livres;
    std::vector<T> tirar() { std::lock_guard<std::mutex> lk(mx); if (livres.empty()) return {}; std::vector<T> v = std::move(livres.back()); livres.pop_back(); return v; }
    void devolver(std::vector<T> &&v) {
        if (!v.capacity() || v.capacity() * sizeof(T) > (4u << 20)) return;
        v.clear(); std::lock_guard<std::mutex> lk(mx); if (livres.size() < 2048u) livres.push_back(std::move(v));
    }
};
// V80qa: as reservas vivem ate o fim do processo (sem destrutor estatico): lotes devolvidos na saida nao tocam memoria ja liberada
inline ReservaV80pf<uint8_t> &reservaVertices() { static auto *r = new ReservaV80pf<uint8_t>(); return *r; }
inline ReservaV80pf<uint32_t> &reservaIndices() { static auto *r = new ReservaV80pf<uint32_t>(); return *r; }
// PX21 V81n: dados que podem ser PROPRIOS (vetor) ou uma referencia a dados prontos e imutaveis (peca guardada, px21_malha_guardada.h). Ler nunca copia;
// escrever() copia antes, so se for referencia. Medido na V81m: copiar os vertices guardados a cada quadro custava quase o mesmo que converte-los.
struct FixoIndices { std::vector<uint32_t> b; };
struct FixoMalha { std::vector<uint8_t> b;
    mutable std::shared_ptr<const FixoIndices> indices[2]; mutable uint64_t chave[2] = {0, 0}; // so a thread do desenho: triangulos e chave da malha na placa, por sentido
    struct Deslocada { uint32_t row[3]; std::shared_ptr<const FixoMalha> m; }; mutable std::vector<Deslocada> deslocadas; mutable uint32_t vezDeslocada = 0; /* V81r: por onde comecar a busca */ }; // so a thread do jogo: a mesma peca em cada lugar do cenario
template <typename T, typename F> class Fatia {
    std::vector<T> v; std::shared_ptr<const F> f;
public:
    Fatia() = default;
    Fatia &operator=(std::vector<T> &&x) { f.reset(); v = std::move(x); return *this; }
    const T *data() const { return f ? f->b.data() : v.data(); }
    size_t size() const { return f ? f->b.size() : v.size(); }
    bool empty() const { return size() == 0u; }
    const T *begin() const { return data(); }
    const T *end() const { return data() + size(); }
    const T &operator[](size_t i) const { return data()[i]; }
    std::vector<T> &proprio() { if (f) { const auto g = std::move(f); f.reset(); v.assign(g->b.begin(), g->b.end()); } return v; }
    T *escrever() { return proprio().data(); }
    void assign(size_t n, const T &x) { f.reset(); v.assign(n, x); }
    void fixar(std::shared_ptr<const F> x) { v.clear(); f = std::move(x); }
    const std::shared_ptr<const F> &fixa() const { return f; }
    std::vector<T> soltar() { f.reset(); return std::move(v); }
    bool operator==(const Fatia &o) const { return size() == o.size() && std::equal(begin(), end(), o.begin()); }
};
using Vertices48 = Fatia<uint8_t, FixoMalha>;
using Indices32 = Fatia<uint32_t, FixoIndices>;
// V80bh: lote da familia 5 da VU1: vertices crus (48 bytes cada) + indices; o shader da familia 5 calcula posicao, textura e cor.
struct Familia5Draw {
    Vertices48 vertices;             // 48 bytes por vertice (V81n)
    Indices32 indices;               // lista de triangulos
    float constantes[48] = {};       // bloco std140 do lote (192 bytes; V80gp: 3 luzes)
    float conversao[8] = {};         // ofx, ofy (pixels 1x), zMax, zFaixa, tw, th, 0, 0
    bool descartaCostas = false;
    uint64_t chave = 0;              // V80yo: resumo da malha (vertices + indices) feito por quem montou; 0 = o Gravador calcula
    std::shared_ptr<const px21skinplaca::Info> skin; // V80ti: paletas dos ossos (vertices na pose fixa; o Gravador poe as paletas no buffer dos lotes)
    Familia5Draw() = default;
    Familia5Draw(const Familia5Draw &) = default;
    Familia5Draw(Familia5Draw &&) = default;
    Familia5Draw &operator=(const Familia5Draw &) = default;
    Familia5Draw &operator=(Familia5Draw &&) = default;
    ~Familia5Draw() { reservaVertices().devolver(vertices.soltar()); reservaIndices().devolver(indices.soltar()); } // V80pf
};
class Gravador;
uint64_t chaveMalhaF5(const Familia5Draw &l); // V80yo: a mesma chave que o Gravador usa na arena

} // namespace px21gfx

#include "runtime/gfx/px21_gravador.h" // V80py: a gravador de desenhos (depois dos tipos acima)
