#pragma once
// PX21 V80zzh (ideia do usuario, 25/12/2026: "so era para ativar o modelo 3d e textura, o checkpoint so apos derrotar os inimigos"):
// as fases sao divididas em partes (11_02, 11_03...). O jogo CARREGA a proxima cedo (camadas 3 e -3), mas so a LIGA depois da luta: ate la o
// fundo ficava vazio. Ligar (0x1964E0 -> 0x196608) faz tres coisas separadas: poe o cenario (+0x28) numa das 3 vagas de desenho
// (0x266C84, dono em 0x266CB0), registra a colisao (+0x24) e liga os roteiros (+0x2C). Aqui fazemos SO a primeira, assim que a parte termina de
// carregar; o corte pelo campo de visao e o de sempre, peca por peca. Antes de o jogo ligar ou descartar a parte, a vaga e devolvida.
// Desliga com PX21_AREA_ADIANTADA=0. So usa dados do jogo na memoria: serve igual em Windows, Mac e celular.
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void PX21_FN_196710(uint8_t *, R5900Context *, PS2Runtime *);

namespace px21area {
constexpr uint32_t kVagas = px21end::E_266C84, kDonos = px21end::E_266CB0, kGerente = px21end::E_266C78, kPasso = 0x428u;
inline uint32_t le(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFFu), 4); return v; }
inline void poe(uint8_t *ram, uint32_t a, uint32_t v) { std::memcpy(ram + (a & 0x1FFFFFFu), &v, 4); }
inline bool ponteiro(uint32_t p) { return p >= 0x100000u && p < 0x1FFFF00u; }
struct Adiantada { uint32_t area = 0, mapa = 0; };
inline Adiantada (&lista())[2] { static Adiantada l[2]; return l; }

// A cada passo do gerente de partes (entrada de sub_001977C0).
inline void passo(uint8_t *ram) {
    const uint32_t g = le(ram, kGerente); if (!ponteiro(g)) return;
    const uint32_t area[2] = {g + 7u * kPasso + 0x98u, g + 13u * kPasso + 0x98u}; // camadas -3 e 3 (camada + 10)
    for (int i = 0; i < 2; ++i) {
        Adiantada &x = lista()[i]; const uint32_t a = area[i], outra = area[1 - i];
        const uint32_t est = le(ram, a + 0x20u), mapa = le(ram, a + 0x28u);
        if (x.area) { if (x.area == a && x.mapa == mapa) continue; x = {}; }
        const uint32_t bit = 1u << (i ? 13 : 7);
        // V80zzn (usuario 26/12/2026): o paredao da 11_03 fica por cima do caminho da 11_02; o jogo so o mostra depois. Essa parte espera.
        if (std::memcmp(ram + (a & 0x1FFFFFFu), "11_03", 5) == 0) continue;
        // carregada (2), nem ligada (4) nem com cenario posto (8) nem saindo (0x10); nenhum pedido pendente para ela
        if ((est & 0x1Eu) != 2u || !ponteiro(mapa) || ((le(ram, g + 0x70u) | le(ram, g + 0x74u) | le(ram, g + 0x78u) | le(ram, g + 0x7Cu)) & bit)) continue;
        // so no meio da fase: a outra parte esta ligada e com cenario
        if ((le(ram, outra + 0x20u) & 0x0Cu) != 0x0Cu || !ponteiro(le(ram, outra + 0x28u))) continue;
        const uint32_t pecas = le(ram, mapa) & 0xFFFFu; if (!pecas || pecas > 8192u || !ponteiro(le(ram, mapa + 8u))) continue;
        for (uint32_t k = 0; k < 3u; ++k) if (!le(ram, kVagas + 4u * k)) {
            poe(ram, kVagas + 4u * k, mapa); poe(ram, kDonos + 4u * k, a); x = {a, mapa};
            break;
        }
    }
}
// Entrada de sub_001964E0 (o jogo vai ligar a parte): devolve a vaga; a propria rotina poe o cenario de novo em seguida, no mesmo passo.
inline void antesDeLigar(uint8_t *ram, uint32_t a) {
    for (Adiantada &x : lista()) if (x.area && x.area == a) {
        for (uint32_t k = 0; k < 3u; ++k) if (le(ram, kVagas + 4u * k) == x.mapa && le(ram, kDonos + 4u * k) == a) { poe(ram, kVagas + 4u * k, 0u); poe(ram, kDonos + 4u * k, 0u); }
        x = {};
    }
}
// Entrada de sub_00196578 (o jogo vai descartar a parte sem ter ligado): a rotina original de tirar o cenario (0x196710) limpa as vagas e as
// marcas presas as pecas. Sem colisao (+0x24 zerado so durante a chamada: ela nunca foi registrada).
inline void antesDeDescartar(uint8_t *ram, R5900Context *ctx, PS2Runtime *rt, uint32_t a) {
    for (Adiantada &x : lista()) if (x.area && x.area == a) {
        const bool mesma = le(ram, a + 0x28u) == x.mapa; x = {}; if (!mesma) return;
        const uint32_t est = le(ram, a + 0x20u), col = le(ram, a + 0x24u), rot = le(ram, px21end::E_222594) + 0x2014u, masc = le(ram, rot);
        poe(ram, a + 0x20u, est | 0x0Cu); poe(ram, a + 0x24u, 0u);
        R5900Context c = *ctx; SET_GPR_U32(&c, 4, a); SET_GPR_U32(&c, 29, (GPR_U32(ctx, 29) - 0x200u) & ~0xFu); c.pc = px21end::E_196710;
        PX21_FN_196710(ram, &c, rt);
        poe(ram, a + 0x20u, est); poe(ram, a + 0x24u, col); poe(ram, rot, masc);
    }
}
} // namespace px21area
