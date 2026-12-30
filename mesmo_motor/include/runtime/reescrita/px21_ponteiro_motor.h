#pragma once
// a parte do mouse que mexe nos roteiros dos menus deste motor
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_menu.h"
#include "runtime/reescrita/px21_ponteiro.h"
#include <cstdio>
namespace px21ponteiro {
constexpr uint32_t kMapa = 0x950b2e81u;
constexpr uint32_t kCursor = 0xfa059828u; // hash do nome (registro +0x10) do WiiMenuCursor
// as telas que criam (ass_SpawnLastS) ou procuram (ass_FirstStratN) o ponteiro, todas com "se plataforma != Wii, pula"
struct Tela { uint32_t hash; const char *nome; int var; }; // var = variavel do roteiro que guarda o ponteiro (-1: a tela cria o dela)
constexpr Tela kTelas[] = {{kCursor, "WiiMenuCursor", -1}, {0xf9405d6cu, "Ben10MainMenu", -1}, {0x28239e4du, "PauseMenu", -1}, {0xdaef717cu, "Ben10NewGame", 0x14}, {0xe5d4489fu, "Ben10LoadGame", 0x13},
                           {0x3b77d75au, "Ben10OptionsScreen", 0x18}, {0x68c6f42cu, "Ben10InGameOptionsScreen", 0x16}, {0x245e0632u, "Ben10OptionsScreenAudio", 0x14}, {0xa0612080u, "Menu", 0x14},
                           {0x69cc456fu, "Ben10ExtrasScreen", 0x0C}}; // V80zzj: extras
constexpr int kQuantas = int(sizeof kTelas / sizeof kTelas[0]);
// PX21 V80zzs (pedido do usuario 26/12/2026): a barra com o nome da fase no NOROESTE fica 100 pontos a direita (tabela do roteiro do mapa: 0, 100, 0, 0, 0) e
// mesmo assim cobre a foto da caveira; em 4:3 ela ja sai cortada na direita, nao ha para onde ir. Em tela larga ha: anda ate 162 (a foto fica livre), sem
// passar da borda. O valor e trocado no proprio roteiro antes de ele montar a tabela; barra e texto leem o mesmo numero. 4:3: o do jogo.
inline void barraNoroeste(uint8_t *ram, uint32_t reg) {
    static uint32_t cod = 0, onde = 0;
    const auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    const auto aqui = [&](uint32_t a) { return r32(a) == 0x41000501u && r32(a + 8u) == 0x41000601u && r32(a + 12u) == 0xC3480000u; };
    const uint32_t c = r32(reg + 0xCu) & 0x1FFFFFFu; if (c < 0x100000u || c > 0x1FE0000u) return;
    if (c != cod || (onde && !aqui(onde))) { cod = c; onde = 0; for (uint32_t a = c; a < c + 0x8000u; a += 4u) if (aqui(a) && r32(a + 4u) == 0x42C80000u) { onde = a; break; } }
    if (!onde) return;
    constexpr float x = 0.0f; // V80zzv (escolha do usuario 26/12/2026): no centro, como nas outras regioes; a barra passa na frente das fotos (px21_2d_direto.h barraNaFrente)
    std::memcpy(ram + ((onde + 4u) & 0x1FFFFFCu), &x, 4);
    static bool disse = false; if (!disse) { disse = true; }
}
// V80zzh (usuario 25/12/2026: mouse so funcionava no menu inicial): o mapa e os extras nunca criam o ponteiro, e na fase ele podia sumir com a tela que o
// criou. A cada passo de um menu que o aceita: ha um ponteiro vivo? Se nao, nasce um como filho do menu (sai junto com ele); a variavel do menu aponta para ele.
inline bool &criando() { static bool v = false; return v; }
// a cada vez que um roteiro comeca a rodar (entrada de sub_00193B00): a criacao do ponteiro e a 1a instrucao da tela, a comparacao tem de estar trocada antes. O roteiro e
// recarregado ao trocar de area (as vezes no mesmo endereco), por isso as palavras sao conferidas toda vez que um destes tres roda.
inline void nativa(uint8_t *ram, uint32_t ent) {
    const auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    const uint32_t reg = r32(ent + 0x1E8u) & 0x1FFFFFFu; if (reg < 0x100000u) return;
    const uint32_t h = r32(reg + 0x10u);
    if (h == kMapa) { mapaVisto().store(agora(), std::memory_order_relaxed); barraNoroeste(ram, reg); return; } // V80zzj
    int qual = 0; while (qual < kQuantas && kTelas[qual].hash != h) ++qual;
    if (qual == kQuantas) return;
    if (!ligado() || kTelas[qual].hash == 0xa0612080u) return; // o "Menu" (pausa, mapa, extras) nao compara a plataforma
    const uint32_t plat = r32(r32(px21end::E_222594) + 0x1004u + 0x1Du * 4u); if (plat > 0xFFu) return; // campo 0x1D das globais dos roteiros
    struct Feito { uint32_t cod = 0, end[3] = {}; int n = 0; };
    static Feito feitos[kQuantas]; Feito &F = feitos[qual];
    const uint32_t cod = r32(reg + 0xCu) & 0x1FFFFFFu; if (cod < 0x100000u || cod > 0x1FF0000u) return;
    if (F.cod == cod && F.n) { bool ok = true; for (int i = 0; i < F.n; ++i) ok &= (r32(F.end[i]) & 0xFF0000FFu) == (0xD1000000u | plat); if (ok) return; }
    F.cod = cod; F.n = 0;
    const auto w32 = [ram](uint32_t a, uint32_t v) { std::memcpy(ram + (a & 0x1FFFFFCu), &v, 4); };
    for (uint32_t a = cod; a < cod + (h == kCursor ? 0x1E0u : 0x2000u) && F.n < 3; a += 4u) {
        const uint32_t p = r32(a), q = r32(a + 4u);
        if (h == kCursor && p == 0x3911FF04u) w32(a, 0x3911FF08u); // o ponteiro seguia a mao com atraso (metade do caminho por quadro): o mouse e exato
        if (h == kCursor && p == 0x7A03000Eu && q == 0x320BFF00u) w32(a + 4u, 0x7800000Cu); // pula o desenho da mao do Wii: a fonte e a escala dela ficavam para o texto seguinte do menu
        if ((p & 0xFF00FFFFu) != 0x4200701Du || (q >> 24) != 0xD1u || ((q >> 8) & 0xFFu) != ((p >> 16) & 0xFFu)) continue; // "var = plataforma; se var != N, pula"
        if ((q & 0xFFu) != 0x20u && (q & 0xFFu) != plat) continue;
        if (h != kCursor) { const uint32_t alvo = r32(a + 0x10u) & 0x1FFFFFFu; bool usa = (r32(a + 0xCu) >> 24) == 0x5Au && alvo >= 0x100000u && alvo < 0x1FFFF00u && (r32(alvo + 0x10u) == kCursor || std::memcmp(ram + alvo, "WiiMenuCursor", 14) == 0); // logo depois vem o registro do ponteiro (criar) ou o nome dele (procurar)
            bool chama = false; for (uint32_t b = a + 0x14u; b < a + 0x28u; b += 4u) chama |= r32(b) == px21end::E_169390 || r32(b) == px21end::E_169A10; if (!usa || !chama) continue; }
        w32(a + 4u, (q & 0xFFFFFF00u) | plat); F.end[F.n++] = a + 4u;
    }
}
} // namespace px21ponteiro
