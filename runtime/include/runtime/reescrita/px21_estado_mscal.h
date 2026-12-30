// PX21 V80lg (item 6, b1 dos modelos): ESTADO DO EE EM CADA CHAMADA DA VU1.
// O leitor das listas do EE (px21_pacotes_ee.h) passa por cada MSCAL/MSCALF/MSCNT na mesma ordem em que a VIF1 vai executa-los.
// Em cada um guarda numa fila o estado do GS que o EE conhece nesse ponto (o que a lista escreveu, ou a ultima escrita antes de
// esquecer). A VIF1, ao executar a chamada, tira o estado da fila (conferindo a entrada; fora de ordem = 'dessincronia'). O lote
// da familia 5 leva esse estado e o GS nativo compara com o estado dele (o que hoje e a ponte do item 6). So confere nesta versao.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib> // V80lm
#include <deque>
#include <mutex>
#include <unordered_map> // V80lh
#include <vector> // V81m

namespace px21estadomscal {

// 0 FRAME 1 TEST 2 ALPHA 3 CLAMP 4 ZBUF 5 TEX0 6 TEX1 7 SCISSOR 8 XYOFFSET; contexto 1 em [2k], contexto 2 em [2k+1]
constexpr int kN = 9;
inline bool modelosEe(); // V80lq
// PX21 V80lw (b2, TEXA): teste 014519: o leitor das listas do EE nunca viu o TEXA (0x3B) em 19 mi de lotes. Fontes do lado do EE,
// nesta ordem: (1) o que o leitor viu (fila/grupo); (2) o TEXA escrito pelos pacotes do caminho da VU1 (que o PC monta);
// (3) nenhum dos dois escreveu: o valor de inicio (0, igual ao GS ligado). O GS conta quem escreveu o TEXA (diagnostico).
// V80ly: teste 073950: o TEXA e escrito UMA vez, fora dos caminhos do GIF (caminho 0: pacote de inicio do jogo), valor
// 0x0000008000008000 (AEM 1, TA1 128); o 'valor de inicio' (0) errava em 14,8 mi de lotes. Agora vale a ultima escrita fora das
// listas que o leitor le (caminho 0 ou 1), na ordem do GS.
struct TexaV80lw { std::atomic<uint64_t> foraDasListas{0}; std::atomic<bool> foraDasListasOk{false}; std::atomic<uint64_t> caminho1{0}; std::atomic<bool> caminho1Ok{false}; std::atomic<uint64_t> escritas[4] = {}; std::atomic<int> linhas{0}; };
inline TexaV80lw &texaV80lw() { static TexaV80lw t; return t; }
inline const uint8_t *registros() { static const uint8_t r[2 * kN] = {0x4C, 0x4D, 0x47, 0x48, 0x42, 0x43, 0x08, 0x09, 0x4E, 0x4F,
                                                                     0x06, 0x07, 0x14, 0x15, 0x40, 0x41, 0x18, 0x19}; return r; }
inline const char *nome(int k) { static const char *n[kN] = {"FRAME", "TEST", "ALPHA", "CLAMP", "ZBUF", "TEX0", "TEX1", "SCISSOR", "XYOFFSET"}; return n[k]; }

struct Estado { uint32_t entrada = 0; uint64_t v[2 * kN] = {}; uint32_t mask = 0; uint32_t fresco = 0; uint64_t texa = 0; bool texaOk = false; }; // V80lv: + TEXA // V80ls: fresco = escrito pelo EE desde a chamada anterior
constexpr uint32_t kMscnt = 0xFFFFFFFFu;

struct Fila { std::mutex mx; std::deque<Estado> q; };
inline Fila &fila() { static Fila f; return f; }

struct Estatisticas {
    std::atomic<uint64_t> empurrados{0}, tirados{0}, dessinc{0}, filaVazia{0}, descartados{0};
    std::atomic<uint64_t> igual[kN] = {}, dif[kN] = {}, sem[kN] = {}, lotesSemEstado{0};
    std::atomic<int> linhasDif{0};
};
inline Estatisticas &stats() { static Estatisticas s; return s; }


// estado da chamada da VU1 em execucao (thread da VIF1)
inline Estado &atual() { thread_local Estado e; return e; }
inline bool &atualValido() { thread_local bool v = false; return v; }
// PX21 V80ls (brilho/particulas): registros escritos pelos pacotes do caminho da VU1 (a saida de cada trabalho: o pacote que o PC
// calcula no lugar da VU1, ou o da VU1 imitada). Teste 225547: ~14% dos lotes de particulas/brilho tinham no GS o valor escrito
// por esses pacotes (ex.: TEX0 T4 da cascata do brilho), que o leitor das listas nao ve. Vale ate o EE reescrever o registro
// (bits 'fresco' da chamada seguinte).
struct Sobre { uint64_t v[2 * kN] = {}; uint32_t mask = 0; };
inline Sobre &sobre() { thread_local Sobre s; return s; }
// V80lr (diagnostico): o estado da PROXIMA chamada (o que o EE escreveu depois desta MSCAL, antes da seguinte)
inline Estado &proximo() { thread_local Estado e; return e; }
inline bool &proximoValido() { thread_local bool v = false; return v; }


// PX21 V80lh: modelos montados no EE (5f: a funcao do EE troca o trecho por uma MARCA de comando). O leitor das listas passa
// pela marca na ordem do quadro: guarda o estado conhecido nesse ponto pelo id do comando; o executor do comando (px21quadro::
// executar) deixa o id atual para o GS nativo comparar no lote.
struct PorId { std::mutex mx; std::unordered_map<uint32_t, Estado> m; };
// V80lp: registro k (0 FRAME 1 TEST 2 ALPHA 3 CLAMP 4 ZBUF 5 TEX0 6 TEX1 7 SCISSOR 8 XYOFFSET) do contexto c na chamada atual.
// Confere com o valor do GS (mascara dos bits que contam) e conta; devolve true se o EE tem o valor (em 'v').
struct StatsLotes { std::atomic<uint64_t> igual[kN] = {}, dif[kN] = {}, sem[kN] = {}, batePr[kN] = {}, doCaminho1[kN] = {}; std::atomic<int> linhas{0}; }; // V80lr: batePr; V80ls
inline int &quemLotes() { thread_local int q = 0; return q; } // V80lr: 0 particulas, 1 brilho (contadores separados)
inline StatsLotes &statsLotes(int q) { static StatsLotes s[2]; return s[q & 1]; }
inline StatsLotes &statsLotes() { return statsLotes(quemLotes()); }
inline bool doEe(uint32_t c, int k, uint64_t gs, uint64_t mascara, uint64_t &v) {
    StatsLotes &S = statsLotes();
    const int i = 2 * k + int(c & 1u);
    if (!atualValido() || !((atual().mask >> i) & 1u)) { S.sem[k].fetch_add(1, std::memory_order_relaxed); return false; }
    v = atual().v[i];
    if (((sobre().mask >> i) & 1u)) { v = sobre().v[i]; S.doCaminho1[k].fetch_add(1, std::memory_order_relaxed); } // V80ls
    if ((v ^ gs) & mascara) {
        S.dif[k].fetch_add(1, std::memory_order_relaxed);
        if (proximoValido() && ((proximo().mask >> i) & 1u) && !((proximo().v[i] ^ gs) & mascara)) S.batePr[k].fetch_add(1, std::memory_order_relaxed); // V80lr
    } else S.igual[k].fetch_add(1, std::memory_order_relaxed);
    return true;
}
inline void relatorioLotes() { // chamado pelo relatorio das particulas (10 s)
}
// PX21 V80lq: a V80lh comparava os grupos de modelos montados no EE pelo id do ULTIMO comando nativo executado (px21quadro),
// mas esses grupos chegam ao GS por um MARCADOR DE GRUPO proprio (px21render::ehMarcadorGrupo), nao por comando: o id era
// de outro comando (ex.: um 2D em alvo fbp 361) -> 'diferente' em tudo. Agora o leitor guarda o estado no marcador de grupo
// (pelo numero do grupo) e o GS (frontend) deixa o numero do grupo atual para o lote.
inline bool modelosEe() { return true; } // V80uw: sempre (valor do jogo)
struct PorGrupo { struct Vaga { uint32_t num = 0; Estado e; }; std::mutex mx; std::vector<Vaga> m = std::vector<Vaga>(8192u); Vaga &de(uint32_t n) { return m[n & 8191u]; } }; // PX21 V81m: anel (era mapa: um pedido de memoria por peca)
inline PorGrupo &porGrupo() { static PorGrupo p; return p; }
inline void guardarPorGrupo(uint32_t num, const Estado &e) {
    PorGrupo &p = porGrupo();
    std::lock_guard<std::mutex> lk(p.mx);
    PorGrupo::Vaga &v = p.de(num); v.num = num; v.e = e;
}
inline bool pegarPorGrupo(uint32_t num, Estado &out) { // apaga (cada grupo e retirado uma vez pelo GS)
    PorGrupo &p = porGrupo();
    std::lock_guard<std::mutex> lk(p.mx);
    const PorGrupo::Vaga &v = p.de(num); if (!num || v.num != num) return false;
    out = v.e;
    return true;
}
inline void soltarGrupo(uint32_t num) { PorGrupo &p = porGrupo(); std::lock_guard<std::mutex> lk(p.mx); PorGrupo::Vaga &v = p.de(num); if (v.num == num) v.num = 0; }
inline uint32_t &grupoAtual() { thread_local uint32_t g = 0; return g; } // thread da VIF1 (frontend do GS)

} // namespace px21estadomscal
