// PX21 V81y: a troca de imagem na tela: registradores da tela, uma cena por imagem e a troca atrasada.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <cstring>
#include "ps2_runtime.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_ritmo_quadros.h"
#include "runtime/reescrita/px21_imagem_reserva.h"

// PX21 V80vc (etapa 14): os registradores da tela (PMODE, SMODE2, DISPFB1/2, DISPLAY1/2) gravados direto pelo tratador de tela do
// jogo (sub_0014EB10, todo quadro) na estrutura que a apresentacao le (GS::buildPresentationRequestUnlocked). Antes: Store64 ->
// write64 -> registrador privilegiado do GS. A espera da thread de desenho continua: a apresentacao precisa da ordem.
namespace px21tela {
inline void gravar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt, uint32_t endereco, uint64_t valor) {
    GSRegisters &g = rt->memory().gs();
    uint64_t *r = nullptr;
    switch (endereco & 0x1FFFFFFFu) {
        case 0x12000000u: r = &g.pmode; break;
        case 0x12000020u: r = &g.smode2; break;
        case 0x12000070u: r = &g.dispfb1; break;
        case 0x12000080u: r = &g.display1; break;
        case 0x12000090u: r = &g.dispfb2; break;
        case 0x120000A0u: r = &g.display2; break;
        default: rt->Store64(rdram, ctx, endereco, valor); return; // outro endereco: caminho de antes
    }
    rt->memory().px21DrainV52(Px21Vif1AsyncV52::ReasonGsPrivileged);
    *r = valor;
}
} // namespace px21tela

// PX21 V80zzf (usuario 25/12/2026: quedas na arena da 33_04 e com 4 mumias): UMA CENA POR IMAGEM. Quando a janela se atrasava um instante (placa
// ainda em marcha lenta, sistema ocupado), o jogo entregava a cena seguinte antes de a anterior ser mostrada: as duas iam para a placa no mesmo
// quadro (~700 marcas em vez de ~360; 10 ms viravam 21 ms) e so uma aparecia; o estouro atrasava a proxima, e assim por diante. Agora, na luta,
// depois da troca o jogo espera a janela pegar a imagem (normalmente a espera do VBlank dele ja cobre isso). O passo da logica conta os VBlanks:
// a velocidade do jogo nao muda. PX21_UMA_CENA=0 volta ao antigo. Portavel (C++17).
namespace px21umacena {
inline std::atomic<uint64_t> &mostrada() { static std::atomic<uint64_t> v{0}; return v; }   // ultima troca que a janela pegou
inline std::atomic<bool> &vale() { static std::atomic<bool> v{false}; return v; }           // a janela esta mostrando por troca (luta)
inline void esperar(uint64_t troca) { // thread do jogo, logo depois de contar a troca
    if (!vale().load(std::memory_order_acquire)) return;
    const auto ini = std::chrono::steady_clock::now(), fim = ini + std::chrono::milliseconds(40); bool chegou;
    while (!(chegou = mostrada().load(std::memory_order_acquire) >= troca) && std::chrono::steady_clock::now() < fim) std::this_thread::sleep_for(std::chrono::microseconds(100));
    static uint64_t n = 0; static double soma = 0.0;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ini).count(); soma += ms;  
    if (!chegou) vale().store(false, std::memory_order_release); // janela parada: solta o jogo ate ela mostrar de novo
    if (++n % 600u == 0u) { soma = 0.0; }
}
} // namespace px21umacena
