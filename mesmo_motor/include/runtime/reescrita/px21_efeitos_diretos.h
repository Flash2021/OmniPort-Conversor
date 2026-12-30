#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_menu.h" // PX21 V80wp
#include "runtime/reescrita/px21_partes_diretas.h"
#include "runtime/reescrita/px21_copia_brilho.h"
#include "runtime/reescrita/px21_particulas_f7.h"
#include "runtime/reescrita/px21_particulas_contador.h"
#include "runtime/reescrita/px21_chaves.h" // V81v

// PX21 V80tx (etapa 19, parte 4): PARTICULAS, EFEITOS E O RESTO DO QUADRO SEM LISTA (as ultimas funcoes que ainda escreviam nela):
//   192798 / 1922A0 / 192488  particulas: a lista ligada do jogo vira direto o lote que a placa desenha (sem memoria da VU1)
//   154120                    brilho: so o estado (com as 8 camadas apagadas ninguem le a copia da cena: ela deixou de ser feita)
//   153A98 / 153328 / 1536E8  escurecer / clarear / colorir a tela inteira;  12AEE0  retangulo liso da tela
//   15AA40 / 15BE88 / 1A06A8  estado em volta dos efeitos;  1A0878 e 143D58  camera (a projecao vai direto para quem monta os modelos)
//   143AC0 / 14ED10 / 14EF38 / 14FCB8  estado do comeco, do HUD e do fim do quadro, e a limpeza da imagem auxiliar
// Os programas da VU1 que elas mandavam (0x2151C0, 0x219B70, 0x2144C0) nao sao mais pedidos: nada do PC os usa.
// Casos raros (nunca vistos nos testes: camadas de brilho acesas, objetos da 15AA40/15BE88) ficam com a original, contados.
// PX21_FLUXO_NATIVO: 0 original, 1 direto, 2 a original escreve e cada bloco e comparado. Portavel (sem intrinsecos).

namespace px21efeitos {
using px21partes::Ponto; using px21partes::kRam; using px21partes::r8; using px21partes::r16; using px21partes::w8; using px21partes::w32;
using px21fluxo::Item; using px21fluxo::r32; using px21fluxo::r64; using px21fluxo::rf;
constexpr uint32_t kGlobal = px21end::E_266C70; // objeto global do jogo

struct Contas { std::atomic<uint64_t> grupos{0}, particulas{0}, lotesIguais{0}, lotesDiferentes{0}; };
inline Contas &contas() { static Contas c; return c; }
inline bool ativa(uint32_t f) {
    static int64_t prox = 0; const int64_t t = px21relogio::segundos();
    if (t >= prox) {
        prox = t + 10; 
    }
    return px21fluxo::ligada(f);
}
inline bool raro(const char *quem) {
    
    return false;
}
inline void alvoMistura(uint8_t *m, uint32_t c, int b0, int b1, int b2) { // estado atual guardado no contexto do jogo (-1 = nao muda)
    if (px21fluxo::modo() != 1) return;
    if (b0 >= 0) w8(m, c + 0x3B0u, uint32_t(b0)); if (b1 >= 0) w8(m, c + 0x3B1u, uint32_t(b1)); if (b2 >= 0) w8(m, c + 0x3B2u, uint32_t(b2));
}
// bloco so de estado. 'antes' = etiqueta de programa da VU1 (16 bytes) que a original grava antes dele
inline bool estado(uint8_t *m, uint32_t c, uint32_t f, uint32_t antes, std::initializer_list<std::pair<uint8_t, uint64_t>> l) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f); P.cur += antes; P.regs(l); return P.fim();
}
inline bool soPrograma(uint32_t f) { return ativa(f) && px21fluxo::modo() == 1; } // etiqueta de programa da VU1: no PC nao ha o que fazer


// ---------------- camera ----------------
inline bool camera(uint8_t *m, uint32_t c, uint32_t f, uint32_t proj) {
    if (!soPrograma(f)) return false;
    px21cenario::camera(m, proj);
    return true;
}
inline bool camera1A0878(uint8_t *m, uint32_t c, uint32_t obj) {
    if (!camera(m, c, px21fluxo::kCamera, obj)) return false;
    alvoMistura(m, c, -1, 2, -1);
    return estado(m, c, px21fluxo::kCamera, 0u, {{0x47, r64(m, c + 0x440u)}});
}

// ---------------- particulas ----------------
struct Grupo { px21particulas::Matriz M; std::vector<float> pos; std::vector<uint32_t> cor; bool espera = false; uint32_t cur = 0, prox = 0, n = 0; uint32_t cab[4] = {}; uint64_t tag = 0; };
inline Grupo &grupo() { static thread_local Grupo g; return g; }
// 1922A0 (com camera de efeito) / 192488 (particulas da tela): matriz e tamanho na tela
inline bool matriz(const uint8_t *m, bool daTela) {
    if (!soPrograma(px21fluxo::kParticulas)) { if (!ativa(px21fluxo::kParticulas)) return false; }
    Grupo &G = grupo(); const uint32_t ctx = r32(m, kGlobal + 0x78u);
    const uint32_t de = daTela ? r32(m, r32(m, kGlobal + 0x4Cu) + 0x64u) + 0x40u : ctx + 0x80u;
    std::memcpy(G.M.c, m + (de & kRam), 64);
    float e = 1.0f;
    if (!daTela) { const uint32_t k = 0xBBC0C0C1u; float f; std::memcpy(&f, &k, 4); e = FPU_MUL_S(rf(m, r32(m, ctx + 0x374u) + 0x54u), f); }
    G.M.escala[0] = r32(m, r32(m, kGlobal + 0xA4u) + 4u) ? FPU_MUL_S(e, px21menu::fatorHud()) : e; /* V80wp: era 0,75 fixo */ G.M.escala[1] = e; // tela larga
    return px21fluxo::modo() == 1;
}
// Um grupo (mesma textura e mesmo tipo, ate 100) a partir de 'p'. Devolve em 'prox' a particula seguinte da lista do jogo.
inline bool particulas(uint8_t *m, uint32_t c, uint32_t dono, uint32_t p0, uint32_t mascara, bool sumindo, uint32_t &prox) {
    if (!ativa(px21fluxo::kParticulas)) return false;
    px21partes::verificar(m);
    Grupo &G = grupo(); G.pos.clear(); G.cor.clear();
    const uint32_t tex = r32(m, p0 + 4u), tipo = r32(m, p0 + 8u);
    const float px = rf(m, c + 0x320u), py = rf(m, c + 0x324u), pz = rf(m, c + 0x328u), pw = rf(m, c + 0x32Cu), longe = rf(m, c + 0x340u);
    const float porNevoa = rf(m, c + 0x350u); const uint32_t nevoa = r32(m, c + 0x370u);
    const bool escondido = (mascara & r32(m, p0 + 0x88u)) != 0u;
    float doisPi, voltas, porByte, doisTercos, minimo;
    { const uint32_t k[5] = {0x3AC90FDBu, 0x44A2F983u, 0x3B808081u, 0x3F2AAAABu, 0x3C23D70Au}; std::memcpy(&doisPi, k, 4); std::memcpy(&voltas, k + 1, 4); std::memcpy(&porByte, k + 2, 4); std::memcpy(&doisTercos, k + 3, 4); std::memcpy(&minimo, k + 4, 4); }
    uint32_t p = p0, n = 0;
    while (p && r32(m, p + 4u) == tex && r32(m, p + 8u) == tipo && n < 100u) {
        const uint32_t s = p; p = r32(m, s);
        if (escondido) continue;
        const float x = rf(m, s + 0x20u), y = rf(m, s + 0x24u), z = rf(m, s + 0x28u);
        const float d = FPU_ADD_S(FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(px, x), FPU_MUL_S(py, y)), FPU_MUL_S(pz, z)), pw); // distancia da camera
        if (!(minimo < d) || (sumindo && !(d <= longe))) continue;
        const float perto = d < 1.5f ? FPU_MUL_S(d, doisTercos) : 1.0f; // some ao encostar na camera
        const uint64_t cor = r64(m, s + 0x70u);
        float a = FPU_MUL_S(float(int16_t(cor >> 48)), perto);
        if (sumindo) { // some ao longe pela tabela de nevoa do jogo
            const int32_t i = PX21_EE_CVT_W_S(FPU_MUL_S(d < 1.0f ? 1.0f : d, porNevoa));
            a = FPU_MUL_S(a, FPU_MUL_S(float(r8(m, nevoa + uint32_t(i < 256 ? i : 255))), porByte));
        }
        const uint32_t alfa = uint32_t(PX21_EE_CVT_W_S(a)) & 0xFFFFu;
        if (sumindo && !alfa) continue;
        const float giro = FPU_MUL_S(FPU_MUL_S(float(r16(m, s + 0x94u)), doisPi), voltas); const uint32_t g = uint32_t(PX21_EE_CVT_W_S(giro));
        const uint32_t quadro = r16(m, s + 0x10u) >> 8; float fq; std::memcpy(&fq, &quadro, 4);
        const float v[8] = {x, y, z, FPU_MUL_S(FPU_MUL_S(rf(m, s + 0x54u), perto), 128.0f), fq, rf(m, px21end::E_22A940 + 4u * (g & 0x1FFFu)), rf(m, px21end::E_22A940 + 4u * ((g + 0x800u) & 0x1FFFu)), 0.0f};
        G.pos.insert(G.pos.end(), v, v + 8);
        G.cor.push_back(uint32_t((cor >> 8) & 0xFFu) | (uint32_t((cor >> 24) & 0xFFu) << 8) | (uint32_t((cor >> 40) & 0xFFu) << 16) | ((alfa >> 8) << 24));
        ++n;
    }
    prox = p; G.n = n; G.prox = p;
    const float su = 1.0f / float((tipo & 7u) + 1u); // quadros lado a lado na textura
    G.tag = (r64(m, dono + 0x2E0u) & ~0x7FFFull) | (n & 0x7FFFu);
    std::memcpy(G.cab, &su, 4); G.cab[1] = n; G.cab[2] = 0x45000000u; G.cab[3] = 0x44200000u;
    uint64_t alfaReg; uint32_t mist;
    switch (tipo & 0x1700000u) {
    case 0x100000u: mist = 0; alfaReg = r64(m, c + 0x3C8u); break;
    case 0x400000u: mist = 2; alfaReg = r64(m, c + 0x3D8u); break;
    case 0x1000000u: mist = 3; alfaReg = r64(m, c + 0x3E0u); break;
    default: mist = 1; alfaReg = r64(m, c + 0x3D0u); break;
    }
    if (px21fluxo::modo() != 1) { G.espera = true; G.cur = r32(m, c + 0x60u) & kRam; return false; }
    w8(m, c + 0x3B0u, mist);
    if (!n) return true;
    contas().grupos.fetch_add(1, std::memory_order_relaxed); contas().particulas.fetch_add(n, std::memory_order_relaxed);
    px21particulas::Lote L; L.tagLo = G.tag;
    // V80ux: sem a reserva antiga (o pacote exato do diagnostico saiu)
    L.ps.reserve(n); alignas(16) uint8_t v[64] = {};
    for (uint32_t k = 0; k < n; ++k) {
        const uint32_t q = G.cor[k], cs[4] = {q & 0xFFu, (q >> 8) & 0xFFu, (q >> 16) & 0xFFu, q >> 24};
        std::memcpy(v + 16, cs, 16); std::memcpy(v + 32, &G.pos[8u * k], 32);
        L.ps.push_back(px21particulas::gerar(G.M, su, 2048.0f, 640.0f, v));
    }
     px21particulas::stats().particulas.fetch_add(n, std::memory_order_relaxed);
    px21particulas::desenhadas().fetch_add(n, std::memory_order_relaxed);
    std::vector<Item> itens; itens.push_back({false, 0x42, alfaReg});
    Item i; i.v = (G.tag >> 47) & 0x7FFu; i.particulas = px21particulas::guardar(std::move(L)); itens.push_back(std::move(i));
    px21fluxo::pedir(m, c, px21fluxo::kParticulas, std::move(itens));
    return true;
}
// modo 2: o grupo que a original acabou de escrever e igual ao calculado?
inline void conferirGrupo(const uint8_t *m, uint32_t prox) {
    Grupo &G = grupo(); if (!G.espera) return; G.espera = false;
    const uint32_t b = (G.cur + 48u) & kRam, n = G.n; bool ok = prox == G.prox;
    if (n && ok) {
        ok = !std::memcmp(m + b + 16u, G.cab, 16) && r64(m, b + 32u) == G.tag;
        for (uint32_t k = 0; k < n && ok; ++k) ok = !std::memcmp(m + b + 56u + 32u * k, &G.pos[8u * k], 32);
        for (uint32_t k = 0; k < n && ok; ++k) ok = r32(m, b + 56u + 32u * n + 8u + 4u * k) == G.cor[k];
    }
    (ok ? contas().lotesIguais : contas().lotesDiferentes).fetch_add(1, std::memory_order_relaxed);
    static std::atomic<int> mostras{0};
    if (!ok && mostras.fetch_add(1) < 10) {
        for (uint32_t k = 0; n && k < 8u; ++k) { uint32_t q; std::memcpy(&q, &G.pos[k], 4); }
    }
}

// ---------------- telas inteiras ----------------
constexpr uint64_t kRecorte = 0x1bf0000027f0000ull, kQ1 = 0x3F80000000000000ull;
inline bool tela(uint8_t *m, uint32_t c, PS2Runtime *rt, uint32_t altura, std::initializer_list<std::pair<uint8_t, uint64_t>> l, uint32_t prim, uint32_t rgba) {
    Ponto P(m, c, px21fluxo::kTelas); P.regs(l);
    if (P.confere) return false;
    Item i; i.forma = px21partes::retangulo(m, rt, prim, rgba, 0u, 0u, 0x2800u, altura * 16u);
    std::static_pointer_cast<px21cen2d::Desenho>(i.forma)->z = 0.0f; // os retangulos fixos do jogo tem profundidade 0
    P.itens.push_back(std::move(i)); 
    return P.fim();
}
inline int64_t limitar(float v, float vezes, int32_t max) { const int32_t i = PX21_EE_CVT_W_S(FPU_MUL_S(v, vezes)); return i <= max ? i : max; }
inline bool tela153A98(uint8_t *m, PS2Runtime *rt, uint32_t lista, uint64_t forca) {
    return ativa(px21fluxo::kTelas) && tela(m, lista - 0x60u, rt, 448u, {{0x41, kRecorte}, {0x19, 0u}, {0x48, 0x30000u}, {0x4F, 0x1010000DCull}, {0x4D, 0x00FFFFFF000A0050ull}, {0x00, 0x206u}, {0x01, (forca << 24) | kQ1}}, 0x206u, uint32_t(forca << 24));
}
inline bool tela1536E8(uint8_t *m, PS2Runtime *rt, uint32_t lista, uint32_t cor) {
    if (!ativa(px21fluxo::kTelas)) return false;
    const uint64_t rgb = uint64_t(limitar(rf(m, cor), 255.0f, 255) | (limitar(rf(m, cor + 4u), 255.0f, 255) << 8) | (limitar(rf(m, cor + 8u), 255.0f, 255) << 16));
    const uint64_t alfa = (uint64_t(limitar(rf(m, cor + 12u), 128.0f, 255)) << 32) | 0xA4u;
    return tela(m, lista - 0x60u, rt, 448u, {{0x41, kRecorte}, {0x19, 0u}, {0x48, 0x30000u}, {0x4F, 0x1010000DCull}, {0x4D, 0xA0050u}, {0x43, alfa}, {0x00, 0x246u}, {0x01, rgb | kQ1}}, 0x246u, uint32_t(rgb));
}
inline bool tela153328(uint8_t *m, PS2Runtime *rt, uint32_t lista, uint32_t cor) {
    if (!ativa(px21fluxo::kTelas)) return false;
    const uint64_t rgba = uint64_t(limitar(rf(m, cor), 255.0f, 255) | (limitar(rf(m, cor + 4u), 255.0f, 255) << 8) | (limitar(rf(m, cor + 8u), 255.0f, 255) << 16) | (limitar(rf(m, cor + 12u), 128.0f, 128) << 24));
    return tela(m, lista - 0x60u, rt, 448u, {{0x41, kRecorte}, {0x19, 0u}, {0x48, 0x30000u}, {0x4F, 0x1010000DCull}, {0x4D, 0xFF000000000A0050ull}, {0x43, 0x8000000044ull}, {0x00, 0x246u}, {0x01, rgba | kQ1}}, 0x246u, uint32_t(rgba));
}
// 14FCB8: limpa a imagem auxiliar (fbp 220, 640x224) e a profundidade dela; pacote fixo 0x101400 do jogo
inline bool limparAuxiliar(uint8_t *m, PS2Runtime *rt, uint32_t c) {
    if (!soPrograma(px21fluxo::kTelas)) return false;
    static const bool ok = [m] { static const uint8_t rg[7] = {0x19, 0x41, 0x4D, 0x4F, 0x48, 0x00, 0x01}; bool b = r64(m, px21end::E_101400) == 0x1000000000000007ull && r64(m, px21end::E_101480) == 0x2400000000008014ull;
        for (uint32_t k = 0; k < 7u; ++k) b = b && r64(m, px21end::E_101418 + 16u * k) == rg[k]; return b; }();
    if (!ok) return raro("14FCB8");
    const auto v = [m](uint32_t k) { return r64(m, px21end::E_101410 + 16u * k); };
    return tela(m, c, rt, 224u, {{0x19, v(0)}, {0x41, v(1)}, {0x4D, v(2)}, {0x4F, v(3)}, {0x48, v(4)}, {0x00, v(5)}, {0x01, v(6)}}, uint32_t(v(5)), uint32_t(v(6)));
}
// 12AEE0: retangulo liso do tamanho da tela com a cor do objeto
inline bool retanguloDaTela(uint8_t *m, PS2Runtime *rt, uint32_t o, uint32_t c) {
    if (!soPrograma(px21fluxo::kTelas)) return false;
    const uint64_t lo = r64(m, o), prim = (lo >> 47) & 0x7FFu;
    if (!((lo >> 46) & 1u) || ((lo >> 58) & 3u) || (lo >> 60) != 2u || ((r64(m, o + 8u) & 0xFFu) != 0x41u && (r64(m, o + 8u) & 0xFFu) != 0x51u) || (prim & 7u) != 3u || (prim & 0x30u)) return raro("12AEE0");
    const uint64_t novo = (lo & ~0x7FFFull) | 6u; std::memcpy(m + (o & kRam & ~7u), &novo, 8);
    const uint32_t tam = r32(m, c + 0x364u), x = (0x800u - (r32(m, tam) >> 1)) << 4, y = (0x800u - (r32(m, tam + 4u) >> 1)) << 4;
    const uint32_t rgba = r8(m, o + 0x10u) | (uint32_t(r8(m, o + 0x11u)) << 8) | (uint32_t(r8(m, o + 0x12u)) << 16) | (r32(m, o + 0x1Cu) << 24);
    Item i; i.forma = px21partes::retangulo(m, rt, prim, rgba, x, y, x + 0x2800u, y + 0x1C00u);
    std::vector<Item> itens; itens.push_back(std::move(i)); itens.push_back({false, 0x00, prim}); itens.push_back({false, 0x01, rgba | kQ1});
    px21fluxo::pedir(m, c, px21fluxo::kTelas, std::move(itens)); 
    return true;
}

// ---------------- 154120: brilho ----------------
inline bool brilho(uint8_t *m, uint32_t o, uint32_t lista) {
    if (!soPrograma(px21fluxo::kBrilho)) return false;
    for (uint32_t i = 0; i < 8u; ++i) if (r32(m, o + 0x61Cu + i * 0x60u) & 0x7FFFFFFFu) return raro("154120 com camada de brilho acesa");
    static const bool ok = px21brilho::pacoteOk(m);
    if (!ok) return raro("154120 (pacote fixo)");
    std::vector<Item> itens; itens.reserve(17);
    for (uint32_t k = 0; k < 9u; ++k) itens.push_back({false, px21brilho::kRegs[k], r64(m, px21brilho::kPacote + 16u + k * 16u)});
    for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x43, 0x44u}, {0x19, 0x720000006C00ull}, {0x48, 0x50000u}, {0x4F, 0x010000DCu}, {0x4D, 0xA0050u}, {0x07, 0x2A802AE60ull}, {0x15, 0x24u}, {0x09, 0x6FC009FC00Aull}})
        itens.push_back({false, r.first, r.second});
    px21fluxo::pedir(m, lista - 0x60u, px21fluxo::kBrilho, std::move(itens));
    return true;
}

// ---------------- 15AA40 / 15BE88: objetos de efeito (numero -> objeto vivo) ----------------
inline bool vivo(const uint8_t *m, uint32_t numero) { const uint32_t t = r32(m, px21end::E_222594) + (numero & 0x1FFu) * 8u; return r32(m, t) == numero && r32(m, t + 4u) != 0u; }
inline bool efeitos15AA40(const uint8_t *m, uint32_t a) {
    if (!soPrograma(px21fluxo::kQuadro)) return false;
    for (uint32_t i = 0; i < 16u; ++i) if (vivo(m, r32(m, a + 0x40u * i))) return false; // V80ty: os objetos vao direto por px21_luzes_diretas.h
    return true; // nada a desenhar: so restavam os programas da VU1
}
inline bool efeitos15BE88(uint8_t *m, uint32_t a) {
    if (!soPrograma(px21fluxo::kQuadro)) return false;
    for (uint32_t i = 0; i < 32u; ++i) if (vivo(m, r32(m, a + 4u * i))) return false; // V80ty
    const uint32_t c = r32(m, px21end::E_266CE8); alvoMistura(m, c, 0, 3, -1);
    return estado(m, c, px21fluxo::kQuadro, 0u, {{0x47, r64(m, c + 0x448u)}, {0x42, r64(m, c + 0x3C8u)}});
}
} // namespace px21efeitos

// PX21 V80uj (etapa 19, parte 4): BRILHOS COM TEXTURA NA TELA sem lista (129720 = estado; 129998, 129D18, 129FA8, 12A1D0 e 12A3D8 = um
// retangulo cada). O jogo calcula cor, textura e cantos num quadro proprio de 64 bytes (tabela em 0x255E70): o PC desenha direto dele, no
// lugar da copia para a lista. Nenhuma gravacao passou por aqui ate 12/12/2026: PX21_RELATORIOS=1 avisa na primeira vez.
namespace px21brilhos {
using px21fluxo::r32; using px21fluxo::r64; using px21fluxo::rf;
inline uint32_t &primAtual() { static thread_local uint32_t p = 0x56u; return p; }
// 129720: mistura escolhida (indice), teste e se usa textura. A mistura atual fica guardada no contexto, como na original.
inline bool estado(uint8_t *m, uint32_t c, uint32_t indice, uint32_t prim) {
    primAtual() = prim & 0x7FFu;
    return px21efeitos::estado(m, c, px21fluxo::kQuadro, 0u, {{0x42, r64(m, c + 0x3C8u + indice * 8u)}, {0x47, r64(m, c + 0x438u)}, {0x00, prim}});
}
// quadro: +10 cor, +14 q, +18 s,t | +20 canto (x,y), +24 profundidade | +28 s,t | +30 canto oposto
inline bool desenhar(uint8_t *m, PS2Runtime *rt, uint32_t c, uint32_t q) {
    if (!px21efeitos::ativa(px21fluxo::kQuadro) || px21fluxo::modo() != 1) return false;
    const uint32_t prim = primAtual(), a = r32(m, q + 0x20u), b = r32(m, q + 0x30u);
    px21fluxo::Item i; i.forma = px21partes::retangulo(m, rt, prim, r32(m, q + 0x10u), a & 0xFFFFu, a >> 16, b & 0xFFFFu, b >> 16);
    auto D = std::static_pointer_cast<px21cen2d::Desenho>(i.forma); D->doEstado = true; D->zi = r32(m, q + 0x34u);
    if (prim & 0x10u) {
        std::vector<px21render::Familia5Lote> l(1); px21partes::texturaDosLotes(m, c, l);
        if (!l[0].texEe) return px21efeitos::raro("brilho na tela com textura de alvo");
        D->tex = *l[0].texEe; const float f = rf(m, q + 0x14u);
        for (int k = 0; k < 4; ++k) { const uint32_t o = q + ((k & 2) ? 0x28u : 0x18u), p = q + ((k & 1) ? 0x2Cu : 0x1Cu); D->s[k] = rf(m, o); D->t[k] = rf(m, p); D->q[k] = f; }
    }
    static std::atomic<uint64_t> n{0};
    
    return px21fluxo::pedir(m, c, px21fluxo::kQuadro, {std::move(i)});
}
} // namespace px21brilhos
