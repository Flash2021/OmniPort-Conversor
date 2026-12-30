// PX21 V80pb (etapa 6, fechamento do brilho, junto da 17/18): BRILHO DO POWER-UP COMO BLOOM DE PC, DIRETO DO EE.
//
// Quem monta o brilho no EE e sub_00151770 (chamada por sub_00143D58 em 0x1448a4 com objeto+0x4D0/0x4E0/0x4F0/0x500/0x510 e
// o float objeto+0x520; os comandos de script ass_SetIBloom* gravam esses vetores). Ela:
//   - calcula a paleta (256 cores) a partir de +0x4D0 em objeto+0x2280 (VU0 macro) e manda como imagem (func_14FD20);
//   - grava 5 vetores (TOP+0..4 = +0x4E0, +0x4F0, +0x500, +0x510, (1, 10, 1, +0x520)) e o ITOP (= +0x4DC != 0);
//   - referencia dados FIXOS do executavel (0x102910..0x104500: os pacotes da VU1 da familia 4 com MSCAL 0x40 + 4 MSCNT).
// Ou seja: o brilho inteiro = dados fixos + 5 vetores + paleta + 1 bit. O caminho de antes (V80im/V80in/V80nu) refazia no PC a
// conta da VU1, gerava o pacote do GS (~221 KB por quadro) e o decifrava de novo para achar os parametros.
//
// Aqui (PX21_BLOOM_PC=1): a funcao do EE roda como sempre (ela mesma calcula a paleta); na SAIDA o trecho que ela gravou na
// lista vira so a MARCA (px21quadro) + um 'next' para a etiqueta final dela (a volta do microprograma normal). Os parametros
// sao lidos direto do objeto (vetores e paleta, a mesma conta do preparo 0x0040 da VU1) e a marca chama `desenhar()` no
// renderizador, na mesma posicao da lista (o atraso de 1 quadro do PS2 fica igual: os parametros sao os do quadro em que a
// lista foi montada). O desenho (ps2_memory.cpp) faz, sem nenhum pacote:
//   1. mascara (fbp 441) e resultado (fbp 371) pelo shader de 2 passadas que ja existia (V80im/V80np);
//   2. cascata (0x03e0/0x0428): 3 reducoes e 3 ampliacoes com mistura Cd*FIX+Cs em cada imagem (371 sempre; 441 se ITOP);
//   3. soma na tela (fbp 80): Cs*cor + Cd*FIX (0x0500);
//   4. o estado do GS que o brilho deixaria (para os trechos que ainda o leem).
// A geometria (faixas de 32 pixels) e as constantes de registro vem dos dados fixos, conferidos pela assinatura (FNV) na
// memoria do jogo antes de cada uso; diferente -> nada muda (o caminho de antes segue).
// PX21_BLOOM_PC=0/ausente: caminho de antes. PX21_BLOOM_CONFERE=1 (diagnostico): nao troca a lista; compara os parametros
// calculados aqui com os que o caminho de antes achou no pacote (a/b/c, paleta, cores e FIX da cascata/soma).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include "runtime/reescrita/px21_tempo_pc.h"
#include "runtime/reescrita/px21_quadro_nativo.h"
#include "runtime/reescrita/px21_brilho_f4.h"
#include "runtime/reescrita/px21_fluxo_nativo.h" // V80ug

namespace px21bloom {

constexpr uint32_t kRam = (32u << 20) - 1u;
constexpr uint32_t kFixo = px21end::E_102910, kFixoFim = px21end::E_104500;      // pacotes fixos da familia 4 (VIF: UNPACK/MSCAL/MSCNT)
constexpr uint64_t kFixoFnv = 0x1ec4b34276bb59b4ull;              // FNV-1a de 0x102910..0x1044ff (SLUS_216.61)
constexpr uint32_t kMpg = px21end::E_2144C0;                               // 1a etiqueta da funcao: ref do microprograma da familia 4

// Parametros do brilho de um quadro (os registros que o preparo 0x0040 da VU1 deixaria)
struct Params {
    int32_t v10[3] = {}, v11[3] = {}, v12[3] = {};  // TOP+0..2 .xyz * .w * 128, 0..255, truncado
    int32_t v13[4] = {}, v14[4] = {};               // TOP+3, TOP+4 * 128, <= 255, truncado
    bool itop = false;                              // segunda imagem (fbp 441) na cascata/soma
    uint32_t pal[256] = {};                         // paleta na ordem do indice (CSM1)
};


inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }
inline void w64(uint8_t *m, uint32_t a, uint64_t v) { std::memcpy(m + (a & kRam & ~7u), &v, 8); }
inline float rf(const uint8_t *m, uint32_t a) { float f; std::memcpy(&f, m + (a & kRam & ~3u), 4); return f; }

// assinatura dos dados fixos (uma vez por geracao de codigo/memoria: so muda se o jogo trocar o executavel)
inline bool fixosOk(const uint8_t *m) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t a = kFixo; a < kFixoFim; ++a) { h ^= m[a]; h *= 0x100000001b3ull; }
    return h == kFixoFnv;
}

inline int32_t ftoi0(float f) { // FTOI0 da VU: trunca e satura
    if (!(f > -2147483648.0f)) return INT32_MIN;
    if (!(f < 2147483647.0f)) return INT32_MAX;
    return int32_t(f);
}
// a mesma conta do preparo 0x0040 (px21_f4_leitor.h), a partir dos 5 vetores
inline void preparo(const float T[5][4], Params &P) {
    float v[5][4];
    std::memcpy(v, T, sizeof v);
    for (int k = 0; k < 3; ++k) v[k][3] *= 128.0f;
    for (int k = 3; k < 5; ++k) for (int c = 0; c < 4; ++c) v[k][c] *= 128.0f;
    for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) { float x = v[k][c] * v[k][3]; x = x > 0.0f ? x : 0.0f; x = x < 255.0f ? x : 255.0f; v[k][c] = x; }
    for (int k = 3; k < 5; ++k) for (int c = 0; c < 4; ++c) v[k][c] = v[k][c] < 255.0f ? v[k][c] : 255.0f;
    int32_t *xyz[3] = {P.v10, P.v11, P.v12};
    for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) xyz[k][c] = ftoi0(v[k][c]);
    for (int c = 0; c < 4; ++c) { P.v13[c] = ftoi0(v[3][c]); P.v14[c] = ftoi0(v[4][c]); }
}

constexpr uint32_t kAnel = 4u;
struct Estado {
    bool pendente = false;
    uint32_t lista = 0, c0 = 0, objeto = 0, pv[5] = {};
    float f520 = 0.0f;
    std::atomic<uint64_t> chamadas{0}, foraPadrao{0}, desenhos{0}, falhas{0};
    std::atomic<uint64_t> conferidos{0}, diferentes{0};
    std::mutex mx; Params anel[4]; uint32_t nAnel = 0; // conferencia: parametros dos ultimos quadros (a lista e desenhada depois)
};
inline Estado &estado() { static Estado e; return e; }


// Desenho no renderizador (ps2_memory.cpp). false = algo recusou (o brilho deste quadro nao sai; contado).
bool desenhar(px21quadro::Destino &d, const Params &P);

// Parametros direto do objeto (chamado na saida: a paleta em objeto+0x2280 ja foi calculada pela propria funcao)
inline void lerParametros(const uint8_t *m, const Estado &e, Params &P) {
    float T[5][4];
    for (int k = 0; k < 4; ++k) for (int c = 0; c < 4; ++c) T[k][c] = rf(m, e.pv[1 + k] + uint32_t(c) * 4u);
    T[4][0] = 1.0f; T[4][1] = 10.0f; T[4][2] = 1.0f; T[4][3] = e.f520; // 0x1519f4..0x151a94: (1.0, 10.0, 1.0, $f20)
    preparo(T, P);
    // c.eq.s de +0x4DC com 0.0 (0x151ab4, t3 = 0 no atraso, 1 se diferente); no EE o expoente 0 (denormal) vale zero
    P.itop = (r32(m, e.pv[0] + 12u) & 0x7F800000u) != 0u;
    // objeto+0x2280 ja esta na ordem do indice (a cor i em +4i; quem troca os bits 3/4 para a imagem CSM1 e o envio, func_14FD20):
    // conferido no teste 094625 (0 cores diferentes sem a troca, 96 com ela)
    const uint32_t pal = e.objeto + 0x2280u;
    for (int i = 0; i < 256; ++i) P.pal[i] = r32(m, pal + uint32_t(i) * 4u);
}

// Entrada de sub_00151770: a0 = objeto, a1 = lista (cursor em +0), a2/a3/t0/t1/t2 = vetores, $f12 = objeto+0x520
inline void entrada(const uint8_t *m, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t t0, uint32_t t1, uint32_t t2, float f12) {
    Estado &e = estado();
    e.pendente = false;
    e.chamadas.fetch_add(1, std::memory_order_relaxed);
    if ((a1 & 3u) || a1 >= (32u << 20)) { e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return; }
    const uint32_t c0 = r32(m, a1);
    if ((c0 & 15u) || c0 >= (32u << 20)) { e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return; }
    static const bool fixos = fixosOk(m);
    if (!fixos) {  return; }
    e.lista = a1; e.c0 = c0; e.objeto = a0 & kRam;
    e.pv[0] = a2 & kRam; e.pv[1] = a3 & kRam; e.pv[2] = t0 & kRam; e.pv[3] = t1 & kRam; e.pv[4] = t2 & kRam;
    e.f520 = f12;
    e.pendente = true;
}

// Saida (antes do jr $ra): confere o trecho gravado (ref do microprograma ... ref dos dados fixos ... ref final) e o troca
inline void saida(uint8_t *m) {
    Estado &e = estado();
    if (!e.pendente) return;
    e.pendente = false;
    const uint32_t c0 = e.c0, fim = r32(m, e.lista);
    if ((fim & 15u) || fim < c0 + 64u || fim - c0 > 0x10000u) { e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return; }
    const uint32_t ultima = fim - 16u;
    // 1a etiqueta: ref do microprograma 0x2144C0; ultima: ref (volta do microprograma normal) com FLUSHA
    if (((r32(m, c0) >> 28) & 7u) != 3u || r32(m, c0 + 4u) != kMpg || ((r32(m, ultima) >> 28) & 7u) != 3u || r32(m, ultima + 12u) != 0x13000000u) {
        e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return;
    }
    // caminho da cadeia ate a ultima etiqueta (so ref e cnt) e a ref dos dados fixos com ITOP + UNPACK no lugar certo
    bool viuFixo = false;
    uint32_t t = c0;
    for (int k = 0; k < 64 && t < ultima; ++k) {
        const uint32_t lo = r32(m, t), id = (lo >> 28) & 7u, qwc = lo & 0xFFFFu;
        if (id == 3u) { if (r32(m, t + 4u) == kFixo && qwc == ((kFixoFim - kFixo + 15u) >> 4) && r32(m, t + 12u) == 0x6CE38006u) viuFixo = true; t += 16u; }
        else if (id == 1u) t += 16u + qwc * 16u;
        else break;
    }
    if (t != ultima || !viuFixo) { e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return; }
    Params P;
    lerParametros(m, e, P);
    px21quadro::OrigemV80ip og(0);
    const uint32_t id = px21quadro::registrar([P](px21quadro::Destino &d) {
        Estado &s = estado();
        if (desenhar(d, P)) s.desenhos.fetch_add(1, std::memory_order_relaxed);
        else s.falhas.fetch_add(1, std::memory_order_relaxed);
    });
    uint32_t c = c0;
    w64(m, c, 0x10000001ull); w64(m, c + 8u, 0); c += 16u;            // cnt 1 QW, VIF NOP/NOP
    c = px21quadro::gravarMarca(m, c, id);                              // a marca (4 NOPs do VIF com o id)
    w64(m, c, (uint64_t(ultima) << 32) | 0x20000000ull); w64(m, c + 8u, 0); // next 0 QW -> ultima etiqueta, VIF NOP/NOP
    
}

// PX21 V80ug: paleta do brilho (256 cores) a partir da cor do objeto: rampa de cinza e de transparencia, as mesmas contas da original (151770)
inline void paleta(const float c[4], uint32_t out[256]) {
    const float x = c[0] * 255.0f, z = c[2] * 255.0f;
    const auto nivel = [](float i, float ini, float mul) { const float v = mul * (i - ini); return uint32_t(ftoi0(v > 0.0f ? (v < 255.0f ? v : 255.0f) : 0.0f)); };
    for (int i = 0; i < 256; ++i) {
        const uint32_t a = nivel(float(i), x, c[1]), y = nivel(float(i), z, c[3]);
        out[i] = (((a + 1u) >> 1) << 24) | y | (y << 8) | (y << 16);
    }
}
// Depois de entrada(): true = o brilho foi pedido direto, sem escrever na lista (a funcao original nem roda)
inline bool direto(uint8_t *m) {
    Estado &e = estado();
    if (!e.pendente || px21fluxo::modo() != 1) return false;
    e.pendente = false;
    float c[4]; for (int k = 0; k < 4; ++k) c[k] = rf(m, e.pv[0] + uint32_t(k) * 4u);
    uint32_t pal[256]; paleta(c, pal); std::memcpy(m + ((e.objeto + 0x2280u) & kRam), pal, sizeof pal);
    Params P; lerParametros(m, e, P);
    px21quadro::OrigemV80ip og(0);
    const uint32_t id = px21quadro::registrar([P](px21quadro::Destino &d) {
        Estado &s = estado();
        if (desenhar(d, P)) s.desenhos.fetch_add(1, std::memory_order_relaxed); else s.falhas.fetch_add(1, std::memory_order_relaxed);
    });
    px21fluxo::pedir(m, e.lista - 0x60u, px21fluxo::kBrilho, {{true, 0, id}}); // a lista fica em contexto+0x60
    
    return true;
}
// PX21_BLOOM_PALETA_CONFERE=1: a original roda e a paleta dela e comparada com a de cima
inline void conferirPaleta(const uint8_t *m) {
    const Estado &e = estado(); if (!e.pendente) return;
    static uint64_t iguais = 0, diferentes = 0; float c[4]; for (int k = 0; k < 4; ++k) c[k] = rf(m, e.pv[0] + uint32_t(k) * 4u);
    uint32_t pal[256], n = 0; paleta(c, pal); for (uint32_t i = 0; i < 256u; ++i) if (pal[i] != r32(m, e.objeto + 0x2280u + i * 4u)) { ++n; }
    ++(n ? diferentes : iguais); 
}

} // namespace px21bloom
