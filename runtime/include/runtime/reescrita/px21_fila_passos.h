// PX21 V80mf (item 6, saida do GS nativo, parte 1): FILA DE PASSOS DO RENDERIZADOR.
// Antes o GS nativo guardava os vertices e comandos acumulados do alvo aberto (verts/cmds), juntava comandos iguais seguidos
// (V80cs) e montava o passo da placa com a textura do Target dele (Target::color/depth). Agora a fila e daqui (renderizador):
//  - quem desenha (GS nativo hoje; o executor de ordens do EE na saida da VIF1) abre o alvo pela chave do EE (fbp, fbw, psm);
//  - os vertices e comandos acumulam aqui;
//  - no envio, a cor, a profundidade e o tamanho do alvo vem da LOJA de texturas de alvo (px21alvosplaca), nao do GS;
//  - comandos iguais seguidos (mesmo estado, vertices seguidos) viram um desenho so (PX21_JUNTAR_LOTES_V80CS=1, como antes).
// O GS nativo ainda decide QUANDO abrir/fechar (ordem do quadro) ate a saida da VIF1.
// Kill switch: PX21_FILA_RENDER=0 volta ao envio de antes (dentro do GS nativo).
// Portavel: so C++17 + px21gfx::Gravador (OpenGL hoje; Vulkan/D3D pela mesma interface).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_alvos_placa.h"

namespace px21filapassos {


// passo da placa de um alvo da loja (cor, profundidade e tamanho escalados)
inline bool passoDaLoja(uint32_t fbp, uint32_t fbw, uint32_t psm, px21gfx::Pass &p) {
    px21alvosplaca::Alvo a;
    if (!px21alvosplaca::loja().achar(fbp, fbw, psm, a) || !a.cor) return false;
    p.color = a.cor;
    p.depth = a.prof;
    p.width = a.largura * a.escala;
    p.height = a.altura * a.escala;
    p.scale = float(a.escala);
    return true;
}

class Fila {
public:
    std::vector<px21gfx::Vertex> verts;
    std::vector<px21gfx::DrawCommand> cmds;
    uint64_t comandos = 0, passos = 0, semAlvoNaLoja = 0;

    Fila() { verts.reserve(1u << 16); cmds.reserve(1024); }

    void abrir(uint32_t fbp, uint32_t fbw, uint32_t psm) { aberto_ = true; fbp_ = fbp; fbw_ = fbw; psm_ = psm; }
    void fechar() { aberto_ = false; }
    bool aberto() const { return aberto_; }
    void limpar() { verts.clear(); cmds.clear(); }

    // manda o que acumulou ao alvo aberto (texturas da loja). Devolve true se desenhou.
    bool enviar(px21gfx::Gravador &dev) {
        if (!aberto_ || cmds.empty()) { limpar(); return false; }
        px21gfx::Pass p;
        if (!passoDaLoja(fbp_, fbw_, psm_, p)) { // nao deveria acontecer (o GS cria o alvo na loja): descarta como antes sem alvo
            
            limpar();
            return false;
        }
        juntar();
        comandos += cmds.size();
        ++passos;
        dev.draw(p, std::move(verts), std::move(cmds));
        verts = std::vector<px21gfx::Vertex>();
        verts.reserve(1u << 16);
        cmds = std::vector<px21gfx::DrawCommand>();
        cmds.reserve(1024);
        return true;
    }

    void relatorio() const {
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
        
    }

private:
    bool aberto_ = false;
    uint32_t fbp_ = 0, fbw_ = 0, psm_ = 0;

    // V80cs: comando igual ao anterior (estado inteiro) e que continua os vertices dele = um desenho so
    void juntar() {
        size_t w = 0;
        for (size_t i = 0; i < cmds.size(); ++i) {
            if (w != i) cmds[w] = cmds[i];
            ++w;
        }
        cmds.resize(w);
    }
};

} // namespace px21filapassos
