// PX21 V80qc (etapa 9b, passo c): BACKEND OPENGL 4.3 DA INTERFACE NOVA (px21rhi). O OpenGL se adapta ao modelo Vulkan/DX12:
//  - "lista" = execucao imediata na thread dona do contexto (a thread de gravacao da gravador de desenhos); criar recursos de outra thread so
//    registra (o objeto GL nasce no primeiro uso, ja na thread certa);
//  - tabela unica de texturas -> o desenho liga as 4 texturas dos seus slots nas unidades 0..3 (PX21_TEXTURA(k) = slot k);
//  - constantes empurradas -> bloco uniforme (binding 7) numa fatia da memoria do quadro;
//  - armazenamento -> SSBO (bindings 1 e 2), bloco -> UBO (binding 0); instancia base -> atributo por instancia (local 15);
//  - memoria do quadro: buffer mapeado PERSISTENTE (ARB_buffer_storage, quase todos os drivers) ou, sem ele, copia de sombra;
//  - profundidade 0..1 (ARB_clip_control), frente anti-horaria no NDC (igual ao contrato), recorte/viewport com a linha 0 = memoria 0.
// Apresentacao: SDL_GL_SwapWindow com vsync; foto pelo glReadPixels. O OpenGL 3.3 (passo c2) entra depois por este mesmo arquivo.
#include "runtime/reescrita/px21_chaves.h" // V81v
#if defined(PX21_TEM_SDL2)
#include "runtime/reescrita/px21_menu.h" // V80rk: VSync vivo
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_janela.h"
#include <SDL.h>
#include <GL/glcorearb.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace px21janela { void *janelaSdlV80qc(); }

namespace px21rhi {
namespace {

#define PX21_GL_FUNCS(X) \
    X(PFNGLGENTEXTURESPROC, GenTextures) X(PFNGLDELETETEXTURESPROC, DeleteTextures) X(PFNGLBINDTEXTUREPROC, BindTexture) \
    X(PFNGLTEXSTORAGE2DPROC, TexStorage2D) X(PFNGLTEXSUBIMAGE2DPROC, TexSubImage2D) X(PFNGLCOMPRESSEDTEXSUBIMAGE2DPROC, CompressedTexSubImage2D) X(PFNGLTEXPARAMETERIPROC, TexParameteri) \
    X(PFNGLACTIVETEXTUREPROC, ActiveTexture) X(PFNGLGENSAMPLERSPROC, GenSamplers) X(PFNGLSAMPLERPARAMETERIPROC, SamplerParameteri) \
    X(PFNGLBINDSAMPLERPROC, BindSampler) X(PFNGLDELETESAMPLERSPROC, DeleteSamplers) \
    X(PFNGLGENBUFFERSPROC, GenBuffers) X(PFNGLDELETEBUFFERSPROC, DeleteBuffers) X(PFNGLBINDBUFFERPROC, BindBuffer) \
    X(PFNGLBUFFERDATAPROC, BufferData) X(PFNGLBUFFERSUBDATAPROC, BufferSubData) X(PFNGLBINDBUFFERRANGEPROC, BindBufferRange) \
    X(PFNGLMAPBUFFERRANGEPROC, MapBufferRange) X(PFNGLUNMAPBUFFERPROC, UnmapBuffer) X(PFNGLCOPYBUFFERSUBDATAPROC, CopyBufferSubData) \
    X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) X(PFNGLDRAWBUFFERSPROC, DrawBuffers) X(PFNGLREADBUFFERPROC, ReadBuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus) X(PFNGLREADPIXELSPROC, ReadPixels) \
    X(PFNGLCREATESHADERPROC, CreateShader) X(PFNGLSHADERSOURCEPROC, ShaderSource) X(PFNGLCOMPILESHADERPROC, CompileShader) \
    X(PFNGLGETSHADERIVPROC, GetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) X(PFNGLDELETESHADERPROC, DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram) X(PFNGLATTACHSHADERPROC, AttachShader) X(PFNGLLINKPROGRAMPROC, LinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) X(PFNGLDELETEPROGRAMPROC, DeleteProgram) \
    X(PFNGLUSEPROGRAMPROC, UseProgram) \
    X(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays) X(PFNGLDELETEVERTEXARRAYSPROC, DeleteVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray) \
    X(PFNGLENABLEPROC, Enable) X(PFNGLDISABLEPROC, Disable) X(PFNGLBLENDEQUATIONSEPARATEPROC, BlendEquationSeparate) \
    X(PFNGLBLENDFUNCSEPARATEPROC, BlendFuncSeparate) X(PFNGLDEPTHFUNCPROC, DepthFunc) X(PFNGLDEPTHMASKPROC, DepthMask) \
    X(PFNGLCOLORMASKPROC, ColorMask) X(PFNGLCULLFACEPROC, CullFace) X(PFNGLFRONTFACEPROC, FrontFace) X(PFNGLVIEWPORTPROC, Viewport) \
    X(PFNGLSCISSORPROC, Scissor) X(PFNGLCLEARBUFFERFVPROC, ClearBufferfv) \
     X(PFNGLFENCESYNCPROC, FenceSync) \
    X(PFNGLCLIENTWAITSYNCPROC, ClientWaitSync) X(PFNGLDELETESYNCPROC, DeleteSync) X(PFNGLFINISHPROC, Finish) X(PFNGLGETINTEGERVPROC, GetIntegerv) \
    X(PFNGLPIXELSTOREIPROC, PixelStorei) X(PFNGLGETSTRINGPROC, GetString) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer) X(PFNGLVERTEXATTRIBIPOINTERPROC, VertexAttribIPointer) \
    X(PFNGLVERTEXATTRIBDIVISORPROC, VertexAttribDivisor) X(PFNGLDRAWARRAYSINSTANCEDPROC, DrawArraysInstanced) \
    X(PFNGLDRAWELEMENTSINSTANCEDBASEVERTEXPROC, DrawElementsInstancedBaseVertex) X(PFNGLBLITFRAMEBUFFERPROC, BlitFramebuffer) \
    X(PFNGLGETUNIFORMBLOCKINDEXPROC, GetUniformBlockIndex) X(PFNGLUNIFORMBLOCKBINDINGPROC, UniformBlockBinding) \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) X(PFNGLUNIFORM1IPROC, Uniform1i)
// V80qp: so no 4.3 (no modo 3.3 ficam nulas e nao sao usadas)
#define PX21_GL_OPC(X) X(PFNGLBUFFERSTORAGEPROC, BufferStorage) X(PFNGLCLIPCONTROLPROC, ClipControl) \
    X(PFNGLCOPYIMAGESUBDATAPROC, CopyImageSubData) X(PFNGLVERTEXATTRIBFORMATPROC, VertexAttribFormat) \
    X(PFNGLVERTEXATTRIBIFORMATPROC, VertexAttribIFormat) X(PFNGLVERTEXATTRIBBINDINGPROC, VertexAttribBinding) \
    X(PFNGLVERTEXBINDINGDIVISORPROC, VertexBindingDivisor) X(PFNGLBINDVERTEXBUFFERPROC, BindVertexBuffer) \
    X(PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC, DrawArraysInstancedBaseInstance) \
    X(PFNGLDRAWELEMENTSINSTANCEDBASEVERTEXBASEINSTANCEPROC, DrawElementsInstancedBaseVertexBaseInstance) \
    X(PFNGLMULTIDRAWARRAYSINDIRECTPROC, MultiDrawArraysIndirect) X(PFNGLMULTIDRAWELEMENTSINDIRECTPROC, MultiDrawElementsIndirect) \
    X(PFNGLDISPATCHCOMPUTEPROC, DispatchCompute) X(PFNGLMEMORYBARRIERPROC, MemoryBarrier) X(PFNGLINVALIDATEFRAMEBUFFERPROC, InvalidateFramebuffer)

struct Gl {
#define X(t, n) t n = nullptr;
    PX21_GL_FUNCS(X) PX21_GL_OPC(X)
#undef X
    bool carregar(std::string &faltou) {
#define X(t, n) n = reinterpret_cast<t>(SDL_GL_GetProcAddress("gl" #n)); if (!n) { faltou = "gl" #n; return false; }
        PX21_GL_FUNCS(X)
#undef X
#define X(t, n) n = reinterpret_cast<t>(SDL_GL_GetProcAddress("gl" #n));
        PX21_GL_OPC(X)
#undef X
        return true;
    }
};

// cabecalho do OpenGL para o contrato dos shaders (o corpo e o mesmo do Vulkan/D3D)
// V80qp: modo 3.3 (minimo): sem layout(binding) (o backend liga depois de montar o programa), armazenamento vira bloco uniforme em fatias
// (96 registros / 80 lotes), sem 'precise'. As contas sao as mesmas.
std::string cabecalhoGl33(Estagio e) {
    std::string h = "#version 330 core\n#define precise\n"
                    "uniform sampler2D px21Slot[4];\n" // V80qv: lista (o GLSL ES nao aceita ## para colar nomes)
                    "#define PX21_TEXTURA(k) px21Slot[k]\n#define PX21_LAYOUT_CONSTANTES layout(std140)\n#define PX21_LAYOUT_BLOCO layout(std140)\n"
                    "#define PX21_LAYOUT_ARMAZ(n) layout(std140)\n#define PX21_ARMAZ_SO_LEITURA uniform\n#define PX21_N_DESENHOS 96\n#define PX21_N_LOTES 80\n"
                    "#define PX21_VARYING(l, c)\n#define PX21_VERTICE gl_VertexID\n";
    if (e == Estagio::Vertice) h += "layout(location = 15) in int px21Instancia;\n#define PX21_INSTANCIA px21Instancia\n";
    else h += "#define PX21_INSTANCIA 0\n";
    return h;
}
// V80qs: OpenGL ES 3.2 (Android sem Vulkan bom): mesmo caminho do 3.3 (blocos em fatias, ponteiros, laco), com o dialeto ES e as
// extensoes opcionais (distancias de recorte, mistura com 2 saidas). Testavel no Linux (o Mesa tem ES 3.2).
std::string cabecalhoGles(Estagio e) {
    std::string h = "#version 320 es\n#extension GL_EXT_clip_cull_distance : enable\n";
    if (e == Estagio::Pixel) h += "#extension GL_EXT_blend_func_extended : enable\n";
    h += "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
    return h + cabecalhoGl33(e).substr(std::string("#version 330 core\n").size());
}
// constantes locais com valor calculado (GLSL 4.20+) -> variaveis comuns no 3.3 (mesmo valor)
std::string semConstLocal(const std::string &src) {
    std::string out; out.reserve(src.size()); size_t i = 0;
    while (i < src.size()) {
        size_t f = src.find('\n', i); if (f == std::string::npos) f = src.size();
        std::string l = src.substr(i, f - i);
        const size_t nb = l.find_first_not_of(" \t");
        if (nb != std::string::npos && nb > 0 && l.compare(nb, 6, "const ") == 0) l.erase(nb, 6);
        // V81w: tambem no meio da linha ("{ const vec2 a = ...; const float b = ..."): o ES e o 3.3 so aceitam const com valor fixo
        if (nb != std::string::npos && nb > 0) for (const char *k : {"{ const ", "; const ", ") const "})
            for (size_t p = l.find(k); p != std::string::npos; p = l.find(k, p + 2)) l.erase(p + 2, 6);
        out += l; if (f < src.size()) out += '\n'; i = f + 1;
    }
    return out;
}
std::string cabecalhoGl(Estagio e) {
    std::string h = "#version 430 core\n"
                    "layout(binding = 0) uniform sampler2D px21Slot0;\nlayout(binding = 1) uniform sampler2D px21Slot1;\n"
                    "layout(binding = 2) uniform sampler2D px21Slot2;\nlayout(binding = 3) uniform sampler2D px21Slot3;\n"
                    "#define PX21_TEXTURA(k) px21Slot##k\n"
                    "#define PX21_LAYOUT_CONSTANTES layout(std140, binding = 7)\n"
                    "#define PX21_LAYOUT_BLOCO layout(std140, binding = 0)\n"
                    "#define PX21_LAYOUT_ARMAZ(n) layout(std430, binding = n)\n"
                    "#define PX21_VARYING(l, c)\n" // o GL casa as variaveis entre estagios pelo nome
                    "#define PX21_VERTICE gl_VertexID\n"
                    "#define PX21_ARMAZ_SO_LEITURA readonly buffer\n#define PX21_N_DESENHOS\n#define PX21_N_LOTES\n"; // V80qp
    if (e == Estagio::Vertice) h += "layout(location = 15) in int px21Instancia;\n#define PX21_INSTANCIA px21Instancia\n"; // instancia base (atributo por instancia)
    else h += "#define PX21_INSTANCIA 0\n";
    return h;
}

GLenum glFormatoInterno(Formato f) {
    switch (f) { case Formato::BC7: return 0x8E8C; /* V80ws: GL_COMPRESSED_RGBA_BPTC_UNORM */ case Formato::RGBA8: return GL_RGBA8; case Formato::BGRA8: return GL_RGBA8; case Formato::D32F: return GL_DEPTH_COMPONENT32F;
                 case Formato::RG16F: return GL_RG16F; case Formato::RGBA16F: return GL_RGBA16F; case Formato::R32U: return GL_R32UI; }
    return GL_RGBA8;
}
GLenum glFator(Fator f) {
    switch (f) { case Fator::Zero: return GL_ZERO; case Fator::Um: return GL_ONE; case Fator::AlfaFonte: return GL_SRC_ALPHA; case Fator::UmMenosAlfaFonte: return GL_ONE_MINUS_SRC_ALPHA;
                 case Fator::AlfaDestino: return GL_DST_ALPHA; case Fator::UmMenosAlfaDestino: return GL_ONE_MINUS_DST_ALPHA; case Fator::Alfa1Fonte: return GL_SRC1_ALPHA;
                 case Fator::UmMenosAlfa1Fonte: return GL_ONE_MINUS_SRC1_ALPHA; case Fator::CorFonte: return GL_SRC_COLOR; case Fator::CorDestino: return GL_DST_COLOR; }
    return GL_ONE;
}
GLenum glOp(Operacao o) {
    switch (o) { case Operacao::Soma: return GL_FUNC_ADD; case Operacao::Subtrai: return GL_FUNC_SUBTRACT; case Operacao::SubtraiInverso: return GL_FUNC_REVERSE_SUBTRACT;
                 case Operacao::Min: return GL_MIN; case Operacao::Max: return GL_MAX; }
    return GL_FUNC_ADD;
}
GLenum glCmp(Comparacao c) {
    switch (c) { case Comparacao::Nunca: return GL_NEVER; case Comparacao::Sempre: return GL_ALWAYS; case Comparacao::Menor: return GL_LESS; case Comparacao::MenorIgual: return GL_LEQUAL;
                 case Comparacao::Maior: return GL_GREATER; case Comparacao::MaiorIgual: return GL_GEQUAL; case Comparacao::Igual: return GL_EQUAL; }
    return GL_ALWAYS;
}
GLenum glPrim(Prim p) { return p == Prim::Triangulos ? GL_TRIANGLES : p == Prim::Faixa ? GL_TRIANGLE_STRIP : p == Prim::Linhas ? GL_LINES : GL_POINTS; }

struct ImgGl { ImagemDesc d; GLuint nome = 0; };
struct BufGl { BufferDesc d; GLuint nome = 0; uint8_t *ptr = nullptr; };
struct PipeGl {
    PipelineGraficoDesc g; PipelineComputeDesc c; bool compute = false;
    GLuint prog = 0, vao = 0; bool pronto = false, falhou = false;
};

class DispositivoGl;
class ListaGl final : public Lista {
public:
    explicit ListaGl(DispositivoGl &d) : m_d(d) {}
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
private:
    DispositivoGl &m_d;
    bool m_idx32 = true; uint64_t m_deslocIdx = 0; uint8_t m_empurradas[128] = {};
    // V80qd: no GL os buffers de vertices/indices sao estado do VAO (do pipeline); no contrato eles valem para qualquer pipeline.
    // Guardados aqui e religados a cada troca de pipeline (antes, o pipeline novo ficava sem vertices: tela preta).
    GLuint m_vb[2] = {0, 0}; uint64_t m_vbDesloc[2] = {0, 0}; GLuint m_ib = 0;
    void religarBuffers();
    void ponteiros33(uint32_t baseInstancia); // V80qp
};

class DispositivoGl final : public Dispositivo {
public:
    ~DispositivoGl() override;
    bool iniciar(std::string &motivo);
    Api api() const override { return Api::OpenGL; }
    const char *placa() const override { return m_placa.c_str(); }
    const Capacidades &capacidades() const override { return m_cap; }
    BufferId criarBuffer(const BufferDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const BufferId id = m_proxBuf++; m_bufs[id].d = d; return id; }
    ImagemId criarImagem(const ImagemDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const ImagemId id = m_proxImg++; m_imgs[id].d = d; return id; }
    void destruir(BufferId b) override { std::lock_guard<std::mutex> lk(m_mx); auto it = m_bufs.find(b); if (it != m_bufs.end()) { m_lixoBuf.push_back(it->second.nome); m_bufs.erase(it); } }
    void destruirImagem(ImagemId i) override {
        std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(i); if (it == m_imgs.end()) return;
        m_lixoTex.push_back(it->second.nome); m_imgs.erase(it);
        for (auto k = m_fbos.begin(); k != m_fbos.end();) { if (k->first.first == i || k->first.second == i) { m_lixoFbo.push_back(k->second); k = m_fbos.erase(k); } else ++k; }
        for (auto &e : m_tabela) if (e.img == i) e.img = 0;
    }
    void *mapear(BufferId) override { return nullptr; } // (sem memoria unificada garantida: a arena usa envio por copia)
    TexturaIndice indiceTextura(ImagemId i, const Amostragem &a) override {
        const uint8_t s = uint8_t((a.filtro == Filtro::Linear ? 1 | (px21menu::anisotropia() << 3) /* V80xk4 */ : 0) | (a.u == Borda::Repete ? 2 : 0) | (a.v == Borda::Repete ? 4 : 0));
        std::lock_guard<std::mutex> lk(m_mx);
        auto it = m_indices.find({i, s}); if (it != m_indices.end()) return it->second;
        m_tabela.push_back({i, s}); const TexturaIndice idx = TexturaIndice(m_tabela.size() - 1); m_indices[{i, s}] = idx; return idx;
    }
    PipelineId criarPipeline(const PipelineGraficoDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].g = d; return id; }
    PipelineId criarPipeline(const PipelineComputeDesc &d) override { std::lock_guard<std::mutex> lk(m_mx); const PipelineId id = m_proxPipe++; m_pipes[id].c = d; m_pipes[id].compute = true; return id; }
    void comecarQuadro(const QuadroDesc &) override { garantir(); }
    Lista &lista() override { garantir(); return m_lista; }
    Lista &listaCompute() override { garantir(); return m_lista; }
    Lista &listaOrdenada() override { garantir(); return m_lista; }
    Transiente transiente(uint64_t bytes, uint32_t alinh) override;
    void esperarOcioso() override { garantir(); gl.Finish(); }
    void lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) override;
    void apresentar(ImagemId origem, const Retangulo &area, Escala escala) override;

    // usados pela lista (sempre na thread do contexto)
    Gl gl;
    GLuint texturaGl(ImagemId i);
    GLuint bufferGl(BufferId b);
    GLuint fbo(ImagemId cor, ImagemId prof);
    PipeGl *pipe(PipelineId p);
    void enviarSombra(); // memoria do quadro sem mapeamento persistente: sobe o que foi escrito
    GLuint m_amostr[32] = {}; // V80xk4
    GLuint m_seq = 0;            // 0..65535 (instancia base)
    PipeGl *m_atual = nullptr;   // pipeline ligado
    struct Entrada { ImagemId img; uint8_t s; };
    std::vector<Entrada> m_tabela; std::mutex m_mx;
private:
    void garantir(); // contexto corrente nesta thread + objetos pendentes + quadro aberto
    void comecarSlot();
    SDL_Window *m_jan = nullptr; SDL_GLContext m_ctx = nullptr; std::thread::id m_dono; bool m_quadroAberto = false;
    std::string m_placa; Capacidades m_cap;
    std::unordered_map<ImagemId, ImgGl> m_imgs; std::unordered_map<BufferId, BufGl> m_bufs; std::unordered_map<PipelineId, PipeGl> m_pipes;
    std::map<std::pair<ImagemId, uint8_t>, TexturaIndice> m_indices;
    std::map<std::pair<ImagemId, ImagemId>, GLuint> m_fbos;
    std::vector<GLuint> m_lixoTex, m_lixoBuf, m_lixoFbo;
    uint32_t m_proxBuf = 1, m_proxImg = 1, m_proxPipe = 1;
    // memoria do quadro: 3 fatias num buffer (persistente se der), cerca por fatia
    BufferId m_anelId = 0; GLuint m_anel = 0; uint8_t *m_anelPtr = nullptr; std::vector<uint8_t> m_sombra; bool m_persistente = false;
    uint64_t m_fatia = 32ull << 20, m_uso = 0, m_sujoIni = ~0ull, m_sujoFim = 0; uint32_t m_slot = 0; GLsync m_cercas[3] = {};
    GLint m_alinhUbo = 256;
    bool m_compat = false; // V80qp: OpenGL 3.3 (minimo)
    bool m_semClip = false; /* V81w */ bool m_es = false, m_temDepthClamp = true; // V80qs: OpenGL ES 3.2
    GLuint m_progApres = 0, m_vaoVazio = 0;
    ListaGl m_lista{*this};
    friend class ListaGl;
};

// =====================================================================================================================
bool DispositivoGl::iniciar(std::string &motivo) {
    m_jan = static_cast<SDL_Window *>(px21janela::janelaSdlV80qc());
    if (!m_jan) { motivo = "janela SDL (OpenGL) ausente"; return false; }
    { const char *e = PX21_CHAVE("PX21_GL_ES"); m_es = e && e[0] == '1'; } // V80qs: api = opengl_es
#if defined(__ANDROID__)
    m_es = true;
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, m_es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    const char *ce = PX21_CHAVE("PX21_GL_COMPAT"); m_compat = ce && ce[0] == '1'; // V80qp: api = opengl_compativel
    if (m_es) m_compat = true; // (o ES usa o mesmo caminho do 3.3)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, m_compat ? 3 : 4); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, m_es ? 2 : 3);
    m_ctx = SDL_GL_CreateContext(m_jan);
    if (!m_ctx && !m_compat) { m_compat = true; SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); m_ctx = SDL_GL_CreateContext(m_jan); } // sem 4.3: o minimo 3.3
    if (!m_ctx) { motivo = std::string("contexto OpenGL 3.3/4.3: ") + SDL_GetError(); return false; }
    std::string faltou;
    if (!gl.carregar(faltou)) { motivo = "funcao " + faltou + " ausente"; return false; }
    if (!m_compat && !(gl.VertexAttribFormat && gl.BindVertexBuffer && gl.MultiDrawElementsIndirect && gl.DrawElementsInstancedBaseVertexBaseInstance && gl.CopyImageSubData)) m_compat = true;
    if (!gl.ClipControl) gl.ClipControl = reinterpret_cast<PFNGLCLIPCONTROLPROC>(SDL_GL_GetProcAddress("glClipControlEXT")); // V80qs: ES (EXT_clip_control)
    if (!gl.ClipControl && !m_es && !m_compat) { motivo = "sem clip_control (profundidade 0..1)"; return false; }
    m_semClip = !gl.ClipControl; if (m_semClip) std::fprintf(stderr, "[PX21-RHI-V81w] sem clip_control: profundidade convertida no shader\n");
    m_temDepthClamp = !m_es || SDL_GL_ExtensionSupported("GL_EXT_depth_clamp");
    SDL_GL_SetSwapInterval(1);
    m_placa = reinterpret_cast<const char *>(gl.GetString(GL_RENDERER));
    m_cap.computeAssincrono = false; m_cap.indiretoMultiplo = !m_compat; m_cap.bc7 = !m_compat; // V80ws: BPTC e do GL 4.2
    if (m_compat) { m_cap.maxRegistros = 96; m_cap.maxLotes = 80; } // V80qp: fatias de blocos uniformes
    m_cap.tabelaTexturas = false; m_cap.geometria = false; m_cap.misturaDupla = !m_es || SDL_GL_ExtensionSupported("GL_EXT_blend_func_extended"); m_cap.recortePlaca = !m_es || SDL_GL_ExtensionSupported("GL_EXT_clip_cull_distance"); // V81w. V80zr: como sempre rodou (estas tres estavam dentro do comentario): modelos pelo recorte da placa, igual ao DirectX e ao Mac
    m_cap.escalas[m_cap.nEscalas++] = Escala::Desligada;
    gl.GetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &m_alinhUbo);
    if (gl.ClipControl) gl.ClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE); // V81w
    gl.FrontFace(GL_CCW);
    if (!m_es) gl.Enable(GL_PROGRAM_POINT_SIZE); // (no ES o tamanho do ponto do shader sempre vale)
    // V80xk4: 8 amostradores (filtro e bordas) x 4 niveis do filtro anisotropico (bits 3-4: desligado, 4x, 8x, 16x): trocar no menu e so escolher outro
    GLint maxAnis = 0; if (SDL_GL_ExtensionSupported("GL_ARB_texture_filter_anisotropic") || SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic")) gl.GetIntegerv(0x84FF, &maxAnis); // GL_MAX_TEXTURE_MAX_ANISOTROPY
    for (int i = 0; i < 32; ++i) {
        gl.GenSamplers(1, &m_amostr[i]);
        if ((i & 1) && i >= 8 && maxAnis > 1) gl.SamplerParameteri(m_amostr[i], 0x84FE, std::min(2 << (i >> 3), maxAnis)); // GL_TEXTURE_MAX_ANISOTROPY
        gl.SamplerParameteri(m_amostr[i], GL_TEXTURE_MIN_FILTER, (i & 1) ? GL_LINEAR_MIPMAP_LINEAR /* V80ws */ : GL_NEAREST);
        gl.SamplerParameteri(m_amostr[i], GL_TEXTURE_MAG_FILTER, (i & 1) ? GL_LINEAR : GL_NEAREST);
        gl.SamplerParameteri(m_amostr[i], GL_TEXTURE_WRAP_S, (i & 2) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        gl.SamplerParameteri(m_amostr[i], GL_TEXTURE_WRAP_T, (i & 4) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    }
    // memoria do quadro (3 fatias)
    gl.GenBuffers(1, &m_anel); gl.BindBuffer(GL_COPY_WRITE_BUFFER, m_anel);
    if (gl.BufferStorage) {
        gl.BufferStorage(GL_COPY_WRITE_BUFFER, GLsizeiptr(m_fatia * 3), nullptr, GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT);
        m_anelPtr = static_cast<uint8_t *>(gl.MapBufferRange(GL_COPY_WRITE_BUFFER, 0, GLsizeiptr(m_fatia * 3), GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT));
        m_persistente = m_anelPtr != nullptr;
    }
    if (!m_persistente) { gl.BufferData(GL_COPY_WRITE_BUFFER, GLsizeiptr(m_fatia * 3), nullptr, GL_STREAM_DRAW); m_sombra.resize(m_fatia * 3); m_anelPtr = m_sombra.data(); }
    gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    { BufGl b; b.d.bytes = m_fatia * 3; b.nome = m_anel; m_anelId = m_proxBuf++; m_bufs[m_anelId] = b; }
    // sequencia 0..65535 (instancia base por atributo)
    std::vector<int32_t> seq(65536); for (int32_t i = 0; i < 65536; ++i) seq[size_t(i)] = i;
    gl.GenBuffers(1, &m_seq); gl.BindBuffer(GL_COPY_WRITE_BUFFER, m_seq); gl.BufferData(GL_COPY_WRITE_BUFFER, GLsizeiptr(seq.size() * 4), seq.data(), GL_STATIC_DRAW);
    gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    gl.GenVertexArrays(1, &m_vaoVazio);
    SDL_GL_MakeCurrent(m_jan, nullptr); // a thread de gravacao pega o contexto no primeiro uso
    std::fprintf(stderr, "[PX21-RHI-V80qc] OpenGL %s: %s | memoria do quadro %s | GL_VERSION %s\n", m_es ? "ES 3.2" : m_compat ? "3.3 (compativel)" : "4.3", m_placa.c_str(),
                 m_persistente ? "mapeada persistente" : "copia de sombra", "4.3+");
    return true;
}
DispositivoGl::~DispositivoGl() {
    if (!m_ctx) return;
    SDL_GL_MakeCurrent(m_jan, m_ctx);
    if (!m_seq) { SDL_GL_MakeCurrent(m_jan, nullptr); SDL_GL_DeleteContext(m_ctx); return; } // PX21 V80ui: parou no meio do iniciar (funcoes podem faltar)
    for (auto &kv : m_imgs) if (kv.second.nome) gl.DeleteTextures(1, &kv.second.nome);
    for (auto &kv : m_bufs) if (kv.second.nome && kv.second.nome != m_anel) gl.DeleteBuffers(1, &kv.second.nome);
    for (auto &kv : m_pipes) { if (kv.second.prog) gl.DeleteProgram(kv.second.prog); if (kv.second.vao) gl.DeleteVertexArrays(1, &kv.second.vao); }
    for (auto &kv : m_fbos) gl.DeleteFramebuffers(1, &kv.second);
    gl.DeleteBuffers(1, &m_anel); gl.DeleteBuffers(1, &m_seq); gl.DeleteVertexArrays(1, &m_vaoVazio);
    gl.DeleteSamplers(32, m_amostr);
    if (m_progApres) gl.DeleteProgram(m_progApres);
    SDL_GL_DeleteContext(m_ctx);
}
void DispositivoGl::garantir() {
    const auto eu = std::this_thread::get_id();
    if (m_dono != eu) { SDL_GL_MakeCurrent(m_jan, m_ctx); m_dono = eu; }
    if (!m_quadroAberto) comecarSlot();
    std::vector<GLuint> t, b, f;
    { std::lock_guard<std::mutex> lk(m_mx); t.swap(m_lixoTex); b.swap(m_lixoBuf); f.swap(m_lixoFbo); }
    for (GLuint x : t) if (x) gl.DeleteTextures(1, &x);
    for (GLuint x : b) if (x) gl.DeleteBuffers(1, &x);
    for (GLuint x : f) if (x) gl.DeleteFramebuffers(1, &x);
}
void DispositivoGl::comecarSlot() {
    if (m_cercas[m_slot]) { gl.ClientWaitSync(m_cercas[m_slot], GL_SYNC_FLUSH_COMMANDS_BIT, ~GLuint64(0)); gl.DeleteSync(m_cercas[m_slot]); m_cercas[m_slot] = nullptr; }
    m_uso = 0; m_sujoIni = ~0ull; m_sujoFim = 0; m_quadroAberto = true;
}
Dispositivo::Transiente DispositivoGl::transiente(uint64_t bytes, uint32_t alinh) {
    garantir();
    const uint64_t a = std::max<uint64_t>(alinh, std::max<uint64_t>(uint64_t(m_alinhUbo), 16));
    uint64_t o = (m_uso + a - 1) / a * a;
    if (o + bytes > m_fatia) { // fatia cheia no meio do quadro: espera a placa e recomeca (raro; a fatia e de 32 MB)
        enviarSombra(); gl.Finish(); o = 0;
    }
    m_uso = o + bytes;
    const uint64_t base = uint64_t(m_slot) * m_fatia + o;
    if (!m_persistente) { m_sujoIni = std::min(m_sujoIni, base); m_sujoFim = std::max(m_sujoFim, base + bytes); }
    return {m_anelId, base, m_anelPtr + base};
}
void DispositivoGl::enviarSombra() {
    if (m_persistente || m_sujoIni >= m_sujoFim) return;
    gl.BindBuffer(GL_COPY_WRITE_BUFFER, m_anel);
    gl.BufferSubData(GL_COPY_WRITE_BUFFER, GLintptr(m_sujoIni), GLsizeiptr(m_sujoFim - m_sujoIni), m_sombra.data() + m_sujoIni);
    gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    m_sujoIni = ~0ull; m_sujoFim = 0;
}
GLuint DispositivoGl::texturaGl(ImagemId i) {
    std::lock_guard<std::mutex> lk(m_mx);
    auto it = m_imgs.find(i); if (it == m_imgs.end()) return 0;
    ImgGl &im = it->second;
    if (!im.nome) {
        gl.GenTextures(1, &im.nome); gl.BindTexture(GL_TEXTURE_2D, im.nome);
        gl.TexStorage2D(GL_TEXTURE_2D, GLsizei(std::max(1u, im.d.niveis)), glFormatoInterno(im.d.formato), GLsizei(std::max(1u, im.d.largura)), GLsizei(std::max(1u, im.d.altura)));
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindTexture(GL_TEXTURE_2D, 0);
    }
    return im.nome;
}
GLuint DispositivoGl::bufferGl(BufferId b) {
    std::lock_guard<std::mutex> lk(m_mx);
    auto it = m_bufs.find(b); if (it == m_bufs.end()) return 0;
    BufGl &bg = it->second;
    if (!bg.nome) { gl.GenBuffers(1, &bg.nome); gl.BindBuffer(GL_COPY_WRITE_BUFFER, bg.nome); gl.BufferData(GL_COPY_WRITE_BUFFER, GLsizeiptr(std::max<uint64_t>(bg.d.bytes, 16)), nullptr, GL_DYNAMIC_DRAW); gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0); }
    return bg.nome;
}
GLuint DispositivoGl::fbo(ImagemId cor, ImagemId prof) {
    { std::lock_guard<std::mutex> lk(m_mx); auto it = m_fbos.find({cor, prof}); if (it != m_fbos.end()) return it->second; }
    GLuint f = 0; gl.GenFramebuffers(1, &f); gl.BindFramebuffer(GL_FRAMEBUFFER, f);
    if (cor) gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texturaGl(cor), 0);
    if (prof) gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texturaGl(prof), 0);
    const GLenum db = cor ? GL_COLOR_ATTACHMENT0 : GL_NONE; gl.DrawBuffers(1, &db); gl.ReadBuffer(db);
    std::lock_guard<std::mutex> lk(m_mx); m_fbos[{cor, prof}] = f; return f;
}
GLuint compilarGl(Gl &gl, GLenum tipo, const std::string &fonte, std::string &erro) {
    const GLuint s = gl.CreateShader(tipo); const char *p = fonte.c_str(); gl.ShaderSource(s, 1, &p, nullptr); gl.CompileShader(s);
    GLint ok = 0; gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048] = {}; gl.GetShaderInfoLog(s, sizeof log, nullptr, log); erro = log; gl.DeleteShader(s); return 0; }
    return s;
}
GLuint ligarGl(Gl &gl, const std::vector<std::pair<GLenum, std::string>> &st, std::string &erro) {
    std::vector<GLuint> ss;
    for (auto &e : st) { const GLuint s = compilarGl(gl, e.first, e.second, erro); if (!s) { for (GLuint x : ss) gl.DeleteShader(x); return 0; } ss.push_back(s); }
    const GLuint p = gl.CreateProgram(); for (GLuint s : ss) gl.AttachShader(p, s);
    gl.LinkProgram(p); for (GLuint s : ss) gl.DeleteShader(s);
    GLint ok = 0; gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048] = {}; gl.GetProgramInfoLog(p, sizeof log, nullptr, log); erro = log; gl.DeleteProgram(p); return 0; }
    return p;
}
std::string comEspecializacao(const std::string &corpo, const std::vector<Especializacao> &e) {
    // constant_id do Vulkan -> constantes comuns no GL (o valor vira o inicializador)
    std::string s = corpo;
    for (const Especializacao &x : e) {
        const std::string marca = "layout(constant_id = " + std::to_string(x.id) + ")";
        const size_t a = s.find(marca); if (a == std::string::npos) continue;
        const size_t ig = s.find('=', a + marca.size()), fim = s.find(';', ig);
        float f; std::memcpy(&f, &x.valor, 4);
        const bool ehFloat = s.compare(a + marca.size(), 12, " const float") == 0;
        s = s.substr(0, a) + s.substr(a + marca.size(), ig + 1 - a - marca.size()) + " " + (ehFloat ? std::to_string(f) : std::to_string(x.valor)) + s.substr(fim);
    }
    return s;
}
PipeGl *DispositivoGl::pipe(PipelineId id) {
    PipeGl *p;
    { std::lock_guard<std::mutex> lk(m_mx); auto it = m_pipes.find(id); if (it == m_pipes.end()) return nullptr; p = &it->second; }
    if (p->pronto || p->falhou) return p->falhou ? nullptr : p;
    std::string erro;
    std::vector<std::pair<GLenum, std::string>> st;
    auto fonte = [&](const ShaderDesc &s, const std::vector<Especializacao> &e) {
        if (s.fonte.rfind("#version", 0) == 0) return s.fonte;
        // PX21 V81w: sem clip_control o OpenGL espera a profundidade de -w a w: o fim do shader de vertice converte (o valor gravado e o mesmo 0..1)
        auto conv = [&](std::string t) {
            if (!m_semClip || s.estagio != Estagio::Vertice) return t;
            const size_t k = t.find("void main()"); if (k == std::string::npos) return t;
            t.replace(k, 11, "void px21Principal()");
            return t + "\nvoid main() { px21Principal(); gl_Position.z = 2.0 * gl_Position.z - gl_Position.w; }\n";
        };
        if (m_es) return conv(cabecalhoGles(s.estagio) + semConstLocal(comEspecializacao(s.fonte, e)));
        return m_compat ? conv(cabecalhoGl33(s.estagio) + semConstLocal(comEspecializacao(s.fonte, e))) : cabecalhoGl(s.estagio) + comEspecializacao(s.fonte, e);
    };
    if (p->compute) st.push_back({GL_COMPUTE_SHADER, fonte(p->c.shader, p->c.especializacao)});
    else for (const ShaderDesc &s : p->g.shaders)
        st.push_back({s.estagio == Estagio::Vertice ? GL_VERTEX_SHADER : s.estagio == Estagio::Geometria ? GL_GEOMETRY_SHADER : GL_FRAGMENT_SHADER, fonte(s, p->g.especializacao)});
    p->prog = ligarGl(gl, st, erro);
    if (!p->prog) { std::fprintf(stderr, "[PX21-RHI-V80qc] programa '%s' falhou: %s\n", p->compute ? p->c.nome : p->g.nome, erro.substr(0, 600).c_str()); p->falhou = true; return nullptr; }
    if (m_compat) { // V80qp: ligacoes que o 3.3 nao aceita no shader
        gl.UseProgram(p->prog);
        for (int k = 0; k < 4; ++k) { const std::string n = "px21Slot[" + std::to_string(k) + "]"; /* V80qv */ const GLint l = gl.GetUniformLocation(p->prog, n.c_str()); if (l >= 0) gl.Uniform1i(l, k); }
        const std::pair<const char *, GLuint> blocos[] = {{"PcPx21", 7}, {"DesenhosGs", 1}, {"Familia5Lotes", 2}, {"Familia5Conv", 0}, {"Brilho", 0}};
        for (const auto &b : blocos) { const GLuint i = gl.GetUniformBlockIndex(p->prog, b.first); if (i != GL_INVALID_INDEX) gl.UniformBlockBinding(p->prog, i, b.second); }
        gl.UseProgram(0);
    }
    if (!p->compute && m_compat) { // V80qp: no 3.3 o formato vai junto do ponteiro (religarBuffers)
        gl.GenVertexArrays(1, &p->vao); gl.BindVertexArray(p->vao);
        for (const Atributo &a : p->g.atributos) gl.EnableVertexAttribArray(a.local);
        gl.EnableVertexAttribArray(15);
        gl.BindVertexArray(0);
    } else if (!p->compute) {
        gl.GenVertexArrays(1, &p->vao); gl.BindVertexArray(p->vao);
        for (const Atributo &a : p->g.atributos) {
            gl.EnableVertexAttribArray(a.local);
            switch (a.formato) {
            case FormatoAtributo::F1: gl.VertexAttribFormat(a.local, 1, GL_FLOAT, GL_FALSE, a.deslocamento); break;
            case FormatoAtributo::F2: gl.VertexAttribFormat(a.local, 2, GL_FLOAT, GL_FALSE, a.deslocamento); break;
            case FormatoAtributo::F3: gl.VertexAttribFormat(a.local, 3, GL_FLOAT, GL_FALSE, a.deslocamento); break;
            case FormatoAtributo::F4: gl.VertexAttribFormat(a.local, 4, GL_FLOAT, GL_FALSE, a.deslocamento); break;
            case FormatoAtributo::U8x4: gl.VertexAttribIFormat(a.local, 4, GL_UNSIGNED_BYTE, a.deslocamento); break;
            case FormatoAtributo::U8x4Norm: gl.VertexAttribFormat(a.local, 4, GL_UNSIGNED_BYTE, GL_TRUE, a.deslocamento); break;
            case FormatoAtributo::I16x4Norm: gl.VertexAttribFormat(a.local, 4, GL_SHORT, GL_TRUE, a.deslocamento); break;
            case FormatoAtributo::U32x4: gl.VertexAttribIFormat(a.local, 4, GL_UNSIGNED_INT, a.deslocamento); break;
            case FormatoAtributo::I32x4: gl.VertexAttribIFormat(a.local, 4, GL_INT, a.deslocamento); break;
            case FormatoAtributo::U16x2: gl.VertexAttribIFormat(a.local, 2, GL_UNSIGNED_SHORT, a.deslocamento); break;
            }
            gl.VertexAttribBinding(a.local, a.fluxo);
        }
        for (size_t k = 0; k < p->g.fluxos.size(); ++k) gl.VertexBindingDivisor(GLuint(k), p->g.fluxos[k].porInstancia ? 1 : 0);
        gl.EnableVertexAttribArray(15); gl.VertexAttribIFormat(15, 1, GL_INT, 0); gl.VertexAttribBinding(15, 3); gl.VertexBindingDivisor(3, 1); // instancia base
        gl.BindVertexBuffer(3, m_seq, 0, 4);
        gl.BindVertexArray(0);
    }
    p->pronto = true;
    return p;
}

// =====================================================================================================================
// lista (execucao imediata)
void ListaGl::abrirPasse(const PasseDesc &p) {
    Gl &gl = m_d.gl;
    const ImagemId cor = p.nCor ? p.cor[0].imagem : 0, prof = p.profundidade.imagem;
    gl.BindFramebuffer(GL_FRAMEBUFFER, m_d.fbo(cor, prof));
    gl.Viewport(0, 0, GLsizei(p.largura), GLsizei(p.altura));
    gl.Disable(GL_SCISSOR_TEST);
    if (cor && p.cor[0].carregar == Carregar::Limpar) { gl.ColorMask(1, 1, 1, 1); gl.ClearBufferfv(GL_COLOR, 0, p.cor[0].limpar); }
    if (prof && p.profundidade.carregar == Carregar::Limpar) { gl.DepthMask(1); gl.ClearBufferfv(GL_DEPTH, 0, p.profundidade.limpar); }
    gl.Enable(GL_SCISSOR_TEST); gl.Scissor(0, 0, GLsizei(p.largura), GLsizei(p.altura));
}
void ListaGl::pipeline(PipelineId id) {
    Gl &gl = m_d.gl;
    PipeGl *p = m_d.pipe(id); m_d.m_atual = p; if (!p) return;
    gl.UseProgram(p->prog);
    if (p->compute) return;
    const PipelineGraficoDesc &g = p->g;
    gl.BindVertexArray(p->vao);
    religarBuffers();
    if (g.mistura.liga) { gl.Enable(GL_BLEND); gl.BlendEquationSeparate(glOp(g.mistura.op), glOp(g.mistura.opA));
                          gl.BlendFuncSeparate(glFator(g.mistura.src), glFator(g.mistura.dst), glFator(g.mistura.srcA), glFator(g.mistura.dstA)); }
    else gl.Disable(GL_BLEND);
    if (g.testeProf || g.escreveProf) { gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(g.testeProf ? glCmp(g.comparaProf) : GL_ALWAYS); gl.DepthMask(g.escreveProf ? 1 : 0); }
    else { gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); }
    if (g.descartaCostas) { gl.Enable(GL_CULL_FACE); gl.CullFace(GL_BACK); } else gl.Disable(GL_CULL_FACE);
    if (m_d.m_temDepthClamp) { if (g.limitaProfundidade) gl.Enable(GL_DEPTH_CLAMP); else gl.Disable(GL_DEPTH_CLAMP); }
    if (m_d.capacidades().recortePlaca) for (int k = 0; k < 5; ++k) { if (g.limitaProfundidade) gl.Enable(GL_CLIP_DISTANCE0 + k); else gl.Disable(GL_CLIP_DISTANCE0 + k); } // (F5: o shader escreve)
    gl.ColorMask(g.mascaraCor & 1, (g.mascaraCor >> 1) & 1, (g.mascaraCor >> 2) & 1, (g.mascaraCor >> 3) & 1);
}
void ListaGl::ligar(const Ligacao &l) {
    Gl &gl = m_d.gl;
    m_d.enviarSombra();
    for (int k = 0; k < 2; ++k) if (l.vertices[k]) { m_vb[k] = m_d.bufferGl(l.vertices[k]); m_vbDesloc[k] = l.deslocVertices[k]; }
    if (l.indices) m_ib = m_d.bufferGl(l.indices);
    if (l.vertices[0] || l.vertices[1] || l.indices) religarBuffers();
    m_idx32 = l.indices32; m_deslocIdx = l.deslocIndices;
    if (l.constantes) gl.BindBufferRange(GL_UNIFORM_BUFFER, 0, m_d.bufferGl(l.constantes), GLintptr(l.deslocConstantes), GLsizeiptr(l.bytesConstantes ? l.bytesConstantes : 16));
    for (int k = 0; k < 2; ++k) if (l.armazenamento[k] && m_d.m_compat) // V80qp: bloco uniforme (fatia; a faixa cobre o bloco inteiro)
        gl.BindBufferRange(GL_UNIFORM_BUFFER, GLuint(1 + k), m_d.bufferGl(l.armazenamento[k]), GLintptr(l.deslocArmazenamento[k]), 16384);
    for (int k = 0; k < 2; ++k) if (l.armazenamento[k] && !m_d.m_compat)
        gl.BindBufferRange(GL_SHADER_STORAGE_BUFFER, GLuint(1 + k), m_d.bufferGl(l.armazenamento[k]), GLintptr(l.deslocArmazenamento[k]), GLsizeiptr(l.bytesArmazenamento[k] ? l.bytesArmazenamento[k] : 16));
    if (l.ligaTexturas) for (int k = 0; k < 4; ++k) {
        DispositivoGl::Entrada e{0, 0};
        { std::lock_guard<std::mutex> lk(m_d.m_mx); if (l.texturas[k] < m_d.m_tabela.size()) e = m_d.m_tabela[l.texturas[k]]; }
        gl.ActiveTexture(GL_TEXTURE0 + GLenum(k)); gl.BindTexture(GL_TEXTURE_2D, e.img ? m_d.texturaGl(e.img) : 0); gl.BindSampler(GLuint(k), m_d.m_amostr[e.s & 31]);
    }
    if (l.ligaTexturas || l.nEmpurradas) { // "constantes empurradas": 16 bytes de indices + as do desenho, numa fatia da memoria do quadro
        if (l.ligaTexturas) std::memcpy(m_empurradas, l.texturas, 16);
        if (l.nEmpurradas) std::memcpy(m_empurradas + 16, l.empurradas, l.nEmpurradas);
        auto t = m_d.transiente(128, 256); std::memcpy(t.ptr, m_empurradas, 128); m_d.enviarSombra();
        gl.BindBufferRange(GL_UNIFORM_BUFFER, 7, m_d.bufferGl(t.buffer), GLintptr(t.desloc), 128);
    }
}
void ListaGl::ponteiros33(uint32_t baseInstancia) { // V80qp: formato + buffer + deslocamento por atributo (o 3.3 nao separa)
    PipeGl *p = m_d.m_atual; if (!p || p->compute) return;
    Gl &gl = m_d.gl;
    for (const Atributo &a : p->g.atributos) {
        if (a.fluxo >= 2 || !m_vb[a.fluxo] || a.fluxo >= p->g.fluxos.size()) continue;
        gl.BindBuffer(GL_ARRAY_BUFFER, m_vb[a.fluxo]);
        const GLsizei st = GLsizei(p->g.fluxos[a.fluxo].passo); const void *o = reinterpret_cast<const void *>(uintptr_t(m_vbDesloc[a.fluxo] + a.deslocamento));
        switch (a.formato) {
        case FormatoAtributo::F1: gl.VertexAttribPointer(a.local, 1, GL_FLOAT, GL_FALSE, st, o); break;
        case FormatoAtributo::F2: gl.VertexAttribPointer(a.local, 2, GL_FLOAT, GL_FALSE, st, o); break;
        case FormatoAtributo::F3: gl.VertexAttribPointer(a.local, 3, GL_FLOAT, GL_FALSE, st, o); break;
        case FormatoAtributo::F4: gl.VertexAttribPointer(a.local, 4, GL_FLOAT, GL_FALSE, st, o); break;
        case FormatoAtributo::U8x4: gl.VertexAttribIPointer(a.local, 4, GL_UNSIGNED_BYTE, st, o); break;
        case FormatoAtributo::U8x4Norm: gl.VertexAttribPointer(a.local, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, o); break;
        case FormatoAtributo::I16x4Norm: gl.VertexAttribPointer(a.local, 4, GL_SHORT, GL_TRUE, st, o); break;
        case FormatoAtributo::U32x4: gl.VertexAttribIPointer(a.local, 4, GL_UNSIGNED_INT, st, o); break;
        case FormatoAtributo::I32x4: gl.VertexAttribIPointer(a.local, 4, GL_INT, st, o); break;
        case FormatoAtributo::U16x2: gl.VertexAttribIPointer(a.local, 2, GL_UNSIGNED_SHORT, st, o); break;
        }
        gl.VertexAttribDivisor(a.local, p->g.fluxos[a.fluxo].porInstancia ? 1 : 0);
    }
    gl.BindBuffer(GL_ARRAY_BUFFER, m_d.m_seq); // instancia base: o atributo por instancia comeca no indice do lote
    gl.VertexAttribIPointer(15, 1, GL_INT, 4, reinterpret_cast<const void *>(uintptr_t(baseInstancia) * 4u)); gl.VertexAttribDivisor(15, 1);
    gl.BindBuffer(GL_ARRAY_BUFFER, 0);
    if (m_ib) gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ib);
}
void ListaGl::religarBuffers() {
    PipeGl *p = m_d.m_atual; if (!p || p->compute) return;
    if (m_d.m_compat) { ponteiros33(0); return; }
    Gl &gl = m_d.gl;
    for (size_t k = 0; k < 2 && k < p->g.fluxos.size(); ++k) if (m_vb[k]) gl.BindVertexBuffer(GLuint(k), m_vb[k], GLintptr(m_vbDesloc[k]), GLsizei(p->g.fluxos[k].passo));
    if (m_ib) gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ib);
}
void ListaGl::recorte(const Retangulo &r) { m_d.gl.Scissor(r.x, r.y, GLsizei(r.w), GLsizei(r.h)); }
void ListaGl::desenhar(uint32_t v, uint32_t i, uint32_t p, uint32_t pi) {
    if (!m_d.m_atual) return;
    if (m_d.m_compat) { ponteiros33(pi); m_d.gl.DrawArraysInstanced(glPrim(m_d.m_atual->g.prim), GLint(p), GLsizei(v), GLsizei(i)); return; } // V80qp
    m_d.gl.DrawArraysInstancedBaseInstance(glPrim(m_d.m_atual->g.prim), GLint(p), GLsizei(v), GLsizei(i), pi);
}
void ListaGl::desenharIndexado(uint32_t n, uint32_t i, uint32_t p, int32_t bv, uint32_t pi) {
    if (!m_d.m_atual) return;
    const uint64_t t = m_idx32 ? 4 : 2;
    if (m_d.m_compat) { ponteiros33(pi); m_d.gl.DrawElementsInstancedBaseVertex(glPrim(m_d.m_atual->g.prim), GLsizei(n), m_idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                                                                                 reinterpret_cast<const void *>(uintptr_t(m_deslocIdx + uint64_t(p) * t)), GLsizei(i), bv); return; } // V80qp
    m_d.gl.DrawElementsInstancedBaseVertexBaseInstance(glPrim(m_d.m_atual->g.prim), GLsizei(n), m_idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                                                       reinterpret_cast<const void *>(uintptr_t(m_deslocIdx + uint64_t(p) * t)), GLsizei(i), bv, pi);
}
void ListaGl::desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) {
    if (!m_d.m_atual) return;
    Gl &gl = m_d.gl;
    m_d.enviarSombra();
    gl.BindBuffer(GL_DRAW_INDIRECT_BUFFER, m_d.bufferGl(args));
    if (indexado) gl.MultiDrawElementsIndirect(glPrim(m_d.m_atual->g.prim), m_idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, reinterpret_cast<const void *>(uintptr_t(desloc)), GLsizei(quantos), 0);
    else gl.MultiDrawArraysIndirect(glPrim(m_d.m_atual->g.prim), reinterpret_cast<const void *>(uintptr_t(desloc)), GLsizei(quantos), 0);
    gl.BindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
}
void ListaGl::despachar(uint32_t x, uint32_t y, uint32_t z) {
    if (m_d.m_compat) return; // (sem compute no 3.3: o skinning fica no vertex shader)
    m_d.gl.DispatchCompute(x, y, z);
    m_d.gl.MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT | GL_ELEMENT_ARRAY_BARRIER_BIT | GL_COMMAND_BARRIER_BIT |
                         GL_BUFFER_UPDATE_BARRIER_BIT | GL_UNIFORM_BARRIER_BIT);
}
void ListaGl::copiarImagem(ImagemId de, ImagemId para, const Retangulo &r, int32_t dx, int32_t dy) {
    if (m_d.m_compat) { // V80qp: copia entre framebuffers (cor ou profundidade)
        Gl &gl = m_d.gl; bool prof = false;
        { std::lock_guard<std::mutex> lk(m_d.m_mx); auto it = m_d.m_imgs.find(de); prof = it != m_d.m_imgs.end() && it->second.d.formato == Formato::D32F; }
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, prof ? m_d.fbo(0, de) : m_d.fbo(de, 0)); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, prof ? m_d.fbo(0, para) : m_d.fbo(para, 0));
        gl.Disable(GL_SCISSOR_TEST);
        gl.BlitFramebuffer(r.x, r.y, r.x + GLint(r.w), r.y + GLint(r.h), dx, dy, dx + GLint(r.w), dy + GLint(r.h), prof ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT, GL_NEAREST);
        gl.Enable(GL_SCISSOR_TEST); gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }
    m_d.gl.CopyImageSubData(m_d.texturaGl(de), GL_TEXTURE_2D, 0, r.x, r.y, 0, m_d.texturaGl(para), GL_TEXTURE_2D, 0, dx, dy, 0, GLsizei(r.w), GLsizei(r.h), 1);
}
void ListaGl::copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) {
    Gl &gl = m_d.gl; m_d.enviarSombra();
    gl.BindBuffer(GL_COPY_READ_BUFFER, m_d.bufferGl(de)); gl.BindBuffer(GL_COPY_WRITE_BUFFER, m_d.bufferGl(para));
    gl.CopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, GLintptr(dd), GLintptr(dp), GLsizeiptr(bytes));
    gl.BindBuffer(GL_COPY_READ_BUFFER, 0); gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
}
void ListaGl::enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) { // V80ws
    Gl &gl = m_d.gl; const GLuint t = m_d.texturaGl(para); if (!t) return;
    ImagemDesc de; { std::lock_guard<std::mutex> lk(m_d.m_mx); auto it = m_d.m_imgs.find(para); if (it == m_d.m_imgs.end() || it->second.d.formato != Formato::BC7) return; de = it->second.d; }
    uint32_t w = std::max(1u, de.largura), h = std::max(1u, de.altura); const uint8_t *p = static_cast<const uint8_t *>(dados); uint64_t pos = 0;
    gl.BindTexture(GL_TEXTURE_2D, t);
    for (uint32_t n = 0; n < de.niveis; ++n) {
        const uint64_t tam = uint64_t((w + 3u) / 4u) * ((h + 3u) / 4u) * 16u; if (pos + tam > bytes) break;
        gl.CompressedTexSubImage2D(GL_TEXTURE_2D, GLint(n), 0, 0, GLsizei(w), GLsizei(h), 0x8E8C, GLsizei(tam), p + pos); pos += tam; w = std::max(1u, w / 2u); h = std::max(1u, h / 2u);
    }
    gl.BindTexture(GL_TEXTURE_2D, 0);
}
void ListaGl::enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) { // V80zi
    Gl &gl = m_d.gl; const GLuint t = m_d.texturaGl(para); if (!t) return;
    ImagemDesc de; { std::lock_guard<std::mutex> lk(m_d.m_mx); auto it = m_d.m_imgs.find(para); if (it == m_d.m_imgs.end() || it->second.d.formato != Formato::BC7 || nivel >= it->second.d.niveis) return; de = it->second.d; }
    const uint32_t w = std::max(1u, de.largura >> nivel), h = std::max(1u, de.altura >> nivel), y = linha * 4u; if (y >= h) return;
    const uint32_t alt = std::min(linhas * 4u, h - y), nl = (alt + 3u) / 4u, passo = (w + 3u) / 4u * 16u;
    gl.BindTexture(GL_TEXTURE_2D, t); gl.CompressedTexSubImage2D(GL_TEXTURE_2D, GLint(nivel), 0, GLint(y), GLsizei(w), GLsizei(alt), 0x8E8C, GLsizei(passo * nl), dados); gl.BindTexture(GL_TEXTURE_2D, 0);
}
void ListaGl::enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t) {
    Gl &gl = m_d.gl;
    gl.BindTexture(GL_TEXTURE_2D, m_d.texturaGl(para)); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, GLsizei(r.w), GLsizei(r.h), GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    gl.BindTexture(GL_TEXTURE_2D, 0);
}

void DispositivoGl::lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) {
    garantir();
    out.assign(size_t(r.w) * r.h, 0u);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo(i, 0)); gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl.ReadPixels(r.x, r.y, GLsizei(r.w), GLsizei(r.h), GL_RGBA, GL_UNSIGNED_BYTE, out.data());
}
void DispositivoGl::apresentar(ImagemId origem, const Retangulo &area, Escala escala) {
    garantir();
    enviarSombra();
    if (!m_progApres) {
        std::string e;
        const std::string ver = m_es ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n";
        m_progApres = ligarGl(gl, {{GL_VERTEX_SHADER, ver + "out vec2 vUv;\nvoid main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); vUv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n"},
                                   {GL_FRAGMENT_SHADER, ver + "in vec2 vUv;\nout vec4 o;\nuniform sampler2D uSrc; // (unidade 0: padrao)\nuniform vec4 uArea;\nuniform vec2 uTam;\n"
                                                        // a imagem do jogo tem a linha 0 em cima; a janela do GL tem y para cima
                                                        "void main() { vec2 uv = vec2(vUv.x, 1.0 - vUv.y); o = vec4(texture(uSrc, (uArea.xy + uv * uArea.zw) / uTam).rgb, 1.0); }\n"}}, e);
        if (!m_progApres) std::fprintf(stderr, "[PX21-RHI-V80qc] apresentacao: %s\n", e.c_str());
    }
    int W = 0, H = 0; SDL_GL_GetDrawableSize(m_jan, &W, &H);
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.Disable(GL_DEPTH_TEST); gl.Disable(GL_CULL_FACE); gl.ColorMask(1, 1, 1, 1);
    gl.Viewport(0, 0, W, H);
    const float preto[4] = {0, 0, 0, 1}; gl.ClearBufferfv(GL_COLOR, 0, preto);
    GLuint tex = 0; uint32_t tw = 1, th = 1;
    { std::lock_guard<std::mutex> lk(m_mx); auto it = m_imgs.find(origem); if (it != m_imgs.end()) { tw = it->second.d.largura; th = it->second.d.altura; } }
    tex = texturaGl(origem);
    if (m_progApres && tex) {
        const float sw = float(std::max(1u, area.w)), sh = float(std::max(1u, area.h));
        uint32_t owXj = 0, ohXj = 0; px21menu::tamanhoImagem(float(W), float(H), sw, sh, owXj, ohXj); float dw = float(owXj), dh = float(ohXj); // V80xj: conta unica, em pixels inteiros
        (void)escala; // V80yu: a imagem pronta (FSR 1) ja tem o tamanho do encaixe: igual = 1:1; tela 1 linha maior/menor = encaixa (antes andava 1 px)
        gl.Viewport(GLint((float(W) - dw) * 0.5f), GLint((float(H) - dh) * 0.5f), GLsizei(dw), GLsizei(dh));
        gl.UseProgram(m_progApres);
        static PFNGLGETUNIFORMLOCATIONPROC loc = reinterpret_cast<PFNGLGETUNIFORMLOCATIONPROC>(SDL_GL_GetProcAddress("glGetUniformLocation"));
        static PFNGLUNIFORM4FPROC u4 = reinterpret_cast<PFNGLUNIFORM4FPROC>(SDL_GL_GetProcAddress("glUniform4f"));
        static PFNGLUNIFORM2FPROC u2 = reinterpret_cast<PFNGLUNIFORM2FPROC>(SDL_GL_GetProcAddress("glUniform2f"));
        u4(loc(m_progApres, "uArea"), float(area.x), float(area.y), sw, sh); u2(loc(m_progApres, "uTam"), float(tw), float(th));
        gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, tex); gl.BindSampler(0, m_amostr[1]);
        gl.BindVertexArray(m_vaoVazio); gl.DrawArraysInstanced(GL_TRIANGLES, 0, 3, 1); // (3.3 e 4.3)
        gl.Viewport(0, 0, W, H);
    }
    { // V80rk: VSync do menu do jogo vale na hora (intervalo de troca 1 = espera o monitor, 0 = nao espera)
        static int atual = -1; const int quer = px21menu::vsync() ? 1 : 0;
        if (quer != atual) { SDL_GL_SetSwapInterval(quer); atual = quer; }
    }
    SDL_GL_SwapWindow(m_jan);
    m_cercas[m_slot] = gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    m_slot = (m_slot + 1) % 3; m_quadroAberto = false;
}

} // namespace

// PX21 V80ui: abre um contexto numa janela escondida e pergunta as funcoes que o jogo exige
bool testarOpenGL(bool compativel, bool es, std::string &motivo) {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) { motivo = "sem video"; return false; }
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, (compativel || es) ? 3 : 4); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 2 : 3);
    bool ok = false;
    if (SDL_Window *j = SDL_CreateWindow("", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN)) {
        if (SDL_GLContext c = SDL_GL_CreateContext(j)) {
            ok = compativel || es || SDL_GL_GetProcAddress("glClipControl") || SDL_GL_GetProcAddress("glClipControlEXT"); // V81w: nos dois modos simples ha outro caminho
            if (!ok) motivo = "sem clip_control";
            if (!compativel && !es) for (const char *f : {"glVertexAttribFormat", "glBindVertexBuffer", "glMultiDrawElementsIndirect", "glDrawElementsInstancedBaseVertexBaseInstance", "glCopyImageSubData"})
                if (!SDL_GL_GetProcAddress(f)) { ok = false; motivo = std::string("sem ") + f; }
            SDL_GL_MakeCurrent(j, nullptr); SDL_GL_DeleteContext(c);
        } else motivo = SDL_GetError();
        SDL_DestroyWindow(j);
    } else motivo = SDL_GetError();
    SDL_GL_ResetAttributes(); SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return ok;
}
std::unique_ptr<Dispositivo> criarOpenGL(std::string &motivo) {
    auto d = std::make_unique<DispositivoGl>();
    if (!d->iniciar(motivo)) return nullptr;
    return d;
}

} // namespace px21rhi
#else
#include "runtime/gfx/px21_rhi.h"
namespace px21rhi { std::unique_ptr<Dispositivo> criarOpenGL(std::string &motivo) { motivo = "build sem SDL2"; return nullptr; }
bool testarOpenGL(bool, bool, std::string &motivo) { motivo = "build sem SDL2"; return false; } }
#endif
