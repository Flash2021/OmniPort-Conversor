// PX21 V80uk (etapa 19, parte 4): FUNCOES RARAS DO JOGO sem lista. roteiros/gerar_direto.py le a funcao do jogo e troca cada escrita na
// lista por um valor com nome nesta classe (matrizes, estado, parte, posicao, vertice); no fim de cada bloco sai o pedido direto ao
// renderizador. Nada e gravado na lista e nada e lido dela. A funcao continua somando o cursor: ele volta ao lugar no fim de cada bloco,
// antes de cada chamada e na saida. PX21_FLUXO_NATIVO=0/2: as escritas originais (so para comparar).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_efeitos_diretos.h"
#include "runtime/reescrita/px21_luzes_diretas.h"
#include "runtime/reescrita/px21_sem_pausa.h"
namespace px21bloco {
using px21fluxo::r32; using px21fluxo::r64;
constexpr uint32_t kMaxReg = 24;
struct Zona {
    uint8_t *m; PS2Runtime *rt; const char *quem; uint32_t c, cur; bool on;
    px21pausa::SemPausa semPausa;              // o bloco nao pode ser cortado por outra thread do jogo
    uint64_t reg[kMaxReg] = {};                // valores dos registros do bloco de estado
    alignas(16) uint8_t mat[16][16] = {};      // vetores enviados para a malha (matrizes e luzes)
    uint32_t nMat = 0, etiq = 0, pos[3] = {}, cadeia = 0, cor0 = 0, cor1 = 0, programa = 0, familia = 5;
    Zona(uint8_t *mem, PS2Runtime *r, const char *q, uint32_t contexto = 0u) : m(mem), rt(r), quem(q), c((contexto ? contexto : px21fluxo::contextoGlobal(mem)) & 0x1FFFFFFu), cur(r32(mem, c + 0x60u)), on(px21fluxo::ligada(px21fluxo::kQuadro) && px21fluxo::modo() == 1) {
    }
    ~Zona() { fechar(); }
    void abrir() { c = px21fluxo::contextoGlobal(m) & 0x1FFFFFFu; cur = r32(m, c + 0x60u); }   // na volta de uma chamada
    void fechar() { if (on) px21partes::w32(m, c + 0x60u, cur); }                              // cursor de volta: a lista nao andou
    void vetor(uint32_t i, __m128i v) { if (i < 16u) _mm_store_si128(reinterpret_cast<__m128i *>(mat[i]), v); }
    // matrizes: n vetores a partir da posicao 'onde' da malha
    void matrizes(uint32_t onde, uint32_t de, uint32_t n, bool comPos) {
        fechar(); std::memcpy(px21cenario::estado().memVu.data() + (px21cenario::kTop + onde) * 16u, mat[de], n * 16u);
        px21partes::chamada().temRow = false; if (comPos) posicao();
    }
    void matrizesDe(uint32_t onde, uint32_t end, uint32_t n) { fechar(); std::memcpy(px21cenario::estado().memVu.data() + (px21cenario::kTop + onde) * 16u, m + (end & 0x1FFFFF0u), n * 16u); }
    void projecao() { // a camera usada pelas malhas seguintes
        fechar(); px21cenario::Estado &e = px21cenario::estado(); std::memcpy(e.P, mat[0], 64); e.temP = true;
    }
    void posicao() { fechar(); std::memcpy(px21partes::chamada().row, pos, 12); px21partes::chamada().temRow = true; }
    void programaVu(uint32_t end) { fechar(); familia = end == px21end::E_219B70 ? 7u : end == px21end::E_21C830 ? 8u : 5u; } // conjunto de efeitos das partes seguintes
    void parte() { // 'programa' = 0 continua o anterior
        fechar(); if (!px21fluxo::modo()) return;
        px21partes::Ponto P(m, c, px21fluxo::kQuadro); 
        if (familia != 5u) { px21luzes::parte(m, c, cadeia, programa, P.itens, familia); if (!P.itens.empty()) P.fim(); return; }
        P.parte(cadeia, cor0, cor1, (programa >> 24) == 0x15u || (programa >> 24) == 0x14u ? (programa & 0xFFFFu) | 0x15000000u : 0u); P.fim();
    }
    // ---- malha montada na hora (14C388): cada vertice do jogo = 3 reais, 1 marca e 3 cores (20 bytes) ----
    std::vector<px21malha::Sublote> soltos;
    void soltaInicio(uint32_t prog) { programa = prog; soltos.clear(); }
    void soltaLote(uint32_t n, uint32_t verts) {
        px21malha::Sublote s; s.vertices = n; s.atributoCor = true; s.crus.assign(size_t(n) * 48u, 0u);
        std::memcpy(s.cabecalho, m + (r32(m, px21end::E_255428) - 2u < 2u ? px21end::E_267E30 : px21end::E_267DA0), 16); // forma dos triangulos (duas prontas)
        const uint16_t k = uint16_t(n | 0x8000u); std::memcpy(s.cabecalho, &k, 2);
        for (uint32_t i = 0; i < n; ++i) {
            const uint8_t *v = m + ((verts + 20u * i) & 0x1FFFFFFu); uint8_t *d = s.crus.escrever() + 48u * i; std::memcpy(d, v, 12);
            const int32_t semDesenho = i >= 2u && r32(v, 12u) == 0u ? -32768 : 0; std::memcpy(d + 24, &semDesenho, 4);
            const uint32_t cor[4] = {v[16], v[17], v[18], i + 1u < n ? v[36] : 0u}; std::memcpy(d + 32, cor, 16);
        }
        soltos.push_back(std::move(s));
    }
    void soltaFim() { cor0 = 0x80808080u; cor1 = 0x80000000u; if (soltos.empty()) { fechar(); return; } px21cenario::malhaSolta() = &soltos; parte(); px21cenario::malhaSolta() = nullptr; soltos.clear(); }
    // ---- estado e formas lisas ou com textura (retangulo, linha, triangulo) ----
    struct Ver { uint32_t x = 0, y = 0, z = 0, rgba = 0; float s = 0, t = 0, q = 1; bool uv = false; };
    uint32_t prim = 0, rgba = 0x80808080u, nv = 0; uint32_t vw[256] = {}; float sAt = 0, tAt = 0, qAt = 1.0f; bool uvAt = false; Ver fila[3];
    static float real(uint32_t v) { float f; std::memcpy(&f, &v, 4); return f; }
    void estado(std::initializer_list<uint32_t> regs) {
        fechar(); px21partes::Ponto P(m, c, px21fluxo::kQuadro); uint32_t i = 0;
        for (uint32_t r : regs) { const uint64_t v = reg[i++]; if (!valor(P, r, v)) P.itens.push_back({false, uint8_t(r), v}); }
        if (!P.itens.empty()) P.fim();
    }
    bool valor(px21partes::Ponto &P, uint32_t r, uint64_t v) { // registros que formam desenho; o resto e estado
        const uint32_t a = uint32_t(v), b = uint32_t(v >> 32);
        switch (r) {
        case 0x00: prim = a & 0x7FFu; nv = 0; return true;
        case 0x01: rgba = a; qAt = real(b); return true;
        case 0x02: sAt = real(a); tAt = real(b); uvAt = false; return true;
        case 0x03: sAt = float(a & 0x3FFFu) / 16.0f; tAt = float((a >> 16) & 0x3FFFu) / 16.0f; uvAt = true; return true;
        case 0x05: vertice(P, a & 0xFFFFu, a >> 16, b, true); return true;
        case 0x0D: vertice(P, a & 0xFFFFu, a >> 16, b, false); return true; // sem desenhar
        default: return false;
        }
    }
    // n vertices no formato do jogo; regs = o que cada um traz. flg 0: 4 palavras por valor; 1: 2 palavras
    void vertices(uint32_t pr, uint32_t n, uint32_t flg, std::initializer_list<uint32_t> regs) {
        const uint32_t guardado = r32(m, c + 0x60u); fechar();
        if ((pr & 0x7FFu) != prim) { prim = pr & 0x7FFu; nv = 0; }
        px21partes::Ponto P(m, c, px21fluxo::kQuadro); const uint32_t *w = vw;
        for (uint32_t k = 0; k < n; ++k) for (uint32_t r : regs) {
            if (flg) { valor(P, r, uint64_t(w[0]) | (uint64_t(w[1]) << 32)); w += 2; continue; }
            switch (r) {
            case 0x1: rgba = (w[0] & 0xFFu) | ((w[1] & 0xFFu) << 8) | ((w[2] & 0xFFu) << 16) | ((w[3] & 0xFFu) << 24); break;
            case 0x2: sAt = real(w[0]); tAt = real(w[1]); qAt = real(w[2]); uvAt = false; break;
            case 0x3: sAt = float(w[0] & 0x3FFFu) / 16.0f; tAt = float(w[1] & 0x3FFFu) / 16.0f; uvAt = true; break;
            case 0x5: vertice(P, w[0] & 0xFFFFu, w[1] & 0xFFFFu, w[2], !(w[3] & 0x8000u)); break;
            case 0xE: valor(P, w[2] & 0xFFu, uint64_t(w[0]) | (uint64_t(w[1]) << 32)); break;
            default: break;
            }
            w += 4;
        }
        if (!P.itens.empty()) P.fim();
        px21partes::w32(m, c + 0x60u, guardado); // no meio de um bloco o jogo ainda usa o cursor dele
    }
    void vertice(px21partes::Ponto &P, uint32_t x, uint32_t y, uint32_t z, bool desenha) {
        const uint32_t tipo = prim & 7u; Ver v; v.x = x; v.y = y; v.z = z; v.rgba = rgba; v.s = sAt; v.t = tAt; v.q = qAt; v.uv = uvAt;
        static const uint32_t precisa[8] = {1, 2, 2, 3, 3, 3, 2, 0}; const uint32_t n = precisa[tipo]; if (!n) return;
        if (nv == n) { if (tipo == 5u) fila[1] = fila[2]; else for (uint32_t k = 1; k < n; ++k) fila[k - 1u] = fila[k]; --nv; }
        fila[nv++] = v; if (nv < n) return;
        if (desenha) forma(P, tipo);
        if (tipo == 1u || tipo == 3u || tipo == 6u || tipo == 0u) nv = 0; // formas soltas; as tiras continuam
    }
    void forma(px21partes::Ponto &P, uint32_t tipo) {
        Ver q4[4]; const Ver &ul = fila[nv - 1u];
        if (tipo == 6u) for (int k = 0; k < 4; ++k) { q4[k] = ul; q4[k].x = fila[k >> 1].x; q4[k].y = fila[k & 1].y; q4[k].s = fila[k >> 1].s; q4[k].t = fila[k & 1].t; }
        else if (tipo >= 3u) { q4[0] = fila[0]; q4[1] = fila[1]; q4[2] = q4[3] = fila[2]; }
        else { // linha e ponto: 1 pixel do jogo de largura
            const Ver &a = fila[0], &b = ul; const int dx = int(b.x) - int(a.x), dy = int(b.y) - int(a.y); const bool deitada = std::abs(dx) >= std::abs(dy);
            for (int k = 0; k < 4; ++k) { q4[k] = (k & 2) ? b : a; uint32_t &e = deitada ? q4[k].y : q4[k].x; e = (k & 1) ? e + 8u : (e >= 8u ? e - 8u : 0u); }
            if (tipo == 0u) { q4[0].x = q4[1].x = a.x >= 8u ? a.x - 8u : 0u; q4[2].x = q4[3].x = a.x + 8u; }
        }
        px21fluxo::Item i; i.forma = px21partes::retangulo(m, rt, prim, ul.rgba, 0, 0, 0, 0);
        auto D = std::static_pointer_cast<px21cen2d::Desenho>(i.forma); D->doEstado = true; D->zi = ul.z;
        for (int k = 0; k < 4; ++k) { D->x[k] = q4[k].x; D->y[k] = q4[k].y; }
        if (prim & 0x10u) {
            std::vector<px21render::Familia5Lote> l(1); px21partes::texturaDosLotes(m, c, l);
            if (!l[0].texEe) { px21efeitos::raro(quem); return; }
            D->tex = *l[0].texEe; const float lw = float(1u << std::min<uint32_t>(uint32_t(D->tex.tex0 >> 26) & 15u, 10u)), lh = float(1u << std::min<uint32_t>(uint32_t(D->tex.tex0 >> 30) & 15u, 10u));
            for (int k = 0; k < 4; ++k) { const bool u = q4[k].uv; D->s[k] = u ? q4[k].s / lw : q4[k].s; D->t[k] = u ? q4[k].t / lh : q4[k].t; D->q[k] = u ? 1.0f : q4[k].q; }
        }
        P.itens.push_back(std::move(i)); 
    }
};
} // namespace px21bloco
