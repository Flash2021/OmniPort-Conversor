// PX21 V80ml (item 6, saida do GS nativo, parte 4): FONTE DA TEXTURA DOS MODELOS QUE LE UM ALVO, PELO RENDERIZADOR.
// Antes o GS nativo procurava na lista de alvos DELE (Target) qual alvo de desenho contem a textura (render-to-texture: mesma
// base em pagina inteira, mesma largura, mesmo tipo 32/16 bits) e devolvia a textura da placa desse alvo (targetSource).
// Agora a procura e na LOJA de texturas de alvo do renderizador (px21alvosplaca), pela chave que o EE conhece (fbp, fbw, 16 bits
// ou nao): a textura, o tamanho, a escala e o deslocamento vem daqui. Mesmas contas do GS (V80m: primeiro o alvo que comeca
// exatamente na textura; senao o mais antigo que a contem).
// O GS nativo ainda faz duas coisas no alvo achado ate a saida da VIF1: refaz paginas cortadas (reserva da VRAM imitada) e
// copia o proprio alvo quando o desenho le o alvo em que desenha (copia de leitura da loja).
// Kill switch: PX21_FONTE_ALVO_RENDER=0 volta a procura do GS (targetSource).
// Portavel: so C++17.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "runtime/reescrita/px21_alvos_placa.h"

namespace px21fontealvo {


inline bool c16(uint32_t psm) { return px21alvosplaca::c16(psm); }
// altura da pagina de cor (pixels): 32 em 32/24 bits, 64 em 16 bits; largura 64 nos dois
inline uint32_t alturaPagina(uint32_t psm) { return c16(psm) ? 64u : 32u; }

struct Achado {
    uint32_t fbp = 0, fbw = 0, psm = 0;  // chave do alvo achado
    uint32_t largura = 0, altura = 0, escala = 1, yoff = 0;
    uint32_t xoff = 0;                   // V80mm: pedaco do alvo (coluna de pagina)
    px21gfx::TextureId cor = 0;
};

// textura (tbp em blocos de 256 bytes, tbw x64, psm) lida de um alvo da loja? Mesmas regras do targetSource do GS.
inline bool achar(uint32_t tbp, uint32_t tbw, uint32_t psm, Achado &out) {
    const bool cor32 = psm == 0x00u || psm == 0x01u;                       // CT32/CT24
    const bool cor16 = psm == 0x02u || psm == 0x0Au;                       // CT16/CT16S
    if (!cor32 && !cor16) return false;
    const uint32_t w = tbw ? tbw : 1u;
    bool temExato = false, tem = false;
    uint64_t melhorOrdem = ~0ull;
    px21alvosplaca::loja().paraCada([&](const px21alvosplaca::Alvo &a) {
        if (!a.cor || a.fbw != w || c16(a.psm) != cor16) return;
        const uint32_t base = a.fbp << 5;
        if (tbp < base || ((tbp - base) & 31u) != 0u) return;
        const uint32_t stride = std::max<uint32_t>(1u, (a.fbw * 64u) / 64u);  // paginas por linha (pagina de cor tem 64 de largura)
        const uint32_t delta = (tbp - base) >> 5;
        if (delta % stride) return;
        const uint32_t yoff = (delta / stride) * alturaPagina(a.psm);
        if (yoff >= a.altura) return;
        const bool exato = delta == 0u;
        // V80m: o exato ganha de qualquer outro; entre iguais, o mais antigo (ordem da lista do GS)
        if (tem && (temExato && !exato)) return;
        if (tem && temExato == exato && a.ordem >= melhorOrdem) return;
        tem = true; temExato = exato; melhorOrdem = a.ordem;
        out.fbp = a.fbp; out.fbw = a.fbw; out.psm = a.psm; out.largura = a.largura; out.altura = a.altura; out.escala = a.escala;
        out.yoff = yoff; out.cor = a.cor;
    });
    return tem;
}

// donoFbp/donoFbw: quem desenhou por ultimo na pagina (mapa de alvos do EE, V80lx), se souber; ganha dos outros que a cobrem.
inline bool acharPedaco(uint32_t tbp, uint32_t psm, uint32_t tw, uint32_t th, Achado &out, int donoFbp = -1, uint32_t donoFbw = 0) {
    const bool cor32 = psm == 0x00u || psm == 0x01u, cor16 = psm == 0x02u || psm == 0x0Au;
    if (!cor32 && !cor16) return false;
    if (tbp & 31u) return false;                                   // comeca no inicio da pagina
    const uint32_t ph = cor16 ? 64u : 32u;
    if (tw == 0u || th == 0u || tw > 64u || th > ph) return false;   // cabe numa pagina so
    const uint32_t p = tbp >> 5;
    bool tem = false, temDono = false; uint64_t melhorOrdem = ~0ull;
    px21alvosplaca::loja().paraCada([&](const px21alvosplaca::Alvo &a) {
        if (!a.cor || c16(a.psm) != cor16 || (cor16 && a.psm != psm) || a.fbw == 0u) return;
        if (p < a.fbp) return;
        const uint32_t d = p - a.fbp, col = d % a.fbw, lin = d / a.fbw;
        const uint32_t yoff = lin * ph, xoff = col * 64u;
        if (yoff + th > a.altura || xoff + tw > a.largura) return;
        const bool dono = donoFbp >= 0 && a.fbp == uint32_t(donoFbp) && a.fbw == donoFbw; // V80mm: quem desenhou por ultimo ganha
        if (tem && temDono && !dono) return;
        if (tem && temDono == dono && a.ordem >= melhorOrdem) return; // entre iguais, o mais antigo (ordem da lista do GS)
        tem = true; temDono = dono; melhorOrdem = a.ordem;
        out.fbp = a.fbp; out.fbw = a.fbw; out.psm = a.psm; out.largura = a.largura; out.altura = a.altura; out.escala = a.escala;
        out.yoff = yoff; out.xoff = xoff; out.cor = a.cor;
    });
    return tem;
}
inline std::atomic<uint64_t> &pedacos() { static std::atomic<uint64_t> n{0}; return n; }

// conferencia com a procura do GS (mesmo alvo e deslocamento?)
struct Contas { std::atomic<uint64_t> iguais{0}, soLoja{0}, soGs{0}, outro{0}; };
inline Contas &contas() { static Contas c; return c; }
inline void conferir(bool loja, bool gs, bool mesmo, uint32_t tbp, uint32_t lFbp, uint32_t gFbp) {
    Contas &c = contas();
    if (loja == gs && (!loja || mesmo)) { c.iguais.fetch_add(1, std::memory_order_relaxed); return; }
    if (loja && gs) {} // as duas acharam: igual
    else if (loja) c.soLoja.fetch_add(1, std::memory_order_relaxed);
    else c.soGs.fetch_add(1, std::memory_order_relaxed);
}


} // namespace px21fontealvo
