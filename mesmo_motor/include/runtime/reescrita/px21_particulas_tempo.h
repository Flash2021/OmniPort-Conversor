// PX21 V80su (etapa 10, teste do usuario 07/12/2026 081646: "efeito roxo piscando" = faiscas da mao do Viktor, script
// ElectrifiedChargeHand; antes os brilhos do power-up e do Fangface possuido).
// CAUSA: a atualizacao das particulas (sub_00191CD0, chamada pela sub_00143950 para os 4 sistemas a cada quadro) e de PASSO FIXO:
// posicao += velocidade, velocidade = (velocidade + aceleracao + gravidade) x amortecimento e VIDA (+0x0C, 0xFFFF = eterna) - 1 por
// chamada. No original (30 quadros/s) cada passo = 1/30 s. Com a logica pelo tempo acima de 30, a sub_00143950 roda em todo quadro
// do PC: a 100 FPS a particula vivia 1/3 do tempo, sumia antes do tique seguinte criar outra (scripts criam no tique) e PISCAVA
// (e voava 3x mais rapido). A V80so/V80ss compensava criando em todo quadro nos scripts livres (lista por nome: cada efeito novo
// voltava a piscar).
// CORRECAO: os sistemas de particulas andam UM PASSO A CADA 1/30 s DE TEMPO REAL (tempo do quadro do proprio jogo,
// [0x222594]+0x2088, ja preso em 1/15): 0, 1 ou 2 passos por quadro. Vida, velocidade e gravidade iguais ao original em qualquer
// FPS. So acima do ritmo pedido (px21tique::g().acima); no ritmo do original continua 1 passo por quadro (igual a antes).
// PX21_PARTICULAS_TEMPO=0 volta ao antigo (1 passo por quadro sempre). Portavel: so C++17 + memoria do jogo.
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <vector>
#include "runtime/reescrita/px21_tique_script.h"
#include "runtime/reescrita/px21_particulas_contador.h"

namespace px21particulas {

inline bool ligado() {
    return true;
}

struct Estado { double acumulado = 0.0; int passos = 1, feitos = 0; uint32_t lista = 0; float desdePasso = 0.0f; }; // V80tc: lista dos 4 sistemas, tempo desde o passo
inline Estado &e() { static Estado s; return s; }

// PX21 V80tc (usuario 11/12: "pode fazer isso" = as particulas andam em passos de 1/30 s; acima de 30 FPS parecem menos lisas).
// ESPALHAR DAS PARTICULAS: o passo do jogo (sub_00191CD0) faz posicao(+0x20) += velocidade(+0x30) uma vez por tique. Entre os passos,
// cada particula viva (4 sistemas; ate 64 ponteiros em sistema+0x1B0; vida +0x0C != 0; sistema+0x2B0 != 0 = parado) anda
// velocidade x (tempo desde o passo / tique). Antes do passo seguinte o que foi somado e DESFEITO exatamente: o passo do jogo
// (vida, gravidade, amortecimento, animacao) continua identico ao original. Particula nova ou mexida por outro codigo (posicao
// diferente da que ficou aqui) e esquecida sem desfazer. PX21_PARTICULAS_ESPALHAR=0 desliga.
// V80td (usuario 11/12: "as bolinhas amarelas de experiencia estao com atraso: a textura fica na frente e o amarelo atras"): o brilho
// e uma particula que PERSEGUE a dona (yellowringfx: ass_PTSpawnParticle + ass_PTHoming2; no passo, flag +0x08 & 0x80000: velocidade
// puxada para a posicao +0x1A0 da entidade +0x90). A bolinha anda em todo quadro e a particula so no passo: entre os passos ela agora
// acompanha o DESLOCAMENTO DA DONA desde o passo (mesma distancia que tinha no passo, como no original). As outras: pela velocidade.
struct Somado { float acc = 0.0f; float vel[3] = {0, 0, 0}; float pos[3] = {0, 0, 0}; uint64_t visto = 0;
                float somado[3] = {0, 0, 0}; bool persegue = false; uint32_t dona = 0; float donaAntes[3] = {0, 0, 0}; bool ancorada = false; float ancoraAntes[3] = {0, 0, 0}; }; // V80td, V81a
inline std::unordered_map<uint32_t, Somado> &somados() { static std::unordered_map<uint32_t, Somado> m; return m; }
// ---- PX21 V81a (usuario 27/12/2026: "a aura do power up fica dando leves piscadas quando me movimento"; "a textura das bolinhas fica para frente
// e a aura da leves engasgadas logo atras"). Esses brilhos (AtomicPowerGlow_*, InvincibleGlow_*, ExperienceFXBlack) sao particulas de 1 ou 2
// tiques criadas de novo a cada tique no lugar de um OSSO ou de outro objeto. O personagem anda em todo quadro e elas ficavam paradas ate o
// tique seguinte. Agora a particula de vida curta acompanha, entre os tiques, o osso (pela propria sub_00174E08 do jogo, pedida em
// sub_00143950), o objeto a que o roteiro que a criou se grudou ou o objeto de quem ele copiou a posicao. No passo do jogo tudo volta ao
// valor original (desfazerSomado). PX21_PARTICULAS_ANCORA=0 desliga. Portavel.
struct Nascida { uint64_t tique = 0; int tipo = 0; uint32_t ent = 0, handle = 0, osso = 0; bool curta = false, vista = false; }; // tipo: 1 osso, 2 objeto
struct OssoPedido { uint32_t ent = 0, osso = 0; float pos[3] = {0, 0, 0}; bool ok = false; };
inline std::unordered_map<uint32_t, Nascida> &nascidas() { static std::unordered_map<uint32_t, Nascida> m; return m; }
inline std::vector<OssoPedido> &ossos() { static std::vector<OssoPedido> v; return v; }
inline uint32_t palavra(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; }
inline bool vivo(const uint8_t *ram, uint32_t ent, uint32_t handle) { // o objeto ainda e o mesmo?
    const uint32_t t = palavra(ram, px21end::E_222594) & 0x1FFFFFFu; if (t < 0x100000u || t > 0x1FF0000u || !handle) return false;
    return palavra(ram, t + 8u * (handle & 0x1FFu)) == handle && (palavra(ram, t + 8u * (handle & 0x1FFu) + 4u) & 0x1FFFFFFu) == ent;
}
inline void aoNascer(const uint8_t *ram, uint32_t p, uint32_t criador) { // sub_00190648: particula nova (p) criada pelo objeto criador
    p &= 0x1FFFFFFu; criador &= 0x1FFFFFFu; auto &m = nascidas(); if (!m.empty()) m.erase(p);
    const px21tique::Global &G = px21tique::g();
    if (!ligado() || !G.acima || !G.tique || !criador || (G.entAtual & 0x1FFFFFFu) != criador) return;
    Nascida n; n.tique = G.numeroTique; const px21tique::Referencia &r = px21tique::referencia(); const bool dela = (r.deQuem & 0x1FFFFFFu) == criador;
    auto it = px21tique::nativasRep().find(G.entAtual);
    if (it != px21tique::nativasRep().end() && !it->second.empty()) { n.tipo = 2; n.ent = criador; }   // grudado num osso: anda em todo quadro
    else if (dela && r.temOsso) { n.tipo = 1; n.ent = r.ossoDe; n.osso = r.osso; }
    else if (dela && r.objeto) { const uint32_t t = palavra(ram, px21end::E_222594) & 0x1FFFFFFu; if (t < 0x100000u || t > 0x1FF0000u) return;
        const uint32_t v = t + 8u * (r.objeto & 0x1FFu); if (palavra(ram, v) != r.objeto) return; const uint32_t o = palavra(ram, v + 4u) & 0x1FFFFFFu;
        if (o < 0x100000u || o > 0x1FFF000u || o == criador || std::memcmp(ram + o + 0x1A0u, ram + criador + 0x1A0u, 12) != 0) return; // so se copiou a posicao dele
        n.tipo = 2; n.ent = o; }
    if (!n.tipo || n.ent < 0x100000u || n.ent > 0x1FFF000u) return;
    n.handle = palavra(ram, n.ent + 0x1E0u); m[p] = n;
}
// antes do depoisDoLaco: ossos que as particulas vivas precisam neste quadro (sem repetir)
inline std::vector<OssoPedido> &pedirOssos(const uint8_t *ram) {
    auto &v = ossos(); v.clear(); auto &m = nascidas(); const uint64_t tq = px21tique::g().numeroTique;
    for (auto it = m.begin(); it != m.end();) { const Nascida &n = it->second;
        if (tq > n.tique + 3u || !px21tique::g().acima || !vivo(ram, n.ent, n.handle)) { it = m.erase(it); continue; }
        if (!n.vista) { const uint32_t vida = palavra(ram, it->first + 0x0Cu); it->second.vista = true; it->second.curta = vida <= 1u; } // depois do 1o passo
        if (n.curta && n.tipo == 1 && v.size() < 64u) { bool tem = false; for (const auto &o : v) tem |= o.ent == n.ent && o.osso == n.osso; if (!tem) v.push_back({n.ent, n.osso}); }
        ++it; }
    return v;
}
inline bool ancora(const uint8_t *ram, uint32_t p, float *o) { // onde esta agora o que a particula acompanha
    auto &m = nascidas(); if (m.empty()) return false; auto it = m.find(p); if (it == m.end() || !it->second.curta) return false; const Nascida &n = it->second;
    if (n.tipo == 2) { std::memcpy(o, ram + n.ent + 0x1A0u, 12); return true; }
    for (const auto &q : ossos()) if (q.ok && q.ent == n.ent && q.osso == n.osso) { std::memcpy(o, q.pos, 12); return true; }
    return false;
}
inline bool parada(const uint8_t *ram, uint32_t p) { // o passo do jogo tambem nao mexe nestas (mundo ou dona em pausa)
    const uint32_t gm = palavra(ram, px21end::E_222594) & 0x1FFFFFFu; if (gm >= 0x100000u && gm < 0x1FFD000u && (palavra(ram, gm + 0x2014u) & palavra(ram, p + 0x88u))) return true;
    const uint32_t d = palavra(ram, p + 0x8Cu) & 0x1FFFFFFu; return d >= 0x100000u && d < 0x1FFF000u && ((palavra(ram, d + 0x1D0u) >> 25) & 1u);
}
template <typename F> inline void cadaParticula(uint8_t *ram, uint32_t lista, F f) {
    auto r32 = [ram](uint32_t a) { uint32_t v; std::memcpy(&v, ram + (a & 0x1FFFFFCu), 4); return v; };
    if (lista < 0x100000u || lista > 0x1FFFF00u) return;
    for (uint32_t k = 0; k < 4; ++k) {
        const uint32_t sis = r32(lista + 4u * k) & 0x1FFFFFFu;
        if (sis < 0x100000u || sis > 0x1FFF000u || r32(sis + 0x2B0u) != 0u) continue;
        for (uint32_t i = 0; i < 64; ++i) {
            // PX21 V81a: cada posicao e o comeco de uma FILA (seguinte em +0x00); antes so a primeira particula de cada fila andava entre os passos
            // (memoria do jogo: filas de 9 e 15). Vida 0 = morre no proximo passo, mas ainda e desenhada: tambem anda.
            uint32_t p = r32(sis + 0x1B0u + 4u * i) & 0x1FFFFFFu;
            for (int n = 0; p >= 0x100000u && p <= 0x1FFFF00u && n < 2048; ++n) {
                const uint32_t seguinte = r32(p) & 0x1FFFFFFu;
                f(p, reinterpret_cast<float *>(ram + p + 0x20u), reinterpret_cast<const float *>(ram + p + 0x30u));
                p = seguinte;
            }
        }
    }
}
// antes do passo do jogo: desfaz o que foi somado desde o passo anterior
inline void desfazerSomado(uint8_t *ram, uint32_t lista) {
    auto &m = somados(); if (m.empty()) return;
    cadaParticula(ram, lista, [&](uint32_t p, float *pos, const float *) {
        auto it = m.find(p); if (it == m.end()) return;
        const Somado &s = it->second;
        if (std::memcmp(pos, s.pos, 12) == 0) for (int k = 0; k < 3; ++k) pos[k] -= s.somado[k]; // V80td: o vetor somado (velocidade ou dona)
    });
    m.clear();
}
// depois do laco (com ou sem passo neste quadro): soma a parte do tempo desde o passo
inline void somarParte(uint8_t *ram, float fracao) {
    static uint64_t geracao = 0; ++geracao;
    auto &m = somados();
    cadaParticula(ram, e().lista, [&](uint32_t p, float *pos, const float *vel) {
        auto it = m.find(p);
        if (it != m.end() && std::memcmp(pos, it->second.pos, 12) != 0) { m.erase(it); it = m.end(); } // mexida por outro codigo / nova
        if (parada(ram, p)) { if (it != m.end()) it->second.visto = geracao; return; } // V81a: em pausa fica onde esta
        if (it == m.end()) { Somado s; std::memcpy(s.vel, vel, 12); s.ancorada = ancora(ram, p, s.ancoraAntes); // V81a
            // V80td: persegue a dona? (flag 0x80000 e dona valida com posicao em +0x1A0)
            uint32_t fl, dona; std::memcpy(&fl, ram + p + 0x08u, 4); std::memcpy(&dona, ram + p + 0x8Cu, 4); dona &= 0x1FFFFFFu; /* V81a: +0x90 e so o numero da dona; o endereco esta em +0x8C */
            if ((fl & 0x80000u) && dona >= 0x100000u && dona < 0x1FFF000u) { s.persegue = true; s.dona = dona; std::memcpy(s.donaAntes, ram + dona + 0x1A0u, 12); }
            it = m.emplace(p, s).first; }
        Somado &s = it->second;
        float alvo[3];
        if (s.persegue) { const float *dp = reinterpret_cast<const float *>(ram + s.dona + 0x1A0u);
            for (int k = 0; k < 3; ++k) alvo[k] = dp[k] - s.donaAntes[k];
            float q = 0.0f; for (int k = 0; k < 3; ++k) q += alvo[k] * alvo[k];
            if (q > 36.0f) for (int k = 0; k < 3; ++k) alvo[k] = s.somado[k]; } // dona teleportou: nao arrasta
        else { const float f = std::max(s.acc, fracao); for (int k = 0; k < 3; ++k) alvo[k] = s.vel[k] * f; s.acc = f; }
        if (s.ancorada && !s.persegue) { float a[3]; const float f = s.acc; // V81a: + o que o osso/objeto andou desde o passo
            if (ancora(ram, p, a)) { float q = 0.0f; for (int k = 0; k < 3; ++k) { a[k] -= s.ancoraAntes[k]; q += a[k] * a[k]; }
                if (q <= 36.0f) for (int k = 0; k < 3; ++k) alvo[k] = s.vel[k] * f + a[k]; else for (int k = 0; k < 3; ++k) alvo[k] = s.somado[k]; } }
        for (int k = 0; k < 3; ++k) { pos[k] += alvo[k] - s.somado[k]; s.somado[k] = alvo[k]; }
        std::memcpy(s.pos, pos, 12); s.visto = geracao;
    });
    for (auto it = m.begin(); it != m.end();) { if (it->second.visto != geracao) it = m.erase(it); else ++it; } // morreram/sumiram
}
inline void depoisDoLaco(uint8_t *ram) {
    Estado &E = e();
    if (!ligado() || !px21tique::g().acima || !ram || !E.lista) { somados().clear(); return; }
    const float tq = px21tique::g().tiqueMedio > 0.0f ? px21tique::g().tiqueMedio : 1.0f / 30.0f;
    somarParte(ram, std::min(1.0f, E.desdePasso / tq));
}

// no comeco do laco dos 4 sistemas (0x143A28, depois da sub_0018C8E8 deste quadro): quantos passos este quadro da
inline int passosDoQuadro(uint8_t *ram, uint32_t lista = 0) {
    Estado &E = e(); E.feitos = 0; E.lista = lista; // V80tc
    if (!ligado() || !px21tique::g().acima || !ram) { E.acumulado = 0.0; E.passos = 1; return 1; }
    uint32_t gm; std::memcpy(&gm, ram + px21end::E_222594, 4); gm &= 0x1FFFFFCu;
    float seg = 1.0f / 30.0f;
    if (gm >= 0x100000u && gm < 0x1FFF000u) std::memcpy(&seg, ram + gm + 0x2088u, 4);
    if (!(seg > 0.0f) || seg > 0.25f) seg = 1.0f / 30.0f;
    // PX21 V80sy: com o relogio da logica, o tempo do quadro e o do compasso (exato): 1 passo a cada 2 quadros a 60, sem tremor
    if (px21ritmo::compassoAtivo()) seg = px21tique::g().dtQuadro;
    // PX21 V80tb (usuario 10/12, teste 211459 no sem limite: "os efeitos ainda parecem acelerados"): com o tempo variavel (V80ta) o
    // tempo do quadro do jogo (+0x2088) nao e o real; o relogio das particulas passa a ser SEMPRE o dt real da logica (o mesmo do
    // tique/espalhar). Diagnostico (PX21_DIAG_PARTICULAS=1): passos por segundo real (tem que dar 30) e o +0x2088 comparado.
    
    if (px21tique::g().dtQuadro > 0.0f) seg = px21tique::g().dtQuadro;
    E.acumulado += double(seg);
    int n = 0;
    while (E.acumulado >= 1.0 / 30.0 - 1e-6 && n < 2) { E.acumulado -= 1.0 / 30.0; ++n; }
    if (E.acumulado > 1.0 / 30.0) E.acumulado = 0.0; // atraso grande (quadro muito lento): nao acumula divida
    // PX21 V80tb2 (repeticao 232416 x 000438: com os efeitos de volta ao tique, +520 "buracos" num trecho): o passo das particulas e o
    // tique dos scripts eram dois relogios de 1/30 s independentes; uma particula de vida curta criada no tique morria num passo que
    // caia antes do tique seguinte. No original os dois acontecem no MESMO quadro: o passo das particulas agora e o do tique (30/s, em
    // fase com quem as cria). PX21_PARTICULAS_NO_TIQUE=0 volta ao relogio proprio.
    {
      n = px21tique::g().tique ? 1 : 0; E.acumulado = 0.0; }
    E.passos = n;
    // V80tc: o espalhar mede o tempo desde o ultimo passo; antes de um passo, o que foi somado sai
    if (n > 0) { desfazerSomado(ram, lista); E.desdePasso = 0.0f; } else E.desdePasso += seg;
    return n;
}
// fim do laco: repetir mais uma vez?
inline bool maisUmPasso() { Estado &E = e(); return ++E.feitos < E.passos; }

} // namespace px21particulas
