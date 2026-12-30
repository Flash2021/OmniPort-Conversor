// PX21 V80pk (etapa 18, skinning NA GPU como um jogo de PC, passo 1): REGISTRO DOS PEDACOS DO SKINNING E CONFERENCIA DA LIGACAO.
//
// O rastreador V80ph provou que so o desenho le os vertices deformados (px21malha::lerCodigos). Para a GPU deformar no lugar da CPU,
// cada lote de desenho precisa saber de que vertices da malha na POSE FIXA ele veio e com que ossos. Aqui (generico: vale para
// qualquer jogo com o mesmo microprograma da VU0, ex.: The Secret Saturdays):
//  - chunk(): no laco do skinning (px21skinlaco::rodar), o pedaco atual no SPR -> origem na RAM (px21sprorigem), PALETA (as linhas
//    da memoria de dados da VU0 que os indices usam) e os indices de entrada (vi1/vi2/vi3 = ossos do 1o vertice);
//  - peca(): na copia da saida (Ben 10: sub_0015F198, 0x15f584), o destino das posicoes/normais -> (1o registro na pose fixa,
//    quantidade, indices de entrada desse vertice, paleta);
//  - conferir(): na leitura das listas (lerCadeia), o sublote cujas posicoes vem de um pedaco registrado e recalculado pela formula
//    (a mesma conferida na V80pi: posicoes ate 0,07%) e comparado com o que a CPU gravou. PX21_SKIN_GPU_LIGA=1 (diagnostico).
// Formula por vertice k (registro de 32 B na pose fixa: p em +0, 8 int16 em +16: n = 0..2 normal 12.12, w = 4..6 pesos 12.12):
//   ossos de k = do registro k-1 (o 1o: indices de entrada): M = int16(p.w), N1 = int16[3], N2 = int16[7] (QW na paleta);
//   pos = w.x*(M*p) + w.y*(N1*p) + w.z*(N2*p) (com translacao); normal = (w.x*(M3*n) + ...)*16, byte de baixo (FTOI4).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map> // V80pk4
#include <memory> // V80sc
#include <unordered_map>
#include <vector>
#include "runtime/reescrita/px21_spr_origem.h"
#include "runtime/reescrita/px21_passo_jogo.h"
#include "runtime/reescrita/px21_skin_placa.h" // V80ti

namespace px21skingpu {

// PX21 V80sc (diagnostico, desligado: PX21_DIAG_SKIN_FALHA=indice inicial): por 60 indices da repeticao, cada sublote que a formula
// NAO cobre inteiro (com o motivo), cada pedaco apagado por sobreposicao e cada limpeza do mapa. No modo GPU a CPU nao deforma os
// vertices dos pedacos registrados (so o ultimo par): vertice que a formula pula fica com lixo do SPR na RAM -> espinhos.
inline bool diagFalha() {
    return false;
}

constexpr uint32_t kPaletas = 4096u; // anel de paletas (pedacos do skinning recentes)
// PX21 V80sc (espinhos na troca de modelo, diagnostico PX21_DIAG_SKIN_FALHA no teste 153612): no quadro da troca o jogo desenha o
// modelo que volta (ex.: o Ben depois do Bala de Canhao) com o buffer da ULTIMA vez que ele foi deformado, sem passar pelo laco do
// skinning. Na CPU esse buffer tem a ultima pose de verdade; no modo GPU a CPU nunca gravou ali, entao depende da formula, mas a
// paleta (ossos) desses pedacos estava num anel de 4096 ja reaproveitado ("paleta reaproveitada", formula=0) e o desenho usava o
// lixo da RAM -> triangulo preto/espinhos. Agora cada pedaco segura a SUA paleta (shared_ptr) enquanto existir no mapa: a formula
// refaz a ultima pose, igual a CPU. O anel so reaproveita a memoria de uma paleta que nenhum pedaco usa mais.
struct Paleta { std::vector<uint8_t> linhas; uint32_t geracao = 0; };
struct Chunk { bool ok = false; uint32_t sprBase = 0, restRam = 0, nRec = 0, paleta = 0; int32_t vi[3] = {0, 0, 0}; const uint8_t *spr = nullptr;
               std::shared_ptr<const Paleta> pal; }; // V80sc
struct Peca { uint32_t restRam = 0, n = 0, paleta = 0; int32_t vi[3] = {0, 0, 0}; uint32_t geracaoPaleta = 0;
               std::shared_ptr<const Paleta> pal; // V80sc: a paleta do pedaco (viva enquanto o pedaco estiver no mapa)
               uint8_t amostra[24] = {}; }; // V80sc: 1a e ultima posicao que a copia grava na RAM (vindas da saida no SPR)
struct Estado {
    std::shared_ptr<Paleta> paletas[kPaletas]; // V80sc: shared_ptr (os pedacos seguram a sua)
    uint32_t proxPaleta = 0, geracao = 0;
    Chunk atual;
    std::map<uint32_t, Peca> porPos; // V80pk4: destino das posicoes (RAM) -> pedaco, ORDENADO (busca por faixa: o lote corta os pedacos)
    std::unordered_map<uint32_t, uint32_t> porAtr; // destino das normais (RAM) -> destino das posicoes
    std::vector<std::pair<uint32_t, Peca>> *captura = nullptr; // V81o (diagnostico): o que o caminho antigo registrou
    // contas da conferencia
    uint64_t pecas = 0, sublotesSemPeca = 0, vertices = 0;
    uint64_t substituidos = 0, vertSubst = 0; // V80pl; V80sc: pedacos recusados pela amostra
     uint32_t amostras = 0; // V80pk2: por que nao ligou
    uint64_t nrmComps = 0; double posMaxRel = 0; uint32_t nrmMaxDif = 0, linhas = 0;
};
inline Estado &e() { static Estado s; return s; }

// le uma linha (QW) da paleta 'pal' no endereco de QW 'vi' (+r) como na memoria da VU0 (4 KB, enderecos com mascara)
inline void linha(const Paleta &pal, int32_t vi, uint32_t r, float out[4]) {
    const uint32_t off = (uint32_t(vi + int32_t(r)) * 16u) & 4095u;
    if (off + 16u <= pal.linhas.size()) std::memcpy(out, pal.linhas.data() + off, 16); else { out[0] = out[1] = out[2] = out[3] = 0.0f; }
}

// o pedaco do SPR que o laco do skinning vai processar (p = SPR + base, nRec registros de 32 B), com a memoria de dados da VU0 ja
// com os ossos do pedaco e os indices de entrada
inline void resumoV80pk2(); // V80pk2
inline bool chunk(const uint8_t *spr, uint32_t base, uint32_t nRec, const uint8_t *vuData, const int32_t viEntrada[4], const uint8_t *rdram = nullptr) { // V80pl: true = registrado; V80sc: rdram
    Estado &s = e();
    
    Chunk &c = s.atual; c.ok = false;
    uint32_t ram = 0;
    // V80pk3: o laco processa 1 registro a mais que o pedaco (o extra do pipeline, alem do que a DMA trouxe): a continuidade e
    // conferida so nos nRec-1 registros que vieram da DMA (nenhum pedaco de saida usa o extra).
    if (nRec < 2u || !px21sprorigem::continuo(base, (nRec - 1u) * 32u, ram)) {  return false; }
    // PX21 V80sc (espinhos no quadro da troca de modelo, so com o skinning na GPU; na CPU limpo, teste 145803): a origem guardada do
    // SPR pode apontar para a pose fixa de OUTRO modelo (o SPR recebeu o modelo novo por um caminho que nao atualizou a origem, ou a
    // memoria da origem ja foi reaproveitada). A formula le a pose fixa na RAM: so registra se os registros na RAM sao os MESMOS
    // bytes que o laco tem no SPR; diferente -> o laco inteiro na CPU (como "sem origem"). PX21_SKIN_GPU_ORIGEM=0 desliga.
    if (rdram && std::memcmp(spr + base, rdram + (ram & 0x1FFFFFFu), size_t(nRec - 1u) * 32u) != 0) {  return false; }
    // linhas da paleta usadas: o maior indice (entrada + os 3 de cada registro) + 4
    int32_t maior = std::max({viEntrada[1], viEntrada[2], viEntrada[3]});
    const uint8_t *p = spr + base;
    for (uint32_t k = 0; k < nRec; ++k) {
        int16_t h[8]; std::memcpy(h, p + 32u * k + 16u, 16); uint32_t pw; std::memcpy(&pw, p + 32u * k + 12u, 4);
        maior = std::max({maior, int32_t(int16_t(pw & 0xFFFFu)), int32_t(h[3]), int32_t(h[7])});
    }
    const uint32_t bytes = std::min<uint32_t>(4096u, uint32_t(std::max(0, maior) + 4) * 16u);
    const uint32_t id = s.proxPaleta; s.proxPaleta = (s.proxPaleta + 1u) % kPaletas;
    std::shared_ptr<Paleta> &slot = s.paletas[id];
    if (!slot || slot.use_count() > 1) slot = std::make_shared<Paleta>(); // V80sc: em uso por algum pedaco -> outra memoria
    Paleta &pal = *slot; pal.linhas.assign(vuData, vuData + bytes); pal.geracao = ++s.geracao;
    c.ok = true; c.sprBase = base; c.restRam = ram; c.nRec = nRec; c.paleta = id; c.spr = spr; c.pal = slot;
    c.vi[0] = viEntrada[1]; c.vi[1] = viEntrada[2]; c.vi[2] = viEntrada[3];
    return true;
}

// a copia de um pedaco da saida: sprCursor = endereco no SPR (0x70000000 + off) das posicoes deste pedaco; n = quantidade;
// posDst/atrDst = destinos na RAM (0 = sem destino)
inline void peca(uint32_t sprCursor, uint32_t n, uint32_t posDst, uint32_t atrDst) {
    Estado &s = e();
    const Chunk &c = s.atual;
    if (!c.ok || !n || !posDst) { 
        return; }
    const uint32_t off = sprCursor & 0x3FFFu, saida = c.sprBase + 0x1540u;
    if (off < saida || ((off - saida) % 12u)) {
        
        return;
    }
    const uint32_t idx = (off - saida) / 12u;
    if (idx + n > c.nRec - 1u) {  // V80pk3: so os registros da DMA
        return; }
    Peca pc; pc.restRam = c.restRam + idx * 32u; pc.n = n; pc.paleta = c.paleta; pc.geracaoPaleta = c.pal->geracao; pc.pal = c.pal; // V80sc
    // V80sc: a copia (logo depois daqui) leva as posicoes da saida no SPR para posDst sem mudar os bytes: guarda a 1a e a ultima
    std::memcpy(pc.amostra, c.spr + off, 12); std::memcpy(pc.amostra + 12, c.spr + ((off + (n - 1u) * 12u) & 0x3FFFu), 12);
    if (idx == 0) { pc.vi[0] = c.vi[0]; pc.vi[1] = c.vi[1]; pc.vi[2] = c.vi[2]; }
    else {
        const uint8_t *r = c.spr + c.sprBase + 32u * (idx - 1u);
        int16_t h[8]; std::memcpy(h, r + 16, 16); uint32_t pw; std::memcpy(&pw, r + 12, 4);
        pc.vi[0] = int32_t(int16_t(pw & 0xFFFFu)); pc.vi[1] = h[3]; pc.vi[2] = h[7];
    }
    if (s.porPos.size() > 65536u) {
                                    s.porPos.clear(); s.porAtr.clear(); }
    { // V80pk6: enderecos com a mascara da RAM de 32 MB (o jogo grava pelo segmento 0x30000000 acelerado sem cache). V80pk4: tira pedacos antigos que se sobrepoem a este (o buffer de destino e reaproveitado com outros cortes)
        const uint32_t ini = posDst & 0x01FFFFFFu, fim = ini + n * 12u;
        auto it = s.porPos.lower_bound(ini);
        if (it != s.porPos.begin()) { auto pr = std::prev(it); if (pr->first + pr->second.n * 12u > ini) it = pr; }
        while (it != s.porPos.end() && it->first < fim) {
            it = s.porPos.erase(it);
        }
    }
    if (s.captura) s.captura->emplace_back(posDst & 0x01FFFFFFu, pc); // V81o
    s.porPos[posDst & 0x01FFFFFFu] = pc;
    if (atrDst) s.porAtr[atrDst & 0x01FFFFFFu] = posDst & 0x01FFFFFFu;
    ++s.pecas;
}

// PX21 V81o: registro direto (px21_skin_inteiro.h): o mesmo pedaco no mesmo lugar troca so os ossos, sem tirar e por no mapa
inline void guardarPeca(uint32_t ini, Peca &&pc) {
    Estado &s = e(); const uint32_t fim = ini + pc.n * 12u; ++s.pecas;
    if (s.porPos.size() > 65536u) { s.porPos.clear(); s.porAtr.clear(); }
    auto it = s.porPos.lower_bound(ini);
    if (it != s.porPos.begin()) { auto pr = std::prev(it); if (pr->first + pr->second.n * 12u > ini) s.porPos.erase(pr); }
    if (it != s.porPos.end() && it->first == ini) {
        auto prox = std::next(it); while (prox != s.porPos.end() && prox->first < fim) prox = s.porPos.erase(prox);
        it->second = std::move(pc); return;
    }
    while (it != s.porPos.end() && it->first < fim) it = s.porPos.erase(it);
    s.porPos.emplace_hint(it, ini, std::move(pc));
}

// V80pk4: o vertice no endereco 'addr' (posicao deformada na RAM): pedaco que o contem, registro na pose fixa e indices dos ossos
// (do registro anterior na RAM, ou os de entrada do pedaco no 1o vertice). false = nenhum pedaco registrado contem o endereco.
inline bool vertice(const uint8_t *rdram, uint32_t addr, const Paleta *&pal, const uint8_t *&rec, int32_t idx[3]) {
    Estado &s = e();
    auto it = s.porPos.upper_bound(addr);
    if (it == s.porPos.begin()) return false;
    --it;
    const Peca &pc = it->second;
    const uint32_t d = addr - it->first;
    if (d >= pc.n * 12u || (d % 12u)) return false;
    if (!pc.pal) return false;
    const Paleta &pl = *pc.pal; // V80sc
    const uint32_t local = d / 12u;
    pal = &pl;
    rec = rdram + ((pc.restRam + 32u * local) & 0x1FFFFFFu);
    if (local == 0) { idx[0] = pc.vi[0]; idx[1] = pc.vi[1]; idx[2] = pc.vi[2]; }
    else {
        const uint8_t *ant = rec - 32;
        uint32_t pw; std::memcpy(&pw, ant + 12, 4); int16_t h[8]; std::memcpy(h, ant + 16, 16);
        idx[0] = int32_t(int16_t(pw & 0xFFFFu)); idx[1] = h[3]; idx[2] = h[7];
    }
    return true;
}

// formula de um vertice (registro 'rec' e indices iM/iN1/iN2 deste vertice); devolve pos[3] e normal em bytes nb[3]
inline void formula(const Paleta &pal, const uint8_t *rec, int32_t iM, int32_t iN1, int32_t iN2, float pos[3], int8_t nb[3]) {
    float pf[4]; std::memcpy(pf, rec, 16);
    int16_t h[8]; std::memcpy(h, rec + 16, 16);
    const float w[3] = {float(h[4]) / 4096.0f, float(h[5]) / 4096.0f, float(h[6]) / 4096.0f};
    const float nf[3] = {float(h[0]) / 4096.0f, float(h[1]) / 4096.0f, float(h[2]) / 4096.0f};
    const int32_t idx[3] = {iM, iN1, iN2};
    float ap[3][3], an[3][3];
    for (int b = 0; b < 3; ++b) {
        float l0[4], l1[4], l2[4], l3[4]; linha(pal, idx[b], 0, l0); linha(pal, idx[b], 1, l1); linha(pal, idx[b], 2, l2); linha(pal, idx[b], 3, l3);
        for (int c = 0; c < 3; ++c) {
            ap[b][c] = l0[c] * pf[0] + l1[c] * pf[1] + l2[c] * pf[2] + l3[c];
            an[b][c] = l0[c] * nf[0] + l1[c] * nf[1] + l2[c] * nf[2];
        }
    }
    for (int c = 0; c < 3; ++c) {
        pos[c] = w[0] * ap[0][c] + w[1] * ap[1][c] + w[2] * ap[2][c];
        const float v = (w[0] * an[0][c] + w[1] * an[1][c] + w[2] * an[2][c]) * 16.0f;
        const int32_t iv = v >= 2147483647.0f ? 2147483647 : v <= -2147483648.0f ? int32_t(0x80000000u) : int32_t(v);
        nb[c] = int8_t(uint8_t(uint32_t(iv) & 0xFFu));
    }
}

// conferencia: sublote com posicoes lidas da RAM em ramPos (n vertices) e normais em ramAtr; crus = 48 B por vertice (posicao em +0,
// atributo em +32, inteiros de 32 bits)
inline void conferir(const uint8_t *rdram, uint32_t ramPos, uint32_t ramAtr, uint32_t n, const uint8_t *crus) {
    Estado &s = e();
    // V80pk4: por vertice (o sublote pode comecar no meio de um pedaco ou atravessar dois)
    {
        const Paleta *pal0; const uint8_t *rec0; int32_t i0[3];
        if (!vertice(rdram, ramPos & 0x01FFFFFFu, pal0, rec0, i0)) {
            ++s.sublotesSemPeca;
            static uint32_t amostrasSem = 0; // V80pk5: exemplos depois de haver pedacos, com o pedaco mais proximo
            if (s.porPos.size() > 100u && amostrasSem < 24u && (s.sublotesSemPeca % 997u) == 0u) {
                ++amostrasSem;
                const uint32_t a = ramPos & 0x01FFFFFFu;
                auto it = s.porPos.upper_bound(a);
                if (it != s.porPos.begin()) { auto pr = std::prev(it);   }
            }
            return;
        }
    }
    
    for (uint32_t k = 0; k < n; ++k) {
        const Paleta *palp; const uint8_t *rec; int32_t ix[3];
        if (!vertice(rdram, (ramPos & 0x01FFFFFFu) + 12u * k, palp, rec, ix)) continue;
        float pos[3]; int8_t nb[3];
        formula(*palp, rec, ix[0], ix[1], ix[2], pos, nb);
        for (int c = 0; c < 3; ++c) {
            float got; std::memcpy(&got, crus + 48u * k + 4u * uint32_t(c), 4);
            uint32_t bg, br; std::memcpy(&bg, &got, 4); std::memcpy(&br, &pos[c], 4);
            
            const double rel = std::fabs(double(got) - double(pos[c])) / (std::fabs(double(got)) + 1e-3);
            if (rel > s.posMaxRel) {
                s.posMaxRel = rel;
                if (rel > 1e-3 && s.linhas < 12) { ++s.linhas;
                    }
            }
            if (ramAtr) {
                int32_t ga; std::memcpy(&ga, crus + 48u * k + 32u + 4u * uint32_t(c), 4);
                const uint32_t dn = uint32_t(std::abs(int(int8_t(ga)) - int(nb[c])));
                 if (dn > s.nrmMaxDif) s.nrmMaxDif = dn;
            }
        }
        ++s.vertices;
    }
    static uint64_t prox = 0;
    if (s.vertices >= prox) { prox = s.vertices + 2000000u;
        }
}

// PX21 V80sc (teste do usuario 05/12/2026: "sempre que o Ben se transforma, um pedaco do modelo fica momentaneamente puxado no meio
// do clarao"; fotos do F12: espinhos pretos/vermelhos no Ben e no Quatro Bracos no quadro da troca de modelo): no 1o quadro do
// modelo novo o jogo o desenha na pose fixa SEM passar pelo laco do skinning (com o skinning na CPU: pose em T limpa por 1 quadro, como
// o jogo faz). Mas o buffer dele cai em enderecos onde ainda havia pedacos registrados do modelo ANTERIOR, e a formula usava a pose
// fixa antiga (memoria ja reaproveitada pelo carregamento) -> vertices puxados. O pedaco so vale se a RAM ainda tem o que a copia
// dele gravou (1a e ultima posicao, iguais byte a byte); senao o desenho usa a RAM, como no caminho da CPU. PX21_SKIN_GPU_AMOSTRA=0 desliga.
// PX21 V80sd (rastro amarelo do Bala de Canhao na rampa sumiu desde o skinning na GPU, a 30 tambem): o rastro e um "Slash" do
// motor (script "Bolttrail": ass_NewSlash, ass_SetSlashBasePoint/TipPoint) e a sub_0018B030 monta a malha dele A CADA QUADRO com
// posicoes de 12 B (V3-32, ate 36 vertices) num buffer da RAM (Slash+0x1D0) - o mesmo formato da saida do skinning. Se esse buffer
// cai num endereco onde houve um pedaco de skinning registrado (memoria reaproveitada), a leitura das listas trocava as posicoes
// do rastro pela formula (pose de um modelo antigo) e o rastro sumia. Quem grava vertices na RAM por conta propria tira a faixa do
// mapa: liberarFaixa() apaga os pedacos que a tocam. Devolve quantos apagou.
inline uint32_t liberarFaixa(uint32_t ini, uint32_t bytes) {
    Estado &s = e(); ini &= 0x01FFFFFFu; const uint32_t fim = ini + bytes; uint32_t n = 0;
    auto it = s.porPos.lower_bound(ini);
    if (it != s.porPos.begin()) { auto pr = std::prev(it); if (pr->first + pr->second.n * 12u > ini) it = pr; }
    while (it != s.porPos.end() && it->first < fim) { it = s.porPos.erase(it); ++n; }
    return n;
}

// PX21 V80sd (diagnostico, PX21_DIAG_RASTRO=1, desligado): os buffers de posicoes que a sub_0018B030 monta (rastros "Slash") ficam
// num anel; o leitor dos modelos (lerCadeia) conta quantos sublotes leem desses buffers. Resumo a cada 120 montagens, sem limite.
namespace rastro {
struct Anel { std::atomic<uint32_t> buf[64]; std::atomic<uint32_t> prox{0}; std::atomic<uint64_t> montados{0}, lidos{0}, aceitos{0}, recusados{0}; // V80sd (3b): partes do rastro aceitas/recusadas pelo desenho direto
              Anel() { for (auto &b : buf) b.store(0, std::memory_order_relaxed); } };
inline Anel &anel() { static Anel a; return a; }
inline thread_local bool viu = false; // V80sd (3b): a parte que o desenho esta montando tem sublote do rastro
inline void registrar(uint32_t pos) {
    Anel &A = anel(); pos &= 0x01FFFFFFu;
    for (auto &b : A.buf) if (b.load(std::memory_order_relaxed) == pos) return;
    A.buf[A.prox.fetch_add(1, std::memory_order_relaxed) & 63u].store(pos, std::memory_order_relaxed);
}
} // namespace rastro

inline bool pecaAtual(const uint8_t *rdram, uint32_t ini, const Peca &pc) {
    return std::memcmp(rdram + (ini & 0x1FFFFFFu), pc.amostra, 12) == 0 &&
           std::memcmp(rdram + ((ini + (pc.n - 1u) * 12u) & 0x1FFFFFFu), pc.amostra + 12, 12) == 0;
}

// V80pl (passo 2): posicao/normal do sublote pela formula, vertice a vertice (busca por faixa). crus: posicao float em +0, atributo
// int32 em +32. Vertice sem pedaco fica como esta (veio de um pedaco que a CPU deformou inteiro). false = nenhum vertice ligado.
inline bool substituir(const uint8_t *rdram, uint32_t ramPos, uint32_t ramAtr, uint32_t n, uint8_t *crus) {
    Estado &s = e();
    uint32_t feitos = 0;
    // V80pm: UMA busca no mapa por sublote (antes: uma por vertice, ~3% da thread do jogo); depois os vertices do pedaco em sequencia
    // e, ao passar do fim, o pedaco seguinte se ele comecar exatamente ali (os pedacos de um buffer sao contiguos).
    const uint32_t a0 = ramPos & 0x01FFFFFFu;
    auto it = s.porPos.upper_bound(a0);
    if (it == s.porPos.begin()) {  return false; }
    --it;
    uint32_t k = 0; const char *motivo = "fim"; // V80sc (diagnostico)
    while (k < n && it != s.porPos.end()) {
        const uint32_t addr = a0 + 12u * k;
        const Peca &pc = it->second;
        if (addr < it->first) { motivo = "antes do pedaco"; break; }
        const uint32_t d = addr - it->first;
        if (d % 12u) { motivo = "desalinhado"; break; }
        uint32_t local = d / 12u;
        if (local >= pc.n) { ++it; if (it == s.porPos.end() || it->first != addr) { motivo = k ? "buraco entre pedacos" : "fora"; break; } continue; }
        if (!pc.pal) { motivo = "sem paleta"; break; }
        const Paleta &pal = *pc.pal; // V80sc: a paleta do proprio pedaco
        if (!pecaAtual(rdram, it->first, pc)) {  motivo = "amostra"; break; } // V80sc: pedaco de outro modelo/quadro: fica a RAM
        const uint8_t *rec = rdram + ((pc.restRam + 32u * local) & 0x1FFFFFFu);
        int32_t iM, iN1, iN2;
        if (local == 0) { iM = pc.vi[0]; iN1 = pc.vi[1]; iN2 = pc.vi[2]; }
        else { const uint8_t *ant = rec - 32; uint32_t pw; std::memcpy(&pw, ant + 12, 4); int16_t h[8]; std::memcpy(h, ant + 16, 16);
               iM = int32_t(int16_t(pw & 0xFFFFu)); iN1 = h[3]; iN2 = h[7]; }
        for (; local < pc.n && k < n; ++local, ++k, rec += 32) {
            float pos[3]; int8_t nb[3];
            formula(pal, rec, iM, iN1, iN2, pos, nb);
            std::memcpy(crus + 48u * k, pos, 12);
            if (ramAtr) for (int c = 0; c < 3; ++c) { const int32_t v = nb[c]; std::memcpy(crus + 48u * k + 32u + 4u * uint32_t(c), &v, 4); }
            ++feitos;
            uint32_t pw; std::memcpy(&pw, rec + 12, 4); int16_t h[8]; std::memcpy(h, rec + 16, 16);
            iM = int32_t(int16_t(pw & 0xFFFFu)); iN1 = h[3]; iN2 = h[7]; // ossos do proximo vertice
        }
    }
    if (!feitos) {  return false; }
    ++s.substituidos; 
    static uint64_t prox = 0;
    if (s.substituidos >= prox) { prox = s.substituidos + 200000u;
        }
    return true;
}

// =====================================================================================================================
// PX21 V80ti (etapa 10, parte 5): SKINNING NA PLACA (formato em px21_skin_placa.h). PX21_SKIN_PLACA=0 desliga (a formula volta
// para a CPU, V80pl). So vale com PX21_SKIN_GPU=1 (a CPU ja nao deforma os pedacos registrados) e com o backend aceitando.
inline bool placa() {
    return px21skinplaca::aceita().load(std::memory_order_relaxed);
}
struct ContasPlaca { std::atomic<uint64_t> vertices{0}, recusas{0}, seguros{0}, perto{0}, tentativas{0};
                     std::atomic<uint64_t> motivo[8] = {}; }; // V80ti: 0 sem normais 1 sem pedaco 2 buraco 3 paletas 4 peso/caixa 5 velho
inline ContasPlaca &contasPlaca() { static ContasPlaca c; return c; }

// mesma busca do substituir (V80pm), mas sem a formula: os vertices do sublote vao na POSE FIXA com os ossos, a normal e os
// pesos (px21_skin_placa.h). Recusa (false, crus intocados -> o chamador usa substituir) se: algum vertice sem pedaco, sem
// normais (ramAtr), mais de 6 paletas, peso negativo (a caixa abaixo supoe pesos >= 0) ou pedaco velho (amostra).
// PX21 V80zs (SO TESTE, PX21_CONTORNO_PERS ligado; PX21_CONTORNO_MEDIA=0 desliga): normal MEDIA de todos os vertices que ocupam a mesma
// posicao nas pecas do lote. Nas quinas duras cada face tem a sua normal e a casca do contorno se abria ali (as "lascas"). Vai em QW1.w,
// que o shader comum nao le: 10 bits por eixo + bit 30.
inline bool contornoMedia() { static const bool v = [] { const char *a = nullptr, *b = nullptr; return a && std::atof(a) > 0.0 && !(b && b[0] == '0'); }(); return v; }
struct PecaRest { uint32_t ram, n; };
struct Pos3 { uint32_t v[3]; bool operator==(const Pos3 &o) const { return v[0] == o.v[0] && v[1] == o.v[1] && v[2] == o.v[2]; } };
struct Pos3Hash { size_t operator()(const Pos3 &p) const { uint64_t h = p.v[0]; h = h * 0x9E3779B97F4A7C15ull ^ p.v[1]; h = h * 0x9E3779B97F4A7C15ull ^ p.v[2]; return size_t(h ^ (h >> 31)); } };
using MapaNormais = std::unordered_map<Pos3, uint32_t, Pos3Hash>;
inline Pos3 posDe(const uint8_t *rec) { float f[3]; std::memcpy(f, rec, 12); Pos3 p; for (int c = 0; c < 3; ++c) { f[c] += 0.0f; std::memcpy(&p.v[c], &f[c], 4); } return p; } // (-0 vira 0)
inline const MapaNormais &normaisMedias(const uint8_t *rdram, const std::vector<PecaRest> &pcs) {
    thread_local std::unordered_map<uint64_t, MapaNormais> guardados; uint64_t h = 0xcbf29ce484222325ull;
    for (const PecaRest &p : pcs) for (uint32_t k = 0; k < p.n; ++k) { uint64_t w[4]; std::memcpy(w, rdram + ((p.ram + 32u * k) & 0x1FFFFFFu), 32); for (uint64_t x : w) { h = (h ^ x) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; } }
    if (auto it = guardados.find(h); it != guardados.end()) return it->second;
    if (guardados.size() > 512u) guardados.clear();
    std::unordered_map<Pos3, std::vector<std::array<int16_t, 3>>, Pos3Hash> g;
    for (const PecaRest &p : pcs) for (uint32_t k = 0; k < p.n; ++k) { const uint8_t *r = rdram + ((p.ram + 32u * k) & 0x1FFFFFFu); std::array<int16_t, 3> nn; std::memcpy(nn.data(), r + 16, 6);
        auto &l = g[posDe(r)]; if (std::find(l.begin(), l.end(), nn) == l.end()) l.push_back(nn); } // normal repetida (tiras) conta uma vez
    MapaNormais &m = guardados[h];
    for (const auto &[pos, l] : g) { float s[3] = {}; for (const auto &nn : l) { const float t = std::sqrt(float(nn[0]) * nn[0] + float(nn[1]) * nn[1] + float(nn[2]) * nn[2]); if (t > 0.0f) for (int c = 0; c < 3; ++c) s[c] += nn[c] / t; }
        const float t = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]); if (t < 0.05f) continue; // faces opostas: fica a normal da face
        uint32_t v = 1u << 30; for (int c = 0; c < 3; ++c) v |= (uint32_t(int32_t(std::lround(s[c] / t * 511.0f))) & 1023u) << (10 * c); m[pos] = v; }
    return m;
}
inline bool prepararPlaca(const uint8_t *rdram, uint32_t ramPos, uint32_t ramAtr, uint32_t n, uint8_t *crus,
                          std::shared_ptr<const px21skinplaca::Info> &saida) {
    Estado &s = e();
    ContasPlaca &C0 = contasPlaca(); C0.tentativas.fetch_add(1, std::memory_order_relaxed);
    const auto nao = [&C0](int m) { C0.motivo[m].fetch_add(1, std::memory_order_relaxed); return false; };
    if (!ramAtr || !n) return nao(0);
    struct V { const uint8_t *rec; int32_t iM, iN1, iN2; uint32_t slot; };
    thread_local std::vector<V> vs; vs.clear(); vs.reserve(n);
    auto info = std::make_shared<px21skinplaca::Info>();
    const Paleta *pals[px21skinplaca::kPaletasLote] = {};
    const uint32_t a0 = ramPos & 0x01FFFFFFu;
    auto it = s.porPos.upper_bound(a0);
    if (it == s.porPos.begin()) return nao(1);
    --it;
    uint32_t k = 0;
    thread_local std::vector<PecaRest> pcs; pcs.clear(); // V80zs
    while (k < n && it != s.porPos.end()) { // 1a passada: so confere e junta (nada e gravado se recusar)
        const uint32_t addr = a0 + 12u * k;
        const Peca &pc = it->second;
        if (addr < it->first) return nao(2);
        const uint32_t d = addr - it->first;
        if (d % 12u) return nao(2);
        uint32_t local = d / 12u;
        if (local >= pc.n) { ++it; if (it == s.porPos.end() || it->first != addr) return nao(k ? 2 : 1); continue; }
        if (!pc.pal || !pecaAtual(rdram, it->first, pc)) return nao(5);
        if (contornoMedia()) pcs.push_back({pc.restRam, pc.n}); // V80zs
        uint32_t slot = 0;
        while (slot < info->nPaletas && pals[slot] != pc.pal.get()) ++slot;
        if (slot == info->nPaletas) {
            if (slot >= px21skinplaca::kPaletasLote) return nao(3);
            pals[slot] = pc.pal.get();
            info->paletas[slot] = std::shared_ptr<const std::vector<uint8_t>>(pc.pal, &pc.pal->linhas); // vive junto com a Paleta
            ++info->nPaletas;
        }
        const uint8_t *rec = rdram + ((pc.restRam + 32u * local) & 0x1FFFFFFu);
        int32_t iM, iN1, iN2;
        if (local == 0) { iM = pc.vi[0]; iN1 = pc.vi[1]; iN2 = pc.vi[2]; }
        else { const uint8_t *ant = rec - 32; uint32_t pw; std::memcpy(&pw, ant + 12, 4); int16_t h[8]; std::memcpy(h, ant + 16, 16);
               iM = int32_t(int16_t(pw & 0xFFFFu)); iN1 = h[3]; iN2 = h[7]; }
        for (; local < pc.n && k < n; ++local, ++k, rec += 32) {
            vs.push_back({rec, iM, iN1, iN2, slot});
            uint32_t pw; std::memcpy(&pw, rec + 12, 4); int16_t h[8]; std::memcpy(h, rec + 16, 16);
            iM = int32_t(int16_t(pw & 0xFFFFu)); iN1 = h[3]; iN2 = h[7];
        }
    }
    if (k < n) return nao(2);
    // caixa da pose fixa, soma dos pesos e ossos usados (por paleta)
    float plo[3] = {1e30f, 1e30f, 1e30f}, phi[3] = {-1e30f, -1e30f, -1e30f}, wmin = 1e30f, wmax = -1e30f;
    thread_local std::vector<uint8_t> usados; usados.assign(size_t(px21skinplaca::kPaletasLote) * 256u, 0u);
    for (const V &v : vs) {
        float pf[3]; std::memcpy(pf, v.rec, 12);
        int16_t h[8]; std::memcpy(h, v.rec + 16, 16);
        if (h[4] < 0 || h[5] < 0 || h[6] < 0) return nao(4);
        for (int c = 0; c < 3; ++c) { if (!(std::fabs(pf[c]) < 1e7f)) return nao(4); plo[c] = std::min(plo[c], pf[c]); phi[c] = std::max(phi[c], pf[c]); }
        const float ws = (float(h[4]) + float(h[5]) + float(h[6])) / 4096.0f;
        wmin = std::min(wmin, ws); wmax = std::max(wmax, ws);
        uint8_t *u = usados.data() + size_t(v.slot) * 256u;
        u[uint32_t(v.iM) & 255u] = u[uint32_t(v.iN1) & 255u] = u[uint32_t(v.iN2) & 255u] = 1u;
    }
    // cada osso leva a caixa da pose fixa a um intervalo por eixo (aritmetica de intervalos); a posicao deformada e
    // soma(peso_i x osso_i(p)) com pesos >= 0: fica entre min(S x lo) e max(S x hi), S = soma dos pesos (entre wmin e wmax)
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (uint32_t sl = 0; sl < info->nPaletas; ++sl)
        for (uint32_t b = 0; b < 256u; ++b) {
            if (!usados[size_t(sl) * 256u + b]) continue;
            float l[4][4]; for (uint32_t r = 0; r < 4u; ++r) linha(*pals[sl], int32_t(b), r, l[r]);
            for (int c = 0; c < 3; ++c) {
                float a = l[3][c], z = l[3][c];
                for (int q = 0; q < 3; ++q) { const float x0 = l[q][c] * plo[q], x1 = l[q][c] * phi[q]; a += std::min(x0, x1); z += std::max(x0, x1); }
                lo[c] = std::min(lo[c], a); hi[c] = std::max(hi[c], z);
            }
        }
    for (int c = 0; c < 3; ++c) {
        const float m = 1e-4f * (std::fabs(lo[c]) + std::fabs(hi[c])) + 1e-3f; // folga para a ordem das contas na placa
        info->lo[c] = std::min(wmin * lo[c], wmax * lo[c]) - m; info->hi[c] = std::max(wmin * hi[c], wmax * hi[c]) + m;
        if (!(info->lo[c] > -1e8f && info->hi[c] < 1e8f)) return nao(4);
    }
    // 2a passada: grava os vertices na pose fixa
    for (uint32_t j = 0; j < n; ++j) {
        const V &v = vs[j];
        uint8_t *q = crus + 48u * j;
        std::memcpy(q, v.rec, 12);
        const uint32_t ossos = (uint32_t(v.iM) & 255u) | ((uint32_t(v.iN1) & 255u) << 8) | ((uint32_t(v.iN2) & 255u) << 16) | (v.slot << 24);
        std::memcpy(q + 12, &ossos, 4);
        uint16_t h[8]; std::memcpy(h, v.rec + 16, 16);
        const uint32_t a[3] = {uint32_t(h[0]) | (uint32_t(h[1]) << 16), uint32_t(h[2]) | (uint32_t(h[4]) << 16), uint32_t(h[5]) | (uint32_t(h[6]) << 16)};
        std::memcpy(q + 32, a, 12);
    }
    if (contornoMedia()) { // V80zs
        const MapaNormais &m = normaisMedias(rdram, pcs);
        for (uint32_t j = 0; j < n; ++j) { const auto x = m.find(posDe(vs[j].rec)); const uint32_t v = x != m.end() ? x->second : 0u; std::memcpy(crus + 48u * j + 28u, &v, 4); }
    }
    saida = std::move(info);
    ContasPlaca &C = contasPlaca();  C.vertices.fetch_add(n, std::memory_order_relaxed);
    return true;
}

// a caixa do lote cabe com folga na faixa de guarda (w entre 0,2 e 2000; |X-2048| e |Y-2048| <= 990 px) com a transformacao
// do lote (m = uM, colunas): entao NENHUM vertice e "mau" (atras/fora do alcance) nem cruza a guarda e a CPU nao precisa das
// posicoes (familia5AptoSemVu1 / MarcarFora / recorte da guarda dariam "nada a fazer"). w e linear e X = clip.x / w e
// linear-fracionaria: com w > 0 na caixa inteira os extremos ficam nos 8 cantos.
template <typename T> inline bool caixaSeguraDe(const T *lo, const T *hi, const float *m) { // V81l: tambem para pecas sem ossos
    for (uint32_t c = 0; c < 8u; ++c) {
        const T p[3] = {(c & 1u) ? hi[0] : lo[0], (c & 2u) ? hi[1] : lo[1], (c & 4u) ? hi[2] : lo[2]};
        double cl[4];
        for (int k = 0; k < 4; ++k) cl[k] = double(m[k]) * p[0] + double(m[4 + k]) * p[1] + double(m[8 + k]) * p[2] + double(m[12 + k]);
        if (!(cl[3] >= 0.2 && cl[3] <= 2000.0)) return false;
        const double X = cl[0] / cl[3], Y = cl[1] / cl[3];
        if (!(std::fabs(X - 2048.0) <= 990.0 && std::fabs(Y - 2048.0) <= 990.0)) return false;
    }
    return true;
}

inline bool caixaSegura(const px21skinplaca::Info &in, const float *m) { return caixaSeguraDe(in.lo, in.hi, m); }

// volta os vertices da pose fixa para as posicoes deformadas na CPU (mesma formula do substituir, resultado igual): lote perto
// da camera/da borda (a CPU precisa das posicoes para o recorte) ou recusado pelo renderizador.
inline void desfazerPlaca(const px21skinplaca::Info &in, uint8_t *crus, uint32_t n) {
    Paleta pals[px21skinplaca::kPaletasLote];
    for (uint32_t sl = 0; sl < in.nPaletas; ++sl) if (in.paletas[sl]) pals[sl].linhas = *in.paletas[sl];
    for (uint32_t j = 0; j < n; ++j) {
        uint8_t *q = crus + 48u * j;
        uint32_t ossos; std::memcpy(&ossos, q + 12, 4);
        uint32_t a[3]; std::memcpy(a, q + 32, 12);
        uint8_t rec[32] = {};
        std::memcpy(rec, q, 12);
        const uint16_t h[8] = {uint16_t(a[0]), uint16_t(a[0] >> 16), uint16_t(a[1]), 0, uint16_t(a[1] >> 16), uint16_t(a[2]), uint16_t(a[2] >> 16), 0};
        std::memcpy(rec + 16, h, 16);
        const uint32_t sl = std::min<uint32_t>(ossos >> 24, px21skinplaca::kPaletasLote - 1u);
        float pos[3]; int8_t nb[3];
        formula(pals[sl], rec, int32_t(ossos & 255u), int32_t((ossos >> 8) & 255u), int32_t((ossos >> 16) & 255u), pos, nb);
        std::memcpy(q, pos, 12);
        const uint32_t zero = 0; if (contornoMedia()) std::memcpy(q + 28, &zero, 4); /* V80zs */ std::memcpy(q + 12, &zero, 4); // w da posicao: o leitor de V3-32 deixa 0 (o substituir nao mexe)
        for (int c = 0; c < 3; ++c) { const int32_t v = nb[c]; std::memcpy(q + 32u + 4u * uint32_t(c), &v, 4); }
    }
    
}
inline void resumoPlaca() {
    static std::atomic<uint64_t> prox{0};
    ContasPlaca &C = contasPlaca();
    const uint64_t n = C.seguros.load(std::memory_order_relaxed) + C.perto.load(std::memory_order_relaxed);
    if (n < prox.load(std::memory_order_relaxed)) return;
    prox.store(n + 20000u, std::memory_order_relaxed);
}

inline void resumoV80pk2() {
    
}

} // namespace px21skingpu
