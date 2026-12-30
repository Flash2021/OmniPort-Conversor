#include "runtime/reescrita/px21_chaves.h" // V81v
#include <string>
#include "runtime/reescrita/px21_tique_script.h" // PX21 V80rv
#include "runtime/reescrita/px21_janela.h" // PX21 V80ps: entrada pela camada da janela (raylib / SDL2)
#include "runtime/ps2_pad.h"
#include "ps2_host_backend.h"
#include <cstring>
#include "runtime/reescrita/px21_passo_jogo.h"
#include "runtime/reescrita/px21_servicos.h"

namespace
{
    constexpr uint8_t kPadAnalogMarker = 0x73;
    constexpr uint8_t kPadStickCenter = 0x80;
}

bool PSPadBackend::readState(int port, int slot, uint8_t *data, size_t size)
{

    if (!data || size < 32 || port < 0 || port > 1 || slot != 0)
        return false;

    std::memset(data, 0, 32);
    data[0] = 0x01;
    data[1] = kPadAnalogMarker;
    data[2] = 0xFF;
    data[3] = 0xFF;
    data[4] = data[5] = data[6] = data[7] = kPadStickCenter;

    // PX21 V80wv (etapa 12): teclado e controles com o mapa de botoes do px21.ini. Porta 1 sem o segundo controle: pacote neutro (o
    // teclado e so do jogador 1; BEN10-PAD-PORTS-V10).
    px21controle::lerDispositivos(port, data);

    if (port == 0) px21passo::ler(); // V82a: anda sempre, com ou sem gravacao
    if (port == 0 || port == 1) px21opcoesjogo::controle(data, int(port)); // V80zv: o controle 2 tambem
    // // PX21 V80ri: sub-pagina "PC Settings" do menu de opcoes do jogo (depois da repeticao)
    if (port == 1) px21tique::aoLerControle2(data); // V80zzc
    if (port == 0) px21tique::aoLerControle(data); // V80rv: tique dos roteiros; o controle so muda nos quadros com tique

    return true;
}
