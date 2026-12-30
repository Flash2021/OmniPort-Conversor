// PX21 V80rx (etapa 10f/10g, logica pelo tempo acima de 60): RITMO DE QUADROS DO PC (120 / 144 / sem limite).
// Como o jogo segura o quadro (achado com o diagnostico das esperas V80rw, 03/12/2026):
//  - o laco do jogo, depois de montar o quadro, espera na sub_0012E580 a flag 0x10 de 0x268548 cair (o DMA da tela terminou);
//  - quem manda a tela e a rotina do VBlank sub_0012E5F8: a cada VBlank soma 1 em 0x26854C e, se ha quadro pronto
//    ((0x268548 & 6) == 6) e ja passaram +0x1C batidas desde a ultima troca (+0x10), chama a troca func_14EB10 (registradores da
//    tela + DMA do quadro, limpa o bit 2);
//  - a apresentacao no PC acontecia uma vez por batida do VBlank (ps2_runtime.cpp, rt_px21LatchV80ps).
// O VBlank tem que continuar a 60: a musica e os contadores do jogo andam nele (V57: VBlank acelerado = musica acelerada).
// Regra V80rx: com a logica acima de 30 ("60 FPS Logic"), na luta (o jogo pede 2 batidas) e com o limite de quadros > 60 ou sem
// limite, um relogio do PC chama a MESMA troca do jogo (func_14EB10) quando ha quadro pronto e ja passou 1/limite s desde a ultima
// troca; a apresentacao passa a ser uma por troca. Menus, carregamento e CG continuam no VBlank (60), como hoje.
// PX21_RITMO_PC=0 desliga (comparacao).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include "runtime/reescrita/px21_menu.h"
#include "runtime/reescrita/px21_passo_jogo.h"

namespace px21ritmo {


// trocas de tela feitas (pelo VBlank ou pelo relogio do PC): a apresentacao segue este numero quando o ritmo do PC esta ativo
inline std::atomic<uint64_t> &trocas() { static std::atomic<uint64_t> t{0}; return t; }

// limite escolhido: 0 = sem limite
// V80ry (teste do usuario 03/12/2026: "ainda treme no ilimitado"): Sem limite + VSync num monitor de 59,8 Hz = o jogo calculava
// 120-180 quadros/s e a tela mostrava 60 (16206 imagens descartadas na sessao): cada imagem mostrada andava 2 ou 3 quadros do jogo
// = movimento irregular. Com o VSync ligado, "Sem limite" ou um limite acima do monitor valem a frequencia do monitor.
inline int limite() {
    int l = px21menu::limiteQuadros();
    const int hz = px21menu::hzMonitor();
    if (px21menu::vsync() && hz > 0 && (l == 0 || l > hz)) l = hz;
    if (px21menu::vsync() && hz >= 100 && px21menu::geracaoAtiva()) l = std::min(l, (hz + px21menu::geracaoMultiplo() - 1) / px21menu::geracaoMultiplo()); // V80zl: a outra metade da tela e dos quadros gerados
    return l;
}

// o relogio do PC manda a troca agora? (luta, logica acima de 30, limite > 60 ou sem limite)
inline bool ativo() {
    if (!px21menu::logica60()) return false;
    if (px21passo::batidasPedidas().load(std::memory_order_relaxed) < 2) return false;
    const int l = limite();
    return l == 0 || l > 60;
}

inline bool compassoFixoAqui() { return limite() > 0; }
inline int hzLogica() {
    int h = limite();
    // V80sy2 (usuario 08/12: "o que adianta se o relogio limitar a fluidez?"): sem limite = a FREQUENCIA DO MONITOR (o maximo que a
    // tela mostra), arredondada para baixo a multiplo de 30 (144 Hz -> 120, 240 -> 240; monitor de 60 -> 60). Antes: sempre 60.
    if (h <= 0) h = px21menu::hzMonitor() > 0 ? px21menu::hzMonitor() + 1 : 60; // (+1: monitor de 59,8/119,9 Hz conta como 60/120)
    h = (h / 30) * 30;
    return std::min(240, std::max(60, h));
}
// o compasso fixo esta valendo agora? (luta com a logica acima de 30)
inline bool compassoAtivo();
// intervalo minimo entre trocas (sem limite: 1 ms, o piso do dt da etapa 10g); V80sy: com o relogio, 1/hzLogica exato
inline double periodo() { if (compassoFixoAqui()) return 1.0 / double(hzLogica()); const int l = limite(); return l > 0 ? 1.0 / double(l) : 0.001; }

struct Estado { std::chrono::steady_clock::time_point ultimaTroca{}; bool tem = false; uint64_t feitas = 0; uint64_t trocasDoPc = 0; };
inline Estado &estado() { static Estado e; return e; }

// chamado pelo agendador (relogio de 0,5 ms): true = ja pode trocar (passou o periodo desde a ultima troca)
inline bool prazoVencido(std::chrono::steady_clock::time_point agora) {
    const Estado &e = estado();
    if (!e.tem) return true;
    return std::chrono::duration<double>(agora - e.ultimaTroca).count() >= periodo() - 0.0002;
}
inline void marcarTroca(std::chrono::steady_clock::time_point agora) { Estado &e = estado();
    // V80sy: horario absoluto (proxima = anterior + periodo); atrasado mais de 1 periodo (quadro lento) -> recomeca do agora
    const auto per = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(periodo()));
    if (compassoFixoAqui() && e.tem && agora - e.ultimaTroca < per * 2) e.ultimaTroca += per; else e.ultimaTroca = agora; e.tem = true; ++e.feitas; e.trocasDoPc = trocas().load() + 1u; } // (trocas depois da nossa: a do VBlank e outra)

// PX21 V80xi (usuario 19/12: "mesmo alcancando FPS alto sinto leves engasgos com o personagem se movimentando, principalmente no pulo
// do XLR8"): na luta com limite de ate 60 a troca e feita pelo VBlank (ativo() = false) e o compasso fixo nao valia: o tempo do quadro
// vinha do relogio do PC entre duas leituras e tremia, enquanto a tela mostra em passos iguais. Aqui cada quadro dura um numero INTEIRO
// de VBlanks, contado de verdade (nao arredondado: sem sobra nem deriva). PX21_PASSO_EXATO=0 volta ao antigo. Portavel.
inline std::atomic<uint64_t> &vblanks() { static std::atomic<uint64_t> t{0}; return t; } // somado no EeScheduler
inline std::atomic<int> &ajusteTelaNs() { static std::atomic<int> a{0}; return a; }
inline std::atomic<uint64_t> &ajusteTelaEm() { static std::atomic<uint64_t> a{0}; return a; } // VBlank da ultima medida
// PX21 V81b (usuario 27/12/2026: quedas na luta com quatro mumias da 33_03). A entrega mirava SEMPRE meio periodo antes da troca da tela (8,3 ms, mais ~1
// do sistema). Registro da partida: repetidas quando a placa passa de ~8,5 ms por quadro (9 a 10 ms na arena) e nenhuma abaixo de 7,5, com a placa e o
// processador longe dos 16,7: a imagem perdia a troca por pouco. Agora a mira acompanha o tempo de verdade da placa (nivel que 95% dos quadros
// cumprem, medido por duas marcas de tempo por quadro) mais uma folga; cena leve fica no meio periodo = mesmo atraso de antes. Teto de 0,92 do
// periodo (acima disso a imagem encostaria na anterior). PX21_FASE_PLACA=0 volta a mira fixa. Quem nao mede a placa (outras APIs) fica igual. Portavel.
inline std::atomic<int> &placaUs() { static std::atomic<int> a{0}; return a; } // 0 = nao medida
inline void placaTerminou(double ms) { // tempo do quadro na placa (so a thread que grava chama)
    static double q = 0.0; if (!(ms > 0.0) || ms > 100.0) return;
    q += ms > q ? 0.095 : -0.005; q = std::max(0.0, q); placaUs().store(int(q * 1000.0), std::memory_order_relaxed);
}
inline double miraDaTela(double base, double periodoMs) {
    const int us = placaUs().load(std::memory_order_relaxed) ; if (us <= 0) return base;
    return std::max(base, std::min(0.92, (double(us) * 0.001 + 2.0) / periodoMs));
}
inline void telaMostrou(double esperaMs, double periodoMs) { // entrega -> apareceu; periodo medido da tela (so uma thread chama)
    if (periodoMs < 16.4 || periodoMs > 16.95) { ajusteTelaNs().store(0, std::memory_order_relaxed); return; }
    static const double base = 0.5;
    const double alvo = miraDaTela(base, periodoMs); // V81b
    static double c = 0.0, s = 0.0; const double a = 6.283185307179586 * (esperaMs / periodoMs - alvo);
    c = c * 0.95 + std::cos(a) * 0.05; s = s * 0.95 + std::sin(a) * 0.05;
    const double erro = std::atan2(s, c) / 6.283185307179586 * periodoMs; // ms: positivo = entregando cedo demais
    // PX21 V80xj (registro do usuario 19/12/2026): depois de um atraso da placa a fila da tela ficava com 1 imagem a mais PARA SEMPRE
    // (26 -> 43 ms ate o fim da fase: controle pesado). 1 s seguido acima de 1,9 periodo: alonga o VBlank 0,2 ms por quadro (1,2%, ~1,4 s)
    // ate a imagem a mais sair da fila; nenhuma imagem e pulada nem repetida.
    static double menor = 1e9; static int n = 0, espera = 0; static bool esvaziando = false;
    menor = std::min(menor, esperaMs); if (espera) --espera;
    if (esvaziando) { if (esperaMs < periodoMs * (alvo + 0.5) || ++n > 180) /* V80yk: antes 1,6 periodo */ { esvaziando = false; n = 0; menor = 1e9; espera = 300; c = s = 0.0; } }
    else if (++n >= 60) { if (menor > periodoMs * (alvo + 0.8) && !espera) /* V80yk: antes 1,9 (26 ms = 1,56 periodo ficava para sempre) */ { esvaziando = true; } n = 0; menor = 1e9; }
    ajusteTelaNs().store(esvaziando ? 200000 : int(std::min(0.1, std::max(-0.1, erro * 0.02)) * 1e6), std::memory_order_relaxed);
    ajusteTelaEm().store(vblanks().load(std::memory_order_relaxed), std::memory_order_relaxed);
}
inline std::chrono::nanoseconds ajusteVBlank() {
    if (vblanks().load(std::memory_order_relaxed) - ajusteTelaEm().load(std::memory_order_relaxed) > 30u) return std::chrono::nanoseconds(0);
    return std::chrono::nanoseconds(ajusteTelaNs().load(std::memory_order_relaxed));
}
inline bool passoExato() { return !ativo() && px21menu::logica60()
    && px21passo::batidasUsadas().load(std::memory_order_relaxed) < px21passo::batidasPedidas().load(std::memory_order_relaxed); }
// segundos desde a chamada anterior com o mesmo marcador (um marcador por lugar que mede); 0 = nao sabe (primeira vez ou pausa longa)
inline float segundosPorVBlank(uint64_t &marca) {
    const uint64_t v = vblanks().load(std::memory_order_relaxed), n = marca ? v - marca : 0u; marca = v;
    return n > 15u ? 0.0f : float(n ? n : 1u) / 60.0f;
}
inline bool compassoAtivo() { return compassoFixoAqui() && ativo(); } // V80sy; V80ta: sem limite = tempo variavel

} // namespace px21ritmo
