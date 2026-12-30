#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <atomic>
// PX21 V80wo: 2D EM TELA LARGA. O jogo guarda o HUD, o mapa, os menus e os textos em posicoes de 0 a 640 (4:3). Em tela larga cada peca
// saia com a largura certa (x k, k = (4/3)/proporcao), mas no lugar antigo: os conjuntos de varias pecas (mapa, molduras) abriam vaos.
// Agora o CONJUNTO todo encolhe em volta de uma ancora so: x' = A + (x - A) * k, igual para pecas e textos:
//  - menus, mapa e telas (o jogo pede 1 batida por quadro): A = 320, tudo junto no centro da tela, sem esticar;
//  - luta (2 batidas): pecas encostadas formam um grupo; grupo do lado esquerdo fica preso na borda esquerda (A = 0), do direito na
//    direita (A = 640), o que passa pelo meio (legendas, pausa) no centro (A = 320).
// Com 4:3 (k = 1) nada muda. So contas: vale para qualquer sistema e API.
#include "runtime/reescrita/px21_menu.h"
#include "runtime/reescrita/px21_ponteiro.h"
#include "runtime/reescrita/px21_ponteiro_motor.h" // V80zzr: mapaNaTela
#include "runtime/reescrita/px21_passo_jogo.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>
namespace px21larga {
constexpr uint32_t kRam = 0x1FFFFFFu;
inline uint32_t u(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline float f(const uint8_t *m, uint32_t a) { float v; std::memcpy(&v, m + (a & kRam), 4); return v; }
struct Grupo { float x0, y0, x1, y1, ancora; };
struct Estado { std::unordered_map<uint32_t, float> ancora, longe; /* V80wr: quanto a peca vai mais para fora (menus) */ std::vector<Grupo> grupos; int luta = -1; }; // so a thread do jogo usa
inline Estado &estado() { static Estado e; return e; }
// V80xq (diagnostico): PX21_DIAG_LUTA_MENU=1 = o menu como fica depois de jogar uma fase (o jogo continua pedindo 2 batidas)
inline bool naLuta() {
    // PX21 V80zzr (usuario 26/12/2026, fotos 161246..161302): depois de uma fase o jogo continua pedindo 2 batidas no mapa, e ele era tratado como luta. No
    // meio do zoom as pontas da barra com o nome da fase (e um alfinete) iam para as bordas da tela por um quadro. O mapa e tela de menu: tudo no centro.
    if (px21ponteiro::mapaNaTela()) return false;
    return px21passo::batidasPedidas().load(std::memory_order_relaxed) >= 2; }
// PX21 V80zzc (usuario 24/12/2026): entidade cujo roteiro esta rodando (0 = nenhuma): diz quem escreve cada texto. So a thread do jogo usa.
inline uint32_t &escritor() { static uint32_t e = 0; return e; }
// true = texto do proprio jogador 1 ou 2 (contagem de golpes: "COMBO" esta no roteiro dele) ou o nome do golpe (ComboName): e do HUD, fica na
// borda do lado em que o jogo o poe (jogador 1 a esquerda, 2 a direita) mesmo com uma caixa de fala encostada
inline bool textoDoHud(const uint8_t *m) {
    const uint32_t ent = escritor() & kRam, b = u(m, px21end::E_222594) & kRam; if (!ent || !b) return false;
    for (const uint32_t n : {0x43u, 0x44u}) { const uint32_t h = u(m, b + 0x1004u + 4u * n), s = b + (h & 0x1FFu) * 8u; if (h && u(m, s) == h && (u(m, s + 4u) & kRam) == ent) return true; }
    const uint32_t reg = u(m, ent + 0x1E8u) & kRam, nome = reg ? u(m, reg + 4u) & kRam : 0u;
    return nome && nome < kRam - 16u && std::memcmp(m + nome, "ComboName", 10) == 0;
}
inline float lado(float x0, float x1) { const float c = (x0 + x1) * 0.5f; return (x0 < 300.0f && x1 > 340.0f) || (c > 213.0f && c < 427.0f) ? 320.0f : (c < 320.0f ? 0.0f : 640.0f); }

// PX21 V80wr: nos menus o jogo "estaciona" conjuntos inteiros fora da tela 4:3 (o Omnitrix na tela de opcoes fica em x = 798..1438). Em
// tela larga esse lugar aparece. O conjunto que esta todo fora (nenhuma peca dele encosta em 0..640) anda mais para longe, 5 vezes o
// quanto passou de 60 pontos da borda (as molduras vao ate 696): comeca em 0, entao a animacao de entrar e sair continua sem pulo. Nao entram: pecas pequenas (bolhas do
// fundo) e fundos de tela cheia. O mapa e um conjunto so, que sempre encosta na tela, e por isso fica como esta.
template <class Marcar> inline void afastarEstacionados(const uint8_t *m, uint32_t a0, Marcar marcar) {
    Estado &E = estado(); static std::vector<std::pair<uint32_t, Grupo>> el; el.clear(); unsigned n = 0;
    for (uint32_t e = u(m, a0) & kRam; e && n < 1000u; e = u(m, e + 0x54u) & kRam, ++n) {
        const float sx = f(m, e + 0x14u), sy = f(m, e + 0x18u), w = float(u(m, e + 0x30u)) / 16.0f, h = float(u(m, e + 0x34u)) / 16.0f;
        // area com o giro da peca (+0x2C, radianos): as laterais das molduras sao pecas deitadas giradas 90 graus
        const float px = (f(m, e + 4u) - 32768.0f) / 16.0f + 320.0f, py = (f(m, e + 8u) - 32768.0f) / 16.0f + 224.0f, g0 = f(m, e + 0x2Cu), co = std::cos(g0), se = std::sin(g0);
        const float l = (f(m, e + 0x88u) * w - f(m, e + 0xCu) / 16.0f) * sx, t = (f(m, e + 0x8Cu) * h - f(m, e + 0x10u) / 16.0f) * sy;
        Grupo g{1e9f, 1e9f, -1e9f, -1e9f, 0.0f};
        for (int c = 0; c < 4; ++c) {
            const float cx = c & 1 ? l + w * sx : l, cy = c & 2 ? t + h * sy : t, X = px + cx * co - cy * se, Y = py + cx * se + cy * co;
            g.x0 = std::min(g.x0, X); g.x1 = std::max(g.x1, X); g.y0 = std::min(g.y0, Y); g.y1 = std::max(g.y1, Y);
        }
        const float lw = std::fabs(w * sx), lh = std::fabs(h * sy);
        if (!(std::max(lw, lh) >= 100.0f) || (g.x1 - g.x0 > 560.0f && g.y1 - g.y0 > 400.0f && g.x0 < 320.0f && g.x1 > 320.0f)) continue;
        // V80xq: o XLR8 (unica peca de 512 x 256 do 2D) so tem desenho ate 288: com os 224 vazios ele parecia encostar na tela nas telas Audio e
        // Controller e, com o logo que fica junto, aparecia solto a esquerda
        if (w == 512.0f && h == 256.0f && g0 == 0.0f && sx > 0.0f) g.x1 = g.x0 + (g.x1 - g.x0) * (288.0f / 512.0f);
        g.x0 -= 3.0f; g.y0 -= 3.0f; g.x1 += 3.0f; g.y1 += 3.0f; el.push_back({e, g});
    }
    bool algum = !E.longe.empty(); for (const auto &p : el) algum = algum || p.second.x0 > 640.0f || p.second.x1 < 0.0f;
    if (!algum) return;
    if (el.size() > 400u) el.clear(); // lista enorme: nada e afastado
    static std::vector<int> pai; pai.resize(el.size()); for (size_t i = 0; i < pai.size(); ++i) pai[i] = int(i);
    const auto raiz = [&](int i) { while (pai[size_t(i)] != i) i = pai[size_t(i)] = pai[size_t(pai[size_t(i)])]; return i; };
    for (size_t i = 0; i < el.size(); ++i) for (size_t j = i + 1; j < el.size(); ++j) {
        const Grupo &a = el[i].second, &b = el[j].second;
        if (a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1) pai[size_t(raiz(int(i)))] = raiz(int(j));
    }
    static std::vector<Grupo> un; un.clear(); for (const auto &p : el) un.push_back(p.second);
    for (size_t i = 0; i < el.size(); ++i) { Grupo &r = un[size_t(raiz(int(i)))]; r.x0 = std::min(r.x0, el[i].second.x0); r.x1 = std::max(r.x1, el[i].second.x1); }
    // V80zv: em 16:10 e 16:9 a tela vai ate 640..747 e o empurrao (9 vezes a velocidade) comecava em 700, ainda a vista: agora so depois da borda.
    // Nas mais largas os lugares de estacionar ficam dentro da tela e continua em 700 (-60 do outro lado).
    const float borda = 320.0f + 320.0f / px21menu::fatorHud(), kFora = borda < 760.0f ? std::max(700.0f, borda + 4.0f) : 700.0f;
    std::unordered_map<uint32_t, float> novo;
    for (size_t i = 0; i < el.size(); ++i) {
        // PX21 V80xc (faixa clara atravessando o menu em 16:9): as posicoes do jogo tem 16 bits (o ponto vai ate 2368). O logo "Protector of
        // Earth" estacionado passava disso com o empurrao, um lado dele dava a volta e a imagem esticava pela tela toda. O conjunto agora
        // para em 2200 (ou -1560 a esquerda), ainda bem fora da tela em 32:9 (que termina em 1173).
        const Grupo &r = un[size_t(raiz(int(i)))]; float d = r.x0 > kFora ? (r.x0 - kFora) * 8.0f : (r.x1 < 640.0f - kFora ? (r.x1 - 640.0f + kFora) * 8.0f : 0.0f); // V80xq: 8 (com 5 ficava um fiapo do relogio na ponta da 32:9)
        d = d > 0.0f ? std::max(0.0f, std::min(d, 2200.0f - r.x1)) : std::min(0.0f, std::max(d, -1560.0f - r.x0)); // V80xc
        if (d != 0.0f) novo[el[i].first] = d;
    }
    for (const auto &[e, d] : novo) { const auto it = E.longe.find(e); if (it == E.longe.end() || it->second != d) marcar(e); }
    for (const auto &p : el) if (E.longe.count(p.first) && !novo.count(p.first)) marcar(p.first);
    E.longe.swap(novo);
}
// uma vez por quadro, com a lista montada (cabeca a0): acha os grupos e marca para recalcular as pecas cuja ancora mudou
// PX21 V80xq: troca de proporcao com o jogo aberto (4:3 -> 16:9 desmontava o painel). O jogo so refaz os cantos das pecas que se mexem; as paradas (barras,
// XLR8, vidro) ficavam com a largura da proporcao antiga. Cada peca guarda a largura com que foi feita e e refeita quando ela muda, tambem as de telas
// que estavam fechadas na hora da troca.
inline void refazerNaTroca(uint8_t *m, uint32_t a0) {
    static std::unordered_map<uint32_t, float> feita; static float ultima = -1.0f; static bool mudou = false;
    const float k = px21menu::imagemLarga() ? px21menu::fatorHud() : 1.0f;
    if (ultima < 0.0f) ultima = k;
    if (k != ultima) { ultima = k; mudou = true; feita.clear(); }
    if (!mudou) return; // sem troca nesta partida: nada a fazer
    if (feita.size() > 8192u) feita.clear();
    const uint32_t um = 1u; unsigned n = 0;
    for (uint32_t e = u(m, a0) & kRam; e && n < 1000u; e = u(m, e + 0x54u) & kRam, ++n)
        if (const auto r = feita.emplace(e, k); r.second) std::memcpy(m + ((e + 0x48u) & kRam), &um, 4);
}
inline void organizar(uint8_t *m, uint32_t a0) {
    refazerNaTroca(m, a0); // V80xq
    if (!px21menu::imagemLarga()) return;
    Estado &E = estado(); const int luta = naLuta() ? 1 : 0; const bool trocou = luta != E.luta; E.luta = luta;
    const uint32_t um = 1u; const auto marcar = [&](uint32_t e) { std::memcpy(m + ((e + 0x48u) & kRam), &um, 4); };
    if (!luta) {
        if (!trocou) { afastarEstacionados(m, a0, marcar); return; } // V80wr
        E.longe.clear(); E.ancora.clear(); E.grupos.clear(); unsigned n = 0;
        for (uint32_t e = u(m, a0) & kRam; e && n < 1000u; e = u(m, e + 0x54u) & kRam, ++n) marcar(e);
        return;
    }
    // V80xq: depois de uma fase o menu principal (e o Enemy Viewer) roda neste modo: o relogio, o logo e o XLR8 estacionados apareciam em 32:9
    if (trocou) E.longe.clear();
    afastarEstacionados(m, a0, marcar);
    static std::vector<std::pair<uint32_t, int>> el; el.clear(); E.grupos.clear(); unsigned n = 0;
    for (uint32_t e = u(m, a0) & kRam; e && n < 1000u; e = u(m, e + 0x54u) & kRam, ++n) {
        const float px = (f(m, e + 4u) - 32768.0f) / 16.0f + 320.0f, py = (f(m, e + 8u) - 32768.0f) / 16.0f + 224.0f, sx = f(m, e + 0x14u), sy = f(m, e + 0x18u);
        const float w = float(u(m, e + 0x30u)) / 16.0f, h = float(u(m, e + 0x34u)) / 16.0f;
        Grupo g; g.x0 = px + (f(m, e + 0x88u) * w - f(m, e + 0xCu) / 16.0f) * sx; g.y0 = py + (f(m, e + 0x8Cu) * h - f(m, e + 0x10u) / 16.0f) * sy; g.x1 = g.x0 + w * sx; g.y1 = g.y0 + h * sy; g.ancora = 320.0f;
        if (g.x1 < g.x0) std::swap(g.x0, g.x1); if (g.y1 < g.y0) std::swap(g.y0, g.y1);
        const bool some = !(g.x1 - g.x0 > 0.5f) || !(g.y1 - g.y0 > 0.5f) || g.x1 < 0.0f || g.x0 > 640.0f || g.y1 < 0.0f || g.y0 > 448.0f;
        const bool tela = g.x1 - g.x0 > 560.0f && g.y1 - g.y0 > 400.0f; // escurecido/clarao da tela toda: nao junta os grupos
        if (some) { el.push_back({e, -2}); continue; }
        if (tela) { el.push_back({e, -1}); continue; }
        g.x0 -= 3.0f; g.y0 -= 3.0f; g.x1 += 3.0f; g.y1 += 3.0f; // "encostadas": ate 6 pontos de folga
        el.push_back({e, int(E.grupos.size())}); E.grupos.push_back(g);
    }
    static std::vector<int> pai; pai.resize(E.grupos.size()); for (size_t i = 0; i < pai.size(); ++i) pai[i] = int(i);
    const auto raiz = [&](int i) { while (pai[size_t(i)] != i) i = pai[size_t(i)] = pai[size_t(pai[size_t(i)])]; return i; };
    // PX21 V80zzc (usuario 24/12/2026: com o jogador 2 os dois HUDs iam para o centro): a barra do jogador 1 vai ate 318 e a do 2 comeca logo
    // depois; encostadas, viravam um conjunto so. O mesmo com uma caixa de texto em cima da barra. O HUD de cada jogador e achado antes: o
    // relogio (peca de 128 x 119 no alto, de um lado) e as pecas do mesmo objeto do jogo (vizinhas na memoria, 0x170 cada) que encostam nele
    // sem passar do meio. Ele fica na borda dele e nao se junta com mais nada.
    static std::vector<int8_t> hud; hud.assign(pai.size(), 0);
    if (pai.size() <= 200u) {
        static std::vector<uint32_t> ender; ender.assign(pai.size(), 0u); for (const auto &p : el) if (p.second >= 0) ender[size_t(p.second)] = p.first;
        const auto metade = [&](size_t i) { const Grupo &g = E.grupos[i]; return g.y1 > 150.0f ? 0 : g.x1 <= 332.0f ? -1 : g.x0 >= 308.0f ? 1 : 0; };
        for (const int l : {-1, 1}) {
            static std::vector<size_t> fila; fila.clear();
            for (size_t i = 0; i < pai.size(); ++i) { const Grupo &g = E.grupos[i]; const float w = g.x1 - g.x0 - 6.0f, h = g.y1 - g.y0 - 6.0f;
                if (metade(i) == l && std::fabs(w - 128.0f) < 2.0f && std::fabs(h - 119.5f) < 2.0f && (l < 0 ? g.x1 <= 200.0f : g.x0 >= 440.0f)) { hud[i] = int8_t(l); fila.push_back(i); } }
            for (size_t k = 0; k < fila.size(); ++k) for (size_t j = 0; j < pai.size(); ++j) {
                if (hud[j] || metade(j) != l) continue;
                const uint32_t ea = ender[fila[k]], eb = ender[j], d = ea > eb ? ea - eb : eb - ea;
                const Grupo &a = E.grupos[fila[k]], &b = E.grupos[j];
                // PX21 V80zzd (usuario 24/12/2026, fotos 221044..221059: ao se transformar a barra de vida ficava metade na borda e metade no
                // centro): o jogo recria pecas da barra em outro lugar da memoria. Peca fina e no alto que encosta no HUD tambem e dele.
                const bool vizinha = d % 0x170u == 0u && d <= 0x170u * 48u, fina = b.y1 - b.y0 <= 46.0f && b.y1 <= 120.0f;
                if (!vizinha && !fina) continue;
                if (a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1) { hud[j] = int8_t(l); fila.push_back(j); }
            }
        }
    }
    if (pai.size() <= 200u) for (size_t i = 0; i < pai.size(); ++i) for (size_t j = i + 1; j < pai.size(); ++j) {
        if (hud[i] != hud[j]) continue; // V80zzc
        const Grupo &a = E.grupos[i], &b = E.grupos[j];
        if (a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1) pai[size_t(raiz(int(i)))] = raiz(int(j));
    }
    static std::vector<Grupo> un; un = E.grupos;
    for (size_t i = 0; i < pai.size(); ++i) { Grupo &r = un[size_t(raiz(int(i)))]; const Grupo &g = E.grupos[i]; r.x0 = std::min(r.x0, g.x0); r.y0 = std::min(r.y0, g.y0); r.x1 = std::max(r.x1, g.x1); r.y1 = std::max(r.y1, g.y1); }
    for (size_t i = 0; i < pai.size(); ++i) { const Grupo &r = un[size_t(raiz(int(i)))]; E.grupos[i] = r; E.grupos[i].ancora = hud[i] ? (hud[i] < 0 ? 0.0f : 640.0f) : lado(r.x0, r.x1); }
    if (E.ancora.size() > 4096u) E.ancora.clear();
    for (const auto &[e, g] : el) {
        if (g == -2) continue; // apagada ou fora da tela: fica como esta
        const float a = g < 0 ? 320.0f : E.grupos[size_t(g)].ancora; auto it = E.ancora.find(e);
        if (trocou || it == E.ancora.end() || it->second != a) { E.ancora[e] = a; marcar(e); }
    }
}
// sub_00106170: posicao da peca (1/16 de ponto, centro da tela = 32768)
inline float peca(uint32_t e, float x) {
    if (!px21menu::imagemLarga()) return x;
    float a = 320.0f; if (estado().luta == 1) { const auto it = estado().ancora.find(e & kRam); if (it != estado().ancora.end()) a = it->second; }
    if (!estado().longe.empty()) { const auto it = estado().longe.find(e & kRam); if (it != estado().longe.end()) x += it->second * 16.0f; } // V80wr
    const float c = 32768.0f + (a - 320.0f) * 16.0f; return c + (x - c) * px21menu::fatorHud();
}
inline std::atomic<bool> g_aviso2Teclado{false}; // V80zzd: aviso do controle 2 com o jogador 1 no teclado: o unico botao do aviso e do controle 2
inline std::atomic<bool> g_avisoSeguirCom2{false}; // V80zzd: controle 1 caiu com jogador 2 na partida: o ultimo botao do aviso e o do controle 2
inline std::atomic<bool> g_textoNoCentro{false}; // V80xr: aviso de controle desconectado no meio da luta: o texto nao e do HUD
inline float ancoraTexto(const uint8_t *m, float x, float y) {
    if (!naLuta() || g_textoNoCentro.load(std::memory_order_relaxed)) return 320.0f;
    if (textoDoHud(m)) return lado(x, x); // V80zzc
    const Grupo *borda = nullptr; // V80zzc: a caixa do centro em cima do HUD ganha dele (o texto e dela)
    for (const Grupo &g : estado().grupos) if (x >= g.x0 - 8.0f && x <= g.x1 + 8.0f && y >= g.y0 - 8.0f && y <= g.y1 + 8.0f) { if (g.ancora == 320.0f) return 320.0f; if (!borda) borda = &g; }
    return borda ? borda->ancora : lado(x, x);
}
// quanto uma caixa de texto que comeca em x anda (as palavras dentro dela ja saem com a largura certa)
inline float caixa(const uint8_t *m, uint32_t obj, float y) {
    if (!px21menu::imagemLarga()) return 0.0f;
    const float x = f(m, obj + 0x10u); return (ancoraTexto(m, x, y) - x) * (1.0f - px21menu::fatorHud());
}
// 12C828 / 12C998 / 12CAE8 (texto a esquerda, a direita e no centro de x): ra e s1 de quem chamou
inline float texto(const uint8_t *m, uint32_t ra, uint32_t s1, float x, float y) {
    if (!px21menu::imagemLarga() || ra == px21end::E_128EB0) return x; // 0x128EB0: palavra de uma caixa, ja ajustada na 128DC8
    if (ra >= px21end::E_128680 && ra < px21end::E_128DC8) return x + caixa(m, s1, y);
    const float a = ancoraTexto(m, x, y); return a + (x - a) * px21menu::fatorHud();
}
} // namespace px21larga
