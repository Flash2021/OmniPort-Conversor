// PX21 V80tw (etapa 19, parte 4): MODELOS E CENARIO SEM LISTA, o grupo inteiro: 10DD30 (modelos), 110850 (modelos sumindo/aparecendo),
// 1337F8 (cenario) e 134138 (cenario transparente). As quatro repetem os mesmos tipos de gravacao; o jogo continua fazendo as contas
// (visibilidade, distancia, esqueleto) e cada gravacao vira uma chamada direta:
//   linha (posicao do objeto do cenario) | matrizes (posicao, luz, cor) | estado do material | a parte (malha + cores + programa) |
//   2a passada do cenario | imagem do reflexo (um retangulo liso e um com textura, num alvo proprio) | parte do reflexo.
// A parte e montada na hora (px21cenario::montarParteDe) com a textura do ultimo envio deste contexto e vira um grupo de lotes: nao ha
// mais etiqueta 'call', troca por marca nem leitura da lista. PX21_FLUXO_NATIVO: 0 original, 1 direto, 2 a original escreve e cada
// bloco e comparado com o que o caminho direto calcula. Portavel (as contas com SSE sao so as das macros do projeto).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "ps2_runtime_macros.h"
#include "ps2_runtime.h"
#include "PX21_ee_fpu_v5.h"
#include "runtime/reescrita/px21_cenario_ee.h"
#include "runtime/reescrita/px21_2d_cenario.h"
#include "runtime/reescrita/px21_fluxo_nativo.h"

namespace px21partes {
using px21fluxo::Item; using px21fluxo::r32; using px21fluxo::r64; using px21fluxo::rf;
constexpr uint32_t kRam = (32u << 20) - 1u;
inline uint8_t r8(const uint8_t *m, uint32_t a) { return m[a & kRam]; }
inline uint16_t r16(const uint8_t *m, uint32_t a) { uint16_t v; std::memcpy(&v, m + (a & kRam & ~1u), 2); return v; }
inline void w8(uint8_t *m, uint32_t a, uint32_t v) { m[a & kRam] = uint8_t(v); }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }

enum Tipo { kLinha, kMatrizes, kEstado, kParte, kRetangulo, kTipos };
struct Contas { std::atomic<uint64_t> partes{0}, lotes{0}, recusadas{0}, iguais[kTipos] = {}, diferentes[kTipos] = {}; };
inline Contas &contas() { static Contas c; return c; }
struct Esperado { uint32_t fn, tipo, end; std::vector<uint8_t> b; };
struct Chamada { uint32_t row[3] = {}; bool temRow = false, reflexoDireto = false; std::vector<Esperado> esperados; };
inline Chamada &chamada() { static thread_local Chamada c; return c; }
// textura em uso no contexto (uma leitura por envio)
struct EmUso { uint32_t obj = 0; uint64_t serial = ~0ull; bool alvo = false; std::shared_ptr<const px21dois::Textura> tx; };
inline std::unordered_map<uint32_t, EmUso> &emUso() { static std::unordered_map<uint32_t, EmUso> m; return m; }

inline void relatorio() {
    static int64_t prox = 0; const int64_t t = px21relogio::segundos(); if (t < prox) return; prox = t + 10;
    
}
inline bool ativa(uint32_t f) {
    relatorio();
    const bool modelo = f == px21fluxo::kModelos || f == px21fluxo::kModelosAlfa;
    return px21fluxo::ligada(f) && px21cenario::modo(modelo ? px21cenario::kModelos : px21cenario::kCenario) == 1;
}
// modo 2: compara o que a original escreveu desde o ultimo gancho
inline void verificar(const uint8_t *m) {
    if (px21fluxo::modo() != 2) return;
    Chamada &C = chamada(); static std::atomic<int> mostras{0};
    for (const Esperado &e : C.esperados) {
        const bool ok = e.end + e.b.size() <= kRam && !std::memcmp(m + e.end, e.b.data(), e.b.size());
        (ok ? contas().iguais : contas().diferentes)[e.tipo].fetch_add(1, std::memory_order_relaxed);
        if (ok || mostras.fetch_add(1, std::memory_order_relaxed) >= 20) continue;
        for (size_t i = 0; i + 4u <= e.b.size() && i < 64u; i += 4u) { uint32_t v; std::memcpy(&v, e.b.data() + i, 4);  }
    }
    C.esperados.clear();
}

// Um ponto de gravacao do jogo: junta o que ele pede. fim(): true = direto (pular a original).
struct Ponto {
    uint8_t *m; uint32_t c, fn; bool confere; uint32_t cur; std::vector<Item> itens = px21fluxo::vetor(); // V80wb: da reserva
    Ponto(uint8_t *mem, uint32_t ctxp, uint32_t f) : m(mem), c(ctxp & kRam), fn(f), confere(px21fluxo::modo() != 1), cur(r32(mem, ctxp + 0x60u) & kRam) { verificar(mem); }
    void esperar(uint32_t tipo, uint32_t ofs, const void *p, size_t n) { const uint8_t *b = static_cast<const uint8_t *>(p); chamada().esperados.push_back({fn, tipo, cur + ofs, std::vector<uint8_t>(b, b + n)}); }
    void regs(std::initializer_list<std::pair<uint8_t, uint64_t>> l) {
        uint32_t o = 32u;
        for (const auto &r : l) { if (confere) { const uint64_t v[2] = {r.second, r.first}; esperar(kEstado, o, v, 16); } else itens.push_back({false, r.first, r.second}); o += 16u; }
        cur += o;
    }
    void byte(uint32_t ofs, uint32_t v) { if (!confere) w8(m, c + ofs, v); } // estado atual guardado no contexto do jogo
    void parte(uint32_t cadeia, uint32_t mat0, uint32_t mat1, uint32_t programa);
    bool fim() { if (!confere && !itens.empty()) px21fluxo::pedir(m, c, fn, std::move(itens)); return !confere; }
};

inline void texturaDosLotes(uint8_t *m, uint32_t c, std::vector<px21render::Familia5Lote> &lotes) {
    px21cenario::Estado &e = px21cenario::estado();
    const auto it = e.ultimoEnvio.find(c);
    const uint32_t obj = it != e.ultimoEnvio.end() ? it->second.obj : (r32(m, c + 0x2Cu) & kRam & ~3u);
    const uint64_t serial = it != e.ultimoEnvio.end() ? it->second.serial : 0u;
    EmUso &u = emUso()[c];
    if (u.serial != serial || u.obj != obj) { // as mesmas regras do px21cenario::processar (V80gw..V80hd)
        u = EmUso{}; u.obj = obj; u.serial = serial;
        const uint32_t vt = obj ? px21dois::r32(m, obj) : 0u;
        u.alvo = vt == px21dois::kVtblTexturaAlvo;
        if (!u.alvo && vt == px21dois::kVtblTextura && px21dois::r32(m, obj + 0x40u) == 0u && e.lembradas.find(obj) == e.lembradas.end()) { u.alvo = true;  }
        if (!u.alvo) {
            u.tx = px21cenario::texturaDoObjeto(m, obj, px21dois::fotoTextura(m, obj)); // V81r
        } else if (vt == px21dois::kVtblTexturaAlvo) e.texAlvo.fetch_add(1, std::memory_order_relaxed);
    }
    if (u.alvo) { for (auto &l : lotes) l.alvoEe = true; return; }
    const auto &cands = e.candsResto; /* V81m: publicada por esta mesma thread */ const uint32_t n = cands ? uint32_t(cands->size()) : 0u;
    for (auto &l : lotes) { l.texEe = u.tx; l.alvoEe = !u.tx; l.rdramEe = m; l.texCands = cands; l.texCandFim = n; } // sem objeto legivel: escolhe pelo TEX0, como no resto da lista
}

// programa: 0 = continua o anterior; senao 0x15000000 | entrada
inline void Ponto::parte(uint32_t cadeia, uint32_t mat0, uint32_t mat1, uint32_t programa) {
    { // V80zzk (teste): PX21_TESTE_00D0=1 manda as pecas inteiras (00c0, 0100, 0110) pelo 00d0; PX21_DIAG_PROGRAMAS=1 diz cada programa na 1a vez
        static const bool teste = false, diz = false;
        if (teste) { const uint32_t i = (programa & 0xFFFFu) * 8u; if (programa && (i == 0xC0u || i == 0x100u || i == 0x110u)) programa = 0x15000000u | (0xD0u / 8u); }
    }
    if (confere) { esperar(kParte, 4u, &cadeia, 4); const uint32_t w[3] = {mat0, mat1, programa}; esperar(kParte, 20u, w, 12); cur += 32u; return; }
    px21cenario::Estado &e = px21cenario::estado(); const Chamada &C = chamada();
    if (e.temP) std::memcpy(e.memVu.data() + 1019u * 16u, e.P, 64u);
    uint8_t mb[8]; std::memcpy(mb, &mat0, 4); std::memcpy(mb + 4, &mat1, 4);
    thread_local std::vector<px21render::Familia5Lote> lotes;
    if (!px21cenario::montarParteDe(m, 0u, cadeia, programa, mb, C.row, C.temRow, true, lotes)) { contas().recusadas.fetch_add(1, std::memory_order_relaxed); return; }
    texturaDosLotes(m, c, lotes);
    contas().partes.fetch_add(1, std::memory_order_relaxed); contas().lotes.fetch_add(lotes.size(), std::memory_order_relaxed);
    Item i; i.grupo = px21render::familia5GuardarGrupo(std::move(lotes)); itens.push_back(std::move(i));
    lotes.clear();
}

// posicao inteira do objeto (somada aos vertices da malha)
inline bool linha(uint8_t *m, uint32_t c, uint32_t f, uint32_t obj) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f); Chamada &C = chamada();
    uint32_t v[3]; for (uint32_t k = 0; k < 3u; ++k) v[k] = r32(m, obj + 0x20u + 4u * k);
    if (P.confere) P.esperar(kLinha, 16u, v, 12);
    else { std::memcpy(C.row, v, 12); C.temRow = true; }
    return P.fim();
}
// 'fl' = byte +9 da parte: 2 = com luz e cor do objeto; 0x10 / 0x20 = com dois vetores fixos; senao so a posicao
inline bool matrizes(uint8_t *m, uint32_t c, uint32_t f, uint32_t pos, uint32_t luz, uint32_t cor, uint32_t fl) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f);
    uint8_t q[12u * 16u]; uint32_t n = 4;
    std::memcpy(q, m + (pos & kRam), 64);
    if (fl & 2u) { std::memcpy(q + 64, m + (luz & kRam), 64); std::memcpy(q + 128, m + (cor & kRam), 64); n = 12; }
    else if (fl & 0x10u) { static const float v[8] = {2.0f, 0, 0, 0, 0, 0, 2.0f, 0}; std::memcpy(q + 64, v, 32); n = 6; }
    else if (fl & 0x20u) { static const uint32_t v[8] = {0x44D80000u, 0x44E40000u, 0, 0, 0x3A800000u, 0x3B000000u, 0x3F1FE000u, 0x3F5FC000u}; std::memcpy(q + 64, v, 32); n = 6; }
    if (P.confere) P.esperar(kMatrizes, 16u, q, n * 16u);
    else { std::memcpy(px21cenario::estado().memVu.data() + (px21cenario::kTop + 4u) * 16u, q, n * 16u); chamada().temRow = false; }
    return P.fim();
}
// estado do material 'mat' (+0xC tipo de mistura, +0xD teste). some < 1: o objeto esta sumindo (so o tipo 3 muda)
inline void estadoMaterial(Ponto &P, uint32_t mat, float some) {
    const uint32_t tipo = r8(P.m, mat + 0xCu);
    uint64_t teste = r64(P.m, P.c + 0x430u + 8u * r8(P.m, mat + 0xDu)), alfa;
    switch (tipo) {
    case 1u: case 11u: alfa = 0x48u; break;
    case 2u: alfa = 0x8000000062ull; break;
    case 12u: alfa = 0x8000000068ull; break;
    case 3u:
        if (!(1.0f <= some)) alfa = (uint64_t(uint32_t(PX21_EE_CVT_W_S(FPU_MUL_S(some, 128.0f))) & 0xFFu) << 32) | 0x64u;
        else { alfa = 0x80000000A8ull; teste = 0x50002u; }
        break;
    default: alfa = r64(P.m, P.c + 0x3C8u); break;
    }
    P.regs({{0x42, alfa}, {0x47, teste}});
    if (!P.confere) { const uint16_t v = r16(P.m, mat + 0xCu); std::memcpy(P.m + ((P.c + 0x3B0u) & kRam), &v, 2); }
}
// cor por cima do objeto inteiro (piscar ao levar golpe etc.)
inline void corPorCima(Ponto &P, uint32_t cor) {
    if (!cor) return;
    const bool comum = (cor >> 24) == 0u || (cor >> 24) == 0x80u;
    P.byte(0x3B0u, comum ? 3u : 9u); P.byte(0x3B1u, 0u);
    P.regs({{0x42, r64(P.m, P.c + (comum ? 0x3E0u : 0x410u))}, {0x47, r64(P.m, P.c + 0x430u)}});
}
inline uint32_t programaDe(bool comeca, uint32_t indice, uint32_t soma) { return !comeca ? 0u : (((int32_t(indice) >= 200 ? indice - 200u : indice) + soma) | 0x15000000u); }

// cor com a transparencia (byte 3) multiplicada: objeto sumindo
inline uint32_t corComAlfa(uint32_t cor, float vezes) { return (cor & 0xFFFFFFu) | (uint32_t(PX21_EE_CVT_W_S(FPU_MUL_S(float(cor >> 24), vezes))) << 24); }

// ---- 1337F8 / 134138 ----
inline bool cenarioParte(uint8_t *m, uint32_t c, uint32_t f, uint32_t mat, uint32_t parte, uint32_t cor, bool comeca, uint32_t indice, uint32_t soma) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f);
    estadoMaterial(P, mat, 1.0f);
    P.parte(r32(m, parte + 4u), cor, 0u, programaDe(comeca, indice, soma));
    return P.fim();
}
inline bool cenarioPasso2(uint8_t *m, uint32_t c, uint32_t f, uint32_t parte) { // mesma malha por cima, sem gravar profundidade
    if (!ativa(f)) return false;
    Ponto P(m, c, f);
    P.byte(0x3B0u, 6u);
    P.regs({{0x42, r64(m, c + 0x3F8u)}, {0x4E, r64(m, c + 0x3B8u)}, {0x08, 5u}});
    P.parte(r32(m, parte + 0x18u), 0x80FFFFFFu, 0u, 0u);
    P.byte(0x3B2u, 1u);
    P.regs({{0x08, 0u}, {0x4E, r64(m, c + 0x3C0u)}});
    return P.fim();
}
// ---- 10DD30 / 110850 ----
inline bool modeloParte(uint8_t *m, uint32_t c, uint32_t f, uint32_t mat, uint32_t parte, float some, uint32_t porCima, uint32_t cor0, uint32_t cor1, bool comeca, uint32_t indice, uint32_t soma) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f);
    estadoMaterial(P, mat, some);
    corPorCima(P, porCima);
    P.parte(r32(m, parte + 4u), cor0, cor1, programaDe(comeca, indice, soma));
    return P.fim();
}

// Retangulo do reflexo: os registros que o pacote nao escreve (alvo, recorte, teste...) sao os do ponto da lista: completados na leitura.
inline bool completarRetangulo(Item &i, const uint64_t *v) {
    auto D = std::static_pointer_cast<px21cen2d::Desenho>(i.forma); i.forma.reset();
    if (!D) return false;
    const uint32_t k = (D->prim >> 9) & 1u; // contexto 1 ou 2 dos registros
    D->frame = v[0x4Cu + k]; D->test = v[0x47u + k]; D->xyoffset = v[0x18u + k]; D->scissor = v[0x40u + k]; D->alpha = v[0x42u + k]; D->clamp = v[0x08u + k]; D->zbuf = v[0x4Eu + k]; D->comZ = true;
    if (D->doEstado) { // PX21 V80uj
        const uint32_t pz = uint32_t(D->zbuf >> 24) & 0xFu; D->tex1 = v[0x14u + k];
        D->z = float(double(D->zi) / ((pz == 2u || pz == 0xAu) ? 65535.0 : pz == 1u ? 16777215.0 : 4294967295.0));
    }
    px21quadro::OrigemV80ip og(2);
    i.marca = true; i.v = px21quadro::registrar([D](px21quadro::Destino &d) { px21cen2d::executar(*D, d); });
    
    return true;
}
inline std::shared_ptr<px21cen2d::Desenho> retangulo(uint8_t *m, PS2Runtime *rt, uint64_t prim, uint32_t rgba, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
    px21fluxo::completarForma().store(&completarRetangulo, std::memory_order_relaxed);
    auto D = std::make_shared<px21cen2d::Desenho>();
    D->runtime = rt; D->rdram = m; D->prim = prim; D->rgba = rgba;
    for (int k = 0; k < 4; ++k) { D->x[k] = (k & 2) ? x1 : x0; D->y[k] = (k & 1) ? y1 : y0; D->q[k] = 1.0f; }
    return D;
}
inline bool etiquetaRetangulo(const uint8_t *m, uint32_t a, bool comTextura, uint64_t &prim) { // etiquetas fixas que o jogo monta no inicio (0x267E00 / 0x267E10)
    const uint64_t lo = r64(m, a), hi = r64(m, a + 8u), n = (lo >> 60) & 15u;
    prim = (lo >> 47) & 0x7FFu;
    if ((lo & 0x7FFFu) != 1u || !((lo >> 46) & 1u) || ((lo >> 58) & 3u) || (prim & 7u) != 6u || (prim & 0x220u)) return false;
    if (comTextura) return n == 5u && (hi & 0xFFFFFull) == 0x53531ull && (prim & 0x110u) == 0x110u;
    return n == 3u && (hi & 0xFFFull) == 0x551ull && !(prim & 0x10u);
}
// apaga a imagem do reflexo (128x128, preto transparente). Se algo fugir do formato, o reflexo inteiro fica com a original.
inline bool reflexoLimpar(uint8_t *m, uint32_t c, uint32_t f, PS2Runtime *rt) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f); Chamada &C = chamada();
    uint64_t p1 = 0, p2 = 0;
    C.reflexoDireto = etiquetaRetangulo(m, px21end::E_267E00, false, p1) && !(p1 & 0x40u) && etiquetaRetangulo(m, px21end::E_267E10, true, p2);
    if (!C.reflexoDireto) {

        return false;
    }
    if (P.confere) {
        const uint32_t w[12] = {0, 0, 0, 0, 0, 0, 0xFFFFFFFFu, 1u, 0x800u, 0x800u, 0xFFFFFFFFu, 0}; P.esperar(kRetangulo, 32u, w, 48); P.cur += 80u;
    } else {
        Item i; i.forma = retangulo(m, rt, p1, 0u, 0u, 0u, 0x800u, 0x800u); P.itens.push_back(std::move(i)); P.itens.push_back({false, 0x00, p1});
    }
    P.byte(0x3B0u, 1u);
    P.regs({{0x42, r64(m, c + 0x3D0u)}});
    return P.fim();
}
// 1a metade do retangulo com textura: so as contas; a original segue para perguntar o tamanho da textura
inline bool reflexoPrepara() { return chamada().reflexoDireto && px21fluxo::modo() == 1; }
inline bool reflexoDesenhar(uint8_t *m, uint32_t c, uint32_t f, PS2Runtime *rt, uint32_t obj, uint32_t parte, float forca, uint32_t larg, uint32_t alt) {
    if (!chamada().reflexoDireto || !ativa(f)) return false;
    Ponto P(m, c, f);
    const uint32_t mat = r32(m, parte);
    uint32_t cor[4]; for (uint32_t k = 0; k < 3u; ++k) cor[k] = uint32_t(PX21_EE_CVT_W_S(FPU_MUL_S(rf(m, obj + 0x120u + 4u * k), 64.0f)));
    cor[3] = uint32_t(PX21_EE_CVT_W_S(FPU_MUL_S(forca, 128.0f)));
    const float raio = FPU_ADD_S(FPU_MUL_S(rf(m, mat + 0x1Cu), 23.0f), 1.0f);
    const uint32_t a = uint32_t(PX21_EE_CVT_W_S(FPU_MUL_S(FPU_SUB_S(64.0f, raio), 16.0f))), b = uint32_t(PX21_EE_CVT_W_S(FPU_MUL_S(FPU_ADD_S(raio, 64.0f), 16.0f)));
    if (P.confere) { // a 1a metade ja foi escrita antes deste gancho: o cursor esta no meio do pacote
        const uint32_t w[12] = {cor[0], cor[1], cor[2], cor[3], 0, 0, 0, 0, a, a, 0xFFFFFFFFu, 0}; P.cur -= 48u; P.esperar(kRetangulo, 0u, w, 48);
        const uint32_t z[8] = {larg << 4, alt << 4, 0, 0, b, b, 0xFFFFFFFFu, 0}; P.esperar(kRetangulo, 48u, z, 32); P.cur += 80u;
    } else {
        uint64_t prim = 0; etiquetaRetangulo(m, px21end::E_267E10, true, prim);
        auto D = retangulo(m, rt, prim, (cor[0] & 0xFFu) | ((cor[1] & 0xFFu) << 8) | ((cor[2] & 0xFFu) << 16) | ((cor[3] & 0xFFu) << 24), a & 0xFFFFu, a & 0xFFFFu, b & 0xFFFFu, b & 0xFFFFu);
        px21dois::Textura &tx = D->tex; const uint32_t to = r32(m, mat + 0x10u) & kRam & ~3u;
        if (to && px21dois::lerTextura(m, to, tx) < 0) {
            tx.fnvTex = px21dois::chaveImagem(m, tx);
            if (tx.palObj) tx.fnvPal = px21dois::cacheChaves().chave(m, tx.palDados, tx.palBytes);
            if (px21dois::conhecidas().ee.insert(px21dois::marcaTextura(tx)).second) { tx.copiaImg = px21dois::copiaImagem(m, tx); if (tx.palObj) tx.copiaPal = px21dois::copiar(m, tx.palDados, tx.palBytes); }
            D->tex1 = tx.tex1;
            const float tw = float(1u << std::min<uint32_t>(uint32_t((tx.tex0 >> 26) & 15u), 10u)), th = float(1u << std::min<uint32_t>(uint32_t((tx.tex0 >> 30) & 15u), 10u));
            for (int k = 0; k < 4; ++k) { D->s[k] = (k & 2) ? float(larg) / tw : 0.0f; D->t[k] = (k & 1) ? float(alt) / th : 0.0f; }
            Item i; i.forma = std::move(D); P.itens.push_back(std::move(i));
        }
        P.itens.push_back({false, 0x00, prim});
    }
    P.byte(0x3B2u, 1u);
    P.regs({{0x4E, r64(m, c + 0x3C0u)}});
    
    return P.fim();
}
// matrizes da parte com reflexo: posicao + dois eixos (linhas em 'base', vetores va e vb)
inline bool reflexoMatrizes(uint8_t *m, uint32_t c, uint32_t f, uint32_t pos, uint32_t base, __m128 va, __m128 vb) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f);
    __m128 L[4]; for (uint32_t k = 0; k < 4u; ++k) L[k] = _mm_loadu_ps(reinterpret_cast<const float *>(m + ((base + 16u * k) & kRam)));
    const auto vezes = [&](__m128 v) {
        __m128 r = PS2_VMUL(L[0], _mm_shuffle_ps(v, v, 0x00)); r = PS2_VADD(r, PS2_VMUL(L[1], _mm_shuffle_ps(v, v, 0x55)));
        r = PS2_VADD(r, PS2_VMUL(L[2], _mm_shuffle_ps(v, v, 0xAA))); return PS2_VADD(r, PS2_VMUL(L[3], _mm_shuffle_ps(v, v, 0xFF)));
    };
    uint8_t q[6u * 16u]; std::memcpy(q, m + (pos & kRam), 64);
    _mm_storeu_ps(reinterpret_cast<float *>(q + 64), vezes(va)); _mm_storeu_ps(reinterpret_cast<float *>(q + 80), vezes(vb));
    if (P.confere) P.esperar(kMatrizes, 16u, q, sizeof q);
    else { std::memcpy(px21cenario::estado().memVu.data() + (px21cenario::kTop + 4u) * 16u, q, sizeof q); chamada().temRow = false; }
    return P.fim();
}
inline bool reflexoEstado(uint8_t *m, uint32_t c, uint32_t f, uint32_t parte) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f); const uint32_t k = r8(m, r32(m, parte) + 0xFu);
    P.byte(0x3B0u, k);
    P.regs({{0x42, r64(m, c + 0x3C8u + 8u * k)}, {0x47, 0x50000u}}); // V80uc: era 0x50002 (a conferencia da V80tw mostrou 0x50000)
    return P.fim();
}
inline bool reflexoParte(uint8_t *m, uint32_t c, uint32_t f, uint32_t parte, uint32_t soma) {
    if (!ativa(f)) return false;
    Ponto P(m, c, f);
    P.parte(r32(m, parte + 4u), (r32(m, r32(m, parte) + 0x14u) & 0xFFFFFFu) | 0x80000000u, 0u, (soma + r8(m, parte + 0xBu)) | 0x15000000u);
    P.byte(0x3B1u, 3u); P.byte(0x3B2u, 1u); P.byte(0x3B0u, 0u);
    P.regs({{0x42, r64(m, c + 0x3C8u)}, {0x47, r64(m, c + 0x448u)}, {0x4E, r64(m, c + 0x3C0u)}});
    return P.fim();
}
} // namespace px21partes
