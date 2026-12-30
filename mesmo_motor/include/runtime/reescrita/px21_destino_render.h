// PX21 V80mp (item 6, saida do GS nativo, parte 8): EXECUTOR DAS ORDENS DO EE NO RENDERIZADOR.
// O destino do quadro nativo (px21quadro::Destino: desenhar um comando do EE num alvo, ler/copiar um alvo, textura HD, dono de
// pagina) era implementado DENTRO do GS nativo (DestinoV80ez). Agora e daqui:
//  - o alvo do desenho e achado/criado/crescido pela LOJA (px21alvosplaca, V80mo), o passo vem da loja (cor/profundidade/tamanho);
//  - textura HD pelo pacote do renderizador (px21hd, V80mn); copias proprias (V80fq) guardadas aqui;
//  - tamanho e textura de um alvo pela loja; o alvo de tela lido abaixo da altura dele cresce ate cobrir (V80mh), sem tomar
//    paginas de outro alvo (V80mj: conta de paginas feita aqui, com os alvos da loja);
//  - dono da pagina pelo mapa de alvos do EE (V80lx).
// A RESERVA (GS nativo ate a saida da VIF1: VRAM imitada, paginas velhas/sujas) entra so por ganchos: subir paginas antes de ler,
// marcar o que foi desenhado, mandar o que acumulou, crescer o espelho dela. Sem reserva o destino funciona so com a loja.
// Kill switch: PX21_DESTINO_RENDER=0 (o destino de antes, dentro do GS).
// Portavel: so C++17 + px21gfx::Gravador.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <unordered_map>
#include "runtime/reescrita/px21_quadro_nativo.h"
#include "runtime/reescrita/px21_alvos_placa.h"
#include "runtime/reescrita/px21_alvos_ee.h"
#include "runtime/reescrita/px21_loja_envios.h" // V80us
#include "runtime/reescrita/px21_fila_passos.h"
#include "runtime/reescrita/px21_texturas_hd.h"

namespace px21destino {


// ganchos da reserva (GS nativo enquanto existir)
class Reserva {
public:
    virtual ~Reserva() = default;
    virtual std::recursive_mutex &trava() = 0;
    virtual px21gfx::Gravador *placa() = 0;
    // ultimo FRAME desenhado (para comando com fbw 0). false = nenhum ainda
    virtual bool ultimoFrame(px21quadro::Alvo &out) = 0;
    // antes de desenhar no alvo (ja garantido na loja com a altura): espelho/paginas velhas (substitui = paginas inteiras cobertas
    // nao sobem), profundidade, manda o acumulado, marca [cx0..cx1]x[cy0..cy1] desenhado. false = nao desenhar.
    virtual bool antesDeDesenhar(const px21quadro::Alvo &alvo, uint32_t alturaPedida, int x0, int y0, int x1, int y1, bool substitui) = 0;
    // antes de ler o alvo como textura/copia: sobe paginas da reserva e manda o acumulado
    virtual void antesDeLer(const px21quadro::Alvo &o) = 0;
    // o alvo de tela cresceu para 'altura' (a loja ja cresceu): espelho e paginas novas
    virtual void cresceuPorLeitura(const px21quadro::Alvo &o, uint32_t altura) = 0;
    // V80us: paginaZerada/alvoDaPagina sairam da reserva (o mapa do EE responde)
};

struct Contas { uint64_t desenhos = 0, copias = 0, leituras = 0, hd = 0, crescidos = 0, invadiria = 0; uint32_t linhas = 0; };

// paginas [ini, fim) de um alvo (fbp, fbw paginas por linha, altura em linhas de pagina): faixa continua, com volta em 512
inline bool faixasCruzam(uint32_t a0, uint32_t an, uint32_t b0, uint32_t bn) { // faixas de an e bn paginas, modulo 512
    for (uint32_t i = 0; i < an; ++i) { const uint32_t p = (a0 + i) % 512u; const uint32_t d = (p + 512u - (b0 % 512u)) % 512u; if (d < bn) return true; }
    return false;
}
inline uint32_t paginasDoAlvo(uint32_t fbw, uint32_t psm, uint32_t altura) {
    const uint32_t ph = px21alvosplaca::c16(psm) ? 64u : 32u;
    return std::max<uint32_t>(fbw, 1u) * ((altura + ph - 1u) / ph);
}

class DestinoRender final : public px21quadro::Destino {
public:
    explicit DestinoRender(Reserva *r) : r_(r) {}
    Contas contas;

    px21gfx::Gravador *placa() override { return r_->placa(); }

    bool desenhar(const px21quadro::Alvo &alvo0, int x0, int y0, int x1, int y1,
                  const std::function<void(px21gfx::Gravador &, const px21gfx::Pass &)> &f, bool substitui) override {
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        px21gfx::Gravador *dev = r_->placa();
        if (!dev) return false;
        px21quadro::Alvo alvo = alvo0;
        if (!alvo.fbw) { px21quadro::Alvo u; if (!r_->ultimoFrame(u)) return false; alvo.fbp = u.fbp; alvo.fbw = u.fbw; alvo.psm = u.psm; }
        if (!alvo.fbw) return false;
        const uint32_t precisa = uint32_t(std::max(y1, 0)) + 1u;
        if (!r_->antesDeDesenhar(alvo, precisa, x0, y0, x1, y1, substitui)) {  return false; } // a reserva garante o alvo na loja (V80mo)
        px21gfx::Pass p;
        if (!px21filapassos::passoDaLoja(alvo.fbp, std::max<uint32_t>(alvo.fbw, 1u), alvo.psm, p)) {  return false; }
        ++contas.desenhos;
        f(*dev, p);
        return true;
    }
    bool texturaHd(uint64_t chaveTextura, uint64_t chavePaleta, TexturaHd &out, int csa) override { // V80fh/fn pelo pacote do renderizador
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        px21gfx::Gravador *dev = r_->placa();
        if (!dev || px21hd::pacote().vazio()) return false;
        const px21hd::Textura *h = px21hd::pacote().achar(*dev, chaveTextura, chavePaleta, csa);
        if (!h || !h->id || !h->ow || !h->oh) return false;
        out.id = h->id; out.larguraOriginal = h->ow; out.alturaOriginal = h->oh; out.escala = float(h->nw) / float(h->ow);
        ++contas.hd;
        return true;
    }
    bool fundoLargo(uint64_t chave, TexturaHd &out) override { // V80xn
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        px21gfx::Gravador *dev = r_->placa(); if (!dev) return false;
        const px21hd::Textura *h = px21hd::pacote().acharFundo(*dev, chave); if (!h || !h->id || !h->nw || !h->nh) return false;
        out.id = h->id; out.larguraOriginal = h->nw; out.alturaOriginal = h->nh; out.escala = 1.0f; return true;
    }
    bool iconeMarca(uint64_t chave, TexturaHd &out, bool controle2) override { // V80xa
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        px21gfx::Gravador *dev = r_->placa(); if (!dev) return false;
        const px21hd::Textura *h = px21hd::pacote().acharIcone(*dev, chave, controle2); if (!h || !h->id || !h->nw || !h->nh) return false;
        out.id = h->id; out.larguraOriginal = h->nw; out.alturaOriginal = h->nh; out.escala = 1.0f; // (tamanho da imagem nova: ela pode ter outra proporcao)
        ++contas.hd; return true;
    }
    bool copiarAlvo(const px21quadro::Alvo &o, int x, int y, uint32_t w, uint32_t h, uint32_t chave) override { // V80fq
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        px21gfx::Gravador *dev = r_->placa();
        if (!dev || !w || !h || x < 0 || y < 0) return false;
        px21alvosplaca::Alvo la;
        if (!px21alvosplaca::loja().achar(o.fbp, o.fbw, o.psm, la) || !la.cor || uint32_t(x) + w > la.largura || uint32_t(y) + h > la.altura) return false;
        r_->antesDeLer(o);
        const uint32_t S = la.escala;
        Propria &p = proprias_[chave];
        if (!p.id || p.w != w || p.h != h || p.escala != dev->geracaoEscala()) { // V80xj // V80xb: a resolucao pode mudar no meio do jogo
            if (p.id) dev->destroyTexture(p.id);
            p.id = dev->createTarget(w, h, px21gfx::Format::RGBA8);
            p.w = w; p.h = h; p.escala = dev->geracaoEscala();
        }
        dev->copyTexture(la.cor, p.id, x * int32_t(S), y * int32_t(S), 0, 0, w * S, h * S);
        ++contas.copias;
        return true;
    }
    px21gfx::TextureId texturaPropria(uint32_t chave) override {
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        auto it = proprias_.find(chave);
        return it == proprias_.end() ? 0 : it->second.id;
    }
    bool tamanhoAlvo(const px21quadro::Alvo &o, uint32_t &w, uint32_t &h) override { // V80hu
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        if (r_->placa()) cobrirLido(o, h); // V80mh: h de entrada = altura pedida pelo leitor
        w = h = 0;
        if (!r_->placa()) return false;
        px21alvosplaca::Alvo la;
        if (!px21alvosplaca::loja().achar(o.fbp, o.fbw, o.psm, la)) return false;
        w = la.largura; h = la.altura;
        return w && h;
    }
    px21gfx::TextureId texturaDoAlvo(const px21quadro::Alvo &o, uint32_t &w, uint32_t &h) override { // V80if
        std::lock_guard<std::recursive_mutex> lk(r_->trava());
        if (r_->placa()) cobrirLido(o, h);
        w = h = 0;
        if (!r_->placa()) return 0;
        px21alvosplaca::Alvo la;
        if (!px21alvosplaca::loja().achar(o.fbp, o.fbw, o.psm, la) || !la.cor) return 0;
        r_->antesDeLer(o);
        if (!px21alvosplaca::loja().achar(o.fbp, o.fbw, o.psm, la) || !la.cor) return 0; // a reserva pode ter mandado o passo
        w = la.largura; h = la.altura;
        ++contas.leituras;
        return la.cor;
    }
    bool paginaZerada(uint32_t pagina) override { // V80ky. V80us: sem desenho, limpeza nem envio = memoria zerada (mapa do EE + loja)
        return !px21alvosee::paginaComDado(pagina) && !px21lojaenvios::temEnvio(pagina);
    }
    bool alvoDaPagina(uint32_t pagina, px21quadro::Alvo &out) override { // V80lx. V80us: so o mapa de alvos do EE
        px21alvosee::Dono dn;
        if (!px21alvosee::alvoDaPagina(pagina, dn)) return false;
        out.fbp = dn.fbp; out.fbw = dn.fbw; out.psm = dn.psm; return true;
    }
    void relatorio() const {
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
        
    }

    // PX21 V80mh/mj pelo renderizador: alvo de tela (fbw >= 8) lido abaixo da altura dele cresce ate cobrir (no maximo 512 linhas,
    // arredondado a pagina), se as paginas novas nao forem de outro alvo da loja. Kill switch: PX21_COBRIR_LIDO=0 (o mesmo de antes).
    // Devolve a altura nova (0 = nao cresceu). Publica para o teste isolado.
    static uint32_t alturaCobrir(const px21alvosplaca::Alvo &a, uint32_t pedida, bool &invadiria, std::vector<px21alvosplaca::Alvo> *outros) {
        invadiria = false;
        if (!pedida || a.fbw < 8u) return 0;
        const uint32_t alvoH = std::min<uint32_t>(pedida, 512u);
        if (alvoH <= a.altura) return 0;
        const uint32_t nova = px21alvosplaca::Loja::alturaArredondada(a.psm, alvoH);
        if (outros) {
            const uint32_t ini = (a.fbp + paginasDoAlvo(a.fbw, a.psm, a.altura)) % 512u;
            const uint32_t n = paginasDoAlvo(a.fbw, a.psm, nova) - paginasDoAlvo(a.fbw, a.psm, a.altura);
            for (const auto &o : *outros) {
                if (o.fbp == a.fbp && o.fbw == a.fbw && px21alvosplaca::c16(o.psm) == px21alvosplaca::c16(a.psm)) continue;
                if (faixasCruzam(ini, n, o.fbp, paginasDoAlvo(o.fbw, o.psm, o.altura))) { invadiria = true; return 0; }
            }
        }
        return nova;
    }

private:
    Reserva *r_;
    struct Propria { px21gfx::TextureId id = 0; uint32_t w = 0, h = 0, escala = 0; /* V80xb */ };
    std::unordered_map<uint32_t, Propria> proprias_;

    void cobrirLido(const px21quadro::Alvo &o, uint32_t pedida) {
        if (!pedida) return;
        px21alvosplaca::Alvo a;
        if (!px21alvosplaca::loja().achar(o.fbp, o.fbw, o.psm, a)) return;
        std::vector<px21alvosplaca::Alvo> outros;
        px21alvosplaca::loja().paraCada([&](const px21alvosplaca::Alvo &x) { outros.push_back(x); });
        bool invadiria = false;
        const uint32_t nova = alturaCobrir(a, pedida, invadiria, &outros);
        if (invadiria) {
            ++contas.invadiria;
            if (contas.linhas < 8) { ++contas.linhas; }
            return;
        }
        if (!nova) return;
        r_->cresceuPorLeitura(o, nova); // a reserva cresce pela loja (V80mo) e marca as paginas novas
        ++contas.crescidos;
    }
};

} // namespace px21destino
