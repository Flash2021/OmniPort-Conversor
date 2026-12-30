// PX21 V80ri (etapa 9, parte 7): opcoes do PC no menu de opcoes do proprio jogo. Ver px21_opcoes_jogo.h.
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_servicos.h"
#include "runtime/reescrita/px21_menu.h"
#include "runtime/reescrita/px21_reabrir.h" // V82a
#include "runtime/reescrita/px21_idioma.h"
#include "runtime/reescrita/px21_idioma_motor.h" // PX21 V80zd
#include "runtime/reescrita/px21_janela.h" // V80xu
#include "runtime/reescrita/px21_ponteiro.h"
#include "runtime/reescrita/px21_ponteiro_motor.h" // V80zzg
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <chrono> // PX21 V80sl
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// funcoes originais do jogo (recompiladas)
void PX21_FN_16DEE8(uint8_t *, R5900Context *, PS2Runtime *); // ass_DisplayText (args: x, y, objeto de texto)
void PX21_FN_16E2B0(uint8_t *, R5900Context *, PS2Runtime *); // ass_DisplayTextLeft (mesmos args, alinhado a esquerda)
void PX21_FN_169390(uint8_t *, R5900Context *, PS2Runtime *); // V80zzh: ass_SpawnLastS
void PX21_FN_16FF70(uint8_t *, R5900Context *, PS2Runtime *); // V80zzg: contem ass_GetStratAddr (entrada 0x16FF88, escolhida pelo pc)
void PX21_FN_16DBC0(uint8_t *, R5900Context *, PS2Runtime *); // V80zzj: ass_DisplayTextString
void PX21_FN_16C660(uint8_t *, R5900Context *, PS2Runtime *); // V80zzj: ass_SendByStratPtr (args: destino, mensagem, quantos, valores)
void PX21_FN_1FAD50(uint8_t *, R5900Context *, PS2Runtime *); // malloc do jogo
void PX21_FN_1FADA0(uint8_t *, R5900Context *, PS2Runtime *); // free do jogo

namespace px21opcoesjogo {
namespace {

constexpr uint32_t kRam = 0x01FFFFFFu;
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam), &v, 4); }
inline float rf(const uint8_t *m, uint32_t a) { float v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline void wf(uint8_t *m, uint32_t a, float v) { std::memcpy(m + (a & kRam), &v, 4); }
bool texto(const uint8_t *m, uint32_t a, const char *s) { // a string do jogo em 'a' e igual a s?
    if (!a || (a & kRam) + std::strlen(s) + 1 > kRam) return false;
    return std::strcmp(reinterpret_cast<const char *>(m + (a & kRam)), s) == 0;
}

// Telas de opcoes do jogo: deslocamentos no codigo do roteiro (a partir do inicio, registro +0xC) e as palavras esperadas (mapa 64.477).
// Ben10OptionsScreen = menu principal E pausa do mapa (o mesmo roteiro, carregado em outro endereco); Ben10InGameOptionsScreen = pausa
// da fase (altura acumulada: comeca em -85 e soma 35 por item).
struct Remendo { uint32_t ofs, antes, depois; };
struct Tela {
    const char *nome;
    uint32_t varCursor;                 // variavel do indice do cursor
    uint32_t indicePc;                  // a nossa linha (o "Accept" passa a ser indicePc + 1)
    int indiceLegendas;                 // indice do "Subtitles" (para medir o passo entre linhas)
    Remendo remendos[5];
};
constexpr Tela kTelas[] = {
    {"Ben10OptionsScreen", 0x0E, 6, 5, {
        {0x5F4, 0xD3FF0E06u, 0xD3FF0E07u},   // descer: "se cursor > 6" -> "> 7"
        {0x640, 0x320EFF06u, 0x320EFF07u},   // subir abaixo de 0: cursor = 6 -> 7
        {0xEF0, 0xD1FF0E06u, 0xD1FF0E07u},   // confirmar: "Accept" era o indice 6 -> 7
        {0x8CC, 0x3229FF06u, 0x3229FF07u},   // desenho do "Accept": indice 6 -> 7 (destaque amarelo)
        {0x8E0, 0x42BA0000u, 0x43030000u}}}, // altura do "Accept": 93 -> 131 (uma linha abaixo)
    {"Ben10InGameOptionsScreen", 0x0C, 5, 4, {
        {0x5E0, 0xD3FF0C05u, 0xD3FF0C06u},   // descer: "se cursor > 5" -> "> 6"
        {0x62C, 0x320CFF05u, 0x320CFF06u},   // subir abaixo de 0: cursor = 5 -> 6
        {0xDCC, 0xD1FF0C05u, 0xD1FF0C06u},   // confirmar: "Accept" era o indice 5 -> 6
        {0x874, 0x3226FF05u, 0x3226FF06u},   // desenho do "Accept": indice 5 -> 6
        {0x870, 0x420C0000u, 0x428C0000u}}}, // altura somada antes do "Accept": 35 -> 70 (uma linha abaixo)
};
constexpr float kPassoY = 38.0f;        // reserva, se a altura ainda nao foi medida

struct Estado {
    uint32_t codigoRemendado[2] = {0, 0}; // inicio do codigo ja remendado, por tela (o roteiro e recarregado ao trocar de area)
    uint32_t obj = 0;                   // objeto da tela de opcoes visto por ultimo
    const Tela *tela = nullptr;         // a tela desse objeto
    uint32_t bloco = 0;                 // memoria do jogo (malloc) para os argumentos e textos
    uint32_t blocoDoObj = 0;
    uint64_t leituras = 0; double ultimaVista = -1e9; // leituras do controle; V80sl: ultimaVista no relogio real (relogio60)
    bool pagina = false;                // sub-pagina "PC Settings" aberta
    int item = 0;                       // item da sub-pagina
    int aba = -1;                       // V80xt: -1 = lista "Display / Graphics / Back"; 0 ou 1 = dentro de uma delas
    // V80xu: animacoes da pagina, pelo tempo real
    float abre = 0.0f;                  // 0 = menu do jogo; 1 = alien fora da tela e o texto no centro
    float entra = 1.0f, lado = 1.0f;    // deslize ao trocar de pagina (0 -> 1) e de que lado ela vem
    int topo = 0; float rolagem = 0.0f; // primeira linha visivel e onde a lista esta agora
    double animAntes = 0.0;
    float mult = 1.0f, alfa = 1.0f;     // tamanho e transparencia do proximo texto
    // V80xu: tela de botoes (Ben10ControllerScreenPS2). quer2 = aberta pela nossa linha; viuTela = ela ja apareceu
    // linha2 = o cursor esta na nossa linha "Controller 2", entre "Controller" e "Vibration" (para o roteiro ele continua em "Controller")
    bool quer2 = false, viuTela = false, linha2 = false, feito1 = false; double quer2Desde = 0.0;
    int som = 0;                        // V80xt: som pedido pelo controle, tocado no desenho (kMudar, kEscolher, kVoltar)
    uint16_t antes[2] = {0xFFFF, 0xFFFF}; // (V80zv: por porta) botoes da leitura anterior (ativo em 0)
    bool mudou = false;                 // grava o px21.ini ao sair
    std::string apiAntes;               // V82a: renderizador escolhido quando a pagina abriu
    bool engolir[2] = {false, false};   // (V80zv: por porta) depois de abrir/fechar: o jogo so volta a ver os botoes quando todos forem soltos
    uint8_t *ram = nullptr;             // RAM do EE (a mesma sempre; guardada no desenho)
    float escala = 0.0f;                // escala de texto de um item NAO selecionado (o selecionado e desenhado 2x: brilho grande + normal)
    // V80rk: medidas da PASSADA atual do menu (o jogo desenha os itens em ordem a cada quadro; a passada comeca no "Audio"): itens
    // NAO selecionados dao a coluna (x), a altura do item 0 e o passo entre linhas; o selecionado treme/pulsa e fica de fora.
    float xBase = 0.0f, y0 = 0.0f, passo = 0.0f; bool medido = false;
    int idxA = -1; float yA = 0.0f;     // primeiro item parado da passada (indice, altura)
    bool desenhado = false;             // a nossa linha/lista ja saiu nesta passada (o "Accept" selecionado e desenhado 2x)
    int linhaMouse = -1;                // V80zzg: linha da pagina do PC debaixo do ponteiro (-1 = nenhuma)
    uint32_t cursorAntes = ~0u; int itemAntes = -1; double selDesde = 0.0; // V80sl: relogio60; tremor so logo depois de selecionar (como no jogo)
};
Estado g;
// V80xt (usuario 20/12/2026: as linhas encostavam umas nas outras): duas paginas de ate 6 opcoes + "Back", no espacamento do jogo.
// Numeros = posicao em px21_menu.cpp. Opcao nova: acrescentar aqui.
// V80xu: com mais de kJanela opcoes a pagina rola.
constexpr int kJanela = 6, kQuantasAba[2] = {9, 10}; // V80yv: + Monitor
 // V80xw: + cel shading (sem a linha do contorno do cenario: ver px21_menu.cpp)
constexpr int kAbas[2][12] = {{16, 5, 9, 3, 1, 2, 4, 17, 18}, {8, 7, 12, 13, 15, 11, 10, 6, 19, 0}};
constexpr const char *kNomeAba[2] = {"Display", "Graphics"};
inline int linhas() { return g.aba < 0 ? 2 : kQuantasAba[g.aba] + 0; }          // sem contar o "Back"
inline int opcao(int linha) { return g.aba < 0 ? -1 : kAbas[g.aba][linha % kQuantasAba[g.aba]]; }
// V80xt: sons do menu original. O roteiro da tela toca com ass_SoundPlay1(definicao); a definicao traz o nome do som na 2a palavra.
enum Som { kNenhum, kMudar, kEscolher, kVoltar };
// PX21 V80sl (usuario 06/12/2026: "so as opcoes de PC que voce colocou" estao aceleradas no menu do mapa com FPS alto): o pulso e o
// tremor do item selecionado e a validade da pagina contavam LEITURAS DO CONTROLE (uma por quadro): a 144 tudo andava 2,4x. Agora
// o relogio da tela e o tempo real em "quadros de 1/60 s" (o mesmo numero de antes quando o jogo roda a 60).
inline double relogio60() {
    static const auto ini = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - ini).count() * 60.0;
}

// pc = entrada: varias ligacoes ficam DENTRO de uma funcao recompilada com mais de uma entrada (ex.: ass_DisplayTextCol 0x16EB50 esta em
// sub_0016EAF8, cuja primeira entrada e ass_DisplayTextScale); a funcao escolhe a entrada pelo pc.
uint32_t chamar(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, PS2Runtime::RecompiledFunction fn, uint32_t a0, uint32_t a1, uint32_t entrada = 0) {
    const R5900Context salvo = *ctx;
    SET_GPR_U32(ctx, 4, a0); SET_GPR_U32(ctx, 5, a1);
    if (entrada) ctx->pc = entrada;
    ctx->in_delay_slot = false;
    fn(ram, ctx, rt);
    const uint32_t v0 = GPR_U32(ctx, 2);
    *ctx = salvo;
    return v0;
}

// bloco no heap do jogo: [0x000] argumentos (16 palavras) | [0x040] objeto de texto (8 idiomas x 8 bytes) | [0x080] texto (0x180)
constexpr uint32_t kTamBloco = 0x200;
bool garantirBloco(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t obj) {
    if (g.bloco && g.blocoDoObj == obj) return true;
    if (g.bloco) chamar(ram, ctx, rt, PX21_FN_1FADA0, g.bloco, 0); // o objeto anterior ja saiu
    g.bloco = chamar(ram, ctx, rt, PX21_FN_1FAD50, kTamBloco, 0);
    g.blocoDoObj = g.bloco ? obj : 0;
    if (!g.bloco) { std::fprintf(stderr, "[PX21-OPCOES-V80ri] malloc do jogo falhou: linha do PC nao desenhada\n"); return false; }
    std::memset(ram + (g.bloco & kRam), 0, kTamBloco);
    return true;
}

// V80ri: so letras, numeros, dois-pontos e espaco (um caractere sem glyph na fonte do jogo pode prender a montagem do texto, 0x12CCD0)
// desenha 's' em (x, y) com a cor dada, pela funcao de texto do jogo (mesma fonte e escala que o roteiro acabou de pôr)
constexpr uint32_t kEscalaTexto = px21end::E_220524; // global gravada por ass_DisplayTextScale (0x16EAF8)
// sel = item selecionado: a mesma animacao do jogo no selecionado (sub-rotina 0x906E88: escala pulsando pelo seno e tremor pequeno)
// esquerda = alinhado a esquerda em x (ass_DisplayTextLeft 0x16E2B0); senao centrado (ass_DisplayText)
void escrever(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, float x, float y, float r, float gr, float b, const std::string &original, bool sel = false,
              bool esquerda = false) {
    const uint32_t args = g.bloco, obj = g.bloco + 0x40, txt = g.bloco + 0x80;
    const std::string s = px21idioma::T(original); // V80zd: textos do menu do PC no idioma escolhido
    const float escalaJogo = rf(ram, kEscalaTexto);
    float esc = g.escala > 0.0f ? g.escala : escalaJogo;
    if (sel) { // V80rk: pulsa sempre; treme so no primeiro meio segundo depois de selecionado, diminuindo (como os itens do jogo)
        const float t = float(std::fmod(relogio60(), 4188.79)) * 0.15f; // V80sl (4188,79 = 1000 voltas de 2*pi/0,15: sem perder precisao)
        esc *= 1.0f + 0.1f * std::sin(t);
        const float dt = float(relogio60() - g.selDesde), amp = dt < 30.0f ? 2.0f * (1.0f - dt / 30.0f) : 0.0f;
        x += amp * std::sin(t * 7.3f); y += amp * std::cos(t * 5.1f);
    }
    wf(ram, kEscalaTexto, esc * g.mult);
    uint8_t &alfaJogo = ram[px21end::E_26F0B3]; const uint8_t alfaAntes = alfaJogo; // V80xu: o que ass_DisplayTextAlpha (0x16EBA0) grava
    if (g.alfa < 1.0f) alfaJogo = uint8_t(std::lround(float(alfaAntes) * std::max(0.0f, g.alfa)));
    if (auto cor = rt->lookupFunction(px21end::E_16EB50)) { // ass_DisplayTextCol (r, g, b)
        wf(ram, args + 0, r); wf(ram, args + 4, gr); wf(ram, args + 8, b);
        chamar(ram, ctx, rt, cor, g.obj, args, px21end::E_16EB50);
    }
    const size_t n = std::min<size_t>(s.size(), 0x17F);
    std::memcpy(ram + (txt & kRam), s.data(), n); ram[(txt + n) & kRam] = 0;
    for (uint32_t l = 0; l < 8; ++l) w32(ram, obj + l * 8, txt); // o texto vale para qualquer idioma
    wf(ram, args + 0, x); wf(ram, args + 4, y); w32(ram, args + 8, obj);
    chamar(ram, ctx, rt, esquerda ? PX21_FN_16E2B0 : PX21_FN_16DEE8, g.obj, args);
    wf(ram, kEscalaTexto, escalaJogo); alfaJogo = alfaAntes; // devolve a escala e a transparencia do jogo
}

// V80xt: acha no roteiro da tela (carregado agora) a definicao do som pelo nome: "imediato def" + "chama ass_SoundPlay1"
uint32_t definicaoSom(const uint8_t *ram, uint32_t codigo, const char *nome) {
    for (uint32_t a = codigo; a < codigo + 0x1400u; a += 4u)
        if (r32(ram, a) == px21end::E_1826B8 && (r32(ram, a - 4u) >> 24) == 0x80u && (r32(ram, a - 12u) >> 24) == 0x5Au)
            if (const uint32_t def = r32(ram, a - 8u); def >= 0x100000u && def < 0x2000000u && texto(ram, r32(ram, def + 4u), nome)) return def;
    return 0;
}
void tocarSom(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t obj, uint32_t codigo) {
    const int qual = g.som; g.som = kNenhum;
    if (!qual) return;
    uint32_t def = definicaoSom(ram, codigo, qual == kMudar ? "change" : qual == kVoltar ? "cancel" : "select");
    if (!def && qual == kVoltar) def = definicaoSom(ram, codigo, "select");
    
    const auto fn = rt->lookupFunction(px21end::E_1826B8);
    if (!def || !fn || !garantirBloco(ram, ctx, rt, obj)) return;
    w32(ram, g.bloco, def); w32(ram, g.bloco + 4u, 0); w32(ram, g.bloco + 8u, 0);
    chamar(ram, ctx, rt, fn, obj, g.bloco, px21end::E_1826B8);
}

// remenda uma vez por carregamento do roteiro; devolve se o codigo esta remendado (roteiro diferente do esperado = menu original)
bool remendar(uint8_t *ram, uint32_t codigo, const Tela &t) {
    const size_t i = size_t(&t - kTelas);
    if (r32(ram, codigo + t.remendos[0].ofs) == t.remendos[0].depois) return true;
    // PX21 V80sm (usuario 06/12/2026: "acesso o menu PC do mapa, entro numa fase e, ao sair, a opcao some"): o endereco era guardado
    // tambem quando o remendo DAVA CERTO; ao voltar da fase o jogo recarrega o roteiro do menu no MESMO endereco (sem o remendo) e
    // isso era tomado por "ja recusado". Agora so a recusa e guardada (e apagada quando o remendo entra).
    if (g.codigoRemendado[i] == codigo) return false; // ja recusado neste carregamento
    for (const Remendo &r : t.remendos) {
        const uint32_t v = r32(ram, codigo + r.ofs);
        if (v != r.antes && v != r.depois) {
            g.codigoRemendado[i] = codigo; // V80sm: so a recusa fica guardada
            return false;
        }
    }
    g.codigoRemendado[i] = 0; // V80sm
    for (const Remendo &r : t.remendos) w32(ram, codigo + r.ofs, r.depois);
    return true;
}

// V80xu (usuario 20/12/2026): como nas telas de audio e de controle, o alien sai para o lado e o texto vai para o centro. O alien e um
// painel do roteiro Ben10OptionsScreen (variavel 0x0A), posto por ass_SetPanelPosNorm em (-64, 22) (V80zzb); sai ate -500 a 1500 por segundo, os
// mesmos numeros do jogo. A pausa da fase (Ben10InGameOptionsScreen) nao tem alien. Chamada uma vez por passada do menu.
inline float suave(float v) { v = std::clamp(v, 0.0f, 1.0f); return 1.0f - (1.0f - v) * (1.0f - v) * (1.0f - v); } // rapido no comeco, freia no fim
void animar(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t obj) {
    const double agora = relogio60(); const float dt = float(std::clamp(agora - g.animAntes, 0.0, 4.0)) / 60.0f; g.animAntes = agora;
    g.entra = std::min(1.0f, g.entra + dt / 0.18f);
    g.rolagem += (float(g.topo) - g.rolagem) * (1.0f - std::exp(-dt * 20.0f)); if (std::fabs(float(g.topo) - g.rolagem) < 0.01f) g.rolagem = float(g.topo);
    const float antes = g.abre, passo = dt * 1500.0f / 436.0f;
    g.abre = g.pagina ? std::min(1.0f, g.abre + passo) : std::max(0.0f, g.abre - passo);
    // o laco da tela repoe o alien a cada quadro pela variavel 0x09 (x atual): ela acompanha, e o painel e posto em toda passada
    if ((g.abre == antes && g.abre <= 0.0f) || g.tela != &kTelas[0] || !garantirBloco(ram, ctx, rt, obj)) return;
    if (const auto fn = rt->lookupFunction(px21end::E_179828)) { // ass_SetPanelPosNorm (painel, x, y)
        const uint32_t vars = r32(ram, obj + 0x1F8u); const float xAlien = -64.0f - 436.0f * g.abre; wf(ram, vars + 0x09u * 4u, xAlien);
        w32(ram, g.bloco, r32(ram, vars + 0x0Au * 4u)); wf(ram, g.bloco + 4u, xAlien); wf(ram, g.bloco + 8u, 22.0f); // V80zzb: era -80 (95 pontos acima); 224 + 22 x 0,9333 = 244,53, a altura dele parado (medida)
       
        chamar(ram, ctx, rt, fn, obj, g.bloco, px21end::E_179828);
    }
}

// saida sem chamar a funcao original: faz o "jr $ra" dela (sem isso o despacho acha que a chamada nao voltou e chama de novo, para sempre)
inline void voltar(R5900Context *ctx) { ctx->pc = GPR_U32(ctx, 31); }

// PX21_OPCOES_JOGO_DESDE=<leitura do controle> (SO PARA TESTE, padrao 0): a linha so aparece depois dessa leitura, para uma gravacao feita
// sem ela passar pelos menus do mesmo jeito ate a tela testada
uint64_t desde() {
    return 0ull;
}

// V80xu: o mesmo texto do jogo (mesma fonte, cor, escala e lugar) com outras palavras
void trocarTexto(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t obj, uint32_t args, const char *original) {
    const std::string traduzido = px21idioma::T(original); const char *const s = traduzido.c_str(); // V80zd
    if (!garantirBloco(ram, ctx, rt, obj)) { PX21_FN_16DEE8(ram, ctx, rt); return; }
    const uint32_t o = g.bloco + 0x40, t = g.bloco + 0x80; std::memcpy(ram + (t & kRam), s, std::strlen(s) + 1);
    for (uint32_t l = 0; l < 8; ++l) w32(ram, o + l * 8, t);
    w32(ram, g.bloco, r32(ram, args)); w32(ram, g.bloco + 4u, r32(ram, args + 4u)); w32(ram, g.bloco + 8u, o);
    chamar(ram, ctx, rt, PX21_FN_16DEE8, obj, g.bloco); voltar(ctx);
}

// V80xu: a linha "Controller 2" existe? (so no menu que tem a tela de botoes, com um controle no slot 2)
inline bool tem2() { return g.tela == &kTelas[0] && px21janela::temControle2(); }
// altura da linha l do menu do jogo (0 Audio, 1 Controller, 2 Vibration...): com a nossa no meio, as 9 ocupam o espaco das 8
inline float alturaLinha(float y0, float passo, float l) { return y0 + passo * (tem2() ? (l > 1.0f ? l + 1.0f : l) * 7.0f / 8.0f : l); }

// PX21 V80zzg: MOUSE. Ver px21_ponteiro.h.
inline bool perto(float x, float y, float meiaLargura = 150.0f, float meiaAltura = 15.0f) { // a mesma area que os roteiros do jogo usam em cada opcao
    const auto &P = px21ponteiro::e(); return P.ativo && std::fabs(P.x - x) < meiaLargura && std::fabs(P.y - y) < meiaAltura; }
inline void vistaTelaMouse(bool titulo = false) { auto &P = px21ponteiro::e(); const double t = px21ponteiro::agora(); (titulo ? P.tituloVisto : P.telaVista) = t; P.menuVisto.store(t, std::memory_order_relaxed); }
void ponteiroPos(uint8_t *ram, R5900Context *ctx, PS2Runtime *) { // ass_WiiGetPointerPos (a1 = onde por x, y); o roteiro multiplica por 165 e 201,6
    auto &P = px21ponteiro::e(); const double t = px21ponteiro::agora(); P.cursorVisto = t; P.menuVisto.store(t, std::memory_order_relaxed);
    float y = P.y;
    if (g.obj && relogio60() - g.ultimaVista < 8.0 && g.medido && g.tela) { // tela de opcoes: a linha "Controller 2" aperta as outras; o roteiro conhece as alturas originais
        const float n = float(g.tela->indicePc + 1u);
        for (float l = 0.0f; tem2() && l <= n; l += 1.0f) if (std::fabs(P.y - alturaLinha(g.y0, g.passo, l)) <= 15.0f) { y = g.y0 + g.passo * l; break; }
        if (g.pagina || g.linha2) y = -800.0f; // a pagina do PC cuida das linhas dela
    }
    const uint32_t a = GPR_U32(ctx, 5); wf(ram, a, P.x / 165.0f); wf(ram, a + 4u, y / 201.6f); voltar(ctx);
}
void ponteiroValido(uint8_t *ram, R5900Context *ctx, PS2Runtime *) { w32(ram, GPR_U32(ctx, 5), px21ponteiro::e().ativo ? 2u : 0u); voltar(ctx); } // ass_WiiGetPointerValidPoints
void ponteiroTipo(uint8_t *ram, R5900Context *ctx, PS2Runtime *) { w32(ram, GPR_U32(ctx, 5), 1u); voltar(ctx); }                                 // ass_WiiGetControllerType
} // namespace
// PX21 V80zzh: ver px21_ponteiro.h (criando). Chamada na entrada de sub_00193B00, a cada passo de roteiro.
namespace { void passoSair(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t ent, uint32_t reg, uint32_t h); bool passoReiniciarV82a(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t ent); } // V80zzj, V82a
void px21GarantirPonteiroV80zzh(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) {
    if (passoReiniciarV82a(ram, ctx, rt, GPR_U32(ctx, 4))) return; // V82a
    if (const uint32_t e = GPR_U32(ctx, 4); e >= 0x100000u && e < 0x1FFFC00u) if (const uint32_t rg = r32(ram, e + 0x1E8u); rg >= 0x100000u && rg < 0x1FFFF00u) // V80zzj
        if (const uint32_t hs = r32(ram, rg + 0x10u); (hs == 0xf9405d6cu || hs == 0xa0612080u) && ligado()) passoSair(ram, ctx, rt, e, rg, hs);
    if (!px21ponteiro::ligado() || px21ponteiro::criando()) return;
    const uint32_t ent = GPR_U32(ctx, 4); if (ent < 0x100000u || ent >= 0x1FFFC00u) return;
    const uint32_t reg = r32(ram, ent + 0x1E8u); if (reg < 0x100000u || reg >= 0x1FFFF00u) return;
    const uint32_t h = r32(ram, reg + 0x10u); int var = -1; for (const auto &t : px21ponteiro::kTelas) if (t.hash == h) var = t.var;
    if (var < 0) return;
    const auto vivo = [&](uint32_t alca) -> bool { // alca -> tabela de entidades -> registro do ponteiro, e nao marcada para sair
        if (!alca) return false; const uint32_t v = r32(ram, px21end::E_222594) + (alca & 0x1FFu) * 8u; if (r32(ram, v) != alca) return false;
        const uint32_t c = r32(ram, v + 4u); if (c < 0x100000u || c >= 0x1FFFC00u) return false;
        const uint32_t rc = r32(ram, c + 0x1E8u); return rc >= 0x100000u && rc < 0x1FFFF00u && r32(ram, rc + 0x10u) == px21ponteiro::kCursor && !(r32(ram, c + 0x1D0u) & 0x02000000u); };
    const uint32_t vars = r32(ram, ent + 0x1F8u); if (vars < 0x100000u || vars >= 0x1FFF000u) return;
    if (vivo(r32(ram, vars + uint32_t(var) * 4u))) return;
    uint32_t alca = 0; const uint32_t tab = r32(ram, px21end::E_222594);
    for (uint32_t i = 0; i < 512u && !alca; ++i) if (const uint32_t a = r32(ram, tab + i * 8u); vivo(a)) alca = a;
    if (!alca) {
        static uint32_t ondeReg = 0; const auto vale = [&](uint32_t a) { return a && r32(ram, a + 0x10u) == px21ponteiro::kCursor && texto(ram, r32(ram, a + 4u), "WiiMenuCursor") && r32(ram, (r32(ram, a + 0xCu) & kRam) + 8u) == 0x8AFFFFFFu; };
        if (!vale(ondeReg)) { ondeReg = 0; for (uint32_t a = 0x600000u; a < 0x1800000u && !ondeReg; a += 4u) if (r32(ram, a + 0x10u) == px21ponteiro::kCursor && vale(a)) ondeReg = a; }
        static int avisos = 0;
        if (!ondeReg) { if (avisos++ < 5) std::fprintf(stderr, "[PX21-MOUSE-V80zzh] roteiro do ponteiro nao carregado (menu %08x)\n", h); return; }
        R5900Context c = *ctx; const uint32_t sp = (GPR_U32(ctx, 29) - 0x400u) & ~0xFu, args = sp + 0x40u, res = sp + 0x60u;
        w32(ram, args, ondeReg); w32(ram, args + 4u, 1u); w32(ram, args + 8u, 0u); w32(ram, res, 0u);
        SET_GPR_U32(&c, 4, ent); SET_GPR_U32(&c, 5, res); SET_GPR_U32(&c, 6, args); SET_GPR_U32(&c, 29, sp); c.pc = px21end::E_169390;
        px21ponteiro::criando() = true; PX21_FN_169390(ram, &c, rt); px21ponteiro::criando() = false;
        alca = r32(ram, res);
        if (avisos++ < 40) std::fprintf(stderr, "[PX21-MOUSE-V80zzh] ponteiro criado para o menu %08x: %08x (%s)\n", h, alca, vivo(alca) ? "vivo" : "falhou");
        if (!vivo(alca)) return;
    }
    w32(ram, vars + uint32_t(var) * 4u, alca);
}
namespace {
bool caixaSair(); // V80zzj
// ass_GetStratAddr: quando um menu busca o ponteiro para testar uma opcao, a mesma conta e feita aqui, para o clique so valer EM CIMA de uma opcao
void buscarEntidade(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) {
    const uint32_t obj = GPR_U32(ctx, 4), onde = GPR_U32(ctx, 5), pc = GPR_U32(ctx, 16);
    ctx->pc = px21end::E_16FF88; PX21_FN_16FF70(ram, ctx, rt);
    auto &P = px21ponteiro::e(); if (!P.ativo) return;
    const uint32_t c = r32(ram, onde); if (c < 0x100000u || c >= 0x2000000u || !obj) return;
    const uint32_t reg = r32(ram, c + 0x1E8u); if (reg < 0x100000u || reg >= 0x2000000u || r32(ram, reg + 0x10u) != px21ponteiro::kCursor) return;
    if (caixaSair()) { w32(ram, onde, 0u); return; } // V80zzj: a caixa esta por cima
    if (const uint32_t ro = r32(ram, obj + 0x1E8u); ro >= 0x100000u && ro < 0x1FFFF00u && r32(ram, ro + 0x10u) == 0xa0612080u) { // V80zzh: "Menu" (pausa, mapa, extras): variaveis 0x2A linha, 0x2C/0x2D x/y, 0x10 escala, 0x0D cursor
        const double agora = px21ponteiro::agora(); P.testou = agora; const uint32_t vm = r32(ram, obj + 0x1F8u), linha = r32(ram, vm + 0x2Au * 4u); const float esc = std::clamp(rf(ram, vm + 0x10u * 4u), 0.5f, 2.0f);
        if (perto(rf(ram, vm + 0x2Cu * 4u), rf(ram, vm + 0x2Du * 4u) + 15.0f, 150.0f, 16.25f * esc)) { P.acertou = agora; w32(ram, vm + 0x0Du * 4u, linha); } // as areas do roteiro (y-5..y+35) se sobrepunham: aqui cada linha tem a sua
        w32(ram, onde, 0u); return; // o teste do roteiro nao roda
    }
    const double t = px21ponteiro::agora(); int vx = -1, vy = -1, contaD = -1, contaO = -1; bool escala = false;
    for (uint32_t a = pc; a < pc + 0x78u; a += 4u) {
        const uint32_t p = r32(ram, a);
        if (vx < 0 && (p >> 24) == 0x5Cu && r32(ram, a + 4u) == 0x43160000u) vx = int((p >> 8) & 0xFFu);       // x da opcao - 150
        if ((p & 0xFF00FFFFu) == 0x42007006u && (r32(ram, a + 4u) >> 24) == 0x0Du) { contaD = int((r32(ram, a + 4u) >> 16) & 0xFFu); contaO = int((r32(ram, a + 4u) >> 8) & 0xFFu); } // y da opcao x escala vertical
        if (vy < 0 && (p >> 24) == 0x34u && (p & 0xFFu) == 0x78u) { vy = int((p >> 8) & 0xFFu); if (vy == contaD) { vy = contaO; escala = true; } } // y - 15
    }
    if (vx < 0 || vy < 0) { P.livre = t; return; } // outro tipo de teste (audio, trapacas): o proprio roteiro decide
    P.testou = t; const uint32_t vars = r32(ram, obj + 0x1F8u);
    if (perto(rf(ram, vars + uint32_t(vx) * 4u), rf(ram, vars + uint32_t(vy) * 4u) * (escala ? rf(ram, r32(ram, px21end::E_222594) + 0x1004u + 6u * 4u) : 1.0f))) P.acertou = t;
}
// uma vez por leitura do controle 1, antes de tudo: poe o mouse nos botoes do jogo
void mouse(uint8_t *d) {
    auto &P = px21ponteiro::e(); if (!px21ponteiro::ligado()) return;
    static uint32_t movAntes = 0, esqAntes = 0, dirAntes = 0; static bool segura = false; static int passos = 0; static uint16_t passo = 0;
    const uint32_t mov = P.moveu.load(), esq = P.esquerdos.load(), dir = P.direitos.load(), bot = P.botoes.load(); const int roda = P.roda.exchange(0);
    const uint16_t pad = uint16_t(d[2] | (d[3] << 8));
    if (mov != movAntes) P.ativo = true;
    else if (pad != 0xFFFF || std::abs(int(d[6]) - 128) > 80 || std::abs(int(d[7]) - 128) > 80) P.ativo = false; // voltou para o controle ou o teclado
    movAntes = mov; bool clicou = esq != esqAntes; const bool voltarM = dir != dirAntes; esqAntes = esq; dirAntes = dir;
    const float W = float(P.larg.load()), H = float(P.alt.load()); uint32_t ow = 0, oh = 0;
    if (W < 1.0f || H < 1.0f) return;
    px21menu::tamanhoImagem(W, H, 640.0f, 447.0f, ow, oh); if (!ow || !oh) return;
    P.x = (P.nx.load() - 0.5f) * W / (float(ow) / 640.0f * (px21menu::imagemLarga() ? px21menu::fatorHud() : 1.0f)); P.y = (P.ny.load() - 0.5f) * H / (float(oh) / 448.0f);
    const double t = px21ponteiro::agora(); const auto ha = [&](double q) { return t - q < 0.15; }; const auto ja = [&](double q) { return ha(q) && P.testou - q < 0.012; }; // ja = no ultimo desenho da tela (todas as opcoes saem juntas)
    const auto apertar = [&](uint16_t b) { d[2] = uint8_t(d[2] & ~b); d[3] = uint8_t(d[3] & ~(b >> 8)); };
    const bool menu = ha(P.cursorVisto) || ha(P.telaVista), titulo = ha(P.tituloVisto);
    static int volta = 0;
    if (!menu && !titulo) { segura = false; passos = 0; volta = 0; return; } // na fase e nas lutas o mouse nao faz nada
    static int espera = 0; if (clicou) { espera = 3; clicou = false; } // o roteiro precisa de um quadro para levar o cursor ate a opcao apontada
    if (espera > 0 && --espera == 0) { clicou = true; segura = titulo || !ha(P.testou) || ja(P.acertou) || ja(P.livre) || g.linhaMouse >= 0;
        }
    if (segura) { apertar(titulo ? 0x0008 : 0x4000); if (!clicou && !(bot & 1u)) segura = false; }
    if (voltarM && !titulo) volta = 5; if (volta > 0) { --volta; apertar(0x1000); } // 5 leituras: uma so se perdia nas telas da fase (roteiro a 30, controle a 60)
    // roda: nas telas do jogo = esquerda/direita (volume, dificuldade); na pagina do PC rola a lista (controle())
    if (roda && !g.pagina) { passo = roda > 0 ? 0x0020 : 0x0080; passos = 4; }
    if (passos > 0) { if (passos-- > 2) apertar(passo); }
    if (g.pagina && roda) { const int n = linhas(), lim = std::max(0, n - kJanela); g.topo = std::clamp(g.topo - roda, 0, lim); if (g.item < n) g.item = std::clamp(g.item, g.topo, std::min(n - 1, g.topo + kJanela - 1)); }
}

// PX21 V80zzj (usuario 25/12/2026): "Sair" para fechar o jogo pelos menus (mais facil em tela cheia).
// Menu inicial (roteiro Ben10MainMenu): o jogo tem uma 4a linha pronta, "Level Select(debug)", so ligada na versao de teste; ela vira a nossa.
// Pausa do mapa (roteiro "Menu", 4 linhas): a lista passa a ter 5; a 4a ("Quit Game", volta ao menu inicial) ganha o nome certo e a 5a fecha.
// Confirmacao: a mesma tela cinza do aviso de controle desconectado (o painel do roteiro PS2ControllerManager), com a pergunta e Sim / Nao no
// centro. Enquanto ela esta aberta os textos do menu nao saem e o jogo nao ve os botoes (controle()). So usa memoria do jogo e
// px21janela::pedirFechar(): vale para qualquer sistema.
struct Sair { uint32_t bloco = 0; bool aberta = false, sim = false; double visto = -1e9, abriu = 0.0; uint32_t painel = 0; int som = 0;
    uint32_t dono = 0; bool naFase = false; } sair; /* V82a: dono != 0 = pergunta "reiniciar agora" por cima desta tela de opcoes */ // som: 1 mudar, 2 escolher
constexpr uint32_t kMenuInicial = 0xf9405d6cu, kMenuMapa = 0xa0612080u, kMarca = 0x52494153u, kTamSair = 0x180u; // [0] marca | [10] e [50] objetos de texto | [90] contagem e [94] lista | [B0] [F0] textos
bool blocoSair(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) {
    const auto meu = [&] { return sair.bloco && r32(ram, sair.bloco) == kMarca && r32(ram, sair.bloco + 4u) == sair.bloco; };
    if (!meu()) { // primeira vez, ou o jogo refez a memoria ao trocar de area
        sair.bloco = chamar(ram, ctx, rt, PX21_FN_1FAD50, kTamSair, 0); if (!sair.bloco) return false;
        std::memset(ram + (sair.bloco & kRam), 0, kTamSair); w32(ram, sair.bloco, kMarca); w32(ram, sair.bloco + 4u, sair.bloco); }
    return true;
}
void textoSair(uint8_t *ram, uint32_t ofsObj, uint32_t ofsTexto, const char *ingles) { // o texto vale para qualquer idioma do jogo; a traducao e a nossa
    const std::string s = px21idioma::T(ingles); const size_t n = std::min<size_t>(s.size(), 0x3Fu); const uint32_t t = sair.bloco + ofsTexto;
    std::memcpy(ram + (t & kRam), s.data(), n); ram[(t + uint32_t(n)) & kRam] = 0; for (uint32_t l = 0; l < 8u; ++l) w32(ram, sair.bloco + ofsObj + l * 8u, t);
}
bool caixaSair() { return sair.aberta && px21ponteiro::agora() - sair.visto < 0.25; } // o menu dela ainda roda (outro aviso por cima = os botoes sao dele)
void apertouSair() { if (sair.dono && !caixaSair()) { sair.dono = 0; sair.aberta = false; sair.painel = 0; } /* V82a: a tela de opcoes sumiu com a pergunta aberta */ if (sair.aberta) return; sair.aberta = true; sair.sim = false; sair.abriu = px21ponteiro::agora(); } // comeca no "Nao"
void fecharCaixaSair(bool sim) { sair.som = 2; if (!sim) { sair.aberta = false; return; }
    if (sair.dono) px21reabrir::pedido() = true; // V82a
    px21janela::pedirFechar(); } // a caixa fica ate fechar (pode estar salvando)
// uma vez por passo do menu dono dela
void desenharCaixaSair(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t ent) {
    const uint32_t G = r32(ram, px21end::E_222594) + 0x1004u;
    // chamada de uma funcao de roteiro que nao devolve valor (a0 = dono, a1 = argumentos no bloco)
    const uint32_t A = sair.bloco + 0x140u, res = sair.bloco + 0x170u;
    const auto nativa = [&](uint32_t pc) { if (const auto fn = rt->lookupFunction(pc)) chamar(ram, ctx, rt, fn, ent, A, pc); };
    if (sair.som) { w32(ram, A, r32(ram, G + (sair.som == 1 ? 0x0Fu : 0x0Eu) * 4u)); w32(ram, A + 4u, 0u); w32(ram, A + 8u, 0u); if (r32(ram, A)) nativa(px21end::E_1826B8); sair.som = 0; } // sons do Sim/Nao do jogo
    if (!sair.aberta) { if (sair.painel) { w32(ram, A, sair.painel); nativa(px21end::E_179788); sair.painel = 0; } return; } // ass_DeletePanel
    if (!sair.painel) { // o desenho do painel esta no roteiro do aviso de controle, sempre vivo
        const uint32_t tab = r32(ram, px21end::E_222594); uint32_t desenho = 0;
        for (uint32_t i = 0; i < 512u && !desenho; ++i) { const uint32_t h = r32(ram, tab + i * 8u), e = r32(ram, tab + i * 8u + 4u); if (!h || e < 0x100000u || e >= 0x1FFFC00u) continue;
            const uint32_t rg = r32(ram, e + 0x1E8u); if (rg < 0x100000u || rg >= 0x1FFFF00u || r32(ram, rg + 0x10u) != 0x424789E5u) continue;
            const uint32_t c = r32(ram, rg + 0xCu) & kRam; for (uint32_t k = c; k < c + 0x600u; k += 4u) if ((r32(ram, k) >> 24) == 0x5Au && r32(ram, k + 12u) >> 24 == 0x81u && r32(ram, k + 16u) == px21end::E_179340) { desenho = r32(ram, k + 4u); break; } }
        if (const auto fn = rt->lookupFunction(px21end::E_179340); fn && desenho) { // ass_NewPanel (desenho, 0, 0) -> alca
            w32(ram, A, desenho); w32(ram, A + 4u, 0u); w32(ram, A + 8u, 0u); w32(ram, res, 0u);
            R5900Context c = *ctx; SET_GPR_U32(&c, 4, ent); SET_GPR_U32(&c, 5, res); SET_GPR_U32(&c, 6, A); c.pc = px21end::E_179340; c.in_delay_slot = false; fn(ram, &c, rt); sair.painel = r32(ram, res); }
        
    }
    if (sair.painel) { // os mesmos numeros do aviso: tela toda, por cima dos outros paineis; escurece em 0,2 s
        w32(ram, A, sair.painel); wf(ram, A + 4u, 0.0f); wf(ram, A + 8u, 0.0f); nativa(px21end::E_1797D8);
        w32(ram, A, sair.painel); wf(ram, A + 4u, 80.23f); wf(ram, A + 8u, 80.0f); nativa(px21end::E_179980);
        w32(ram, A, sair.painel); wf(ram, A + 4u, std::clamp(float(px21ponteiro::agora() - sair.abriu) * 5.0f, 0.0f, 1.0f) * 0.93f); nativa(px21end::E_1798D0);
        w32(ram, A, sair.painel); nativa(px21end::E_179BD8); }
    if (!garantirBloco(ram, ctx, rt, ent)) return;
    const float yOp = 45.0f, xOp = 65.0f; vistaTelaMouse(); auto &P = px21ponteiro::e(); P.testou = px21ponteiro::agora();
    for (const bool lado : {true, false}) if (perto(lado ? -xOp : xOp, yOp + 13.0f, 50.0f, 20.0f)) { P.acertou = P.testou; if (sair.sim != lado) { sair.sim = lado; sair.som = 1; } }
    const auto semPontas = [](std::string s) { while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }; // "Sim  " vem com espacos
    const uint32_t objAntes = g.obj; const float escAntes = g.escala; const double selAntes = g.selDesde; g.obj = ent; g.escala = rf(ram, G + 7u * 4u) > 0.1f ? rf(ram, G + 7u * 4u) : 1.0f;
    w32(ram, A, 0u); nativa(px21end::E_16EF58); wf(ram, A, 1.0f); nativa(px21end::E_16EBA0); // fonte dos avisos, sem transparencia
    if (!sair.dono) escrever(ram, ctx, rt, 0.0f, -35.0f, 1.0f, 1.0f, 1.0f, "Do you want to quit the game?");
    else { // V82a: duas linhas; na pausa da fase, mais o aviso
        escrever(ram, ctx, rt, 0.0f, -65.0f, 1.0f, 1.0f, 1.0f, "The new renderer needs a restart."); escrever(ram, ctx, rt, 0.0f, -35.0f, 1.0f, 1.0f, 1.0f, "Do you want to restart the game now?");
        if (sair.naFase) { g.mult = 0.8f; escrever(ram, ctx, rt, 0.0f, -5.0f, 1.0f, 0.8f, 0.2f, "Unsaved progress will be lost."); g.mult = 1.0f; } }
    w32(ram, A, 1u); nativa(px21end::E_16EF58); g.selDesde = -1e9; // fonte dos menus; sem o tremor
    escrever(ram, ctx, rt, -xOp, yOp, 1.0f, 1.0f, sair.sim ? 0.0f : 1.0f, semPontas(px21idioma::T("Yes")), sair.sim);
    escrever(ram, ctx, rt, xOp, yOp, 1.0f, 1.0f, sair.sim ? 1.0f : 0.0f, semPontas(px21idioma::T("No")), !sair.sim);
    g.obj = objAntes; g.escala = escAntes; g.selDesde = selAntes;
}
// V82a: um passo da tela de opcoes que esta por baixo da pergunta
void passoReiniciar(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t ent) {
    if (!blocoSair(ram, ctx, rt)) { sair.aberta = false; sair.dono = 0; return; }
    sair.visto = px21ponteiro::agora(); desenharCaixaSair(ram, ctx, rt, ent);
    if (!sair.aberta && !sair.painel && !sair.som) sair.dono = 0;
}
void perguntarReiniciar() {
    if (!px21reabrir::disponivel() || !px21menu::faltaReiniciar() || g.apiAntes == px21menu::valor(0) || sair.aberta) return; // so se mudou nesta visita e nao e a que ja roda
    sair.dono = g.obj; sair.naFase = g.tela == &kTelas[1]; sair.painel = 0; sair.aberta = true; sair.sim = false; sair.abriu = sair.visto = px21ponteiro::agora();
}
void passoSair(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t ent, uint32_t reg, uint32_t h) {
    if (sair.dono) return; // V82a: a caixa agora e da tela de opcoes
    const uint32_t vars = r32(ram, ent + 0x1F8u); if (vars < 0x100000u || vars >= 0x1FFF000u) return;
    const double t = px21ponteiro::agora(); if (t - sair.visto > 0.5 && !sair.aberta) sair.painel = 0; // o menu acabou de abrir: nenhum painel nosso
    if (h == kMenuInicial) {
        const uint32_t c = r32(ram, reg + 0xCu) & kRam; if (c < 0x100000u || c > 0x1FF0000u) return;
        struct P { uint32_t ofs, antes, depois; };
        constexpr P p[] = {{0xA5C, 0x79350002u, 0x78000008u},   // teclas: a ultima linha e sempre a 3
                           {0xBF4, 0x79350002u, 0x78000004u},   // desenho: a linha 3 sempre aparece
                           {0xC18, 0x42F00000u, 0x42B40000u},   // altura 120 -> 90 (as outras: -30, 10, 50)
                           {0x1AD8, 0x7E000000u, 0x5A200000u},  // X na linha 3: em vez da escolha de fase, a chamada abaixo (ver displayText)
                           {0x1AE0, 0x7E000000u, 0x80FF1E00u}, {0x1AE4, 0xFFFFE828u, px21end::E_16DEE8}, {0x1AE8, 0x42047014u, 0x7800001Cu}};
        if (r32(ram, c + p[0].ofs) != p[0].depois) {
            for (const P &q : p) if (r32(ram, c + q.ofs) != q.antes) return; // outro roteiro: menu original
            if (!blocoSair(ram, ctx, rt)) return;
            for (const P &q : p) w32(ram, c + q.ofs, q.depois);
            }
        if (!blocoSair(ram, ctx, rt)) return;
        sair.visto = t;
        textoSair(ram, 0x50u, 0xF0u, "Exit"); w32(ram, c + 0xC20u, sair.bloco + 0xF0u); w32(ram, c + 0x1ADCu, sair.bloco + 0x50u); if (sair.aberta || sair.painel || sair.som) desenharCaixaSair(ram, ctx, rt, ent); return;
    }
    const uint32_t lista = r32(ram, vars + 3u * 4u), n = r32(ram, vars + 4u * 4u); if (lista < 0x100000u || lista >= 0x1FFFF00u) return;
    if (n == 4u) {
        const uint32_t ult = r32(ram, lista + 12u); if (ult < 0x100000u || ult >= 0x1FFFF00u || !texto(ram, r32(ram, ult + 8u), "Quit Game")) return; // so a pausa do mapa
        if (!blocoSair(ram, ctx, rt)) return;
        const uint32_t L = sair.bloco + 0x94u; w32(ram, L - 4u, 0x00010005u); /* contagem da lista, antes dela (1 dimensao, 5 itens) */ for (uint32_t i = 0; i < 3u; ++i) w32(ram, L + i * 4u, r32(ram, lista + i * 4u));
        w32(ram, L + 12u, sair.bloco + 0x10u); w32(ram, L + 16u, sair.bloco + 0x50u); w32(ram, vars + 3u * 4u, L); w32(ram, vars + 4u * 4u, 5u);
    } else if (n != 5u || !sair.bloco || lista != sair.bloco + 0x94u) return;
    sair.visto = t;
    textoSair(ram, 0x10u, 0xB0u, "Main Menu"); textoSair(ram, 0x50u, 0xF0u, "Exit Game"); if (sair.aberta || sair.painel || sair.som) desenharCaixaSair(ram, ctx, rt, ent);
}
bool passoReiniciarV82a(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t ent) { if (!sair.dono || ent != sair.dono) return false; passoReiniciar(ram, ctx, rt, ent); return true; }
// ass_SendByStratPtr: o "Menu" avisa o mapa da linha nova (0x8D7C7393) e da escolhida (0x405E0814); a 5a linha o mapa nao conhece, fica aqui
void enviarMensagem(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) {
    const uint32_t obj = GPR_U32(ctx, 4), args = GPR_U32(ctx, 5), msg = r32(ram, args + 4u);
    if ((msg == 0x405E0814u || msg == 0x8D7C7393u) && r32(ram, args + 12u) == 4u && sair.bloco && obj >= 0x100000u && obj < 0x1FFFC00u) {
        const uint32_t vars = r32(ram, obj + 0x1F8u);
        if (vars >= 0x100000u && vars < 0x1FFF000u && r32(ram, vars + 3u * 4u) == sair.bloco + 0x94u) { if (msg == 0x405E0814u) apertouSair(); voltar(ctx); return; } }
    PX21_FN_16C660(ram, ctx, rt);
}

void displayTextString(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) { if (caixaSair()) { voltar(ctx); return; } ctx->pc = px21end::E_16DBC0; PX21_FN_16DBC0(ram, ctx, rt); } // V80zzj: linhas do menu inicial

// ass_DisplayTextLeft interceptado: o nome de cada espaco de jogo salvo (ou "Vazio") sai por aqui, uma vez por linha. A linha inteira vale para o mouse.
void displayTextLeft(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) {
    if (caixaSair()) { voltar(ctx); return; } // V80zzj
    const uint32_t obj = GPR_U32(ctx, 4), args = GPR_U32(ctx, 5), rec = obj ? r32(ram, obj + 0x1E8u) : 0;
    if (rec) { const bool novoJogo = texto(ram, r32(ram, rec + 4u), "Ben10_NewGame_Menu");
        if (novoJogo || texto(ram, r32(ram, rec + 4u), "Ben10LoadGame")) { // variaveis: linha desenhada e cursor
            const uint32_t vars = r32(ram, obj + 0x1F8u), linha = r32(ram, vars + (novoJogo ? 0x1Au : 0x27u) * 4u), cur = vars + (novoJogo ? 0x0Cu : 0x0Fu) * 4u;
            if (linha < 3u) { auto &P = px21ponteiro::e(); vistaTelaMouse(); P.testou = px21ponteiro::agora();
                if (perto(rf(ram, args) + 35.0f, rf(ram, args + 4u) + 8.0f, 165.0f, 15.0f)) { P.acertou = P.testou; if (r32(ram, cur) != linha) w32(ram, cur, linha); } }
        } }
    ctx->pc = px21end::E_16E2B0; PX21_FN_16E2B0(ram, ctx, rt);
}

// V82e (usuario 29/12/2026): no aviso de abertura "nao ha nenhum save... Quer criar?" o grupo [botao] Sim Nao saia ~60 pontos a direita do meio
// (o jogo conta com a caixa de 480 a partir de -150, mas a pergunta sai no centro da tela). So nesse aviso (MemoryCardPrompt_PS2); 0 = meio da tela.
float centrarSimNao(const uint8_t *m, uint32_t obj) {
    const uint32_t v = r32(m, obj + 0x1F8u); if (v < 0x100000u || v >= 0x1FFFF00u) return 0.0f;
    if (rf(m, v + 4u * 4u) != -150.0f || rf(m, v + 3u * 4u) != 480.0f) return 0.0f;
    const uint32_t tab = r32(m, px21end::E_222594) & 0x1FFFFFFu; bool aviso = false; if (tab < 0x100000u || tab > 0x1FFE000u) return 0.0f;
    for (uint32_t i = 0; i < 512u && !aviso; ++i) {
        const uint32_t e = r32(m, tab + i * 8u + 4u) & 0x1FFFFFFu; if (e < 0x100000u || e >= 0x1FFFE00u || (e & 3u)) continue;
        const uint32_t r = r32(m, e + 0x1E8u) & 0x1FFFFFFu; if (r < 0x100000u || r >= 0x1FFFF00u || (r & 3u)) continue;
        const uint32_t n = r32(m, r + 4u) & 0x1FFFFFFu; aviso = n >= 0x100000u && n < 0x1FFFF00u && std::strcmp(reinterpret_cast<const char *>(m + n), "MemoryCardPrompt_PS2") == 0;
    }
    if (!aviso) return 0.0f;
    return -60.5f + (rf(m, v + 0x08u * 4u) - 32.0f) * 0.25f; // medido: meio do grupo em 60,5 com "Nao" (32 de largura) e 63,3 com "No" (21)
}

// ass_DisplayText interceptado: so muda algo quando quem desenha e uma tela de opcoes do jogo
void displayText(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt) {
    const uint32_t obj = GPR_U32(ctx, 4), args = GPR_U32(ctx, 5);
    const uint32_t rec = obj ? r32(ram, obj + 0x1E8u) : 0;
    if (rec && sair.bloco && r32(ram, args + 8u) == sair.bloco + 0x50u && r32(ram, rec + 0x10u) == kMenuInicial) { apertouSair(); voltar(ctx); return; } // V80zzj: o menu inicial so chega aqui pelo nosso remendo
    if (caixaSair()) { voltar(ctx); return; } // V80zzj: so os textos da caixa (escrever nao passa por aqui)
    if (rec && texto(ram, r32(ram, rec + 4u), "YesNoPanel")) if (const float dx = centrarSimNao(ram, obj); dx != 0.0f) wf(ram, args, rf(ram, args) + dx); // V82e (o roteiro recalcula o x a cada desenho)
    const Tela *tela = nullptr;
    if (rec) for (const Tela &t : kTelas) if (texto(ram, r32(ram, rec + 4u), t.nome)) tela = &t;
    if (rec && !tela && px21ponteiro::ligado()) { // V80zzg: telas sem o teste do ponteiro
        const uint32_t nome = r32(ram, rec + 4u); const char *const n = nome >= 0x100000u && nome < 0x2000000u ? reinterpret_cast<const char *>(ram + nome) : "";
        if (std::strcmp(n, "WiiMenuCursor") == 0) { voltar(ctx); return; } // a mao do Wii: a seta do sistema ja aparece
        if (std::strcmp(n, "Ben10TitleScreen") == 0) vistaTelaMouse(true);
        // Ben10InstructionBox (caixas de aviso no meio da fase) fica de fora: so controle ou teclado (pedido do usuario)
        else if (std::strcmp(n, "Ben10ControllerScreenPS2") == 0 || std::strcmp(n, "Ben10MoveList") == 0) vistaTelaMouse();
        else if (std::strcmp(n, "YesNoPanel") == 0) { // sim/nao: var 0x06 = o escolhido
            vistaTelaMouse(); const uint32_t vars = r32(ram, obj + 0x1F8u), ficha = r32(ram, args + 8u), chave = ficha >= 0x100000u && ficha < 0x1FFFFF0u ? r32(ram, ficha) : 0u;
            const uint32_t qual = !chave ? 2u : texto(ram, chave, "Panel-Options-17") ? 0u : texto(ram, chave, "Panel-Options-18") ? 1u : 2u; // 17 = sim, 18 = nao; a pergunta e o icone do botao saem pela mesma rotina
            static float xs[2] = {-1e6f, 1e6f}; auto &P = px21ponteiro::e(); P.testou = px21ponteiro::agora(); // o clique so vale em cima de uma das duas
            if (qual <= 1u) { const float xb = rf(ram, args); xs[qual] = xb;
                
                if (perto(xb, rf(ram, args + 4u) + (r32(ram, vars + 0x06u * 4u) == qual ? 19.0f : 13.0f), 45.0f, 18.0f) && std::fabs(P.x - xb) < std::fabs(P.x - xs[1u - qual])) { P.acertou = P.testou; w32(ram, vars + 0x06u * 4u, qual); } } // as areas se encostam: vale a mais perto
        }
    }
    if (rec && !tela && texto(ram, r32(ram, rec + 4u), "Ben10ControllerScreenPS2")) { // V80xu: tela de botoes: o titulo diz de quem e
        if (texto(ram, r32(ram, r32(ram, args + 8u)), "Panel-ControllerScreen-1")) {
            g.viuTela = true; px21janela::telaDoControle2(g.quer2);
            if (g.quer2) { trocarTexto(ram, ctx, rt, obj, args, "Controller 2 Layout"); return; }
            if (px21janela::tecladoEmUso()) { trocarTexto(ram, ctx, rt, obj, args, "Keyboard Layout"); return; }
        }
        PX21_FN_16DEE8(ram, ctx, rt); return;
    }
    if (!tela || g.leituras < desde() || !remendar(ram, r32(ram, rec + 0x0Cu), *tela)) { PX21_FN_16DEE8(ram, ctx, rt); return; }
    if (g.obj != obj) { g.medido = false; g.escala = 0.0f; g.abre = 0.0f; } // outra tela/instancia: mede de novo
    g.obj = obj; g.tela = tela; g.ultimaVista = relogio60(); g.ram = ram; // V80sl
    tocarSom(ram, ctx, rt, obj, r32(ram, rec + 0x0Cu)); // V80xt
    const uint32_t idxPc = tela->indicePc, cursor = r32(ram, r32(ram, obj + 0x1F8u) + tela->varCursor * 4u);
    const uint32_t textoObj = r32(ram, args + 8u);
    const uint32_t chave = r32(ram, textoObj);
    const bool item = chave && std::strncmp(reinterpret_cast<const char *>(ram + (chave & kRam)), "Panel-OptionsScreen-", 20) == 0;
    const int num = item ? std::atoi(reinterpret_cast<const char *>(ram + ((chave + 20) & kRam))) : -1; // numero da chave
    const bool accept = num == 22;
    const float x = rf(ram, args), y = rf(ram, args + 4u);
    if (cursor != g.cursorAntes) { g.cursorAntes = cursor; if (cursor == idxPc) g.selDesde = relogio60(); }
    if (const int it = g.item + 16 * (g.aba + 1); g.pagina && it != g.itemAntes) { g.itemAntes = it; g.selDesde = relogio60(); }
    int idx = -1;
    { // V80rk: indice de cada item pela chave do texto (-12 Audio, -13 Controller, -14 Delete, -15/16 Vibration, -17/18 Autosave,
      // -19..21 Difficulty, -24/25 Subtitles); a pausa da fase nao tem Controller (tudo um indice acima)
        if (num == 12) idx = 0; else if (num == 13) idx = 1; else if (num >= 14 && num <= 16) idx = 2; else if (num == 17 || num == 18) idx = 3;
        else if (num >= 19 && num <= 21) idx = 4; else if (num == 24 || num == 25) idx = 5;
        if (idx > 0 && tela->indicePc == 5) idx -= 1; // Ben10InGameOptionsScreen
        if (idx == 0) { g.idxA = -1; g.desenhado = g.feito1 = false; if (g.linha2 && (!tem2() || cursor != 1u)) g.linha2 = false;
            animar(ram, ctx, rt, obj);
            if (g.viuTela || (g.quer2 && relogio60() - g.quer2Desde > 180.0)) { // voltou da tela de botoes (o cursor continua na linha de onde saiu)
                g.quer2 = g.viuTela = false; px21janela::telaDoControle2(false);
            }
        } // nova passada do menu
        if (idx >= 0 && uint32_t(idx) != cursor) { // item parado
            g.escala = rf(ram, kEscalaTexto); g.xBase = x;
            if (g.idxA < 0) { g.idxA = idx; g.yA = y; }
            else if (idx != g.idxA) { g.passo = (y - g.yA) / float(idx - g.idxA); g.y0 = g.yA - g.passo * float(g.idxA); g.medido = true; }
        }
    }
    const float passo = g.medido ? g.passo : kPassoY, y0 = g.medido ? g.y0 : y - kPassoY * float(idxPc + 1);
    const float xl = g.escala > 0.0f ? g.xBase : x; // coluna de um item parado
    if (!g.pagina && accept && g.medido) { // V80zzg: as nossas linhas debaixo do mouse
        auto &P = px21ponteiro::e(); const uint32_t var = r32(ram, obj + 0x1F8u) + tela->varCursor * 4u; bool nossa = false;
        if (perto(xl, alturaLinha(y0, passo, float(idxPc)))) { nossa = true; if (cursor != idxPc) { w32(ram, var, idxPc); g.som = kMudar; } g.linha2 = false; }
        else if (tem2() && P.ativo) {
            const bool em2 = perto(xl, y0 + passo * 2.0f * 7.0f / 8.0f);
            if (em2) { nossa = true; if (!g.linha2 || cursor != 1u) { w32(ram, var, 1u); g.linha2 = true; g.som = kMudar; g.selDesde = relogio60(); } }
            else if (g.linha2) for (float l = 0.0f; l <= float(idxPc + 1u); l += 1.0f) if (perto(xl, alturaLinha(y0, passo, l))) g.linha2 = false;
        }
        if (nossa) P.acertou = px21ponteiro::agora();
    }
    if (!g.pagina) {
        if (accept) idx = int(idxPc) + 1;
        if (idx > 0 && tem2()) wf(ram, args + 4u, y + alturaLinha(y0, passo, float(idx)) - (y0 + passo * float(idx))); // V80xu: abre espaco
        if (num == 13 && tem2()) {
            const char *const n1 = px21janela::tecladoEmUso() ? "Keyboard" : "Controller";
            if (!g.feito1 && garantirBloco(ram, ctx, rt, obj)) { // as duas linhas de controle, uma vez por passada
                g.feito1 = true; const bool s1 = cursor == 1u && !g.linha2;
                if (g.linha2 || !s1) escrever(ram, ctx, rt, xl, alturaLinha(y0, passo, 1.0f), 1.0f, 1.0f, 1.0f, n1);
                escrever(ram, ctx, rt, xl, y0 + passo * 2.0f * 7.0f / 8.0f, 1.0f, 1.0f, g.linha2 ? 0.0f : 1.0f, "Controller 2", g.linha2);
                if (s1) { wf(ram, g.bloco, 1.0f); wf(ram, g.bloco + 4, 1.0f); wf(ram, g.bloco + 8, 0.0f); if (auto c = rt->lookupFunction(px21end::E_16EB50)) chamar(ram, ctx, rt, c, obj, g.bloco, px21end::E_16EB50); }
            }
            if (cursor == 1u && !g.linha2) trocarTexto(ram, ctx, rt, obj, args, n1); else voltar(ctx);
            wf(ram, args + 4u, y); return;
        }
        if (accept && !g.desenhado && garantirBloco(ram, ctx, rt, obj)) {
            g.desenhado = true; // a nossa linha logo abaixo do "Subtitles" (o "Accept" desceu uma linha)
            escrever(ram, ctx, rt, xl, alturaLinha(y0, passo, float(idxPc)), 1.0f, 1.0f, cursor == idxPc ? 0.0f : 1.0f, "PC Settings", cursor == idxPc);
            if (auto c = rt->lookupFunction(px21end::E_16EB50)) { // devolve a cor do "Accept" (amarelo se selecionado)
                const bool selA = cursor == idxPc + 1;
                wf(ram, g.bloco, 1.0f); wf(ram, g.bloco + 4, 1.0f); wf(ram, g.bloco + 8, selA ? 0.0f : 1.0f);
                chamar(ram, ctx, rt, c, obj, g.bloco, px21end::E_16EB50);
            }
        }
        if (num == 13 && px21janela::tecladoEmUso()) { trocarTexto(ram, ctx, rt, obj, args, "Keyboard"); return; } // V80xu: sem controle no slot 1
        PX21_FN_16DEE8(ram, ctx, rt); wf(ram, args + 4u, y);
        return;
    }
    // sub-pagina aberta: os itens do jogo nao aparecem; no lugar do ultimo ("Accept") vem a lista do PC
    const float centro = xl * (1.0f - suave(g.abre)); // V80xu: 0 = meio da tela
    if (!item) { wf(ram, args, x * (1.0f - suave(g.abre))); PX21_FN_16DEE8(ram, ctx, rt); wf(ram, args, x); return; } // rodape: vai junto para o meio
    if (num == 11) { // titulo "Options" -> "PC Settings" na fonte grande do jogo
        if (garantirBloco(ram, ctx, rt, obj)) {
            const uint32_t o = g.bloco + 0x40, t = g.bloco + 0x80;
            const std::string tituloV80zd = px21idioma::T(g.aba < 0 ? "PC Settings" : kNomeAba[g.aba]); const char *const titulo = tituloV80zd.c_str(); // V80xt, V80zd
            std::memcpy(ram + (t & kRam), titulo, std::strlen(titulo) + 1);
            for (uint32_t l = 0; l < 8; ++l) w32(ram, o + l * 8, t);
            wf(ram, g.bloco, x); wf(ram, g.bloco + 4, y); w32(ram, g.bloco + 8, o);
            chamar(ram, ctx, rt, PX21_FN_16DEE8, obj, g.bloco);
        }
        voltar(ctx);
        return;
    }
    if (!accept || g.desenhado || !garantirBloco(ram, ctx, rt, obj)) { voltar(ctx); return; }
    g.desenhado = true;
    // V80rk: duas colunas fixas (nome alinhado a esquerda, valor alinhado a esquerda numa segunda coluna): o nome nao anda e o valor
    // cresce para a direita conforme o tamanho
    // V80xu: bloco no meio da moldura, texto 1,2x; no maximo kJanela linhas + "Back" no passo do jogo, meia linha abaixo da borda de cima.
    // Com mais opcoes a lista desliza e as linhas somem/aparecem nas pontas; trocar de pagina desliza de lado.
    const float ent = suave(g.entra), cx = centro + g.lado * 60.0f * (1.0f - ent), colNome = cx - 165.0f, colValor = cx + 50.0f;
    const int nBack = linhas(), vis = std::min(nBack, kJanela); std::string rein; // rein = o que so vale na proxima abertura
    const float yIni = y0 + passo * ((g.tela == &kTelas[0] ? 0.6f : 0.0f) /* a lista da pausa ja comeca mais baixa */ + 0.5f * float(kJanela - vis)), yBack = yIni + passo * float(vis);
    g.mult = 1.2f; int sobMouse = -1; // V80zzg
    for (int l = 0; l < nBack; ++l) {
        const int o = opcao(l); const bool sel = l == g.item, trav = o >= 0 && px21menu::fixa(o); const float p = float(l) - g.rolagem;
        if (o >= 0 && px21menu::reinicia(o) && !trav && l < nBack - 0) rein += (rein.empty() ? "" : " ") + px21idioma::T(px21menu::nomeJogo(o));
        const float fora = std::max(-p, p - float(vis - 1)); g.alfa = ent * std::clamp(1.0f - 1.8f * fora, 0.0f, 1.0f);
        if (g.alfa < 0.02f) continue;
        const float yy = yIni + passo * p;
        if (fora < 0.2f && perto(cx + 10.0f, yy, 190.0f, passo * 0.5f)) sobMouse = l; // V80zzg
        if (o < 0) { escrever(ram, ctx, rt, cx, yy, 1.0f, 1.0f, sel ? 0.0f : 1.0f, kNomeAba[l], sel); continue; }
        const float r = trav ? 0.5f : 1.0f, b = sel && !trav ? 0.0f : (trav ? 0.5f : 1.0f);
        escrever(ram, ctx, rt, colNome, yy, r, r, b, px21idioma::T(px21menu::nomeJogo(o)) + ":", sel && !trav, true);
        escrever(ram, ctx, rt, colValor, yy, r, r, b, px21menu::valorJogo(o), sel && !trav, true);
    }
    // V80xw: setinha de "tem mais" na ponta da lista que esconde opcoes (balanca devagar)
    const float balanco = 2.0f * std::sin(float(relogio60()) * 0.12f), resto = float(nBack - vis) - g.rolagem;
    if (g.aba >= 0 && resto > 0.02f) { g.alfa = ent * std::min(1.0f, resto); escrever(ram, ctx, rt, cx + 160.0f, yIni + passo * float(vis - 1) + balanco, 0.6f, 1.0f, 0.2f, "v"); }
    if (g.aba >= 0 && g.rolagem > 0.02f) { g.alfa = ent * std::min(1.0f, g.rolagem); escrever(ram, ctx, rt, cx + 160.0f, yIni - balanco, 0.6f, 1.0f, 0.2f, "^"); }
    g.alfa = ent;
    if (perto(cx, yBack, 90.0f, passo * 0.5f)) sobMouse = nBack;
    if (sobMouse >= 0 && sobMouse != g.item) { g.item = sobMouse; g.som = kMudar; } // V80zzg
    g.linhaMouse = sobMouse; vistaTelaMouse();
    escrever(ram, ctx, rt, cx, yBack, 1.0f, 1.0f, g.item == nBack ? 0.0f : 1.0f, "Back", g.item == nBack);
    g.mult = 1.0f;
    if (!rein.empty()) escrever(ram, ctx, rt, centro, y0 + passo * 8.7f /* V80wr: era 8, em cima do "Exit" */, 0.6f, 0.6f, 0.6f, rein + ": " + px21idioma::T("on restart"));
    g.alfa = 1.0f;
    voltar(ctx);
}

} // namespace

bool ligado() {
    return true;
}

PS2Runtime::RecompiledFunction lookup(uint32_t pc) {
    if (pc == px21end::E_16FF88 || (pc & ~0xFFu) == px21end::E_195A00) { // V80zzg: ponteiro dos menus
        if (!px21ponteiro::ligado() || !ligado()) return nullptr;
        switch (pc) { case px21end::E_16FF88: return buscarEntidade; case px21end::E_195A50: return ponteiroPos; case px21end::E_195A48: return ponteiroTipo; case px21end::E_195AD0: return ponteiroValido; default: return nullptr; }
    }
    if (pc == px21end::E_16E2B0) return ligado() && px21ponteiro::ligado() ? displayTextLeft : nullptr; // V80zzg
    if (pc == px21end::E_16C660) return ligado() ? enviarMensagem : nullptr; // V80zzj
    if (pc == px21end::E_16DBC0) return ligado() ? displayTextString : nullptr; // V80zzj
    if (pc != px21end::E_16DEE8 || !ligado()) return nullptr;
    return displayText;
}

// PX21 V80rz: RAM do EE para sincronizarLargura antes de o menu de opcoes aparecer (g.ram so vem com o menu)
static uint8_t *g_ramV80rz = nullptr;
void informarRam(uint8_t *ram) { g_ramV80rz = ram; }
// V80rm/V80rz: a variavel de sistema 5 (campo +4 do objeto em [0x266D14], o "16:9" do jogo) acompanha a proporcao do PC. Alem dos
// roteiros, 11 funcoes de texto/HUD ainda a leem (multiplicam por 0,75 quando ligada: 0x1060D0, 0x1A3CB0, 0x18F150...). Antes (V80rm)
// o campo so era acertado com a pagina "PC Settings" aberta e depois de soltar o botao: ao abrir a pagina em 16:9 o texto saia
// largo por ~7 quadros e depois encolhia (teste 04/12, fotos_menu_pc_abrir_16_9 2493..2500), e fora da pagina o campo podia
// ficar com o valor do jogo salvo. Agora e acertado em toda leitura do controle (porta 0, thread do jogo), desde o inicio.
static void sincronizarLargura() {
    uint8_t *ram = g.ram ? g.ram : g_ramV80rz;
    if (!ram) return;
    px21idioma::quadro(ram); // V80zd: troca de idioma
    const uint32_t sis = r32(ram, px21end::E_266D14), quer = px21menu::imagemLarga() ? 1u : 0u;
    if (sis && sis < 0x2000000u && r32(ram, sis + 4u) != quer) w32(ram, sis + 4u, quer);
}

void controle(uint8_t *d, int porta) {
    if (!ligado()) return;
    if (porta == 0) { if (!g.pagina) g.linhaMouse = -1; mouse(d); sincronizarLargura(); ++g.leituras; } // V80rz, V80zzg
    else if (!px21janela::controle(1)) { g.antes[1] = 0xFFFF; g.engolir[1] = false; return; } // V80zv: ninguem no controle 2
    // V80xt: o analogico esquerdo tambem anda na pagina (a direcao mais forte; liga em 3/4 e solta em 1/4 do curso)
    static uint16_t dirPorta[2] = {0, 0}; uint16_t &dirAnalogico = dirPorta[porta]; // V80zv
    const int ax = int(d[6]) - 128, ay = int(d[7]) - 128, forca = std::max(std::abs(ax), std::abs(ay));
    if (forca < 32) dirAnalogico = 0;
    else if (forca >= 80 && !dirAnalogico) dirAnalogico = std::abs(ax) > std::abs(ay) ? (ax > 0 ? 0x0020 : 0x0080) : (ay > 0 ? 0x0040 : 0x0010);
    const uint16_t agora = uint16_t((d[2] | (d[3] << 8)) & ~dirAnalogico);
    const uint16_t novo = uint16_t(~agora & g.antes[porta]); // borda de descida (ativo em 0)
    g.antes[porta] = agora;
    const bool visivel = g.obj && relogio60() - g.ultimaVista < 8.0; // V80sl: 8/60 s sem desenho = a tela saiu
    if (g.engolir[porta]) { // o botao que abriu/fechou ainda esta apertado: o jogo nao pode ve-lo (o triangulo sairia da tela de opcoes)
        if (agora == 0xFFFF) g.engolir[porta] = false;
        else { d[2] = d[3] = 0xFF; d[4] = d[5] = d[6] = d[7] = 0x80; return; } // V80xt: nem o analogico
    }
    constexpr uint16_t CIMA = 0x0010, DIR = 0x0020, BAIXO = 0x0040, ESQ = 0x0080, TRI = 0x1000, CIRC = 0x2000, X = 0x4000;
    if (caixaSair()) { // V80zzj: esquerda/direita escolhem, X confirma, triangulo ou circulo = nao; o jogo nao ve nada
        if ((novo & (DIR | ESQ)) != 0) { const bool s = (novo & ESQ) != 0; if (s != sair.sim) { sair.sim = s; sair.som = 1; } }
        if (novo & X) { fecharCaixaSair(sair.sim); g.engolir[porta] = true; } else if (novo & (TRI | CIRC)) { fecharCaixaSair(false); g.engolir[porta] = true; }
        d[2] = d[3] = 0xFF; d[4] = d[5] = d[6] = d[7] = 0x80; return;
    }
    if (!g.pagina && visivel && g.ram && tem2() && !g.quer2) { // V80xu: a linha "Controller 2", que o roteiro do jogo nao conhece
        const uint32_t cursor = r32(g.ram, r32(g.ram, g.obj + 0x1F8u) + g.tela->varCursor * 4u);
        // o analogico vira direcional aqui, para o jogo e nos andarmos no mesmo instante
        d[6] = d[7] = 0x80; d[2] = uint8_t(agora); d[3] = uint8_t(agora >> 8);
        const auto ficar = [&] { g.som = kMudar; g.selDesde = relogio60(); g.engolir[porta] = true; d[2] = d[3] = 0xFF; }; // o jogo nao ve este toque
        if (cursor == 1u && !g.linha2 && (novo & BAIXO)) { g.linha2 = true; ficar(); return; }
        if (cursor == 1u && g.linha2 && (novo & CIMA)) { g.linha2 = false; ficar(); return; }
        if (cursor == 1u && g.linha2 && (novo & BAIXO)) { g.linha2 = false; return; }       // o jogo desce para "Vibration"
        if (cursor == 2u && (novo & CIMA)) { g.linha2 = true; g.selDesde = relogio60(); return; } // o jogo sobe para "Controller"; nos paramos na 2
        if (cursor == 1u && g.linha2 && (novo & X)) { g.quer2 = true; g.viuTela = false; g.quer2Desde = relogio60(); return; } // o jogo abre a tela de botoes
    }
    if (!g.pagina) {
        if (!visivel || !(novo & X)) return;
        // so abre com o cursor do jogo na nossa linha (var0E do objeto de opcoes); a leitura e na RAM do EE pela thread do jogo
        uint8_t *ram = g.ram;
        if (!ram) return;
        if (!g.tela) return;
        const uint32_t vars = r32(ram, g.obj + 0x1F8u);
        if (r32(ram, vars + g.tela->varCursor * 4u) != g.tela->indicePc) return;
        g.apiAntes = px21menu::valor(0); // V82a
        g.pagina = true; g.item = 0; g.aba = -1; g.topo = 0; g.rolagem = 0.0f; g.entra = 0.0f; g.lado = 0.0f; g.engolir[porta] = true; g.som = kEscolher; // V80xt
        d[2] = d[3] = 0xFF; d[4] = d[5] = d[6] = d[7] = 0x80;
        return;
    }
    if (!visivel) { g.pagina = false; if (g.mudou) { px21menu::salvarOpcoes(); g.mudou = false; } return; }
    const int n = linhas(); // + "Back"
    if (novo & BAIXO) { g.item = (g.item + 1) % (n + 1); g.som = kMudar; }
    if (novo & CIMA) { g.item = (g.item + n) % (n + 1); g.som = kMudar; }
    if (g.item < n) g.topo = std::clamp(g.topo, std::max(0, g.item - kJanela + 1), g.item); // V80xu: a linha escolhida fica sempre a vista
    const bool sair = (novo & (TRI | CIRC)) || (g.item == n && (novo & X));
    if (sair) { // V80xt: da pagina volta para a lista; da lista, para as opcoes do jogo
        g.som = kVoltar;
        if (g.aba >= 0) { g.item = g.aba; g.aba = -1; g.topo = 0; g.rolagem = 0.0f; g.entra = 0.0f; g.lado = -1.0f; } else { g.pagina = false; g.engolir[porta] = true; }
        if (g.mudou) { px21menu::salvarOpcoes(); g.mudou = false; }
        if (!g.pagina) perguntarReiniciar(); // V82a: uma vez so, ao sair da pagina
    } else if (g.item < n && g.aba < 0) {
        if (novo & X) { g.aba = g.item; g.item = 0; g.topo = 0; g.rolagem = 0.0f; g.entra = 0.0f; g.lado = 1.0f; g.som = kEscolher; }
    } else if (const int o = g.item < n ? opcao(g.item) : -1; o >= 0 && !px21menu::fixa(o)) {
        if (novo & (DIR | X)) { px21menu::mudar(o, +1); g.mudou = true; g.som = kMudar; }
        if (novo & ESQ) { px21menu::mudar(o, -1); g.mudou = true; g.som = kMudar; }
    }
    d[2] = d[3] = 0xFF; d[4] = d[5] = d[6] = d[7] = 0x80; // o jogo nao ve os botoes enquanto a sub-pagina esta aberta
}

} // namespace px21opcoesjogo
