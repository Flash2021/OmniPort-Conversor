// PX21 V80sr (etapa 10; pedido do usuario 06/12/2026: "consegue ja fazer a correcao dessa logica do Viktor? nao tem problema se isso
// e uma falha do original ou nao"). VIKTOR INVISIVEL: o teleporte dele preso no meio.
//
// O que a caixa-preta (V80sb) mostrou no teste 211310 (F12 com ele invisivel e depois visivel):
//   teleporte normal (batidas 7678..7720): comeca (nativa 0x169208 @f518) -> ENCOLHE 8 passos (ass_ScaleY/X/Z: X,Z -> ~0, Y -> ~2,3)
//     -> anda para o lugar novo (RndF/MoveForward/TurnToStratY + 0x169208) -> CRESCE 8 passos (ScaleY/X/Z de volta a 1).
//   no defeito (6890..7415): o teleporte comecou NO MEIO DE UM ATAQUE (estado do AnimPlaying@db10, logo depois do sorteio do golpe);
//     ele encolheu, mas a continuacao (andar e crescer) so roda no estado de espera (AnimPlaying@d1b8): ficou ~500 batidas lutando
//     ESPREMIDO (memoria dele: +0xF0 = -0,066, +0xF4 = 2,33, +0xF8 = -0,066) = invisivel e sem levar dano, ate outro teleporte.
//   Tambem aparecia a 30 FPS com a "60 FPS Logic" desligada: nao e do tempo; pode ser do proprio jogo.
//
// Correcao (so para o script de nome exato "Viktor"): a cada nativa do script dele (gancho px21DiagNativaV80rx, sub_00193B00) le a
// escala. Se ele esta ENCOLHIDO (|X| e |Z| < 0,2) e nenhuma nativa de escala (ScaleX 0x1689A8, ScaleY 0x168A20, ScaleZ 0x168A98) foi
// chamada ha mais de 1,5 s (o teleporte normal cresce ~0,7 s depois de encolher), a escala volta a 1 em 0,27 s (8 tiques a 30/s,
// como o crescer do jogo), escrevendo os MESMOS campos que as nativas do jogo escrevem:
//   - entidade +0xF0/+0xF4/+0xF8 (X, Y, Z), +0xFC = maior dos tres (0x10C1D8: max.s), +0x0C bit 0x4 = "tem escala" (limpo se 1,1,1),
//     +0x1D0 bit 0x08000000 (as nativas ligam);
//   - o filho em +0x28C (se houver): escala do pai x float +0x290, como a ScaleX faz (vmulx), com o mesmo +0xFC/+0x0C.
// Se o jogo chamar uma nativa de escala no meio (teleporte de verdade), a correcao para na hora.
// PX21_VIKTOR_ESCALA=0 desliga. Aviso [PX21-VIKTOR-V80sr] no log a cada correcao. Portavel (C++17, so memoria do jogo).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace px21viktor {


constexpr uint32_t kRam = 0x1FFFFFFu;
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }
inline float rf(const uint8_t *m, uint32_t a) { float f; std::memcpy(&f, m + (a & kRam & ~3u), 4); return f; }
inline void wf(uint8_t *m, uint32_t a, float f) { std::memcpy(m + (a & kRam & ~3u), &f, 4); }

using Relogio = std::chrono::steady_clock;
struct Estado {
    uint32_t registro = 0; bool ehViktor = false;          // script da entidade (+0x1E8) e se o nome e "Viktor"
    Relogio::time_point ultimaEscala{};  bool temEscala = false; // ultima nativa de escala do proprio jogo
    bool corrigindo = false; Relogio::time_point inicio{}; float de[3] = {1, 1, 1};
};
inline std::unordered_map<uint32_t, Estado> &ents() { static std::unordered_map<uint32_t, Estado> m; return m; }

inline bool nomeViktor(const uint8_t *ram, uint32_t reg) {
    const uint32_t r = reg & kRam;
    if (r < 0x100000u || r >= 0x1FFFF00u) return false;
    const uint32_t pn = r32(ram, r + 4u) & kRam;
    if (pn < 0x100000u || pn >= 0x1FFFF00u) return false;
    return std::memcmp(ram + pn, "Viktor", 7) == 0; // nome exato (com o zero final): nao pega ViktorSpawner etc.
}

// escreve a escala (x, y, z) na entidade como as nativas do jogo (e no filho +0x28C com o fator +0x290)
inline void escrever(uint8_t *ram, uint32_t ent, const float s[3]) {
    auto umObjeto = [&](uint32_t o, float x, float y, float z) {
        wf(ram, o + 0xF0u, x); wf(ram, o + 0xF4u, y); wf(ram, o + 0xF8u, z);
        wf(ram, o + 0xFCu, std::max(std::max(y, x), z));                       // 0x10C1D8: max.s(max.s(y, x), z)
        uint32_t fl = r32(ram, o + 0x0Cu);
        fl = (x == 1.0f && y == 1.0f && z == 1.0f) ? (fl & ~0x4u) : (fl | 0x4u); // 0x10C1D8: bit 0x4 = tem escala
        w32(ram, o + 0x0Cu, fl);
        wf(ram, o + 0x100u, rf(ram, px21end::E_239308));                                  // 0x10C1D8: +0x100 = float [0x240000-0x6CF8] (V80sr2)
    };
    umObjeto(ent, s[0], s[1], s[2]);
    w32(ram, ent + 0x1D0u, r32(ram, ent + 0x1D0u) | 0x08000000u);             // as nativas ScaleX/Y/Z ligam este bit
    const uint32_t filho = r32(ram, ent + 0x28Cu) & kRam;
    if (filho >= 0x100000u && filho < 0x1FFFF00u) {
        const float f = rf(ram, ent + 0x290u);
        umObjeto(filho, s[0] * f, s[1] * f, s[2] * f);                          // ScaleX: filho = escala do pai x +0x290 (vmulx)
    }
}

// a cada nativa chamada pelo script de uma entidade (thread do EE, antes da nativa rodar)
inline void nativa(uint8_t *ram, uint32_t ent, uint32_t fn) {
    if (!ram || !ent) return;
    Estado &E = ents()[ent];
    const uint32_t reg = r32(ram, ent + 0x1E8u);
    if (reg != E.registro) { E = Estado{}; E.registro = reg; E.ehViktor = nomeViktor(ram, reg); } // entidade nova/reaproveitada
    if (!E.ehViktor) return;
    const auto agora = Relogio::now();
    if (fn == px21end::E_1689A8 || fn == px21end::E_168A20 || fn == px21end::E_168A98) { // o jogo mexeu na escala: e ele quem manda
        E.ultimaEscala = agora; E.temEscala = true; E.corrigindo = false; return;
    }
    const float x = rf(ram, ent + 0xF0u), y = rf(ram, ent + 0xF4u), z = rf(ram, ent + 0xF8u);
    if (!E.corrigindo) {
        const bool encolhido = std::fabs(x) < 0.2f && std::fabs(z) < 0.2f;
        if (!encolhido || !E.temEscala) return;
        if (std::chrono::duration<float>(agora - E.ultimaEscala).count() < 1.5f) return; // teleporte normal ainda pode crescer
        E.corrigindo = true; E.inicio = agora; E.de[0] = x; E.de[1] = y; E.de[2] = z;
        // V80sr2: tambem os campos que diferiam entre invisivel e visivel nos F12 (+0x15C = 0 invisivel / 1 visivel; +0x0C; +0x1D0;
        // +0x100), para saber de uma vez, se ele voltar sem levar dano, qual campo falta
    }
    const float k = std::min(1.0f, std::chrono::duration<float>(agora - E.inicio).count() / 0.27f);
    float s[3]; for (int i = 0; i < 3; ++i) s[i] = (k >= 1.0f) ? 1.0f : E.de[i] + (1.0f - E.de[i]) * k;
    escrever(ram, ent, s);
    if (k >= 1.0f) { E.corrigindo = false; E.temEscala = false;
        }
}

} // namespace px21viktor
