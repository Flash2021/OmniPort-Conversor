// PX21 V80fb (etapa 5b): 2D (HUD e menus) DIRETO DO EE, pela regra 0 do PLANO (tudo direto do EE, como um jogo de PC).
//
// sub_001059A0 (lista de elementos de tela) e substituida por esta funcao nativa quando PX21_2D_DIRETO=1 (com o quadro
// nativo, PX21_QUADRO_NATIVO=1). Em vez de escrever na lista de DMA os pacotes do GS (e o envio de cada textura pelo
// gerenciador de VRAM do jogo, sub_00199A68), ela:
//   1. le os elementos e os objetos de textura direto da RAM do EE (formato levantado pela V80ew, CONTINUIDADE 64.184);
//   2. monta UM comando: texturas pela chave FNV dos bytes (enviadas a placa uma vez, px21_texturas_chave.h), elementos em
//      lote com o mesmo shader e a mesma mistura do GS (px21_desenho_2d.h);
//   3. grava na lista so a marca de posicao (px21_quadro_nativo.h), para o 2D sair na ordem do jogo (depois do 3D);
//   4. grava um bloco minimo com o estado final que a funcao original deixaria no GS (SCISSOR_1, ALPHA_1, CLAMP_1, PRIM),
//      porque os trechos ainda nao migrados da lista podem depender dele (transicao; sai quando nada mais usar o GS).
// Nao chama o gerenciador de VRAM do jogo: o estado dele (residencia, LRU) fica como estava, e quem ainda usa o GS sobe a
// textura normalmente.
// Seguranca: aceita so o formato visto nos testes (356 elementos: GIFtag 00000005252d2d21_942e400000008001, objeto de
// textura vtbl 0x236780, sem retorno de chamada +0x48). Qualquer coisa diferente -> a funcao original roda inteira.
// Coletor de texturas: o comando registra cada textura e paleta com a MESMA chave (FNV-1a dos bytes enviados) no
// texturas.tsv (V70) e no paletas_registro.tsv (V80bi).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/PX21_ee_cvt_v1.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <array>
#include "runtime/reescrita/px21_icones.h"
#include "runtime/reescrita/px21_icones_tela.h" // V80xa
#include "runtime/reescrita/px21_2d_larga.h" // PX21 V80wo
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_sem_pausa.h" // V80uh
#include "runtime/reescrita/px21_menu.h" // V80rn
#include "runtime/reescrita/px21_fluxo_nativo.h" // V80tu
#include <algorithm>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "ps2_runtime.h"
#include "ps2_recompiled_functions.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/reescrita/px21_estado_quadro.h" // V80ne
#include "runtime/gs/ps2_gs_memory.h"
#include "runtime/reescrita/px21_desenho_2d.h"
#include "runtime/reescrita/px21_hash_rapido.h"
#include "runtime/reescrita/px21_quadro_nativo.h"
#include "runtime/reescrita/px21_texturas_chave.h"
#include "runtime/reescrita/px21_textura_direta.h"


// gs_frontend.cpp (V80fb): registra no texturas.tsv (V70) uma transferencia feita pelo caminho direto (thread de desenho).
// PX21 V80lb: px21RegistrarEnvioV70 (coletor) removido: coleta de texturas completa

namespace px21dois {

constexpr uint32_t kRam = (32u << 20) - 1u;
constexpr uint32_t kVtblTextura = px21end::E_236780;
// V80gz: segunda classe de textura (criada na sub_0019BAD0 junto com a de cima; envio 0x199f38). Mesmos campos, mas
// +0x40 aponta para uma cadeia de DMA propria (o envio faz CALL nela) em vez do bloco unico [VIF][GIFtag IMAGE][dados].
constexpr uint32_t kVtblTexturaCadeia = px21end::E_236748;
// V80ha: terceira classe: textura com niveis de mip (envio 0x19a630; vtbl em 0x2366d0). Campos: +0x18 TEX1, +0x20 TEX0,
// +0x28/+0x30 MIPTBP1/2, +0x14 objeto da paleta (nao +0x28), +0x38 numero de niveis, +0x3C tabela de niveis (0x18 bytes
// cada: +0 BITBLTBUF, +8 TRXREG, +0x10 endereco do bloco [VIF][GIFtag IMAGE][dados], +0x14 QWC, +0x16 tamanho na VRAM).
// Nivel 0 = imagem base (o unico que o desenho usa aqui).
constexpr uint32_t kVtblTexturaMip = px21end::E_2366D0;
// V80hb: quarta classe: imagem feita na placa (envio 0x19DA50; vtbl em 0x236628). O objeto nao tem imagem na RAM: +0x4 tipo
// (0..6, tabela de saltos em 0x248b90), +0x8 TBP/base, +0xC formato (0x3A = profundidade Z16S), +0x10 paleta (tipos que leem
// a tela como 8 bits). Zera contexto+0x2C. Textura certa = a imagem que a placa ja desenhou (alvo), nao a RAM.
constexpr uint32_t kVtblTexturaAlvo = px21end::E_236628;
constexpr uint64_t kTagLo = 0x942e400000008001ull, kTagHi = 0x00000005252d2d21ull;

inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline uint64_t r64(const uint8_t *m, uint32_t a) { uint64_t v; std::memcpy(&v, m + (a & kRam & ~7u), 8); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }
inline void w64(uint8_t *m, uint32_t a, uint64_t v) { std::memcpy(m + (a & kRam & ~7u), &v, 8); }
// V80ha: onde ficam BITBLTBUF/TRXREG/imagem e a paleta em cada classe
struct CamposTextura { uint32_t bitbltbuf, trxreg, ender, qwc, pal; bool ok; };
inline CamposTextura camposTextura(const uint8_t *m, uint32_t obj, uint32_t vt) {
    if (vt == kVtblTexturaMip) {
        const uint32_t tab = r32(m, obj + 0x3Cu) & kRam & ~7u;
        const uint32_t niveis = r32(m, obj + 0x38u) & 0xFFFFu;
        if (!tab || !niveis) return {0, 0, 0, 0, 0, false};
        return {tab, tab + 8u, tab + 0x10u, tab + 0x14u, obj + 0x14u, true};
    }
    return {obj + 0x30u, obj + 0x38u, obj + 0x40u, obj + 0x44u, obj + 0x28u, true};
}

// PX21_2D_DIRETO=1 liga; =2 (V80fe, diagnostico) alterna direto/original a cada ~33 ms, para a mesma rajada de fotos
// mostrar os dois caminhos.
inline int modo() { return 1; } // V80uw: 2D direto sempre (valor do jogo; o 2 era diagnostico)

struct Estatisticas {
    std::atomic<uint64_t> diretas{0}, original{0}, texturasNovas{0}, texturasReaproveitadas{0};
     // V80fg: elementos com cantos recalculados pela sub_00106170 no direto
       // V80fh: usos de textura HD do preset (V76)
    std::atomic<uint64_t> copias{0}; // V80fd: bytes copiados no EE; conteudo que mudou antes do desenho
    std::atomic<uint64_t> motivo[8]{};
    std::atomic<uint64_t> imgVif{0}; // V80ha: por que a imagem nao foi lida
     // V80hb: imagem sem endereco recuperada da ultima leitura do objeto
    std::atomic<uint64_t> imgSemEndComum{0}, imgSemEndCadeia{0}, imgSemEndMip{0}; // V80hc: semEndereco por classe
};
inline Estatisticas &stats() { static Estatisticas s; return s; }
inline const char *nomeMotivo(int i) {
    static const char *n[8] = {"retornoDeChamada", "tag", "semTextura", "classe", "imagem", "paleta", "formato", "muitos"};
    return n[i & 7];
}

// Imagem dentro de um objeto (textura ou paleta): [QW de codigos do VIF ... DIRECT n][GIFtag IMAGE][dados].
inline bool imagemDoObjeto(const uint8_t *m, uint32_t endereco, uint32_t qwc, uint32_t bytesEsperados, uint32_t &dados) {
    if (!endereco || qwc < 3u) return false;
    const uint32_t direct = r32(m, endereco + 12u);
    if ((direct >> 24) != 0x50u || (direct & 0xFFFFu) != qwc - 1u) return false;
    const uint64_t tag = r64(m, endereco + 16u);
    const uint32_t nloop = uint32_t(tag & 0x7FFFu), flg = uint32_t((tag >> 58) & 3u);
    if (flg != 2u || nloop != qwc - 2u) return false;
    if (uint64_t(nloop) * 16u < bytesEsperados) return false;
    dados = endereco + 32u;
    return true;
}

// V80gz: imagem fora de um bloco unico. Trechos = pedacos da RAM em ordem (endereco, bytes); kVazio = bytes zero
// virtuais (alinhamento das 2 palavras altas da etiqueta de DMA, que a VIF le como as palavras 2 e 3 de um QW).
struct Trechos {
    static constexpr uint32_t kVazio = 0xFFFFFFFFu;
    std::vector<std::pair<uint32_t, uint32_t>> r;
    uint64_t total = 0;
    void add(uint32_t a, uint32_t n) {
        if (!n) return;
        if (!r.empty() && a != kVazio && r.back().first != kVazio && r.back().first + r.back().second == a) r.back().second += n;
        else r.push_back({a, n});
        total += n;
    }
};
struct LeitorTrechos {
    const uint8_t *m; const Trechos &T;
    size_t i = 0; uint32_t off = 0; uint64_t pos = 0;
    bool fim() const { return i >= T.r.size(); }
    void avancar(uint64_t n, Trechos *saida) {
        while (n && i < T.r.size()) {
            const uint32_t resta = T.r[i].second - off, k = n < resta ? uint32_t(n) : resta;
            if (saida) saida->add(T.r[i].first == Trechos::kVazio ? Trechos::kVazio : T.r[i].first + off, k);
            off += k; n -= k; pos += k;
            if (off == T.r[i].second) { ++i; off = 0; }
        }
    }
    bool palavra(uint32_t &w) {
        if (fim() || T.r[i].second - off < 4u) return false;
        w = T.r[i].first == Trechos::kVazio ? 0u : r32(m, T.r[i].first + off);
        avancar(4, nullptr);
        return true;
    }
    bool tag(uint64_t &lo) { // GIFtag: 16 bytes no mesmo trecho
        if (fim() || T.r[i].first == Trechos::kVazio || T.r[i].second - off < 16u) return false;
        lo = r64(m, T.r[i].first + off);
        avancar(16, nullptr);
        return true;
    }
};
// Fluxo da VIF de uma cadeia de DMA (cnt/next/ref/refs/refe/call/ret/end), sem copiar: so os trechos.
inline bool vifDaCadeia(const uint8_t *m, uint32_t endereco, Trechos &vif, uint64_t limite) {
    uint32_t pilha[4]; int sp = 0;
    uint32_t t = endereco & kRam & ~15u;
    for (int k = 0; k < 1024 && t; ++k) {
        const uint32_t lo = r32(m, t), hi = r32(m, t + 4u), qwc = lo & 0xFFFFu, id = (lo >> 28) & 7u, a = hi & kRam & ~15u;
        vif.add(Trechos::kVazio, 8u); vif.add(t + 8u, 8u);
        if (vif.total + uint64_t(qwc) * 16u > limite) return false;
        switch (id) {
        case 0: vif.add(a, qwc * 16u); return true;                                   // refe
        case 1: vif.add(t + 16u, qwc * 16u); t = t + 16u + qwc * 16u; break;          // cnt
        case 2: vif.add(t + 16u, qwc * 16u); t = a; break;                            // next
        case 3: case 4: vif.add(a, qwc * 16u); t += 16u; break;                       // ref / refs
        case 5: vif.add(t + 16u, qwc * 16u); if (sp >= 4) return false; pilha[sp++] = t + 16u + qwc * 16u; t = a; break; // call
        case 6: vif.add(t + 16u, qwc * 16u); if (!sp) return true; t = pilha[--sp]; break;                             // ret
        default: vif.add(t + 16u, qwc * 16u); return true;                            // end
        }
    }
    return false;
}
// Dados dos DIRECT/DIRECTHL do fluxo da VIF (o GIF), em trechos. UNPACK/MPG: nao e textura -> falha.
inline bool gifDoVif(const uint8_t *m, const Trechos &vif, Trechos &gif) {
    LeitorTrechos L{m, vif};
    uint32_t c;
    while (L.palavra(c)) {
        const uint32_t cmd = (c >> 24) & 0x7Fu;
        if (cmd == 0x50u || cmd == 0x51u) {
            uint32_t n = c & 0xFFFFu; if (!n) n = 65536u;
            while ((L.pos & 15u) && L.palavra(c)) {}
            L.avancar(uint64_t(n) * 16u, &gif);
        } else if (cmd == 0x20u) { L.avancar(4, nullptr); }
        else if (cmd == 0x30u || cmd == 0x31u) { L.avancar(16, nullptr); }
        else if (cmd >= 0x60u || cmd == 0x4Au) return false;
    }
    return gif.total != 0;
}
// Dados da 1a transferencia IMAGE do GIF (para no A+D seguinte, ex.: proximo nivel de mip). Corta em 'bytes'.
inline bool imagemDoGif(const uint8_t *m, const Trechos &gif, uint32_t bytes, Trechos &img) {
    LeitorTrechos G{m, gif};
    bool comecou = false;
    uint64_t lo;
    while (img.total < bytes && G.tag(lo)) {
        const uint32_t nloop = uint32_t(lo & 0x7FFFu), flg = uint32_t((lo >> 58) & 3u);
        uint32_t nreg = uint32_t((lo >> 60) & 0xFu); if (!nreg) nreg = 16u;
        if (flg == 2u) { G.avancar(uint64_t(nloop) * 16u, &img); comecou = true; continue; }
        if (comecou && nloop) break;
        G.avancar(flg == 0u ? uint64_t(nloop) * nreg * 16u : ((uint64_t(nloop) * nreg * 8u + 15u) & ~15ull), nullptr);
    }
    if (img.total < bytes) return false;
    Trechos corte; uint64_t falta = bytes;
    for (auto &p : img.r) { const uint32_t k = uint32_t(std::min<uint64_t>(falta, p.second)); corte.add(p.first, k); falta -= k; if (!falta) break; }
    img = corte;
    for (auto &p : img.r) if (p.first == Trechos::kVazio) return false;
    return true;
}

struct Textura {
    uint32_t obj = 0;
    uint64_t tex0 = 0, tex1 = 0, bitbltbuf = 0, trxreg = 0;
    uint32_t dados = 0, bytes = 0, w = 0, h = 0;
    uint32_t palObj = 0, palDados = 0, palBytes = 0, palW = 0, palH = 0;
    uint64_t palBitbltbuf = 0, palTrxreg = 0;
    uint64_t fnvTex = 0, fnvPal = 0;
    // V80ff: CLUT em duas cargas (px21texdireta::montarPaletaDuasCargas). tex0 acima = TEX0 DO DESENHO (o TEX2 do jogo).
    uint32_t cldDesenho = 1, csaCarga = 0, cldCarga = 1;
    uint8_t byte0D = 0; // +0x0D do objeto (CSA/CLD do desenho), para o registro das fotos
    // V80fd: copia dos bytes feita no EE, na hora da lista, quando a textura ainda nao foi mandada a placa. A thread de
    // desenho roda depois, e o jogo pode ja ter reaproveitado essa memoria (antes: imagem errada guardada com a chave certa).
    std::shared_ptr<const std::vector<uint8_t>> copiaImg, copiaPal;
    // V80gz: imagem em varios pedacos (cadeia da 2a classe): bytes juntados aqui (dados = 0). Um pedaco so: dados = ele.
    std::shared_ptr<const std::vector<uint8_t>> juntada;
};
// PX21 V81r: os mesmos campos e o mesmo conteudo (as copias ficam de fora: o conteudo delas e o das chaves)
inline bool mesmaTextura(const Textura &a, const Textura &b) {
    return a.obj == b.obj && a.tex0 == b.tex0 && a.tex1 == b.tex1 && a.bitbltbuf == b.bitbltbuf && a.trxreg == b.trxreg && a.dados == b.dados && a.bytes == b.bytes && a.w == b.w && a.h == b.h &&
           a.palObj == b.palObj && a.palDados == b.palDados && a.palBytes == b.palBytes && a.palW == b.palW && a.palH == b.palH && a.palBitbltbuf == b.palBitbltbuf && a.palTrxreg == b.palTrxreg &&
           a.fnvTex == b.fnvTex && a.fnvPal == b.fnvPal && a.cldDesenho == b.cldDesenho && a.csaCarga == b.csaCarga && a.cldCarga == b.cldCarga && a.byte0D == b.byte0D && a.juntada == b.juntada;
}
// PX21 V80wq (ferramenta, PX21_LISTA_2D=<arquivo>): anota uma vez cada imagem desenhada em 2D (quem = hud, tela ou letra)
inline void anotar2D(const Textura &t, const char *quem) {
    static std::FILE *f = [] { return nullptr; }();
    if (!f) return;
    static std::mutex mx; static std::unordered_map<uint64_t, uint32_t> vistas; std::lock_guard<std::mutex> lk(mx);
    const uint32_t bit = quem[0] == 'h' ? 1u : quem[0] == 't' ? 2u : 4u; uint32_t &v = vistas[t.fnvTex * 31u ^ t.fnvPal ^ (t.tex0 >> 56)]; if (v & bit) return; v |= bit;
    std::fprintf(f, "%016llx\t%016llx\t%u\t%u\t%u\t%s\n", (unsigned long long)t.fnvTex, (unsigned long long)(t.palObj ? t.fnvPal : 0u), unsigned((t.tex0 >> 56) & 0x1Fu), t.w, t.h, quem); std::fflush(f);
}

// V80xq: lados do mapa (ver alargarMapa)
struct LadoMapa { uint64_t peca, imagem; bool direita; };
inline constexpr uint64_t kImagemLado = 0x4D41504100000000ull; // "MAPA" + numero do lado
inline constexpr LadoMapa kLadosMapa[8] = { // de cima para baixo: esquerda, direita
    {0xc66ccec530026d8full, kImagemLado + 1, false}, {0xd251ba0262cc8f13ull, kImagemLado + 2, true},
    {0x5a1a10c409a53196ull, kImagemLado + 3, false}, {0xa6459ccca80df24full, kImagemLado + 4, true},
    {0x9188b0638856d80dull, kImagemLado + 5, false}, {0xece0b500349b7f19ull, kImagemLado + 6, true},
    {0x3b244bb6df4e6f28ull, kImagemLado + 7, false}, {0x92613637f0a17953ull, kImagemLado + 8, true}};
struct Elemento {
    int tex = -1;
    uint64_t alpha = 0;
    uint64_t clamp = 5; // CLAMP_1 (wms/wmt) como a funcao original monta
    int32_t x0 = 0, y0 = 0, x1 = 639, y1 = 447;
    uint32_t rgba = 0;
    float q = 1.0f;
    uint8_t ladoMapa = 0; // V80xq: 1..8 = continuacao do mapa para os lados (kLadosMapa)
    bool icone2 = false; /* V80zzc: botao do controle 2 */ uint8_t icone = 0; float caixa[4] = {}; // V80xa: 1..19 = icone de botao; onde ele fica na tela (x0, y0, x1, y1; como xy, em pontos)
    float s[4] = {}, t[4] = {};
    uint32_t xy[4] = {}; // X | Y << 16 (1/16 px, com o XYOFFSET do contexto)
};

// V80fd: chave = FNV-1a de TODOS os bytes (antes: amostra de 192 bytes por endereco, que perdia mudancas fora dela, ex.:
// cores de uma paleta animada -> cor velha na tela). O cache rapido (px21_hash_rapido.h) evita refazer o FNV de conteudo igual.
struct CacheChaves {
    px21hash::CacheFnv rapido;
    uint64_t chave(const uint8_t *m, uint32_t dados, uint32_t bytes) {
        
        const uint32_t ini = dados & kRam;
        // V80oq: memoria por lugar (endereco + tamanho): conteudo igual ao da ultima vez -> FNV guardado, sem percorrer de novo
        if (uint64_t(ini) + bytes <= uint64_t(kRam) + 1u) return px21hash::memoDaThread().verNoEnvio((uint64_t(ini) << 32) | bytes, m + ini, bytes).fnv; // V80tm: uma comparacao por envio
        std::vector<uint8_t> tmp(bytes);
        for (uint32_t i = 0; i < bytes; ++i) tmp[i] = m[(dados + i) & kRam];
        return rapido.fnv(tmp.data(), tmp.size());
    }
};
inline CacheChaves &cacheChaves() { static CacheChaves c; return c; }

inline uint32_t bpp(uint32_t psm) {
    switch (psm) { case 0x00: return 32; case 0x01: return 24; case 0x02: case 0x0A: return 16; case 0x13: return 8; case 0x14: return 4; default: return 0; }
}

// Le um objeto de textura (vtbl 0x236780). Campos (V80fb, pela sub_00199A68 / sub_0019A340):
// +0x18 TEX1, +0x20 TEX0, +0x28 objeto da paleta, +0x30 BITBLTBUF, +0x38 TRXREG, +0x40 endereco, +0x44 QWC.
// Paleta: +0x18 BITBLTBUF, +0x20 TRXREG, +0x28 endereco, +0x2C QWC.
// V80gx: foto dos campos que a sub_00199A68 muda (lugar na VRAM: TBP/CBP), tirada logo depois do envio. A VRAM do jogo
// recicla lugares (LRU): lidos so no fim da chamada, o TBP/CBP podia ja ser o de outro envio (TEX0 diferente).
struct FotoTextura {
    uint64_t tex0 = 0, bitbltbuf = 0, palBitbltbuf = 0;
    uint32_t palAlta = 0;
    uint8_t byte0D = 0;
    bool ok = false;
};
inline FotoTextura fotoTextura(const uint8_t *m, uint32_t obj) {
    FotoTextura f;
    if (!obj) return f;
    const uint32_t vt = r32(m, obj); // V80gz/V80ha: as tres classes
    if (vt != kVtblTextura && vt != kVtblTexturaCadeia && vt != kVtblTexturaMip) return f;
    const CamposTextura c = camposTextura(m, obj, vt);
    if (!c.ok) return f;
    f.tex0 = r64(m, obj + 0x20u);
    f.bitbltbuf = r64(m, c.bitbltbuf);
    f.byte0D = m[(obj + 0x0Du) & kRam];
    const uint32_t pal = r32(m, c.pal) & kRam;
    if (pal) { f.palAlta = r32(m, pal + 0x14u); f.palBitbltbuf = r64(m, pal + 0x18u); }
    f.ok = true;
    return f;
}

// V80hb: imagem ja lida antes deste objeto (o jogo zera o endereco da imagem depois de mandar a textura a VRAM: a imagem
// so existe la). Vale se o tamanho (TRXREG) e o formato do envio (BITBLTBUF.DPSM) sao os mesmos.
struct ImagemLembrada { uint64_t trxreg = 0, bitbltbuf = 0, fnv = 0; std::shared_ptr<const std::vector<uint8_t>> img; };
inline int lerTextura(const uint8_t *m, uint32_t obj, Textura &t, const FotoTextura *foto = nullptr,
                      const ImagemLembrada *lembrada = nullptr) { // V80gx: + foto; V80hb: + lembrada
    const uint32_t vt = r32(m, obj);
    if (vt != kVtblTextura && vt != kVtblTexturaCadeia && vt != kVtblTexturaMip) return 3; // V80gz: + 2a classe; V80ha: + mip
    const CamposTextura c = camposTextura(m, obj, vt); // V80ha
    if (!c.ok) {   return 4; } // V80hc
    if (foto && !foto->ok) foto = nullptr;
    t.obj = obj;
    t.tex1 = r64(m, obj + 0x18u);
    t.tex0 = foto ? foto->tex0 : r64(m, obj + 0x20u);
    t.bitbltbuf = foto ? foto->bitbltbuf : r64(m, c.bitbltbuf);
    t.trxreg = r64(m, c.trxreg);
    t.w = uint32_t(t.trxreg & 0xFFFu); t.h = uint32_t((t.trxreg >> 32) & 0xFFFu);
    const uint32_t dpsm = uint32_t((t.bitbltbuf >> 56) & 0x3Fu);
    if (!bpp(dpsm) || !t.w || !t.h) return 6;
    t.bytes = uint32_t((uint64_t(t.w) * t.h * bpp(dpsm) + 7u) / 8u);
    // V80gz: 2a classe (cadeia em +0x40) ou bloco que nao e [VIF][IMAGE][dados] unico: segue o fluxo VIF -> GIF -> IMAGE.
    if (vt == kVtblTexturaCadeia || !imagemDoObjeto(m, r32(m, c.ender), r32(m, c.qwc) & 0xFFFFu, t.bytes, t.dados)) {
        Trechos vif, gif, img;
        const uint32_t ender = r32(m, c.ender) & kRam;
        // V80ha: motivo de "imagem" (sem endereco: a RAM da imagem foi liberada; vif/gif: formato que o leitor nao conhece)
        if (!ender) {
            if (lembrada && lembrada->img && lembrada->trxreg == t.trxreg && lembrada->img->size() >= t.bytes &&
                ((lembrada->bitbltbuf >> 56) & 0x3Fu) == dpsm) { // V80hb: imagem que so ficou na VRAM, lida antes
                t.juntada = lembrada->img; t.dados = 0;
                
                goto imagemPronta;
            }
            
            (vt == kVtblTexturaMip ? stats().imgSemEndMip : vt == kVtblTexturaCadeia ? stats().imgSemEndCadeia : stats().imgSemEndComum)
                .fetch_add(1, std::memory_order_relaxed); // V80hc: por classe
            return 4;
        }
        if (vt == kVtblTexturaCadeia) {
            if (!vifDaCadeia(m, ender, vif, uint64_t(t.bytes) + (1u << 20))) {  return 4; }
        } else vif.add(ender & ~15u, (r32(m, c.qwc) & 0xFFFFu) * 16u);
        if (!gifDoVif(m, vif, gif)) {  return 4; }
        if (!imagemDoGif(m, gif, t.bytes, img) || img.r.empty()) {  return 4; }
        if (img.r.size() == 1u) { t.dados = img.r[0].first; } // um pedaco: direto da RAM, como a 1a classe
        else {
            auto v = std::make_shared<std::vector<uint8_t>>();
            v->reserve(t.bytes);
            for (auto &p : img.r) for (uint32_t i = 0; i < p.second; ++i) v->push_back(m[(p.first + i) & kRam]);
            t.juntada = v; t.dados = 0;
        }
    }
imagemPronta: // V80hb
    t.palObj = r32(m, c.pal) & kRam; // V80ha: +0x14 na classe com mip
    // V80ff: TEX0 como a sub_00199A68 o manda ao GS. Com paleta: palavra alta = (alta & 0x1F) | +0x14 da paleta (CBP atual,
    // CPSM, CSM, CSA/CLD da carga T8 pelo TEX0_1); depois o TEX2_1 troca o byte 7 (CSA/CLD) pelo +0x0D da textura.
    // Antes: TEX0 do objeto como estava (CSA 0, CBP velho) -> T4 com as 16 primeiras cores de uma paleta de 256.
    t.byte0D = foto ? foto->byte0D : m[(obj + 0x0Du) & kRam];
    if (t.palObj) {
        const uint32_t palAlta = foto ? foto->palAlta : r32(m, t.palObj + 0x14u); // V80gx
        const uint64_t alta = (uint64_t(uint32_t(t.tex0 >> 32) & 0x1Fu) | uint64_t(palAlta)) << 32;
        const uint64_t carga = (t.tex0 & 0xFFFFFFFFull) | alta;
        t.csaCarga = uint32_t((carga >> 56) & 0x1Fu); t.cldCarga = uint32_t((carga >> 61) & 7u);
        t.tex0 = (carga & 0x00FFFFFFFFFFFFFFull) | (uint64_t(t.byte0D) << 56);
        t.cldDesenho = uint32_t((t.tex0 >> 61) & 7u);
    }
    const uint32_t psm = uint32_t((t.tex0 >> 20) & 0x3Fu);
    if (t.palObj) {
        t.palBitbltbuf = foto ? foto->palBitbltbuf : r64(m, t.palObj + 0x18u); // V80gx
        t.palTrxreg = r64(m, t.palObj + 0x20u);
        t.palW = uint32_t(t.palTrxreg & 0xFFFu); t.palH = uint32_t((t.palTrxreg >> 32) & 0xFFFu);
        const uint32_t cpsmUp = uint32_t((t.palBitbltbuf >> 56) & 0x3Fu);
        if (!bpp(cpsmUp) || !t.palW || !t.palH || t.palW * t.palH > 256u) return 5;
        if (cpsmUp != uint32_t((t.tex0 >> 51) & 0xFu)) return 5; // V80fd: paleta enviada num formato e lida em outro -> original
        t.palBytes = t.palW * t.palH * bpp(cpsmUp) / 8u;
        if (!imagemDoObjeto(m, r32(m, t.palObj + 0x28u), r32(m, t.palObj + 0x2Cu) & 0xFFFFu, t.palBytes, t.palDados)) return 5;
        if (psm != 0x13u && psm != 0x14u) return 6;
    } else if (psm == 0x13u || psm == 0x14u) return 5;
    if (!px21texdireta::formatoSuportado(psm)) return 6;
    return -1;
}

// Imagem RGBA da textura como o GS a le. Mesmo formato no envio e na leitura: decodificacao direta (V80ex, conferida em
// 20,6 M pixels). Formatos diferentes (o 2D envia T8 como CT32): grava o envio numa VRAM de rascunho e le no formato do
// TEX0 com as mesmas tabelas do GS (GSMem), sem a VRAM do jogo.
inline bool decodificar(const std::vector<uint8_t> &img, const std::vector<uint8_t> &pal, const Textura &t, const GSTexaReg &texa,
                        std::vector<uint32_t> &rgba, uint32_t &tw, uint32_t &th) {
    using namespace px21texdireta;
    Formato f;
    const uint64_t x = t.tex0;
    f.psm = uint32_t((x >> 20) & 0x3Fu);
    f.cpsm = uint32_t((x >> 51) & 0xFu);
    f.csm = uint32_t((x >> 55) & 1u);
    f.csa = uint32_t((x >> 56) & 0x1Fu);
    f.ta0 = texa.ta0; f.ta1 = texa.ta1; f.aem = texa.aem;
    tw = 1u << std::min<uint32_t>(uint32_t((x >> 26) & 0xFu), 10u);
    th = 1u << std::min<uint32_t>(uint32_t((x >> 30) & 0xFu), 10u);
    if (img.size() < t.bytes || pal.size() < t.palBytes) return false;
    const uint32_t dpsm = uint32_t((t.bitbltbuf >> 56) & 0x3Fu);
    uint32_t cores[256] = {};
    const bool comPaleta = f.psm == kT8 || f.psm == kT4;
    // V80ff: paleta como o GS a deixa depois das duas cargas (TEX0_1 em T8 + TEX2_1 com CSA/CLD do objeto).
    if (comPaleta && !montarPaletaDuasCargas(f, t.cldDesenho, t.csaCarga, t.cldCarga, pal.data(), pal.size(), t.palW, cores)) return false;
    if (dpsm == f.psm && t.w == tw && t.h >= th) {
        if (!comPaleta) return decodificar(f, img.data(), img.size(), tw, th, nullptr, 0, 0, rgba);
        if (img.size() < bytesDaImagem(f.psm, tw, th)) return false;
        const size_t total = size_t(tw) * th;
        rgba.resize(total);
        if (f.psm == kT8) for (size_t i = 0; i < total; ++i) rgba[i] = cores[img[i]];
        else for (size_t i = 0; i < total; ++i) rgba[i] = cores[(img[i >> 1] >> ((i & 1u) * 4u)) & 0xFu];
        return true;
    }
    // Envio e leitura em formatos diferentes: VRAM de rascunho (so as paginas tocadas sao usadas), base 0.
    static thread_local std::vector<uint8_t> vram;
    if (vram.size() != (4u << 20)) vram.assign(4u << 20, 0u);
    const uint32_t dbw = std::max<uint32_t>(uint32_t((t.bitbltbuf >> 48) & 0x3Fu), 1u);
    const uint32_t tbw = std::max<uint32_t>(uint32_t((x >> 14) & 0x3Fu), 1u);
    if (uint64_t(tw) * th * 4u > (4u << 20)) return false;
    std::memset(vram.data(), 0, std::min<size_t>(vram.size(), size_t(tw) * th * 4u + (64u << 10)));
    for (uint32_t i = 0; i < t.w * t.h; ++i) {
        const uint32_t px = pixelCru(img.data(), dpsm, i), xx = i % t.w, yy = i / t.w;
        switch (dpsm) {
        case 0x00: GSMem::WriteCT32(vram.data(), 0, dbw, xx, yy, px); break;
        case 0x01: GSMem::WriteCT24(vram.data(), 0, dbw, xx, yy, px); break;
        case 0x02: GSMem::WriteCT16(vram.data(), 0, dbw, xx, yy, px); break;
        case 0x0A: GSMem::WriteCT16S(vram.data(), 0, dbw, xx, yy, px); break;
        case 0x13: GSMem::WriteP8(vram.data(), 0, dbw, xx, yy, px); break;
        case 0x14: GSMem::WriteP4(vram.data(), 0, dbw, xx, yy, px); break;
        default: return false;
        }
    }
    rgba.resize(size_t(tw) * th);
    for (uint32_t yy = 0; yy < th; ++yy)
        for (uint32_t xx = 0; xx < tw; ++xx) {
            uint32_t c = 0;
            switch (f.psm) {
            case kT8: c = cores[GSMem::ReadP8(vram.data(), 0, tbw, xx, yy) & 0xFFu]; break;
            case kT4: c = cores[GSMem::ReadP4(vram.data(), 0, tbw, xx, yy) & 0xFu]; break;
            case kCT32: c = GSMem::ReadCT32(vram.data(), 0, tbw, xx, yy); break;
            case kCT24: c = aplicarTexa(f, kCT24, GSMem::ReadCT24(vram.data(), 0, tbw, xx, yy)); break;
            case kCT16: c = aplicarTexa(f, kCT16, rgba5551To8888(GSMem::ReadCT16(vram.data(), 0, tbw, xx, yy))); break;
            case kCT16S: c = aplicarTexa(f, kCT16S, rgba5551To8888(GSMem::ReadCT16S(vram.data(), 0, tbw, xx, yy))); break;
            default: return false;
            }
            rgba[size_t(yy) * tw + xx] = c;
        }
    return true;
}

// V80fd: texturas ja copiadas pelo EE (marca = conteudo + TEX0). Na primeira vez (ou depois que a thread de desenho pede
// para esquecer: descartada da placa e conteudo mudado), o EE copia os bytes para o comando.
inline uint64_t marcaTextura(const Textura &t) { return t.fnvTex * 0x9E3779B97F4A7C15ull ^ t.fnvPal ^ t.tex0; }
struct Conhecidas {
    std::unordered_set<uint64_t> ee;          // so o EE
    std::mutex mx;
    std::vector<uint64_t> esquecer;           // pedidos da thread de desenho
    std::atomic<bool> temPedido{false};
};
inline Conhecidas &conhecidas() { static Conhecidas c; return c; }
inline void pedirEsquecer(uint64_t marca) {
    Conhecidas &c = conhecidas();
    std::lock_guard<std::mutex> lk(c.mx);
    c.esquecer.push_back(marca);
    c.temPedido.store(true, std::memory_order_release);
}
inline std::shared_ptr<const std::vector<uint8_t>> copiar(const uint8_t *m, uint32_t dados, uint32_t bytes) {
    const uint32_t ini = dados & kRam;
    if (uint64_t(ini) + bytes <= uint64_t(kRam) + 1u) // PX21 V80vm: nasce com os bytes (sem zerar antes de copiar)
        return std::make_shared<const std::vector<uint8_t>>(m + ini, m + ini + bytes);
    auto v = std::make_shared<std::vector<uint8_t>>(bytes);
    for (uint32_t i = 0; i < bytes; ++i) (*v)[i] = m[(dados + i) & kRam];
    return v;
}
// V80gz: chave e copia que entendem a imagem juntada (varios pedacos).
inline uint64_t chaveImagem(const uint8_t *m, const Textura &t) {
    if (t.juntada) return cacheChaves().rapido.fnv(t.juntada->data(), t.juntada->size());
    return cacheChaves().chave(m, t.dados, t.bytes);
}
inline std::shared_ptr<const std::vector<uint8_t>> copiaImagem(const uint8_t *m, const Textura &t) {
    return t.juntada ? t.juntada : copiar(m, t.dados, t.bytes);
}
// Bytes para decodificar na thread de desenho: a copia do EE; sem ela, a RAM atual, aceita so se o FNV ainda bate.
struct Lista;
inline bool bytesDaTextura(const Lista &L, const Textura &t, std::vector<uint8_t> &img, std::vector<uint8_t> &pal);

// Comando executado na thread de desenho, na marca. Estado do GS (XYOFFSET, TEST, FRAME, TEXA) lido nesse ponto da lista.
struct Lista {
    PS2Runtime *runtime = nullptr;
    uint8_t *rdram = nullptr;
    std::vector<Textura> tex;
    std::vector<Elemento> els;
};

struct Placa { // so na thread de desenho
    px21texchave::Guarda guarda{4000};
    std::unordered_set<uint64_t> registradas;
    uint64_t quadro = 0;
};
inline Placa &placa() { static Placa p; return p; }

inline bool bytesDaTextura(const Lista &L, const Textura &t, std::vector<uint8_t> &img, std::vector<uint8_t> &pal) {
    if (t.copiaImg) {
        img = *t.copiaImg;
        if (t.copiaPal) pal = *t.copiaPal; else pal.clear();
        return true;
    }
    img = *copiaImagem(L.rdram, t); // V80gz
    pal.clear();
    if (t.palObj) pal = *copiar(L.rdram, t.palDados, t.palBytes);
    if (px21hash::fnvBytes(img.data(), img.size()) != t.fnvTex || (t.palObj && px21hash::fnvBytes(pal.data(), pal.size()) != t.fnvPal)) {
        
        pedirEsquecer(marcaTextura(t)); // o EE copia de novo na proxima lista
        return false;
    }
    return true;
}

inline void executar(const Lista &L, px21quadro::Destino &d) {
    using namespace px21desenho2d;
    const GSDebugSnapshot snap = px21estadoquadro::retrato(L.runtime->gs().getDebugSnapshot(), 1); // V80ne/V80nf: estado do PC
    const GSContext &c = snap.ctx[0]; // PRIM 0x5C: contexto 1
    px21gfx::Gravador *dev = d.placa();
    if (!dev) return;
    Placa &P = placa();
    P.guarda.definirPlaca(dev);
    P.guarda.novoQuadro();
    // Texturas: pela chave; decodifica e envia a placa so na primeira vez.
    struct Res { px21gfx::TextureId id = 0; uint32_t tw = 1, th = 1; bool hd = false; uint32_t largura = 1, altura = 1; float escala = 1.0f; };
    std::vector<Res> res(L.tex.size());
    for (size_t i = 0; i < L.tex.size(); ++i) {
        const Textura &t = L.tex[i];
        px21texdireta::Formato f;
        f.psm = uint32_t((t.tex0 >> 20) & 0x3Fu); f.cpsm = uint32_t((t.tex0 >> 51) & 0xFu);
        f.csm = uint32_t((t.tex0 >> 55) & 1u); f.csa = uint32_t((t.tex0 >> 56) & 0x1Fu);
        f.ta0 = snap.texa.ta0; f.ta1 = snap.texa.ta1; f.aem = snap.texa.aem;
        const uint32_t tw = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 26) & 0xFu), 10u);
        const uint32_t th = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 30) & 0xFu), 10u);
        px21texchave::Chave k = px21texchave::montarChave(t.fnvTex, t.fnvPal, f, tw, th);
        k.pad = uint32_t((t.bitbltbuf >> 48) & 0x3Fu) | (uint32_t((t.bitbltbuf >> 56) & 0x3Fu) << 8) | (uint32_t((t.tex0 >> 14) & 0x3Fu) << 16);
        // V80ff: CSA do desenho ja entra em k.csa; a forma das cargas da CLUT tambem muda as cores.
        k.cou |= (t.cldDesenho << 8) | (t.cldCarga << 12) | (t.csaCarga << 16);
        res[i].tw = tw; res[i].th = th;
        res[i].largura = tw; res[i].altura = th;
        // V80fh: textura HD do preset (V76) pelas mesmas chaves do GS (FNV do envio da textura e da paleta). A textura e do
        // GS nativo (nao vai para a Guarda). O coletor continua registrando, como o GS faz antes de olhar o HD.
        px21quadro::Destino::TexturaHd hd;
        if (d.texturaHd(t.fnvTex, t.palObj ? t.fnvPal : 0u, hd, t.palObj ? int((t.tex0 >> 56) & 0x1Fu) : -1)) { // V80fn: csa do desenho (V80ff)
            res[i].id = hd.id; res[i].hd = true;
            res[i].largura = hd.larguraOriginal; res[i].altura = hd.alturaOriginal; res[i].escala = hd.escala;
            
            continue; // PX21 V80lb: registro do coletor removido (coleta completa)
        }
        res[i].id = P.guarda.procurar(k);
        if (res[i].id) {  continue; }
        std::vector<uint32_t> rgba;
        std::vector<uint8_t> img, pal;
        uint32_t w2 = 0, h2 = 0;
        // V80tt: desenho que fica de fora e sempre avisado (letras sumiram na fase do chefe)
        const auto semTextura = [&](const char *por) {
            
        };
        if (!bytesDaTextura(L, t, img, pal)) { semTextura("mudou na memoria"); continue; } // o elemento fica de fora so nesta lista
        if (!decodificar(img, pal, t, snap.texa, rgba, w2, h2)) { semTextura("sem decodificar"); continue; }
        res[i].id = dev->createTexture(w2, h2, px21gfx::Format::RGBA8);
        dev->writeTexture(res[i].id, 0, 0, w2, h2, std::move(rgba), 1u);
        P.guarda.adotar(k, res[i].id);
        stats().texturasNovas.fetch_add(1, std::memory_order_relaxed);
        // PX21 V80lb: registro do coletor removido (coleta completa)
    }
    // PX21 V80xa: icones da marca do controle em uso (sem a imagem dela: a letra do jogo, como sempre)
    std::array<px21quadro::Destino::TexturaHd, px21icones::kQuantos + 1> icones{}; std::array<bool, px21icones::kQuantos + 1> visto{};
    for (const Elemento &e : L.els) if (e.icone && !visto[e.icone]) { visto[e.icone] = true; if (!d.iconeMarca(px21icones::chave(px21icones::kIcones[e.icone - 1u].nome), icones[e.icone])) icones[e.icone].id = 0; }
    std::array<px21quadro::Destino::TexturaHd, px21icones::kQuantos + 1> icones2{}; visto.fill(false); // V80zzc; V80zzy: qualquer botao, nao so o X
    for (const Elemento &e : L.els) if (e.icone && e.icone2 && !visto[e.icone]) { visto[e.icone] = true; if (!d.iconeMarca(px21icones::chave(px21icones::kIcones[e.icone - 1u].nome), icones2[e.icone], true)) icones2[e.icone].id = 0; }
    const auto iconeDe = [&](const Elemento &e) -> const px21quadro::Destino::TexturaHd & { return e.icone2 ? icones2[e.icone] : icones[e.icone]; };
    // PX21 V80xn: elemento que cobre a tela com uma imagem inteira e tem fundo largo no pacote: guarda a imagem larga dele
    std::vector<std::pair<const Elemento *, px21quadro::Destino::TexturaHd>> largos;
    for (const Elemento &e : L.els) {
        if (e.tex < 0 || e.icone || !res[size_t(e.tex)].id) continue;
        if (e.ladoMapa) { px21quadro::Destino::TexturaHd f; if (d.fundoLargo(kLadosMapa[e.ladoMapa - 1u].imagem, f)) largos.push_back({&e, f}); continue; } // V80xq
        const auto y = std::minmax({e.xy[0] >> 16, e.xy[1] >> 16, e.xy[2] >> 16, e.xy[3] >> 16}); if (y.second - y.first < uint32_t(448 * 16 * 0.9)) continue;
        const auto s = std::minmax({e.s[0], e.s[1], e.s[2], e.s[3]}), v = std::minmax({e.t[0], e.t[1], e.t[2], e.t[3]}); if (s.second - s.first < 0.9f || v.second - v.first < 0.9f) continue;
        px21quadro::Destino::TexturaHd f; if (d.fundoLargo(L.tex[size_t(e.tex)].fnvTex, f)) largos.push_back({&e, f});
    }
    int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -1, by1 = -1;
    for (const Elemento &e : L.els) { bx0 = std::min(bx0, e.x0); by0 = std::min(by0, e.y0); bx1 = std::max(bx1, e.x1); by1 = std::max(by1, e.y1); }
    if (bx1 < 0) return;
    const float ofx = float(c.xyoffset.ofx) / 16.0f, ofy = float(c.xyoffset.ofy) / 16.0f;
    px21quadro::Alvo alvo{c.frame.fbp, c.frame.fbw, c.frame.psm};
    d.desenhar(alvo, bx0, by0, bx1, by1, [&](px21gfx::Gravador &placaDev, const px21gfx::Pass &pass) {
        Lote2D lote;
        lote.definirEscala(uint32_t(pass.scale + 0.5f));
        for (const Elemento &e : L.els) {
            if (e.tex < 0 || !res[size_t(e.tex)].id) continue;
            const Textura &t = L.tex[size_t(e.tex)];
            const Res &r = res[size_t(e.tex)];
            Estado2D s;
            s.textura = r.id; s.texLargura = r.largura; s.texAltura = r.altura; s.tw = r.tw; s.th = r.th;
            s.texelScale = r.escala; // V80fh: 1 sem HD
            if (e.icone && iconeDe(e).id) { const auto &ic = iconeDe(e); s.textura = ic.id; s.texLargura = s.tw = ic.larguraOriginal; s.texAltura = s.th = ic.alturaOriginal; s.texelScale = 1.0f; } // V80xa
            s.tfx = uint32_t((t.tex0 >> 35) & 3u); s.tcc = ((t.tex0 >> 34) & 1u) != 0;
            s.linear = r.hd || (e.icone && iconeDe(e).id) || ((t.tex1 >> 5) & 1u) != 0; // MMAG; V80fh: HD sempre filtrada (como o GS, V76)
            s.clamp = e.clamp;
            s.abe = true; s.alpha = e.alpha;
            s.fba = (c.fba & 1u) != 0;
            s.test = c.test & 0xFFFFull; // so a parte de alfa (o 2D nao usa profundidade)
            s.fbmsk = c.frame.fbmsk;
            s.alvo24 = c.frame.psm == 0x01u;
            s.x0 = e.x0; s.y0 = e.y0; s.x1 = e.x1; s.y1 = e.y1;
            const px21quadro::Destino::TexturaHd *largo = nullptr; for (const auto &f : largos) if (f.first == &e) largo = &f.second; // V80xn
            if (e.ladoMapa && !largo) continue; // V80xq: sem a imagem no pacote (ou ainda lendo): fica o mapa do jogo
            float parte = 1.0f;
            if (largo) { // a altura inteira da imagem; na largura, so o centro que cabe na proporcao em que o elemento aparece
                s.textura = largo->id; s.texLargura = s.tw = largo->larguraOriginal; s.texAltura = s.th = largo->alturaOriginal; s.texelScale = 1.0f; s.linear = true; s.clamp = 5u;
                const auto mx = std::minmax({e.xy[0] & 0xFFFFu, e.xy[1] & 0xFFFFu, e.xy[2] & 0xFFFFu, e.xy[3] & 0xFFFFu}), my = std::minmax({e.xy[0] >> 16, e.xy[1] >> 16, e.xy[2] >> 16, e.xy[3] >> 16});
                const float tela = (4.0f / 3.0f) / (px21menu::imagemLarga() ? px21menu::fatorHud() : 1.0f);
                const float forma = (float(mx.second - mx.first) / (640.0f * 16.0f)) * tela / (float(my.second - my.first) / (448.0f * 16.0f));
                parte = e.ladoMapa ? 1.0f : std::min(1.0f, forma * float(largo->alturaOriginal) / float(largo->larguraOriginal)); // V80xq: o lado do mapa vai inteiro
            }
            Vertice2D v[4];
            for (int k = 0; k < 4; ++k) {
                v[k].x = float(e.xy[k] & 0xFFFFu) / 16.0f - ofx;
                v[k].y = float(e.xy[k] >> 16) / 16.0f - ofy;
                v[k].s = e.s[k] * float(r.tw); v[k].t = e.t[k] * float(r.th); v[k].q = e.q;
                if (largo) { v[k].s = (0.5f + (e.s[k] / e.q - 0.5f) * parte) * float(largo->larguraOriginal) * e.q; v[k].t = e.t[k] * float(largo->alturaOriginal); }
                if (e.icone && iconeDe(e).id) { // V80xa: a imagem inteira, centrada na caixa do icone, sem mudar a proporcao dela
                    const auto &ic = iconeDe(e); const int32_t *cx = px21icones::kIcones[e.icone - 1u].caixa[0]; // (cx[2] x cx[3] = tamanho no jogo)
                    const float f = std::min(float(cx[2]) / float(ic.larguraOriginal), float(cx[3]) / float(ic.alturaOriginal));
                    const float u = float(ic.larguraOriginal) * f / float(cx[2]), w = float(ic.alturaOriginal) * f / float(cx[3]);
                    const float mx = (e.caixa[0] + e.caixa[2]) * 0.5f, my = (e.caixa[1] + e.caixa[3]) * 0.5f, lx = (e.caixa[2] - e.caixa[0]) * 0.5f * u, ly = (e.caixa[3] - e.caixa[1]) * 0.5f * w;
                    v[k].x = mx + ((k & 1) ? lx : -lx) - ofx; v[k].y = my + ((k & 2) ? ly : -ly) - ofy;
                    v[k].s = (k & 1) ? float(ic.larguraOriginal) : 0.0f; v[k].t = (k & 2) ? float(ic.alturaOriginal) : 0.0f;
                }
                v[k].r = uint8_t(e.rgba); v[k].g = uint8_t(e.rgba >> 8); v[k].b = uint8_t(e.rgba >> 16); v[k].a = uint8_t(e.rgba >> 24);
            }
            lote.tira(s, v, 4, true);
        }
        placaDev.suavizar(pass.color); // V80xl: a cena 3D esta pronta e o HUD ainda nao entrou
        lote.enviar(placaDev, pass);
    });
}


// V80tt: pedidos da thread de desenho (conteudo mudou / descartada) e copia dos bytes das texturas que ela ainda nao tem, agora, no EE
// (V80fd). Chamada so depois de a lista ser aceita. Usada pelo 2D (tentar) e pelo texto (px21_texto_direto.h).
inline void copiarNovas(Lista &L, const uint8_t *m) {
    Conhecidas &C = conhecidas();
    if (C.temPedido.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lk(C.mx);
        for (uint64_t mk : C.esquecer) C.ee.erase(mk);
        C.esquecer.clear();
        C.temPedido.store(false, std::memory_order_relaxed);
    }
    if (C.ee.size() > px21memoria::entradas(16384u)) C.ee.clear(); // limite: as proximas listas copiam de novo (custo so de copia)
    for (Textura &t : L.tex) {
        if (!C.ee.insert(marcaTextura(t)).second) continue;
        t.copiaImg = copiaImagem(m, t); // V80gz
        if (t.palObj) t.copiaPal = copiar(m, t.palDados, t.palBytes);
        stats().copias.fetch_add(1, std::memory_order_relaxed);
    }
}

// PX21 V80xp: BOLHAS DO FUNDO (menus) em tela larga. O jogo move 96 bolhas dentro de 640 x 448 e elas batem na borda da tela 4:3 (a posicao
// pula ~30 pontos e a velocidade inverte). Aqui cada bolha anda o MESMO passo que o jogo calculou, mas dentro da tela da proporcao escolhida, e
// entram copias (outro lugar, outro sentido) ate a tela larga ficar tao cheia quanto a 4:3: 96 / fatorHud. A batida do jogo nao aparece (o passo
// do pulo e ignorado e o sentido e trocado junto); a da tela larga acontece fora da imagem. Tamanho, giro e desenho sao os do jogo. 4:3: nada muda.
struct Bolhas {
    struct Uma { float x = 0, y = 0; int8_t sx = 1, sy = 1; };
    struct Guia { float x = 0, y = 0; uint64_t vez = 0; std::vector<Uma> donas; };
    std::unordered_map<uint32_t, Guia> guias; uint64_t vez = 0; float k = 0.0f;
    static float sorte(uint32_t a, uint32_t b) { uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u; h ^= h >> 15; h *= 0xC2B2AE3Du; h ^= h >> 13; return float(h & 0xFFFFFFu) / 16777216.0f; }
    void mover(Lista &L, const std::vector<uint32_t> &enderecos) {
        constexpr uint64_t kBolha[2] = {0xc1ffe39eca0ce64cull, 0x4998c0bf4b3122afull};
        constexpr float kMeiaL = 320.0f, kMeiaA = 224.0f, kMeio = 2048.0f, kPulo = 15.0f;
        if (!px21menu::imagemLarga()) return;
        std::vector<size_t> quais;
        for (size_t i = 0; i < L.els.size() && i < enderecos.size(); ++i) if (L.els[i].tex >= 0) { const uint64_t f = L.tex[size_t(L.els[i].tex)].fnvTex; if (f == kBolha[0] || f == kBolha[1]) quais.push_back(i); }
        if (quais.empty()) return;
        const float kAgora = px21menu::fatorHud(); ++vez;
        if (k != kAgora || guias.size() > 1024u) { guias.clear(); k = kAgora; } // a proporcao mudou: espalha de novo
        const uint32_t n = uint32_t(quais.size()), extras = uint32_t(std::lround(float(n) * (1.0f / k - 1.0f)));
        std::vector<Elemento> novas; novas.reserve(extras);
        for (uint32_t j = 0; j < n; ++j) {
            Elemento &e = L.els[quais[j]]; float cx = 0, cy = 0, rx = 0, ry = 0, px[4], py[4];
            for (int c = 0; c < 4; ++c) { px[c] = float(e.xy[c] & 0xFFFFu) / 16.0f; py[c] = float(e.xy[c] >> 16) / 16.0f; cx += px[c] * 0.25f; cy += py[c] * 0.25f; }
            for (int c = 0; c < 4; ++c) { rx = std::max(rx, std::fabs(px[c] - cx)); ry = std::max(ry, std::fabs(py[c] - cy)); }
            const float bx = kMeiaL + rx, by = kMeiaA + ry; // a parede fica onde a bolha ja saiu inteira da tela
            Guia &g = guias[enderecos[quais[j]]]; const uint32_t copias = extras / n + ((j * 37u) % n < extras % n ? 1u : 0u);
            float dx = cx - g.x, dy = cy - g.y; const bool nova = g.donas.size() != copias + 1u || vez - g.vez > 4u; // (folga: duas listas com bolhas no mesmo quadro)
            g.x = cx; g.y = cy; g.vez = vez;
            if (nova) {
                g.donas.assign(copias + 1u, Uma{}); g.donas[0].x = std::clamp((cx - kMeio) / k, -bx, bx); g.donas[0].y = std::clamp(cy - kMeio, -by, by);
                for (uint32_t c = 1; c <= copias; ++c) { Uma &u = g.donas[c]; u.x = (sorte(j, c) * 2.0f - 1.0f) * bx; u.y = (sorte(j, c + 64u) * 2.0f - 1.0f) * by; u.sx = (c & 1u) ? -1 : 1; u.sy = sorte(j, c + 128u) < 0.5f ? -1 : 1; }
                dx = dy = 0.0f;
            }
            const bool bateuX = std::fabs(dx) > kPulo * k, bateuY = std::fabs(dy) > kPulo; const Elemento base = e;
            for (size_t c = 0; c < g.donas.size(); ++c) {
                Uma &u = g.donas[c];
                if (bateuX) u.sx = int8_t(-u.sx); else u.x += dx * float(u.sx);
                if (bateuY) u.sy = int8_t(-u.sy); else u.y += dy * float(u.sy);
                if (std::fabs(u.x) > bx) { u.x = std::copysign(2.0f * bx, u.x) - u.x; u.sx = int8_t(-u.sx); }
                if (std::fabs(u.y) > by) { u.y = std::copysign(2.0f * by, u.y) - u.y; u.sy = int8_t(-u.sy); }
                Elemento b = base;
                for (int q = 0; q < 4; ++q) { const auto em16 = [](float v) { return uint32_t(std::clamp(std::lround(v * 16.0f), 0l, 65535l)); }; b.xy[q] = em16(px[q] - cx + kMeio + u.x) | (em16(py[q] - cy + kMeio + u.y) << 16); }
                if (c == 0) e = b; else novas.push_back(b);
            }
        }
        L.els.insert(L.els.begin() + std::ptrdiff_t(quais.back() + 1u), novas.begin(), novas.end());
    }
};
inline Bolhas &bolhas() { static Bolhas b; return b; } // so a thread do jogo

// PX21 V80xq (pedido do usuario): XLR8 das telas de opcoes em tela larga. No 4:3 ele encosta na borda da tela; na tela larga sobrava um vao entre o
// corte reto do desenho e a barra do painel. Fica 10% maior, preso no canto de baixo, 30 pontos a esquerda (a barra) e atras da moldura, mas na frente do vidro.
inline void encostarXlr8(Lista &L) {
    constexpr uint64_t kXlr8 = 0x892047b07704aaa2ull, kMoldura[2] = {0xbe663397a84f40d9ull, 0x53d9dd1de8008be5ull}; // cantos e linhas do painel
    constexpr float kMaior = 1.10f, kBarra = 30.0f;
    if (!px21menu::imagemLarga()) return;
    size_t quem = L.els.size();
    for (size_t i = 0; i < L.els.size(); ++i) if (L.els[i].tex >= 0) {
        if (L.tex[size_t(L.els[i].tex)].fnvTex == kXlr8) quem = i;
    }
    if (quem == L.els.size()) return;
    Elemento e = L.els[quem]; float x0 = 1e9f, y1 = -1e9f;
    const float ponto = 16.0f * px21menu::fatorHud(); // V80zj: um ponto do 4:3 nas unidades da peca
    for (uint32_t xy : e.xy) { x0 = std::min(x0, float(xy & 0xFFFFu)); y1 = std::max(y1, float(xy >> 16)); }
    // PX21 V80zj (usuario 23/12/2026): no menu de Extras o painel comeca bem mais a esquerda que nas telas de opcoes, e com os 30 pontos fixos
    // o corte reto do desenho ficava solto no meio do painel. Aqui o corte vai ate a barra da esquerda, ou ate a borda da tela se a barra
    // estiver fora dela. Nas telas de opcoes os 30 pontos ja chegam na barra e continuam valendo.
    float anda = kBarra * ponto, ponta = 1e9f; constexpr float kTela = (2048.0f - 320.0f) * 16.0f, kDentro = 12.0f, kMais = 130.0f, kFolga = 10.0f;
    for (const Elemento &m : L.els) if (m.tex >= 0 && L.tex[size_t(m.tex)].fnvTex == kMoldura[0]) for (uint32_t xy : m.xy) ponta = std::min(ponta, float(xy & 0xFFFFu));
    if (ponta < 1e8f) if (const float d = x0 - std::max(kTela, ponta + kDentro * ponto); d > anda + kFolga * ponto) anda = std::min(d, kMais * ponto);
    for (uint32_t &xy : e.xy) {
        const float x = x0 + (float(xy & 0xFFFFu) - x0) * kMaior - anda, y = y1 - (y1 - float(xy >> 16)) * kMaior;
        xy = uint32_t(std::clamp(std::lround(x), 0l, 65535l)) | (uint32_t(std::clamp(std::lround(y), 0l, 65535l)) << 16);
    }
    L.els[quem] = e;
    // a moldura passa para a frente dele (ele continua na frente do vidro escuro do painel, que vem logo depois da moldura: atras do vidro ficava apagado)
    std::stable_partition(L.els.begin(), L.els.begin() + std::ptrdiff_t(quem) + 1, [&](const Elemento &m) {
        if (m.tex < 0) return true;
        const uint64_t f = L.tex[size_t(m.tex)].fnvTex; return f != kMoldura[0] && f != kMoldura[1];
    });
}

// PX21 V80xo: PULSEIRA DO OMNITRIX (menu principal) em tela larga. O jogo so tem as pecas da coluna da esquerda e do meio; a direita acabava
// numa linha reta, onde terminava a tela 4:3. Aqui as duas pecas da esquerda entram de novo, espelhadas em volta do centro da peca do meio,
// antes do relogio e do botao (que ficam por cima). Segue a posicao das pecas a cada quadro; em 4:3 nada muda.
// PX21 V80xq (pedido do usuario): CHAMA da tela Continue em tela larga. O braco dele acaba reto na direita (no 4:3 era a borda da tela): encosta na
// barra da direita, que com os cantos dela passa para a frente e esconde o corte. A cabeca e o pe continuam saindo do painel, por cima das outras barras.
inline void encostarChama(Lista &L) {
    constexpr uint64_t kChama = 0xa361eed0e436c045ull, kMoldura[2] = {0xbe663397a84f40d9ull, 0x53d9dd1de8008be5ull};
    constexpr float kMais = 100.0f, kDentro = 12.0f, kCanto = 64.0f; // pontos do 4:3: quanto anda no maximo; da ponta do canto ao meio da barra; largura dos cantos
    if (!px21menu::imagemLarga()) return;
    size_t quem = L.els.size(); for (size_t i = 0; i < L.els.size(); ++i) if (L.els[i].tex >= 0 && L.tex[size_t(L.els[i].tex)].fnvTex == kChama) quem = i;
    if (quem == L.els.size()) return;
    const float ponto = 16.0f * px21menu::fatorHud(); int32_t x1 = 0, ponta = 0; // (os paineis tem larguras diferentes: Continue, Difficulty)
    for (uint32_t xy : L.els[quem].xy) x1 = std::max(x1, int32_t(xy & 0xFFFFu));
    for (const Elemento &m : L.els) if (m.tex >= 0 && L.tex[size_t(m.tex)].fnvTex == kMoldura[0]) for (uint32_t xy : m.xy) ponta = std::max(ponta, int32_t(xy & 0xFFFFu));
    const int32_t anda = std::clamp<int32_t>(ponta - int32_t(std::lround(kDentro * ponto)) - x1, 0, int32_t(std::lround(kMais * ponto))); x1 = 0;
    for (uint32_t &xy : L.els[quem].xy) { const int32_t x = std::clamp<int32_t>(int32_t(xy & 0xFFFFu) + anda, 0, 65535); xy = (xy & 0xFFFF0000u) | uint32_t(x); x1 = std::max(x1, x); }
    const int32_t desde = x1 - int32_t(std::lround(kCanto * ponto));
    std::stable_partition(L.els.begin(), L.els.begin() + std::ptrdiff_t(quem) + 1, [&](const Elemento &m) {
        if (m.tex < 0) return true;
        const uint64_t f = L.tex[size_t(m.tex)].fnvTex; if (f != kMoldura[0] && f != kMoldura[1]) return true;
        int32_t a = INT32_MAX; for (uint32_t xy : m.xy) a = std::min(a, int32_t(xy & 0xFFFFu));
        return a < desde;
    });
}

// PX21 V80xq: MAPA LARGO. O mapa do jogo sao 20 pecas (5 x 4) e acaba nas costas: em tela larga sobrava azul liso de um lado e preto do outro.
// Cada peca da ponta ganha, do lado de fora, a continuacao do desenho (2,5 pecas de largura; hud/fundos.pak), que anda junto com o mapa.
inline void alargarMapa(Lista &L) {
    constexpr int32_t kQuanto = 5; // em meias pecas
    if (!px21menu::imagemLarga()) return;
    std::vector<int8_t> lado(L.tex.size(), int8_t(-1)); bool tem = false;
    for (size_t i = 0; i < L.tex.size(); ++i) for (int k = 0; k < 8; ++k) if (L.tex[i].fnvTex == kLadosMapa[k].peca) { lado[i] = int8_t(k); tem = true; }
    if (!tem) return;
    const auto caixa = [](const Elemento &e) { // x0, y0, x1, y1 (1/16 de ponto)
        std::array<int32_t, 4> b{INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN};
        for (uint32_t xy : e.xy) { const int32_t x = int32_t(xy & 0xFFFFu), y = int32_t(xy >> 16); b[0] = std::min(b[0], x); b[1] = std::min(b[1], y); b[2] = std::max(b[2], x); b[3] = std::max(b[3], y); }
        return b; };
    // O jogo tem uma coluna so de mar (32x32 esticado) a direita do mapa, desenhada depois das pecas: o lado novo vai logo depois dela
    std::vector<std::pair<size_t, Elemento>> novos; // (depois de qual elemento, o lado)
    for (size_t i = 0; i < L.els.size(); ++i) {
        const Elemento &e = L.els[i]; const int k = e.tex < 0 ? -1 : int(lado[size_t(e.tex)]); if (k < 0) continue;
        const auto b = caixa(e); if (b[2] <= b[0]) continue;
        const int32_t w = (b[2] - b[0]) * kQuanto / 2, n0 = kLadosMapa[k].direita ? b[2] : b[0] - w, n1 = n0 + w, v0 = kLadosMapa[k].direita ? b[2] : 2 * b[0] - b[2];
        size_t onde = i; const auto perto = [](int32_t p, int32_t q) { return std::abs(p - q) <= 32; };
        for (size_t j = i + 1; j < L.els.size() && j < i + 40u; ++j) { const auto c = caixa(L.els[j]); if (perto(c[0], v0) && perto(c[2] - c[0], b[2] - b[0]) && perto(c[1], b[1]) && perto(c[3], b[3])) onde = j; }
        Elemento n = e; n.ladoMapa = uint8_t(k + 1);
        for (uint32_t &xy : n.xy) xy = (xy & 0xFFFF0000u) | uint32_t(std::clamp<int32_t>(int32_t(xy & 0xFFFFu) == b[0] ? n0 : n1, 0, 65535));
        novos.emplace_back(onde, n);
    }
    std::vector<Elemento> r; r.reserve(L.els.size() + novos.size());
    for (size_t i = 0; i < L.els.size(); ++i) { r.push_back(L.els[i]); for (const auto &n : novos) if (n.first == i) r.push_back(n.second); }
    L.els.swap(r);
}

// PX21 V80zx (usuario 24/12/2026: mapa "desarrumado" ao abrir): na primeira lista do mapa o jogo ainda nao posicionou nada: as fotos, molduras, pinos e moedas
// (~65 pecas) estao empilhados no centro exato da tela (32768, 32768), em tamanho cheio; so na lista seguinte vao para o lugar. Essa lista nao e desenhada
// (fica o preto do "Carregando"), mas as imagens dela continuam na lista e ja sobem para a placa. No maximo 4 seguidas, por garantia.
inline void esperarMapa(Lista &L, const std::vector<uint32_t> &enderecos, uint8_t *rdram) {
    static int seguidas = 0; bool mapa = false;
    for (const Textura &t : L.tex) for (const LadoMapa &l : kLadosMapa) mapa |= t.fnvTex == l.peca;
    size_t empilhadas = 0; constexpr uint32_t kCentro = 0x47000000u, kUm = 0x3F800000u; // 32768.0f e 1.0f
    if (mapa) for (uint32_t e : enderecos) empilhadas += r32(rdram, e + 4u) == kCentro && r32(rdram, e + 8u) == kCentro && r32(rdram, e + 0x14u) == kUm && r32(rdram, e + 0x18u) == kUm;
    if (empilhadas < 30u || seguidas >= 4) { if (empilhadas < 30u) seguidas = 0; return; }
    ++seguidas; L.els.clear();
}

// PX21 V80zzv (escolha do usuario 26/12/2026): a barra com o nome da fase fica na frente das fotos NAO selecionadas do mapa; a selecionada, com o zoom, passa na
// frente da barra. O jogo ja comeca assim, mas a foto que deixava de ser selecionada voltava para a fila depois da barra e ficava por cima dela (Seattle). A barra sao
// 3 pecas seguidas de 32x128 (meio esticado, com imagem propria; as pontas com a mesma imagem), na mesma altura, no alto da tela: vao para logo antes do brilho verde
// da selecao, que na fila vem depois de todas as fotos paradas e antes da selecionada. Sem o brilho na fila, nada muda.
inline void barraNaFrente(Lista &L, std::vector<uint32_t> &enderecos, const uint8_t *m) {
    constexpr uint64_t kBrilho = 0xe4f50f1107a98018ull;
    if (L.els.size() != enderecos.size() || L.els.size() < 4u || !px21ponteiro::mapaNaTela()) return;
    size_t brilho = 0; while (brilho < L.els.size() && (L.els[brilho].tex < 0 || L.tex[size_t(L.els[brilho].tex)].fnvTex != kBrilho)) ++brilho;
    if (brilho == L.els.size()) return;
    const auto tam = [&](size_t i) { return r32(m, enderecos[i] + 0x30u) == 32u * 16u && r32(m, enderecos[i] + 0x34u) == 128u * 16u; };
    const auto y = [&](size_t i) { return r32(m, enderecos[i] + 8u); };
    for (size_t i = 0; i + 3u < brilho; ++i) {
        if (!tam(i) || !tam(i + 1u) || !tam(i + 2u) || L.els[i + 1u].tex != L.els[i + 2u].tex || y(i) != y(i + 1u) || y(i) != y(i + 2u)) continue;
        float fy; const uint32_t v = y(i); std::memcpy(&fy, &v, 4); if (!(fy < 32768.0f - 74.0f * 16.0f)) { i += 2u; continue; } // so a de cima (a da regiao fica embaixo)
        const auto gira = [&](auto &q) { std::rotate(q.begin() + std::ptrdiff_t(i), q.begin() + std::ptrdiff_t(i + 3u), q.begin() + std::ptrdiff_t(brilho)); };
        gira(L.els); gira(enderecos); return;
    }
}

inline void completarPulseira(Lista &L) {
    constexpr uint64_t kEsquerda[2] = {0x7f4f1c9d823c9334ull, 0x7123efc1354c931bull}; // cima, baixo
    constexpr uint64_t kDemais[4] = {0x448bc64c637cc683ull, 0x4742fae5cac6aad4ull, 0xba803230822fa8c0ull, 0x0ee12ca663377911ull}; // as do meio e a tira da direita
    if (!px21menu::imagemLarga()) return;
    int esq[2] = {-1, -1}; size_t fim = 0;
    for (size_t i = 0; i < L.els.size(); ++i) {
        if (L.els[i].tex < 0) continue;
        const uint64_t f = L.tex[size_t(L.els[i].tex)].fnvTex;
        for (int k = 0; k < 2; ++k) if (f == kEsquerda[k]) { esq[k] = int(i); fim = i + 1; }
        for (uint64_t m : kDemais) if (f == m) fim = i + 1;
    }
    if (esq[0] < 0 || esq[1] < 0) return;
    Elemento novos[2];
    for (int k = 0; k < 2; ++k) {
        Elemento e = L.els[size_t(esq[k])]; int32_t x0 = INT32_MAX, x1 = INT32_MIN;
        for (uint32_t xy : e.xy) { const int32_t x = int32_t(xy & 0xFFFFu); x0 = std::min(x0, x); x1 = std::max(x1, x); }
        const int32_t dobro = 2 * x1 + (x1 - x0); // 2 x centro da peca do meio (mesma largura, encostada na direita desta)
        for (uint32_t &xy : e.xy) xy = (xy & 0xFFFF0000u) | uint32_t(std::clamp<int32_t>(dobro - int32_t(xy & 0xFFFFu), 0, 65535));
        novos[k] = e;
    }
    L.els.insert(L.els.begin() + std::ptrdiff_t(fim), novos, novos + 2);
}

// PX21 V80zv (usuario 24/12/2026: "se desloca levemente"): parado o XLR8 fica na altura 244,53; ao sair o roteiro do jogo o leva na 246 e ele dava um
// pulo de 1,5 ponto. Em movimento vale a altura em que ele estava parado (so diferencas pequenas; outra tela com outra altura nao muda).
inline void nivelarXlr8(Lista &L) {
    constexpr uint64_t kXlr8 = 0x892047b07704aaa2ull; static int32_t xAntes = 0, yParado = -1; static int igual = 0;
    for (Elemento &e : L.els) if (e.tex >= 0 && L.tex[size_t(e.tex)].fnvTex == kXlr8) {
        const int32_t x = int32_t(e.xy[0] & 0xFFFFu), y = int32_t(e.xy[0] >> 16); igual = x == xAntes ? igual + 1 : 0; xAntes = x;
        // V80zw (usuario 24/12: "so o do menu principal"): depois de sair ele fica estacionado fora da tela, na altura da saida (246); aprendida essa, a
        // proxima entrada vinha 1,5 ponto mais baixa e pulava para cima ao parar. So vale parado a vista (canto esquerdo dentro da tela 4:3).
        // V80zza (usuario 24/12: "fora o menu de pc"): ao voltar dos Ajustes do PC ele parava na altura da nossa animacao (246) e ela era aprendida.
        // Uma altura mais baixa por poucos pontos nunca vale: fica a primeira, a do jogo (244,53).
        if (igual >= 5 && x > (2048 - 320) * 16 && (yParado < 0 || y < yParado || y - yParado > 8 * 16)) yParado = y;
        const int32_t d = yParado < 0 ? 0 : yParado - y; if (d == 0 || std::abs(d) > 8 * 16) return;
        for (uint32_t &xy : e.xy) xy = (xy & 0xFFFFu) | (uint32_t(std::clamp<int32_t>(int32_t(xy >> 16) + d, 0, 65535)) << 16);
        return;
    }
}

// EE, no inicio da sub_001059A0. true = a lista foi tratada aqui (a funcao original nao deve rodar; o chamador retorna).
inline bool tentar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) {
    const uint32_t a0 = GPR_U32(ctx, 4), s0 = GPR_U32(ctx, 5);
    auto L = std::make_shared<Lista>();
    L->runtime = runtime; L->rdram = rdram;
    std::vector<uint32_t> enderecos; // V80xp: o elemento do jogo de cada desenho
    std::unordered_map<uint32_t, int> indice;
    const uint64_t alphaPadrao = r64(rdram, s0 + 0x3C8u);
    uint64_t alpha = alphaPadrao;
    uint32_t modoAnterior = 0xFFFFFFFFu;
    const auto recusa = [&](int motivo) { stats().motivo[motivo & 7].fetch_add(1, std::memory_order_relaxed); stats().original.fetch_add(1, std::memory_order_relaxed); return false; };
    uint32_t e = r32(rdram, a0) & kRam;
    int32_t ex0 = 0, ey0 = 0, ex1 = 639, ey1 = 447;
    uint64_t clampFinal = 5;
    unsigned n = 0;
    while (e) {
        if (++n > 1000u) return recusa(7);
        // V80fg: +0x48 != 0 = cantos do elemento a recalcular (giro/escala). A original chama sub_00106170(elemento) aqui;
        // o direto chama a MESMA funcao do jogo (EE), que so escreve no elemento (ST/XYZ de +0xC8..+0x104) e zera +0x48.
        // Registradores do EE salvos e restaurados (se a lista for recusada depois, a original roda com eles intactos e
        // ve +0x48 = 0, igual ao que ela mesma faria). Antes: a lista inteira ia para a original (retornoDeChamada).
        if (r32(rdram, e + 0x48u)) {
            const R5900Context salvo = *ctx;
            SET_GPR_U32(ctx, 4, e);
            SET_GPR_U32(ctx, 31, px21end::E_105AE0); // retorno da chamada na original (jal em 0x105AD8)
            ctx->pc = px21end::E_106170;
            ctx->in_delay_slot = false;
            { px21pausa::SemPausa segura; PX21_FN_106170(rdram, ctx, runtime); } // V80uh: sem pausa no meio (antes a lista inteira ia para a original)
            const bool ok = ctx->pc == px21end::E_105AE0 && r32(rdram, e + 0x48u) == 0u;
            *ctx = salvo;
            if (!ok) return recusa(0);
            
        }
        if (r64(rdram, e + 0xB0u) != kTagLo || r64(rdram, e + 0xB8u) != kTagHi) return recusa(1);
        const uint32_t obj = r32(rdram, e + 0x110u) & kRam;
        if (!obj) return recusa(2);
        Elemento el;
        auto it = indice.find(obj);
        if (it == indice.end()) {
            Textura t;
            const int m = lerTextura(rdram, obj, t);
            if (m >= 0) return recusa(m);
            t.fnvTex = chaveImagem(rdram, t); // V80gz
            if (t.palObj) t.fnvPal = cacheChaves().chave(rdram, t.palDados, t.palBytes);
            anotar2D(t, px21larga::naLuta() ? "hud" : "tela"); // V80wq
            it = indice.emplace(obj, int(L->tex.size())).first;
            L->tex.push_back(t);
        }
        el.tex = it->second;
        // ALPHA_1 pelo modo (+0x00): 0 = padrao do contexto (+0x3C8), 1 = 0x48 (soma), 2 = 0x42 (subtracao), outro = mantem.
        const uint32_t modo = r32(rdram, e);
        if (modo != modoAnterior) {
            if (modo == 0u) alpha = alphaPadrao;
            else if (modo == 1u) alpha = 0x48u;
            else if (modo == 2u) alpha = 0x42u;
            modoAnterior = modo; // a original guarda o modo mesmo quando nao escreve o ALPHA (modo >= 3)
        }
        el.alpha = alpha;
        // CLAMP_1: +0x6C != 0 -> U repete, senao prende; +0x70 idem para V (como a funcao original monta).
        el.clamp = (r32(rdram, e + 0x6Cu) ? 0u : 1u) | (r32(rdram, e + 0x70u) ? 0u : 4u);
        clampFinal = el.clamp;
        // SCISSOR_1: x0 = max(+0x38, 0), x1 = min(+0x3C, 639), y0 = max(+0x40, 0), y1 = min(+0x44, 447).
        el.x0 = std::max<int32_t>(int32_t(r32(rdram, e + 0x38u)), 0); el.x1 = std::min<int32_t>(int32_t(r32(rdram, e + 0x3Cu)), 639);
        el.y0 = std::max<int32_t>(int32_t(r32(rdram, e + 0x40u)), 0); el.y1 = std::min<int32_t>(int32_t(r32(rdram, e + 0x44u)), 447);
        ex0 = el.x0; ey0 = el.y0; ex1 = el.x1; ey1 = el.y1;
        // REGLIST: RGBAQ, ST, XYZ3, ST, XYZ3, ST, XYZ2, ST, XYZ2 (64 bits cada, a partir de +0xC0).
        uint64_t d[9];
        for (int k = 0; k < 9; ++k) d[k] = r64(rdram, e + 0xC0u + 8u * uint32_t(k));
        el.rgba = uint32_t(d[0]);
        uint32_t qb = uint32_t(d[0] >> 32); std::memcpy(&el.q, &qb, 4);
        if (!(std::fabs(el.q) > 1e-8f)) el.q = 1.0f;
        for (int k = 0; k < 4; ++k) {
            const uint64_t st = d[1 + 2 * k], xyz = d[2 + 2 * k];
            uint32_t sb = uint32_t(st), tb = uint32_t(st >> 32);
            std::memcpy(&el.s[k], &sb, 4); std::memcpy(&el.t[k], &tb, 4);
            el.xy[k] = uint32_t(xyz & 0xFFFFFFFFu);
        }
        L->els.push_back(el); enderecos.push_back(e); // V80xp
        e = r32(rdram, e + 0x54u) & kRam;
    }
    // V80zv (diagnostico PX21_DIAG_PECAS=1): pecas de 64 pontos ou mais, so quando mudam: lista, relogio, endereco, imagem, posicao/tamanho/giro do jogo, afastamento, cantos
    esperarMapa(*L, enderecos, rdram); // V80zx
    barraNaFrente(*L, enderecos, rdram); // V80zzv
    bolhas().mover(*L, enderecos); // V80xp
    completarPulseira(*L); // V80xo
    nivelarXlr8(*L); // V80zv
    encostarXlr8(*L); // V80xq
    encostarChama(*L); // V80xq
    alargarMapa(*L); // V80xq
    copiarNovas(*L, rdram); // V80tt: separado para o texto direto usar o mesmo
    // Lista aceita: comando + marca + estado final do GS (transicao).
    px21quadro::OrigemV80ip ogV80ip(1); // V80ip
    const uint32_t id = px21quadro::registrar([L](px21quadro::Destino &d) { executar(*L, d); });
    const uint64_t scFinal = uint64_t(uint32_t(ex0)) | (uint64_t(uint32_t(ex1)) << 16) | (uint64_t(uint32_t(ey0)) << 32) | (uint64_t(uint32_t(ey1)) << 48);
    if (px21fluxo::modo() == 1 && px21fluxo::ligada(px21fluxo::k2d)) { // V80tu: marca e estado final fora da lista
        px21fluxo::pedir(rdram, s0, px21fluxo::k2d, {{true, 0, id}, {false, 0x40, scFinal}, {false, 0x42, alpha}, {false, 0x08, clampFinal}, {false, 0x00, 0x5Cu}});
        rdram[(s0 + 0x3B0u) & kRam] = 0;
        stats().diretas.fetch_add(1, std::memory_order_relaxed);
        
        return true;
    }
    uint32_t cur = r32(rdram, s0 + 0x60u);
    // Bloco 1: etiqueta cnt (1 QW) com NOP/NOP, e a marca.
    const uint32_t tag1 = cur;
    w64(rdram, cur, 0x10000001ull); w64(rdram, cur + 8u, 0); cur += 16u;
    cur = px21quadro::gravarMarca(rdram, cur, id);
    // Bloco 2: estado final que a original deixaria (SCISSOR_1, ALPHA_1, CLAMP_1, PRIM 0x5C) por A+D.
    const uint32_t tag2 = cur;
    w64(rdram, cur, 0x10000005ull); w32(rdram, cur + 8u, 0x13000000u); w32(rdram, cur + 12u, 0x50000005u); cur += 16u;
    w64(rdram, cur, 4ull | (1ull << 15) | (1ull << 60)); w64(rdram, cur + 8u, 0xEull); cur += 16u; // GIFtag A+D, NLOOP 4, EOP
    const uint64_t sc = uint64_t(uint32_t(ex0)) | (uint64_t(uint32_t(ex1)) << 16) | (uint64_t(uint32_t(ey0)) << 32) | (uint64_t(uint32_t(ey1)) << 48);
    const uint64_t regs[4][2] = {{sc, 0x40u}, {alpha, 0x42u}, {clampFinal, 0x08u}, {0x5Cu, 0x00u}};
    for (auto &rg : regs) { w64(rdram, cur, rg[0]); w64(rdram, cur + 8u, rg[1]); cur += 16u; }
    (void)tag1;
    w32(rdram, s0 + 0x60u, cur);
    w32(rdram, s0 + 0x68u, tag2);
    rdram[(s0 + 0x3B0u) & kRam] = 0;
    stats().diretas.fetch_add(1, std::memory_order_relaxed);
    
    return true;
}

inline void recalcularProporcao(uint8_t *rdram, uint32_t a0) {
    px21larga::organizar(rdram, a0); // V80wo
    static std::unordered_map<uint32_t, float> vista; // cabeca da lista -> proporcao com que foi montada
    const float a = px21menu::proporcaoAtual();
    auto it = vista.find(a0);
    if (it != vista.end() && it->second == a) return;
    if (vista.size() > 256u) vista.clear(); // listas criadas e destruidas: a tabela nao cresce sem fim
    vista[a0] = a;
    unsigned n = 0;
    for (uint32_t e = r32(rdram, a0) & kRam; e && n < 1000u; e = r32(rdram, e + 0x54u) & kRam, ++n) {
        const uint32_t um = 1u; std::memcpy(rdram + ((e + 0x48u) & kRam), &um, 4);
    }
}

// PX21 V80rn: FUNDO das telas (ideia do usuario, 02/12/2026: "recriar so o fundo em 16:9 ou maior e adequar o resto a proporcao").
// Com o Hor+ todo elemento 2D sai na largura certa (x fatorHud); as CAMADAS DE FUNDO (os primeiros elementos da lista que cobrem a
// altura inteira: o fundo do menu, o escurecido da pausa) sao alargadas em volta do centro delas por 1/fatorHud e enchem a tela.
// So logo depois de a funcao do jogo (sub_00106170) recalcular os cantos (os cantos ficam guardados no elemento: alargar de novo
// sem recalcular acumularia). Depois, a arte larga do fundo pode vir pelo pacote de texturas (HD) sem mudar nada aqui.
inline void alargarFundo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, uint32_t a0) {
    if (!px21menu::imagemLarga()) return;
    const float k = px21menu::fatorHud();
    constexpr uint32_t kAlturaCheia = uint32_t(448 * 16 * 0.9); // 1/16 px
    auto cantos = [&](uint32_t e, int32_t &x0, int32_t &x1, int32_t &y0, int32_t &y1) {
        x0 = y0 = INT32_MAX; x1 = y1 = INT32_MIN;
        for (int c = 0; c < 4; ++c) {
            const uint32_t xy = r32(rdram, e + 0xC0u + 16u + 16u * uint32_t(c)); // XYZ3/XYZ3/XYZ2/XYZ2 (+0xD0, +0xE0, +0xF0, +0x100)
            const int32_t x = int32_t(xy & 0xFFFFu), y = int32_t(xy >> 16);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
    };
    auto recalcular = [&](uint32_t e) {
        const R5900Context salvo = *ctx;
        SET_GPR_U32(ctx, 4, e); SET_GPR_U32(ctx, 31, px21end::E_105AE0); ctx->pc = px21end::E_106170; ctx->in_delay_slot = false;
        PX21_FN_106170(rdram, ctx, runtime);
        const bool ok = ctx->pc == px21end::E_105AE0 && r32(rdram, e + 0x48u) == 0u;
        *ctx = salvo;
        return ok;
    };
    // camadas de fundo: os primeiros elementos com a altura inteira; so mexe se algum foi marcado para recalcular
    // V80ry (diagnostico, PX21_DIAG_FUNDO=1): por que cada lista foi ou nao alargada (menu do PC: fundo estreito com faixas pretas)
    
    auto diag = [&](const char *motivo, unsigned n, uint32_t e, int32_t a, int32_t b, int32_t c, int32_t d) {
        };
    uint32_t fundo[16]; unsigned nf = 0; bool algumMarcado = false;
    for (uint32_t e = r32(rdram, a0) & kRam; e && nf < 16u; e = r32(rdram, e + 0x54u) & kRam) {
        if (r64(rdram, e + 0xB0u) != kTagLo || r64(rdram, e + 0xB8u) != kTagHi) { diag("etiqueta diferente", nf, e, 0, 0, 0, 0); break; }
        const bool marcado = r32(rdram, e + 0x48u) != 0u;
        if (marcado && !recalcular(e)) { diag("recalculo falhou", nf, e, 0, 0, 0, 0); break; }
        int32_t x0, x1, y0, y1; cantos(e, x0, x1, y0, y1);
        if (uint32_t(y1 - y0) < kAlturaCheia) { if (nf == 0 || marcado) diag("altura menor (fim das camadas)", nf, e, x0, x1, y0, y1); break; }
        fundo[nf++] = e; algumMarcado |= marcado;
    }
    if (!nf || !algumMarcado) { if (nf) diag("nenhuma camada marcada", nf, 0, 0, 0, 0, 0); return; }
    for (unsigned i = 0; i < nf; ++i) { // todas as camadas saem da funcao do jogo agora (mesma base para o centro)
        const uint32_t um = 1u; std::memcpy(rdram + ((fundo[i] + 0x48u) & kRam), &um, 4);
        if (!recalcular(fundo[i])) return;
    }
    int32_t ux0 = INT32_MAX, ux1 = INT32_MIN;
    for (unsigned i = 0; i < nf; ++i) { int32_t x0, x1, y0, y1; cantos(fundo[i], x0, x1, y0, y1); ux0 = std::min(ux0, x0); ux1 = std::max(ux1, x1); }
    const float largura = float(ux1 - ux0), cheia = 640.0f * 16.0f * k;
    if (largura < cheia * 0.85f || largura > cheia * 1.15f) { diag("largura nao e de tela cheia", nf, 0, ux0, ux1, int32_t(cheia), 0); return; } // nao e um fundo da tela toda
    diag("ALARGADO", nf, 0, ux0, ux1, int32_t(cheia), 0);
    const float centro = 0.5f * float(ux0 + ux1);
    for (unsigned i = 0; i < nf; ++i)
        for (int c = 0; c < 4; ++c) {
            const uint32_t a = fundo[i] + 0xC0u + 16u + 16u * uint32_t(c);
            const uint32_t xy = r32(rdram, a);
            const float x = centro + (float(xy & 0xFFFFu) - centro) / k;
            const uint32_t nx = uint32_t(std::min(65535.0f, std::max(0.0f, std::round(x))));
            const uint32_t novo = (xy & 0xFFFF0000u) | nx;
            std::memcpy(rdram + (a & kRam), &novo, 4);
        }
}

} // namespace px21dois
