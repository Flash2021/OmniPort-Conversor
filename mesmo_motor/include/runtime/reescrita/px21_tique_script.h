// PX21 V80rv (etapa 10, logica pelo tempo): OS SCRIPTS DE COMPORTAMENTO NO TIQUE PARA O QUAL FORAM FEITOS (pulos e golpes iguais ao
// original com a logica a 60 / 120 / 144 / sem limite). Conferido 03/12/2026: curvas do pulo (altura 0x2D69F4, relogio da animacao
// 0x143FD08) a 60 iguais as de 30; golpes com as mesmas poses e a mesma duracao (§64.490).
// O jogo fez a luta a 30 quadros/s (pede 2 batidas por quadro): os scripts das entidades (Ben, aliens, inimigos; maquina sub_00193B00
// chamada pela sub_00160D40) contam o tempo em EXECUCOES (esperas, contadores, somas) e a lista de gatilhos da entidade (sub_00163DE0)
// tem gatilhos por CONTAGEM DE QUADROS. A 60 tudo isso corria o dobro.
// Regra (so quando o jogo roda ACIMA do ritmo pedido: luta com a logica a 60; menus e a logica a 30 ficam exatamente como o original):
//  - tique = batidas pedidas / 60 s; a decisao "este quadro tem tique" e feita uma vez por quadro do jogo, na leitura do controle
//    (porta 0), pelo relogio do PC entre as leituras;
//  - o script de cada entidade roda so nos quadros com tique, no maximo 1x por tique (rodar);
//  - durante o script, o dt do motor (float 0x266CC4 e microssegundos 0x266CC8) vale o tempo do tique (aplicarDtTique/restaurarDtTique;
//    a chamada pode rodar depois pelo despachante: restaurado na volta, label_161140);
//  - o controle que o jogo ve so muda nos quadros com tique (um aperto curto nao cai num quadro sem script);
//  - os gatilhos por contagem de quadros so descontam nos tiques (avaliaGatilhos; sub_00163DE0 0x163edc/0x163f18): sem isso o evento de
//    atualizacao era postado 2x por tique e o bloco da animacao rodava 2x;
//  - fisica, deslocamento, animacoes e imagem seguem a cada quadro pelo dt do motor: o movimento continua a 60.
// PX21_TIQUE_SCRIPT=0 desliga (comparacao). Historico das versoes 1-9 em removidos_8i/V80rv e na CONTINUIDADE §64.490.
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <chrono>
#include <cmath> // V80sa
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>
#include <string>
#include "runtime/reescrita/px21_passo_jogo.h"
#include "runtime/reescrita/px21_2d_larga.h" // V80zzc: escritor
#include "runtime/reescrita/px21_ritmo_quadros.h" // V80rx
#include "ps2_runtime.h"        // V80rx: R5900Context/getRegU32 (repeticao do texto)
#include "ps2_runtime_macros.h" // V80rx: SET_GPR_U32

namespace px21tique {


// V80rv (2a versao): o tique e UM SO por quadro do jogo, decidido na leitura do controle (porta 0, uma vez por quadro), e o controle
// que o jogo ve so muda nos quadros com tique. Motivo (teste 2026-12-02): com o tique por entidade, o aperto do X caiu num quadro sem
// tique; no seguinte ja nao era "apertado agora" e o script nunca viu: o pulo nao saiu. Agora a mudanca do controle aparece sempre no
// quadro em que o script roda (como no original, onde todo quadro tinha tique). Tempo entre leituras = relogio do PC.
struct Global { bool tique = true; float acumulado = 0.0f; std::chrono::steady_clock::time_point ultima{}; bool temUltima = false;
                uint8_t visto[6] = {0xFF, 0xFF, 0x80, 0x80, 0x80, 0x80}; bool temVisto = false;
                bool acima = false; uint64_t numeroTique = 1; // V80rv (5a): acima do pedido? / numero do tique atual
                float dtQuadro = 1.0f / 60.0f; float dtReal = 1.0f / 60.0f; float sobraCompasso = 0.0f; // V80tg
                float tiqueMedio = 0.0f; // PX21 V80so: intervalo real medio entre tiques (s)                // V80rx: tempo real do ultimo quadro (entre leituras do controle)
                std::unordered_map<uint32_t, uint64_t> rodouNo;       // entidade -> tique em que o script dela ja rodou
                // V80rx: TEXTO em modo imediato (sub_0016D8D0, chamada pelas nativas dos scripts, ex. 0x16DEE8) pedido no tique
                struct Texto { uint32_t a0 = 0, gp = 0; float f12 = 0, f13 = 0; uint32_t estado[10] = {}; uint32_t cor = 0; uint32_t fn = px21end::E_16D8D0; // V80ry: fn = qual das 3 funcoes de texto
                               char str[96] = {}; uint32_t nStr = 0; }; // V80ry: o proprio texto (o script formata numeros num buffer temporario)
                uint32_t entAtual = 0;                                 // entidade cujo script esta rodando (0 = nenhuma)
                std::unordered_map<uint32_t, std::vector<Texto>> textos; // entidade -> textos do ultimo tique
                std::vector<Texto> repetindo;
                // PX21 V80si: dono dos textos guardados (registro do script em entidade+0x1E8 e tique em que foram pedidos); ver textosDe
                struct DonoTextos { uint32_t registro = 0; uint64_t tique = 0; };
                std::unordered_map<uint32_t, DonoTextos> donoTextos;
                bool camMexida = false; // V80zze: constantes do roteiro da camera ajustadas ao FPS
                bool livreAgora = false; // V80ry: a entidade atual roda em todo quadro (dt do quadro, sem o dt do tique)
                // V80ry: scripts livres do tique pelo NOME (ver livrePeloNome): entidade -> (registro do script, livre?)
                struct NomeVisto { uint32_t registro = 0; bool livre = false; };
                std::unordered_map<uint32_t, NomeVisto> livresPeloNome;
                const uint8_t *ram = nullptr; };                       // textos sendo repetidos agora (indice no $t9 da chamada)
inline Global &g() { static Global x; return x; }
// PX21 V80zzd: a contagem de golpes de cada jogador (rotulo e numero) e a leitura em que apareceu por ultimo (px21_combo_ponte.h)
struct Combo { std::vector<Global::Texto> v; uint32_t registro = 0; uint64_t visto = 0; std::chrono::steady_clock::time_point quando{}; bool esperaNumero = false; };
inline std::unordered_map<uint32_t, Combo> &combos() { static std::unordered_map<uint32_t, Combo> m; return m; }
inline uint64_t &leituras() { static uint64_t n = 0; return n; }

// PX21 V80sj (teste do usuario 06/12/2026: com PX21_TIQUE_SCRIPT=0 e FPS alto o cabelo do Chama, o rosto/nucleo do boss e a bola
// ficam certos; com o script no tique, nao). Pecas e efeitos que sao OUTRAS entidades presas ao osso de um dono (cabelo, nucleo,
// capsula, brilhos) se grudam pelas nativas ass_MoveToStratBone/ass_MoveToMyStratBone[Index]/ass_AlignToBone[Index] (0x175A58..
// 0x175BF8), chamadas pelo script DELAS: so no tique. O dono anda/anima em todo quadro e a peca ficava no lugar do ultimo tique.
// Agora, nos quadros sem tique, essas nativas sao chamadas de novo para a entidade, com os mesmos argumentos do tique (so o
// grudar se repete; o resto do script continua pelo tempo). PX21_REGRUDAR=0 desliga.
struct NativaRep { uint32_t fn = 0; uint32_t args[8] = {}; };
inline std::unordered_map<uint32_t, std::vector<NativaRep>> &nativasRep() { static std::unordered_map<uint32_t, std::vector<NativaRep>> m; return m; }
inline bool nativaDeGrudar(uint32_t fn) {
    switch (fn) { case px21end::E_175A58: case px21end::E_175AD0: case px21end::E_175B10: case px21end::E_175B60: case px21end::E_175B80: case px21end::E_175BF8: return true; default: return false; }
}
// na chamada de cada nativa de script (sub_00193B00): guarda as de grudar feitas no tique
// PX21 V80tf (parede invisivel da fase do chefe fantasma; repeticao parede_te2 101917): o script do Ben chama ass_ForceInsideRegion
// (0x168040 -> func_145AC0/func_146DB8) no tique: o poligono da regiao prende o personagem e, para escolher a borda, usa a posicao do
// comeco da atualizacao (+0x240). O deslocamento da animacao (+0x2D0, sub_00160D40 0x1610e0) anda em TODO quadro e a trava so no
// tique -> entre os tiques o Ben saia da regiao; no tique seguinte o +0x240 ja estava fora, nenhuma borda era cruzada e a funcao o
// jogava no vertice mais proximo (9,30; 5,60), 4,7 unidades para tras no meio do pulo. Regra: quem chamou ass_ForceInsideRegion no
// ultimo tique a chama de novo em todo quadro sem tique, depois do passo do quadro (como no original, uma vez por atualizacao; e uma
// conta do estado atual, sem contador). PX21_REGIAO_QUADRO=0 desliga.
inline std::unordered_map<uint32_t, uint64_t> &regiaoNoTique() { static std::unordered_map<uint32_t, uint64_t> m; return m; }
inline bool regiaoNoQuadro(uint32_t ent) {
    auto it = regiaoNoTique().find(ent); return it != regiaoNoTique().end() && g().numeroTique <= it->second + 1u;
}
// PX21 V80zze (usuario 24-25/12/2026: "a porta abre, fecha e abre" e a rampa, so com a logica a 60; a 30 certo). Registro da camera nas duas
// velocidades (partida_1232): os roteiros "Camera"/"PathCamera" rodam em todo quadro (V80ry), mas as suavizacoes deles sao uma FRACAO FIXA por
// atualizacao (na porta: posicao = VecLerp(posicao, destino, 0,05)), sem o tempo do quadro. A 60 eram duas por quadro original: a camera chegava
// na porta no dobro da velocidade e mostrava o comeco, que no original acontece fora da tela. Aqui a fracao t vira 1-(1-t)^r, r = parte do quadro
// original que este quadro vale (0,5 a 60; 1 a 30): duas atualizacoes dao exatamente o passo original, em qualquer FPS. Passos fixos (GoTowardsF)
// e o -0,05 da entrada: x r; multiplicacoes (0,9 e 0,85): ^r. Vale pelo endereco relativo dentro do roteiro (igual em todas as fases: conferido),
// com a palavra da chamada conferida; diferente = nao mexe. A 30 nada muda. PX21_CAMERA_FRACAO=0 desliga; PX21_DIAG_CAMERA_FRACAO=1 mostra.
inline void fracaoCamera(uint8_t *ram, uint32_t ent, uint32_t fn, uint32_t a1, uint32_t pc) {
    if (!ram || !ent) return;
    const Global &G = g(); if (!G.livreAgora && !G.camMexida) return; // so os roteiros livres do tique (camera)
    auto r32 = [&](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    auto w32f = [&](uint32_t a, float f) { std::memcpy(ram + (a & 0x1FFFFFCu), &f, 4); };
    const uint32_t reg = r32(ent + 0x1E8u) & 0x1FFFFFFu; if (reg < 0x100000u) return;
    const uint32_t hash = r32(reg + 0x10u); const bool cam = hash == 0xC55EB1D6u, path = hash == 0xAAA8BC8Bu; if (!cam && !path) return;
    const uint32_t base = r32(reg + 0xCu) & 0x1FFFFFFu; if (base < 0x100000u) return;
    const int pedidas = std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed));
    const float r = G.acima && G.livreAgora ? std::min(1.0f, std::max(0.01f, G.dtQuadro * 60.0f / float(pedidas))) : 1.0f;
    if (cam) { // constantes dentro do roteiro: 5d484800/5d4a4a00 (x 0,9), 5d7a7a00 (x 0,85), 5c6f1500 (- 0,05)
        struct K { uint32_t em, pal; float v; bool mult; }; static const K ks[] = {{0x144u, 0x5D484800u, 0.9f, true}, {0x164u, 0x5D4A4A00u, 0.9f, true}, {0x634u, 0x5D7A7A00u, 0.85f, true}, {0x1054u, 0x5C6F1500u, 0.05f, false}};
        static float rAnt = 1.0f, val[4] = {0.9f, 0.9f, 0.85f, 0.05f}; // a conta so quando o ritmo muda; a gravacao confere sempre (fase recarregada no mesmo lugar)
        if (r != rAnt) { rAnt = r; for (int k = 0; k < 4; ++k) val[k] = r == 1.0f ? ks[k].v : ks[k].mult ? std::pow(ks[k].v, r) : ks[k].v * r; }
        for (int k = 0; k < 4; ++k) if (r32(base + ks[k].em) == ks[k].pal) { uint32_t b; std::memcpy(&b, &val[k], 4); if (r32(base + ks[k].em + 4u) != b) w32f(base + ks[k].em + 4u, val[k]); }
        // PX21 V80zzn (usuario 26/12/2026, 11_04: "um efeito de impacto na camera que ocorre exageradamente quando o boss pisa no chao"): no tremor o
        // roteiro soma a posicao um empurrao ao acaso (RndF x forca) por ATUALIZACAO, e a suavizacao acima puxa de volta. A 60 eram dois empurroes
        // por quadro original, com a volta de cada um pela metade: tremia mais longe, no dobro da velocidade, e a camera passava por baixo do chao.
        // Agora o empurrao so entra no quadro do tique (30/s); nos outros a soma (+1380, 776f6f6c) vira copia da variavel nela mesma (instrucao 0a; a 32 grava um numero). Com a volta
        // ja dividida pelo tempo, a conta fica a do original em qualquer FPS. O trecho e igual nas 29 cameras. PX21_TREMOR_TIQUE=0 desliga.
        const uint32_t soma = r32(base + 0x1380u);
        if ((soma == 0x776F6F6Cu || soma == 0x0A6FFF6Fu) && r32(base + 0x137Cu) == 0x426F1010u && r32(base + 0x1384u) == 0x436F1010u) {
            const uint32_t quer = r < 1.0f && !G.tique ? 0x0A6FFF6Fu : 0x776F6F6Cu;
            if (quer != soma) std::memcpy(ram + ((base + 0x1380u) & 0x1FFFFFCu), &quer, 4);
        }
        g().camMexida = r != 1.0f;
    }
    if (r >= 1.0f) return;
    const bool vetor = fn == px21end::E_17F0A8 || fn == px21end::E_17F370, lerp = fn == px21end::E_17F080 || fn == px21end::E_17F318, passo = fn == px21end::E_17F6A0; if (!vetor && !lerp && !passo) return;
    uint32_t em = 0; for (uint32_t d = 4; d <= 12 && !em; d += 4) if ((r32(pc - d) & 0x1FFFFFFu) == fn && (r32(pc - d - 4u) >> 25) == 0x40u) em = pc - d - 4u;
    if (!em) return;
    struct C { uint32_t em, pal; };
    static const C cs[] = {{0x15Cu, 0x81499D00u}, {0x1C4u, 0x81387A00u}, {0x1E4u, 0x813A7A00u}, {0x260u, 0x81397A00u}, {0x2ACu, 0x81417A00u}, {0x3DCu, 0x819D9D00u}, {0x404u, 0x819D9D00u}, {0x64Cu, 0x817A7A00u},
        {0x1158u, 0x816F6F00u}, {0x1170u, 0x816F6F00u}, {0x1228u, 0x816F6F00u}, {0x1240u, 0x816F6F00u}, {0x1258u, 0x816F6F00u}, {0x1270u, 0x816F6F00u}, {0x1290u, 0x816F6F00u}, {0x12A8u, 0x816F6F00u}, {0x12C0u, 0x816F6F00u}, {0x12D8u, 0x816F6F00u}, {0x1330u, 0x816F6F00u}};
    const uint32_t rel = (em & 0x1FFFFFFu) - base, pal = r32(em); bool nosso = path && rel == 0x524u && pal == 0x811A2E00u;
    if (cam) for (const C &c : cs) if (c.em == rel && c.pal == pal) { nosso = true; break; }
    if (!nosso) return;
    const uint32_t at = a1 + (vetor ? 0x18u : 8u); float t; const uint32_t bits = r32(at); std::memcpy(&t, &bits, 4);
    float n = t; if (passo) n = t * r; else if (t > 0.0f && t < 1.0f) n = 1.0f - std::pow(1.0f - t, r);
    w32f(at, n);
}
// PX21 V81a (usuario 27/12/2026: "um efeito de atordoado na cabeca deles esta piscando"). O roteiro "Stunned" gruda no osso da cabeca e DEPOIS
// sobe e avanca (ass_MoveToStratBone + ass_MoveUp + ass_MoveForward). Nos quadros sem tique so o grudar se repetia: o efeito pulava entre o osso
// e o lugar certo a cada quadro. Agora os deslocamentos relativos feitos depois do grudar tambem se repetem, na ordem (sao contas do estado
// atual, sem contador). Vale para todo efeito grudado. PX21_REGRUDAR_MOVER=0 desliga. Portavel.
inline bool nativaDeMover(uint32_t fn) {
    switch (fn) { case px21end::E_168BB8: case px21end::E_168C50: case px21end::E_168CE8: case px21end::E_168D80: case px21end::E_168E18: case px21end::E_168EB0: case px21end::E_168F48: case px21end::E_168FD0:
        case px21end::E_169058: case px21end::E_1690E8: case px21end::E_169178: case px21end::E_169190: return true; default: return false; }
}
// PX21 V81a: de quem o roteiro em execucao falou por ultimo neste tique (ass_GetStratAddr; osso: sub_00174E08). As particulas de vida curta que
// ele cria em seguida acompanham esse objeto/osso entre os tiques (px21_particulas_tempo.h).
struct Referencia { uint32_t deQuem = 0; uint32_t objeto = 0; uint32_t ossoDe = 0, osso = 0; bool temOsso = false; };
inline Referencia &referencia() { static Referencia r; return r; }
inline void aoPedirObjeto(uint32_t ent, uint32_t fn, const uint8_t *ram, uint32_t a2) {
    if (fn != px21end::E_16FF88 || !ent || !g().acima || !g().tique || a2 < 0x100000u) return;
    Referencia &r = referencia(); if (r.deQuem != ent) { r = Referencia{}; r.deQuem = ent; }
    std::memcpy(&r.objeto, ram + (a2 & 0x1FFFFFCu), 4);
}
inline void aoPedirOsso(uint32_t dono, uint32_t indice) { // entrada da sub_00174E08 (posicao de um osso)
    const uint32_t ent = g().entAtual; if (!ent || !g().acima || !g().tique || indice > 255u) return;
    Referencia &r = referencia(); if (r.deQuem != ent) { r = Referencia{}; r.deQuem = ent; }
    r.ossoDe = dono & 0x1FFFFFFu; r.osso = indice; r.temOsso = true;
}
inline void aoChamarNativa(const uint8_t *ram, uint32_t ent, uint32_t fn, uint32_t a1) {
    Global &G = g();
    if (nativaDeMover(fn)) { // V81a: so depois de um grudar deste tique; cada chamada conta (pode haver duas iguais)
        if (!G.acima || !G.tique || !ent || G.entAtual != ent) return;
        auto it = nativasRep().find(ent); if (it == nativasRep().end() || it->second.empty() || it->second.size() >= 12) return;
        NativaRep n; n.fn = fn; std::memcpy(n.args, ram + (a1 & 0x1FFFFFCu), sizeof n.args); it->second.push_back(n); return;
    }
    if (fn == px21end::E_168040 && ent && G.tique && G.entAtual == ent) regiaoNoTique()[ent] = G.numeroTique; // V80tf
    // PX21 V80tc (usuario 11/12: "o cabelo do Chama ficou piscando"; HeadFlame = ass_GetStratAddr + ass_MoveToStratBone 0x175A58 +
    // ass_QuatToRot 0x17FF78 por execucao, PX21_DIAG_NATIVAS na repeticao 004138). Com os efeitos de volta ao tique (V80tb) o grudar
    // no osso ja se repetia em todo quadro, mas a CONVERSAO da orientacao (quaternio -> angulos usados no desenho, e o flag +0x1D0)
    // so no tique: nos quadros sem tique o fogo ficava com o osso novo e os angulos/modo velhos e virava de lado (sumia). Regra geral:
    // as conversoes ass_QuatToRot/ass_RotToQuat (0x180028) tambem se repetem, na mesma ordem, para quem se grudou a um osso NESTE tique
    // (sao funcoes do estado atual, sem contador: nao aceleram nada). PX21_REGRUDAR_GIRO=0 desliga.
    const bool conversao = (fn == px21end::E_17FF78 || fn == px21end::E_180028);
    if (!G.acima || !G.tique || !ent || G.entAtual != ent || !(nativaDeGrudar(fn) || conversao)) return;
    if (conversao) { auto it = nativasRep().find(ent); bool grudou = false;
        if (it != nativasRep().end()) for (const auto &n : it->second) grudou |= nativaDeGrudar(n.fn);
        if (!grudou) return; }
    auto &v = nativasRep()[ent];
    if (nativaDeGrudar(fn)) v.erase(std::remove_if(v.begin(), v.end(), [](const NativaRep &n) { return nativaDeMover(n.fn); }), v.end()); // V81a: grudou de novo, os deslocamentos de antes nao valem mais
    if (v.size() >= 8) return;
    for (auto &n : v) if (n.fn == fn) { std::memcpy(n.args, ram + (a1 & 0x1FFFFFCu), sizeof n.args); return; }
    NativaRep n; n.fn = fn; std::memcpy(n.args, ram + (a1 & 0x1FFFFFCu), sizeof n.args); v.push_back(n);
}
inline const std::vector<NativaRep> *nativasDe(uint32_t entidade);

inline uint32_t *herois(); inline void acharHerois(const uint8_t *ram); // V81a (mais abaixo)
inline void aoLerControle(uint8_t *data) {
    Global &G = g(); ++leituras(); // V80zzd
    if (G.ram) acharHerois(G.ram); // V81a
    struct Fim { uint8_t *d; ~Fim() { } } fimDiag{data}; // V80rx: o que o jogo recebe (depois do tique)
    const int pedidas = std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed));
    const int usadas = std::max(1, px21passo::batidasUsadas().load(std::memory_order_relaxed));
    const auto agora = std::chrono::steady_clock::now();
    // V80rv (3a versao): so quando o jogo roda MAIS RAPIDO do que pediu (luta com a logica a 60: pediu 2, usa 1). Nos menus (pediu 1),
    // no carregamento e com a logica a 30, todo quadro e tique, como o original (teste: com o relogio do PC nos menus, leituras mais
    // rapidas que 1/60 s seguravam o controle e o "Press Start" nunca chegava).
    // PX21 V80sk (usuario 06/12/2026: "o jogo esta acelerado... ate o menu do mapa dispara tao rapido que fica dificil de usar";
    // golpes com mais dano, objetos quebrando mais rapido). A regra acima so valia quando o jogo pedia MAIS batidas do que recebia
    // (pediu 2, usa 1). Quando ele pede 1 (60 por segundo: menus, mapa, e a luta com a "60 FPS Logic") e a tela roda a 144 ou sem
    // limite, pedidas == usadas: nenhum quadro ficava sem tique e TUDO rodava a 144 por segundo. Agora tambem pelo RELOGIO REAL:
    // se os quadros (media) duram menos que o tique pedido (pedidas/60 s), a logica fica no tique e a tela continua livre.
    // Com folga (liga abaixo de 88% do tique, desliga acima de 96%) para nao alternar em 59,94 Hz. PX21_TIQUE_RELOGIO=0 volta ao antigo.
    {
        static float media = 0.0f; static bool rapido = false; static std::chrono::steady_clock::time_point antes{}; static bool temAntes = false;
        const float t = float(pedidas) / 60.0f;
        if (temAntes) { float d = std::chrono::duration<float>(agora - antes).count(); d = std::min(std::max(d, 0.0f), 0.25f);
                        media = media > 0.0f ? media * 0.9f + d * 0.1f : d; }
        antes = agora; temAntes = true;
        if (media > 0.0f) { if (!rapido && media < t * 0.88f) rapido = true; else if (rapido && media > t * 0.96f) rapido = false; }
        G.acima = usadas < pedidas ;
    }
    // PX21 V80si: fora da logica acima do pedido (fim da fase, menus, mapa) nao ha repeticao: os textos guardados das entidades da
    // fase sao esquecidos (os enderecos sao reaproveitados pelas entidades seguintes)
    if (!G.acima && !G.textos.empty()) { G.textos.clear(); G.donoTextos.clear(); G.rodouNo.clear(); }
    if (!G.acima && !nativasRep().empty()) nativasRep().clear(); // V80sj
    if (!G.acima) { /* PX21 V80sk: antes "usadas >= pedidas" */ px21passo::tiqueAnterior().store(true, std::memory_order_relaxed); G.tique = true; G.acumulado = 0.0f; G.ultima = agora; G.temUltima = true; std::memcpy(G.visto, data + 2, 6); G.temVisto = true; return; }
    const float tique = float(pedidas) / 60.0f;
    float dt = G.temUltima ? std::chrono::duration<float>(agora - G.ultima).count() : tique;
    G.ultima = agora; G.temUltima = true;
    dt = std::min(std::max(dt, 0.0f), 0.25f);
    // PX21 V80sy: com o relogio da logica (px21ritmo::compassoAtivo) o quadro dura um numero INTEIRO de compassos (1/hz): o tique cai
    // sempre no mesmo quadro do ciclo (a 60: 1 sim, 1 nao) e o espalhar/particulas veem frações exatas, sem o tremor do relogio do PC
    G.dtReal = std::max(dt, 0.0005f); // V80tg: tempo real do quadro (a conta do dt do tique usa este)
    // PX21 V80tg (rodada pulo/golpe 11/12: a 144 com o PC a ~122 quadros/s o pulo aparecia ~1,5 tique atrasado). O arredondamento
    // para compassos inteiros (V80sy) transformava cada quadro de 1/122 s em 1/144 s: o espalhar andava 83% do passo por tique e a
    // imagem ficava atras da logica. Agora a diferenca do arredondamento fica guardada (sobraCompasso) e entra no quadro seguinte:
    // continua em compassos inteiros (1,1,2,1,...) e a soma bate com o tempo real. PX21_COMPASSO_SOBRA=0 volta ao V80sy.
    if (px21ritmo::compassoAtivo()) { const float c = 1.0f / float(px21ritmo::hzLogica());
        const float alvo = dt + (G.sobraCompasso );
        const float q = std::max(1.0f, std::round(alvo / c)) * c;
        G.sobraCompasso = std::min(std::max(alvo - q, -c), c) ; dt = q; }
    { static uint64_t marca = 0; const float ex = px21ritmo::segundosPorVBlank(marca); // PX21 V80xi: VBlanks inteiros (luta a 60)
      if (px21ritmo::passoExato() && ex > 0.0f) { dt = ex; G.sobraCompasso = 0.0f; } }
    G.dtQuadro = std::max(dt, 0.0005f); // V80rx
    if (dt >= tique * 0.95f) { G.acumulado = 0.0f; G.tique = true; }          // um tique por quadro (o original, inclusive lento)
    else {
        G.acumulado += dt;
        G.tique = G.acumulado >= tique * 0.95f;                                 // (5% de folga: 59,94 Hz e jitter)
        if (G.tique) { G.acumulado -= tique; if (G.acumulado < 0.0f) G.acumulado = 0.0f; if (G.acumulado > tique) G.acumulado = tique; }
    }
    px21passo::tiqueAnterior().store(G.tique, std::memory_order_relaxed); // V80rx: o indice da repeticao anda no tique
    if (G.tique) { std::memcpy(G.visto, data + 2, 6); G.temVisto = true; ++G.numeroTique;
        // PX21 V80so: intervalo REAL entre tiques (media), para o espalhar repartir o passo pelo tempo que o tique realmente dura
        static std::chrono::steady_clock::time_point tAnt{}; static bool tem = false;
        if (tem) { const float d = std::chrono::duration<float>(agora - tAnt).count();
                   if (d > 0.0f && d < 0.25f) G.tiqueMedio = G.tiqueMedio > 0.0f ? G.tiqueMedio * 0.9f + d * 0.1f : d; }
        if (px21ritmo::compassoAtivo() || px21ritmo::passoExato()) G.tiqueMedio = tique; // V80xi: + a 60 pelo VBlank // PX21 V80sy: o tique dura exatamente o pedido (relogio fixo)
        tAnt = agora; tem = true; }
    else if (G.temVisto) std::memcpy(data + 2, G.visto, 6);                    // sem tique: o jogo ve o controle do ultimo tique
}

// PX21 V80zzc (usuario 24/12/2026: "um delay horrivel para o personagem responder ao controle 2"): so o controle 1 era segurado ate o tique. O
// jogo calcula "acabou de apertar" a cada leitura; na luta a 60 os roteiros rodam em 1 de cada 2 leituras, e metade dos toques do controle 2
// caia na leitura em que ninguem olhava. Agora o 2 muda junto com o 1 (chamada logo depois da porta 0, com o tique do quadro ja decidido).
inline void aoLerControle2(uint8_t *data) {
    static uint8_t visto[6]; static bool tem = false; const Global &G = g();
    if (!G.acima || G.tique || !tem) { std::memcpy(visto, data + 2, 6); tem = true; } else std::memcpy(data + 2, visto, 6);
}

// true = rodar o script desta entidade neste quadro (a decisao do quadro, igual para todas).
// V80rv (5a): no maximo UMA vez por tique por entidade. Teste (vigia com $ra): a 60 o relogio da animacao do pulo era gravado 2x por
// tique pela funcao nativa 0x17F6xx chamada da maquina de scripts (ra 0x195258): o despachante retoma a sub_00160D40 e o script passava
// de novo pela chamada com o tique do quadro ainda ligado. A 30 (sem controle de tique) nada muda.
// V80ry (diagnostico, desligado): PX21_TIQUE_LIVRE=ent1,ent2 (hex) -> o script dessas entidades roda em TODO quadro (achar a camera);
// PX21_DIAG_ENTS=indice -> lista as entidades cujo script roda nesse indice da repeticao
// V80ry (pos-teste do usuario: "o modelo do XLR8 treme ao andar", 60 ou mais com a "60 FPS Logic"): quem andava de 2 em 2 quadros
// era a CAMERA. Medida (03/12/2026, 8 quadros seguidos do andar, diferenca so no cenario): com o tique 11490/1850/12743/1528...
// (a camera so andava no quadro do script); sem o tique ~10000 em todo quadro. Busca binaria nas 45 entidades do parque: UMA so,
// a do script "Camera" (contas de vetor/atan2 que o motor le para montar a camera 0x266CF4). Liberada so ela: 1,21 (uniforme).
// Cada entidade de script tem em +0x1E8 o registro do script e, nele, +0x4 = NOME (texto) e +0x10 = hash ("Camera" c55eb1d6,
// "PathCamera" aaa8bc8b, "XLR8", "ComboName", "Ben10InstructionBox", "GameOverlay", "EnemyManager"...).
// Regra: os scripts de CAMERA ("Camera", "PathCamera") rodam em TODO quadro com o dt do quadro (o movimento da camera e pelo tempo);
// os outros continuam no tique (pulos, golpes, esperas e contagens iguais ao original). PX21_SCRIPTS_LIVRES=nome1,nome2 troca a
// lista; PX21_SCRIPTS_LIVRES=- (ou PX21_CAMERA_LIVRE=0) desliga.
inline bool nomeLivre(const char *nome) {
    static const std::vector<std::string> nomes = [] { std::vector<std::string> v;
        
        /* PX21 V80tb (usuario 10/12, teste 211459 sem limite: "os efeitos ainda parecem acelerados"): os scripts de EFEITO na lista rodavam em
           todo quadro, mas as esperas/contagens deles sao em TIQUES: a 80-115 FPS andavam 3-4x mais rapido. Desde a V80su as particulas vivem
           o tempo certo (passo a cada 1/30 s, medido: 30,0 passos/s na repeticao 214622), entao o efeito criado no tique nao pisca mais:
           voltam ao tique (velocidade do original). So a camera (movimento pelo dt) continua livre. PX21_EFEITOS_LIVRES=1 volta a lista antiga. */
        std::string t = ("Camera,PathCamera"); /* PX21 V80ss: + brilhos roxos do Ghostfreak/Fangface possuido (teste 07/12 051903, F12 indice 13771: so rodavam no tique: 284 de 798 quadros no despejo) */ /* V80sq: + brilho da bola enrolada e da carga eletrica (censo 200321: so no tique) */ /* PX21 V80sm: HeadFlame (chama da cabeca do Chama, so visual; teste 06/12 150154). V80so: efeitos so visuais do power-up/experiencia/brilho da bola (piscavam: so existiam nos quadros com tique) */ size_t i = 0;
        while (i <= t.size()) { size_t j = t.find(',', i); if (j == std::string::npos) j = t.size(); if (j > i && t.substr(i, j - i) != "-") v.push_back(t.substr(i, j - i)); i = j + 1; }
        return v; }();
    for (const auto &n : nomes) if (n == nome) return true;
    return false;
}
inline bool livrePeloNome(uint32_t entidade) {
    Global &G = g(); if (!G.ram || !entidade) return false;
    auto r32 = [&](uint32_t a) { uint32_t v; std::memcpy(&v, G.ram + (a & 0x1FFFFFCu), 4); return v; };
    const uint32_t reg = r32(entidade + 0x1E8u) & 0x1FFFFFFu;
    auto &nv = G.livresPeloNome[entidade];
    if (nv.registro == reg) return nv.livre;
    nv.registro = reg; nv.livre = false;
    if (reg < 0x100000u || reg > 0x1FFFF00u) return false;
    const uint32_t pn = r32(reg + 4u) & 0x1FFFFFFu;
    if (pn < 0x100000u || pn > 0x1FFFF00u) return false;
    char nome[40] = {}; std::memcpy(nome, G.ram + pn, sizeof nome - 1); nome[sizeof nome - 1] = 0;
    nv.livre = nomeLivre(nome);
    return nv.livre;
}
inline bool livreDoTique(uint32_t entidade) {
    static const std::vector<uint32_t> lista = [] { std::vector<uint32_t> v;
        return v; }();
    for (uint32_t x : lista) if (x == entidade) return true;
    return livrePeloNome(entidade); // V80ry: scripts da camera (pelo nome)
}
inline bool diagBola();
// PX21 V80xk6 (usuario 19/12: "a rocha que o Quatro Bracos move sumiu"; nao reproduzido): a pedra (roteiros DirtPuzzleBox e outros *PuzzleBox)
// anda no proprio roteiro: cada mensagem de empurrar soma direcao x tempo, depois parede, regiao e a altura do chao (copiada inteira: sem
// chao embaixo ela vai parar longe). Uma linha quando aparece, quando salta mais de 1,5 num tique e quando o lugar dela vira outro objeto.
// So nos tiques, uma busca por objeto; no maximo 300 linhas. PX21_VIGIA_PEDRA=0 desliga. Portavel.
inline void vigiaPedra(uint32_t ent, const uint8_t *ram) {
    static const bool sim = [] { return !px21chave::kFinal ; }();
    static int linhas = 0; if (!sim || !ram || !ent || linhas >= 300) return;
    struct V { uint32_t reg = 0; bool pedra = false; float p[3] = {}; };
    static std::unordered_map<uint32_t, V> vistos;
    auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    const uint32_t reg = r32(ent + 0x1E8u); V &v = vistos[ent]; float q[3]; std::memcpy(q, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12);
    auto diz = [&](const char *que) { ++linhas; };
    if (reg != v.reg) {
        if (v.pedra) diz("saiu de cena");
        v.reg = reg; v.pedra = false; const uint32_t r = reg & 0x1FFFFFFu, pn = r >= 0x100000u && r <= 0x1FFFF00u ? r32(r + 4u) & 0x1FFFFFFu : 0u;
        if (pn >= 0x100000u && pn <= 0x1FFFF00u) { char n[40]; std::memcpy(n, ram + pn, 39); n[39] = 0; v.pedra = std::strstr(n, "PuzzleBox") != nullptr; }
        if (v.pedra) diz("apareceu");
    } else if (v.pedra) {
        const float x = q[0] - v.p[0], y = q[1] - v.p[1], z = q[2] - v.p[2];
        if (!(x * x + y * y + z * z <= 2.25f)) diz("saltou");
    }
    if (v.pedra) std::memcpy(v.p, q, 12);
}
inline bool rodar(uint32_t entidade, float dt, const uint8_t *ram = nullptr) {
    (void)dt;
    Global &G = g(); px21larga::escritor() = entidade; // V80zzc: vale tambem na repeticao dos textos (quadro sem tique)
    if (ram) G.ram = ram; // V80ry
    G.livreAgora = false;
    if (!G.acima) return true;
    if (livreDoTique(entidade)) { G.livreAgora = true; return true; } // V80ry
    if (!G.tique) return false;
    vigiaPedra(entidade, ram); // V80xk6
    uint64_t &ultimo = G.rodouNo[entidade];
    if (ultimo == G.numeroTique) return false;
    ultimo = G.numeroTique;
    G.entAtual = entidade; G.textos[entidade].clear(); // V80rx: os textos deste tique (repetidos nos quadros sem tique)
    { auto itN = nativasRep().find(entidade); if (itN != nativasRep().end()) itN->second.clear(); } // V80sj
    if (G.ram) { uint32_t reg; std::memcpy(&reg, G.ram + ((entidade + 0x1E8u) & 0x1FFFFFCu), 4); G.donoTextos[entidade] = {reg, G.numeroTique}; } // V80si
    return true;
}

// V80rv (3a/4a): durante o script num tique, o dt do motor (float em 0x266CC4 e microssegundos em 0x266CC8, gravados pelo laco do
// quadro sub_0018C8E8; a funcao nativa dos scripts 0x185820 le os microssegundos e grava a copia da entidade, ex. 0x143F824) vale o
// tempo do TIQUE = dt do quadro x pedidas / usadas. A chamada ao script pode rodar depois do retorno da sub_00160D40 (despachante):
// aplicar antes do despacho, restaurar na volta (label_161140). Sem a logica acima do pedido, nao mexe em nada.
struct DtGuardado { uint32_t dtBits = 0, us = 0; bool ativo = false; };
inline DtGuardado &dtGuardado() { static DtGuardado d; return d; }
inline void aplicarDtTique(uint8_t *ram) {
    DtGuardado &d = dtGuardado();
    if (d.ativo || !ram || g().livreAgora) return; // V80ry: entidade livre do tique usa o dt do quadro
    const int pedidas = std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed));
    const int usadas = std::max(1, px21passo::batidasUsadas().load(std::memory_order_relaxed));
    if (usadas >= pedidas) return;
    std::memcpy(&d.dtBits, ram + px21end::E_266CC4, 4); std::memcpy(&d.us, ram + px21end::E_266CC8, 4);
    float dt; std::memcpy(&dt, &d.dtBits, 4);
    float k = float(pedidas) / float(usadas);
    // V80rx (etapa 10f): acima de 60 (relogio do PC) o quadro nao dura 1/60 s: tique / tempo real do quadro (1 a 16x)
    if (px21ritmo::ativo()) k = std::min(16.0f, std::max(1.0f, (float(pedidas) / 60.0f) / g().dtReal)); // V80tg: dt do motor e real
    const float novo = dt * k; const uint32_t novoUs = uint32_t(double(d.us) * double(k) + 0.5);
    std::memcpy(ram + px21end::E_266CC4, &novo, 4); // V80rv (9a): float e microssegundos = tempo do tique (como a v5/v6)
    std::memcpy(ram + px21end::E_266CC8, &novoUs, 4);
    d.ativo = true;
}
// PX21 V80te (fogo do Chama palido acima de 30; usuario 11/12 "leve piscada nos efeitos, a cabeca do Chama tambem"). Campos do HeadFlame
// quadro a quadro (PX21_DIAG_ENT_NOME, repeticao 023959): todo TIQUE termina com o giro Y (+0x1B4) = 2048 (o script grava depois das
// nativas, pela maquina de scripts) e nos quadros sem tique o regrudar (V80sj/V80tc) recalculava pelo osso (-1493): fogo inclinado.
// Regra geral para quem se gruda a um osso: componente do giro (+0x1B0..+0x1B8) que o script deixa EXATAMENTE igual em tiques
// seguidos e uma constante dele; depois da repeticao das nativas ele volta a esse valor. O que segue o osso muda e continua com o
// osso. PX21_REGRUDAR_CONSTANTE=0 desliga.
// V80te2 (rajada da luta, Chama de costas: o fogo so aparecia nos quadros de tique; o giro do script ali vem da CAMERA e nao e
// constante). Regra: no 1o quadro sem tique depois do tique, diferenca = giro final do script no tique - giro que o regrudar calculou;
// nos quadros seguintes, giro do regrudar + diferenca (o fogo fica com o giro do script e acompanha o osso).
struct GiroFim { float fim[3] = {}; uint64_t tique = 0; uint64_t difDoTique = ~0ull; float dif[3] = {}; };
inline std::unordered_map<uint32_t, GiroFim> &girosFim() { static std::unordered_map<uint32_t, GiroFim> m; return m; }
inline void registrarGiroFim(const uint8_t *ram, uint32_t ent) {
    if (!ram || !ent) return;
    auto it = nativasRep().find(ent); if (it == nativasRep().end() || it->second.empty()) return;
    GiroFim &gf = girosFim()[ent]; std::memcpy(gf.fim, ram + ((ent + 0x1B0u) & 0x1FFFFFCu), 12); gf.tique = g().numeroTique;
}
inline void fixarGiroConstante(uint8_t *ram, uint32_t ent) {
    if (!ram) return;
    auto it = girosFim().find(ent); if (it == girosFim().end()) return;
    GiroFim &gf = it->second; if (g().numeroTique > gf.tique + 2u) return; // velho
    float *an = reinterpret_cast<float *>(ram + ((ent + 0x1B0u) & 0x1FFFFFCu));
    if (gf.difDoTique != gf.tique) { for (int k = 0; k < 3; ++k) gf.dif[k] = gf.fim[k] - an[k]; gf.difDoTique = gf.tique; }
    for (int k = 0; k < 3; ++k) an[k] += gf.dif[k];
}
inline void restaurarDtTique(uint8_t *ram) {
    if (g().tique && g().entAtual) registrarGiroFim(ram, g().entAtual); // V80te
    g().entAtual = 0; px21larga::escritor() = 0; // V80rx: o script da entidade terminou
    DtGuardado &d = dtGuardado();
    if (!d.ativo || !ram) return;
    std::memcpy(ram + px21end::E_266CC4, &d.dtBits, 4); std::memcpy(ram + px21end::E_266CC8, &d.us, 4);
    d.ativo = false;
}

// PX21 V80zzd (usuario 24/12/2026: um ataque do XLR8 e um golpe do Quatro Bracos atravessam portas e a fonte). A ass_WallCollision (sub_00161B98)
// varre o caminho de +0x240 (posicao no comeco do quadro) ate a atual e e chamada pelo ROTEIRO, no tique. A 60 o +0x240 e refeito em todo quadro: o
// que o personagem andou nos quadros sem tique nunca era conferido e um golpe rapido cruzava a parede ali. Durante o roteiro do tique o +0x240 passa
// a ser a posicao em que o roteiro do tique anterior a deixou (o que era a 30); depois volta. O que o chao/plataforma leva (antes de 0x1610BC) nao
// conta, como no original. Salto (> 6), outro roteiro ou mais de 2 tiques: nao mexe. PX21_PAREDE_TIQUE=0 desliga; PX21_DIAG_PAREDE=1 mostra.
struct Parede { float v[3] = {}, p0[3] = {}, antes[3] = {}; uint32_t reg = 0; uint64_t tique = 0; bool tem = false, trocado = false, temP0 = false; };
inline std::unordered_map<uint32_t, Parede> &paredes() { static std::unordered_map<uint32_t, Parede> m; return m; }
// V80zzd (diagnostico, PX21_DIAG_SALTO=<prefixos do nome>): onde a posicao da entidade anda mais de 0,8 de uma vez (teleporte)
// V81a: enderecos dos dois personagens (globais 0x43 e 0x44 da tabela de objetos), refeitos a cada leitura do controle
inline uint32_t *herois() { static uint32_t h[2] = {0, 0}; return h; }
inline void acharHerois(const uint8_t *ram) {
    auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    const uint32_t t = r32(px21end::E_222594) & 0x1FFFFFFu; herois()[0] = herois()[1] = 0; if (t < 0x100000u || t > 0x1FF0000u) return;
    for (uint32_t k = 0; k < 2u; ++k) { const uint32_t h = r32(t + 0x1004u + 4u * (0x43u + k)), v = t + 8u * (h & 0x1FFu);
        if (h && r32(v) == h) herois()[k] = r32(v + 4u) & 0x1FFFFFFu; }
}
inline void salto(const uint8_t *ram, uint32_t ent, const char *ponto) {
    static const std::vector<std::string> quais = [] { std::vector<std::string> r; const std::string s = "";
        size_t a = 0; while (a < s.size()) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); if (b > a) r.push_back(s.substr(a, b - a)); a = b + 1; } return r; }();
    // PX21 V81a (usuario 27/12: "me teleportar para frente... me joga para tras" ao entrar numa area nova): os dois herois sao sempre seguidos; um
    // salto de mais de 1,5 de uma vez vai para o registro com o ponto da atualizacao que o causou (ate 300 linhas).
    const bool heroi = ent == herois()[0] || ent == herois()[1];
    if ((quais.empty() && !heroi) || !ent) return;
    struct S { uint32_t reg = 0; bool quer = false; float p[3] = {}; const char *antes = ""; std::string nome; }; static std::unordered_map<uint32_t, S> m;
    auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    S &s = m[ent]; const uint32_t reg = r32(ent + 0x1E8u); float q[3], o[3]; std::memcpy(q, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); std::memcpy(o, ram + ((ent + 0x240u) & 0x1FFFFFCu), 12);
    if (reg != s.reg) { s = S{}; s.reg = reg; const uint32_t r = reg & 0x1FFFFFFu, pn = r >= 0x100000u && r <= 0x1FFFF00u ? r32(r + 4u) & 0x1FFFFFFu : 0u;
        if (pn >= 0x100000u && pn <= 0x1FFFF00u) { char n[32]; std::memcpy(n, ram + pn, 31); n[31] = 0; s.nome = n; } for (const auto &p : quais) if (s.nome.compare(0, p.size(), p) == 0) s.quer = true; std::memcpy(s.p, q, 12); }
    if (!s.quer && !heroi) return;
    float d = 0.0f; for (int k = 0; k < 3; ++k) d += (q[k] - s.p[k]) * (q[k] - s.p[k]);
    static const float minimo = [] { const float v = 0.8f; return v * v; }(); // V81a
    std::memcpy(s.p, q, 12); s.antes = ponto;
}
inline void paredeInicio(const uint8_t *ram, uint32_t ent) {
    salto(ram, ent, "inicio");
    if (!g().acima) return;
    auto it = paredes().find(ent); if (it == paredes().end() || !it->second.tem) return;
    std::memcpy(it->second.p0, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); it->second.temP0 = true;
}
inline void paredeMeio(const uint8_t *ram, uint32_t ent) { // 0x1610B0: o que a plataforma levou
    salto(ram, ent, "chao");
    auto it = paredes().find(ent); if (it == paredes().end() || !it->second.temP0) return;
    Parede &P = it->second; P.temP0 = false; float p[3]; std::memcpy(p, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12);
    for (int k = 0; k < 3; ++k) P.v[k] += p[k] - P.p0[k];
}
inline void paredeAntes(uint8_t *ram, uint32_t ent) { // o roteiro vai rodar
    salto(ram, ent, "motor");
    Global &G = g(); if (!G.acima || !G.tique || G.entAtual != ent) return;
    auto it = paredes().find(ent); if (it == paredes().end() || !it->second.tem) return;
    Parede &P = it->second; uint32_t reg; std::memcpy(&reg, ram + ((ent + 0x1E8u) & 0x1FFFFFCu), 4);
    if (reg != P.reg || G.numeroTique > P.tique + 2u) { P.tem = false; return; }
    float p[3]; std::memcpy(p, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); uint8_t *o = ram + ((ent + 0x240u) & 0x1FFFFFCu); std::memcpy(P.antes, o, 12);
    float q = 0.0f, s = 0.0f; for (int k = 0; k < 3; ++k) { const float a = p[k] - P.v[k], b = P.antes[k] - P.v[k]; q += a * a; s += b * b; }
    if (!(q <= 36.0f) || !(s > 1e-10f)) return;
    std::memcpy(o, P.v, 12); P.trocado = true;
    
}
// PX21 V80zzd (usuario 25/12/2026: pulando encostado nas barreiras da arena "estava sendo teleportado ou impulsionado para tras"; repetido
// com parede_te.txt: 5,8 unidades de uma vez). A ass_ForceInsideRegion (0x168040 -> func_146DB8) comeca com o VERTICE mais proximo e so troca
// pelo ponto da borda se o caminho (+0x240 -> posicao, esticado um passo para tras) cruzou aquela borda. Dois quadros seguidos fora (o
// roteiro deixa de pedir a trava num deles) = nenhuma borda cruzada = o personagem ia para o canto, longe. Aqui, se ela escolheu um vertice
// e ha um ponto da borda mais perto de onde ele estava, vale esse ponto (x e z; a altura fica a dela). Poligono em *(ent+0x208): +2
// quantos, +4 vertices de 12 bytes. PX21_BORDA_PERTO=0 volta ao original. Portavel.
// PX21 V81b (usuario 27/12/2026: "ou ela joga ele para tras ou empurra para frente sem necessidade"; registro: 11_05, mesmo ponto em duas partidas,
// 4,3 e 4,8 unidades de uma vez). O objeto "CatchUpRegionPush" (26 fases) existe para DOIS jogadores: quando um passa correndo, ele vira a trava de
// jogador da fase (global 0x4E) e segura os dois numa area pequena ate o outro alcancar. Sozinho nao ha quem esperar, e a trava ligava com o heroi ja
// fora da area: puxao para tras (ou para a frente, se ainda nao tinha chegado). Com um jogador so, esta trava nao prende; com dois, igual ao original.
// As outras travas (PlayerRegionLock = arenas) nao mudam. PX21_ESPERAR_PARCEIRO=1 volta ao original. Portavel.
inline bool travaDeParceiroSemParceiro(const uint8_t *ram, uint32_t ent) {
    
    acharHerois(ram); ent &= 0x1FFFFFFu; if (!ent || ent != herois()[0] || herois()[1]) return false; // so o heroi 1, e so quando nao ha o 2
    auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    const uint32_t t = r32(px21end::E_222594) & 0x1FFFFFFu; if (t < 0x100000u || t > 0x1FF0000u) return false;
    const uint32_t h = r32(t + 0x1004u + 4u * 0x4Eu), v = t + 8u * (h & 0x1FFu); if (!h || r32(v) != h) return false;
    const uint32_t dono = r32(v + 4u) & 0x1FFFFFFu; if (dono < 0x100000u || dono > 0x1FFF000u || r32(dono + 0x208u) != r32(ent + 0x208u)) return false; // a area pedida e mesmo a dele
    const uint32_t reg = r32(dono + 0x1E8u) & 0x1FFFFFFu; if (reg < 0x100000u || reg > 0x1FFFF00u) return false;
    const uint32_t n = r32(reg + 4u) & 0x1FFFFFFu; static const char quem[] = "CatchUpRegionPush"; if (n < 0x100000u || n > 0x1FFFF00u || std::memcmp(ram + n, quem, sizeof quem) != 0) return false;
    return true;
}
struct RegiaoAntes { uint8_t *ram; uint32_t ent; float p[3];
    RegiaoAntes(uint8_t *r, uint32_t e) : ram(r), ent(e) { salto(ram, ent, "roteiro"); std::memcpy(p, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); }
    ~RegiaoAntes() { corrigir(); salto(ram, ent, "regiao"); }
    void corrigir() {
        
        uint8_t *o = ram + ((ent + 0x1A0u) & 0x1FFFFFCu); float q[3]; std::memcpy(q, o, 12);
        const float andou = (q[0] - p[0]) * (q[0] - p[0]) + (q[2] - p[2]) * (q[2] - p[2]); if (!(andou > 1e-6f)) return;
        auto r32 = [this](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
        const uint32_t reg = r32(ent + 0x208u) & 0x1FFFFFFu; if (reg < 0x100000u || reg > 0x1FFFF00u) return;
        const uint32_t n = r32(reg) >> 16, vs = r32(reg + 4u) & 0x1FFFFFFu; if (n < 3u || n > 256u || vs < 0x100000u || vs + n * 12u > 0x2000000u) return;
        auto vert = [&](uint32_t i, float &x, float &z) { std::memcpy(&x, ram + ((vs + i * 12u) & 0x1FFFFFCu), 4); std::memcpy(&z, ram + ((vs + i * 12u + 8u) & 0x1FFFFFCu), 4); };
        bool noVertice = false; float melhor = andou, mx = 0.0f, mz = 0.0f, ax, az; bool achou = false; vert(n - 1u, ax, az);
        for (uint32_t i = 0; i < n; ++i) { float bx, bz; vert(i, bx, bz); if (bx == q[0] && bz == q[2]) noVertice = true;
            const float dx = bx - ax, dz = bz - az, l = dx * dx + dz * dz, t = l > 0.0f ? ((p[0] - ax) * dx + (p[2] - az) * dz) / l : -1.0f;
            if (t >= 0.0f && t <= 1.0f) { const float x = ax + dx * t, z = az + dz * t, d = (x - p[0]) * (x - p[0]) + (z - p[2]) * (z - p[2]); if (d < melhor) { melhor = d; mx = x; mz = z; achou = true; } }
            ax = bx; az = bz; }
        // PX21 V81a (usuario 27/12: jogado para tras/para a frente ao passar rapido por uma area nova): rapido demais, o caminho esticado cruza OUTRA
        // borda do poligono e a funcao escolhia um ponto longe. Se ha borda mais de 1 unidade mais perto, vale ela tambem fora do caso do vertice.
        if (!achou || (!noVertice && !(std::sqrt(andou) > std::sqrt(melhor) + 1.0f))) return;
        std::memcpy(o, &mx, 4); std::memcpy(o + 8, &mz, 4);
    } };
inline void paredeDepois(uint8_t *ram, uint32_t ent) { // o roteiro terminou (antes de restaurarDtTique e do espalhar)
    salto(ram, ent, "roteiro");
    Global &G = g(); if (!G.acima || !G.tique || G.entAtual != ent || !ent) return;
    if (paredes().size() > 4096u) paredes().clear();
    Parede &P = paredes()[ent]; uint8_t *o = ram + ((ent + 0x240u) & 0x1FFFFFCu);
    if (P.trocado) { if (std::memcmp(o, P.v, 12) == 0) std::memcpy(o, P.antes, 12); P.trocado = false; }
    std::memcpy(P.v, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); std::memcpy(&P.reg, ram + ((ent + 0x1E8u) & 0x1FFFFFCu), 4); P.tique = G.numeroTique; P.tem = true;
}

// V80rv (10a): a avaliacao de gatilhos/eventos das entidades (sub_00163DE0) roda neste quadro? (so nos tiques, acima do ritmo pedido)
inline bool avaliaGatilhos() { const Global &G = g(); return !G.acima || G.tique; }

// V80rx (etapa 10f): escala de um passo que o jogo soma POR QUADRO (feito para o quadro de pedidas/60 s): tempo real do quadro / tique.
// 1 quando o jogo roda no ritmo pedido (menus, logica a 30). Ex.: o fade da tela (sub_0012ADD0, alfa += passo).
inline float escalaPorQuadro() {
    const Global &G = g();
    if (!G.acima) return 1.0f;
    const int pedidas = std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed));
    return std::min(4.0f, std::max(0.0f, G.dtQuadro * 60.0f / float(pedidas)));
}
// PX21 V80so (usuario 06/12/2026: "o Bala de Canhao andando como carro em estrada esburacada"; diagnostico PX21_DIAG_BOLA na gravacao
// 160814 a ~130 quadros/s): o espalhar repartia o passo do tique com a fracao teorica (tempo do quadro / (pedidas/60 s)), mas o
// tique real chega a 0,030..0,036 s (limiar de 95% e acumulador): sobrava 0,02..0,09 do passo, que entrava de uma vez no ultimo
// quadro ou no quadro do tique -> a bola acelerava e freava 30x/s. Agora a fracao usa o intervalo REAL medio entre tiques.
// PX21_ESPALHAR_REAL=0 volta a fracao teorica.
inline float fracaoEspalhar() {
    const Global &G = g();
    if (!G.acima || G.tiqueMedio <= 0.0f) return escalaPorQuadro();
    return std::min(4.0f, std::max(0.0f, G.dtQuadro / G.tiqueMedio));
}

// V80rx (etapa 10f): LETRA PISCANDO acima de 30 (teste 03/12/2026, menu de pausa a 144: com PX21_TIQUE_SCRIPT=0 o texto fica fixo).
// O texto do jogo e de modo imediato: o script pede a cada execucao (nativa 0x16DEE8 -> sub_0016D8D0(a0 = texto, f12/f13 = x/y),
// que le o estado em 0x220520..0x220544 e a cor em 0x26F0B0 e o zera no fim). Com o script so nos tiques, o texto so existia nos
// quadros com tique. Regra: no tique, cada chamada da 0x16D8D0 feita pelo script de uma entidade fica guardada (registradores e
// estado); nos quadros sem tique, a sub_00160D40 chama de novo a PROPRIA 0x16D8D0 com o mesmo estado (o script nao roda: animacoes
// e contadores do menu continuam no tique). $t9 = 0x7E000000 | indice marca a repeticao.
inline constexpr uint32_t kMarcaRepeticao = 0x7E000000u;
// V80ry (pos-teste do usuario: letras, numeros e legendas ainda piscando a 60): o jogo tem TRES funcoes de texto imediato com o
// mesmo estado e os mesmos argumentos (a0 = texto, f12/f13 = x/y; estado 0x220520..0x220544, cor 0x26F0B0, zerados no fim):
// 0x16D8D0 (nativas 0x16DEE8/0x16DBC0/...), 0x16D9D0 (nativas 0x16E2B0/0x16E390/...) e 0x16DAC8 (nativas 0x16E558/...). A V80rx so
// repetia a primeira; agora as tres (fn = endereco de entrada de quem pediu; a repeticao chama a mesma).
// V80sa (diagnostico, PX21_DIAG_TEXTO=indice inicial): cada texto guardado no tique e cada repeticao (numero do combo piscando no
// sem limite: o rotulo fica, o numero some em parte dos quadros sem tique)
inline bool diagBola(); // PX21 V80sp: usada no registro de textos (definida mais abaixo)
inline void diagTexto(uint8_t *ram, R5900Context *ctx, const char *onde, uint32_t ent, uint32_t fn) {
    
    return;
}
inline void aoEscreverTexto(uint8_t *ram, R5900Context *ctx, uint32_t fn = px21end::E_16D8D0) {
    Global &G = g();
    const uint32_t t9 = getRegU32(ctx, 25);
    if ((t9 & 0xFF000000u) == kMarcaRepeticao) diagTexto(ram, ctx, "rep-antes", 0, fn);
    else if (G.tique && G.entAtual) diagTexto(ram, ctx, "tique", G.entAtual, fn);
    if ((t9 & 0xFF000000u) == kMarcaRepeticao) { // repeticao: devolve o estado do texto guardado
        const uint32_t i = t9 & 0xFFFFu;
        if (i < G.repetindo.size()) { const Global::Texto &t = G.repetindo[i]; std::memcpy(ram + px21end::E_220520, t.estado, sizeof t.estado); std::memcpy(ram + px21end::E_26F0B0, &t.cor, 4);
            // V80ry: o NUMERO do combo piscava (rotulo fixo, numero 1 quadro sim 1 nao): o script escreve o texto num buffer temporario
            // que ja foi reaproveitado quando a repeticao chega; o texto guardado no tique volta ao mesmo lugar antes de desenhar
            /* V80sn: a0 = copia propria (ver abaixo) */
            // PX21 V80sn: o texto ja vem numa copia propria na pilha (sub_00160D40); nada e escrito de volta na memoria do jogo
            }
        if (i < G.repetindo.size() && std::strcmp(G.repetindo[i].str, "COMBO") == 0) if (auto c = combos().find(px21larga::escritor()); c != combos().end()) c->second.visto = leituras(); // V80zzd
        SET_GPR_U32(ctx, 25, 0u);
        return;
    }
    if (!G.acima || !G.tique || !G.entAtual) return;
    auto &v = G.textos[G.entAtual];
    // PX21 V80sp (usuario 06/12/2026: as letras do menu do PC "piscam por alguns segundos ao selecionar uma opcao"): ate 64 textos por
    // script e tique; a pagina do PC (titulo, 7 opcoes com nome e valor, dicas) junto com os do menu do mapa pode passar disso e os de
    // depois nao eram repetidos nos quadros sem tique (piscavam). Agora 128 (cada um ocupa 0x80 na pilha na repeticao, V80sn: 128 = 16 KB abaixo de sp-0x2000); com PX21_DIAG_BOLA=1 avisa quando falta lugar.
    if (v.size() >= 128) { 
        return; }
    Global::Texto t; t.a0 = getRegU32(ctx, 4); t.gp = getRegU32(ctx, 28); t.f12 = ctx->f[12]; t.f13 = ctx->f[13]; t.fn = fn;
    std::memcpy(t.estado, ram + px21end::E_220520, sizeof t.estado); std::memcpy(&t.cor, ram + px21end::E_26F0B0, 4);
    { const uint32_t a0 = t.a0 & 0x1FFFFFFu; // V80ry: guarda o texto (ate 95 bytes); maior que isso fica so o ponteiro (como antes)
      if (a0 >= 0x100000u && a0 + sizeof t.str < 0x2000000u) { const void *z = std::memchr(ram + a0, 0, sizeof t.str);
          if (z) { t.nStr = uint32_t(static_cast<const uint8_t *>(z) - (ram + a0)); 
              // PX21 V80zzh (usuario 25/12/2026, fala do Vilgax com o Fantasmatico): linha VAZIA (a fala comeca com quebra de linha) nao desenha nada;
              // repetida pelo ponteiro, saia com o texto da ultima linha (o buffer e o mesmo) e piscava em cima enquanto a legenda subia
              if (t.nStr == 0u) return;
              std::memcpy(t.str, ram + a0, t.nStr + 1u); } } }
    v.push_back(t);
    if (t.nStr == 5u && std::memcmp(t.str, "COMBO", 5) == 0) { // V80zzd: o rotulo; o numero e o texto seguinte
        Combo &c = combos()[G.entAtual]; c.v.assign(1, t); c.esperaNumero = true; c.visto = leituras(); c.quando = std::chrono::steady_clock::now();
        std::memcpy(&c.registro, ram + ((G.entAtual + 0x1E8u) & 0x1FFFFFCu), 4);
    } else if (!combos().empty()) if (auto c = combos().find(G.entAtual); c != combos().end() && c->second.esperaNumero) {
        c->second.esperaNumero = false; if (t.nStr >= 1u && t.nStr <= 6u && t.str[0] >= '0' && t.str[0] <= '9') c->second.v.push_back(t); }
}
// quadro sem tique: os textos do ultimo tique desta entidade (vazio = nada a repetir)
// PX21 V80si (teste do usuario 06/12/2026, FPS alto: "apos zerar a fase o texto do menu e do mapa sumiram", tambem as vezes ao
// sair antes do fim; com a V80se desligada igual). Os textos ficavam guardados pelo ENDERECO da entidade, para sempre. Quando a
// fase acaba, as entidades sao apagadas e os enderecos voltam para entidades novas: num quadro sem tique a entidade nova (ainda sem
// script rodado) repetia os textos da antiga, e a repeticao devolve o texto guardado ao buffer de origem (V80ry, ram + a0) - um
// endereco que a esta altura ja pertence a outra coisa (ex. os textos da fase seguinte/menu carregados por cima): o texto do jogo
// era sobrescrito e sumia. Agora so repete se a entidade ainda tem o MESMO script (entidade+0x1E8) e os textos sao do ultimo tique
// em que ela rodou (no maximo 2 tiques atras); fora da logica acima do pedido tudo e esquecido (aoLerControle).
// PX21_TEXTOS_DONO=0 volta ao antigo.
inline const std::vector<Global::Texto> *textosDe(uint32_t entidade) {
    Global &G = g(); auto it = G.textos.find(entidade);
    if (it == G.textos.end() || it->second.empty()) return nullptr;
    {
        auto d = G.donoTextos.find(entidade);
        uint32_t reg = 0; if (G.ram) std::memcpy(&reg, G.ram + ((entidade + 0x1E8u) & 0x1FFFFFCu), 4);
        if (d == G.donoTextos.end() || d->second.registro != reg || G.numeroTique > d->second.tique + 2u) {
            it->second.clear(); if (d != G.donoTextos.end()) G.donoTextos.erase(d); return nullptr;
        }
    }
    return &it->second;
}
// quadro sem tique: as nativas de grudar do ultimo tique desta entidade (mesmo dono/tique que os textos, ver textosDe)
inline const std::vector<NativaRep> *nativasDe(uint32_t entidade) {
    Global &G = g(); auto it = nativasRep().find(entidade);
    if (it == nativasRep().end() || it->second.empty() || !G.acima) return nullptr;
    auto d = G.donoTextos.find(entidade);
    uint32_t reg = 0; if (G.ram) std::memcpy(&reg, G.ram + ((entidade + 0x1E8u) & 0x1FFFFFCu), 4);
    if (d == G.donoTextos.end() || d->second.registro != reg || G.numeroTique > d->second.tique + 2u) { it->second.clear(); return nullptr; }
    return &it->second;
}



// PX21 V80sa (etapa 10, pos-teste do usuario 04/12/2026: "o bala de canhao rolando da umas remexidas em vez de girar fluido"): o
// MOVIMENTO FEITO PELO SCRIPT da entidade (posicao +0x1A0..+0x1A8 gravada pelas nativas do script, ex. o Cannonbolt rolando: 0,5 por
// tique) acontecia todo no quadro do tique e nada nos outros (medida PX21_DIAG_RAIZ: deslocamento da animacao +0x2D0 = 0; a posicao so
// muda no quadro do tique). Agora o passo do tique e ESPALHADO pelo tempo do tique: no tique fica so a parte do tempo do quadro
// (dtQuadro / tique) e o resto entra nos quadros seguintes, na mesma proporcao do tempo real de cada um; antes do proximo tique o que
// sobrar entra inteiro (o script sempre ve a posicao final dele). Nao e interpolacao de desenho: a posicao da logica anda pelo tempo,
// como o motor ja faz com o deslocamento da animacao. Saltos grandes (teletransporte, recolocar a entidade) ficam inteiros.
// PX21_ESPALHAR_SCRIPT=0 desliga; PX21_DIAG_ESPALHAR=entidade hex mostra cada passo.
// V80sa (2a, teste do usuario 04/12 "o bala tremeu", diagnostico PX21_DIAG_ESPALHAR_CAMPOS na gravacao dele a 144): o script tambem
// grava no tique os ANGULOS +0x1B0..+0x1B8 (radianos acumulados: a bola do Cannonbolt gira 1 a 5 por tique, a direcao dele ~0,5) e,
// na entidade da bola que rola, o QUATERNIO +0x1C0..+0x1CC. Angulos: somados como a posicao. Quaternio (so se antes e depois tem
// norma 1): slerp do anterior para o novo pela fracao ja andada; se alguem mais grava o quaternio no meio, o espalhar dele para.
struct Espalhar {
                  // PX21 V80xi: posicao no fim da propria atualizacao e o que mudou nela ate a atualizacao seguinte (escrita de fora)
                  float fimUpd[3] = {0, 0, 0}, ext[3] = {0, 0, 0}; bool temFimUpd = false, temExt = false, extSemTique = false; uint32_t regUpd = 0;
                  float d[3] = {0, 0, 0}, antes[3] = {0, 0, 0}; float resto = 0.0f; bool medindo = false;
                  float ang[3] = {0, 0, 0}, angAntes[3] = {0, 0, 0}; bool temPos = false, temAng = false;
                  float q0[4] = {0, 0, 0, 1}, q1[4] = {0, 0, 0, 1}, qEscrito[4] = {0, 0, 0, 1}, qAntes[4] = {0, 0, 0, 1}; bool temQuat = false;
                  uint64_t tiqueNo = 0; int quadrosSemDesloc = 0;
                  float qMaxSemTique = 0.0f; /* PX21 V80sp: maior deslocamento^2 num quadro sem tique desde o ultimo tique */
                  float sobraP[3] = {0, 0, 0}, sobraA[3] = {0, 0, 0}; bool temSobra = false; /* PX21 V80sq: o que faltou mostrar do tique anterior */
                  float mostrada[3] = {0, 0, 0}; uint32_t mostradaNo = 0xFFFFFFFFu; /* PX21 V80ta: posicao na tela no comeco do quadro do tique */
                  float fimAnt[3] = {0, 0, 0}; bool temFimAnt = false, moveuFora = false; int quadrosApos = 0; bool porQuadro = false, tardioNoPeriodo = false; /* V80sw */ int seguidorVezes = 0; /* V80sw3: ja foi mexida de fora estando parada */ int serieFora = 0; /* V80sw4: tiques SEGUIDOS com escrita de fora */ /* PX21 V80su: posicao em que o espalhar deixou a entidade; mexida fora do tique */
                  float taxa = 0.0f, taxaAbs = 0.0f, taxaAbsAntes = 0.0f; uint64_t taxaNo = ~0ull; /* PX21 V80sq: fracao do passo por segundo e a mesma em distancia (suavizada) */ };
// PX21 V80sh (teste do usuario 06/12/2026, 60 FPS Logic + FPS alto: "o cabelo do Chama fica desordenado e nao fica fixo na cabeca
// ao andar"; no boss, a placa do peito puxa para dentro e o nucleo/capsula atravessa o rosto. Com o skinning na CPU, igual = nao e
// o skinning). Causa: os scripts mexem em ossos pelas nativas ass_SetBone{X,Y,Z}Rot[Index] (0x175CF0..0x175F48), ass_SetBonePos
// [Index] (0x175C48/0x175CB0) e ass_SetBoneTurnTo (0x175FA8), que acrescentam um ajuste na lista do modelo (0x15E600/0x15E660/0x15E6C8:
// modelo+0x6C + 20 bytes por ajuste, contador em modelo+0xA6C; a montagem do esqueleto 0x15E728 aplica a lista). A atualizacao da
// entidade (0x1610DC na sub_00160D40) ZERA o contador em todo quadro, antes do script. Como o script roda so no tique, nos quadros
// sem tique a lista ficava vazia e os ossos voltavam a pose crua da animacao: o osso pulava entre a pose ajustada e a crua.
// Correcao: o contador e guardado antes de zerar e, se o script desta entidade nao roda no quadro, devolvido (a lista em si nao
// muda fora do script): os ajustes do ultimo tique valem ate o proximo, como a 30. PX21_OSSOS_NO_TIQUE=0 volta ao antigo.
struct AjustesOsso { uint32_t entidade = 0, modelo = 0, contador = 0; };
inline AjustesOsso &ajustesOsso() { static AjustesOsso a; return a; } // thread do EE (a atualizacao das entidades e sequencial)
inline void guardarAjustesOsso(uint32_t entidade, uint32_t modelo, uint32_t contador) {
    AjustesOsso &a = ajustesOsso(); a.entidade = entidade; a.modelo = modelo; a.contador = contador;
}
inline void devolverAjustesOsso(uint8_t *ram, uint32_t entidade) {
    AjustesOsso &a = ajustesOsso();
    if (!a.modelo || a.entidade != entidade) return;
    uint32_t modelo; std::memcpy(&modelo, ram + ((entidade + 0x2B4u) & 0x1FFFFFCu), 4);
    const uint32_t c = a.contador, guardado = a.modelo; a.modelo = 0;
    if (modelo == guardado && c > 0u && c <= 128u) { // mesmo modelo; contador plausivel (a lista tem espaco para ~125 ajustes de 20 B)
        uint32_t agora; std::memcpy(&agora, ram + ((modelo + 0xA6Cu) & 0x1FFFFFCu), 4);
        if (agora == 0u) std::memcpy(ram + ((modelo + 0xA6Cu) & 0x1FFFFFCu), &c, 4);
    }
}

// PX21 V80so (pergunta do usuario 06/12/2026: os scripts visuais livres "contam quadros"?): o script visual livre (HeadFlame,
// EnergyBoostVFX, ExperienceFXBlack, InvincibleGlow_Cannonbolt) roda em todo quadro para a posicao acompanhar o corpo, mas o codigo
// dele e o original: a cada execucao ele CRIA particulas/objetos (ass_PTSpawnParticle...). Em todo quadro, a 300 FPS seriam 10x as
// do original. Regra: fora do tique, as nativas de criacao chamadas por script livre sao puladas (v0 = 0): a quantidade criada por
// segundo fica a do original em qualquer FPS. PX21_LIVRE_CRIA=1 deixa criar sempre (comparacao).
inline bool nativaDeCriar(uint32_t fn) {
    switch (fn) {
    case px21end::E_1810C8: case px21end::E_1810F0: case px21end::E_181A48: case px21end::E_180818: case px21end::E_180688: case px21end::E_180700: case px21end::E_1805E8: case px21end::E_180778:
    case px21end::E_180870: case px21end::E_1808A0: case px21end::E_180940: case px21end::E_1808F8: case px21end::E_180988: case px21end::E_17B9F8: case px21end::E_17BA78: case px21end::E_17BB00:
    case px21end::E_17BBE0: case px21end::E_1692B8: case px21end::E_169320: case px21end::E_169390: return true;
    default: return false;
    }
}
inline bool pularNativa(uint32_t fn) {
    // PX21 V80ss (teste do usuario 07/12/2026 com PX21_LIVRE_CRIA=1: "uma boa parte dos efeitos estao normais"): criar em todo quadro
    // nos scripts livres passa a ser o PADRAO (os brilhos criam 1 particula por execucao no osso; so no tique, piscavam).
    // PX21_LIVRE_CRIA=0 volta a so criar no tique.
    // PX21 V80su: VOLTA a so criar no tique (padrao). Com as particulas pelo tempo (px21_particulas_tempo.h: vida e movimento a 1/30 s
    // de tempo real) o efeito nao some mais entre os tiques; criar em todo quadro triplicaria a densidade. PX21_LIVRE_CRIA=1 cria sempre.
    const Global &G = g();
    return G.livreAgora && !G.tique && G.acima && nativaDeCriar(fn);
}

inline std::unordered_map<uint32_t, Espalhar> &espalhados() { static std::unordered_map<uint32_t, Espalhar> m; return m; }
inline float *posDe(uint8_t *ram, uint32_t ent) { return reinterpret_cast<float *>(ram + ((ent + 0x1A0u) & 0x1FFFFFCu)); }
inline float *angDe(uint8_t *ram, uint32_t ent) { return reinterpret_cast<float *>(ram + ((ent + 0x1B0u) & 0x1FFFFFCu)); }
inline float *quatDe(uint8_t *ram, uint32_t ent) { return reinterpret_cast<float *>(ram + ((ent + 0x1C0u) & 0x1FFFFFCu)); }
inline bool quatUnitario(const float *q) { const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]; return n > 0.98f && n < 1.02f; }
// slerp pelo caminho curto (o mesmo que o motor usa entre chaves de animacao); t em 0..1
inline void quatSlerp(const float *a, const float *b0, float t, float *o) {
    float b[4] = {b0[0], b0[1], b0[2], b0[3]}, c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (c < 0.0f) { c = -c; for (float &x : b) x = -x; }
    float ka = 1.0f - t, kb = t;
    if (c < 0.9995f) { const float w = std::acos(std::min(1.0f, c)), s = std::sin(w); ka = std::sin((1.0f - t) * w) / s; kb = std::sin(t * w) / s; }
    float n = 0.0f; for (int k = 0; k < 4; ++k) { o[k] = ka * a[k] + kb * b[k]; n += o[k] * o[k]; }
    n = n > 0.0f ? 1.0f / std::sqrt(n) : 1.0f; for (int k = 0; k < 4; ++k) o[k] *= n;
}
// aplica a fracao ja andada (1 - resto) ao quaternio, se ninguem mais o gravou
inline void espalharQuat(uint8_t *ram, uint32_t ent, Espalhar &E, float feito) {
    if (!E.temQuat) return;
    float *q = quatDe(ram, ent);
    if (std::memcmp(q, E.qEscrito, 16) != 0) { E.temQuat = false; return; }
    if (feito >= 1.0f) { std::memcpy(q, E.q1, 16); E.temQuat = false; return; }
    quatSlerp(E.q0, E.q1, feito, q); std::memcpy(E.qEscrito, q, 16);
}
// PX21 V80sm (diagnostico, PX21_DIAG_BOLA=1, desligado por padrao; usuario: "o Bala de Canhao bambaleando ao andar"): anel com os
// ultimos 4096 passos do espalhar (todas as entidades: quadro, tique, tempo do quadro, posicao, angulos, quaternio, resto). F12
// despeja no log ([PX21-BOLA-V80sm]): o usuario aperta na hora em que a bola bambaleia.
struct PassoBola { uint64_t idx; double t; uint32_t ent; const char *onde; float p[12]; float resto, dtq; bool tique; };
inline bool diagBola() { return false; }
inline void diagEspalhar(uint32_t ent, const char *onde, const float *p, float r) {
    
    // (alvo 1 = todas as entidades que tiveram passo espalhado; os enderecos mudam entre execucoes)
}
inline float margemEspalhar() { return !px21ritmo::passoExato() /* V80xi */ ? 0.15f : 0.0f; }
// V80sq: fracao do passo a liberar neste quadro. Com a sobra ligada e o tique medido: E.taxa (por segundo) x tempo do quadro; senao a
// fracao antiga (V80so). Simulacao (ritmo do teste 200321: quadros de 10-13,5 ms, tique 1/30 s, bola a 15/s): velocidade por
// quadro 13,5..16,2 (antiga 8,8..27,7), atraso medio 17 ms (o mesmo de antes); a 60 e a 300 FPS tambem estavel.
inline float fracaoQuadroEspalhar(const Espalhar &E) {
    const Global &G = g();
    // PX21 V80xi: com o tique de duracao exata o passo se divide em partes iguais (a 60: metade e metade), sem atraso ao acelerar/pular
    if (px21ritmo::passoExato()) return std::min(1.0f, G.dtQuadro * 60.0f / float(std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed))));
    if (E.taxa > 0.0f && G.tiqueMedio > 0.0f) return std::min(1.0f, E.taxa * G.dtQuadro);
    return std::min(1.0f, fracaoEspalhar() /* V80so */ * (1.0f - margemEspalhar()));
}
// V80sq: no tique, com o passo total S (sobra + passo novo, tamanho |S|): alvo = (1 - margem) de S por tique medio; a velocidade em
// distancia e suavizada (sobe 50%, desce 30% por tique) para o salto do tique nao virar tranco.
inline void taxaNoTique(Espalhar &E, float tamS) {
    const Global &G = g();
    // o deslocamento do motor (espalharDesloc) pode somar ao passo no mesmo tique: a suavizacao conta uma vez por tique
    if (E.taxaNo == G.numeroTique) E.taxaAbs = E.taxaAbsAntes; else { E.taxaAbsAntes = E.taxaAbs; E.taxaNo = G.numeroTique; }
    if (G.tiqueMedio <= 0.0f || !(tamS > 1e-6f)) { E.taxa = 0.0f; return; }
    const float alvo = (1.0f - margemEspalhar()) / G.tiqueMedio, alvoAbs = alvo * tamS;
    if (E.taxaAbs <= 0.0f) E.taxaAbs = alvoAbs;
    else { const float al = alvoAbs > E.taxaAbs ? 0.5f : 0.3f; E.taxaAbs = E.taxaAbs * (1.0f - al) + alvoAbs * al; }
    // PX21 V80st (teste canhao.txt sem limite 07/12/2026, PX21_DIAG_BOLA no fim da repeticao): quando a bola FREAVA, a velocidade
    // suavizada (so cai 30% por tique) ficava grande demais para o passo novo: o passo inteiro entrava no proprio quadro do tique
    // (resto 0,000 em 153,6324 / 153,9397 / 154,1073) e a bola ficava PARADA nos quadros seguintes; acelerando, ficava pequena e
    // acumulava atraso. Agora a suavizada fica presa entre 0,85x e 1,15x da do tique (alvoAbs). Simulacao (quadros 12,5-15,5 ms,
    // tique 1/30): constante 0,91..1,12, senoide 0,84..1,18, freando 0,80..1,19 e ZERO paradas (antes 0,47..1,27 com 39 paradas
    // freando). PX21_ESPALHAR_LIMITE=0 volta ao antigo (sem limite).
    {
      E.taxaAbs = std::min(std::max(E.taxaAbs, alvoAbs * 0.85f), alvoAbs * 1.15f); }
    E.taxa = E.taxaAbs / tamS;
}
// o que faltou do tique anterior volta a posicao verdadeira (antes do script, no tique; ou quando a entidade deixa de estar acima).
// guardar = true (V80sq): o que faltou fica como sobra para o passo seguinte (so a imagem fica atras; o jogo ve a verdadeira).
inline void espalharFechar(uint8_t *ram, uint32_t ent, Espalhar &E, bool guardar = false) {
    E.temSobra = false;
    if (E.resto <= 0.0f) return;
    float *p = posDe(ram, ent), *a = angDe(ram, ent);
    if (E.temPos) for (int k = 0; k < 3; ++k) p[k] += E.d[k] * E.resto;
    if (E.temAng) for (int k = 0; k < 3; ++k) a[k] += E.ang[k] * E.resto;
    if (guardar ) {
        for (int k = 0; k < 3; ++k) { E.sobraP[k] = E.temPos ? E.d[k] * E.resto : 0.0f; E.sobraA[k] = E.temAng ? E.ang[k] * E.resto : 0.0f; }
        E.temSobra = true;
    }
    espalharQuat(ram, ent, E, 1.0f);
    E.resto = 0.0f;
}
inline uint32_t regDe(const uint8_t *ram, uint32_t ent) { uint32_t r; std::memcpy(&r, ram + ((ent + 0x1E8u) & 0x1FFFFFCu), 4); return r; }
inline void foraNoComeco(uint8_t *ram, uint32_t ent) { // antes do deslocamento e do empurrao do motor (0x1610B0)
    if (!ram || !ent ) return;
    auto &m = espalhados(); auto it = m.find(ent); if (it == m.end()) return;
    Espalhar &E = it->second; E.temExt = false;
    if (!E.temFimUpd || E.regUpd != regDe(ram, ent) || !g().acima) { E.temFimUpd = false; E.extSemTique = false; return; }
    E.temFimUpd = false;
    const float *p = posDe(ram, ent); float q = 0.0f; for (int k = 0; k < 3; ++k) { E.ext[k] = p[k] - E.fimUpd[k]; q += E.ext[k] * E.ext[k]; }
    const bool mudou = q > 1e-10f;
    if (!g().tique) { E.extSemTique = mudou; return; }                       // tambem fora do tique: ja anda em todo quadro
    E.temExt = mudou && !E.extSemTique && q <= 36.0f;                        // salto (> 6): inteiro
    if (E.temExt) diagEspalhar(ent, "fora-antes", p, std::sqrt(q));
}
inline void foraNoFim(const uint8_t *ram, uint32_t ent) { // fim da atualizacao do objeto (0x161198)
    px21larga::escritor() = 0; // V80zzc
    if (!ram || !ent || !g().acima) return;
    auto &m = espalhados(); auto it = m.find(ent); if (it == m.end()) return;
    Espalhar &E = it->second; std::memcpy(E.fimUpd, ram + ((ent + 0x1A0u) & 0x1FFFFFCu), 12); E.regUpd = regDe(ram, ent); E.temFimUpd = true;
}
// tique: antes do script desta entidade (depois de rodar() == true)
inline void espalharAntes(uint8_t *ram, uint32_t ent) {
    Global &G = g();
    if (!ram || !ent) return;
    // PX21 V80t: o "seguidor" que adivinhava pelo movimento (V80su/V80sw) foi REMOVIDO (com o relogio pegava todo personagem movido pela
    // fisica = lento/tremendo). A escrita de posicao por outro script e tratada na hora em que acontece (escritasDeFora).
    { auto &m = espalhados(); auto it = m.find(ent); if (it != m.end()) {
        Espalhar &E0 = it->second;
        E0.moveuFora = false; E0.temFimAnt = false;
        std::memcpy(E0.mostrada, posDe(ram, ent), 12); E0.mostradaNo = G.numeroTique; // V80ta: antes de fechar o resto
        espalharFechar(ram, ent, E0, true); } } // V80sq: guarda a sobra
    if (!G.acima || G.livreAgora) { auto &m = espalhados(); auto it = m.find(ent); if (it != m.end()) it->second.temSobra = false; return; }
    Espalhar &E = espalhados()[ent];
    if (E.mostradaNo != G.numeroTique) { std::memcpy(E.mostrada, posDe(ram, ent), 12); E.mostradaNo = G.numeroTique; } // V80ta
    std::memcpy(E.antes, posDe(ram, ent), 12);
    if (E.temExt) { for (int k = 0; k < 3; ++k) E.antes[k] -= E.ext[k]; E.temExt = false; } // V80xi: a escrita de fora faz parte do passo deste tique
    std::memcpy(E.angAntes, angDe(ram, ent), 12); std::memcpy(E.qAntes, quatDe(ram, ent), 16);
    E.medindo = true; E.tiqueNo = G.numeroTique;
    { // V80sa (diagnostico): campos que o script muda
      }
}
// volta do script (label_161140): o passo do tique vira passo pelo tempo
inline void espalharDepoisCorpo(uint8_t *ram, uint32_t ent) {
    if (!ram || !ent) return;
    auto &m = espalhados(); auto it = m.find(ent);
    if (it == m.end() || !it->second.medindo) return;
    Espalhar &E = it->second; E.medindo = false;
    // PX21 V80sl (usuario: "o cabelo do Chama esta preso na cabeca agora mas esta piscando"): peca que o script grudou num osso neste
    // tique (V80sj) nao e espalhada: o espalhar a puxava de volta uma fracao do passo no quadro do tique e o regrudar a colocava no
    // osso nos outros -> pulava entre os dois lugares. Fica onde o grudar a deixou.
    { auto itN = nativasRep().find(ent); if (itN != nativasRep().end() && !itN->second.empty()) { E.resto = 0.0f; return; } }
    float *p = posDe(ram, ent);
    float d[3], q = 0.0f, *a = angDe(ram, ent), *qa = quatDe(ram, ent);
    for (int k = 0; k < 3; ++k) { d[k] = p[k] - E.antes[k]; q += d[k] * d[k]; }
    E.temPos = q > 1e-10f && q <= 36.0f;                                     // parado ou salto (> 6): inteiro
    float da[3]; bool mudouAng = false, angOk = true;
    for (int k = 0; k < 3; ++k) { da[k] = a[k] - E.angAntes[k]; if (da[k] != 0.0f) mudouAng = true; if (!(std::fabs(da[k]) <= 20.0f)) angOk = false; }
    E.temAng = mudouAng && angOk;                                            // angulo trocado de uma vez (> 20 rad) ou NaN: inteiro
    // PX21 V80sq: a sobra do tique anterior soma ao passo deste (salto ou angulo trocado de uma vez: a sobra e descartada = a imagem
    // vai direto a posicao verdadeira, como antes)
    if (E.temSobra) {
        const bool saltoP = q > 36.0f, saltoA = mudouAng && !angOk;
        float qs = 0.0f, as = 0.0f; for (int k = 0; k < 3; ++k) { qs += E.sobraP[k] * E.sobraP[k]; as += std::fabs(E.sobraA[k]); }
        if (!saltoP && qs > 1e-10f) { for (int k = 0; k < 3; ++k) d[k] += E.sobraP[k]; E.temPos = true; }
        if (!saltoA && as > 0.0f) { if (!E.temAng) for (int k = 0; k < 3; ++k) da[k] = 0.0f; for (int k = 0; k < 3; ++k) da[k] += E.sobraA[k]; E.temAng = true; }
        E.temSobra = false;
    }
    E.temQuat = std::memcmp(qa, E.qAntes, 16) != 0 && quatUnitario(qa) && quatUnitario(E.qAntes);
    if (!E.temPos && !E.temAng && !E.temQuat) { E.resto = 0.0f; E.taxa = 0.0f; /* V80sq: taxaAbs fica (o deslocamento do motor, logo depois, continua suavizado) */ std::memcpy(E.fimAnt, p, 12); E.temFimAnt = true; /* V80su */
        E.quadrosApos = 0; if (!E.tardioNoPeriodo) E.porQuadro = false; E.tardioNoPeriodo = false; /* V80sw */ return; }
    { float t2 = 0.0f; // V80sq: tamanho do passo total (posicao; so angulo: o angulo)
      if (E.temPos) for (int k = 0; k < 3; ++k) t2 += d[k] * d[k]; else if (E.temAng) for (int k = 0; k < 3; ++k) t2 += da[k] * da[k];
      taxaNoTique(E, std::sqrt(t2)); }
    const float f = fracaoQuadroEspalhar(E); // V80sq
    std::memcpy(E.d, d, 12); std::memcpy(E.ang, da, 12);
    E.resto = 1.0f - f;
    if (E.temPos) for (int k = 0; k < 3; ++k) p[k] -= d[k] * E.resto;
    if (E.temAng) for (int k = 0; k < 3; ++k) a[k] -= da[k] * E.resto;
    if (E.temQuat) { std::memcpy(E.q0, E.qAntes, 16); std::memcpy(E.q1, qa, 16); std::memcpy(E.qEscrito, qa, 16); espalharQuat(ram, ent, E, f); }
    if (E.resto <= 0.0f) { E.resto = 0.0f; espalharQuat(ram, ent, E, 1.0f); }
    std::memcpy(E.fimAnt, p, 12); E.temFimAnt = true; // V80su
    E.quadrosApos = 0; if (!E.tardioNoPeriodo) E.porQuadro = false; E.tardioNoPeriodo = false; // V80sw
}
inline void escritasDeFora(uint8_t *ram, uint32_t autor) {
    Global &G = g();
    if (!ram || !G.acima || !G.tique) return;
    for (auto &kv : espalhados()) {
        if (kv.first == autor) continue;
        Espalhar &E = kv.second;
        if (!E.temFimAnt || E.medindo || E.tiqueNo != G.numeroTique) continue; // so quem ja rodou NESTE tique (posicao de referencia valida)
        float *p = posDe(ram, kv.first); float d[3], q = 0.0f;
        for (int k = 0; k < 3; ++k) { d[k] = p[k] - E.fimAnt[k]; q += d[k] * d[k]; }
        if (!(q > 1e-10f) || q > 36.0f) { if (q > 36.0f) std::memcpy(E.fimAnt, p, 12); continue; } // parada ou salto (> 6): fica inteiro
        // PX21 V80ta (tempo variavel, repeticao 204623 a ~115 FPS: o quadro do tique andava ~40% a mais): o caminho e medido a partir
        // do que estava NA TELA no comeco deste quadro (antes de o tique fechar o resto do passo anterior) e repartido pela MESMA regra
        // de velocidade do passo proprio (taxaNoTique/fracaoQuadroEspalhar: sobra, margem e suavizacao). O giro proprio continua
        // espalhado (o que falta dele e mantido, so reescalado para o resto novo).
        const bool temRef = E.mostradaNo == G.numeroTique;
        float ref[3]; std::memcpy(ref, temRef ? E.mostrada : E.fimAnt, 12);
        float t2 = 0.0f; for (int k = 0; k < 3; ++k) { d[k] = p[k] - ref[k]; t2 += d[k] * d[k]; }
        if (t2 > 36.0f) { std::memcpy(ref, E.fimAnt, 12); t2 = 0.0f; for (int k = 0; k < 3; ++k) { d[k] = p[k] - ref[k]; t2 += d[k] * d[k]; } }
        const float restoAng = (E.temAng && E.resto > 0.0f) ? E.resto : 0.0f;
        if (E.temQuat && E.resto > 0.0f) espalharQuat(ram, kv.first, E, 1.0f);
        taxaNoTique(E, std::sqrt(t2));
        const float f = fracaoQuadroEspalhar(E);
        std::memcpy(E.d, d, 12); E.temPos = true; E.temQuat = false; E.temSobra = false;
        for (int k = 0; k < 3; ++k) p[k] = ref[k] + d[k] * f;
        E.resto = 1.0f - f; if (E.resto < 1e-4f) E.resto = 0.0f;
        if (restoAng > 0.0f && E.resto > 0.0f) { const float r = restoAng / E.resto; for (int k = 0; k < 3; ++k) E.ang[k] *= r; }
        else if (restoAng > 0.0f) { float *an = angDe(ram, kv.first); for (int k = 0; k < 3; ++k) an[k] += E.ang[k] * restoAng; E.temAng = false; }
        else E.temAng = false;
        std::memcpy(E.fimAnt, p, 12); std::memcpy(E.fimUpd, p, 12); // V80xi: ja tratada aqui
    }
}
inline void espalharDepois(uint8_t *ram, uint32_t ent) {
    espalharDepoisCorpo(ram, ent);
    escritasDeFora(ram, ent); // V80t: posicoes que ESTE script escreveu em outras entidades
}
// quadro sem tique (o script desta entidade nao roda): a parte do tempo deste quadro
inline void espalharQuadro(uint8_t *ram, uint32_t ent) {
    if (!ram || !ent) return;
    auto &m = espalhados(); auto it = m.find(ent);
    if (it == m.end()) return;
    ++it->second.quadrosApos; // V80sw
    {
        Espalhar &E0 = it->second;
        if (E0.resto <= 0.0f) return;
    }
    Espalhar &E = it->second;
    if (!g().acima) { espalharFechar(ram, ent, E); return; }
    const float a = std::min(E.resto, fracaoQuadroEspalhar(E)); // V80sq
    float *p = posDe(ram, ent), *an = angDe(ram, ent);
    if (E.temPos) for (int k = 0; k < 3; ++k) p[k] += E.d[k] * a;
    if (E.temAng) for (int k = 0; k < 3; ++k) an[k] += E.ang[k] * a;
    E.resto -= a; if (E.resto < 1e-4f) E.resto = 0.0f;
    espalharQuat(ram, ent, E, 1.0f - E.resto);
    std::memcpy(E.fimAnt, p, 12); // V80su
}


// V80sa (3a, gravacao do usuario 04/12 no sem limite, diagnostico por quadro): a BOLA (script "Cannonball") nao anda pela posicao
// gravada no script: o deslocamento do quadro (+0x2D0..+0x2D8, giro +0x2E0, somados a posicao/+0x1B4 pelo motor em 0x1610E0 no
// quadro SEGUINTE) so sai no quadro do tique (animacao/script do tique) e e zero nos outros: a bola ficava parada 3-4 quadros e
// pulava 0,35-0,5 de uma vez. Aqui (0x161170, depois da sub_00163950): num quadro de tique desta entidade, se nos quadros sem tique
// desde o anterior o deslocamento foi zero (movimento so do tique), ele sai do +0x2D0/+0x2E0 e entra no espalhar pelo tempo, como o
// passo do script. Quem tem deslocamento em todo quadro (animacao normal) nao muda.
inline void espalharDesloc(uint8_t *ram, uint32_t ent) {
    Global &G = g();
    if (!ram || !ent || !G.acima) return;
    auto &m = espalhados(); auto it = m.find(ent);
    if (it == m.end()) return;
    Espalhar &E = it->second;
    float *d = reinterpret_cast<float *>(ram + ((ent + 0x2D0u) & 0x1FFFFFCu)), *gr = reinterpret_cast<float *>(ram + ((ent + 0x2E0u) & 0x1FFFFFCu));
    const float q = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    const bool tem = q > 1e-12f || gr[0] != 0.0f;
    // PX21 V80sp (teste do usuario 06/12/2026 192651, PX21_DIAG_BOLA: o Bala de Canhao rolando andava 0,5 por tique e ficava parado
    // nos quadros do meio, marcado "tique-inteiro"; o espalhar do deslocamento so entrou 14 vezes): nos quadros sem tique o motor
    // deixa um deslocamento PEQUENO (ex. so a gravidade) e a regra antiga ("zero em todo quadro sem tique") recusava o espalhar.
    // Agora: e "so do tique" se o maior deslocamento dos quadros sem tique for menor que 1/10 do deslocamento do tique (q: 1/100).
    // O pequeno de todo quadro continua com o motor. PX21_DESLOC_PROPORCAO=0 volta a regra antiga.
    if (!(G.tique && E.tiqueNo == G.numeroTique)) { // quadro sem tique
        if (tem) E.quadrosSemDesloc = std::max(E.quadrosSemDesloc, 0) + 1 ; else ++E.quadrosSemDesloc;
        E.qMaxSemTique = std::max(E.qMaxSemTique, q);
        return;
    }
    const bool soNoTique = E.quadrosSemDesloc > 0 && (E.qMaxSemTique < q * 0.01f);
    
    E.quadrosSemDesloc = 0; E.qMaxSemTique = 0.0f;
    if (!tem || !soNoTique || q > 36.0f || !(std::fabs(gr[0]) <= 20.0f)) return;
    float *p = posDe(ram, ent), *a = angDe(ram, ent);
    if (E.resto <= 0.0f) { E.resto = 1.0f - std::min(1.0f, fracaoEspalhar() /* V80so */ * (1.0f - margemEspalhar()) /* V80sq */); E.temPos = false; E.temAng = false; E.temQuat = false; }
    const float feito = 1.0f - E.resto;
    if (!E.temPos) { E.d[0] = E.d[1] = E.d[2] = 0.0f; E.temPos = true; }
    if (!E.temAng) { E.ang[0] = E.ang[1] = E.ang[2] = 0.0f; E.temAng = true; }
    for (int k = 0; k < 3; ++k) { E.d[k] += d[k]; p[k] += d[k] * feito; d[k] = 0.0f; }
    E.ang[1] += gr[0]; a[1] += gr[0] * feito; gr[0] = 0.0f;
    if (E.resto <= 0.0f) E.resto = 0.0f;
    { float t2 = 0.0f; for (int k = 0; k < 3; ++k) t2 += E.d[k] * E.d[k]; taxaNoTique(E, std::sqrt(t2)); } // V80sq: o passo total mudou
}

// PX21 V80xi (usuario 19/12: "leves engasgos com o personagem se movimentando"; antes: "engasga quando encosta no inimigo"). EMPURRAO
// entre personagens que se encostam: as colisoes somam em +0x2F0 (X), +0x2F8 (Z) e +0x2FC (quantas) e a sub_00161A38 aplica a media na
// posicao. Quem calcula roda no tique de 1/30 s: o empurrao inteiro entrava num quadro e nada no outro (medido: 0,18 / 0,02 alternado
// por dezenas de quadros). Agora a parte que chega so de vez em quando e repartida entre os quadros do tique; a que chega em todo
// quadro fica como era. Total andado igual. PX21_EMPURRAO_LISO=0 desliga. Portavel (C++17).
struct Empurrao { float x = 0, z = 0, resto = 0; bool chegouAntes = false; uint64_t vez = 0; };
inline void empurraoLiso(uint8_t *ram, uint32_t ent) {
    if (!ram || !ent || !g().acima) return;
    static std::unordered_map<uint32_t, Empurrao> mapa; // thread do EE
    int32_t n; std::memcpy(&n, ram + ((ent + 0x2FCu) & 0x1FFFFFCu), 4);
    auto it = mapa.find(ent); if (it == mapa.end()) { if (n <= 0) return; if (mapa.size() > 4096u) mapa.clear(); it = mapa.emplace(ent, Empurrao{}).first; }
    Empurrao &E = it->second; float *p = posDe(ram, ent), *v = reinterpret_cast<float *>(ram + ((ent + 0x2F0u) & 0x1FFFFFCu));
    const uint64_t agora = px21ritmo::vblanks().load(std::memory_order_relaxed);
    if (agora - E.vez > 6u) { E.resto = 0.0f; E.chegouAntes = false; } // entidade nova no mesmo lugar, ou parada (pausa)
    E.vez = agora;
    const float f = std::min(1.0f, px21ritmo::passoExato() ? g().dtQuadro * 60.0f / float(std::max(1, px21passo::batidasPedidas().load(std::memory_order_relaxed))) : fracaoEspalhar());
    if (n > 0) {
        if (E.resto > 0.0f) { p[0] += E.x * E.resto; p[2] += E.z * E.resto; E.resto = 0.0f; } // o que faltava do anterior
        if (!E.chegouAntes && f < 1.0f && std::fabs(v[0]) + std::fabs(v[2]) < 6.0f * float(n)) {
            E.x = v[0] / float(n); E.z = v[2] / float(n); E.resto = 1.0f - f; v[0] *= f; v[2] *= f; // a rotina do jogo divide por n e soma
        }
        E.chegouAntes = true;
    } else {
        if (E.resto > 0.0f) { const float a = std::min(E.resto, f); p[0] += E.x * a; p[2] += E.z * a; E.resto -= a; if (E.resto < 1e-4f) E.resto = 0.0f; }
        E.chegouAntes = false;
    }
}

} // namespace px21tique
