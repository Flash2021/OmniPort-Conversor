// PX21 V80fq (etapa 5f / adianta parte da 6): COPIA DA CENA DO BRILHO DO POWER-UP DIRETO DO EE PARA A PLACA.
//
// sub_00154120 (chamada todo quadro por sub_00143D58 em 0x1449a4) comeca gravando na lista de DMA um 'ref' para o
// pacote fixo 0x101B00 (51 QW): A+D com XYOFFSET_2, SCISSOR_2 640x448, CLAMP_2, TEST_2, ZBUF_2, PRIM (sprite, ctx 2),
// TEX1_2, TEX0_2 (tbp 2560 = fbp 80, a cena) e FRAME_2 = fbp 371, mais 20 SPRITEs 32x448: copia a cena para fbp 371.
// Depois percorre 8 camadas de brilho (float em objeto+0x61C+i*0x60; 0 = camada desligada) e so as ligadas leem fbp 371.
// fbp 371 (11872..16351) fica EM CIMA da area de texturas: com a copia, as texturas T4 enviadas no quadro seguinte
// caiam em paginas desenhadas pela placa e cada uma forcava uma descida (espera da GPU): 16-20 por quadro = queda de FPS
// (CONTINUIDADE 64.212).
//
// Com PX21_COPIA_BRILHO=1 (e o quadro nativo, PX21_QUADRO_NATIVO=1), quando as 8 camadas estao desligadas (ninguem le a
// copia neste quadro):
//   1. na entrada, grava na lista a MARCA (px21_quadro_nativo.h): o comando copia a cena (alvo fbp 80) para uma textura
//      propria da placa (Destino::copiarAlvo, chave 1) - nada passa pela VRAM imitada nem marca paginas;
//   2. grava um bloco com os mesmos 9 registradores A+D do pacote fixo (estado que a copia deixaria no GS, para os
//      trechos ainda nao migrados), sem os sprites;
//   3. na saida, troca o 'ref' da copia por 'cnt' de 0 QW com NOP/NOP (a copia nao vai ao GS).
// Com alguma camada ligada, a funcao roda como antes (o brilho ainda e feito pelo GS nativo ate a etapa 6).
// Qualquer coisa fora do padrao (pacote fixo diferente, cursor fora da RAM, etiqueta da copia diferente) -> nada muda.
// Coletor de texturas: nao muda (os envios sao os mesmos; so deixam de forcar descidas).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_chaves.h"
#include <atomic>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "runtime/reescrita/px21_quadro_nativo.h"

namespace px21brilho {

constexpr uint32_t kRam = (32u << 20) - 1u;
constexpr uint32_t kPacote = px21end::E_101B00;       // pacote fixo da copia (no executavel)
constexpr uint32_t kChaveCopia = 1u;          // Destino::copiarAlvo: textura propria da copia da cena
constexpr uint8_t kRegs[9] = {0x19, 0x41, 0x09, 0x48, 0x4F, 0x00, 0x15, 0x07, 0x4D};

inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline uint64_t r64(const uint8_t *m, uint32_t a) { uint64_t v; std::memcpy(&v, m + (a & kRam & ~7u), 8); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }
inline void w64(uint8_t *m, uint32_t a, uint64_t v) { std::memcpy(m + (a & kRam & ~7u), &v, 8); }


struct Estado {
    bool pendente = false;
    uint32_t tagCopia = 0;
    std::atomic<uint64_t> chamadas{0}, naPlaca{0}, foraPadrao{0}, copias{0}, falhas{0};
    std::chrono::steady_clock::time_point proximo = std::chrono::steady_clock::now() + std::chrono::seconds(10);
};
inline Estado &estado() { static Estado e; return e; }


// Pacote fixo como o visto no executavel: GIFtag A+D nloop 9 e os 9 registradores na ordem, FRAME_2 = fbp 371.
inline bool pacoteOk(const uint8_t *m) {
    if (r64(m, kPacote) != 0x1000000000000009ull || r64(m, kPacote + 8u) != 0xEull) return false;
    for (uint32_t k = 0; k < 9u; ++k)
        if (r64(m, kPacote + 16u + k * 16u + 8u) != kRegs[k]) return false;
    return r64(m, kPacote + 16u + 8u * 16u) == 0x00000000000A0173ull;
}

// Entrada de sub_00154120 (antes do prologo): objeto = a0, lista = a1 (cursor em +0).
inline void entrada(uint8_t *m, uint32_t objeto, uint32_t lista) {
    Estado &e = estado();
    e.pendente = false;
    e.chamadas.fetch_add(1, std::memory_order_relaxed);
    for (uint32_t i = 0; i < 8u; ++i) // c.eq.s com 0.0 (+0 e -0); qualquer outro valor = camada ligada (conservador)
        if (r32(m, objeto + 0x61Cu + i * 0x60u) & 0x7FFFFFFFu) {  return; }
    const uint32_t c0 = r32(m, lista);
    if (!pacoteOk(m) || (c0 & 15u) || c0 >= (32u << 20) || (lista & 3u) || lista >= (32u << 20)) {
        e.foraPadrao.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // Origem e tamanho da copia lidos do proprio pacote: TEX0_2 (k=7) e SCISSOR_2 (k=1).
    const uint64_t tex0 = r64(m, kPacote + 16u + 7u * 16u), sc = r64(m, kPacote + 16u + 1u * 16u);
    const uint32_t tbp = uint32_t(tex0 & 0x3FFFu), tbw = uint32_t((tex0 >> 14) & 0x3Fu), psm = uint32_t((tex0 >> 20) & 0x3Fu);
    const uint32_t x0 = uint32_t(sc & 0x7FFu), x1 = uint32_t((sc >> 16) & 0x7FFu), y0 = uint32_t((sc >> 32) & 0x7FFu), y1 = uint32_t((sc >> 48) & 0x7FFu);
    if ((tbp & 31u) || !tbw || x1 < x0 || y1 < y0) { e.foraPadrao.fetch_add(1, std::memory_order_relaxed); return; }
    px21quadro::Alvo origem;
    origem.fbp = tbp >> 5; origem.fbw = tbw; origem.psm = psm;
    const uint32_t w = x1 - x0 + 1u, h = y1 - y0 + 1u;
    px21quadro::OrigemV80ip ogV80ip(5); // V80ip
    const uint32_t id = px21quadro::registrar([origem, x0, y0, w, h](px21quadro::Destino &d) {
        Estado &s = estado();
        if (d.copiarAlvo(origem, int(x0), int(y0), w, h, kChaveCopia)) s.copias.fetch_add(1, std::memory_order_relaxed);
        else s.falhas.fetch_add(1, std::memory_order_relaxed);
    });
    uint32_t c = c0;
    w64(m, c, 0x10000001ull); w64(m, c + 8u, 0); c += 16u;                               // cnt 1 QW, VIF NOP/NOP
    c = px21quadro::gravarMarca(m, c, id);                                              // a marca
    w64(m, c, 0x1000000Aull); w32(m, c + 8u, 0x13000000u); w32(m, c + 12u, 0x5000000Au); c += 16u; // cnt 10 QW, FLUSHA, DIRECT 10
    w64(m, c, 0x1000000000008009ull); w64(m, c + 8u, 0xEull); c += 16u;                 // GIFtag A+D nloop 9, EOP
    for (uint32_t k = 0; k < 9u; ++k, c += 16u) {                                       // os 9 registradores do pacote
        w64(m, c, r64(m, kPacote + 16u + k * 16u));
        w64(m, c + 8u, r64(m, kPacote + 16u + k * 16u + 8u));
    }
    w32(m, lista, c);
    // objeto+0x630/0x634: flags lidos entre a copia e as camadas (sem desenho em fbp 371 na rajada 012803); so conta.
    e.tagCopia = c;
    e.pendente = true;
}

// Saida de sub_00154120 (antes do jr $ra): troca o 'ref' da copia, gravado pela funcao no cursor que deixamos.
inline void saida(uint8_t *m) {
    Estado &e = estado();
    if (!e.pendente) return;
    e.pendente = false;
    const uint32_t t = e.tagCopia;
    if (r32(m, t) == 0x30000033u && r32(m, t + 4u) == kPacote && r32(m, t + 8u) == 0x13000000u && r32(m, t + 12u) == 0x50000033u) {
        w64(m, t, 0x10000000ull); // cnt 0 QW
        w64(m, t + 8u, 0);        // VIF NOP/NOP
        e.naPlaca.fetch_add(1, std::memory_order_relaxed);
    }
}

} // namespace px21brilho
