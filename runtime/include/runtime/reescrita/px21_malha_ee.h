// PX21 V80fo (etapa 5f, parte 3 - preparo): LEITOR DE MALHA PELO EE.
//
// Os modelos do jogo ficam na RAM como blocos de DMA 'cnt' prontos: etiqueta 0x1000nnnn com STCYCL 0x01000404 +
// UNPACK V4-32 n=1 @0 +TOPS na metade de cima (o cabecalho = GIFtag do lote) e, dentro, SUBLOTES terminados em
// MSCNT/MSCAL. O jogo inteiro (352 arquivos, 156.447 sublotes; verificacoes_v80/cadeias_wad.py) usa so 4 formatos,
// sempre com STCYCL 3/1 (um QW a cada 3) e +TOPS:
//   posicao  @1: V3-32 (float)            ou STMOD 1 + V3-16 com sinal (inteira; a VIF soma o STROW = posicao do objeto)
//   UV       @2: V3-16 com sinal          ou S-16 (o mesmo valor em x,y,z)
//   atributo @3: V3-8 com sinal (normal)  ou V4-8 sem sinal (cor)
// Este leitor monta, direto do bloco, os mesmos 3 QW por vertice que a VIF1 deixaria na memoria da VU1 (os "crus" do
// shader da familia 5), sem VIF1 nem VU1. Campos que o UNPACK nao escreve (o 4o de cada V3) ficam 0 (na VU1 seriam
// restos do lote anterior; conferido que variam). Conferencias: conferir_malhas_wad.py (151 amostras reais da VU1
// iguais ao que sai do WAD, cabecalho igual em todas) e teste_malha_ee_v80fo.cpp (C++ x Python, todos os arquivos).
// Qualquer codigo fora do padrao -> false (quem chama fica no caminho antigo).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstring>
#include <vector>
#include "runtime/gfx/px21_gfx.h" // V80pf: reserva de buffers de vertices
#include "runtime/reescrita/px21_skin_placa.h" // V80ti

namespace px21malha {

struct Sublote {
    uint8_t cabecalho[16] = {};   // GIFtag do lote (QW em TOP+0)
    uint32_t vertices = 0;
    bool posInteira = false;      // posicao V3-16 (soma a posicao inteira do objeto, STROW)
    bool atributoCor = false;     // V4-8 sem sinal (cor); senao V3-8 com sinal (normal)
    bool uvEscalar = false;       // UV por S-16
    bool deslocada = false; // V81r: vertices ja somados ao lugar do objeto
    bool temCaixa = false; double caixaLo[3] = {}, caixaHi[3] = {}; // V81l: caixa dos vertices (px21_malha_guardada.h)
    uint32_t mscal = 0xFFFFFFFFu; // entrada do MSCAL (x8), ou 0xFFFFFFFF = MSCNT
    px21gfx::Vertices48 crus;     // 48 bytes por vertice: posicao, UV, atributo (4 palavras cada)
    uint32_t ofsPos = ~0u, ofsAtr = ~0u;   // V80pk: deslocamento (a partir de 'tag') dos dados das posicoes V3-32 e das normais V3-8
    uint32_t ramPos = ~0u, ramAtr = ~0u;   // V80pk: o mesmo como endereco na RAM (lerCadeia), ~0 = desconhecido
    std::shared_ptr<const px21skinplaca::Info> skin; // V80ti: vertices na POSE FIXA (deformados no shader); nulo = posicoes prontas
};

inline uint32_t r32(const uint8_t *p) { uint32_t v; std::memcpy(&v, p, 4); return v; }

// tag = QW da etiqueta 'cnt' do bloco; disponivel = bytes validos a partir de tag. true = bloco inteiro entendido.
// PX21 V80nt: o laco dos codigos separado do bloco: 'parar' = trecho embutido na lista (o leitor da VIF): no primeiro codigo fora
// do padrao, com os sublotes completos, para e devolve em *usados onde parou (o resto da lista segue normal).
inline bool lerCodigos(const uint8_t *tag, size_t a, size_t fim, std::vector<Sublote> &out, bool parar, size_t *usados);
inline bool lerBloco(const uint8_t *tag, size_t disponivel, std::vector<Sublote> &out) {
    out.clear();
    if (disponivel < 32u) return false;
    const uint32_t t0 = r32(tag);
    if ((t0 >> 16) != 0x1000u || r32(tag + 8) != 0x01000404u || r32(tag + 12) != 0x6C018000u) return false;
    const uint32_t qwc = t0 & 0xFFFFu;
    const size_t fim = 16u + size_t(qwc) * 16u;
    if (!qwc || fim > disponivel) return false;
    return lerCodigos(tag, 8u, fim, out, false, nullptr); // os codigos comecam na metade de cima da etiqueta
}
inline bool lerCodigos(const uint8_t *tag, size_t a, size_t fim, std::vector<Sublote> &out, bool parar, size_t *usados) {
    uint32_t cl = 4, wl = 4, modo = 0;
    Sublote s; bool temCab = false, temPos = false, temUv = false, temAtr = false;
    auto novo = [&] { s = Sublote(); temCab = temPos = temUv = temAtr = false; };
    while (a + 4u <= fim) {
        const uint32_t w = r32(tag + a); a += 4u;
        const uint32_t cmd = (w >> 24) & 0x7Fu, imm = w & 0xFFFFu, num = (w >> 16) & 0xFFu;
        if (cmd == 0x00u) continue;                                   // NOP
        if (cmd == 0x01u) { cl = imm & 0xFFu; wl = (imm >> 8) & 0xFFu; continue; } // STCYCL
        if (cmd == 0x05u) { modo = imm & 3u; continue; }               // STMOD
        if (cmd == 0x17u || cmd == 0x14u || cmd == 0x15u) {            // MSCNT / MSCAL / MSCALF: fim do sublote
            if (!(temCab && temPos && temUv && temAtr)) return false;
            s.mscal = cmd == 0x17u ? 0xFFFFFFFFu : imm * 8u;
            out.push_back(std::move(s)); novo();
            continue;
        }
        if (cmd < 0x60u || (cmd & 0x10u)) {                            // outro codigo, ou UNPACK com mascara
            if (parar && !out.empty() && !temCab && !temPos && !temUv && !temAtr) { *usados = a - 4u; return true; } // V80nt: fim do trecho
            return false;
        }
        const uint32_t vn = (cmd >> 2) & 3u, vl = cmd & 3u, n = num ? num : 256u, end = imm & 0x3FFu;
        const bool livre = parar && !out.empty() && !temCab && !temPos && !temUv && !temAtr; // V80nt: entre sublotes
        if (!(imm & 0x8000u)) { if (livre) { *usados = a - 4u; return true; } return false; } // sempre +TOPS
        const bool semSinal = (imm & 0x4000u) != 0u;
        if (livre && !(cmd == 0x6Cu && end == 0u && n == 1u && cl == 4u && wl == 4u)) { *usados = a - 4u; return true; } // V80nt: outra coisa
        if (cmd == 0x6Cu && end == 0u) {                               // cabecalho: V4-32 n=1, ciclo 4/4
            if (n != 1u || cl != 4u || wl != 4u || a + 16u > fim || temCab) return false;
            std::memcpy(s.cabecalho, tag + a, 16u); a += 16u; temCab = true; continue;
        }
        if (!temCab || cl != 3u || wl != 1u || end < 1u || end > 3u) return false;
        if (!s.vertices) { s.vertices = n; s.crus = px21gfx::reservaVertices().tirar(); s.crus.assign(size_t(n) * 48u, 0u); } // V80pf: buffer da reserva
        else if (s.vertices != n) return false;
        const uint32_t bitsComp = 32u >> vl, comps = vn + 1u;
        const size_t bytesVet = size_t(bitsComp / 8u) * comps, tam = (size_t(n) * bytesVet + 3u) & ~size_t(3);
        if (vl == 3u || a + tam > fim) return false;
        const uint8_t *d = tag + a;
        uint8_t *dst = s.crus.escrever() + size_t(end - 1u) * 16u;
        auto grava = [&](uint32_t v, uint32_t i, uint32_t campo) { std::memcpy(dst + size_t(i) * 48u + campo * 4u, &v, 4); };
        if (end == 1u) { // posicao
            if (temPos) return false;
            if (cmd == 0x68u && modo == 0u) { s.ofsPos = uint32_t(a); for (uint32_t i = 0; i < n; ++i) std::memcpy(dst + size_t(i) * 48u, d + size_t(i) * 12u, 12u); } // V80pk: ofsPos
            else if (cmd == 0x69u && modo == 1u && !semSinal) {
                s.posInteira = true;
                for (uint32_t i = 0; i < n; ++i) for (uint32_t c = 0; c < 3u; ++c) { int16_t v; std::memcpy(&v, d + size_t(i) * 6u + c * 2u, 2); grava(uint32_t(int32_t(v)), i, c); }
            } else return false;
            temPos = true;
        } else if (end == 2u) { // UV
            if (temUv || modo != 0u || semSinal) return false;
            if (cmd == 0x69u) { for (uint32_t i = 0; i < n; ++i) for (uint32_t c = 0; c < 3u; ++c) { int16_t v; std::memcpy(&v, d + size_t(i) * 6u + c * 2u, 2); grava(uint32_t(int32_t(v)), i, c); } }
            else if (cmd == 0x6Du) { for (uint32_t i = 0; i < n; ++i) for (uint32_t c = 0; c < 4u; ++c) { int16_t v; std::memcpy(&v, d + size_t(i) * 8u + c * 2u, 2); grava(uint32_t(int32_t(v)), i, c); } } // V80nf: V4-16 com sinal (preparo 0040)
            else if (cmd == 0x61u) { s.uvEscalar = true; for (uint32_t i = 0; i < n; ++i) { int16_t v; std::memcpy(&v, d + size_t(i) * 2u, 2); for (uint32_t c = 0; c < 3u; ++c) grava(uint32_t(int32_t(v)), i, c); } }
            else return false;
            temUv = true;
        } else { // atributo
            if (temAtr || modo != 0u) return false;
            if (cmd == 0x6Au && !semSinal) { s.ofsAtr = uint32_t(a); for (uint32_t i = 0; i < n; ++i) for (uint32_t c = 0; c < 3u; ++c) grava(uint32_t(int32_t(int8_t(d[size_t(i) * 3u + c]))), i, c); }
            else if (cmd == 0x6Au && semSinal) { s.atributoCor = true; for (uint32_t i = 0; i < n; ++i) for (uint32_t c = 0; c < 3u; ++c) grava(uint32_t(d[size_t(i) * 3u + c]), i, c); // V80nf: V3-8 sem sinal = cor RGB (preparo 0040)
                // PX21 V80se: a VIF do PS2 no UNPACK V3 tambem escreve o W, com o elemento SEGUINTE dos dados (o 1o byte do proximo
                // vertice). O W da cor e o alfa do vertice (shader da familia 5: alfa = W x fator). Antes ficava 0: com mistura (ABE)
                // o rastro amarelo do Bala de Canhao (Slash, cor 0x80808080) saia com alfa 0, invisivel. Ultimo vertice: o byte
                // logo depois dos dados se ainda estiver no bloco, senao o W do vertice anterior. PX21_V3_W_PROXIMO=0 volta ao 0.
                for (uint32_t i = 0; i < n; ++i) {
                    const size_t o = size_t(i) * 3u + 3u;
                    uint32_t w = 0;
                    if (a + o < fim) w = d[o];
                    else if (i) std::memcpy(&w, dst + size_t(i - 1u) * 48u + 12u, 4);
                    grava(w, i, 3u);
                } }
            else if (cmd == 0x6Eu && semSinal) { s.atributoCor = true; for (uint32_t i = 0; i < n; ++i) for (uint32_t c = 0; c < 4u; ++c) grava(uint32_t(d[size_t(i) * 4u + c]), i, c); }
            else if (cmd == 0x68u && !semSinal) { for (uint32_t i = 0; i < n; ++i) std::memcpy(dst + size_t(i) * 48u, d + size_t(i) * 12u, 12u); } // V80uk: ponto deslocado da refracao (3 numeros reais)
            else return false;
            temAtr = true;
        }
        a += tam;
    }
    if (parar && usados) *usados = a;
    return !out.empty() && !temCab && !temPos && !temUv && !temAtr; // nada pela metade no fim
}

} // namespace px21malha
