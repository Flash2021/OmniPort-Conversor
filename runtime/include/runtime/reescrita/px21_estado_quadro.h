// PX21 V80ne (item 8, parte 1: GS fora de verdade): ESTADO DO QUADRO DO LADO DO PC.
// O jogo (EE) diz o estado do desenho escrevendo registros na lista (A+D, PRE do GIFtag, PACKED TEX0/CLAMP, REGLIST). Hoje quem
// guarda isso e o GS nativo, e 6 leitores pegam um "retrato" dele (comandos de pacote, 2D direto, 2D do cenario, particulas,
// brilho, painel). Aqui fica uma TABELA PROPRIA com os mesmos campos, alimentada pelos mesmos pacotes do GIF, na mesma ordem,
// e pelas escritas de PRIM das marcas. Nesta parte so CONFERE: em cada retrato tirado do GS, o retrato desta tabela e comparado
// campo a campo (contas por leitor e por campo, as 8 primeiras diferencas mostradas). Na proxima, os leitores passam a usar esta
// tabela e o GS deixa de interpretar os registros.
// So C++17 + os tipos do GS (gs_frontend.h/gs_types.h: GSDebugSnapshot, GSContext...). Portavel.
#pragma once
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <atomic>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include "runtime/gs/gs_frontend.h"

namespace px21estadoquadro {

// PX21_ESTADO_QUADRO: 1 = so confere; 2 (V80nf) = os leitores usam o estado do PC (e continua conferindo contra o GS)

struct Tabela {
    std::recursive_mutex mx;
    GSDebugSnapshot s{};              // os mesmos campos do retrato do GS (so os de estado sao mantidos)
    GSPrimReg primReg{}, prmodeReg{}; // PRIM e PRMODE como escritos
    bool prmodecont = true;           // padrao do GS
    bool pabe = false; uint8_t fogR = 0, fogG = 0, fogB = 0; // V80nj: campos do estado do desenho fora do retrato
    uint64_t serial = 1;              // V80nj: muda a cada registro de estado (como o stateSerial do GS, em espaco proprio)
    uint64_t raw[0x64] = {}; bool visto[0x64] = {}; // V80nk: ultimo valor cru de cada registro (para sincronizar o GS numa reserva)
};
inline Tabela &t() { static Tabela x; return x; }

inline GSPrimReg decodificarPrim(uint64_t v) {
    GSPrimReg p{};
    p.type = static_cast<GSPrimType>(v & 0x7u);
    p.iip = ((v >> 3) & 1u) != 0u; p.tme = ((v >> 4) & 1u) != 0u; p.fge = ((v >> 5) & 1u) != 0u; p.abe = ((v >> 6) & 1u) != 0u;
    p.aa1 = ((v >> 7) & 1u) != 0u; p.fst = ((v >> 8) & 1u) != 0u; p.ctxt = ((v >> 9) & 1u) != 0u; p.fix = ((v >> 10) & 1u) != 0u;
    return p;
}

// um registro escrito pelo jogo (mesma leitura dos campos do GS; registros de vertice e de envio de dados nao mudam o estado)
inline void registro(uint8_t r, uint64_t v) {
    Tabela &T = t();
    std::lock_guard<std::recursive_mutex> lk(T.mx);
    GSDebugSnapshot &s = T.s;
    const int ci = (r & 1u) ? 1 : 0;
    ++T.serial; // V80nj
    if (r < 0x64u) { T.raw[r] = v; T.visto[r] = true; } // V80nk
    switch (r) {
    case 0x00: T.primReg = decodificarPrim(v); if (T.prmodecont) s.prim = T.primReg; else s.prim.type = T.primReg.type; break;
    case 0x06: case 0x07: {
        GSTex0Reg &x = s.ctx[ci].tex0;
        x.tbp0 = uint32_t(v & 0x3FFF); x.tbw = uint8_t((v >> 14) & 0x3F); x.psm = uint8_t((v >> 20) & 0x3F); x.tw = uint8_t((v >> 26) & 0xF);
        x.th = uint8_t((v >> 30) & 0xF); x.tcc = uint8_t((v >> 34) & 1); x.tfx = uint8_t((v >> 35) & 3); x.cbp = uint32_t((v >> 37) & 0x3FFF);
        x.cpsm = uint8_t((v >> 51) & 0xF); x.csm = uint8_t((v >> 55) & 1); x.csa = uint8_t((v >> 56) & 0x1F); x.cld = uint8_t((v >> 61) & 7);
        break; }
    case 0x08: case 0x09: s.ctx[ci].clamp = v; break;
    case 0x14: case 0x15: s.ctx[ci].tex1 = v; break;
    case 0x16: case 0x17: {
        GSTex0Reg &x = s.ctx[ci].tex0;
        x.psm = uint8_t((v >> 20) & 0x3F); x.cbp = uint32_t((v >> 37) & 0x3FFF); x.cpsm = uint8_t((v >> 51) & 0xF);
        x.csm = uint8_t((v >> 55) & 1); x.csa = uint8_t((v >> 56) & 0x1F); x.cld = uint8_t((v >> 61) & 7);
        break; }
    case 0x18: case 0x19: s.ctx[ci].xyoffset.ofx = uint16_t(v & 0xFFFF); s.ctx[ci].xyoffset.ofy = uint16_t((v >> 32) & 0xFFFF); break;
    case 0x1A: { const GSPrimType tp = s.prim.type; T.prmodecont = (v & 1) != 0; s.prim = T.prmodecont ? T.primReg : T.prmodeReg; s.prim.type = tp; break; }
    case 0x1B: T.prmodeReg = decodificarPrim(v); if (!T.prmodecont) { const GSPrimType tp = s.prim.type; s.prim = T.prmodeReg; s.prim.type = tp; } break;
    case 0x1C: s.texclut.cbw = uint8_t(v & 0x3F); s.texclut.cou = uint8_t((v >> 6) & 0x3F); s.texclut.cov = uint16_t((v >> 12) & 0x3FF); break;
    case 0x22: s.scanmsk = v; break;
    case 0x34: case 0x35: s.ctx[ci].miptbp1 = v; break;
    case 0x36: case 0x37: s.ctx[ci].miptbp2 = v; break;
    case 0x3B: s.texa.ta0 = uint8_t(v & 0xFF); s.texa.aem = ((v >> 15) & 1) != 0; s.texa.ta1 = uint8_t((v >> 32) & 0xFF); break;
    case 0x40: case 0x41: s.ctx[ci].scissor.x0 = uint16_t(v & 0x7FF); s.ctx[ci].scissor.x1 = uint16_t((v >> 16) & 0x7FF);
                          s.ctx[ci].scissor.y0 = uint16_t((v >> 32) & 0x7FF); s.ctx[ci].scissor.y1 = uint16_t((v >> 48) & 0x7FF); break;
    case 0x42: case 0x43: s.ctx[ci].alpha = v; break;
    case 0x44: s.dimx = v; break;
    case 0x45: s.dthe = v; break;
    case 0x46: s.colclamp = v; break;
    case 0x49: T.pabe = (v & 1u) != 0u; break; // V80nj
    case 0x50: s.bitbltbuf.sbp = uint32_t(v & 0x3FFF); s.bitbltbuf.sbw = uint8_t((v >> 16) & 0x3F); s.bitbltbuf.spsm = uint8_t((v >> 24) & 0x3F);
               s.bitbltbuf.dbp = uint32_t((v >> 32) & 0x3FFF); s.bitbltbuf.dbw = uint8_t((v >> 48) & 0x3F); s.bitbltbuf.dpsm = uint8_t((v >> 56) & 0x3F); break; // V80nk
    case 0x51: s.trxpos.ssax = uint16_t(v & 0x7FF); s.trxpos.ssay = uint16_t((v >> 16) & 0x7FF); s.trxpos.dsax = uint16_t((v >> 32) & 0x7FF);
               s.trxpos.dsay = uint16_t((v >> 48) & 0x7FF); s.trxpos.dir = uint8_t((v >> 59) & 3); break; // V80nk
    case 0x52: s.trxreg.rrw = uint16_t(v & 0xFFF); s.trxreg.rrh = uint16_t((v >> 32) & 0xFFF); break; // V80nk
    case 0x53: s.trxdir = uint32_t(v & 3); break; // V80nk
    case 0x3D: T.fogR = uint8_t(v & 0xFF); T.fogG = uint8_t((v >> 8) & 0xFF); T.fogB = uint8_t((v >> 16) & 0xFF); break; // V80nj
    case 0x47: s.ctx[0].test = v; break;
    case 0x48: s.ctx[1].test = v; break;
    case 0x4A: s.ctx[0].fba = v; break;
    case 0x4B: s.ctx[1].fba = v; break;
    case 0x4C: case 0x4D: s.ctx[ci].frame.fbp = uint32_t(v & 0x1FF); s.ctx[ci].frame.fbw = uint32_t((v >> 16) & 0x3F);
                          s.ctx[ci].frame.psm = uint8_t((v >> 24) & 0x3F); s.ctx[ci].frame.fbmsk = uint32_t(v >> 32); break;
    case 0x4E: case 0x4F: s.ctx[ci].zbuf.zbp = uint32_t(v & 0x1FF); s.ctx[ci].zbuf.psm = uint8_t(((v >> 24) & 0xF) | 0x30); s.ctx[ci].zbuf.zmask = ((v >> 32) & 1) != 0; break;
    default: break;
    }
}

// V80nf/V80uo: retrato para um leitor: os campos de estado sao os do PC (os de apresentacao, que nenhum leitor usa, ficam como vieram).
inline GSDebugSnapshot retrato(const GSDebugSnapshot &base, int /*leitor*/) {
    GSDebugSnapshot r = base;
    Tabela &T = t();
    std::lock_guard<std::recursive_mutex> lk(T.mx);
    r.ctx[0] = T.s.ctx[0]; r.ctx[1] = T.s.ctx[1]; r.prim = T.s.prim; r.texa = T.s.texa; r.texclut = T.s.texclut;
    r.scanmsk = T.s.scanmsk; r.dimx = T.s.dimx; r.dthe = T.s.dthe; r.colclamp = T.s.colclamp;
    return r;
}

} // namespace px21estadoquadro
