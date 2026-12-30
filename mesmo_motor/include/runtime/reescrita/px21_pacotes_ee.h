// PX21 V80hn (fim da 5f, item 6, partes A/B/C): PACOTES DE DESENHO QUE O EE MONTA (VIF1 DIRECT -> GIF) VIRAM COMANDOS NATIVOS.
//
// O que sobrava no caminho antigo depois dos modelos (censo V80hf/V80hh, "c2"): retangulos sem textura (limpeza dos alvos),
// faixas com textura T8 (efeitos) e o desenho da imagem da sombra (alvo fbp 361). Sao pacotes do GIF escritos pelo EE na
// lista, dentro de blocos 'cnt'. Aqui, no EE, quando o jogo manda a lista a VIF1 (px21cenario::processarCadeia), cada bloco
// 'cnt' com esses desenhos e lido inteiro: os A+D sao guardados (estado do GS daquele ponto, acompanhado pela lista toda) e
// cada desenho vira um comando do quadro nativo (lote 2D na placa: o mesmo do 2D direto, ja conferido). O bloco e
// regravado com [marca][DIRECT][os A+D do bloco, na ordem][PRIM]: o GS fica com o mesmo estado que a original deixava
// (os desenhos seguintes que ainda vao pelo caminho antigo nao mudam) e o desenho sai so pela placa.
//
// So troca o que e seguro (senao o bloco fica como estava, com o motivo contado):
// - bloco 'cnt' (dados na propria lista; 'ref' aponta para dados fixos que nao podem ser regravados);
// - VIF so NOP/FLUSH/DIRECT/DIRECTHL; GIF so PACKED; desenhos SPRITE ou TIRA de triangulos, contexto 1, sem FOG/AA1;
// - registros do desenho: RGBAQ, ST, UV, XYZ2/XYZF2 (A+D fora do desenho);
// - sem profundidade (ZTE 0 ou ZTST ALWAYS, e ZMSK), sem DATE; alvo CT32/CT24;
// - textura: nenhuma, ou a textura do EE do mapa por TEX0 (V80hl/V80hm, sem lugares ambiguos). Textura feita na placa
//   (alvo) fica no caminho antigo por enquanto.
// - todos os registros de estado usados escritos antes na mesma lista.
// PX21_5F_PACOTES_EE=1 liga (padrao desligado).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <new> // V80ow (std::launder)
#include <algorithm> // V80hr: std::reverse
#include "runtime/reescrita/px21_tempo_pc.h"
#include <array>     // V80la
#include <bitset>    // V80la
#include <atomic>
#include <cmath>     // V80hu: std::ceil
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>         // V80hx
#include <set>           // V80hx
#include <unordered_map> // V80ht
#include <unordered_set> // V80ht
#include <vector>
#include "runtime/reescrita/px21_2d_direto.h"
#include "runtime/reescrita/px21_lista_direta.h" // V80to
#include "runtime/reescrita/px21_texturas_globais.h"
#include "runtime/reescrita/px21_familia5.h"
#include "runtime/reescrita/px21_brilho_f4.h" // V80im: paleta do brilho guardada do envio do EE
#include "runtime/reescrita/px21_estado_mscal.h" // V80lg
#include "runtime/reescrita/px21_alvos_ee.h" // V80mg: paginas que nunca receberam dado (textura zerada)
#include "runtime/reescrita/px21_passo_jogo.h"

namespace px21pacotes {
using px21dois::r32;
using px21dois::r64;
using px21dois::w32;
constexpr uint32_t kRam = (32u << 20) - 1u;

// PS2Runtime (para o TEXA do GS na execucao): guardado pelo gancho da sub_00199A68, que roda no EE e o recebe.
inline std::atomic<PS2Runtime *> &runtimeGuardado() { static std::atomic<PS2Runtime *> r{nullptr}; return r; }
inline void definirRuntime(PS2Runtime *r) { if (r && !runtimeGuardado().load(std::memory_order_relaxed)) runtimeGuardado().store(r, std::memory_order_relaxed); }


enum Motivo { kVif, kGif, kRegs, kPrim, kZ, kAlvo, kTextura, kEstado, kEspaco, kRef, kNMotivos };
inline const char *nomeMotivo(int i) {
    static const char *n[kNMotivos] = {"vif", "gif", "registros", "primitiva", "profundidade", "alvo", "textura", "estado", "espaco", "ref"};
    return n[i];
}
struct Estatisticas {
    std::atomic<uint64_t> blocos{0}, trocados{0}, desenhos{0}, recusas[kNMotivos] = {};
    std::atomic<uint64_t> triListas{0}; // V80ku: listas de triangulos convertidas em tira
    std::atomic<uint64_t> palAlvo{0}, palAlvoSemAlvo{0}; // V80kv
    std::atomic<uint64_t> texEnvioEe{0}; // V80kx
     // V80ky
    std::atomic<uint64_t> zbufLidoLj[4] = {}; // V80lj: ZBUF_1/ZBUF_2 lidos pelo leitor nas listas da VIF1 [0,1] e no GIF [2,3]
    std::atomic<uint64_t> normalLidos{0}, normalSemGuardar{0}; // V80kz
    std::atomic<uint64_t> texAtlasEe{0}; // V80la
    std::atomic<uint64_t> reglistPre{0}; // V80lt: REGLIST com PRE lidos como desenho
    std::atomic<uint64_t> primGrupoMd{0}; // V80md: PRIM do fim de grupo de modelos conhecido
    std::atomic<uint64_t> eeIgual[8] = {}, eeDif[8] = {}, eeSem[8] = {}; // V80le: estado do EE x GS na marca
    std::atomic<uint64_t> faltou[128] = {}; // V80ho: registro que faltou na recusa "estado"
    // V80hq: desenhos que pegaram CLAMP/ZBUF do GS na marca (registro escrito antes da lista acompanhada) e com Z na placa
    std::atomic<uint64_t> clampNaMarca{0}, zbufNaMarca{0}, comZ{0}, zEscrita{0};
    // V80hs: blocos com desenho e trocados por origem (ver kOrigem*)
    std::atomic<uint64_t> origem[8] = {}, trocOrigem[8] = {}; // V80ht: 8 origens
    std::atomic<uint64_t> reusados{0}, restaurados{0};        // V80ht: blocos fixos repetidos / devolvidos ao original
    // V80hu: desenhos por A+D (XYZ2/XYZF2 escritos como registro: limpezas e copias do fim do quadro) e alvo como textura
    std::atomic<uint64_t> adDesenhos{0}, texAlvo{0}, texAlvoCopias{0};
     // V80if: alvo lido direto (sem copia)
    std::atomic<uint64_t> texZerada{0}; // V80mg: textura em paginas que nunca receberam dado (leitor / executor)
    // V80ig: tiras com vertices sem disparo convertidas; recusas 'registros' por causa (registro invalido no PACKED, ADC fora
    // de tira, tira interrompida por estado)
    std::atomic<uint64_t> adcTiras{0}, regsCausa[3] = {};
    std::atomic<uint64_t> inicioAdc{0};
    std::atomic<uint64_t> frameNaMarca{0}; // V80ii: desenhos com o FRAME do GS na marca
    std::atomic<uint64_t> reusoRepetido{0}, paradaIrq{0}; // V80ir: lista fixa lida 2x no mesmo envio; percurso parado no IRQ+TIE
    std::atomic<uint64_t> estadoNaMarca{0};
    std::atomic<uint64_t> reserva{0}; // V80ik: comandos com textura da marca / pela reserva / sem // V80ij: TEST do GS na marca; com DATE (sem o teste) // V80ih: tiras aceitas por comecar com 2 vertices sem disparo (PRIM de antes)
    std::atomic<uint64_t> trechosMeio{0}; // V80hv: trechos trocados no meio do bloco (DIRECT fora da etiqueta ou depois da VU1)
    // V80hw: fluxo da VIF continuo entre blocos (como a DMA manda): comandos cujos dados passam para o bloco seguinte, DIRECT
    // partido entre blocos (lido so como estado) e onde a leitura ainda para (ciclo, formato, alinhamento, desconhecido).
    std::atomic<uint64_t> vifContinua{0}, directPartido{0}, paraCiclo{0}, paraFormato{0}, paraAlinha{0}, paraDesconhecido{0};
    std::atomic<uint64_t> cadeiaCortada{0}, soEtiqueta{0};
    std::atomic<uint64_t> reglist{0}, refSemGuardar{0}; // V80ib: GIFtags REGLIST lidas; 'ref' na RAM que nao pode ser guardado
    // V80ic: recusas 'gif' por causa (marca de modelo, IMAGE, REGLIST com PRE, REGLIST invalido, sem PRIM, fim do DIRECT),
    // desenhos com o PRIM de antes (fila limpa) e listas fixas lidas de novo porque o estado de entrada mudou
    std::atomic<uint64_t> gifSub[6] = {}, primDeAntes{0}, entradaMudou{0};
};
// V80hs: de onde veio o bloco. Teste 083114: 99,5% dos blocos lidos trocados, mas o censo ainda mostra limpezas/copias
// pela VIF1 (c2) que o leitor nao via: dados no scratchpad (SPR, 0x70000000) e cadeias chamadas por 'call'.
// V80ht: + next/end/ret (dados logo depois da etiqueta) e refe (dados em ADDR) - antes nunca lidos.
enum { kOrigemCntRam, kOrigemCntSpr, kOrigemRefSpr, kOrigemRefRam, kOrigemCall, kOrigemNormal, kOrigemNext, kOrigemFim, kNOrigens };
inline const char *nomeOrigem(int i) {
    static const char *n[kNOrigens] = {"cnt", "cntSpr", "refSpr", "ref", "call", "normal", "next", "fim"};
    return n[i];
}
// V80hs: scratchpad (16 KiB) guardado pelo ps2_memory.cpp. Endereco 0x70000000..0x70003FFF = SPR.
inline std::atomic<uint8_t *> &sprGuardado() { static std::atomic<uint8_t *> p{nullptr}; return p; }
constexpr uint32_t kSprTam = 0x4000u;
inline bool ehSpr(uint32_t a) { const uint32_t x = a & 0x7FFFFFFFu; return x >= 0x70000000u && x < 0x70000000u + kSprTam; }
// Base e deslocamento de um endereco da DMA (RAM ou SPR). Base nula = SPR sem ponteiro.
struct Lugar { uint8_t *base = nullptr; uint32_t off = 0; bool spr = false; };
// V80hx: DIRECT partido entre blocos (teste 165125: 4.263 casos; pular os dados dele derrubou as trocas de 205 mil para
// 12 mil, entao a conta do fim dele esta errada). Guarda o 1o caso de cada lista para mostrar a cadeia inteira (6 vezes).
struct PartidoV80hx { bool ativo = false; uint32_t t = 0, dados = 0, qwc = 0, pal = 0, n = 0, nPal = 0, tagOnly = 0; };
inline Lugar lugar(uint8_t *m, uint32_t a) {
    if (ehSpr(a)) return {sprGuardado().load(std::memory_order_relaxed), a & (kSprTam - 1u) & ~15u, true};
    return {m, a & kRam & ~15u, false};
}
// Cabe no lugar? (o SPR tem so 16 KiB; nada de ler alem)
inline bool cabe(const Lugar &l, uint32_t bytes) { return l.base && (!l.spr || uint64_t(l.off) + bytes <= kSprTam); }
inline Estatisticas &stats() { static Estatisticas s; return s; }

// Um desenho (uma primitiva com os seus vertices) e o estado do GS do ponto dele.
struct Desenho {
    uint64_t prim = 0, frame = 0, test = 0, xyoffset = 0, scissor = 0, alpha = 0, clamp = 0, tex1 = 0, fba = 0, pabe = 0;
    std::shared_ptr<const px21dois::Textura> tex; // nulo = sem textura
    std::vector<px21desenho2d::Vertice2D> v;      // ja em pixels 1x (sem XYOFFSET) e texels 1x
    // V80hq: CLAMP_1/ZBUF_1 que a lista nao escreveu: lidos do GS na marca (o arbitro do GIF ja foi esvaziado e o bloco
    // nao os escreve antes do desenho, entao o valor do GS na marca e exatamente o do ponto do desenho).
    bool clampNaMarca = false, zbufNaMarca = false;
    bool alphaNaMarca = false, tex1NaMarca = false; // V80hz: ALPHA/TEX1 que a lista nao escreveu, do GS na marca (mesmo motivo)
    uint64_t zbuf = 0;
    std::vector<uint32_t> zs;                     // V80hq: Z cru de cada vertice (XYZ2 32 bits, XYZF2 24 bits)
    // V80hu: textura = alvo da placa (TEX0 aponta para um FRAME que a lista desenhou; ex.: copia da tela fbp 80 -> 0).
    // A amostra vem de uma copia propria do alvo (Destino::copiarAlvo), nunca da VRAM imitada.
    bool texAlvo = false;
    bool texZerada = false;                       // V80mg: com texAlvo: as paginas lidas nunca receberam dado (texels 0)
    bool bloom = false;                           // V80jb: passo da cascata/soma do brilho com o filtro moderno
    uint32_t brilhoW = 0, brilhoH = 0;            // V80zzt: soma do brilho na tela: tamanho da fonte, para filtrar nela (0 = nao e a soma)
    uint64_t tex0 = 0;                            // V80hu: TEX0 do desenho (so usado com texAlvo)
    uint32_t ctx = 0;                             // V80hy: contexto do GS (PRIM.CTXT): 0 = registros _1, 1 = _2
    // V80ig: vertice sem disparo (ADC no XYZ2 PACKED, ou XYZ3/XYZF3): entra na fila do GS mas nao fecha triangulo
    std::vector<uint8_t> adc;
    bool temAdc = false;
    // V80ih: PRIM de antes com a fila do GS NAO limpa: so vale se a tira comecar com 2 vertices sem disparo (o 1o
    // triangulo usa so eles; o que estava na fila nao entra). Conferido no fim do desenho.
    bool precisaInicioAdc = false;
    // V80ii: FRAME que a lista nao escreveu (trabalho da VU1 esqueceu o estado): do GS na marca, exato pelo mesmo motivo
    // do ALPHA (V80hz). Teste 225737: as faixas T8 do HUD (256.503 recusas 'estado') so faltavam o FRAME_1.
    bool frameNaMarca = false;
    // V80ij: TEST, XYOFFSET e SCISSOR que a lista nao escreveu: tambem do GS na marca (teste 233216: 275.185 recusas
    // 'estado' por faltar o XYOFFSET_1 nas faixas T8 do HUD, depois de trabalho da VU1). Com XYOFFSET na marca, os vertices
    // ficam em coordenadas do GS (sem o deslocamento) e o executor tira o deslocamento do GS daquele ponto.
    bool testNaMarca = false, xyNaMarca = false, scissorNaMarca = false;
    // V80ik: TEX0 que a lista nao escreveu: a textura do EE e escolhida no executor pelo TEX0 do GS na marca (ST guardado
    // sem a escala; o executor multiplica pelo tamanho da textura daquele ponto). Sem a textura no mapa -> reserva.
    bool tex0NaMarca = false;
    // PX21 V80le (item 6, b1: estado do EE): para cada registro que viria do GS na marca, o ultimo valor que o leitor do EE viu
    // escrito ANTES de esquecer o estado (trabalho da VU1 etc.). 0 FRAME 1 TEST 2 XYOFFSET 3 SCISSOR 4 ALPHA 5 TEX1 6 CLAMP 7 ZBUF.
    uint64_t ee[8] = {};
    uint8_t eeMask = 0;
    // PX21 V80kv: T8/T4 lida do desenho de um alvo (sem textura do EE): a pagina do TEX0 e achada na marca (Destino::alvoDaPagina)
    // e o shader le os bytes da textura de render; a paleta vem dos bytes que o EE enviou (copiados aqui, na ordem da lista).
    bool palAlvo = false;
    std::shared_ptr<const std::vector<uint8_t>> palBytes;
    uint32_t palW = 0, palH = 0;
};
inline uint64_t frameDoGs(const GSFrameReg &f) { // V80ii: FRAME de 64 bits a partir do GS
    return uint64_t(f.fbp & 0x1FFu) | (uint64_t(f.fbw & 0x3Fu) << 16) | (uint64_t(f.psm & 0x3Fu) << 24) | (uint64_t(f.fbmsk) << 32);
}
// V80ig: tira com vertices sem disparo -> tira so com os triangulos que o GS desenha. O GS desenha no vertice i (i >= 2)
// sem ADC o triangulo (i-2, i-1, i). Cada sequencia de disparos [a..b] vira o pedaco v[a-2..b]; os pedacos sao emendados
// com 2 vertices repetidos (triangulos sem area; o GS nao descarta pela orientacao). So TIRA (tipo 4); outro tipo -> false.
inline bool aplicarAdc(Desenho &D) {
    if (!D.temAdc) return true;
    if ((D.prim & 7u) != 4u || D.adc.size() != D.v.size() || D.zs.size() != D.v.size()) return false;
    std::vector<px21desenho2d::Vertice2D> v; std::vector<uint32_t> z;
    v.reserve(D.v.size() * 2u); z.reserve(D.v.size() * 2u);
    const size_t n = D.v.size();
    size_t i = 2;
    while (i < n) {
        if (D.adc[i]) { ++i; continue; }
        const size_t a = i;
        while (i < n && !D.adc[i]) ++i;
        const size_t b = i - 1u; // disparos a..b -> vertices a-2..b
        if (!v.empty()) { v.push_back(v.back()); z.push_back(z.back()); v.push_back(D.v[a - 2u]); z.push_back(D.zs[a - 2u]); }
        for (size_t k = a - 2u; k <= b; ++k) { v.push_back(D.v[k]); z.push_back(D.zs[k]); }
    }
    D.v.swap(v); D.zs.swap(z); D.adc.clear(); D.temAdc = false;
    return true;
}
inline std::atomic<int> &estadoEeDifLinhas() { static std::atomic<int> n{0}; return n; }
// V80hu: FRAMEs (fbp) que as listas escreveram: um TEX0 sem textura do EE so vira 'alvo como textura' se apontar para um deles.
inline std::unordered_set<uint32_t> &alvosVistos() { static std::unordered_set<uint32_t> s; return s; }
inline void alvoVisto(uint64_t frame) {
    auto &a = alvosVistos();
    if (a.size() >= 4096u) a.clear();
    a.insert(uint32_t(frame & 0x1FFu));
}
struct Comando {
    PS2Runtime *runtime = nullptr;
    uint8_t *rdram = nullptr;
    std::vector<Desenho> desenhos;
    // V80ik: RESERVA (imitacao temporaria, sai no corte do item 7): os dados GIF originais do trecho, so quando algum
    // desenho escolhe a textura na marca. Se ela nao estiver no mapa do EE, o original vai ao GS no mesmo ponto.
    std::vector<uint8_t> original;
};

// V80ht: blocos da RAM ja trocados (endereco dos dados -> original, como ficou, comando e estado final).
struct Guardado {
    std::vector<uint8_t> original, nosso;
    uint32_t tag8 = 0, tag12 = 0;
    // V80ib: etiqueta junto dos dados (cnt da lista fixa): pode ser devolvida; 'ref' (lista remontada a cada quadro): nao
    uint8_t *etqBase = nullptr; uint32_t etq = 0; bool etqFixa = false;
    // V80ic: registros que os desenhos leram de ANTES do bloco (estado de entrada) e se precisou da fila limpa. A lista
    // fixa so e repetida se a entrada for a mesma (ex.: pacote 'ref' cujo PRIM/FRAME vem do 'cnt' anterior).
    struct Entrada { uint32_t r; bool e; uint64_t v; };
    std::vector<Entrada> entrada;
    bool precisaFila = false;
    std::shared_ptr<Comando> cmd;
    std::vector<std::pair<uint32_t, uint64_t>> efeito;
    // V80ir: ultimo envio (geracao do percurso) em que este bloco fixo foi lido e o id registrado nele: lido de novo no mesmo
    // envio (a mesma lista fixa referenciada 2x) -> mais um uso do mesmo comando, sem registrar outro (o 1o ficava orfao)
    uint64_t geracao = 0; uint32_t ultimoId = 0;
};
// V80iv (diagnostico): marcas do quadro que o leitor viu no percurso desta cadeia (comparado com o que a DMA copia)
inline uint32_t &marcasNoPercurso() { thread_local uint32_t n = 0; return n; }
inline std::vector<uint32_t> &idsNoPercurso() { thread_local std::vector<uint32_t> v; return v; } // V80iv: ids das marcas vistas
// V80iv: totais (marcas copiadas pela DMA para a VIF1 / executadas pela VIF1 / acrescentadas no fim do envio)
inline std::atomic<uint64_t> &marcasCopiadasDma() { static std::atomic<uint64_t> n{0}; return n; }
inline std::unordered_map<uint32_t, Guardado> &guardados() { static std::unordered_map<uint32_t, Guardado> g; return g; }

// Textura do EE na placa (mesma guarda/chave do 2D direto e do 2D do cenario).
inline px21gfx::TextureId texturaNaPlaca(const Comando &C, const px21dois::Textura &t, const GSDebugSnapshot &snap,
                                         px21gfx::Gravador *dev, px21quadro::Destino &d) {
    px21dois::Placa &P = px21dois::placa();
    P.guarda.definirPlaca(dev);
    px21texdireta::Formato f;
    f.psm = uint32_t((t.tex0 >> 20) & 0x3Fu); f.cpsm = uint32_t((t.tex0 >> 51) & 0xFu);
    f.csm = uint32_t((t.tex0 >> 55) & 1u); f.csa = uint32_t((t.tex0 >> 56) & 0x1Fu);
    f.ta0 = snap.texa.ta0; f.ta1 = snap.texa.ta1; f.aem = snap.texa.aem;
    const uint32_t tw = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 26) & 0xFu), 10u);
    const uint32_t th = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 30) & 0xFu), 10u);
    px21texchave::Chave k = px21texchave::montarChave(t.fnvTex, t.fnvPal, f, tw, th);
    k.pad = uint32_t((t.bitbltbuf >> 48) & 0x3Fu) | (uint32_t((t.bitbltbuf >> 56) & 0x3Fu) << 8) | (uint32_t((t.tex0 >> 14) & 0x3Fu) << 16);
    k.cou |= (t.cldDesenho << 8) | (t.cldCarga << 12) | (t.csaCarga << 16);
    // PX21 V80sw (diagnostico, PX21_DIAG_TEX_SEM_GUARDA=1, desligado): ignora a textura ja guardada na placa e cria de novo a cada uso
    // (letras sumidas: mesma chave da fonte no comeco, quando aparece, e na sala do chefe, quando nao aparece)
    px21gfx::TextureId id = P.guarda.procurar(k);
    if (id) return id;
    px21dois::Lista L; L.runtime = C.runtime; L.rdram = C.rdram;
    std::vector<uint8_t> img, pal;
    std::vector<uint32_t> rgba;
    uint32_t w2 = 0, h2 = 0;
    if (!px21dois::bytesDaTextura(L, t, img, pal) || !px21dois::decodificar(img, pal, t, snap.texa, rgba, w2, h2)) {
        // PX21 V80sx: o desenho com esta textura vai ser PULADO (antes em silencio): avisa (poucas vezes) para achar texturas presas
        static std::atomic<uint32_t> nFalha{0}; nFalha . fetch_add ( 1 , std :: memory_order_relaxed ); 
        return 0;
    }
    id = dev->createTexture(w2, h2, px21gfx::Format::RGBA8);
    dev->writeTexture(id, 0, 0, w2, h2, std::move(rgba), 1u);
    P.guarda.adotar(k, id);
    // PX21 V80lb: registro do coletor removido (coleta completa)
    return id;
}

// Execucao na thread de desenho, na marca: cada desenho vira lote 2D no alvo dele.
inline void executar(const Comando &C, px21quadro::Destino &d) {
    using namespace px21desenho2d;
    px21gfx::Gravador *dev = d.placa();
    if (!dev) return;
    const GSDebugSnapshot snap = px21estadoquadro::retrato(C.runtime->gs().getDebugSnapshot(), 0); // V80ne/V80nf: estado do PC
    // V80ik: texturas escolhidas na marca (TEX0 do GS). Falta alguma no mapa -> reserva (original ao GS) e nada daqui.
    std::vector<std::shared_ptr<const px21dois::Textura>> texMarca(C.desenhos.size());
    {
        bool falta = false, alguma = false;
        std::shared_ptr<const px21texglob::Mapa> mapaM;
        for (size_t i = 0; i < C.desenhos.size() && !falta; ++i) {
            const Desenho &Dm = C.desenhos[i];
            if (!Dm.tex0NaMarca) continue;
            if (!alguma) { uint8_t *rdM = nullptr; mapaM = px21texglob::ler(rdM); alguma = true; }
            const GSTex0Reg &t0 = snap.ctx[Dm.ctx].tex0;
            const uint64_t k = px21texglob::chave(t0.tbp0, t0.tbw, t0.psm, t0.tw, t0.th, t0.cbp, t0.cpsm, t0.csm, t0.csa);
            if (mapaM) { const auto it = mapaM->find(k); if (it != mapaM->end() && it->second) texMarca[i] = it->second; }
            if (!texMarca[i]) falta = true;
        }
        if (falta) {
            if (!C.original.empty()) {
                stats().reserva.fetch_add(1, std::memory_order_relaxed);
                px21quadro::reservaPulada("desenho com TEX0 da marca fora do mapa do EE (V80oo: sem GS, descartado)"); // PX21 V80oo (8j)
            } else {  px21quadro::reservaPulada("desenho com TEX0 da marca fora do mapa do EE"); } // V80jg
            return;
        }
    }
    // V80hu: copias de alvo feitas neste comando (fbp -> tamanho copiado); refeitas se o comando desenhar nesse alvo
    struct CopiaV80hu { uint32_t fbp, w, h; };
    std::vector<CopiaV80hu> copias;
    for (size_t iD = 0; iD < C.desenhos.size(); ++iD) {
        const Desenho &D = C.desenhos[iD];
        Estado2D e;
        // PX21 V80le (item 6, b1): registro que a lista nao escreveu: o GS na marca (ponte) x o ultimo valor que o EE viu. Confere
        // sempre (contadores no V80hn); com PX21_ESTADO_EE=1 usa o do EE (sem GS). Sem valor do EE -> GS (contado).
        bool usaEe[8] = {};
        {
            const GSContext &cx = snap.ctx[D.ctx];
            const uint64_t gsRaw[8] = {frameDoGs(cx.frame), uint64_t(cx.test), uint64_t(cx.xyoffset.ofx) | (uint64_t(cx.xyoffset.ofy) << 32),
                                       uint64_t(cx.scissor.x0 & 0x7FFu) | (uint64_t(cx.scissor.x1 & 0x7FFu) << 16) | (uint64_t(cx.scissor.y0 & 0x7FFu) << 32) | (uint64_t(cx.scissor.y1 & 0x7FFu) << 48),
                                       uint64_t(cx.alpha), uint64_t(cx.tex1), uint64_t(cx.clamp),
                                       uint64_t(cx.zbuf.zbp & 0x1FFu) | (uint64_t(cx.zbuf.psm & 0xFu) << 24) | (uint64_t(cx.zbuf.zmask ? 1u : 0u) << 32)};
            static const uint64_t mascara[8] = {0xFFFFFFFF3F3F01FFull, 0x7FFFFull, 0x0000FFFF0000FFFFull, 0x07FF07FF07FF07FFull,
                                                0x000000FF000000FFull, 0xFFFFFFFFFFFFFFFFull, 0xFFFFFFFFFFFFFFFFull, 0x000000010F0001FFull};
            const bool nm[8] = {D.frameNaMarca, D.testNaMarca, D.xyNaMarca, D.scissorNaMarca, D.alphaNaMarca, D.tex1NaMarca, D.clampNaMarca, D.zbufNaMarca};
            for (int k = 0; k < 8; ++k) {
                if (!nm[k]) continue;
                if (!((D.eeMask >> k) & 1u)) { stats().eeSem[k].fetch_add(1, std::memory_order_relaxed); continue; }
                if ((D.ee[k] ^ gsRaw[k]) & mascara[k]) {
                    stats().eeDif[k].fetch_add(1, std::memory_order_relaxed);
                } else stats().eeIgual[k].fetch_add(1, std::memory_order_relaxed);
                usaEe[k] = true;
            }
        }
        const uint64_t frameD = usaEe[0] ? D.ee[0] : D.frameNaMarca ? frameDoGs(snap.ctx[D.ctx].frame) : D.frame; // V80ii; V80le
        if (D.frameNaMarca) stats().frameNaMarca.fetch_add(1, std::memory_order_relaxed);
        if (D.texAlvo) { // V80hu: alvo como textura (copia propria do alvo; nada pela VRAM imitada)
            const uint32_t tbp = uint32_t(D.tex0 & 0x3FFFu), fbp = tbp >> 5;
            px21quadro::Alvo o{fbp, uint32_t((D.tex0 >> 14) & 0x3Fu), uint32_t((D.tex0 >> 20) & 0x3Fu)};
            const uint32_t chave = 0x7E210000u | fbp;
            // PX21 V80mh: ultima linha do alvo que os desenhos deste comando com essa fonte leem (texels 1x). Vai no 'h' de entrada de
            // texturaDoAlvo/tamanhoAlvo: o alvo de tela cresce ate cobrir (ex.: CG no fbp 220 criado com 224 linhas e lido ate 448;
            // antes so crescia por efeito da busca de tela preta do apresentador antigo, que a V80mf tirou).
            uint32_t alturaLida = 0;
            for (size_t j = iD; j < C.desenhos.size(); ++j) {
                const Desenho &Dj = C.desenhos[j];
                if (!Dj.texAlvo || uint32_t((Dj.tex0 & 0x3FFFu) >> 5) != fbp) continue;
                const bool fstJ = ((Dj.prim >> 8) & 1u) != 0;
                const float thJ = fstJ ? 1.0f : float(1u << std::min<uint32_t>(uint32_t((Dj.tex0 >> 30) & 0xFu), 10u));
                for (const auto &v : Dj.v) {
                    const float q = (!fstJ && v.q > 0.0f) ? v.q : 1.0f;
                    const float t = v.t / q * thJ;
                    // V80mj: linhas lidas pelo centro do texel (borda 448,5 da CG = 448 linhas; com ceil(t) dava 449 e o fbp 80
                    // crescia para 480, por cima do fbp 220)
                    if (t > 0.5f && t < 4096.0f) alturaLida = std::max<uint32_t>(alturaLida, uint32_t(std::ceil(t - 0.5f)));
                }
            }
            if (D.texZerada) { // V80mg: paginas nunca escritas = texels 0 (RGBA 0): textura 1x1 zerada, sem ler alvo nem VRAM
                static px21gfx::TextureId zero = 0; static px21gfx::Gravador *devZero = nullptr;
                if (devZero != dev || !zero) { zero = dev->createTexture(1, 1, px21gfx::Format::RGBA8); dev->writeTexture(zero, 0, 0, 1, 1, std::vector<uint32_t>(1, 0u), 1u); devZero = dev; }
                e.textura = zero; e.texLargura = 1; e.texAltura = 1; e.tw = 1; e.th = 1;
                e.tfx = uint32_t((D.tex0 >> 35) & 3u); e.tcc = ((D.tex0 >> 34) & 1u) != 0; e.linear = false; e.clamp = 1ull | (1ull << 2);
                
                goto texturaPronta;
            }
            // V80if: fonte diferente do alvo deste desenho -> le a textura do proprio alvo, sem copia (mais eficiente no PC)
            if (fbp != uint32_t(frameD & 0x1FFu)) {
                uint32_t aw = 0, ah = alturaLida; // V80mh: altura pedida
                const px21gfx::TextureId idA = d.texturaDoAlvo(o, aw, ah);
                if (idA) {
                    
                    e.textura = idA; e.texLargura = aw; e.texAltura = ah;
                    e.tw = 1u << std::min<uint32_t>(uint32_t((D.tex0 >> 26) & 0xFu), 10u);
                    e.th = 1u << std::min<uint32_t>(uint32_t((D.tex0 >> 30) & 0xFu), 10u);
                    e.tfx = uint32_t((D.tex0 >> 35) & 3u); e.tcc = ((D.tex0 >> 34) & 1u) != 0;
                    e.linear = (((usaEe[5] ? D.ee[5] : D.tex1NaMarca ? snap.ctx[D.ctx].tex1 : D.tex1) >> 5) & 1u) != 0;
                    e.clamp = (usaEe[6] ? D.ee[6] : D.clampNaMarca ? snap.ctx[D.ctx].clamp : D.clamp);
                    goto texturaPronta;
                }
            }
            {
            const CopiaV80hu *cp = nullptr;
            for (const auto &c : copias) if (c.fbp == fbp) cp = &c;
            if (!cp) {
                uint32_t aw = 0, ah = alturaLida; // V80mh: altura pedida
                if (!d.tamanhoAlvo(o, aw, ah)) {  continue; }
                // so a area que os desenhos deste comando com essa fonte leem (texels 1x = pixels 1x do alvo)
                float mx = 1.0f, my = 1.0f;
                for (size_t j = iD; j < C.desenhos.size(); ++j) {
                    const Desenho &Dj = C.desenhos[j];
                    if (!Dj.texAlvo || uint32_t((Dj.tex0 & 0x3FFFu) >> 5) != fbp) continue;
                    for (const auto &v : Dj.v) {
                        const float q = (v.q > 0.0f) ? v.q : 1.0f;
                        mx = std::max(mx, v.s / q); my = std::max(my, v.t / q);
                    }
                }
                const uint32_t w = std::min<uint32_t>(aw, uint32_t(std::ceil(mx)) + 1u), h = std::min<uint32_t>(ah, uint32_t(std::ceil(my)) + 1u);
                if (!d.copiarAlvo(o, 0, 0, w, h, chave)) {  continue; }
                
                copias.push_back({fbp, w, h});
                cp = &copias.back();
            }
            const px21gfx::TextureId id = d.texturaPropria(chave);
            if (!id) {  continue; }
            e.textura = id; e.texLargura = cp->w; e.texAltura = cp->h;
            e.tw = 1u << std::min<uint32_t>(uint32_t((D.tex0 >> 26) & 0xFu), 10u);
            e.th = 1u << std::min<uint32_t>(uint32_t((D.tex0 >> 30) & 0xFu), 10u);
            e.tfx = uint32_t((D.tex0 >> 35) & 3u); e.tcc = ((D.tex0 >> 34) & 1u) != 0;
            e.linear = (((usaEe[5] ? D.ee[5] : D.tex1NaMarca ? snap.ctx[D.ctx].tex1 : D.tex1) >> 5) & 1u) != 0; // V80hz
            e.clamp = (usaEe[6] ? D.ee[6] : D.clampNaMarca ? snap.ctx[D.ctx].clamp : D.clamp);
            if (D.clampNaMarca) stats().clampNaMarca.fetch_add(1, std::memory_order_relaxed);
            } // V80if
            texturaPronta:;
            e.bloom = D.bloom && D.texAlvo; // V80jb
        } else if (D.palAlvo) { // V80kv: T8/T4 lida da textura de render do alvo que tem a pagina; paleta dos bytes do EE
            const uint32_t tbp = uint32_t(D.tex0 & 0x3FFFu), tbw = uint32_t((D.tex0 >> 14) & 0x3Fu), tpsm = uint32_t((D.tex0 >> 20) & 0x3Fu);
            px21quadro::Alvo o;
            if (!d.alvoDaPagina(tbp >> 5, o)) {
                // PX21 V80ky: pagina que nunca recebeu dado = memoria zerada: todos os texels tem o indice 0 (o caminho antigo lia isso da
                // VRAM imitada vazia). Textura 1x1 com a cor 0 da paleta (mesmo resultado, sem ler nada).
                if (!d.paginaZerada(tbp >> 5)) {  continue; }
                px21texdireta::Formato f0;
                f0.psm = tpsm; f0.cpsm = uint32_t((D.tex0 >> 51) & 0xFu); f0.csm = 0u; f0.csa = uint32_t((D.tex0 >> 56) & 0x1Fu);
                f0.ta0 = snap.texa.ta0; f0.ta1 = snap.texa.ta1; f0.aem = snap.texa.aem;
                uint32_t cores0[256] = {};
                if (!D.palBytes || !px21texdireta::montarPaletaDuasCargas(f0, uint32_t((D.tex0 >> 61) & 7u), 0u, (D.palW * D.palH >= 256u) ? 1u : 0u,
                                                                           D.palBytes->data(), D.palBytes->size(), D.palW, cores0)) {  continue; }
                static std::unordered_map<uint32_t, px21gfx::TextureId> cor0; static px21gfx::Gravador *devCor0 = nullptr;
                if (devCor0 != dev) { cor0.clear(); devCor0 = dev; }
                px21gfx::TextureId tid = 0;
                { const auto ic = cor0.find(cores0[0]); if (ic != cor0.end()) tid = ic->second; }
                if (!tid) { tid = dev->createTexture(1, 1, px21gfx::Format::RGBA8); dev->writeTexture(tid, 0, 0, 1, 1, std::vector<uint32_t>(1, cores0[0]), 1u); cor0[cores0[0]] = tid; }
                e.textura = tid; e.texLargura = 1; e.texAltura = 1; e.tw = 1; e.th = 1;
                e.tfx = uint32_t((D.tex0 >> 35) & 3u); e.tcc = ((D.tex0 >> 34) & 1u) != 0; e.linear = false; e.clamp = 1ull | (1ull << 2);
                
                goto palAlvoPronto;
            }
            { // V80ky: bloco proprio (o goto acima pula estas variaveis)
            uint32_t aw = 0, ah = 0;
            px21gfx::TextureId idA = 0;
            if (o.fbp != uint32_t(frameD & 0x1FFu)) idA = d.texturaDoAlvo(o, aw, ah); // outro alvo: le direto, sem copia
            if (!idA) { // o proprio alvo do desenho: copia propria (como a V80hu)
                const uint32_t chaveC = 0x7E260000u | o.fbp;
                if (d.tamanhoAlvo(o, aw, ah) && d.copiarAlvo(o, 0, 0, aw, ah, chaveC)) idA = d.texturaPropria(chaveC);
            }
            if (!idA || !D.palBytes) {  continue; }
            px21texdireta::Formato f;
            f.psm = tpsm; f.cpsm = uint32_t((D.tex0 >> 51) & 0xFu); f.csm = 0u; f.csa = uint32_t((D.tex0 >> 56) & 0x1Fu);
            f.ta0 = snap.texa.ta0; f.ta1 = snap.texa.ta1; f.aem = snap.texa.aem;
            uint32_t cores[256] = {};
            const uint32_t cld = uint32_t((D.tex0 >> 61) & 7u);
            if (!px21texdireta::montarPaletaDuasCargas(f, cld, 0u, (D.palW * D.palH >= 256u) ? 1u : 0u, D.palBytes->data(), D.palBytes->size(), D.palW, cores)) {
                 continue; }
            // paleta 256x1 na placa, guardada pelo conteudo (poucas por fase)
            static std::unordered_map<uint64_t, px21gfx::TextureId> paletasPlaca; static px21gfx::Gravador *devPal = nullptr;
            if (devPal != dev) { paletasPlaca.clear(); devPal = dev; }
            const uint64_t kp = px21hash::fnvBytes(reinterpret_cast<const uint8_t *>(cores), sizeof cores);
            px21gfx::TextureId pid = 0;
            { const auto ipp = paletasPlaca.find(kp); if (ipp != paletasPlaca.end()) pid = ipp->second; }
            if (!pid) {
                if (paletasPlaca.size() > 512u) { for (auto &pp : paletasPlaca) if (pp.second) dev->destroyTexture(pp.second); paletasPlaca.clear(); }
                pid = dev->createTexture(256, 1, px21gfx::Format::RGBA8);
                dev->writeTexture(pid, 0, 0, 256, 1, std::vector<uint32_t>(cores, cores + 256), 1u);
                paletasPlaca[kp] = pid;
            }
            e.textura = idA; e.texLargura = aw; e.texAltura = ah;
            e.tw = 1u << std::min<uint32_t>(uint32_t((D.tex0 >> 26) & 0xFu), 10u);
            e.th = 1u << std::min<uint32_t>(uint32_t((D.tex0 >> 30) & 0xFu), 10u);
            e.tfx = uint32_t((D.tex0 >> 35) & 3u); e.tcc = ((D.tex0 >> 34) & 1u) != 0;
            e.linear = false; // busca manual (REGION) por texel, como o GS nativo no modo de paleta do alvo
            e.clamp = (usaEe[6] ? D.ee[6] : D.clampNaMarca ? snap.ctx[D.ctx].clamp : D.clamp);
            e.paleta = pid; e.palModo = tpsm == 0x13u ? 1u : 5u;
            e.palInfo[0] = int32_t(tbp); e.palInfo[1] = int32_t(std::max<uint32_t>(tbw, 1u)); e.palInfo[2] = int32_t(o.fbp); e.palInfo[3] = int32_t(o.fbw);
            
            } // V80ky
            palAlvoPronto:;
        } else if (D.tex || texMarca[iD]) {
            const px21dois::Textura &t = texMarca[iD] ? *texMarca[iD] : *D.tex; // V80ik
            const px21gfx::TextureId id = texturaNaPlaca(C, t, snap, dev, d);
            if (!id) continue;
            const uint32_t tw = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 26) & 0xFu), 10u);
            const uint32_t th = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 30) & 0xFu), 10u);
            e.textura = id; e.texLargura = tw; e.texAltura = th; e.tw = tw; e.th = th;
            e.tfx = uint32_t((t.tex0 >> 35) & 3u); e.tcc = ((t.tex0 >> 34) & 1u) != 0;
            e.linear = (((usaEe[5] ? D.ee[5] : D.tex1NaMarca ? snap.ctx[D.ctx].tex1 : D.tex1) >> 5) & 1u) != 0; // V80hz
            e.clamp = (usaEe[6] ? D.ee[6] : D.clampNaMarca ? snap.ctx[D.ctx].clamp : D.clamp); // V80hq
            if (D.clampNaMarca) stats().clampNaMarca.fetch_add(1, std::memory_order_relaxed);
        }
        e.abe = ((D.prim >> 6) & 1u) != 0; e.alpha = usaEe[4] ? D.ee[4] : D.alphaNaMarca ? snap.ctx[D.ctx].alpha : D.alpha; // V80hz; V80le
        e.pabe = (D.pabe & 1u) != 0;
        e.fba = (D.fba & 1u) != 0;
        // V80ij: TEST/SCISSOR/XYOFFSET do GS na marca quando a lista nao escreveu
        const uint64_t testD = usaEe[1] ? D.ee[1] : D.testNaMarca ? snap.ctx[D.ctx].test : D.test; // V80le
        if (D.testNaMarca) {
            
            if (((testD >> 16) & 1u) && ((testD >> 17) & 3u) == 0u) continue;              // ZTST NEVER: o GS nao desenha nada
        }
        e.test = testD & 0xFFFFull;
        e.fbmsk = uint32_t(frameD >> 32);
        e.alvo24 = ((frameD >> 24) & 0x3Fu) == 0x01u;
        if (D.scissorNaMarca && usaEe[3]) { // V80le
            e.x0 = int32_t(D.ee[3] & 0x7FFu); e.x1 = int32_t((D.ee[3] >> 16) & 0x7FFu); e.y0 = int32_t((D.ee[3] >> 32) & 0x7FFu); e.y1 = int32_t((D.ee[3] >> 48) & 0x7FFu);
        } else if (D.scissorNaMarca) {
            const GSScissorReg &sc = snap.ctx[D.ctx].scissor;
            e.x0 = int32_t(sc.x0 & 0x7FFu); e.x1 = int32_t(sc.x1 & 0x7FFu); e.y0 = int32_t(sc.y0 & 0x7FFu); e.y1 = int32_t(sc.y1 & 0x7FFu);
        } else {
        e.x0 = int32_t(D.scissor & 0x7FFu); e.x1 = int32_t((D.scissor >> 16) & 0x7FFu);
        e.y0 = int32_t((D.scissor >> 32) & 0x7FFu); e.y1 = int32_t((D.scissor >> 48) & 0x7FFu);
        }
        px21quadro::Alvo alvo{uint32_t(frameD & 0x1FFu), uint32_t((frameD >> 16) & 0x3Fu), uint32_t((frameD >> 24) & 0x3Fu)};
        const uint32_t tipo = uint32_t(D.prim & 7u);
        const bool gouraud = ((D.prim >> 3) & 1u) != 0;
        // V80hq: profundidade como o GS nativo (zwrite = ZTE && !ZMSK; teste com ZTST != ALWAYS; Z normalizado como depthOf)
        std::vector<px21desenho2d::Vertice2D> vz, vxy;
        const std::vector<px21desenho2d::Vertice2D> *pv = &D.v;
        if (D.xyNaMarca || texMarca[iD]) { // V80ij: tira o XYOFFSET do GS na marca; V80ik: escala o ST pela textura da marca
            const float ofx = !D.xyNaMarca ? 0.0f : usaEe[2] ? float(uint32_t(D.ee[2] & 0xFFFFu)) / 16.0f : float(snap.ctx[D.ctx].xyoffset.ofx) / 16.0f; // V80le
            const float ofy = !D.xyNaMarca ? 0.0f : usaEe[2] ? float(uint32_t((D.ee[2] >> 32) & 0xFFFFu)) / 16.0f : float(snap.ctx[D.ctx].xyoffset.ofy) / 16.0f;
            const bool fstM = ((D.prim >> 8) & 1u) != 0;
            const float sx = (texMarca[iD] && !fstM) ? float(1u << std::min<uint32_t>(snap.ctx[D.ctx].tex0.tw, 10u)) : 1.0f;
            const float sy = (texMarca[iD] && !fstM) ? float(1u << std::min<uint32_t>(snap.ctx[D.ctx].tex0.th, 10u)) : 1.0f;
            vxy = D.v;
            for (auto &v : vxy) { v.x -= ofx; v.y -= ofy; v.s *= sx; v.t *= sy; }
            pv = &vxy;
            { // PX21 V80sv (diagnostico, PX21_DIAG_TEX_INDICE): recorte e deslocamento que o executor aplica de fato (letras sumidas)
                static std::atomic<int> nDiag{0};
                
            }
        }
        // PX21 V80sz (usuario 08/12, F12 na sala do chefe fantasma: menu de pausa SEM LETRAS). As letras (fonte 0x2e60/0x3060, lista do
        // EE sem SCISSOR proprio e sem valor do EE para ele) pegavam o recorte "na marca" do GS do PC = o da BARRA DE VIDA DO CHEFE
        // (linhas 364..418, desenhada por outro caminho), e as letras (linhas 79..175) eram cortadas inteiras. So na luta com chefe.
        // Regra: recorte vindo do GS (nao da lista nem do EE) que deixaria o desenho INTEIRO de fora = recorte de outro desenho (ordem
        // entre caminhos); o desenho usa a area toda. Desenho parcialmente dentro: recorte mantido. PX21_RECORTE_VELHO=0 desliga.
        // V80sz2 (repeticao 6381: o recorte da barra vinha da PROPRIA LEITURA da cadeia, a lista da barra e a do texto no mesmo percurso,
        // nao do GS na marca): vale tambem para o recorte lido da lista, mas so no caso FAIXA HORIZONTAL: o recorte cobre todo o X do
        // desenho e o desenho fica inteiro acima ou abaixo dela (barra vazia/parcial recorta em X: continua recortada).
        if (D.xyNaMarca && !pv->empty() && !(D.scissorNaMarca && usaEe[3])) { // (so com o deslocamento ja tirado aqui: coordenadas em pixels)
            {
                float mx0 = 1e30f, mx1 = -1e30f, my0 = 1e30f, my1 = -1e30f;
                for (const auto &v : *pv) { mx0 = std::min(mx0, v.x); mx1 = std::max(mx1, v.x); my0 = std::min(my0, v.y); my1 = std::max(my1, v.y); }
                const bool faixaX = mx0 >= float(e.x0) - 1.0f && mx1 <= float(e.x1) + 2.0f;          // o recorte cobre todo o X do desenho
                const bool foraY = my1 < float(e.y0) || my0 > float(e.y1) + 1.0f;                     // e o desenho fica inteiro fora em Y
                // V80sz3 (repeticao 014814: tambem pegava desenhos ABAIXO da tela, y 487..1033, recortados de proposito pelo recorte de tela
                // cheia 0..447): so recorte ESTREITO (faixa < 300 linhas, como a barra 364..418) e desenho DENTRO da tela (y 0..512)
                const bool estreito = (e.y1 - e.y0) < 300 && my0 >= 0.0f && my1 <= 512.0f;
                const bool fora = estreito && (D.scissorNaMarca ? (mx1 < float(e.x0) || mx0 > float(e.x1) + 1.0f || foraY) : (faixaX && foraY));
                if (fora) {
                    static std::atomic<uint32_t> nRv{0}; const uint32_t q = nRv.fetch_add(1, std::memory_order_relaxed);
                    if (q < 8u || (q & (q - 1u)) == 0u)
                        std::fprintf(stderr, "[PX21-RECORTE-V80sz] recorte velho do GS ignorado (%d..%d x %d..%d; desenho %.0f..%.0f x %.0f..%.0f, prim %03llx) vez %u\n",
                                     e.x0, e.x1, e.y0, e.y1, double(mx0), double(mx1), double(my0), double(my1), (unsigned long long)(D.prim & 0x7FFu), q + 1u);
                    e.x0 = 0; e.y0 = 0; e.x1 = 2047; e.y1 = 2047;
                }
            }
        }
        {
            uint32_t zbp, zpsm; bool zmsk;
            if (D.zbufNaMarca && usaEe[7]) { zbp = uint32_t(D.ee[7] & 0x1FFu); zpsm = uint32_t((D.ee[7] >> 24) & 0xFu) | 0x30u; zmsk = ((D.ee[7] >> 32) & 1u) != 0; } // V80le
            else if (D.zbufNaMarca) { zbp = snap.ctx[D.ctx].zbuf.zbp; zpsm = snap.ctx[D.ctx].zbuf.psm; zmsk = snap.ctx[D.ctx].zbuf.zmask; /* V80hy */ stats().zbufNaMarca.fetch_add(1, std::memory_order_relaxed); }
            else { zbp = uint32_t(D.zbuf & 0x1FFu); zpsm = uint32_t((D.zbuf >> 24) & 0xFu) | 0x30u; zmsk = ((D.zbuf >> 32) & 1u) != 0; }
            const bool zte = ((testD >> 16) & 1u) != 0;   // V80ij
            const uint32_t ztst = uint32_t((testD >> 17) & 3u);
            e.zTeste = zte && ztst != 1u; e.zEscrita = zte && !zmsk; e.ztst = ztst;
            { // PX21 V80sv (diagnostico, PX21_DIAG_TEX_INDICE): o Z que as letras gravam (o cenario do quadro seguinte nao pode cobri-las)
                static std::atomic<int> nDiagZ{0};
                
            }
            if (!e.zTeste && !e.zEscrita && e.fbmsk == 0xFFFFFFFFu) continue; // como o GS nativo: nada a desenhar
            if (e.zTeste || e.zEscrita) {
                alvo.comZ = true; alvo.zbp = zbp; alvo.zpsm = zpsm;
                const uint32_t kind = zpsm & 0xFu;
                const double mx = kind == 0u ? 4294967295.0 : kind == 1u ? 16777215.0 : 65535.0;
                const double rg = kind == 0u ? 4294967296.0 : kind == 1u ? 16777216.0 : 65536.0;
                vz = *pv; // V80ij: com o XYOFFSET ja tirado
                for (size_t i = 0; i < vz.size() && i < D.zs.size(); ++i) vz[i].z = float(std::min(std::max(double(D.zs[i]), 0.0), mx) / rg);
                pv = &vz;
                stats().comZ.fetch_add(1, std::memory_order_relaxed);
                if (e.zEscrita) stats().zEscrita.fetch_add(1, std::memory_order_relaxed);
            }
        }
        const std::vector<px21desenho2d::Vertice2D> &V = *pv;
        { // V80io: o alvo e pedido so do tamanho que o desenho cobre (o recorte pode ir alem: SCISSOR_2 do brilho tem 512
          // linhas; o fbp 80 com 512 linhas invadia o fbp 220 e os dois alvos se apagavam: HUD sumia durante o brilho)
            float mx = 0.0f, my = 0.0f;
            for (const auto &v : V) { mx = std::max(mx, v.x); my = std::max(my, v.y); }
            const int32_t bx = int32_t(std::ceil(mx)), by = int32_t(std::ceil(my));
            if (bx > 0 && bx - 1 < e.x1) e.x1 = bx - 1;
            if (by > 0 && by - 1 < e.y1) e.y1 = by - 1;
        }
        // V80hu: desenhar num alvo que ja foi copiado neste comando: a proxima leitura dele copia de novo
        for (size_t c = 0; c < copias.size(); ++c) if (copias[c].fbp == alvo.fbp) { copias.erase(copias.begin() + long(c)); break; }
        d.desenhar(alvo, e.x0, e.y0, e.x1, e.y1, [&](px21gfx::Gravador &placaDev, const px21gfx::Pass &pass) {
            if (D.texAlvo || (D.palAlvo && e.palModo)) e.texelScale = pass.scale; // V80hu; V80kv: textura de render na escala dos alvos (V80ky: a 1x1 zerada fica em 1): copia propria na escala dos alvos (V80jb: o filtro do brilho usa)
            // PX21 V80zzt (cortina da 34_01, usuario 26/12/2026): a soma do brilho filtrava com 18 buscas em CADA ponto da tela, duas vezes por
            // quadro (~1 ms cada na Radeon 610M). A fonte tem 1/4 dos pontos: o mesmo filtro e feito uma vez no tamanho dela, numa imagem
            // propria, e a tela so amplia (1 busca). Vale em qualquer API: um passe a mais, pequeno. PX21_BRILHO_PEQUENO=0 volta.
            if (e.bloom && D.brilhoW && D.brilhoH) {
                static px21gfx::TextureId img = 0; static px21gfx::Gravador *devImg = nullptr; static uint32_t ger = 0, iw = 0, ih = 0;
                if (devImg != &placaDev || ger != placaDev.geracaoEscala() || iw != D.brilhoW || ih != D.brilhoH) { // janela mudou de tamanho: refaz
                    if (img && devImg == &placaDev) placaDev.destroyTexture(img);
                    devImg = &placaDev; ger = placaDev.geracaoEscala(); iw = D.brilhoW; ih = D.brilhoH; img = placaDev.createTarget(iw, ih, px21gfx::Format::RGBA8);
                }
                Estado2D f; f.textura = e.textura; f.texLargura = e.texLargura; f.texAltura = e.texAltura; f.tw = e.tw; f.th = e.th; f.texelScale = e.texelScale;
                f.tfx = 1u; f.tcc = true; f.linear = true; f.clamp = e.clamp; f.bloom = f.bloomSoma = true;
                f.x0 = f.y0 = 0; f.x1 = int32_t(iw) - 1; f.y1 = int32_t(ih) - 1;
                px21gfx::Pass pf = pass; pf.color = img; pf.depth = 0; pf.width = iw; pf.height = ih;
                px21desenho2d::Vertice2D a, b; b.x = float(iw); b.y = float(ih);
                { const auto R = placaDev.real(iw, ih); a.s = 0.5f / R.ex; a.t = 0.5f / R.ey; b.s = b.x + a.s; b.t = b.y + a.t; } // centro com centro: 1 ponto da imagem = 1 ponto da fonte (o desenho conta pelo canto)
                Lote2D filtro; filtro.definirEscala(uint32_t(pass.scale + 0.5f)); filtro.sprite(f, a, b); filtro.enviar(placaDev, pf);
                e.textura = img; e.texLargura = iw; e.texAltura = ih; e.bloom = false; e.linear = true;
            }
            Lote2D lote;
            lote.definirEscala(uint32_t(pass.scale + 0.5f));
            if (tipo == 6u) for (size_t i = 0; i + 1u < V.size(); i += 2u) lote.sprite(e, V[i], V[i + 1u]); // V80hq: V (com Z)
            else lote.tira(e, V.data(), uint32_t(V.size()), gouraud);
            lote.enviar(placaDev, pass);
        });
    }
}

// Estado do GS acompanhado pela lista (A+D na ordem), para o ponto de cada desenho.
struct EstadoLista {
    uint64_t valor[128] = {};
    bool escrito[128] = {};
    // V80le: ultimo valor escrito antes do 'esquecer' (o esquecer apaga o 'escrito' de tudo a cada trabalho da VU1)
    uint64_t sombra[128] = {};
    bool sombraOk[128] = {};
    uint64_t tex0Desenho = 0; // TEX0 + TEX2 (como px21cen2d, V80gv)
    uint64_t tex0Desenho2 = 0; // V80hy: TEX0_2 + TEX2_2 (contexto 2)
    // V80hv: CYCLE da VIF1 (STCYCL) para medir o UNPACK quando WL > CL; continua de uma lista para outra como na VIF
    uint32_t cl = 0, wl = 0;
    bool ciclo = false;
    // V80hw: palavras de dados de um comando da VIF (UNPACK/MPG/STMASK/STROW/STCOL/DIRECT) que continuam no bloco seguinte.
    // A DMA junta etiquetas e dados num fluxo so (ps2_memory.cpp, chainBuf): o bloco seguinte comeca no meio desses dados.
    // Zerado no comeco de cada transferencia (a VIF1 do runtime tambem le cada transferencia separada).
    uint32_t pularPal = 0;
    // V80ic: fila de vertices do GS (o PRIM zera; cada XYZ entra). Conhecida = contada desde um PRIM visto. Teste 001352:
    // as limpezas fbp 80 e o par tbp 2560 sao pacotes 'ref' so com vertices (o PRIM veio no pacote anterior): recusados
    // como 'gif' porque o desenho exigia PRIM no proprio trecho. Com a fila limpa (desenho anterior completo) e seguro.
    bool filaConhecida = false;
    uint32_t vertsFila = 0;
};

// Esquece o estado (trabalho da VU1, comando da VIF desconhecido): os desenhos seguintes so voltam a ser trocados depois que
// a lista reescrever os registros. Seguro: nada e convertido com estado que nao se sabe.
// V80im: IMAGE de 16x16 CT32 em (0,0) (BITBLTBUF/TRXPOS/TRXREG da lista): e uma paleta; guarda os 1024 bytes pelo DBP,
// direto dos dados do EE (o brilho do power-up le a paleta daqui, nunca da VRAM imitada).
// PX21 V80kv: paletas (CT32/CT16/CT16S, 8x2 ou 16x16 em 0,0) enviadas pelo EE, pelo DBP, com os bytes do EE (sem VRAM imitada)
struct PaletaKv { uint32_t psm = 0, w = 0, h = 0; std::shared_ptr<const std::vector<uint8_t>> bytes; };
inline std::mutex &mxPaletasKv() { static std::mutex m; return m; }
inline std::unordered_map<uint32_t, PaletaKv> &paletasKv() { static std::unordered_map<uint32_t, PaletaKv> p; return p; }
inline void esquecer(EstadoLista &L) { // V80ic: + fila; V80le: guarda a sombra antes de apagar
    for (int r = 0; r < 128; ++r) if (L.escrito[r]) { L.sombra[r] = L.valor[r]; L.sombraOk[r] = true; }
    std::memset(L.escrito, 0, sizeof L.escrito); L.filaConhecida = false;
}
// PX21 V80kx (item 6, passo b2: texturas do EE): TODO envio IMAGE (EE -> GS) visto pelo leitor fica guardado pelo DBP com os
// bytes do EE (copia, na ordem da lista). Um desenho 2D cuja textura nao esta no mapa do EE usa o envio que comeca no TBP com o
// mesmo formato e largura (como a V80jp do GS nativo, mas no EE: sem GS, sem VRAM, sem alvo). Paleta pela V80kv.
struct EnvioEe { uint64_t bbb = 0, trxpos = 0, trxreg = 0; std::shared_ptr<const std::vector<uint8_t>> bytes; uint64_t fnv = 0; uint64_t seq = 0; };
// V80la: ordem dos envios e o ultimo envio que tocou cada pagina (para a textura montada de dentro de um envio maior)
inline uint64_t &seqEnviosEe() { static uint64_t s = 0; return s; }
inline std::array<uint64_t, 512> &seqPaginaEe() { static std::array<uint64_t, 512> a{}; return a; }
inline std::mutex &mxEnviosEe() { static std::mutex m; return m; }
inline std::unordered_map<uint32_t, EnvioEe> &enviosEe() { static std::unordered_map<uint32_t, EnvioEe> e; return e; }
inline void envioV80kx(const EstadoLista &L, const uint8_t *m, uint32_t a, uint32_t nloop, uint32_t fim) {
    if (!L.escrito[0x50u] || !L.escrito[0x52u]) return;
    const uint64_t bb = L.valor[0x50u], tr = L.valor[0x52u], tp = L.escrito[0x51u] ? L.valor[0x51u] : 0u;
    const uint32_t dpsm = uint32_t((bb >> 56) & 0x3Fu), w = uint32_t(tr & 0xFFFu), h = uint32_t((tr >> 32) & 0xFFFu);
    const uint32_t bits = dpsm == 0x00u ? 32u : dpsm == 0x13u ? 8u : dpsm == 0x14u ? 4u : (dpsm == 0x02u || dpsm == 0x0Au) ? 16u : 0u;
    if (!bits || !w || !h) return;
    const uint64_t n = (uint64_t(w) * h * bits + 7u) / 8u;
    if (n > (4u << 20) || uint64_t(nloop) * 16u < n || uint64_t(a) + n > fim) return; // so o envio inteiro neste pacote
    EnvioEe E; E.bbb = bb; E.trxpos = tp; E.trxreg = tr;
    { // V80oq: mesmo destino e mesmo conteudo do envio anterior -> mesma copia e mesmo FNV, sem copiar nem recalcular
        const px21hash::Lembrado &M = px21hash::memoDaThread().ver((bb & 0x3F00'3FFF'0000'0000ull) ^ (uint64_t(n) << 14) ^ 0x6B78ull, m + a, size_t(n));
        E.bytes = M.bytes; E.fnv = M.fnv;
        px21lista::viuImagem(a, M.bytes, M.fnv); // V80to: a lista leva esta copia por referencia
    }
    std::lock_guard<std::mutex> lk(mxEnviosEe());
    E.seq = ++seqEnviosEe(); // V80la
    { const uint32_t p0 = uint32_t((bb >> 32) & 0x3FFFu) >> 5, np = uint32_t(n / 8192u) + 2u; // paginas que o envio pode tocar (folga)
      for (uint32_t k = 0; k < np && k < 512u; ++k) seqPaginaEe()[(p0 + k) & 511u] = E.seq; }
    if (enviosEe().size() > px21memoria::entradas(8192u)) enviosEe().clear();
    enviosEe()[uint32_t((bb >> 32) & 0x3FFFu)] = std::move(E);
}
// PX21 V80tv: o mesmo registro para uma imagem que nao passa pela lista (bytes ja copiados, do tamanho exato do envio)
inline void envioProntoV80tv(const EstadoLista &L, const std::shared_ptr<const std::vector<uint8_t>> &b, uint64_t fnv) {
    if (!b || !L.escrito[0x50u] || !L.escrito[0x52u]) return;
    const uint64_t bb = L.valor[0x50u];
    EnvioEe E; E.bbb = bb; E.trxpos = L.escrito[0x51u] ? L.valor[0x51u] : 0u; E.trxreg = L.valor[0x52u]; E.bytes = b; E.fnv = fnv;
    std::lock_guard<std::mutex> lk(mxEnviosEe());
    E.seq = ++seqEnviosEe();
    { const uint32_t p0 = uint32_t((bb >> 32) & 0x3FFFu) >> 5, np = uint32_t(b->size() / 8192u) + 2u;
      for (uint32_t k = 0; k < np && k < 512u; ++k) seqPaginaEe()[(p0 + k) & 511u] = E.seq; }
    if (enviosEe().size() > px21memoria::entradas(8192u)) enviosEe().clear();
    enviosEe()[uint32_t((bb >> 32) & 0x3FFFu)] = std::move(E);
}
// PX21 V80la (item 6, b2 no 2D): TEXTURA DE DENTRO DE UM ENVIO MAIOR (atlas; ex.: T8 256x256 enviado em dbp 13760 dbw 4 e lido
// como T4 64x64 em tbp 13792; testes 100930/154808: alvo 371 'velho', VRAM vazia, V80kv 'sem alvo'). Montada no EE com os bytes
// dos envios guardados (ordem de envio; mais novo por cima), pelo endereco exato do GS (GSMem::PixelBitAddress), nibble a nibble,
// em blocos locais de 256 B (mesma conta da V80kc/km, conferida contra o GS em 262 mil texels). Todo bit lido tem de vir de um
// envio (senao nao serve). Sem GS, sem VRAM, sem alvo. Cache por TEX0 + ultimo envio nas paginas. Coletor: nao registra (imagem
// montada; os envios reais ja foram registrados).
struct BlocoEe { std::array<uint8_t, 256> b{}; std::bitset<512> nib; };
struct TexAtlasEe { uint64_t seq = 0; std::shared_ptr<const px21dois::Textura> t; };
inline void paletaV80kv(const EstadoLista &L, const uint8_t *m, uint32_t a, uint32_t nloop, uint32_t fim) {
    if (!L.escrito[0x50u] || !L.escrito[0x52u]) return;
    const uint64_t bb = L.valor[0x50u], tr = L.valor[0x52u], tp = L.escrito[0x51u] ? L.valor[0x51u] : 0u;
    const uint32_t dpsm = uint32_t((bb >> 56) & 0x3Fu), w = uint32_t(tr & 0xFFFu), h = uint32_t((tr >> 32) & 0xFFFu);
    const uint32_t dx = uint32_t((tp >> 32) & 0x7FFu), dy = uint32_t((tp >> 48) & 0x7FFu);
    if (dx || dy || !((w == 16u && h == 16u) || (w == 8u && h == 2u))) return;
    const uint32_t bpp = dpsm == 0x00u ? 4u : (dpsm == 0x02u || dpsm == 0x0Au) ? 2u : 0u;
    if (!bpp) return;
    const uint32_t n = w * h * bpp;
    if (nloop * 16u < n || a + n > fim) return;
    PaletaKv P; P.psm = dpsm; P.w = w; P.h = h; P.bytes = std::make_shared<const std::vector<uint8_t>>(m + a, m + a + n);
    std::lock_guard<std::mutex> lk(mxPaletasKv());
    if (paletasKv().size() > px21memoria::entradas(4096u)) paletasKv().clear();
    paletasKv()[uint32_t((bb >> 32) & 0x3FFFu)] = std::move(P);
}
// V80ho: o estado do GS continua de uma lista para a outra (o GS real nao zera): um so estado, acompanhado em TODAS as
// transferencias que o EE manda (VIF1 em cadeia ou normal, GIF em cadeia ou normal), na ordem em que sao mandadas.
// Teste 011011: 41.818 blocos recusados por "estado" com o estado comecando do zero em cada lista.
inline EstadoLista &estadoGlobal() { static EstadoLista L; return L; }
// PX21 V80lt: TEX0 da fila de estado (V80lg/lh/lq) = TEX0 + TEX2 (como o GS: o TEX2 troca PSM/CBP/CPSM/CSM/CSA/CLD do TEX0).
// Teste 233455: 16.504 lotes de particulas com TEX0 do EE T8 csa 0 e do GS T4 csa 2/12 (16.524 lotes sem textura = efeitos
// faltando): a fila guardava so o registro TEX0 cru. Indices 10/11 de px21estadomscal::registros() (TEX0_1/TEX0_2).
inline void tex0NaFilaV80lt(const EstadoLista &L, px21estadomscal::Estado &E) {
    for (uint32_t c = 0; c < 2u; ++c) {
        const uint32_t bit = 1u << (10u + c);
        const bool esc = L.escrito[0x06u + c] || L.escrito[0x16u + c], somb = L.sombraOk[0x06u + c] || L.sombraOk[0x16u + c];
        if (!esc && !somb) continue;
        E.v[10u + c] = c ? L.tex0Desenho2 : L.tex0Desenho; E.mask |= bit;
        if (esc) E.fresco |= bit;
    }
    // PX21 V80lv (b2): TEXA (0x3B: alfa das texturas de 16/24 bits) tambem, para o modelo nao precisar do GS
    if (L.escrito[0x3Bu]) { E.texa = L.valor[0x3Bu]; E.texaOk = true; }
    else if (L.sombraOk[0x3Bu]) { E.texa = L.sombra[0x3Bu]; E.texaOk = true; }
}

// PX21 V80uc: aplica os pedidos do envio, na ordem, ao estado que o EE acompanha (antes: percorria as etiquetas da lista na RAM).
inline void aplicarPedidos(uint8_t *m, std::vector<px21fluxo::Item> &itens) {
    if (!runtimeGuardado().load(std::memory_order_relaxed)) return;
    EstadoLista &L = estadoGlobal();
    static constexpr uint64_t kMascaraTex2 = (0x3Full << 20) | (~0ull << 37); // V80tv
    marcasNoPercurso() = 0; idsNoPercurso().clear();
    for (px21fluxo::Item &i : itens) {
        if (i.forma) { // V80tw: desenho que usa o estado deste ponto
            uint64_t v[128]; for (int r = 0; r < 128; ++r) v[r] = L.escrito[r] ? L.valor[r] : L.sombraOk[r] ? L.sombra[r] : 0u;
            const auto f = px21fluxo::completarForma().load(std::memory_order_relaxed);
            if (!f || !f(i, v)) { i.forma.reset(); continue; }
        }
        if (i.particulas) { L.valor[0x00u] = i.v; L.escrito[0x00u] = true; L.filaConhecida = false; continue; } // V80tx: so o PRIM muda
        if (i.grupo) { // V80tw: lotes de modelo pedidos direto (o mesmo que a marca de grupo no pacote: V80lq/V80md)
            {
                px21estadomscal::Estado E; E.entrada = 0; const uint8_t *rg = px21estadomscal::registros();
                for (int k = 0; k < 2 * px21estadomscal::kN; ++k) {
                    const uint32_t r = rg[k];
                    if (L.escrito[r]) { E.v[k] = L.valor[r]; E.mask |= 1u << k; } else if (L.sombraOk[r]) { E.v[k] = L.sombra[r]; E.mask |= 1u << k; }
                }
                tex0NaFilaV80lt(L, E); px21estadomscal::guardarPorGrupo(i.grupo, E);
            }
            uint64_t primGrupo = 0;
            if (px21render::familia5PrimFinalDoGrupo(i.grupo, primGrupo)) { L.valor[0x00u] = primGrupo; L.escrito[0x00u] = true; L.filaConhecida = false; }
            else L.escrito[0x00u] = false;
            continue;
        }
        if (i.imagem()) { // V80tv: envio de textura pedido direto (as mesmas tres leituras do pacote IMAGE)
            if (i.junta) { envioProntoV80tv(L, i.junta, i.v); continue; }
            const uint32_t nl = (i.bytes + 15u) / 16u, fimI = i.img + nl * 16u;
            if (fimI <= kRam) { paletaV80kv(L, m, i.img, nl, fimI); envioV80kx(L, m, i.img, nl, fimI); }
            continue;
        }
        if (i.marca) { const uint32_t id = uint32_t(i.v) & 0xFFFFFFu; px21quadro::marcaVista(id); ++marcasNoPercurso(); idsNoPercurso().push_back(id); continue; }
        if (i.reg == 0x4Cu || i.reg == 0x4Du) alvoVisto(i.v);
        if (i.reg == 0x00u) { L.filaConhecida = true; L.vertsFila = 0; } // PRIM zera a fila de vertices
        L.valor[i.reg & 127u] = i.v; L.escrito[i.reg & 127u] = true;
        if (i.reg == 0x06u) L.tex0Desenho = i.v; // V80tv: como umReg
        else if (i.reg == 0x16u) L.tex0Desenho = (L.tex0Desenho & ~kMascaraTex2) | (i.v & kMascaraTex2);
        else if (i.reg == 0x07u) L.tex0Desenho2 = i.v;
        else if (i.reg == 0x17u) L.tex0Desenho2 = (L.tex0Desenho2 & ~kMascaraTex2) | (i.v & kMascaraTex2);
    }
    static std::atomic<int64_t> proximo{0};
    const int64_t agora = px21relogio::segundos() /* V80oq */;
    int64_t p = proximo.load(std::memory_order_relaxed);
    if (agora >= p && proximo.compare_exchange_strong(p, agora + 10)) {
        Estatisticas &S = stats();
    }
}

} // namespace px21pacotes
