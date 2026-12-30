// PX21 V80ts (etapa 19): ESTADO E LEITOR DA LISTA DE DESENHO, fora do ps2_memory.h (que recompila o jogo inteiro). Enquanto a lista do
// jogo existir, tudo o que e dela mora aqui: registradores, dados das particulas/brilho, e a entrega dos pacotes ao leitor do PC.
// O arbitro do GIF foi apagado: os tres caminhos entregam na hora (antes: copia numa fila + ordenacao, que nunca mudava a ordem,
// porque os caminhos 1 e 2 esvaziavam a fila a cada pacote e o 3 logo depois do lote). Portavel: so C++17.
#pragma once
#include <cstdint>
#include <iterator>
#include <algorithm>
#include <vector>
#include "runtime/ps2_memory.h"

namespace px21lista { struct Ref; }
struct PS2Memory::ListaPc
{
    explicit ListaPc(PS2Memory &m) : m_rdram(m.m_rdram) {}

    uint8_t *&m_rdram; // a RAM do jogo (o ponteiro muda no initialize)

    void executarPedido(const px21lista::Ref &R);                                         // idem (V80ua: um pedido do jogo)
    bool enviarDireto(PS2Memory &M, uint32_t tadr);                                       // ps2_memory.cpp (V80ua: envio sem lista)
    static void terminarEnvio(PS2Memory &M, uint32_t tadr);                               // idem
    void envioSemLista(PS2Memory &M, uint32_t madr, uint32_t qwc);                        // idem (nunca usado pelo jogo)
};
