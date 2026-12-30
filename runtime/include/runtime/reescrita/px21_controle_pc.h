#pragma once
#include <cstdint>
namespace px21controle {
// d[2..3] botoes ativos em 0; d[4..7] RX RY LX LY. Quem chama poe 128 em d[4..7] antes.
void lerDispositivos(int porta, uint8_t *d);
}
