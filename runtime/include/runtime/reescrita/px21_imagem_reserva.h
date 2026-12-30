// PX21 V81h (usuario 27/12/2026: "ainda esta ocorrendo a perca de frame", quatro mumias da 33_03; ~185 imagens repetidas em 4.800). Medido no registro dele: o
// jogo nao perde batida; o que varia e o tempo de MONTAR a imagem depois da troca (ora ~5, ora mais de 10 ms), e somado aos 10-11 ms da placa o quadro
// pesado passa do periodo da tela. A fila so aceitava UMA imagem esperando (V80yl, para o controle responder mais rapido): sem sobra, cada variacao
// repetia uma imagem. Agora, quando a tela repete 3 em 3 s, a fila guarda UMA imagem de reserva e a variacao some nela; passados 5 s sem ninguem
// precisar da reserva, ela sai e o atraso do controle volta ao minimo. PX21_RESERVA=0 desliga. So a decisao mora aqui; quem usa e o backend da API.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "runtime/reescrita/px21_ritmo_quadros.h"
namespace px21reserva {
inline std::atomic<bool> &ativa() { static std::atomic<bool> a{false}; return a; }
inline uint64_t aMais() { return ativa().load(std::memory_order_relaxed) ? 1u : 0u; } // imagens a mais que podem esperar a tela
// uma imagem apareceu (so a thread que olha a tela chama). Devolve a espera que o relogio da tela deve ver: a reserva nao conta como atraso a corrigir
inline double apareceu(double esperaMs, double periodoMs, bool repetida) {
    static uint64_t n = 0, rep[3] = {0, 0, 0}, usada = 0, saiu = 0, prazo = 300; static int avisos = 0; ++n;
    if (!aMais()) {
        if (repetida) { rep[0] = rep[1]; rep[1] = rep[2]; rep[2] = n;
            if (rep[0] && n - rep[0] < 180u) { ativa().store(true, std::memory_order_relaxed); usada = n; rep[0] = rep[1] = rep[2] = 0;
                prazo = saiu && n - saiu < 1200u ? (prazo < 2400u ? prazo * 2u : 2400u) : 300u; // V81i: saiu cedo demais? fica o dobro (nao entra e sai na mesma luta)
                avisos++; } }
        return esperaMs;
    }
    const double placa = double(px21ritmo::placaUs().load(std::memory_order_relaxed)) * 0.001;
    if (repetida || esperaMs - periodoMs < placa * 0.35) usada = n; // V81i: medido, sem reserva a tela nao repete com folga de ~45% do tempo da placa (antes placa + 1 ms: nunca saia)
    if (n - usada > prazo) { saiu = n; ativa().store(false, std::memory_order_relaxed); avisos++; return esperaMs; }
    return esperaMs > periodoMs ? esperaMs - periodoMs : esperaMs;
}
// PX21 V81j: chamada logo depois de px21ritmo::telaMostrou, refina a correcao do relogio da tela (mesmo limite de 0,1 ms por quadro).
// 1) Com a reserva: o relogio antigo so conhece a fase (resto do periodo) e puxava a reserva para fora da fila (medido: 115 -> 178 repetidas). Aqui o
//    alvo e a espera INTEIRA: um periodo (a reserva) mais a mira.
// 2) Sem a reserva: ele mira a MEDIA; com quadros leves e pesados alternados os pesados perdiam a troca (partida do usuario: entregas 8,7 ms antes, placa
//    de 10,4 ms). Agora o nivel dos ~10% com menos folga tem de caber o tempo da placa + 2 ms. So adianta a entrega, nunca atrasa. PX21_RELOGIO_PESADO=0 desliga.
inline void refinar(double esperaMs, double periodoMs, bool repetida) {
    static double baixo = 8.0;
    if (periodoMs < 16.4 || periodoMs > 16.95) return;
    const auto limitar = [](double ms) { return int(std::min(0.1, std::max(-0.1, ms * 0.02)) * 1e6); };
    if (aMais()) { baixo = 8.0; px21ritmo::ajusteTelaNs().store(limitar(esperaMs - periodoMs * (1.0 + px21ritmo::miraDaTela(0.5, periodoMs))), std::memory_order_relaxed); return; }
    const double placa = double(px21ritmo::placaUs().load(std::memory_order_relaxed)) * 0.001; if (!(placa > 0.0)) return;
    const double folga = repetida ? esperaMs - periodoMs : esperaMs; baixo = std::max(-periodoMs, baixo + (folga < baixo ? -0.45 : 0.05));
    const int adianta = limitar(baixo - std::min(0.95 * periodoMs, placa + 2.0)), atual = px21ritmo::ajusteTelaNs().load(std::memory_order_relaxed);
    if (adianta < atual) px21ritmo::ajusteTelaNs().store(adianta, std::memory_order_relaxed);
}
} // namespace px21reserva
