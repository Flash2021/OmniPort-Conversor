// PX21 V80mr (item 6, saida do GS nativo, parte 10): PALETA DE ALVO PELO RENDERIZADOR.
// Textura de 8/4 bits (ou CT16) desenhada num alvo de 32 bits (V80am/an/co/lu): o shader le os indices direto do alvo na placa e
// as cores numa textura de paleta 256x1. Antes o GS nativo escolhia o alvo-fonte (lista dele, com o mapa do EE conferindo, V80mb/mc)
// e guardava as texturas de paleta. Agora e daqui:
//  - alvo-fonte: o dono (mapa de alvos do EE) de uma pagina lida, alvo de 32 bits da LOJA, e todas as paginas lidas dentro dele;
//  - cache das texturas de paleta (256x1 RGBA8, ate 32, sai a usada ha mais tempo), pela chave das cores.
// As 256 cores ainda vem do CLUT do GS nativo (carregado dos bytes do proprio envio do EE desde a V80jr) ate a saida da VIF1.
// Kill switch: PX21_PALETA_ALVO_RENDER=0.
// Portavel: so C++17 + px21gfx::Gravador.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_alvos_placa.h"
#include "runtime/reescrita/px21_alvos_ee.h"

namespace px21paletaalvo {


inline bool cor32(uint32_t psm) { return psm == 0x00u || psm == 0x01u; }

// texturas de paleta 256x1 pela chave das cores
class Cache {
public:
    // devolve a textura da chave; 'cores' (std::vector<uint32_t>(256)) so e chamado quando precisa criar; 'antes' antes de apagar uma
    template <class Cores, class Antes>
    px21gfx::TextureId obter(px21gfx::Gravador &dev, uint64_t chave, uint64_t relogio, Cores &&cores, Antes &&antes) {
        for (auto &e : v_) if (e.id && e.chave == chave) { e.uso = relogio; ++reusos_; return e.id; }
        if (v_.size() >= 32u) {
            auto velha = std::min_element(v_.begin(), v_.end(), [](const E &a, const E &b) { return a.uso < b.uso; });
            antes();
            dev.destroyTexture(velha->id);
            v_.erase(velha);
        }
        std::vector<uint32_t> c = cores();
        E e; e.id = dev.createTexture(256, 1, px21gfx::Format::RGBA8); e.chave = chave; e.uso = relogio;
        dev.writeTexture(e.id, 0, 0, 256, 1, std::move(c), 1);
        v_.push_back(e);
        ++criadas_;
        return e.id;
    }
    void apagarTudo(px21gfx::Gravador &dev) { for (auto &e : v_) if (e.id) dev.destroyTexture(e.id); v_.clear(); }
    uint64_t criadas() const { return criadas_; }
    uint64_t reusos() const { return reusos_; }
private:
    struct E { px21gfx::TextureId id = 0; uint64_t chave = 0, uso = 0; };
    std::vector<E> v_;
    uint64_t criadas_ = 0, reusos_ = 0;
};
inline Cache &cache() { static Cache c; return c; }

struct Contas { uint64_t fontes = 0, semFonte = 0; };
inline Contas &contas() { static Contas c; return c; }

} // namespace px21paletaalvo
