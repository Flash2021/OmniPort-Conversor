// PX21 V80nj (item 8, parte 6: GS fora de verdade): MARCAS DOS MODELOS E DAS PARTICULAS SEM O FRONTEND DO GS.
// As marcas (lote/grupo de lotes da familia 5 montado pelo EE, lote de particulas da familia 7 calculado pelo leitor) eram tratadas
// dentro do GS::processGIFPacket: o GS escrevia o PRIM, montava o estado dele (buildDrawBatch) e chamava o renderizador
// (SubmitFamilia5 / desenho das particulas). Agora o leitor da lista as trata direto: o PRIM vai so para o estado do PC
// (px21estadoquadro), o estado do desenho sai do estado do PC (os mesmos campos do buildDrawBatch) e o renderizador e chamado sem
// passar pelo GS. So o que o renderizador recusar volta como pacote ao GS (reserva, contada), como antes.
// A marca do brilho (0x0370, rara) continua pelo GS nesta parte.
// PX21_MARCAS_PC=1 liga (padrao desligado; precisa de PX21_ESTADO_QUADRO=2). Portavel: so C++17.
#pragma once
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_chaves.h"
#include <algorithm>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <atomic>
#include <chrono>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
#include "runtime/gs/gs_backend.h"
#include "runtime/reescrita/px21_estado_quadro.h"
#include "runtime/reescrita/px21_familia5.h"
#include "runtime/reescrita/px21_skin_gpu.h" // V80ti: desfazerPlaca
#include "runtime/reescrita/px21_particulas_f7.h"
#include "runtime/reescrita/px21_estado_mscal.h"
#include "runtime/reescrita/px21_quadro_nativo.h"
#include "runtime/reescrita/px21_brilho_f4.h" // V80nl

namespace px21marcaspc {

// o renderizador (o GS nativo o guarda; o frontend so o anota aqui)
inline std::atomic<GSRasterBackend *> &backend() { static std::atomic<GSRasterBackend *> b{nullptr}; return b; }
// V80nk (correcao do teste 200300: falha ao fechar o jogo): a thread da lista desenhava particulas enquanto a janela destruia o
// renderizador. Quem usa o renderizador fica contado (Uso); ao destruir, o renderizador apaga o ponteiro, marca o encerramento e
// espera o uso em andamento terminar. Depois disso tudo o que chegar e descartado (o jogo esta fechando).
inline std::atomic<int> &emUso() { static std::atomic<int> n{0}; return n; }
inline std::atomic<bool> &encerrando() { static std::atomic<bool> e{false}; return e; }
struct Uso { Uso() { emUso().fetch_add(1, std::memory_order_acq_rel); } ~Uso() { emUso().fetch_sub(1, std::memory_order_acq_rel); } };
inline void encerrar(GSRasterBackend *be) {
    GSRasterBackend *esperado = be;
    encerrando().store(true, std::memory_order_release);
    backend().compare_exchange_strong(esperado, nullptr);
    for (int i = 0; i < 2000 && emUso().load(std::memory_order_acquire) > 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

struct Contas { std::atomic<uint64_t> lotes{0}, grupos{0}, desenhados{0}, recusados{0}, particulas{0}, particulasReserva{0}; };
inline Contas &contas() { static Contas c; return c; }

// estado do desenho a partir do estado do PC (os mesmos campos do GS::buildDrawBatch)
inline GSDrawState estado() {
    px21estadoquadro::Tabela &T = px21estadoquadro::t();
    std::lock_guard<std::recursive_mutex> lk(T.mx);
    const GSDebugSnapshot &s = T.s;
    GSDrawState st{};
    st.context = s.ctx[s.prim.ctxt ? 1 : 0];
    st.prim = s.prim; st.texa = s.texa; st.texclut = s.texclut; st.pabe = T.pabe;
    st.scanmsk = s.scanmsk; st.dimx = s.dimx; st.dthe = s.dthe; st.colclamp = s.colclamp;
    st.fogR = T.fogR; st.fogG = T.fogG; st.fogB = T.fogB;
    st.textureWidth = uint16_t(1u << std::min<uint32_t>(st.context.tex0.tw, 10u));
    st.textureHeight = uint16_t(1u << std::min<uint32_t>(st.context.tex0.th, 10u));
    const uint64_t tex1 = st.context.tex1;
    const uint8_t mmag = uint8_t((tex1 >> 5u) & 1u), mmin = uint8_t((tex1 >> 6u) & 7u);
    st.linearFilter = mmag != 0u || mmin == 1u || (mmin & 4u) != 0u;
    st.stateSerial = T.serial | (1ull << 63); // espaco proprio (nunca igual a um serial do GS)
    return st;
}

// O renderizador recusou: nao ha outro caminho de desenho. Conta e avisa (V80uo: antes o lote virava um pacote do GS, que ninguem lia).
inline void recusado(const char *o, uint32_t n) {
    
}
inline void lote(GSRasterBackend *be, px21render::Familia5Lote &l, uint32_t grupo) {
    // V80eg: os triangulos que cruzam a guarda sao escolhidos aqui e a placa recorta. V80ti: lote na pose fixa ja tem a caixa dentro da guarda
    if (l.guarda && px21render::familia5RecorteCpu() && !l.skin) px21render::familia5RecorteAceitos(l);
    px21estadoquadro::registro(0x00u, (l.tagLo >> 47) & 0x7FFu); // tipo de desenho do lote
    const GSDrawState st = estado();
    const bool ok = be->SubmitFamilia5(st, l);
    contas().lotes.fetch_add(1, std::memory_order_relaxed);
    if (ok) { ++px21render::familia5Stats().desenhados; contas().desenhados.fetch_add(1, std::memory_order_relaxed); }
    else { ++px21render::familia5Stats().recusados; contas().recusados.fetch_add(1, std::memory_order_relaxed); recusado("lote de modelo", grupo); }
}
// um lote de particulas pedido pelo jogo
inline void particulas(uint32_t num) {
    Uso uso; // V80nk
    if (encerrando().load(std::memory_order_acquire)) return; // fechando: descarta
    if (!backend().load(std::memory_order_acquire)) {  return; }
    px21particulas::Lote l;
    if (!px21particulas::retirar(num, l)) return;
    contas().particulas.fetch_add(1, std::memory_order_relaxed);
    px21estadoquadro::registro(0x00u, (l.tagLo >> 47) & 0x7FFu);
    if (px21particulas::desenharNaPlaca(l)) { px21particulas::stats().naPlaca.fetch_add(1, std::memory_order_relaxed);  return; }
    px21particulas::stats().pacote.fetch_add(1, std::memory_order_relaxed); 
    recusado("lote de particulas", num);
}
// um grupo de lotes de modelo/cenario montado pelas funcoes do jogo
inline void modelos(uint32_t num) {
    Uso uso;
    if (encerrando().load(std::memory_order_acquire)) return;
    GSRasterBackend *be = backend().load(std::memory_order_acquire);
    if (!be) {  return; }
    std::vector<px21render::Familia5Lote> grupo;
    if (!px21render::familia5RetirarGrupo(num, grupo)) return;
    contas().grupos.fetch_add(1, std::memory_order_relaxed);
    struct GrupoAtual { uint32_t g; explicit GrupoAtual(uint32_t x) : g(x) { px21estadomscal::grupoAtual() = x; }
        ~GrupoAtual() { px21estadomscal::grupoAtual() = 0; px21estadomscal::soltarGrupo(g); } } ga(num); // V80lq
    for (auto &l : grupo) lote(be, l, num);
}

inline void relatorio() {
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
    
}

} // namespace px21marcaspc
