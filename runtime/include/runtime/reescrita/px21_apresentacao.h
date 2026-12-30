// PX21 V80mf (item 6, saida do GS nativo, parte 2): APRESENTACAO PELO RENDERIZADOR.
// Antes o GS nativo escolhia o que mostrar (presentNative): lia o DISPFB/DISPLAY/PMODE, procurava pixel nao preto no alvo
// (leitura da placa para a CPU, com cache por desenho) para decidir 'preto', segurava o quadro anterior e podia mostrar outro
// alvo. Com PX21_APRES_PRETO=1 e o quadro segurado desligado (V80lz, padrao 0) essas decisoes ja nao mudavam nada: a tela
// e sempre o buffer do DISPFB. Aqui a escolha e so com os registros que o EE escreve (DISPFB, DISPLAY, PMODE), sem ler a
// placa, e a textura mostrada vem da LOJA de texturas de alvo (px21alvosplaca).
// O GS nativo ainda cresce o alvo de tela (CG de 448 linhas) e sobe paginas da CPU como reserva; buffer sem alvo na placa
// (VRAM imitada) e o teste da etapa 2 seguem pelo caminho de antes.
// Kill switch: PX21_APRES_RENDER=0. So vale com PX21_APRES_PRETO=1 e PX21_GS_SEGURAR_V80=0 (senao o caminho de antes).
// Portavel: so C++17.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace px21apres {


struct Pedido {
    uint64_t pmode = 0, dispfb1 = 0, display1 = 0, dispfb2 = 0, display2 = 0, tick = 0;
    bool temPreferida = false;            // copia de tela reconhecida (fonte preferida do DISPFB)
    uint32_t prefFbp = 0, prefFbw = 0, prefPsm = 0, prefDestFbp = 0;
};
struct Tela { uint32_t fbp = 0, fbw = 0, psm = 0, x = 0, y = 0, w = 640, h = 448; bool valida = false; };
struct Escolha {
    Tela tela;                            // circuito mostrado (DISPFB/DISPLAY)
    uint32_t fbp = 0, fbw = 0, psm = 0;   // buffer de onde vem a imagem
    uint32_t x = 0, y = 0;
    bool preferida = false;
};

// mesmas contas do GS nativo (presentNative, V79/V80b)
inline Tela decodificar(uint64_t fb, uint64_t display, uint64_t pmode, uint32_t enable) {
    Tela d;
    d.fbp = uint32_t(fb & 511u);
    d.fbw = uint32_t((fb >> 9) & 63u);
    d.psm = uint32_t((fb >> 15) & 31u);
    d.x = uint32_t((fb >> 32) & 2047u);
    d.y = uint32_t((fb >> 43) & 2047u);
    const uint32_t dw = uint32_t((display >> 32) & 4095u), dh = uint32_t((display >> 44) & 2047u), magh = uint32_t((display >> 23) & 15u);
    d.w = (dw + 1u) / (magh + 1u);
    d.h = dh + 1u;
    if (d.w < 64u || d.h < 64u) { d.w = 640u; d.h = 448u; }
    d.w = std::min(d.w, 640u);
    d.h = std::min(d.h, 512u);
    d.valida = (pmode & enable) != 0u && (d.fbw != 0u || dw != 0u || dh != 0u || magh != 0u);
    return d;
}
inline bool formatoOk(uint32_t psm) { return psm == 0x00u || psm == 0x01u || psm == 0x02u || psm == 0x0Au; } // CT32/CT24/CT16/CT16S

// escolhe o buffer mostrado. a/b = os dois circuitos (para quem precisa das paginas mostradas). false = nada a mostrar.
inline bool escolher(const Pedido &q, Escolha &e, Tela &a, Tela &b) {
    a = decodificar(q.dispfb1, q.display1, q.pmode, 1u);
    b = decodificar(q.dispfb2, q.display2, q.pmode, 2u);
    if (!a.valida && !b.valida) return false;
    const bool dual = a.valida && b.valida && formatoOk(a.psm) && formatoOk(b.psm);
    e = Escolha{};
    e.tela = a.valida ? a : b;
    e.fbp = e.tela.fbp; e.fbw = e.tela.fbw; e.psm = e.tela.psm; e.x = e.tela.x; e.y = e.tela.y;
    // fonte preferida (copia de tela reconhecida) so com um circuito, como antes
    if (!dual && q.temPreferida && q.prefDestFbp == e.tela.fbp && (q.prefFbw != 0u || q.prefFbp != e.tela.fbp) && formatoOk(q.prefPsm)) {
        e.fbp = q.prefFbp; e.fbw = q.prefFbw; e.psm = q.prefPsm; e.x = 0; e.y = 0; e.preferida = true;
    }
    return true;
}

struct Contas { uint64_t quadros = 0, trocas = 0; int modo = -1; uint32_t linhas = 0; };
inline Contas &contas() { static Contas c; return c; }
// uma linha por troca do que e mostrado (barato)
inline void registrar(const Escolha &e, uint64_t quadro) {
    Contas &c = contas();
    ++c.quadros;
    const int modo = int(e.fbp) | (int(e.fbw) << 9) | (int(e.psm) << 15) | (e.preferida ? (1 << 21) : 0);
    if (modo != c.modo) {
        ++c.trocas;
        if (c.linhas < 200u) { ++c.linhas;
            }
        c.modo = modo;
    }
}

} // namespace px21apres
