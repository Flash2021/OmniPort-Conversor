// PX21 V80fr/V80fs (etapa 5f, parte 3): LOTES DA FAMILIA 5 MONTADOS NO EE, SEM VU1 - cenario, modelos e 2D do cenario.
//
// Cada parte de objeto termina, na lista, com a etiqueta 'call' (qwc 1, palavras [0 / STCYCL 0x01000404]) cujo QW traz
// UNPACK V4-8 n=2 @0 (0x6E024000; material, qw 0 e 1 da VU1) + MSCAL do preparo, e chama a cadeia fixa da malha (blocos
// 'cnt', ou 'ref' com os dados fora da lista, com sublotes terminados em MSCNT; fim no 'ret'). Antes, na mesma chamada:
// STROW (posicao inteira, somada pela VIF nas posicoes V3-16) e, nos modelos, UNPACK V4-32 +TOPS com as matrizes
// (M em TOP+4, L em TOP+8, C em TOP+12). Laco de cada sublote (rajada 012803, 100% das chamadas):
//   preparo 0100 (D): 3520, depois 37b0     preparo 0110 (E): 3828, depois 2df8 (despacho 1018.z x 8 = 0x130)
//   preparo 0080/0180 (B): 07c8, depois 0bf8 preparo 0140 (A): 03d0, depois 0658
//   preparo 0050 (A): 1ad8, depois 2df8 (despacho 0x70)
// Chaves (padrao: desligadas), cada uma vale para as partes gravadas dentro da chamada da funcao (inclusive chamadas
// aninhadas): PX21_5F_CENARIO (sub_001337F8), PX21_5F_MODELOS (sub_0010DD30), PX21_5F_CENARIO_2D (sub_0019CB40, so as
// partes da familia 5; os quadrilateros DIRECT dele continuam como estao).
//   =1 (direto; precisa de PX21_MODELOS_GPU=1): na saida da chamada mais de fora, o EE monta os lotes exatamente como a
//      VU1 os entregaria ao GS nativo (malha px21_malha_ee.h + STROW; constantes pelo preparo em C++ px21_preparos_f5.h
//      com o P da camera e as matrizes da propria lista; material, alfa, modo, luz e regras como no
//      GeometryProcessor::px21CapturaF5) e troca, NO MESMO LUGAR (32 bytes por 32), o 'call' por 'cnt' com FLUSHA +
//      DIRECT 1 + marcador de grupo (px21_familia5.h). O GS nativo desenha na placa na posicao da lista. Sem VU1.
//      Fica no caminho antigo: parte fora do padrao, preparo/laco fora da tabela, par ainda nao conferido contra a VU1
//      (familia5ParApto) ou lote que o pulo do laco mandaria para a VU1 (familia5AptoSemVu1).
//   =2 (conferencia): monta os mesmos lotes, nao troca nada; a VU1 compara o lote dela com o do EE (familia5ConfereEe).
// V80fu (testes 145236/185643: partes=foraDoPadrao, 0 lotes): o 4o word do QW do 'call' e MSCALF (0x15, nao 0x14) na
//   parte que (re)inicia o programa e NOP (0) nas seguintes, que continuam o mesmo preparo (MSCNT da cadeia vai ao laco
//   'depois' ja no 1o sublote). Agora: MSCAL/MSCALF executa o preparo e guarda o programa; NOP usa o programa guardado
//   (laco 'depois' desde o 1o sublote) com o material da propria parte em qw 0/1. No modo 1, se a parte com MSCALF foi
//   trocada e uma parte NOP seguinte fica na VU1, ela recebe o MSCALF guardado (a VU1 roda o preparo antes dela).
//   As primeiras 20 recusas saem com o motivo ([PX21-5F-EE-V80fu] parte recusada).
// Coletor de texturas: nao muda (texturas e estado do GS seguem pelos mesmos blocos da lista).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_skin_gpu.h" // V80pk
#include <algorithm> // V80ow (std::sort na conferencia)
#include <atomic>
#include <bit> // V80sd
#include "runtime/reescrita/px21_tempo_pc.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "runtime/reescrita/px21_2d_direto.h"
#include "runtime/reescrita/px21_texturas_globais.h" // V80hm
#include "runtime/reescrita/px21_pacotes_ee.h" // V80hn // V80gw: objeto de textura (lerTextura), chaves e copias do 2D direto
#include "runtime/reescrita/px21_familia5.h"
#include "runtime/reescrita/px21_malha_ee.h"
#include "runtime/reescrita/px21_malha_guardada.h" // V81l
#include "runtime/reescrita/px21_preparos_f5.h"

namespace px21cenario {

constexpr uint32_t kRam = (32u << 20) - 1u;
constexpr uint32_t kTop = 0x100u; // TOP da memoria virtual da VU1 no EE (longe de 1008..1022)
// V80nt: contas das partes embutidas na lista montadas pelo leitor da VIF
struct ContasInline { std::atomic<uint64_t> partes{0}, lotes{0}, recusadas{0}, semPreparo{0}; };

inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }
inline void w64(uint8_t *m, uint32_t a, uint64_t v) { std::memcpy(m + (a & kRam & ~7u), &v, 8); }

// V80hk: kResto = partes da familia 5 que nenhuma funcao direta trocou, pegas na lista inteira no inicio do DMA da VIF1.
enum Funcao : int { kCenario = 0, kModelos = 1, kCenario2d = 2, kResto = 3, kFuncoes = 4 };

// 0 = desligado, 1 = direto, 2 = conferencia.
inline int modo(int f) {
    static int v[kFuncoes] = {-1, -1, -1, -1};
    static const bool pronto = [] {
        const char *nomes[kFuncoes] = {"PX21_5F_CENARIO", "PX21_5F_MODELOS", "PX21_5F_CENARIO_2D", "PX21_5F_RESTO" /* V80hk */};
        for (int i = 0; i < kFuncoes; ++i) {
            const char *e = px21jogo::valor(nomes[i]);
            int x = (e && (e[0] == '1' || e[0] == '2')) ? e[0] - '0' : 0;
            v[i] = x;
        }
        return true;
    }();
    (void)pronto;
    return (f >= 0 && f < kFuncoes) ? v[f] : 0;
}
inline bool ligado(int f) { return modo(f) != 0; }
inline bool algumLigado() { return ligado(kCenario) || ligado(kModelos) || ligado(kCenario2d); }

struct Entrada { int funcao; uint32_t ctxp, de, texInicial; px21dois::FotoTextura fotoInicial; }; // V80gw: texInicial = textura em uso (contexto+0x2C) na entrada; V80gx: + foto dela

struct EnvioTex { uint32_t ctxp, cursor, obj; px21dois::FotoTextura foto; }; // V80gx: + foto tirada depois do envio
struct Estado {
    uint32_t P[16] = {};
    bool temP = false;
    Entrada pilha[64];
    int topo = 0;
    std::vector<uint8_t> memVu = std::vector<uint8_t>(16384u, 0u);
    std::atomic<uint64_t> chamadas[kFuncoes] = {}, partes[kFuncoes] = {}, partesTrocadas[kFuncoes] = {}, lotesTrocados[kFuncoes] = {},
        lotesConferencia[kFuncoes] = {};
    std::atomic<uint64_t> foraPadrao{0}, cabecalho{0}, semSaida{0}; // V80nv: naoAptoPc
    unsigned callsOutroPadrao = 0;
    // V80fu: programa que a VU1 tem rodando (ultimo MSCAL/MSCALF de parte visto). As partes com NOP no lugar do MSCAL
    // continuam esse programa (MSCNT da cadeia volta ao laco 'depois'), com as constantes desse preparo.
    struct Programa {
        bool valido = false;
        uint32_t preparo = 0, d3 = 0, m1018[4] = {};
        px21f5prep::EstadoVu vu{};
    } prog;
    bool vu1SemPreparo = false; // =1: o MSCAL da ultima parte com preparo foi trocado (a VU1 nao rodou o preparo)
    std::atomic<uint64_t> nopTrocadas{0}, rearmadas{0};
    unsigned recusasLog = 0;
    std::atomic<uint64_t> foraPorPreparo[0x800] = {}; // V80gc: preparoForaDaTabela por preparo (indice = preparo / 8)
    std::chrono::steady_clock::time_point proximo = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    // V80gw: envios de textura anotados durante as chamadas (limpo quando a chamada mais de fora comeca)
    std::vector<EnvioTex> envios;
    std::atomic<uint64_t> texLeitura{0};
    std::atomic<uint64_t> texIlegivel[8] = {};
    std::unordered_map<uint32_t, px21dois::ImagemLembrada> lembradas; // V80hb: ultima imagem lida de cada objeto (so EE)
    std::atomic<uint64_t> texAlvo{0};
    
    // V80hl: ultima textura enviada para cada lugar/formato (TEX0 sem TCC/TFX), de QUALQUER envio (todas as funcoes). As
    // partes do resto (V80hk) nao tem contexto/cursor anotado; o renderizador escolhe nelas pelo TEX0 do desenho.
    uint32_t objAnterior = 0;
    struct UltimoEnvio { uint32_t obj = 0; uint64_t serial = 0; };
    std::unordered_map<uint32_t, UltimoEnvio> ultimoEnvio; uint64_t serialEnvio = 0; // V80tw: textura em uso por contexto
    // V80ow (etapa 17): a geracao (V80hm) mora junto da textura (antes um 2o mapa porTex0Ger, sempre gravado/limpo junto):
    // a publicacao percorria ~4.000 lugares fazendo uma busca no 2o mapa para cada um.
    struct LugarTex0 { std::shared_ptr<const px21dois::Textura> t; uint64_t ger = 0; };
    std::unordered_map<uint64_t, LugarTex0> porTex0;
    std::unordered_map<uint32_t, std::shared_ptr<const px21dois::Textura>> porObjeto; // ultima leitura de cada objeto
    std::unordered_map<uint32_t, px21dois::FotoTextura> fotoPorObjeto; // foto da ultima leitura de cada objeto
    std::unordered_set<uint64_t> ambiguasNaLista; // V80hm: lugares (chave px21texglob) com 2 texturas diferentes desde a ultima lista
    std::atomic<uint64_t> publicacoes{0};
    uint64_t geracaoLista = 1;                              // V80hm: numero da lista (sobe a cada publicacao)
    // V80hm: lista em que o lugar foi enviado por ultimo -> porTex0[..].ger (V80ow)
               // V80ow: publicacoes que reaproveitaram o mapa anterior
    // V80ow (etapa 17): publicacao pela DIFERENCA. Sem paleta a chave do mapa (chaveDeTex0) ignora os bits da CLUT, entao dois
    // lugares podem cair na mesma chave e so a ordem do percurso decidiria. contaKOw conta lugares por chave: sem nenhuma chave
    // repetida (colisoesOw == 0) o mapa nao depende da ordem e basta olhar os lugares que podem ter mudado: gravados nesta
    // geracao, os da geracao G-2 (expiram agora) e as chaves ambiguas desta lista e da anterior. Com colisao ou depois de
    // limpar: percurso completo, como antes.
    std::unordered_map<uint64_t, uint32_t> contaKOw;        // chave do mapa -> lugares do porTex0 com ela
    std::unordered_map<uint64_t, uint64_t> kParaKkOw;       // chave do mapa -> lugar (valido sem colisao)
    uint64_t colisoesOw = 0;
    std::vector<uint64_t> tocadasOw[3];                     // lugares gravados por geracao (indice = geracao % 3)
    std::unordered_set<uint64_t> ambAntOw;                  // ambiguas usadas na publicacao anterior
    bool cheioOw = true;                                    // proxima publicacao pelo percurso completo
    std::atomic<uint64_t> conferidasDeltaOw{0}, divergDeltaOw{0};
    // V80ow: candidatas do resto pela diferenca (mesma regra: sem colisao a ordem nao conta; o renderizador so escolhe pela
    // chave do bateTex e, na mesma chave, o maior indice). candVivoOw = uma por lugar; so os lugares mudados sao trocados.
    std::vector<std::shared_ptr<const px21dois::Textura>> candVivoOw;
    std::unordered_map<uint64_t, uint32_t> candIdxOw;       // lugar -> indice em candVivoOw
    std::vector<uint64_t> candMudOw;                        // lugares novos ou com outra textura desde a ultima publicacao
              // V80pd: limpezas do mapa por idade (antes: apagado inteiro)
    bool candCheioOw = true;                                // proxima publicacao pelo percurso (e refaz candVivoOw)
    std::atomic<uint64_t> candConfOw{0}, candDivergOw{0};
    // V80ov (8k): o que mudou no mapa por TEX0 desde a ultima publicacao (para nao percorrer as ~3.000 entradas sem precisar)
    bool mudouMapaOv = true, mudouCandsOv = true, ambAnteriorOv = false;
    std::unordered_map<uint64_t, uint32_t> cntGerOv;        // geracao -> quantas entradas tem essa geracao agora
    std::atomic<uint64_t> restoComCands{0};
    std::shared_ptr<const px21dois::Candidatas> candsResto; std::vector<uint8_t> candSujoV81r; // V81r: blocos mudados desde a ultima publicacao
    
    // V80hi (item 5, sombra): quem chama a sub_0015F198 (acrescenta a chamada da cadeia do modelo) FORA das funcoes ja
    // diretas: endereco de retorno -> vezes. A sombra (familia 5, textura 128x128 da placa) vem de um desses chamadores.
    std::unordered_map<uint32_t, uint64_t> chamadoresFora; // V80hd: lotes de textura comum sem imagem mandados ao alvo na placa // V80hc: imagens guardadas no proprio envio (inclusive no carregamento) // V80hb: lotes cuja textura e imagem feita na placa (0x19DA50)
    std::atomic<uint32_t> ultimaVtbl{0}; // V80ha: vtbl do ultimo objeto recusado por classe (para achar outra classe) // V80gx: objeto ilegivel pelo codigo da lerTextura (3 vtbl, 4 imagem, 5 paleta, 6 formato)
};
inline Estado &estado() { static Estado e; return e; }


// V80hl: mascara do TEX0 que o renderizador compara (bateTex): TBP, TBW, PSM, TW, TH e, com paleta, CBP/CPSM/CSM/CSA.
constexpr uint64_t kMascaraChaveTex0 = 0x3FFFFFFFFull | (((1ull << 24) - 1ull) << 37);
// V80ov (8k): grava um lugar no mapa por TEX0 (as duas gravacoes do registrarNoMapa) anotando se o conjunto publicado muda:
// textura nova/diferente no lugar, lugar novo, ou lugar que estava fora (geracao velha) e volta. A contagem por geracao diz se
// alguma entrada expira na proxima publicacao. Resultado do mapa igual ao de antes.
inline void gravarPorTex0Ov(Estado &e, uint64_t kk, const std::shared_ptr<const px21dois::Textura> &t) {
    const uint64_t G = e.geracaoLista;
    auto itT = e.porTex0.find(kk); // V80ow: uma busca so (textura + geracao juntas)
    if (e.candMudOw.size() > 65536u) { e.candMudOw.clear(); e.candCheioOw = true; } // V80ow: sem publicacao das candidatas (resto desligado)
    if (e.tocadasOw[G % 3u].size() > 65536u) { for (auto &v : e.tocadasOw) v.clear(); e.cheioOw = true; } // V80ow: mapa global desligado
    ++e.cntGerOv[G];
    if (itT == e.porTex0.end()) {
        e.porTex0.emplace(kk, Estado::LugarTex0{t, G}); e.mudouMapaOv = true; e.mudouCandsOv = true; e.candMudOw.push_back(kk);
        const uint64_t k = px21texglob::chaveDeTex0(kk); // V80ow: a chave so usa bits de dentro da mascara do lugar
        if (++e.contaKOw[k] == 2u) ++e.colisoesOw;
        e.kParaKkOw[k] = kk;
        e.tocadasOw[G % 3u].push_back(kk);
        return;
    }
    Estado::LugarTex0 &L = itT->second;
    if (L.ger != G) e.tocadasOw[G % 3u].push_back(kk); // V80ow
    if (L.t != t) { e.mudouMapaOv = true; e.mudouCandsOv = true; L.t = t; e.candMudOw.push_back(kk); } // V80ow
    if (L.ger + 1u < G) e.mudouMapaOv = true; // estava fora da publicacao e volta
    auto c = e.cntGerOv.find(L.ger);
    if (c != e.cntGerOv.end() && --c->second == 0u) e.cntGerOv.erase(c);
    L.ger = G;
}
// V80hl: le a textura do objeto (com a foto do lugar na VRAM tirada agora, logo depois do envio) e guarda por TEX0. So rele
// quando o objeto mudou de lugar/formato (foto diferente da ultima leitura dele).
inline void registrarNoMapa(const uint8_t *rdram, uint32_t obj) {
    Estado &e = estado();
    const px21dois::FotoTextura foto = px21dois::fotoTextura(rdram, obj);
    if (!foto.ok) return;
    // PX21 V81m: a mesma textura, com os mesmos campos, ja conferida NESTA lista: so reafirma o lugar (paleta e copia ja foram olhadas; a paleta
    // sempre foi comparada uma vez por envio, V80tm). PX21_CONTAS_REPETIDAS=1 volta a refazer tudo.
    struct VistaV81m { px21dois::FotoTextura f; std::shared_ptr<const px21dois::Textura> t; uint64_t ger = ~0ull; };
    static thread_local std::unordered_map<uint32_t, VistaV81m> vistasV81m; VistaV81m *vistaV81m = nullptr;
    {
        if (vistasV81m.size() > 8192u) vistasV81m.clear();
        VistaV81m &v = vistasV81m[obj]; vistaV81m = &v;
        if (v.t && v.ger == e.geracaoLista && v.f.tex0 == foto.tex0 && v.f.bitbltbuf == foto.bitbltbuf && v.f.palAlta == foto.palAlta && v.f.byte0D == foto.byte0D && v.f.palBitbltbuf == foto.palBitbltbuf) {
            const uint64_t kk = v.t->tex0 & kMascaraChaveTex0; const auto itA = e.porTex0.find(kk);
            if (itA != e.porTex0.end() && itA->second.t && itA->second.t != v.t && (itA->second.t->fnvTex != v.t->fnvTex || itA->second.t->fnvPal != v.t->fnvPal)) e.ambiguasNaLista.insert(px21texglob::chaveDeTex0(v.t->tex0));
            gravarPorTex0Ov(e, kk, v.t); return;
        }
    }
    auto itO = e.porObjeto.find(obj);
    auto itF = e.fotoPorObjeto.find(obj);
    if (itO != e.porObjeto.end() && itO->second && itF != e.fotoPorObjeto.end()) {
        const px21dois::FotoTextura &f0 = itF->second;
        // PX21 V80sv (letras do menu/dialogo sumidas na sala do chefe, teste do usuario 07/12 081646): a textura so era RELIDA quando
        // o objeto mudava de lugar/formato. Paleta com o MESMO lugar e conteudo novo (o jogo reescreve as cores/alfa da paleta da
        // fonte) ficava com a assinatura velha: o PC desenhava com a paleta antiga. Agora a paleta (pequena: 64 bytes a 1 KB) e
        // conferida pelo conteudo a cada envio; mudou -> rele o objeto. PX21_PALETA_VIVA=0 volta ao antigo.
        bool palMudou = false;
        if (itO->second->palObj && itO->second->palBytes && itO->second->palBytes <= 4096u) {
            palMudou = px21dois::cacheChaves().chave(rdram, itO->second->palDados, itO->second->palBytes) != itO->second->fnvPal;
            if (palMudou) { static std::atomic<uint32_t> nPal{0}; nPal . fetch_add ( 1 , std :: memory_order_relaxed ); 
                }
        }
        // PX21 V80sw (usuario 07/12/2026: "as letras somem depois que saimos da primeira fase e mudamos para outra"; repeticao da sala
        // do chefe: os 2 objetos da fonte SEM copia propria, copiaImg/copiaPal = 0). A thread de desenho, quando a textura nao esta na
        // placa, rele a RAM e confere a assinatura; se nao bate (fase nova carregou outra coisa por cima ou o cache da placa a
        // descartou e a memoria ja mudou), PULA o desenho e pede "esquecer" a marca. So que aqui o "reafirma" continuava devolvendo
        // o MESMO objeto Textura antigo (sem copia e com a assinatura velha) para sempre: a fonte falhava em todo quadro dali em
        // diante. Agora: pedidos de esquecer aplicados aqui tambem; textura sem copia propria cuja marca foi esquecida -> relida
        // (assinatura nova + copia dos bytes). PX21_RELER_ESQUECIDA=0 volta ao antigo.
        bool esquecida = false;
        if (!itO->second->copiaImg) {
            px21dois::Conhecidas &C0 = px21dois::conhecidas();
            if (C0.temPedido.load(std::memory_order_acquire)) {
                std::lock_guard<std::mutex> lk0(C0.mx);
                for (uint64_t mk : C0.esquecer) C0.ee.erase(mk);
                C0.esquecer.clear();
                C0.temPedido.store(false, std::memory_order_relaxed);
            }
            esquecida = !C0.ee.count(px21dois::marcaTextura(*itO->second));
            if (esquecida) { static std::atomic<uint32_t> nEsq{0}; nEsq . fetch_add ( 1 , std :: memory_order_relaxed ); 
                }
        }
        if (!palMudou && !esquecida && f0.tex0 == foto.tex0 && f0.bitbltbuf == foto.bitbltbuf && f0.palAlta == foto.palAlta && f0.byte0D == foto.byte0D &&
            f0.palBitbltbuf == foto.palBitbltbuf) {
            const uint64_t kk = itO->second->tex0 & kMascaraChaveTex0;
            auto itA = e.porTex0.find(kk); // V80hm: outro objeto no mesmo lugar desde a ultima lista -> ambiguo
            if (itA != e.porTex0.end() && itA->second.t && itA->second.t != itO->second &&
                (itA->second.t->fnvTex != itO->second->fnvTex || itA->second.t->fnvPal != itO->second->fnvPal))
                e.ambiguasNaLista.insert(px21texglob::chaveDeTex0(itO->second->tex0));
            if (vistaV81m) { vistaV81m->f = foto; vistaV81m->t = itO->second; vistaV81m->ger = e.geracaoLista; } // V81m
            gravarPorTex0Ov(e, kk, itO->second); // mesmo lugar e formato: so reafirma (sem reler); V80hm geracao; V80ov
            return;
        }
    }
    auto t = std::make_shared<px21dois::Textura>();
    auto itL = e.lembradas.find(obj);
    if (px21dois::lerTextura(rdram, obj, *t, &foto, itL != e.lembradas.end() ? &itL->second : nullptr) >= 0) return;
    t->fnvTex = px21dois::chaveImagem(rdram, *t);
    if (t->palObj) t->fnvPal = px21dois::cacheChaves().chave(rdram, t->palDados, t->palBytes);
    px21dois::Conhecidas &C = px21dois::conhecidas();
    // PX21 V80sx (letras sumidas depois de trocar de fase): objeto novo com marca ja "conhecida" ficava SEM copia propria. Quando a placa
    // descartava a textura (limite do cache) e a RAM daquele lugar ja tinha mudado, a placa nao conseguia recriar: o desenho era pulado
    // em silencio, e a fonte (enviada uma vez so) nunca mais aparecia. Agora todo objeto novo guarda copia dos bytes (custo so na criacao,
    // que e rara: o "reafirma" reaproveita o objeto). PX21_COPIA_SEMPRE=0 volta ao antigo.
    
        t->copiaImg = px21dois::copiaImagem(rdram, *t);
        if (t->palObj) t->copiaPal = px21dois::copiar(rdram, t->palDados, t->palBytes);
        C.ee.insert(px21dois::marcaTextura(*t));
    
    // PX21 V80pd (ceu roxo liso / chao transparente por 1-2 quadros): o mapa era APAGADO INTEIRO ao passar de 4.096 lugares (a cada
    // ~10 s na luta; os efeitos criam lugares novos). Na lista seguinte as candidatas so tinham as texturas enviadas depois da limpeza:
    // dezenas de lotes do cenario (ceu, chao, arvores) ficavam sem textura do EE e saiam com a de reserva (teste 165102, PX21_TEX_PISCA:
    // 36/28/45/28 lotes de uma vez, sempre logo depois de 3.955 -> 2.027 lugares). Agora saem so os lugares sem envio ha mais de 600
    // listas (no PS2 ja foram sobrescritos); se ainda passar de 3/4, os mais velhos ate a metade. Limpeza total so se nada disso bastar.
    if (e.porTex0.size() > 4096u) {
        const uint64_t Gp = e.geracaoLista;
        const auto apagarAntes = [&e](uint64_t corte) {
            for (auto it = e.porTex0.begin(); it != e.porTex0.end();) { if (it->second.ger < corte) it = e.porTex0.erase(it); else ++it; }
        };
        apagarAntes(Gp > 600u ? Gp - 600u : 0u);
        if (e.porTex0.size() > 3072u) {
            std::vector<uint64_t> gs; gs.reserve(e.porTex0.size());
            for (const auto &p : e.porTex0) gs.push_back(p.second.ger);
            std::nth_element(gs.begin(), gs.begin() + gs.size() / 2u, gs.end());
            apagarAntes(gs[gs.size() / 2u]);
            if (e.porTex0.size() > 3072u) e.porTex0.clear(); // todos da mesma idade: como antes
        }
        
        // contas da publicacao pela diferenca refeitas com o que ficou (o mesmo estado que o mapa teria se so esses existissem)
        e.cntGerOv.clear(); e.contaKOw.clear(); e.kParaKkOw.clear(); e.colisoesOw = 0;
        for (const auto &p : e.porTex0) {
            ++e.cntGerOv[p.second.ger];
            const uint64_t k = px21texglob::chaveDeTex0(p.first);
            if (++e.contaKOw[k] == 2u) ++e.colisoesOw;
            e.kParaKkOw[k] = p.first;
        }
        e.mudouMapaOv = e.mudouCandsOv = true;
        for (auto &v : e.tocadasOw) v.clear(); e.cheioOw = true;
        e.candMudOw.clear(); e.candCheioOw = true;
    } // V80ov/V80ow/V80pd
    if (e.porObjeto.size() > px21memoria::entradas(8192u)) { e.porObjeto.clear(); e.fotoPorObjeto.clear(); }
    std::shared_ptr<const px21dois::Textura> tc = t;
    { // V80hm: outra textura ja estava neste lugar desde a ultima lista -> ambiguo
        auto itA = e.porTex0.find(t->tex0 & kMascaraChaveTex0);
        if (itA != e.porTex0.end() && itA->second.t && (itA->second.t->fnvTex != t->fnvTex || itA->second.t->fnvPal != t->fnvPal))
            e.ambiguasNaLista.insert(px21texglob::chaveDeTex0(t->tex0));
    }
    gravarPorTex0Ov(e, t->tex0 & kMascaraChaveTex0, tc); // V80hm geracao; V80ov
    if (vistaV81m) { vistaV81m->f = foto; vistaV81m->t = tc; vistaV81m->ger = e.geracaoLista; } // V81m
    e.porObjeto[obj] = tc;
    e.fotoPorObjeto[obj] = foto;
    
}

// V80gw: chamado na entrada da sub_00199A68 (envio de textura). So anota dentro das funcoes ligadas.
inline void envioTextura(const uint8_t *rdram, uint32_t objeto, uint32_t contexto) {
    Estado &e = estado();
    // V80hc: em QUALQUER envio (tambem fora das funcoes dos modelos, ex.: no carregamento da fase) guarda a imagem do objeto
    // na primeira vez que ela esta na RAM. Depois o jogo zera o endereco e a imagem so fica na VRAM; sem isto, as partes
    // com essas texturas ficavam no caminho antigo (V80hb: "recuperada da ultima leitura" = 0).
    {
        const uint32_t obj = objeto & kRam & ~3u;
        auto it = e.lembradas.find(obj);
        if (obj && (it == e.lembradas.end() || !it->second.img)) {
            px21dois::Textura t;
            if (px21dois::lerTextura(rdram, obj, t) < 0) {
                if (e.lembradas.size() > px21memoria::entradas(8192u)) e.lembradas.clear();
                px21dois::ImagemLembrada &L = e.lembradas[obj];
                L.trxreg = t.trxreg; L.bitbltbuf = t.bitbltbuf; L.fnv = px21dois::chaveImagem(rdram, t);
                L.img = t.juntada ? t.juntada : px21dois::copiaImagem(rdram, t);
                
            }
        }
    }
    { // V80hl: o envio anterior (de qualquer funcao) ja terminou: grava a textura dele no mapa por TEX0
        const uint32_t ant = e.objAnterior;
        e.objAnterior = objeto & kRam & ~3u;
        if (ant) registrarNoMapa(rdram, ant);
    }
    e.ultimoEnvio[contexto & kRam & ~3u] = {objeto & kRam & ~3u, ++e.serialEnvio}; // V80tw
    if (e.topo <= 0 || e.envios.size() >= 65536u) return;
    const uint32_t c = contexto & kRam & ~3u;
    // V80gx: o envio anterior ja terminou (o deste ainda nao comecou): foto do lugar dele na VRAM antes de algum ser reciclado
    if (!e.envios.empty() && !e.envios.back().foto.ok) e.envios.back().foto = px21dois::fotoTextura(rdram, e.envios.back().obj);
    e.envios.push_back({c, r32(rdram, c + 0x60u), objeto & kRam & ~3u, {}});
}

// V80fu: motivo das primeiras 20 recusas (para achar o formato quando tudo cai em foraDoPadrao).
inline void recusa(const uint8_t *rdram, uint32_t tagCall, const char *motivo) {
    Estado &e = estado();
    if (e.recusasLog >= 20u) return;
    ++e.recusasLog;
}

// sub_001A0878 em 0x1A0908: P (4 QW) ja gravada na lista em enderecoP.
inline void camera(const uint8_t *rdram, uint32_t enderecoP) {
    Estado &e = estado();
    for (uint32_t i = 0; i < 16u; ++i) e.P[i] = r32(rdram, enderecoP + 4u * i);
    e.temP = true;
}

// V80hi: entrada da sub_0015F198 (so diagnostico): anota o chamador quando nao esta dentro de uma funcao ja direta.
inline void chamadaCadeiaModelo(uint32_t ra) {
    Estado &e = estado();
    if (e.topo > 0) return;
    if (e.chamadoresFora.size() < 256u) ++e.chamadoresFora[ra & kRam];
}

// Entrada de uma das funcoes (a1 = contexto; cursor em +0x60).
inline void entrada(const uint8_t *rdram, uint32_t contexto, int funcao) {
    Estado &e = estado();
    e.chamadas[funcao].fetch_add(1, std::memory_order_relaxed);
    const uint32_t ctxp = contexto & kRam & ~3u;
    const uint32_t cur = r32(rdram, ctxp + 0x60u);
    if (e.topo >= 64) { e.topo = 0;  }
    if (e.topo == 0) e.envios.clear(); // V80gw
    const uint32_t texIni = r32(rdram, ctxp + 0x2Cu) & kRam & ~3u;
    if (!e.envios.empty() && !e.envios.back().foto.ok) // V80gx: envio anterior ja terminou
        e.envios.back().foto = px21dois::fotoTextura(rdram, e.envios.back().obj);
    e.pilha[e.topo++] = {funcao, ctxp, ((cur & 15u) || !cur || cur >= (32u << 20)) ? 0u : cur, texIni,
                         px21dois::fotoTextura(rdram, texIni)}; // V80gx
}

// Laco de cada sublote pelo preparo (k = indice do sublote na cadeia). 0 = fora da tabela.
inline uint32_t laco(uint32_t preparo, uint32_t k) {
    switch (preparo) {
    case 0x0100u: return k ? 0x37b0u : 0x3520u;
    case 0x0110u: return k ? 0x2df8u : 0x3828u;
    case 0x0080u: case 0x0180u: return k ? 0x0bf8u : 0x07c8u;
    case 0x0140u: return k ? 0x0658u : 0x03d0u;
    case 0x0050u: return k ? 0x2df8u : 0x1ad8u;
    // V80hl: 0040 (preparacao 1708 em C++ desde a V80fj; variantes 0040/17c0 e 0040/19c8 e os dois pares ja aprovados no
    // arquivo da V80he). Faltava esta linha: 2.974 partes da sombra por sessao ficavam na VU1 (teste 165828).
    case 0x0040u: return k ? 0x19c8u : 0x17c0u;
    // PX21 V80om (8i, VU1 fora): 00c0 (preparo 1d88, tipo D: P x 1/16, 1018.z = 28) -> laco 1dc8; os seguintes pelo despachante 1fd0
    // (1018.z x 8 = 00e0 -> 1a00 -> 1dc8). O laco e o mesmo do par 1dc8/00e0 ja conferido 1000x contra a VU1. Gravacao longa do
    // usuario (teste 193940): 65.906 partes ficavam fora ("preparo fora da tabela: 00c0") e, sem a VU1, sem desenho.
    case 0x00c0u: return k ? 0x1fd0u : 0x1dc8u;
    // PX21 V80zzk (usuario 26/12/2026: "em certos pontos fica invisivel certas partes, quando mudo de ponto elas aparecem", 51_04): o jogo soma 2
    // ao numero do programa quando a peca chega perto da camera (sub_001337F8 0x13398c), e o par de 00c0 e 00d0. Microcodigo: 00d0 -> 19f0 ->
    // 37c8 (preparacao ja em C++) -> laco 3828, o do 0110, com a marca 0 (dois lados); os seguintes pelo despachante (00f0 -> 1a10 -> 3828).
    // Faltava so esta linha: a peca inteira era pulada. Conferido tambem nas fases 05, 15 e 52. PX21_PERTO_00D0=0 volta ao defeito.
    case 0x00d0u: { return (k ? 0x2df8u : 0x3828u) ; }
    // V80zzk: 0000/0010 rodam a mesma preparacao e o mesmo laco de 0040/0050; 01c0/01d0, a preparacao de 0140/0150 (V80ea/V80eq). Nunca
    // vistos em partidas; ficam prontos para nenhuma peca sumir.
    case 0x0000u: return k ? 0x19c8u : 0x17c0u;
    case 0x0010u: return k ? 0x2df8u : 0x1ad8u;
    case 0x01c0u: return k ? 0x0658u : 0x0308u;
    case 0x01d0u: return k ? 0x2df8u : 0x0cc8u;
    // V80gq: 0150 (preparacao 0cd8 em C++, conferida bit a bit desde a V80fj; E em 0d80 -> 1o sublote no laco 0d90; os
    // seguintes voltam pelo despachante 2df8 com destino 1018.z x 8 = 46 x 8 = 0x170). Faltava so esta linha: 4723 partes por
    // sessao ficavam na VU1 (teste 151921). Seguro: so vai direto o par ja conferido 1000x contra a VU1 (familia5ParApto).
    case 0x0150u: return k ? 0x2df8u : 0x0d90u;
    case 0x0090u: case 0x0190u: return k ? 0x2df8u : 0x11a8u; // V80fy: tipo C (luz 1), despacho 1018.z x 8 (0x0b0 / 0x1b0)
    case 0x0200u: { // V80gc: reflexo (preparacao 3120 -> laco 3210; depois fim JR 34c8 -> 1018.z x 8 = 0x220 -> 3210). PX21_F5_REFLEXO=1
        // V80gr: padrao LIGADO (usuario, 14/11: conferido 1000/0; a borda branca nao era dele). PX21_F5_REFLEXO=0 desliga.
        return (k ? 0x34c8u : 0x3210u) ;
    }
    case 0x0210u: { // V80hf (item 2 da 5f): reflexo 2e10 (vi1=70) -> laco 2f00; os seguintes pelo despachante 2df8 (1018.z x 8).
        // A preparacao ja estava em C++ (V80gc, igual a do 0200 trocando registradores: eixos em vf1/vf2) e o laco 2f00 ja tinha
        // variante e shader (V80cx). Faltava esta linha: ~145 partes por sessao ficavam na VU1 ("preparos fora da tabela: 0210").
        // Seguro: so vai direto o par conferido 1000x contra a VU1 (familia5ParApto). PX21_F5_REFLEXO=0 desliga junto com o 0200.
        return (k ? 0x2df8u : 0x2f00u) ;
    }
    default: return 0u;
    }
}

// Sublotes da cadeia chamada (blocos 'cnt' e 'ref' com cabecalho de malha, ate a primeira outra etiqueta).
inline bool lerCadeiaInteira(const uint8_t *rdram, uint32_t c, std::vector<px21malha::Sublote> &todos) { // V81l: o caminho que converte sempre
    thread_local std::vector<px21malha::Sublote> subs; subs.clear(); // V80pg: reaproveitados por thread (sem malloc por chamada)
    thread_local std::vector<uint8_t> tmp; tmp.clear();
    todos.clear();
    for (int j = 0; j < 256; ++j) {
        const uint32_t clo = r32(rdram, c), cid = (clo >> 28) & 7u, cq = clo & 0xFFFFu, ca = r32(rdram, c + 4u) & kRam & ~15u;
        if (cid == 1u) {
            if (c + 16u + cq * 16u > kRam + 1u || !px21malha::lerBloco(rdram + c, size_t(kRam + 1u - c), subs)) return false;
            for (auto &s : subs) { // V80pk: origem na RAM (os dados estao logo depois da etiqueta)
                if (s.ofsPos != ~0u) s.ramPos = c + s.ofsPos;
                if (s.ofsAtr != ~0u) s.ramAtr = c + s.ofsAtr;
            }
            c += 16u + cq * 16u;
        } else if (cid == 3u) {
            if (!cq || ca + cq * 16u > kRam + 1u) return false;
            tmp.assign(16u + size_t(cq) * 16u, 0u);
            std::memcpy(tmp.data(), rdram + c, 16u);
            std::memcpy(tmp.data() + 16u, rdram + ca, size_t(cq) * 16u);
            const uint32_t cntLo = cq | 0x10000000u;
            std::memcpy(tmp.data(), &cntLo, 4u);
            if (!px21malha::lerBloco(tmp.data(), tmp.size(), subs)) return false;
            for (auto &s : subs) { // V80pk: origem na RAM (dados em ca; no tmp depois dos 16 B da etiqueta)
                if (s.ofsPos != ~0u && s.ofsPos >= 16u) s.ramPos = ca + s.ofsPos - 16u;
                if (s.ofsAtr != ~0u && s.ofsAtr >= 16u) s.ramAtr = ca + s.ofsAtr - 16u;
            }
            c += 16u;
        } else {
            return cid == 6u && !todos.empty(); // ret
        }
        // V80pl (passo 2): no modo GPU os vertices deformados vem da formula (a CPU nao deforma mais)
            for (auto &s : subs) if (s.ramPos != ~0u && !s.posInteira && !(px21skingpu::placa() && s.ramAtr != ~0u && px21skingpu::prepararPlaca(rdram, s.ramPos, s.ramAtr, s.vertices, s.crus.escrever(), s.skin)) // V80ti: pose fixa + ossos (deformado no shader)
                                     && px21skingpu::substituir(rdram, s.ramPos, s.ramAtr == ~0u ? 0u : s.ramAtr, s.vertices, s.crus.escrever())
                                     && false) // V80sd (diagnostico): rastro trocado pela formula
                ;
        for (auto &s : subs) todos.push_back(std::move(s));
    }
    return false;
}

// PX21 V81l: a malha convertida fica guardada (px21_malha_guardada.h); os diagnosticos antigos continuam no caminho inteiro
inline bool lerCadeia(const uint8_t *rdram, uint32_t c, std::vector<px21malha::Sublote> &todos, const uint32_t *row = nullptr) { // V81r: row
    const int r = px21guardada::ler(rdram, c, todos, row); if (r < 0) return lerCadeiaInteira(rdram, c, todos);
    return r > 0;
}

// PX21 V80nt: o laco dos sublotes do montarParte separado (o mesmo codigo), para o leitor da VIF montar as partes embutidas na
// lista (montarParteInline) com a memoria da VU1 que ele mantem. rdram == nullptr: sem a lista na RAM (so contas, sem recusa).
inline bool montarSublotes(const uint8_t *rdram, uint32_t tagCall, uint32_t preparo, uint32_t kBase, const px21f5prep::EstadoVu &vu,
                           const uint32_t m1018[4], const int32_t mat0[4], const int32_t mat1[4], const uint8_t *mem,
                           std::vector<px21malha::Sublote> &todos, const uint32_t row[3], bool temRow, bool direto,
                           std::vector<px21render::Familia5Lote> &out) {
    Estado &e = estado();
    auto recusa = [&](const uint8_t *rd, uint32_t tc, const char *m) { if (rd) px21cenario::recusa(rd, tc, m); };
    out.reserve(out.size() + todos.size()); // V81l: um pedido de memoria so
    static thread_local px21render::Familia5Lote modeloV81m; bool temModeloV81m = false; uint32_t entModeloV81m = 0; // V81m
    for (uint32_t k = 0; k < todos.size(); ++k) {
        px21malha::Sublote &s = todos[k];
        if (s.mscal != 0xFFFFFFFFu || (s.posInteira && !temRow)) { recusa(rdram, tagCall, s.mscal != 0xFFFFFFFFu ? "sublote com mscal" : "sem strow"); e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return false; }
        const uint32_t ent = laco(preparo, k + kBase);
        // PX21 V81m: os pedacos de uma peca usam o mesmo programa, matrizes, luz e material: as contas saem uma vez (modelo) e os seguintes copiam.
        // Antes: refeitas em cada pedaco, como o chip do PS2 fazia. PX21_CONTAS_REPETIDAS=1 volta; PX21_MALHA_CONFERIR=1 refaz e compara.
        const bool igualV81m = temModeloV81m && ent == entModeloV81m && s.posInteira == modeloV81m.posInteira && s.atributoCor != modeloV81m.iluminado;
        const bool repeteV81m = igualV81m ;
        // PX21 V81r: o lote nasce direto na lista de saida (antes: zerado, preenchido por cima e movido: 616 bytes tres vezes por peca)
        if (repeteV81m) out.push_back(modeloV81m); else out.emplace_back();
        struct Sobra { std::vector<px21render::Familia5Lote> &o; bool fica = false; ~Sobra() { if (!fica) o.pop_back(); } } sobraV81r{out}; // recusado: sai da lista
        px21render::Familia5Lote &l = out.back(); if (!repeteV81m) {
        // V80gc: luzOk depois da variante (antes era calculado com o lote vazio, luzModo sempre 0); luz 3 = reflexo do 0200
        const bool varOk = px21render::familia5Variante(preparo, ent, l);
        const bool luzOk = l.luzModo == 0u || (l.luzModo == 1u && (preparo == 0x0090u || preparo == 0x0190u)) || (l.luzModo == 3u && (preparo == 0x0200u || preparo == 0x0210u /* V80hg */));
        if (!varOk || l.posInteira != s.posInteira || l.iluminado == s.atributoCor || !luzOk) {
             return false;
        }
        l.preparo = preparo;
        if (ent == 0x2df8u || ent == 0x34c8u /* V80gc: fim JR vi15, vi15 = 1018.z */ || ent == 0x1fd0u /* V80om */) l.despacho = ((m1018[2] & 0xFFFFu) * 8u) & 16383u;
        if ((preparo == 0x0050u) && ent == 0x2df8u && l.despacho != 0x0030u && l.despacho != 0x0070u) {  return false; } // V80et
        if (preparo == 0x0150u && ent == 0x2df8u && l.despacho != 0x0170u) {  return false; } // V80gq: so o destino conhecido (0170)
        const uint32_t destino = l.despacho ? l.despacho : ent;
        l.destino = destino;
        l.marca1018 = m1018[0];
        switch (destino) {
        case 0x0030u: case 0x0070u: case 0x00b0u: case 0x00f0u: case 0x0130u: case 0x0170u: case 0x01b0u: case 0x01f0u: case 0x0230u:
        case 0x1ad8u: case 0x11a8u: case 0x0d90u: case 0x1038u: case 0x3828u: case 0x0cc8u: case 0x2018u: case 0x1a10u: case 0x1d78u:
            l.guarda = true; break;
        default:
            l.guarda = false; break;
        }
        l.costasInvertidas = false;
        if (px21render::familia5RecorteDestino(l.destino) == 2) {
            if (!(l.marca1018 & 0x8000u)) l.descartaCostas = false;
            l.costasInvertidas = false;
        }
        }
        uint64_t lo, hi;
        std::memcpy(&lo, s.cabecalho, 8); std::memcpy(&hi, s.cabecalho + 8, 8);
        const uint32_t n = uint32_t(lo & 0x7FFFu);
        if (n < 3u || ((lo >> 58) & 3u) != 0u || ((lo >> 60) & 15u) != 3u || hi != 0x412u || n != s.vertices) { e.cabecalho.fetch_add(1, std::memory_order_relaxed); return false; }
        l.vertices = n; l.tagLo = lo; l.tagHi = hi;
        l.crus = std::move(s.crus);
        l.skin = std::move(s.skin); // V80ti
        if (s.deslocada) {} // ja esta no lugar
        else if (s.posInteira && l.crus.fixa()) l.crus.fixar(px21guardada::deslocada(l.crus.fixa(), row)); // V81n: a mesma peca no mesmo lugar ja esta pronta
        else if (s.posInteira)
            for (uint32_t v = 0; v < n; ++v)
                for (uint32_t q = 0; q < 3u; ++q) {
                    uint32_t w; std::memcpy(&w, l.crus.data() + 48u * v + 4u * q, 4);
                    w += row[q];
                    std::memcpy(l.crus.escrever() + 48u * v + 4u * q, &w, 4);
                }
        // constantes como em px21CapturaF5 (luz modo 0): vf11..14, (vf15.x, vf16.x, vf17.x, alfa), vf19, vf22, modo
        float *cst = l.constantes;
        if (!repeteV81m) { // V81m
        for (uint32_t r = 0; r < 4u; ++r) std::memcpy(cst + 4u * r, vu.vf[11u + r], 16u);
        std::memcpy(cst + 16, &vu.vf[15][0], 4); std::memcpy(cst + 17, &vu.vf[16][0], 4); std::memcpy(cst + 18, &vu.vf[17][0], 4);
        cst[19] = float(mat0[3]) / 128.0f;
        std::memcpy(cst + 20, vu.vf[19], 16u);
        std::memcpy(cst + 24, vu.vf[22], 16u);
        if (l.luzModo == 1u) { // V80fy: como px21CapturaF5 (luz do 11a8): vf1..3.x, cor = mem 1008, ambiente = mem 1011
            std::memcpy(cst + 16, &vu.vf[1][0], 4); std::memcpy(cst + 17, &vu.vf[2][0], 4); std::memcpy(cst + 18, &vu.vf[3][0], 4);
            std::memcpy(cst + 20, mem + 1008u * 16u, 16u);
            std::memcpy(cst + 24, mem + 1011u * 16u, 16u);
        }
        if (l.luzModo == 3u) { // V80gc: reflexo (como px21CapturaF5): eixos vf15/vf16 do 0200; cor = material (qw 0)
            const int eA = l.preparo == 0x0210u ? 1 : 15, eB = l.preparo == 0x0210u ? 2 : 16; // V80hf: 0210 (2e10) grava os eixos em vf1/vf2
            for (uint32_t q = 0; q < 3u; ++q) { std::memcpy(cst + 16 + q, &vu.vf[eA][q], 4); std::memcpy(cst + 20 + q, &vu.vf[eB][q], 4); }
            cst[23] = 0.0f;
            for (uint32_t q = 0; q < 3u; ++q) cst[24 + q] = (float(mat0[q] < 0 ? 0 : mat0[q] > 255 ? 255 : mat0[q]) + 0.5f) / 126.5f;
            cst[27] = 0.0f;
        }
        // V80gp: 2a e 3a luz + material, igual a captura (GeometryProcessor.cpp, V80gp): 07c8 (luz 0) com vf15..17 / vf19..22,
        // 11a8 (luz 1) com vf1..3 / mem1008..1011. Material 1x por lote. PX21_F5_MATERIAL_LUZ_V80GN=0 volta ao fixo.
        if (l.iluminado && (l.luzModo == 0u || l.luzModo == 1u)) {
            float lx[3][4];
            const int base = l.luzModo == 0u ? 15 : 1;
            for (int r = 0; r < 3; ++r) std::memcpy(lx[r], vu.vf[base + r], 16u);
            cst[32] = lx[0][1]; cst[33] = lx[1][1]; cst[34] = lx[2][1]; cst[35] = 0.0f;
            cst[40] = lx[0][2]; cst[41] = lx[1][2]; cst[42] = lx[2][2]; cst[43] = 0.0f;
            if (l.luzModo == 0u) { std::memcpy(cst + 36, vu.vf[20], 16u); std::memcpy(cst + 44, vu.vf[21], 16u); }
            else { std::memcpy(cst + 36, mem + 1009u * 16u, 16u); std::memcpy(cst + 44, mem + 1010u * 16u, 16u); }
            
                for (uint32_t q = 0; q < 3u; ++q) {
                    const float m = float(mat0[q] < 0 ? 0 : mat0[q] > 255 ? 255 : mat0[q]) / 255.0f;
                    cst[20 + q] *= m; cst[24 + q] *= m; cst[36 + q] *= m; cst[44 + q] *= m;
                }
        }
        }
        const auto canal = [](int32_t x) { return uint32_t(x < 0 ? 0 : x > 255 ? 255 : x); };
        const int32_t soma = l.luzModo == 3u ? 0 : int32_t(canal(mat1[0]) | (canal(mat1[1]) << 8) | (canal(mat1[2]) << 16));
        int32_t md[4] = {(l.posInteira ? 1 : 0) | (l.luzModo == 3u ? 2 : 0), l.iluminado ? 1 : 0, 1, soma};
        std::memcpy(cst + 28, md, 16);
        if (igualV81m && !repeteV81m) { px21guardada::contas().conferidas.fetch_add(1, std::memory_order_relaxed); const auto &q = modeloV81m; // V81m (diagnostico)
            if (std::memcmp(q.constantes, l.constantes, sizeof l.constantes) || q.preparo != l.preparo || q.despacho != l.despacho || q.destino != l.destino || q.rotina != l.rotina || q.marca1018 != l.marca1018 || q.guarda != l.guarda || q.luzModo != l.luzModo
                || q.alfaModo != l.alfaModo || std::memcmp(q.alfaFatores, l.alfaFatores, sizeof l.alfaFatores) || q.descartaCostas != l.descartaCostas || q.costasInvertidas != l.costasInvertidas || q.iluminado != l.iluminado)
                px21guardada::contas().diferentes.fetch_add(1, std::memory_order_relaxed); }
        if (!repeteV81m) { auto cr = std::move(l.crus); auto sk = std::move(l.skin); modeloV81m = l; l.crus = std::move(cr); l.skin = std::move(sk); temModeloV81m = true; entModeloV81m = ent; }
        // PX21 V80ti (skinning na placa): o lote na pose fixa so fica assim se a caixa dos vertices deformados cabe com folga na
        // faixa de guarda (nenhum vertice atras/fora: as contas abaixo, que leem as posicoes, dariam "apto" e "nada a recortar");
        // senao a formula volta para a CPU aqui mesmo (mesmo resultado do V80pl) e segue o caminho de sempre.
        bool skinPlaca = false;
        if (l.skin) {
            if (px21skingpu::caixaSegura(*l.skin, cst)) {
                skinPlaca = true; md[0] |= px21skinplaca::kBitModo; std::memcpy(cst + 28, md, 16);
                px21skingpu::contasPlaca().seguros.fetch_add(1, std::memory_order_relaxed);
            } else {
                px21skingpu::desfazerPlaca(*l.skin, l.crus.escrever(), l.vertices); l.skin.reset();
                px21skingpu::contasPlaca().perto.fetch_add(1, std::memory_order_relaxed);
            }
            px21skingpu::resumoPlaca();
        }
        if (direto && skinPlaca) {
            if (!px21render::familia5ParApto(px21render::familia5Chave(l))) {  return false; }
        } else if (direto) {
            if (!px21render::familia5ParApto(px21render::familia5Chave(l))) {  return false; }
            bool dentroV81l = false; // V81l: os 8 cantos da caixa com folga na tela = todos os vertices aptos (a mesma regra dos personagens, V80ti)
            if (s.temCaixa) { double lo[3], hi[3]; for (int q = 0; q < 3; ++q) { const double r = s.posInteira ? double(int32_t(row[q])) : 0.0, d = s.posInteira ? 0.0625 : 1.0; lo[q] = (s.caixaLo[q] + r) * d; hi[q] = (s.caixaHi[q] + r) * d; }
                dentroV81l = px21skingpu::caixaSeguraDe(lo, hi, cst); }
            l.dentro = dentroV81l; // V81n
            if (!dentroV81l && !px21render::familia5AptoSemVu1(l) && !px21render::familia5MarcarForaSemVu1(l)) {
                
                { // PX21 V80nl (para a 8h parte 2): quais preparo/destino ficam na VU1 (o recorte da CPU nao cobre esse destino)
                    static std::mutex mxNl; static std::unordered_map<uint64_t, uint64_t> porChave; 
                    std::lock_guard<std::mutex> lkNl(mxNl);
                    const uint64_t k = (uint64_t(preparo) << 32) | (uint64_t(l.destino) << 16) | (l.guarda ? 1u : 0u);
                    ++porChave[k]; 
                }
                return false;
            }
        }
        sobraV81r.fica = true;
    }
    return !out.empty();
}

// Monta os lotes de uma parte. false = a parte fica no caminho antigo (o motivo ja foi contado).
// V80tw: montarParteDe = a mesma montagem com os dados direto do jogo (cadeia da malha, programa e as 2 cores), sem etiqueta na lista.
// PX21 V80uk: malha que o jogo monta na hora (14C388), ja em lotes; nula = a malha vem da cadeia do objeto
inline std::vector<px21malha::Sublote> *&malhaSolta() { static thread_local std::vector<px21malha::Sublote> *p = nullptr; return p; }
inline bool montarParteDe(const uint8_t *rdram, uint32_t tagCall, uint32_t cadeia, uint32_t d3, const uint8_t mb[8], const uint32_t row[3], bool temRow, bool direto,
                          std::vector<px21render::Familia5Lote> &out);
inline bool montarParteDe(const uint8_t *rdram, uint32_t tagCall, uint32_t cadeia, uint32_t d3, const uint8_t mb[8], const uint32_t row[3], bool temRow, bool direto,
                          std::vector<px21render::Familia5Lote> &out) {
    Estado &e = estado();
    out.clear();
    const bool nop = d3 == 0u;
    const int32_t mat0[4] = {mb[0], mb[1], mb[2], mb[3]}, mat1[4] = {mb[4], mb[5], mb[6], mb[7]};
    // material em qw 0 e 1 da VU1 (UNPACK V4-8 sem sinal, STCYCL 4/4), como a VIF1 deixaria
    uint8_t *mem = e.memVu.data();
    for (uint32_t i = 0; i < 8u; ++i) { const uint32_t w = mb[i]; std::memcpy(mem + 4u * i, &w, 4); }
    uint32_t preparo, kBase, m1018[4];
    px21f5prep::EstadoVu vu{};
    if (!nop) {
        
        e.prog.valido = false;
        preparo = (d3 & 0xFFFFu) * 8u;
        kBase = 0u;
        if (!laco(preparo, 0) || !px21f5prep::ehPreparo(preparo)) {
            { char mk[40]; std::snprintf(mk, sizeof mk, "preparo %04x", preparo); recusa(rdram, tagCall, mk); } /* V80zzk: qual */ 
            e.foraPorPreparo[(preparo >> 3) & 0x7FFu].fetch_add(1, std::memory_order_relaxed); // V80gc
            return false;
        }
        if (!e.temP) {  return false; }
        // preparo em C++ na memoria virtual da VU1 (P em 1019..1022 e as matrizes que a chamada desempacotou em TOP+4..15)
        std::memset(mem + 1018u * 16u, 0, 16u);
        vu.mem = mem;
        if (!px21f5prep::executar(preparo, kTop, vu)) { recusa(rdram, tagCall, "executar");  return false; }
        std::memcpy(m1018, mem + 1018u * 16u, 16u);
        e.prog.valido = true; e.prog.preparo = preparo; e.prog.d3 = d3; e.prog.vu = vu;
        std::memcpy(e.prog.m1018, m1018, 16u);
    } else {
        
        if (!e.prog.valido) { recusa(rdram, tagCall, "nop sem programa");  return false; }
        preparo = e.prog.preparo;
        kBase = 1u; // o MSCNT do 1o sublote volta ao laco 'depois' (o programa ja passou pelo 1o)
        vu = e.prog.vu;
        vu.mem = mem;
        std::memcpy(m1018, e.prog.m1018, 16u);
    }
    thread_local std::vector<px21malha::Sublote> todos; todos.clear(); // V80pg: reaproveitado por thread
    if (malhaSolta()) todos = std::move(*malhaSolta()); // PX21 V80uk
    else if (!lerCadeia(rdram, cadeia & kRam & ~15u, todos, temRow ? row : nullptr)) {
        recusa(rdram, tagCall, "cadeia"); e.foraPadrao.fetch_add(1, std::memory_order_relaxed);
        // PX21 V80nd (item 7): a cadeia fixa que o leitor nao entende (teste 201805: preparo 0040, alvo 0x1440010) mostrada 3 vezes:
        // cada etiqueta (id, qwc, addr) e as 2 palavras da VIF dela + o 1o QW de dados, ate 16 etiquetas, para ensinar o lerBloco.
        static std::atomic<int> mostrasNd{0};
        if (mostrasNd.fetch_add(1, std::memory_order_relaxed) < 3) {
            uint32_t c = cadeia & kRam & ~15u;
            for (int j = 0; j < 16; ++j) {
                const uint32_t lo = r32(rdram, c), id = (lo >> 28) & 7u, q = lo & 0xFFFFu;
                
                if (id == 1u || id == 3u || id == 4u) { // V80ne: todos os comandos da VIF do bloco (onde o lerBloco para), ate 48
                    const uint32_t ini = (id == 1u) ? c + 8u : 0u; // cnt: os codigos comecam na metade de cima da etiqueta
                    uint32_t a = ini, fim = (id == 1u) ? c + 16u + q * 16u : 0u, cl = 4u, wl = 4u;
                    if (id == 1u) for (int k = 0; k < 48 && a + 4u <= fim; ++k) {
                        const uint32_t w = r32(rdram, a), op = (w >> 24) & 0x7Fu, nn = (w >> 16) & 0xFFu, imm = w & 0xFFFFu;
                        a += 4u;
                        if (op == 0x01u) { cl = imm & 0xFFu; wl = (imm >> 8) & 0xFFu; continue; }
                        if (op == 0x20u) { a += 4u; continue; }
                        if (op == 0x30u || op == 0x31u) { a += 16u; continue; }
                        if (op == 0x4Au) { a += (nn ? nn : 256u) * 8u; continue; }
                        if (op == 0x50u || op == 0x51u) { a += (imm ? imm : 65536u) * 16u; continue; }
                        if ((op & 0x60u) == 0x60u) {
                            const uint32_t vn = (op >> 2) & 3u, vl = op & 3u, bpc = vl == 0u ? 32u : vl == 1u ? 16u : vl == 2u ? 8u : (vn == 3u ? 4u : 16u);
                            const uint32_t bpv = ((vl == 3u && vn == 3u) ? 16u : (vn + 1u) * bpc + 7u) / 8u, wn = nn ? nn : 256u;
                            uint32_t c2 = cl ? cl : 1u, w2 = wl ? wl : 1u, src = wn;
                            if (c2 < w2) { uint32_t rem = wn % w2; if (rem > c2) rem = c2; src = (wn / w2) * c2 + rem; }
                            a += (src * bpv + 3u) & ~3u; continue;
                        }
                    }
                }
                if (id == 1u) c += 16u + q * 16u; else if (id == 3u || id == 4u) c += 16u; else break;
            }
        }
        return false;
    }
    return montarSublotes(rdram, tagCall, preparo, kBase, vu, m1018, mat0, mat1, mem, todos, row, temRow, direto, out);
}

// PX21 V80nt (8h-2, VU1 fora): parte da familia 5 EMBUTIDA na lista (bloco 'cnt' grande: pacotes do GIF, STCYCL 4/4, UNPACK do
// material em qw 0, MSCALF/MSCAL do preparo e os sublotes logo depois). Nenhuma funcao do EE a troca (nao e 'call' de cadeia):
// antes ia a VU1 pelo leitor (~1.100 por partida, programa 0040). Aqui, como no montarParte: o preparo em C++ numa copia da
// memoria da VU1 que o leitor mantem (matrizes do TOP da chamada e P em 1019..1022), e os mesmos lotes. d3 = codigo do MSCAL.

// Percorre o trecho [de, ate) e trata as partes (modo 1 troca; modo 2 so guarda para a conferencia).
// V80gw: textura do EE para o objeto (lida uma vez por objeto em cada chamada; bytes copiados so na primeira vez).
// V80gx: chave do cache = objeto + indice do envio (o mesmo objeto pode voltar com outro lugar na VRAM); foto do envio.
inline std::shared_ptr<const px21dois::Textura> texturaDoObjeto(const uint8_t *rdram, uint32_t obj,
                                                               const px21dois::FotoTextura &foto) { // V81r: sem o mapa de uma entrada so por chamada
    Estado &e = estado();
    if (!obj) {  return nullptr; }
    // PX21 V81r: rascunho reaproveitado; se a textura for igual a da ultima vez deste objeto (campos e conteudo), devolve a mesma, com a copia que ela ja tem
    static thread_local std::shared_ptr<px21dois::Textura> t; if (t) *t = px21dois::Textura{}; else t = std::make_shared<px21dois::Textura>();
    static thread_local std::unordered_map<uint32_t, std::shared_ptr<const px21dois::Textura>> ultimas; if (ultimas.size() > px21memoria::entradas(4096u)) ultimas.clear();
    std::shared_ptr<const px21dois::Textura> r;
    auto itL = e.lembradas.find(obj); // V80hb
    const int codigo = px21dois::lerTextura(rdram, obj, *t, &foto, itL != e.lembradas.end() ? &itL->second : nullptr);
    if (codigo < 0) {
        t->fnvTex = px21dois::chaveImagem(rdram, *t); // V80gz
        // V80hb: guarda a imagem deste objeto (copia so quando o conteudo muda) para quando o jogo zerar o endereco dela
        if (!t->juntada || itL == e.lembradas.end() || itL->second.img != t->juntada) {
            px21dois::ImagemLembrada &L = e.lembradas[obj];
            if (L.fnv != t->fnvTex || L.trxreg != t->trxreg || !L.img) {
                if (e.lembradas.size() > px21memoria::entradas(8192u)) { e.lembradas.clear(); }
                px21dois::ImagemLembrada &L2 = e.lembradas[obj];
                L2.trxreg = t->trxreg; L2.bitbltbuf = t->bitbltbuf; L2.fnv = t->fnvTex;
                L2.img = t->juntada ? t->juntada : px21dois::copiaImagem(rdram, *t);
            }
        }
        if (t->palObj) t->fnvPal = px21dois::cacheChaves().chave(rdram, t->palDados, t->palBytes);
        std::shared_ptr<const px21dois::Textura> &uV81r = ultimas[obj]; if (uV81r && uV81r->copiaImg && px21dois::mesmaTextura(*uV81r, *t)) return uV81r; // V81r
        px21dois::Conhecidas &C = px21dois::conhecidas();
        if (C.temPedido.load(std::memory_order_acquire)) { // pedidos da thread de desenho (conteudo mudou / descartada)
            std::lock_guard<std::mutex> lk(C.mx);
            for (uint64_t mk : C.esquecer) C.ee.erase(mk);
            C.esquecer.clear();
            C.temPedido.store(false, std::memory_order_relaxed);
        }
        if (C.ee.size() > px21memoria::entradas(16384u)) C.ee.clear();
        {
            const auto itR = !t->juntada ? e.lembradas.find(obj) : e.lembradas.end();
            if (itR != e.lembradas.end() && itR->second.img && itR->second.fnv == t->fnvTex && itR->second.trxreg == t->trxreg &&
                itR->second.img->size() == t->bytes) // PX21 V80vm: mesma imagem ja copiada (copia imutavel): reaproveita
                t->copiaImg = itR->second.img;
            else
                t->copiaImg = px21dois::copiaImagem(rdram, *t); // V80gz
            if (t->palObj) t->copiaPal = px21dois::copiar(rdram, t->palDados, t->palBytes);
            C.ee.insert(px21dois::marcaTextura(*t));
            
        }
        r = std::move(t); uV81r = r; // V81r
    } else {
        
        if (codigo >= 0 && codigo < 8) e.texIlegivel[codigo].fetch_add(1, std::memory_order_relaxed); // V80gx
        if (codigo == 3) e.ultimaVtbl.store(px21dois::r32(rdram, obj), std::memory_order_relaxed); // V80ha
    }
    return r;
}

// V80uc: publica as texturas em uso e aplica os pedidos do envio.
inline void processarEnvio(uint8_t *rdram, std::vector<px21fluxo::Item> &itens) { // V80uc: era processarCadeia
    Estado &e = estado();
    std::shared_ptr<const px21texglob::Mapa> mapaPub; // V80hn
    struct FimPacotes { // V80hn: os pacotes do EE sao tratados DEPOIS dos modelos do resto (ja viraram marca)
        uint8_t *r; std::vector<px21fluxo::Item> &t; std::shared_ptr<const px21texglob::Mapa> &mp;
        ~FimPacotes() { if (mp) px21pacotes::aplicarPedidos(r, t); }
    } fimPacotes{rdram, itens, mapaPub};
    // V80hm/V80ux: publica o mapa (sem os lugares ambiguos)
    if (e.objAnterior) registrarNoMapa(rdram, e.objAnterior);
    // V80oq (8k): a lista de (chave, textura) desta vez e montada num vetor reaproveitado (sem alocar); se for IGUAL a da
    // publicacao anterior (mesmas chaves, mesmas texturas, mesma ordem), o mapa publicado anterior e reaproveitado inteiro
    // (antes: ~3.000 alocacoes do mapa novo a cada lista). Lista diferente: mapa novo, como antes.
    static thread_local std::vector<std::pair<uint64_t, const px21dois::Textura *>> atualOq, anteriorOq;
    static thread_local std::shared_ptr<px21texglob::Mapa> mapaAntOq;
    // V80ov: nada mudou desde a publicacao anterior (nenhuma gravacao que mude o conjunto, nenhuma entrada expirando nesta
    // geracao, sem ambiguas agora nem na anterior) -> o mesmo mapa, sem percorrer o mapa por TEX0.
    bool expiraOv = false;
    if (e.geracaoLista >= 2u) { const auto c = e.cntGerOv.find(e.geracaoLista - 2u); expiraOv = c != e.cntGerOv.end() && c->second > 0u; }
    const bool igualOv = mapaAntOq && !e.mudouMapaOv && !expiraOv && e.ambiguasNaLista.empty() && !e.ambAnteriorOv;
    e.ambAnteriorOv = !e.ambiguasNaLista.empty();
    e.mudouMapaOv = false;
    atualOq.clear();
    const bool deltaOw = !igualOv && mapaAntOq && !e.cheioOw && e.colisoesOw == 0u; // V80ow: pela diferenca (sem percurso)
    if (!igualOv && !deltaOw) {
    for (const auto &p : e.porTex0) {
        if (!p.second.t) continue;
        // V80hm: so lugares enviados nesta lista ou na anterior (o jogo chama o envio a cada uso, mesmo ja residente);
        // lugar antigo pode ter sido reaproveitado por um caminho que nao passa pelos envios (video, carregamento).
        if (p.second.ger + 1u < e.geracaoLista) continue; // V80ow
        const uint64_t k = px21texglob::chaveDeTex0(p.second.t->tex0);
        if (!e.ambiguasNaLista.empty() && e.ambiguasNaLista.count(k)) continue;
        atualOq.emplace_back(k, p.second.t.get());
    }
    }
    std::shared_ptr<px21texglob::Mapa> m;
    static thread_local bool anteriorValidoOw = false; // V80ow: anteriorOq fica velho depois de uma publicacao pela diferenca
    const uint64_t G = e.geracaoLista;
    if (deltaOw) { // V80ow: pela diferenca (ver Estado)
        static thread_local std::vector<std::pair<uint64_t, const std::shared_ptr<const px21dois::Textura> *>> mudOw;
        mudOw.clear();
        auto olhar = [&](uint64_t kk) {
            const uint64_t k = px21texglob::chaveDeTex0(kk);
            const std::shared_ptr<const px21dois::Textura> *quer = nullptr;
            auto it = e.porTex0.find(kk);
            if (it != e.porTex0.end() && it->second.t && it->second.ger + 1u >= G &&
                (e.ambiguasNaLista.empty() || !e.ambiguasNaLista.count(k))) quer = &it->second.t;
            auto ip = mapaAntOq->find(k);
            const px21dois::Textura *tem = ip != mapaAntOq->end() ? ip->second.get() : nullptr;
            if ((quer ? quer->get() : nullptr) != tem || (quer && ip == mapaAntOq->end()) || (!quer && ip != mapaAntOq->end()))
                mudOw.emplace_back(k, quer);
        };
        for (uint64_t kk : e.tocadasOw[G % 3u]) olhar(kk);
        if (G >= 2u) for (uint64_t kk : e.tocadasOw[(G - 2u) % 3u]) olhar(kk);
        for (uint64_t k : e.ambiguasNaLista) { auto i = e.kParaKkOw.find(k); if (i != e.kParaKkOw.end()) olhar(i->second); }
        for (uint64_t k : e.ambAntOw) { auto i = e.kParaKkOw.find(k); if (i != e.kParaKkOw.end()) olhar(i->second); }
        if (mudOw.empty()) { m = mapaAntOq;  }
        else {
            m = std::make_shared<px21texglob::Mapa>(*mapaAntOq);
            for (const auto &c : mudOw) { if (c.second) (*m)[c.first] = *c.second; else m->erase(c.first); }
            mapaAntOq = m;
            
        }
        anteriorValidoOw = false;
        
        // V80ow: conferencia (PX21_CONFERE_DELTA=1, diagnostico desligado por padrao): o mapa pelo percurso completo tem que
        // ser igual ao publicado pela diferenca
    } else
    if (igualOv || (mapaAntOq && anteriorValidoOw && atualOq == anteriorOq)) { m = mapaAntOq;  }
    else {
        m = std::make_shared<px21texglob::Mapa>();
        m->reserve(atualOq.size());
        for (const auto &p : e.porTex0) { // as mesmas entradas do vetor (mesma ordem), com o ponteiro compartilhado
            if (!p.second.t) continue;
            if (p.second.ger + 1u < e.geracaoLista) continue; // V80ow
            const uint64_t k = px21texglob::chaveDeTex0(p.second.t->tex0);
            if (!e.ambiguasNaLista.empty() && e.ambiguasNaLista.count(k)) continue;
            (*m)[k] = p.second.t;
        }
        mapaAntOq = m; anteriorOq.swap(atualOq); anteriorValidoOw = true; // V80ow
        e.cheioOw = false; 
    }
    
    e.ambAntOw.swap(e.ambiguasNaLista); // V80ow: as desta lista (a proxima publicacao reolha essas chaves)
    e.ambiguasNaLista.clear();
    px21texglob::publicar(m, rdram);
    ++e.geracaoLista;
    e.tocadasOw[(e.geracaoLista) % 3u].clear(); // V80ow: a lista da geracao G-2 ja foi olhada; vira a da geracao nova
    mapaPub = m; // V80hn: pacotes de desenho do EE (A/B/C) como comandos nativos, no fim desta funcao
    
    if (modo(kResto) != 1) return;
    e.chamadas[kResto].fetch_add(1, std::memory_order_relaxed);
    if (e.objAnterior) { registrarNoMapa(rdram, e.objAnterior); e.objAnterior = 0; } // V80hl: o ultimo envio antes da lista ja terminou; V80tv: uma vez so (o objeto pode ser solto depois)
    { // V80hl: candidatas = ultimas texturas de cada TEX0 (imutavel para os lotes desta lista)
        // V80oq (8k): so refeito quando as candidatas mudam (mesmos ponteiros na mesma ordem = o vetor publicado continua valendo);
        // antes: ~3.000 copias de ponteiro compartilhado (contagem atomica) por lista, mais o mesmo tanto para soltar o anterior.
        static thread_local std::vector<const px21dois::Textura *> candAtualOq, candAntOq;
        const auto cur = std::atomic_load(&e.candsResto);
        static thread_local bool candAntValidoOw = false; // V80ow: candAntOq fica velho depois de uma publicacao pela diferenca
        if (cur && !e.mudouCandsOv) {} // nada mudou: a lista de antes serve
        else if (cur && !e.candCheioOw && e.colisoesOw == 0u) { // V80ow: pela diferenca (sem percorrer os ~4.000 lugares)
            e.mudouCandsOv = false;
            bool muda = false; const auto sujarV81r = [&e](size_t i) { const size_t b = i / px21dois::Candidatas::kBloco; if (e.candSujoV81r.size() <= b) e.candSujoV81r.resize(b + 1u, 0u); e.candSujoV81r[b] = 1u; };
            for (uint64_t kk : e.candMudOw) {
                auto it = e.porTex0.find(kk);
                if (it == e.porTex0.end()) continue;
                auto ix = e.candIdxOw.find(kk);
                if (ix == e.candIdxOw.end()) { e.candIdxOw.emplace(kk, uint32_t(e.candVivoOw.size())); e.candVivoOw.push_back(it->second.t); muda = true; sujarV81r(e.candVivoOw.size() - 1u); }
                else if (e.candVivoOw[ix->second] != it->second.t) { e.candVivoOw[ix->second] = it->second.t; muda = true; sujarV81r(ix->second); }
            }
            e.candMudOw.clear();
            if (muda) {
                std::atomic_store(&e.candsResto, px21dois::Candidatas::publicar(e.candVivoOw, cur.get(), e.candSujoV81r)); // V81r: so os blocos mudados (antes: ~4.000 ponteiros copiados)
                std::fill(e.candSujoV81r.begin(), e.candSujoV81r.end(), uint8_t(0));
                candAntValidoOw = false;
            }
            
        }
        else {
        e.mudouCandsOv = false;
        candAtualOq.clear();
        for (const auto &p : e.porTex0) candAtualOq.push_back(p.second.t.get());
        if (!cur || !candAntValidoOw || candAtualOq != candAntOq) { // V81r: igual = a publicada ja esta na ordem do candVivoOw abaixo
            std::vector<std::shared_ptr<const px21dois::Textura>> v;
            v.reserve(e.porTex0.size());
            for (const auto &p : e.porTex0) v.push_back(p.second.t);
            std::atomic_store(&e.candsResto, px21dois::Candidatas::publicar(v, nullptr, {})); // V80nt: lido tambem pelo leitor da VIF
            candAntOq.swap(candAtualOq); candAntValidoOw = true;
        }
        // V80ow: base da proxima publicacao pela diferenca (na ordem do percurso; so vale sem colisao)
        e.candVivoOw.clear(); e.candIdxOw.clear(); e.candMudOw.clear(); e.candSujoV81r.clear();
        for (const auto &p : e.porTex0) { e.candIdxOw.emplace(p.first, uint32_t(e.candVivoOw.size())); e.candVivoOw.push_back(p.second.t); }
        e.candCheioOw = false; 
        }
    }
}

} // namespace px21cenario
