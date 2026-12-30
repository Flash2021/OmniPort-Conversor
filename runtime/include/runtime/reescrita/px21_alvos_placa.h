// PX21 V80ma (item 6, b3 parte 2): LOJA DE TEXTURAS DE ALVO DO RENDERIZADOR.
// As texturas de cada alvo de desenho (cor RGBA8 e profundidade Depth32F, na escala da placa) eram criadas, crescidas e apagadas
// pelo GS nativo (Target::color/depth). Agora quem cria, guarda e apaga e esta loja (renderizador): o GS nativo pede a ela e so
// guarda o numero da textura, e o lado do EE (Destino: textura, tamanho e copia de um alvo) acha o alvo AQUI, pela chave que o EE
// conhece (fbp, fbw, 16 bits ou nao), sem a lista de alvos do GS. Passo para a parte 4 (GS nativo so de reserva).
// Portavel: so C++17 + px21gfx::Gravador (OpenGL hoje; Vulkan/D3D pela mesma interface).
#pragma once
#include "runtime/reescrita/px21_chaves.h"
#include <cstdlib>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <vector> // V80ml
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_nomes_alvos.h" // V80mt: nome de cada alvo

namespace px21alvosplaca {

struct Alvo {
    uint32_t fbp = 0, fbw = 0, psm = 0;   // chave do EE (FRAME)
    uint32_t largura = 0, altura = 0;     // 1x (pixels do PS2)
    uint32_t escala = 1;                  // texels da placa por pixel
    px21gfx::TextureId cor = 0, prof = 0;
    px21gfx::TextureId copia = 0;         // V80mb: copia de leitura (desenho que le o proprio alvo)
    uint64_t ordem = 0;                   // V80ml: ordem de criacao (a mesma da lista de alvos do GS: o mais antigo primeiro)
    uint64_t uso = 0;                     // V80mo: ultimo pedido (para despejar o mais velho)
    uint32_t zbp = ~0u;                   // V80mo: ZBUF da profundidade atual
};

inline bool c16(uint32_t psm) { return psm == 0x02u || psm == 0x0Au || psm == 0x32u || psm == 0x3Au; }
inline uint64_t chave(uint32_t fbp, uint32_t fbw, uint32_t psm) { return uint64_t(fbp & 0x1FFu) | (uint64_t(fbw & 0x3Fu) << 9) | (uint64_t(c16(psm) ? 1u : 0u) << 15); }

class Loja {
public:
    // cria a textura de cor do alvo (o GS nativo chama no lugar de createTexture)
    px21gfx::TextureId criar(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw, uint32_t psm, uint32_t w, uint32_t h, uint32_t escala) {
        std::lock_guard<std::mutex> lk(mx_);
        Alvo &a = mapa_[chave(fbp, fbw, psm)];
        if (a.cor) dev.destroyTexture(a.cor);
        if (a.prof) dev.destroyTexture(a.prof);
        if (a.copia) dev.destroyTexture(a.copia); // V80mb
        a = Alvo{}; a.fbp = fbp; a.fbw = fbw; a.psm = psm; a.largura = w; a.altura = h; a.escala = escala;
        a.escala = escala = 1u; a.cor = dev.createTarget(w, h, /* V80xj */ px21gfx::Format::RGBA8);
        ++criados_;
        a.ordem = criados_; // V80ml
        px21nomes::conferir(fbp, fbw, psm, w, h); // V80mt: aviso se o alvo nao esta na tabela de nomes
        return a.cor;
    }
    // aumenta a altura (copia o que ja tinha); devolve as novas texturas
    void crescer(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw, uint32_t psm, uint32_t h, px21gfx::TextureId &cor, px21gfx::TextureId &prof) {
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, fbw, psm));
        if (it == mapa_.end()) return;
        Alvo &a = it->second;
        const uint32_t S = a.escala;
        const px21gfx::TextureId c = dev.createTarget(a.largura * S, h * S, px21gfx::Format::RGBA8);
        if (a.cor) { dev.copyTexture(a.cor, c, 0, 0, 0, 0, a.largura * S, a.altura * S); dev.destroyTexture(a.cor); }
        a.cor = c;
        if (a.prof) {
            const px21gfx::TextureId z = dev.createTarget(a.largura * S, h * S, px21gfx::Format::Depth32F);
            dev.copyTexture(a.prof, z, 0, 0, 0, 0, a.largura * S, a.altura * S);
            dev.destroyTexture(a.prof);
            a.prof = z;
        }
        a.altura = h;
        if (a.copia) { dev.destroyTexture(a.copia); a.copia = 0; } // V80mb: a copia de leitura e refeita no tamanho novo
        cor = a.cor; prof = a.prof;
        
    }
    // (re)cria a profundidade do alvo
    px21gfx::TextureId profundidade(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw, uint32_t psm) {
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, fbw, psm));
        if (it == mapa_.end()) return 0;
        Alvo &a = it->second;
        if (a.prof) dev.destroyTexture(a.prof);
        a.prof = dev.createTarget(a.largura, a.altura, px21gfx::Format::Depth32F);
        return a.prof;
    }
    // PX21 V80mb (b3 parte 4): copia de leitura do alvo (o GS nativo pedia e guardava; agora a loja cria e apaga)
    px21gfx::TextureId copiaDeLeitura(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw, uint32_t psm) {
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, fbw, psm));
        if (it == mapa_.end()) return 0;
        Alvo &a = it->second;
        if (!a.copia) { a.copia = dev.createTarget(a.largura, a.altura, px21gfx::Format::RGBA8);  }
        return a.copia;
    }
    void formato(uint32_t fbp, uint32_t fbw, uint32_t psm) { // CT32 <-> CT24 usam a mesma textura
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, fbw, psm));
        if (it != mapa_.end()) it->second.psm = psm;
    }
    void apagar(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw, uint32_t psm) {
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, fbw, psm));
        if (it == mapa_.end()) return;
        if (it->second.cor) dev.destroyTexture(it->second.cor);
        if (it->second.prof) dev.destroyTexture(it->second.prof);
        if (it->second.copia) dev.destroyTexture(it->second.copia); // V80mb
        mapa_.erase(it);
        
    }
    void apagarTudo(px21gfx::Gravador &dev) {
        std::lock_guard<std::mutex> lk(mx_);
        for (auto &p : mapa_) { if (p.second.cor) dev.destroyTexture(p.second.cor); if (p.second.prof) dev.destroyTexture(p.second.prof); if (p.second.copia) dev.destroyTexture(p.second.copia); } // V80mb: + copia
        mapa_.clear();
    }
    // PX21 V80mo (item 6, saida do GS, parte 7): VIDA DOS ALVOS DECIDIDA AQUI. Quem desenha pede o alvo do FRAME (fbp, fbw, psm) com a
    // altura que o desenho precisa; a loja decide: criar (largura fbw*64 ate 2048; altura arredondada a pagina: 32 linhas em 32 bits,
    // 64 em 16 bits; ate 2048), crescer (so para cima), acompanhar o formato (CT32 <-> CT24) ou nada. Com 48 alvos, o mais velho
    // (ultimo pedido) sai antes de criar outro. Retornos de chamada (fora da trava): 'antes' = antes de apagar uma textura (quem desenha
    // manda o que acumulou); 'despejar' = quem desenha guarda o que precisa do alvo e chama apagar() (o GS ainda desce as paginas sujas
    // para a reserva). Kill switch no GS: PX21_VIDA_ALVOS_RENDER=0.
    enum class Feito { Nada = 0, Criado = 1, Crescido = 2 };
    static uint32_t alturaArredondada(uint32_t psm, uint32_t precisa) {
        const uint32_t ph = c16(psm) ? 64u : 32u;
        return std::min<uint32_t>(2048u, ((std::max<uint32_t>(precisa, 1u) + ph - 1u) / ph) * ph);
    }
    template <class Antes, class Despejar>
    Feito garantir(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw0, uint32_t psm, uint32_t precisa, uint32_t escala, uint64_t relogio,
                   Antes &&antes, Despejar &&despejar, Alvo &out) {
        const uint32_t fbw = std::max<uint32_t>(fbw0, 1u);
        const uint32_t h = alturaArredondada(psm, precisa);
        bool existe = false, cresce = false;
        uint32_t vf = 0, vw = 0, vp = 0; bool vitima = false;
        {
            std::lock_guard<std::mutex> lk(mx_);
            auto it = mapa_.find(chave(fbp, fbw, psm));
            if (it != mapa_.end()) { existe = true; cresce = h > it->second.altura; }
            else if (mapa_.size() >= 48u) {
                const Alvo *v = nullptr;
                for (auto &p : mapa_) if (!v || p.second.uso < v->uso) v = &p.second;
                if (v) { vitima = true; vf = v->fbp; vw = v->fbw; vp = v->psm; }
            }
        }
        Feito r = Feito::Nada;
        if (!existe) {
            if (vitima) { despejar(vf, vw, vp); ++despejados_; }
            criar(dev, fbp, fbw, psm, std::min<uint32_t>(2048u, fbw * 64u), h, escala);
            r = Feito::Criado;
        } else if (cresce) {
            antes(); // a textura antiga sera apagada
            px21gfx::TextureId c = 0, z = 0;
            crescer(dev, fbp, fbw, psm, h, c, z);
            r = Feito::Crescido;
        }
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, fbw, psm));
        if (it == mapa_.end()) return r; // nao deveria
        it->second.psm = psm; // o formato acompanha o FRAME (CT32 <-> CT24 usam a mesma textura)
        it->second.uso = relogio;
        out = it->second;
        return r;
    }
    // profundidade do alvo para o ZBUF pedido: so (re)cria quando nao tem ou o zbp mudou. Devolve a textura; 'refeita' se mudou.
    template <class Antes>
    px21gfx::TextureId garantirProfundidade(px21gfx::Gravador &dev, uint32_t fbp, uint32_t fbw, uint32_t psm, uint32_t zbp, Antes &&antes, bool &refeita) {
        refeita = false;
        {
            std::lock_guard<std::mutex> lk(mx_);
            auto it = mapa_.find(chave(fbp, std::max<uint32_t>(fbw, 1u), psm));
            if (it == mapa_.end()) return 0;
            if (it->second.prof && it->second.zbp == zbp) return it->second.prof;
        }
        antes();
        const px21gfx::TextureId z = profundidade(dev, fbp, std::max<uint32_t>(fbw, 1u), psm);
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, std::max<uint32_t>(fbw, 1u), psm));
        if (it != mapa_.end()) it->second.zbp = zbp;
        refeita = true;
        return z;
    }
    // PX21 V80xb: opcao "Resolution" na hora: cada alvo e refeito na escala nova com a imagem que tinha (redesenhar(de, para, w, h, escala
    // de antes)); a profundidade e a copia de leitura sao recriadas no proximo uso. Chamar entre quadros, sem desenho acumulado.
    template <class F> void mudarEscala(px21gfx::Gravador &dev, uint32_t nova, F &&redesenhar) {
        std::lock_guard<std::mutex> lk(mx_);
        for (auto &p : mapa_) {
            Alvo &a = p.second; // V80xj: chamada so quando a escala da placa mudou (nova = 1)
            const px21gfx::TextureId c = dev.createTarget(a.largura, a.altura, px21gfx::Format::RGBA8);
            if (a.cor) { redesenhar(a.cor, c, a.largura, a.altura, a.escala); dev.destroyTexture(a.cor); }
            if (a.prof) dev.destroyTexture(a.prof);
            if (a.copia) dev.destroyTexture(a.copia);
            a.cor = c; a.prof = a.copia = 0; a.zbp = ~0u; a.escala = nova;
        }
    }
    uint64_t despejados() const { return despejados_; }
    // o lado do EE acha o alvo pela chave do FRAME
    bool achar(uint32_t fbp, uint32_t fbw, uint32_t psm, Alvo &out) {
        std::lock_guard<std::mutex> lk(mx_);
        auto it = mapa_.find(chave(fbp, std::max<uint32_t>(fbw, 1u), psm));
        if (it == mapa_.end()) return false;
        out = it->second;
        return true;
    }
    // PX21 V80ml: percorre os alvos (copia de cada um, fora da trava) para quem procura um alvo pela memoria (textura lida de alvo)
    template <class F> void paraCada(F &&f) {
        std::vector<Alvo> v;
        { std::lock_guard<std::mutex> lk(mx_); v.reserve(mapa_.size()); for (auto &p : mapa_) v.push_back(p.second); }
        for (const Alvo &a : v) f(a);
    }
    void relatorio() {
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
        
    }
private:
    std::mutex mx_;
    std::unordered_map<uint64_t, Alvo> mapa_;
    uint64_t criados_ = 0, despejados_ = 0; // V80mo: + despejados
};
inline Loja &loja() { static Loja l; return l; }

} // namespace px21alvosplaca
