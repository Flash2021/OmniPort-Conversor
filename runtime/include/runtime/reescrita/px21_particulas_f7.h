// PX21 V80ie (etapa 5f, item 6, parte D): PARTICULAS DA FAMILIA 7 (rotina 0x2870 da VU1; a entrada 0x2a20 e so um desvio
// para a 0x2870 e a 0x2a30 carrega a matriz) feitas no PC, sem VU1.
//
// O que a rotina faz (desmontada de vu1_gerador/microprogramas.json, conferida bit a bit com as amostras do jogo em
// ~/Ben10Recomp/amostras_f7: 6 amostras, 92 vertices, 0 diferencas):
//   cabecalho (TOP+0): x = largura de um quadro da animacao em S (su), y = numero de particulas (inteiro),
//                      z = centro da tela no GS (2048), w = metade da faixa de recorte (640)
//   TOP+1: GIFtag (TRISTRIP+TME+ABE, NLOOP n, regs ST,RGBAQ,XYZF2,ST,XYZF2,ST,XYZF2,ST,XYZF2)
//   por particula (9 QW a partir de TOP+2): +1 RGBAQ (do EE, fica), +2 posicao xyz e tamanho w, +3 x = quadro (inteiro),
//                      y = seno, z = cosseno do giro. O resto e escrito pela rotina.
//   matriz (vf1..vf4) e escala do tamanho (vf5.xy): carregadas pela 0x2a30 (TOP+0..3 e TOP+4.xy) num trabalho anterior.
// Conta (com float32 em direcao a zero, como o jogo):
//   P = M * (pos,1); Q = 1/P.w; c = P.xyz*Q; s = escala*tamanho*Q; A = (cos*sx, -sen*sy); B = (sen*sx, cos*sy)
//   v0 = c-A+B, v1 = c+A+B, v2 = c-A-B, v3 = c+A-B (tira de 4), XY e Z em FTOI4 (1/16 de pixel)
//   ST: v0 (s0,1) v1 (s0+su,1) v2 (s0,0) v3 (s0+su,0) com s0 = quadro*su, Q do ST = 1
//   recorte: (c.x-2048, c.y-2048, 640-P.w) fora de +-640 (sem o -z) -> particula inteira descartada (ADC nos 4)
// Ligacao (V80ie, PX21_PARTICULAS_F7=1, padrao desligado): no inicio do trabalho da VU1 (GeometryProcessor), a rotina NAO
// roda: as particulas sao calculadas aqui, o pacote exato que a VU1 mandaria e guardado num lote e so uma MARCA vai para a
// fila do GIF (PATH1, mesma posicao). No GS (gs_frontend), a marca desenha o lote pela placa (desenharNaPlaca, com o
// estado do GS daquele ponto e a textura do EE) ou, se recusar, manda o pacote exato (o mesmo da VU1) ao caminho antigo.
#pragma once
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace px21particulas {

// float32 em direcao a zero (o jogo roda com MXCSR RZ; conferido com as amostras)
inline float fz(double x) {
    float y = float(x);
    if (std::fabs(double(y)) > std::fabs(x)) {
        uint32_t b; std::memcpy(&b, &y, 4); --b; std::memcpy(&y, &b, 4);
    }
    return y;
}
inline int32_t ftoi4(float x) { return int32_t(std::trunc(double(x) * 16.0)); }

struct Matriz {
    float c[4][4] = {};   // colunas vf1..vf4 (x,y,z,w)
    float escala[2] = {}; // vf5.xy
};

struct Vertice { int32_t x16, y16, z16; float s, t; uint8_t r, g, b, a; };
struct Particula { Vertice v[4]; bool descartada; };

// slot: 9 QW da particula (como o EE deixou na memoria do trabalho); su/cz/cw do cabecalho
inline Particula gerar(const Matriz &M, float su, float cz, float cw, const uint8_t *slot) {
    float pos[4], sc[4]; int32_t quadro; uint32_t cor[4];
    std::memcpy(cor, slot + 16, 16);
    std::memcpy(pos, slot + 32, 16);
    std::memcpy(sc, slot + 48, 16);
    std::memcpy(&quadro, slot + 48, 4);
    float P[4];
    for (int i = 0; i < 4; ++i)
        P[i] = fz(double(fz(double(fz(double(fz(double(M.c[0][i]) * pos[0])) + fz(double(M.c[1][i]) * pos[1]))) +
                              fz(double(M.c[2][i]) * pos[2]))) + double(M.c[3][i]));
    const float Q = fz(1.0 / double(P[3]));
    const float cx = fz(double(P[0]) * Q), cy = fz(double(P[1]) * Q), czv = fz(double(P[2]) * Q);
    const float sx = fz(double(fz(double(M.escala[0]) * pos[3])) * Q), sy = fz(double(fz(double(M.escala[1]) * pos[3])) * Q);
    const float sen = sc[1], cs = sc[2];
    const float Ax = fz(double(cs) * sx), Ay = fz(double(-sen) * sy), Bx = fz(double(sen) * sx), By = fz(double(cs) * sy);
    const float x0 = fz(double(cx) - cz), y0 = fz(double(cy) - cz), z0 = fz(double(cw) - P[3]);
    Particula p;
    p.descartada = x0 > cw || x0 < -cw || y0 > cw || y0 < -cw || z0 > cw;
    const float s0 = fz(double(quadro) * su), s1 = fz(double(s0) + su);
    const float vx[4] = {fz(double(fz(double(cx) - Ax)) + Bx), fz(double(fz(double(cx) + Ax)) + Bx),
                         fz(double(fz(double(cx) - Ax)) - Bx), fz(double(fz(double(cx) + Ax)) - Bx)};
    const float vy[4] = {fz(double(fz(double(cy) - Ay)) + By), fz(double(fz(double(cy) + Ay)) + By),
                         fz(double(fz(double(cy) - Ay)) - By), fz(double(fz(double(cy) + Ay)) - By)};
    const float ss[4] = {s0, s1, s0, s1}, tt[4] = {1.0f, 1.0f, 0.0f, 0.0f};
    for (int j = 0; j < 4; ++j) {
        Vertice &v = p.v[j];
        v.x16 = ftoi4(vx[j]); v.y16 = ftoi4(vy[j]); v.z16 = ftoi4(czv);
        v.s = ss[j]; v.t = tt[j];
        v.r = uint8_t(cor[0]); v.g = uint8_t(cor[1]); v.b = uint8_t(cor[2]); v.a = uint8_t(cor[3]);
    }
    return p;
}

// ---- V80ie: ligacao ----
inline bool ligado() { return true; } // V80uw: sempre (valor do jogo)
struct Lote {
    uint64_t tagLo = 0;                  // GIFtag do EE (PRE: PRIM nos bits 47..57)
    std::vector<Particula> ps;
    std::vector<uint8_t> pacote;         // pacote EXATO que a VU1 mandaria (GIFtag + 9 QW por particula)
};
struct Estatisticas { std::atomic<uint64_t> particulas{0}, descartadas{0}, naPlaca{0}, pacote{0}, semTextura{0}, foraFormato{0}; }; // V80jj: porCampos
inline Estatisticas &stats() { static Estatisticas s; return s; }
struct Fila { std::mutex mx; std::unordered_map<uint32_t, Lote> lotes; uint32_t proximo = 1; };
inline Fila &fila() { static Fila f; return f; }
inline uint32_t guardar(Lote &&l) {
    Fila &f = fila();
    std::lock_guard<std::mutex> lk(f.mx);
    const uint32_t n = f.proximo;
    f.proximo = (f.proximo + 1u) & 0x3FFFFFFFu; if (!f.proximo) f.proximo = 1u;
    if (f.lotes.size() >= 4096u) // marca perdida (lista nao mandada): esquece os velhos
        for (auto it = f.lotes.begin(); it != f.lotes.end();) { if (((n - it->first) & 0x3FFFFFFFu) > 2048u) it = f.lotes.erase(it); else ++it; }
    f.lotes[n] = std::move(l);
    return n;
}
inline bool retirar(uint32_t n, Lote &out) {
    Fila &f = fila();
    std::lock_guard<std::mutex> lk(f.mx);
    auto it = f.lotes.find(n);
    if (it == f.lotes.end()) return false;
    out = std::move(it->second); f.lotes.erase(it);
    return true;
}
// Marca na fila do GIF: GIFtag NLOOP 0, EOP, FLG 3 (vazio para quem nao conhece), numero nos bits 16..45, "BNPX21Q7"
// Trabalho inteiro da rotina 0x2870 a partir da memoria da VU1 (16 KiB) e do TOP. Falso = fora do formato (a VU1 roda).
// vazio=true: 0 particulas (a rotina so termina, sem XGKICK).
inline bool trabalho(const uint8_t *mem, uint32_t bytes, uint32_t top, const Matriz &M, Lote &L, bool &vazio) {
    vazio = false;
    if (top >= 1024u || uint64_t(top) * 16u + 32u > bytes) return false;
    float h[4]; uint32_t hi[4];
    std::memcpy(h, mem + top * 16u, 16); std::memcpy(hi, mem + top * 16u, 16);
    const uint32_t n = hi[1] & 0xFFFFu; // ILW: 16 bits
    if (!n) { vazio = true; return true; }
    // V80jd: na VU1 o endereco da memoria de dados da a volta (mascara 0x3FF): lote grande no buffer de cima (TOP 477 com 61+
    // particulas) continua no comeco da memoria. Antes era recusado e ia pela VU1 + caminho antigo (censo V80hf: milhares de
    // primitivas f7/2870 e f7/2a20 lendo textura da VRAM imitada). So nao cabe se o lote for maior que a memoria inteira.
    if (bytes < 16384u || 2u + 9u * uint64_t(n) > 1024u) return false;
    auto qw = [&](uint32_t q) { return mem + (q & 1023u) * 16u; };
    std::memcpy(&L.tagLo, qw(top + 1u), 8);
    L.ps.clear(); L.ps.reserve(n);
    L.pacote.assign(16u + 144u * size_t(n), 0u);
    std::memcpy(L.pacote.data(), qw(top + 1u), 16); // GIFtag como o EE deixou (a VU1 manda de vi2+1)
    uint8_t slotV80jd[144];
    for (uint32_t k = 0; k < n; ++k) {
        for (uint32_t j = 0; j < 9u; ++j) std::memcpy(slotV80jd + j * 16u, qw(top + 2u + 9u * k + j), 16); // V80jd: com a volta
        const uint8_t *slot = slotV80jd;
        const Particula p = gerar(M, h[0], h[2], h[3], slot);
        uint8_t *o = L.pacote.data() + 16u + 144u * k;
        const float um = 1.0f, zero = 0.0f;
        auto st = [&](uint32_t q, float s, float t, float w) { std::memcpy(o + q * 16u, &s, 4); std::memcpy(o + q * 16u + 4u, &t, 4);
                                                              std::memcpy(o + q * 16u + 8u, &um, 4); std::memcpy(o + q * 16u + 12u, &w, 4); };
        auto xyz = [&](uint32_t q, const Vertice &v, uint32_t w) { std::memcpy(o + q * 16u, &v.x16, 4); std::memcpy(o + q * 16u + 4u, &v.y16, 4);
                                                                  std::memcpy(o + q * 16u + 8u, &v.z16, 4); std::memcpy(o + q * 16u + 12u, &w, 4); };
        const uint32_t adc = p.descartada ? 0xFFFFFFFFu : 0u;
        st(0, p.v[0].s, 1.0f, um);  std::memcpy(o + 16u, slot + 16u, 16); xyz(2, p.v[0], 0xFFFFFFFFu);
        st(3, p.v[1].s, 1.0f, zero); xyz(4, p.v[1], 0xFFFFFFFFu);
        st(5, p.v[2].s, 0.0f, um);  xyz(6, p.v[2], adc);
        st(7, p.v[3].s, 0.0f, zero); xyz(8, p.v[3], adc);
        L.ps.push_back(p);
    }
    return true;
}
// Desenho pela placa (definido em ps2_memory.cpp, que ja tem o leitor de pacotes): estado do GS do ponto da marca,
// textura do EE. Falso = recusado (o chamador manda o pacote exato).
bool desenharNaPlaca(const Lote &L);

} // namespace px21particulas
