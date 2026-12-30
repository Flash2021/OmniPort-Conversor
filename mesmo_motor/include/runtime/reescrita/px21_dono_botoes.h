// PX21 V80zzy (usuario 27/12/2026): DE QUEM E O BOTAO NA TELA. Com dois jogadores, o botao mostrado passa a ser o do controle de quem vai aperta-lo:
//   - o botao em cima da cabeca (rampa, bloco de empurrar): o proprio roteiro do heroi escreve a linha -> quem escreveu e o dono;
//   - a sequencia do chefe (DeathBlowButtons, WiiMiniGame...): o roteiro do chefe guarda 1 ou 2 numa variavel e so le os botoes daquele jogador;
//   - a moeda do chefe: antes de alguem ativar, o heroi mais perto dela.
// Menus, mapa, tutoriais e caixas de aviso continuam no controle 1. Sem controle 2 ligado nada muda. So leitura da memoria do jogo; portavel (C++17).
// PX21_DONO_BOTOES=0 desliga; PX21_TESTE_DONO=2 finge que tudo e do jogador 2 (so para teste).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "runtime/reescrita/px21_janela.h"

namespace px21dono {
inline constexpr uint32_t kRam = 0x1FFFFFFu;
inline uint32_t u(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & 0x1FFFFFCu), 4); return v; }
inline float f(const uint8_t *m, uint32_t a) { float v; std::memcpy(&v, m + (a & 0x1FFFFFCu), 4); return v; }
// escritos na linha do jogo, lidos na linha de desenho
inline std::atomic<int> g_sequencia{1}, g_moeda{1};
inline bool sequenciaDo2() { return (g_sequencia.load(std::memory_order_relaxed) == 2) && px21janela::temControle2(); }
inline bool moedaDo2() { return (g_moeda.load(std::memory_order_relaxed) == 2) && px21janela::temControle2(); }
// globais dos roteiros: 0x43 = heroi do jogador 1, 0x44 = do 2 (0 = nao existe ou saiu)
inline uint32_t heroi(const uint8_t *m, int jogador) {
    const uint32_t b = u(m, px21end::E_222594) & kRam; if (b < 0x100000u) return 0u;
    const uint32_t h = u(m, b + 0x1004u + 4u * (jogador == 2 ? 0x44u : 0x43u)), s = b + (h & 0x1FFu) * 8u;
    return h && u(m, s) == h ? u(m, s + 4u) & kRam : 0u;
}

// ---- linhas de texto escritas pelo heroi do jogador 2 (endereco do no da linha, da reserva do jogo) ----
inline std::vector<uint32_t> &linhas() { static std::vector<uint32_t> v; return v; } // so a linha do jogo usa
// entrada da sub_0012D310 (cria uma linha): o proximo no livre esta em 0x25541C
inline void aoCriarLinha(const uint8_t *m, uint32_t escritor) {
    auto &v = linhas(); const uint32_t no = u(m, px21end::E_25541C) & kRam;
    if (!v.empty()) v.erase(std::remove(v.begin(), v.end(), no), v.end()); // o no foi reaproveitado por outra linha
    if (!escritor || !px21janela::temControle2()) return;
    const uint32_t e = escritor & kRam; if (e == heroi(m, 2) ) v.push_back(no);
}
inline bool linhaDo2(uint32_t no) { const auto &v = linhas(); return !v.empty() && std::find(v.begin(), v.end(), no & kRam) != v.end(); }

// ---- chefe: em que variavel ele guarda o jogador ----
// No roteiro, a leitura dos botoes e sempre "x = variavel - 1; lista = global 0x36; botoes = lista[x]": o numero da variavel sai dali (muda em cada chefe).
struct Chefe { uint32_t ent = 0, reg = 0, var = 0, por = 0; };
inline Chefe procurarChefe(const uint8_t *m) {
    struct Vivo { uint32_t cod, ent, reg; }; std::vector<Vivo> v; Chefe r; const uint32_t b = u(m, px21end::E_222594) & kRam; if (b < 0x100000u) return r;
    for (uint32_t i = 0; i < 512u; ++i) { const uint32_t h = u(m, b + i * 8u), e = u(m, b + i * 8u + 4u) & kRam; if (!h || e < 0x100000u || e > 0x1FFFC00u) continue;
        const uint32_t reg = u(m, e + 0x1E8u) & kRam; if (reg < 0x100000u || reg > 0x1FFFF00u) continue;
        const uint32_t cod = u(m, reg + 0xCu) & kRam; if (cod >= 0x100000u && cod < 0x1FF0000u) v.push_back({cod, e, reg}); }
    std::sort(v.begin(), v.end(), [](const Vivo &x, const Vivo &y) { return x.cod < y.cod; });
    for (size_t i = 0; i < v.size(); ++i) {
        if (i + 1u < v.size() && v[i + 1u].cod == v[i].cod) continue; // varios com o mesmo roteiro: uma busca so
        const uint32_t fim = std::min(i + 1u < v.size() ? v[i + 1u].cod : 0x1FF0000u, v[i].cod + 0x20000u);
        for (uint32_t a = v[i].cod + 16u; a + 16u < fim; a += 4u) {
            const uint32_t p = u(m, a); if ((p & 0xFF00FFFFu) != 0x42007036u) continue;
            for (uint32_t q = a + 4u; q <= a + 12u; q += 4u) {
                const uint32_t l = u(m, q); if ((l >> 24) != 0x15u || ((l >> 8) & 0xFFu) != ((p >> 16) & 0xFFu)) continue;
                for (uint32_t k = a - 4u; k >= a - 16u; k -= 4u) { const uint32_t c = u(m, k);
                    if ((c >> 24) != 0x29u || ((c >> 16) & 0xFFu) != (l & 0xFFu) || (c & 0xFFu) != 1u) continue;
                    const uint32_t pre = u(m, k - 4u); r.ent = v[i].ent; r.reg = v[i].reg; r.var = ((c >> 8) & 0xFFu) + ((pre >> 24) == 0x82u ? 256u * ((pre >> 8) & 0xFFu) : 0u); return r; }
                break;
            }
        }
    }
    return r;
}
inline int donoDaSequencia(const uint8_t *m, uint32_t ent) { // 0 = nao sei. A busca roda uma vez por painel criado
    static Chefe c; const uint32_t num = u(m, ent + 0x1E0u) ^ (u(m, ent + 0x1E8u) << 9);
    if (c.por != num || (c.ent && (u(m, c.ent + 0x1E8u) & kRam) != c.reg)) { c = procurarChefe(m); c.por = num;
        }
    if (!c.ent) return 0;
    const uint32_t vars = u(m, c.ent + 0x1F8u) & kRam; if (vars < 0x100000u || vars > 0x1FFE000u) return 0;
    const uint32_t v = u(m, vars + c.var * 4u); return v == 1u || v == 2u ? int(v) : 0;
}
inline int maisPerto(const uint8_t *m, uint32_t ent) {
    const uint32_t h1 = heroi(m, 1), h2 = heroi(m, 2); if (!h2) return 1; if (!h1) return 2;
    const auto dist = [&](uint32_t h) { const float x = f(m, h + 0x50u) - f(m, ent + 0x50u), z = f(m, h + 0x58u) - f(m, ent + 0x58u); return x * x + z * z; };
    const float d1 = dist(h1), d2 = dist(h2); const int antes = g_moeda.load(std::memory_order_relaxed);
    return antes == 2 ? (d1 < d2 * 0.8f ? 1 : 2) : (d2 < d1 * 0.8f ? 2 : 1); // folga: com os dois quase a mesma distancia o botao nao fica trocando
}
// toda vez que um roteiro comeca a rodar (entrada da sub_00193B00)
inline void nativa(const uint8_t *m, uint32_t ent) {
    ent &= kRam; if (ent < 0x100000u || ent > 0x1FFFC00u) return;
    const uint32_t reg = u(m, ent + 0x1E8u) & kRam; if (reg < 0x100000u || reg > 0x1FFFF00u) return;
    const uint32_t nome = u(m, reg + 4u) & kRam; if (nome < 0x100000u || nome > 0x1FFFF00u) return;
    const char *n = reinterpret_cast<const char *>(m + nome); if (*n != 'D' && *n != 'I' && *n != 'M') return;
    const bool painel = std::memcmp(n, "DeathBlowButtons", 17) == 0, mini = !painel && std::memcmp(n, "MicrogameUIButton", 18) == 0;
    if (!painel && !mini && std::memcmp(n, "IngameUIButton", 15) != 0) return;
    int novoSeq = 0, novaMoeda = 0;
    if (painel || mini) { novoSeq = donoDaSequencia(m, ent); if (mini) novaMoeda = novoSeq ? novoSeq : maisPerto(m, ent); } else novaMoeda = maisPerto(m, ent);
    const auto por = [](std::atomic<int> &a, int v, const char *q) { if (v && a.load(std::memory_order_relaxed) != v) { a.store(v, std::memory_order_relaxed);
        } };
    por(g_sequencia, novoSeq, "sequencia do chefe"); por(g_moeda, novaMoeda, "moeda do chefe");
}
} // namespace px21dono
