// PX21 V80ty (etapa 19, parte 4): OS OBJETOS DOS EFEITOS 15AA40 / 15BE88 SEM LISTA E SEM VU1 (modelos desenhados por 115AE8 e 116718,
// os 2 casos raros que a V80tx ainda deixava com a original):
//   115AE8  brilho de luz num objeto (programa da familia 7, entradas 0x80/0x90): cor = ((normal . meio) + sobra) x ganho x cor da luz,
//           com meio = direcao da luz + direcao da camera, normalizado
//   116718  contorno/sombra do objeto (entradas 0xE0..0x150): cada vertice de costas para a luz anda na direcao dela; cor fixa 32
// O jogo continua fazendo as contas de matriz e visibilidade e grava cada bloco no espaco livre da lista; no fim do bloco, bloco() le o
// que ele gravou, transforma em pedido nativo (estado, matrizes ou parte) e devolve o espaco: nada fica na lista. As contas por vertice
// sao feitas na CPU (sao poucos objetos) e a malha segue pelo caminho normal dos modelos (cor por vertice, descarte de costas).
// PX21 V80uk: mais dois efeitos por vertice, usados pelas funcoes raras (159670 e a 2a metade da 148178):
//   mancha de luz projetada (familia 7, entradas 0x40/0x50): textura pela posicao vista da luz; alfa = (128 - distancia) x normal
//   refracao (familia 8, entradas 0x00/0x10): textura = a propria tela, lida onde o ponto deslocado do vertice cai na tela
// Traduzido do microcodigo (vu1_gerador/dis_fam.py, familia 7). Portavel (sem intrinsecos).
#pragma once
#include "runtime/reescrita/px21_partes_diretas.h"

namespace px21luzes {
using px21partes::kRam; using px21fluxo::Item; using px21fluxo::r32; using px21fluxo::r64;

struct Contas { std::atomic<uint64_t> blocos{0}, partes{0}, lotes{0}, recusadas{0}; };
inline Contas &contas() { static Contas c; return c; }
struct Programa { uint32_t entrada = 0, familia = 7; float mundo[16] = {}, proj[16] = {}, c0[4] = {}, c1[4] = {}; float dir[3] = {}, ganho = 0, sobra = 0, cor[4] = {}; px21f5prep::EstadoVu vu{}; uint32_t m1018[4] = {}; };
inline Programa &programa() { static thread_local Programa p; return p; }
inline int32_t corte255(float v) { return !(v > 0.0f) ? 0 : v > 255.0f ? 255 : int32_t(v); }
inline bool ligada() { return px21partes::ativa(px21fluxo::kModelos) && px21fluxo::modo() == 1; }
inline void relatorio() {
    static int64_t prox = 0; const int64_t t = px21relogio::segundos(); if (t < prox) return; prox = t + 10;
    
}

// entrada do programa: prepara as constantes a partir do que o jogo deixou em TOP+4.. (matriz, luz...). false = entrada desconhecida
// PX21 V80uk: matrizes em linhas, vetor na esquerda (v.x*l0 + v.y*l1 + v.z*l2 + w*l3), como o jogo guarda
inline void vezes(const float *M, const float *v, float w, float *r) { for (int k = 0; k < 4; ++k) r[k] = v[0] * M[k] + v[1] * M[4 + k] + v[2] * M[8 + k] + w * M[12 + k]; }
inline bool preparar(uint8_t *mem, uint32_t entrada, uint32_t familia = 7u) {
    Programa &P = programa(); P.entrada = 0; P.familia = familia;
    const auto q = [mem](uint32_t k, float *v) { std::memcpy(v, mem + (px21cenario::kTop + k) * 16u, 16); };
    if ((familia == 8u && (entrada == 0x00u || entrada == 0x10u)) || (familia == 7u && (entrada == 0x40u || entrada == 0x50u))) { // PX21 V80uk
        float A[16]; for (uint32_t k = 0; k < 4u; ++k) q(4u + k, P.mundo + 4u * k);
        if (familia == 8u) { std::memcpy(A, mem + 1019u * 16u, 64); q(8, P.c0); q(9, P.c1); }        // camera; centro e escala da tela
        else { for (uint32_t k = 0; k < 4u; ++k) q(8u + k, A + 4u * k); q(12, P.c0); q(13, P.c1); }   // vista da luz; posicao da luz e pesos da normal
        for (int k = 0; k < 4; ++k) vezes(A, P.mundo + 4 * k, P.mundo[4 * k + 3], P.proj + 4 * k);
        entrada |= 0x10000u | (familia << 20);
    } else if (familia != 7u) return false;
    else if (entrada == 0x80u || entrada == 0x90u) {
        float a[4], b[4], g[4], c[4]; q(8, a); q(11, b); q(9, g); q(10, c);
        float d[3]; for (int k = 0; k < 3; ++k) d[k] = a[k] + b[k];
        const float t2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2], n = t2 > 0.0f ? 1.0f / std::sqrt(t2) : 0.0f;
        for (int k = 0; k < 3; ++k) { P.dir[k] = d[k] * n; P.cor[k] = c[k] * 0.007874f; }
        P.cor[3] = c[3]; P.ganho = g[0]; P.sobra = g[1];
    } else if (entrada == 0xE0u || entrada == 0xF0u) { // descarte de costas normal (0x120/0x130 invertem a face: o jogo nao usa)
        float a[4]; q(8, a); std::memcpy(P.dir, a, 12);
    } else return false;
    // P x M: a mesma conta do preparo 0x150 da familia 5 (cor por vertice, descarte de costas)
    std::memset(mem + 1018u * 16u, 0, 16); P.vu = px21f5prep::EstadoVu{}; P.vu.mem = mem;
    if (!px21f5prep::executar(0x150u, px21cenario::kTop, P.vu)) return false;
    std::memcpy(P.m1018, mem + 1018u * 16u, 16);
    P.entrada = entrada; return true;
}
inline void vertices(const Programa &P, px21malha::Sublote &s) {
    if (s.skin) { px21skingpu::desfazerPlaca(*s.skin, s.crus.escrever(), s.vertices); s.skin.reset(); } // pose do esqueleto na CPU
    if (P.entrada >= 0x10000u) { // PX21 V80uk: textura projetada
        const auto f12 = [](float v) { v *= 4096.0f; return !(v > -2147483648.0f) ? INT32_MIN : v >= 2147483648.0f ? INT32_MAX : int32_t(v); };
        for (uint32_t i = 0; i < s.vertices; ++i) {
            uint8_t *v = s.crus.escrever() + 48u * i; float p[3], r[4], st[2]; int32_t c[4], uv[2]; std::memcpy(p, v, 12);
            if (P.familia == 8u) {
                float d[3]; uint32_t b[3]; std::memcpy(b, v + 32, 12); // o programa le as 3 palavras como numeros reais
                for (int k = 0; k < 3; ++k) { const uint32_t e = (b[k] >> 23) & 255u; if (!e) b[k] = 0; else if (e == 255u) b[k] = (b[k] & 0x80000000u) | 0x7F7FFFFFu; }
                std::memcpy(d, b, 12); vezes(P.proj, d, 1.0f, r);
                const float iw = r[3] != 0.0f ? 1.0f / r[3] : 0.0f; const bool corta = (P.entrada & 0x10u) != 0u;
                for (int k = 0; k < 2; ++k) st[k] = std::max(std::min((r[k] * iw - P.c0[k]) * P.c1[k], corta ? P.c1[2 + k] : 1.0f), 0.0f);
                float a; std::memcpy(&a, s.cabecalho + 12, 4); uint32_t w; std::memcpy(&w, &a, 4);
                c[0] = c[1] = c[2] = 128; c[3] = corta ? corte255(a) : int32_t(w & 255u);
            } else {
                int32_t n[3]; std::memcpy(n, v + 32, 12); float m[4]; vezes(P.mundo, p, 1.0f, m); vezes(P.proj, p, 1.0f, r); st[0] = r[0]; st[1] = r[1];
                float dist = 0, nl = 0; for (int k = 0; k < 3; ++k) { float d = m[k] - P.c0[k]; d *= d; dist += d * d; nl += float(n[k]) * P.c1[k]; }
                c[0] = c[1] = c[2] = 255; c[3] = corte255(std::max(128.0f - dist * P.c0[3], 0.0f) * nl);
            }
            uv[0] = f12(st[0]); uv[1] = f12(st[1]); std::memcpy(v + 16, uv, 8); std::memcpy(v + 32, c, 16);
        }
        s.atributoCor = true; s.uvEscalar = false; return;
    }
    const bool luz = P.entrada < 0xE0u;
    for (uint32_t i = 0; i < s.vertices; ++i) {
        uint8_t *v = s.crus.escrever() + 48u * i; int32_t n[4], c[4] = {32, 32, 32, 32}; std::memcpy(n, v + 32, 12);
        float d = float(n[0]) * P.dir[0] + float(n[1]) * P.dir[1] + float(n[2]) * P.dir[2];
        if (luz) {
            const float t = (d + P.sobra) * P.ganho;
            for (int k = 0; k < 3; ++k) c[k] = corte255(P.cor[k] * t);
            c[3] = P.cor[3] > -2147483648.0f && P.cor[3] < 2147483648.0f ? int32_t(P.cor[3]) : 0;
        } else {
            d /= 16.0f; // normal em 4 bits de fracao
            if (d < 0.0f) { float p[3]; std::memcpy(p, v, 12); for (int k = 0; k < 3; ++k) p[k] += P.dir[k] * d; std::memcpy(v, p, 12); }
        }
        std::memcpy(v + 32, c, 16);
    }
    s.atributoCor = true;
}
inline bool parte(uint8_t *m, uint32_t c, uint32_t cadeia, uint32_t prog, std::vector<Item> &itens, uint32_t familia = 7u) {
    px21cenario::Estado &e = px21cenario::estado(); uint8_t *mem = e.memVu.data();
    e.prog.valido = false; // o programa da familia 5 nao continua depois deste
    if (!e.temP) return false;
    std::memcpy(mem + 1019u * 16u, e.P, 64);
    if (prog && !preparar(mem, (prog & 0xFFFFu) * 8u, familia)) return false;
    Programa &P = programa(); if (!P.entrada) return false;
    thread_local std::vector<px21malha::Sublote> todos; todos.clear();
    if (!px21cenario::lerCadeia(m, cadeia & kRam & ~15u, todos)) return false;
    for (auto &s : todos) { if (s.posInteira || s.atributoCor || s.crus.size() < size_t(s.vertices) * 48u) return false; vertices(P, s); }
    thread_local std::vector<px21render::Familia5Lote> lotes; lotes.clear();
    const int32_t mat0[4] = {128, 128, 128, 128}, mat1[4] = {0, 0, 0, 0}; const uint32_t row[3] = {0, 0, 0}; // alfa do vertice x 1
    P.vu.mem = mem;
    if (!px21cenario::montarSublotes(nullptr, 0u, 0x150u, prog ? 0u : 1u, P.vu, P.m1018, mat0, mat1, mem, todos, row, false, true, lotes)) return false;
    px21partes::texturaDosLotes(m, c, lotes);
    contas().partes.fetch_add(1, std::memory_order_relaxed); contas().lotes.fetch_add(lotes.size(), std::memory_order_relaxed);
    Item i; i.grupo = px21render::familia5GuardarGrupo(std::move(lotes)); itens.push_back(std::move(i)); lotes.clear();
    return true;
}
// Fim de um bloco do jogo: [c+0x68, c+0x60). Vira pedido e o espaco volta para a lista.
inline void bloco(uint8_t *m, uint32_t c) {
    if (!ligada()) return;
    relatorio();
    const uint32_t ini0 = r32(m, c + 0x68u), ini = ini0 & kRam, fim = r32(m, c + 0x60u) & kRam;
    if (fim <= ini + 16u || fim - ini > 4096u) return;
    const uint32_t w3 = r32(m, ini + 12u), qw = (fim - ini) / 16u; std::vector<Item> itens; bool ok = true;
    if ((w3 >> 24) == 0x50u && qw > 2u) { // estado: etiqueta + GIFtag + pares registro/valor
        for (uint32_t k = 2; k < qw; ++k) itens.push_back({false, uint8_t(r64(m, ini + 16u * k + 8u) & 0x7Fu), r64(m, ini + 16u * k)});
    } else if ((w3 & 0xFF00FFFFu) == 0x6C008004u) { // matrizes e luz em TOP+4..
        std::memcpy(px21cenario::estado().memVu.data() + (px21cenario::kTop + 4u) * 16u, m + ini + 16u, std::min(((w3 >> 16) & 0xFFu), 12u) * 16u);
        px21partes::chamada().temRow = false;
    } else if (r32(m, ini + 16u) == 0x6E024000u) ok = parte(m, c, r32(m, ini + 4u), r32(m, ini + 28u), itens);
    else return; // bloco desconhecido: fica na lista como a original escreveu
    px21partes::w32(m, c + 0x60u, ini0);
    contas().blocos.fetch_add(1, std::memory_order_relaxed);
    if (!ok) contas().recusadas.fetch_add(1, std::memory_order_relaxed);
    if (!itens.empty()) px21fluxo::pedir(m, c, px21fluxo::kModelos, std::move(itens));
}
// etiqueta de programa da VU1 que a original acabou de gravar (16 bytes): no PC nao ha o que fazer
inline void semPrograma(uint8_t *m, uint32_t c) {
    if (!ligada()) return;
    const uint32_t cur = r32(m, c + 0x60u);
    if ((r32(m, (cur - 16u) & kRam) >> 28) == 3u) px21partes::w32(m, c + 0x60u, cur - 16u);
}
} // namespace px21luzes
