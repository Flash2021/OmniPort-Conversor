// PX21 V80pw (etapa 9b): INTERFACE NOVA DO RENDERIZADOR, no modelo Vulkan/DX12 (REESCRITA_PC/PLANO.md, "9b").
// Camada fina sobre a API. O modelo e o do Vulkan/DX12; OpenGL 4.3/3.3 e D3D11 se adaptam a ela (nada aqui existe por causa do GL).
//  - recursos criados uma vez e vivos na placa; envio por aneis do quadro (sem copia extra);
//  - pipelines prontos (grafico/compute) com constantes de especializacao (no lugar dos #define) e cache no disco;
//  - listas de comandos gravadas em varias threads; fila grafica + compute assincrona com sincronizacao explicita;
//  - passes declarados: alvos com carregar/limpar/descartar e guardar/descartar; o backend calcula as barreiras;
//  - ligacao sem troca por desenho: tabela unica de texturas + constantes pequenas por desenho (push/root constants);
//  - desenho indexado, instanciado e indireto multiplo;
//  - escala opcional (FSR/DLSS/XeSS) declarada pelo quadro: DESLIGADA = nenhum recurso extra existe (custo zero);
//  - apresentacao pela swapchain do proprio dispositivo (MAILBOX/FIFO, 120/144 Hz, VRR).
// Portavel: so C++17 e tipos neutros (ids de 32 bits); cada backend (Vulkan, D3D12, D3D11, OpenGL) implementa.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace px21rhi {

enum class Api : uint8_t { Vulkan, D3D12, D3D11, OpenGL, OpenGLCompat, Metal }; // V80qt: Metal (Apple)

// ---- recursos (ids: 0 = nenhum) ----
using BufferId = uint32_t;
using ImagemId = uint32_t;
using PipelineId = uint32_t;
using TexturaIndice = uint32_t; // posicao na tabela unica de texturas (ligacao sem troca)

enum class Memoria : uint8_t { Placa, Envio, Leitura };        // so na placa / escrita pela CPU / lida pela CPU
enum UsoBuffer : uint32_t { Vertices = 1, Indices = 2, Constantes = 4, Armazenamento = 8, Indireto = 16 };
struct BufferDesc { uint64_t bytes = 0; uint32_t uso = 0; Memoria memoria = Memoria::Placa; const char *nome = ""; };

enum class Formato : uint8_t { RGBA8, BGRA8, D32F, RG16F, RGBA16F, R32U, BC7 /* V80ws: blocos 4x4, so leitura */ };
enum UsoImagem : uint32_t { Leitura = 1, AlvoCor = 2, AlvoProfundidade = 4, ArmazenamentoImg = 8, Copia = 16 };
struct ImagemDesc { uint32_t largura = 1, altura = 1; Formato formato = Formato::RGBA8; uint32_t uso = Leitura | Copia; const char *nome = ""; uint32_t niveis = 1; /* V80ws: mipmaps */ };

enum class Filtro : uint8_t { Proximo, Linear };
enum class Borda : uint8_t { Repete, Prende };
struct Amostragem { Filtro filtro = Filtro::Proximo; Borda u = Borda::Prende, v = Borda::Prende; };

// ---- shaders e pipelines ----
enum class Estagio : uint8_t { Vertice, Geometria, Pixel, Compute };
// Fonte unica GLSL (cada backend compila: SPIR-V no Vulkan, HLSL/DXIL no D3D pela traducao do SPIR-V, GLSL no GL); 'especializacao'
// sao os valores das constantes de especializacao (layout(constant_id = N)), no lugar dos #define das variantes.
struct ShaderDesc { Estagio estagio = Estagio::Vertice; std::string fonte; std::vector<uint32_t> spirv; const char *nome = ""; };
struct Especializacao { uint32_t id = 0; uint32_t valor = 0; };

enum class Prim : uint8_t { Triangulos, Faixa, Linhas, Pontos };
enum class Fator : uint8_t { Zero, Um, AlfaFonte, UmMenosAlfaFonte, AlfaDestino, UmMenosAlfaDestino, Alfa1Fonte, UmMenosAlfa1Fonte, CorFonte, CorDestino };
enum class Operacao : uint8_t { Soma, Subtrai, SubtraiInverso, Min, Max };
enum class Comparacao : uint8_t { Nunca, Sempre, Menor, MenorIgual, Maior, MaiorIgual, Igual };
enum class FormatoAtributo : uint8_t { F1, F2, F3, F4, U8x4, U8x4Norm, I16x4Norm, U32x4, I32x4, U16x2 };
struct Atributo { uint8_t local = 0, fluxo = 0; FormatoAtributo formato = FormatoAtributo::F4; uint16_t deslocamento = 0; };
struct Fluxo { uint16_t passo = 0; bool porInstancia = false; };
struct Mistura { bool liga = false; Operacao op = Operacao::Soma; Fator src = Fator::Um, dst = Fator::Zero; Operacao opA = Operacao::Soma; Fator srcA = Fator::Um, dstA = Fator::Zero; };

struct PipelineGraficoDesc {
    std::vector<ShaderDesc> shaders;              // vertice + pixel (+ geometria opcional)
    std::vector<Especializacao> especializacao;
    std::vector<Atributo> atributos; std::vector<Fluxo> fluxos;
    Prim prim = Prim::Triangulos;
    Mistura mistura; uint8_t mascaraCor = 0xF;
    bool testeProf = false, escreveProf = false; Comparacao comparaProf = Comparacao::Sempre;
    bool descartaCostas = false;
    bool limitaProfundidade = false; // depth clamp (z homogeneo do recorte nativo dos modelos F5)
    // formatos dos alvos (renderizacao dinamica: sem objeto de passe)
    std::vector<Formato> formatosCor; bool temProfundidade = false;
    const char *nome = "";
};
struct PipelineComputeDesc { ShaderDesc shader; std::vector<Especializacao> especializacao; const char *nome = ""; };

// ---- passes declarados ----
enum class Carregar : uint8_t { Manter, Limpar, Descartar };
enum class Guardar : uint8_t { Guardar, Descartar };
struct AlvoPasse { ImagemId imagem = 0; Carregar carregar = Carregar::Manter; Guardar guardar = Guardar::Guardar; float limpar[4] = {0, 0, 0, 0}; };
struct PasseDesc {
    AlvoPasse cor[4]; uint8_t nCor = 0;
    AlvoPasse profundidade;                // imagem 0 = sem
    std::vector<ImagemId> le;              // imagens lidas no passe (o backend poe as barreiras antes)
    uint32_t largura = 0, altura = 0;
    const char *nome = "";
};

// ---- desenho ----
struct Ligacao {                            // tudo o que um desenho usa, sem estado global
    BufferId vertices[2] = {0, 0}; uint64_t deslocVertices[2] = {0, 0};
    BufferId indices = 0; uint64_t deslocIndices = 0; bool indices32 = true;
    BufferId constantes = 0; uint64_t deslocConstantes = 0; uint32_t bytesConstantes = 0; // bloco do passe/lote
    BufferId armazenamento[2] = {0, 0}; uint64_t deslocArmazenamento[2] = {0, 0}; uint64_t bytesArmazenamento[2] = {0, 0}; // set 1 bindings 1 e 2
    // texturas do desenho (slots 0..3 do shader: PX21_TEXTURA(k)) e constantes pequenas por desenho (push/root constants; ate 112 bytes,
    // depois dos 16 bytes dos indices de textura). V80qb: contrato dos shaders — ver o cabecalho de cada backend.
    TexturaIndice texturas[4] = {0, 0, 0, 0}; bool ligaTexturas = false;
    uint8_t empurradas[112] = {}; uint8_t nEmpurradas = 0;
};
struct Retangulo { int32_t x = 0, y = 0; uint32_t w = 0, h = 0; };

// V80rs/V81b: TEMPO NA PLACA do quadro inteiro (a mira da entrega usa). O Gravador avisa o comeco de cada trecho e o backend guarda so a
// primeira e a ultima marca do quadro. Backend sem consultas de tempo: marcaTempo nao faz nada.
enum class Trecho : uint8_t { Outro, DesenhoGs, ModelosF5, Nativo, Copia, Envio, Apresentacao, Fsr, Fim, N };
class Lista { // lista de comandos (uma por thread de gravacao)
public:
    virtual void marcaTempo(Trecho) {} // V80rs
    virtual ~Lista() = default;
    virtual void abrirPasse(const PasseDesc &p) = 0;
    virtual void fecharPasse() = 0;
    virtual void pipeline(PipelineId p) = 0;
    virtual void ligar(const Ligacao &l) = 0;
    virtual void recorte(const Retangulo &r) = 0;
    virtual void desenhar(uint32_t vertices, uint32_t instancias = 1, uint32_t primeiro = 0, uint32_t primeiraInstancia = 0) = 0;
    virtual void desenharIndexado(uint32_t indices, uint32_t instancias = 1, uint32_t primeiro = 0, int32_t baseVertice = 0, uint32_t primeiraInstancia = 0) = 0;
    virtual void desenharIndireto(BufferId args, uint64_t desloc, uint32_t quantos, bool indexado) = 0;
    virtual void despachar(uint32_t x, uint32_t y = 1, uint32_t z = 1) = 0;
    virtual void copiarImagem(ImagemId de, ImagemId para, const Retangulo &src, int32_t dx, int32_t dy) = 0;
    virtual void copiarBuffer(BufferId de, uint64_t dd, BufferId para, uint64_t dp, uint64_t bytes) = 0;
    virtual void enviarImagem(ImagemId para, const Retangulo &r, const void *rgba, uint32_t escala = 1) = 0; // pelo anel do quadro
    // V80ws: imagem BC7 inteira, todos os niveis em sequencia (px21_bc7.h). So com capacidades().bc7
    virtual void enviarNiveis(ImagemId para, const void *dados, uint64_t bytes) { (void)para; (void)dados; (void)bytes; }
    // V80zi: so 'linhas' linhas de blocos (4 pontos cada) do nivel, a partir de 'linha': imagem grande sobe em varios quadros
    virtual void enviarFaixaBc7(ImagemId para, uint32_t nivel, uint32_t linha, uint32_t linhas, const void *dados) { (void)para; (void)nivel; (void)linha; (void)linhas; (void)dados; }
};

// ---- escala opcional (FSR/DLSS/XeSS) ----
enum class Escala : uint8_t { Desligada, FSR1, FSR31, FSR4, DLSS, XeSS, MetalFX /* V80zp: Mac, iPhone e iPad */ };
struct QuadroDesc {
    uint32_t larguraInterna = 0, alturaInterna = 0;   // = saida quando a escala esta desligada
    uint32_t larguraSaida = 0, alturaSaida = 0;
    float jitter[2] = {0, 0};                          // so com escala temporal
    ImagemId movimento = 0, profundidade = 0;          // so com escala temporal (senao 0: nada e criado)
};

// PX21 V80zj: ampliacao temporal (FSR 3.1): entradas no tamanho da cena; saida no tamanho da tela (criada com ArmazenamentoImg)
struct AmpliacaoTemporal { ImagemId cor = 0, profundidade = 0, movimento = 0, saida = 0; uint32_t w = 0, h = 0, sw = 0, sh = 0; float tremor[2] = {0, 0};
                           float ms = 16.7f, perto = 1.0f, longe = 1000.0f, campoV = 1.0f; bool recomecar = false; };

// ---- dispositivo ----
class Dispositivo {
public:
    virtual ~Dispositivo() = default;
    virtual Api api() const = 0;
    virtual const char *placa() const = 0;
    // capacidades (o renderizador escolhe o caminho; nunca 'if' dentro do shader)
    struct Capacidades { bool computeAssincrono = false, indiretoMultiplo = false, tabelaTexturas = false, geometria = false, misturaDupla = false; Escala escalas[8]{}; uint8_t nEscalas = 0;
                         uint32_t maxRegistros = 0, maxLotes = 0;
                         uint64_t memoriaPlaca = 0; bool memoriaUnificada = false; /* PX21 V80wc: 0 = desconhecida */ bool bc7 = false; /* V80ws */ bool recortePlaca = true; /* V81w: gl_ClipDistance (falta em alguns celulares) */ }; // V80qp: 0 = sem limite; OpenGL 3.3: fatias de blocos uniformes (96 registros / 80 lotes)
    virtual const Capacidades &capacidades() const = 0;

    virtual BufferId criarBuffer(const BufferDesc &d) = 0;
    virtual ImagemId criarImagem(const ImagemDesc &d) = 0;
    virtual void destruir(BufferId b) = 0;                 // destruicao adiada ate a placa terminar o quadro
    virtual void destruirImagem(ImagemId i) = 0;
    virtual void *mapear(BufferId b) = 0;                  // memoria de envio/leitura (fica mapeada)
    virtual TexturaIndice indiceTextura(ImagemId i, const Amostragem &a) = 0; // entrada na tabela unica
    virtual PipelineId criarPipeline(const PipelineGraficoDesc &d) = 0;     // pode ser chamado de qualquer thread
    virtual PipelineId criarPipeline(const PipelineComputeDesc &d) = 0;

    virtual void comecarQuadro(const QuadroDesc &q) = 0;
    virtual Lista &lista() = 0;                            // lista da thread atual neste quadro
    virtual Lista &listaCompute() = 0;                     // fila compute assincrona (ou a grafica, se nao houver)
    virtual Lista &listaOrdenada() = 0;                    // UMA lista do quadro, de qualquer thread (quem chama sincroniza): desenhos do GS em ordem
    // memoria temporaria do quadro (anel; vale ate a placa terminar o quadro): vertices, registros, comandos indiretos, envio
    struct Transiente { BufferId buffer = 0; uint64_t desloc = 0; void *ptr = nullptr; };
    virtual Transiente transiente(uint64_t bytes, uint32_t alinhamento) = 0;
    // PX21 V80zj: grava a ampliacao temporal na listaOrdenada() (fora de passe); falso = o backend ou a placa nao tem
    virtual bool ampliarTemporal(const AmpliacaoTemporal &) { return false; }
    virtual bool escolherTemporal(Escala e) { (void)e; return false; } // V80zk: qual ampliador temporal usar; falso = esta placa/API nao tem
    virtual uint32_t escalasExtras() const { return 0; } // V80zk: bit (1 << Escala) do FSR 4, DLSS e XeSS que a placa roda (sai depois de abrir)
    // V80zl: GERACAO DE QUADROS. geradores() = bit (1 << valor do menu) do que a placa roda (px21menu::geracaoQuadros). pedirIntermediario: logo depois da ampliacao e ANTES do HUD
    // (guarda a cena sem HUD); a proxima apresentar() daquela imagem mostra o quadro do meio e depois o verdadeiro. antes = recorte deste quadro -> do anterior (vetor em linha)
    virtual uint32_t geradores() const { return 0; }
    virtual void idDoQuadro(uint64_t id) { (void)id; } // V80zm: numero (px21ritmo::trocas) do quadro que a proxima apresentar() mostra (Reflex)
    virtual void pedirIntermediario(uint32_t qual, const AmpliacaoTemporal &a, const float antes[16]) { (void)qual; (void)a; (void)antes; }
    virtual int temporalPronto(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) { (void)w; (void)h; (void)sw; (void)sh; return -1; } // 1 = pronto neste tamanho; 0 = preparando em outra thread; -1 = nao tem
    virtual void tremorTemporal(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y) { (void)quadro; (void)w; (void)sw; x = y = 0.0f; } // em pixels da cena
    virtual void esperarOcioso() = 0;                      // espera a placa terminar tudo (raro: recomeco de arena)
    // V80qc: prepara (compila) shaders ja conhecidos antes de serem usados — em paralelo, de qualquer thread; o backend guarda no disco
    virtual void prepararShaders(const std::vector<ShaderDesc> &) {}
    virtual void lerImagem(ImagemId i, const Retangulo &r, std::vector<uint32_t> &out) = 0; // espera a placa (raro)
    virtual void apresentar(ImagemId origem, const Retangulo &area, Escala escala) = 0;     // fim do quadro
    // V80xh: fim de um quadro que nao sera mostrado (limite de quadros): manda o gravado a placa agora. Sem isso (padrao vazio: as APIs
    // que ja mandam sozinhas, D3D11 e OpenGL) ele iria junto com o proximo quadro.
    virtual void enviarSemMostrar() {}
};

std::unique_ptr<Dispositivo> criar(Api api, std::string &motivo);

} // namespace px21rhi
