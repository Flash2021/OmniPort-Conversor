#include "runtime/reescrita/px21_particulas_contador.h" // V80tb
#include "runtime/reescrita/px21_estado_mscal.h" // V80lg
#include <chrono>
#include <atomic>
#include <algorithm>
#include <unordered_map>
#include <vector>
#include <cstdio>
// Based on Blackline Interactive implementation
#include "runtime/ps2_memory.h"
#include "runtime/reescrita/px21_lista_estado.h" // V80ts
#include <cstring>


#include "runtime/reescrita/px21_quadro_nativo.h" // V80ez
#include "runtime/reescrita/px21_marcas_pc.h" // V80nj: marcas sem o frontend do GS
#include "ps2_runtime_macros.h" // V80nt (px21_2d_direto.h usa GPR_U32)
#include "runtime/reescrita/px21_cenario_ee.h" // V80nt: partes da familia 5 embutidas na lista, sem a VU1
#include "runtime/reescrita/px21_lista_direta.h" // V80to
#include "runtime/reescrita/px21_aplicar_estado.h" // V80to
// PX21 V80ua: um pedido nativo do jogo (estado, imagem, lotes de modelo, particulas ou comando de desenho), na ordem em que foi feito.
void PS2Memory::ListaPc::executarPedido(const px21lista::Ref &R)
{
    if (R.marca) { px21quadro::executar(R.marca); px21quadro::marcasExecutadasVifV80iv().fetch_add(1, std::memory_order_relaxed); return; }
    if (R.particulas) px21marcaspc::particulas(R.particulas);   // V80tx; V80uo: pelo numero, sem marca em formato de pacote
    else if (R.grupo) px21marcaspc::modelos(R.grupo);           // V80tw; idem
    else if (!R.regs.empty()) // PX21 V80tu: estado que o jogo pediu. V80tv: um envio de textura comeca no 0x53 (com os efeitos)
    {
        bool envio = false; for (const auto &g : R.regs) envio = envio || g.r == 0x53u;
        if (!envio) for (const auto &g : R.regs) px21aplicar::registro(g.r, g.v);
        else
        {
            px21marcaspc::Uso uso; // o renderizador nao some no meio
            if (!px21marcaspc::encerrando().load(std::memory_order_acquire)) for (const auto &g : R.regs) px21aplicar::comEfeito(g.r, g.v);
        }
    }
    else if (R.img) px21aplicar::imagem(R.img, R.fnv);
}

// PX21 V80uc (etapa 19, parte 5): o leitor da lista (processVIF1Data) foi apagado: nao existe mais lista de desenho.
