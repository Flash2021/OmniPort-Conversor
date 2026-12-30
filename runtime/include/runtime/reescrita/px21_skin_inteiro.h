// PX21 V81o: A FUNCAO DO SKINNING INTEIRA (sub_0015F198) COMO CODIGO DE PC. Medida nas mumias (V81j): 11,7% da logica, a maior funcao da luta.
// O original leva a malha na pose fixa para o scratchpad em pedacos de 168 vertices, deforma na VU0 e copia as posicoes e normais de volta para a
// RAM. Desde a V80pl a placa e quem deforma: sobravam as copias (de um resultado que ninguem le) e o registro pedaco por pedaco. Aqui: os ossos do
// grupo sao copiados UMA vez e cada trecho de destino e registrado direto (de que vertices da pose fixa ele vem). Na RAM ficam so a 1a e a ultima
// posicao de cada trecho, calculadas de verdade, que sao a marca para saber se outro codigo reaproveitou aquele lugar (pecaAtual).
// Dados do modelo: +4 quantos grupos, +8 grupos de 16 bytes {quantas matrizes, lista s16 das matrizes, vertices de 32 bytes, quantos vertices}.
// Destino (montado pela sub_0015F148 na pilha): +0 tabela de trechos de 6 bytes {avanco u16, normais s16, quantos u16}, +12 posicoes, +16 normais.
// PX21_SKIN_INTEIRO=0 volta ao original; =2 roda o original e compara cada trecho com o que este codigo faria.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "runtime/reescrita/px21_skin_gpu.h"

namespace px21skininteiro {
constexpr uint32_t kMascara = 0x01FFFFFFu;
inline int modo() { static const int v = 1; return v; }
struct Trecho { uint32_t pos, rest, n, grupo; int32_t vi[3]; };
struct Grupo { uint32_t matrizes, lista, verts, total; };
struct Plano { std::vector<Trecho> trechos; std::vector<Grupo> grupos; };
struct Conferencia { bool pendente = false; Plano plano; std::vector<std::vector<uint8_t>> ossos; std::vector<std::pair<uint32_t, px21skingpu::Peca>> antigo;
                     uint64_t chamadas = 0, trechos = 0, diferentes = 0, recusas = 0, semPeso = 0; const uint8_t *ram = nullptr; };
inline Conferencia &conf() { static Conferencia c; return c; }
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kMascara), 4); return v; }
inline uint16_t r16(const uint8_t *m, uint32_t a) { uint16_t v; std::memcpy(&v, m + (a & kMascara), 2); return v; }
inline bool naRam(uint32_t a, uint64_t bytes) { return (a >> 28) != 7u && uint64_t(a & kMascara) + bytes <= uint64_t(kMascara) + 1u; }
inline void ossosDe(const uint8_t *rec, int32_t vi[3]) {
    int16_t h[8]; uint32_t w; std::memcpy(h, rec + 16, 16); std::memcpy(&w, rec + 12, 4);
    vi[0] = int32_t(int16_t(w & 0xFFFFu)); vi[1] = h[3]; vi[2] = h[7];
}
// so le: monta a lista de trechos. false = algo fora do comum, segue o codigo original
inline bool planejar(const uint8_t *ram, uint32_t modelo, uint32_t matrizes, uint32_t destino, Plano &p) {
    p.trechos.clear(); p.grupos.clear();
    if (!naRam(modelo, 32) || !naRam(destino, 20) || !naRam(matrizes, 64)) return false;
    const int32_t grupos = int32_t(r32(ram, modelo + 4u)); const uint32_t tab = r32(ram, modelo + 8u);
    if (grupos <= 0 || grupos > 1024 || !naRam(tab, uint64_t(grupos) * 16u)) return false;
    uint32_t T = r32(ram, destino), C = r32(ram, destino + 12u), feito = 0;
    if (!naRam(T, 6)) return false;
    for (int32_t g = 0; g < grupos; ++g) {
        const uint32_t e = tab + uint32_t(g) * 16u; const Grupo G{r32(ram, e), r32(ram, e + 4u), r32(ram, e + 8u), r32(ram, e + 12u)};
        if (!G.matrizes || G.matrizes > 64u || !G.total || G.total > 65535u || (G.verts & 15u) || !naRam(G.lista, G.matrizes * 2u) || !naRam(G.verts, uint64_t(G.total) * 32u)) return false;
        for (uint32_t i = 0; i < G.matrizes; ++i) if (!naRam(matrizes + uint32_t(int32_t(int16_t(r16(ram, G.lista + 2u * i))) * 64), 64)) return false;
        p.grupos.push_back(G);
        for (uint32_t v = 0;;) {
            const uint32_t conta = r16(ram, T + 4u); if (feito > conta) return false;
            const uint32_t n = std::min(G.total - v, conta - feito);
            if (n) {
                if (!naRam(C + feito * 12u, uint64_t(n) * 12u) || !C) return false;
                Trecho t{(C + feito * 12u) & kMascara, (G.verts & kMascara) + v * 32u, n, uint32_t(g), {0, 0, 0}};
                ossosDe(ram + (G.verts & kMascara) + (v ? v - 1u : G.total - 1u) * 32u, t.vi); // os ossos de um vertice estao no vertice anterior
                p.trechos.push_back(t); feito += n; v += n;
            }
            if (v >= G.total) break;
            feito = 0; T += 6u; if (!naRam(T, 6) || p.trechos.size() > 65536u) return false;
            C += r16(ram, T);
        }
    }
    return true;
}
inline void ossosDoGrupo(const uint8_t *ram, const Grupo &G, uint32_t matrizes, std::vector<uint8_t> &o) {
    o.resize(size_t(G.matrizes) * 64u);
    for (uint32_t i = 0; i < G.matrizes; ++i) std::memcpy(o.data() + size_t(i) * 64u, ram + ((matrizes + uint32_t(int32_t(int16_t(r16(ram, G.lista + 2u * i))) * 64)) & kMascara), 64);
}
inline bool rodar(uint8_t *ram, PS2Runtime *rt, uint32_t modelo, uint32_t matrizes, uint32_t destino) {
    static thread_local Plano p; Conferencia &K = conf(); const int m = modo();
    if (!m || rt->eeScheduler().px21TemTratadorDmac(9u)) return false;
    ++K.chamadas;
    if (!planejar(ram, modelo, matrizes, destino, p)) { K.recusas++; return false; }
    if (m == 2) {
        K.plano = p; K.ossos.resize(p.grupos.size()); for (size_t g = 0; g < p.grupos.size(); ++g) ossosDoGrupo(ram, p.grupos[g], matrizes, K.ossos[g]);
        K.ram = ram; K.antigo.clear(); px21skingpu::e().captura = &K.antigo; K.pendente = true; return false;
    }
    px21skingpu::Estado &s = px21skingpu::e(); s.atual.ok = false;
    uint32_t atual = ~0u, id = 0; std::shared_ptr<px21skingpu::Paleta> pal;
    for (const Trecho &t : p.trechos) {
        if (t.grupo != atual) {
            atual = t.grupo; id = s.proxPaleta; s.proxPaleta = (s.proxPaleta + 1u) % px21skingpu::kPaletas; auto &vaga = s.paletas[id];
            if (!vaga || vaga.use_count() > 1) vaga = std::make_shared<px21skingpu::Paleta>();
            ossosDoGrupo(ram, p.grupos[atual], matrizes, vaga->linhas); vaga->geracao = ++s.geracao; pal = vaga;
            if (uint8_t *d = rt->memory().getVU0Data()) std::memcpy(d, pal->linhas.data(), pal->linhas.size()); // como o original deixa
        }
        px21skingpu::Peca pc; pc.restRam = t.rest; pc.n = t.n; pc.paleta = id; pc.geracaoPaleta = pal->geracao; pc.pal = pal; for (int k = 0; k < 3; ++k) pc.vi[k] = t.vi[k];
        float pos[3]; int8_t nb[3]; px21skingpu::formula(*pal, ram + t.rest, t.vi[0], t.vi[1], t.vi[2], pos, nb);
        std::memcpy(pc.amostra, pos, 12); std::memcpy(pc.amostra + 12, pos, 12);
        if (t.n > 1u) { int32_t vi[3]; const uint8_t *u = ram + t.rest + (t.n - 1u) * 32u; ossosDe(u - 32u, vi); px21skingpu::formula(*pal, u, vi[0], vi[1], vi[2], pos, nb); std::memcpy(pc.amostra + 12, pos, 12); }
        std::memcpy(ram + t.pos, pc.amostra, 12); std::memcpy(ram + t.pos + (t.n - 1u) * 12u, pc.amostra + 12, 12);
        px21skingpu::guardarPeca(t.pos, std::move(pc));
    }
    return true;
}
// PX21_SKIN_INTEIRO=2: cada pedaco que o original registrou tem de caber num trecho nosso, com a mesma origem, os mesmos ossos e as mesmas matrizes
inline void conferirFim() {
    Conferencia &K = conf(); if (!K.pendente) return;
    K.pendente = false; px21skingpu::e().captura = nullptr; size_t i = 0;
    for (const auto &[pos, a] : K.antigo) {
        ++K.trechos; while (i < K.plano.trechos.size() && !(pos >= K.plano.trechos[i].pos && pos < K.plano.trechos[i].pos + K.plano.trechos[i].n * 12u)) ++i;
        const char *q = nullptr;
        if (i == K.plano.trechos.size()) { q = "sem trecho"; i = 0; }
        else {
            const Trecho &t = K.plano.trechos[i]; const uint32_t d = (pos - t.pos) / 12u; const auto &o = K.ossos[t.grupo];
            if ((pos - t.pos) % 12u || d + a.n > t.n) q = "tamanho"; else if (a.restRam != t.rest + d * 32u) q = "origem";
            else if (d == 0u && (a.vi[0] != t.vi[0] || a.vi[1] != t.vi[1] || a.vi[2] != t.vi[2])) q = "ossos";
            else if (std::memcmp(a.pal->linhas.data(), o.data(), std::min(a.pal->linhas.size(), o.size())) != 0) q = "matrizes";
            else if (a.pal->linhas.size() > o.size()) { // o original guardou linhas a mais: algum vertice DESTE trecho usa uma delas?
                 const uint8_t *ram = K.ram + a.restRam; int32_t vi[3] = {a.vi[0], a.vi[1], a.vi[2]};
                for (uint32_t k = 0; k < a.n && !q; ++k) {
                    int16_t h[8]; std::memcpy(h, ram + 32u * k + 16u, 16);
                    for (int b = 0; b < 3; ++b) if ((((uint32_t(vi[b]) * 16u) & 4095u) + 64u) > o.size()) {
                        if (h[4 + b] != 0) q = "osso fora do grupo com peso"; else ++K.semPeso; }
                    ossosDe(ram + 32u * k, vi);
                }
            }
        }
        if (q) K.diferentes++;
    }
}
} // namespace px21skininteiro
