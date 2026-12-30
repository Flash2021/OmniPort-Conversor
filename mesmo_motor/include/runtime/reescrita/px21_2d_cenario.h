// PX21 V80gs (etapa 5f): 2D DO CENARIO DIRETO DO EE (sub_0019CB40) -> placa, sem GS imitado.
//
// O que a sub_0019CB40 desenha (rajada 185643, CONTINUIDADE 64.244): por chamada, troca o alvo (FRAME_1, ex.: fbp 361
// 128x128 = o mapa animado do reflexo lido como tbp 11552), sobe a textura (as vezes: IMAGE CT32 64x64 lido como T8
// 128x128) e a paleta, desenha UM quadrilatero (PRIM 0x5C, tira de 4 vertices: RGBAQ + 4 x (ST, XYZ2)) e depois
// devolve o estado do GS (FRAME, TEST, XYOFFSET, SCISSOR, ALPHA, ZBUF, CLAMP, TEX0/1/2...).
//
// Aqui (na SAIDA da funcao, com o trecho [de, ate) ja escrito na lista): le o trecho, acha o desenho e o estado no ponto
// do desenho, pega a textura do OBJETO DE TEXTURA na RAM (elemento da lista objeto+0x2C, V80gt; vtbl 0x236780, mesmo formato do 2D direto:
// px21dois::lerTextura) e troca, NO MESMO LUGAR e com o MESMO tamanho, os blocos do inicio ate o do desenho por uma marca
// do quadro nativo (V80ez) + PRIM por A+D. Os blocos seguintes (que devolvem o estado do GS) ficam como estao.
// O comando da marca desenha o quadrilatero direto na placa pelo Destino (alvo do FRAME do pacote), com o montador do 2D
// (px21_desenho_2d.h: mesma mistura/teste/TFX do GS) e a decodificacao do 2D direto (inclusive envio CT32 lido como T8).
// PX21 V80lb: o coletor de texturas foi removido (coleta completa); as chaves (FNV dos bytes) continuam para as texturas HD.
//
// Recusa (o trecho fica para o caminho antigo, nada muda) quando: formato fora do conhecido (bloco que nao e cnt/ref,
// codigo da VIF desconhecido, mais de um desenho, desenho diferente de tira de 4 com ST/Q, contexto 2, FST, Z com teste ou
// escrita), estado do desenho incompleto, registro escrito antes do desenho que o resto do trecho nao devolve, objeto de
// textura diferente do TEX0 do pacote.
// Chave: PX21_2D_CENARIO_DIRETO=1 liga (padrao DESLIGADO: opcao nova). Precisa de PX21_QUADRO_NATIVO=1.
// Port: so C++ padrao (sem intrinsecos).
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <atomic>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#include "runtime/reescrita/px21_2d_direto.h"

namespace px21cen2d {

constexpr uint32_t kRam = (32u << 20) - 1u;
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam & ~3u), 4); return v; }
inline uint64_t r64(const uint8_t *m, uint32_t a) { uint64_t v; std::memcpy(&v, m + (a & kRam & ~7u), 8); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam & ~3u), &v, 4); }


enum Motivo { kBloco, kVif, kGif, kDesenhos, kFormatoDesenho, kEstado, kNaoDevolvido, kTextura, kZ, kEspaco, kImagemNoBloco, kNMotivos };
inline const char *nomeMotivo(int m) {
    static const char *n[kNMotivos] = {"bloco", "vif", "gif", "desenhos", "formatoDesenho", "estado", "naoDevolvido", "textura", "z", "espaco", "imagemNoBlocoDoDesenho"};
    return m >= 0 && m < kNMotivos ? n[m] : "?";
}
struct Estatisticas {
    std::atomic<uint64_t> chamadas{0}, diretas{0}, recusas[kNMotivos] = {}, texturasNovas{0}, reaproveitadas{0}, copias{0};
    // V80gu: detalhe das recusas (so contadores, so na recusa; sai no mesmo relatorio de 10 s, sem linhas a mais).
    // texSub: 0 lista vazia, 1 vtbl, 2 imagem fora da RAM, 3 paleta, 4 formato, 5 nenhum elemento com o TEX0 do pacote.
    std::atomic<uint64_t> texSub[6] = {}, naoDev[128] = {};
    std::atomic<uint64_t> ultTex0{0}, ultElemTex0{0}; // ultimo TEX0 do pacote recusado e TEX0 do 1o elemento lido
    std::atomic<uint64_t> multiplos{0}; // V80he: chamadas diretas com mais de um desenho
};
inline Estatisticas &stats() { static Estatisticas s; return s; }


inline void entrada() { px21fluxo::ultimoAlvo().ok = false; } // V80tv/V80uc: comeco da 19CB40

// Comando: o desenho de um quadrilatero no alvo do pacote.
struct Desenho {
    PS2Runtime *runtime = nullptr;
    uint8_t *rdram = nullptr;
    px21dois::Textura tex;
    uint64_t frame = 0, test = 0, xyoffset = 0, scissor = 0, alpha = 0, clamp = 0, tex1 = 0, prim = 0;
    uint32_t rgba = 0;
    float s[4] = {}, t[4] = {}, q[4] = {};
    uint32_t x[4] = {}, y[4] = {};
    bool doEstado = false; uint32_t zi = 0; // PX21 V80uj: TEX1 e formato da profundidade vem do estado do ponto; zi = profundidade inteira
    bool comZ = false; float z = 1.0f; uint64_t zbuf = 0; // V80tw: retangulo do reflexo (profundidade maxima)
};

inline void executar(const Desenho &D, px21quadro::Destino &d) {
    using namespace px21desenho2d;
    px21gfx::Gravador *dev = d.placa();
    if (!dev) return;
    px21dois::Placa &P = px21dois::placa(); // mesma guarda de texturas do 2D direto (mesma thread de desenho)
    P.guarda.definirPlaca(dev);
    const GSDebugSnapshot snap = px21estadoquadro::retrato(D.runtime->gs().getDebugSnapshot(), 2); // V80ne/V80nf: estado do PC
    const px21dois::Textura &t = D.tex;
    px21texdireta::Formato f;
    f.psm = uint32_t((t.tex0 >> 20) & 0x3Fu); f.cpsm = uint32_t((t.tex0 >> 51) & 0xFu);
    f.csm = uint32_t((t.tex0 >> 55) & 1u); f.csa = uint32_t((t.tex0 >> 56) & 0x1Fu);
    f.ta0 = snap.texa.ta0; f.ta1 = snap.texa.ta1; f.aem = snap.texa.aem;
    const uint32_t tw = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 26) & 0xFu), 10u);
    const uint32_t th = 1u << std::min<uint32_t>(uint32_t((t.tex0 >> 30) & 0xFu), 10u);
    // Mesma chave do 2D direto (px21dois::executar): conteudo + formato + forma do envio + cargas da CLUT.
    px21texchave::Chave k = px21texchave::montarChave(t.fnvTex, t.fnvPal, f, tw, th);
    k.pad = uint32_t((t.bitbltbuf >> 48) & 0x3Fu) | (uint32_t((t.bitbltbuf >> 56) & 0x3Fu) << 8) | (uint32_t((t.tex0 >> 14) & 0x3Fu) << 16);
    k.cou |= (t.cldDesenho << 8) | (t.cldCarga << 12) | (t.csaCarga << 16);
    const bool semTextura = ((D.prim >> 4) & 1u) == 0u; // V80tw: retangulo liso
    px21gfx::TextureId id = semTextura ? 0 : P.guarda.procurar(k);
    if (semTextura) {} // retangulo liso: nao precisa de textura
    else if (id) stats().reaproveitadas.fetch_add(1, std::memory_order_relaxed);
    else {
        px21dois::Lista L; L.runtime = D.runtime; L.rdram = D.rdram;
        std::vector<uint8_t> img, pal;
        std::vector<uint32_t> rgba;
        uint32_t w2 = 0, h2 = 0;
        if (!px21dois::bytesDaTextura(L, t, img, pal)) return;
        if (!px21dois::decodificar(img, pal, t, snap.texa, rgba, w2, h2)) return;
        id = dev->createTexture(w2, h2, px21gfx::Format::RGBA8);
        dev->writeTexture(id, 0, 0, w2, h2, std::move(rgba), 1u);
        P.guarda.adotar(k, id);
        stats().texturasNovas.fetch_add(1, std::memory_order_relaxed);
        // PX21 V80lb: registro do coletor removido (coleta completa)
    }
    Estado2D e;
    e.textura = id; e.texLargura = tw; e.texAltura = th; e.tw = tw; e.th = th;
    e.tfx = uint32_t((t.tex0 >> 35) & 3u); e.tcc = ((t.tex0 >> 34) & 1u) != 0;
    e.linear = ((D.tex1 >> 5) & 1u) != 0; // MMAG
    e.clamp = D.clamp;
    e.abe = ((D.prim >> 6) & 1u) != 0; e.alpha = D.alpha;
    e.fba = (snap.ctx[0].fba & 1u) != 0;
    e.test = D.test & 0xFFFFull; // so a parte de alfa (sem profundidade: conferido na recusa 'z')
    if (D.comZ) { const bool zte = ((D.test >> 16) & 1u) != 0; e.ztst = uint32_t((D.test >> 17) & 3u); e.zTeste = zte && e.ztst != 1u; e.zEscrita = zte && ((D.zbuf >> 32) & 1u) == 0; } // V80tw
    e.fbmsk = uint32_t(D.frame >> 32);
    e.alvo24 = ((D.frame >> 24) & 0x3Fu) == 0x01u;
    e.x0 = int32_t(D.scissor & 0x7FFu); e.x1 = int32_t((D.scissor >> 16) & 0x7FFu);
    e.y0 = int32_t((D.scissor >> 32) & 0x7FFu); e.y1 = int32_t((D.scissor >> 48) & 0x7FFu);
    const float ofx = float(D.xyoffset & 0xFFFFu) / 16.0f, ofy = float((D.xyoffset >> 32) & 0xFFFFu) / 16.0f;
    Vertice2D v[4];
    for (int i = 0; i < 4; ++i) {
        v[i].x = float(D.x[i]) / 16.0f - ofx; v[i].y = float(D.y[i]) / 16.0f - ofy;
        v[i].s = D.s[i] * float(tw); v[i].t = D.t[i] * float(th); v[i].q = D.q[i]; if (D.comZ) v[i].z = D.z;
        v[i].r = uint8_t(D.rgba); v[i].g = uint8_t(D.rgba >> 8); v[i].b = uint8_t(D.rgba >> 16); v[i].a = uint8_t(D.rgba >> 24);
    }
    px21quadro::Alvo alvo{uint32_t(D.frame & 0x1FFu), uint32_t((D.frame >> 16) & 0x3Fu), uint32_t((D.frame >> 24) & 0x3Fu)};
    if (D.comZ) { // V80tx: como nos pacotes do EE: a profundidade do desenho e o alvo so do tamanho coberto
        if (!e.zTeste && !e.zEscrita && e.fbmsk == 0xFFFFFFFFu) return;
        if (e.zTeste || e.zEscrita) { alvo.comZ = true; alvo.zbp = uint32_t(D.zbuf & 0x1FFu); alvo.zpsm = uint32_t((D.zbuf >> 24) & 0xFu) | 0x30u; }
        e.fba = (snap.ctx[(D.prim >> 9) & 1u].fba & 1u) != 0;
        const int32_t bx = int32_t(std::ceil(std::max(v[0].x, v[3].x))), by = int32_t(std::ceil(std::max(v[0].y, v[3].y)));
        if (bx > 0 && bx - 1 < e.x1) e.x1 = bx - 1;
        if (by > 0 && by - 1 < e.y1) e.y1 = by - 1;
    }
    d.desenhar(alvo, e.x0, e.y0, e.x1, e.y1, [&](px21gfx::Gravador &placaDev, const px21gfx::Pass &pass) {
        Lote2D lote;
        lote.definirEscala(uint32_t(pass.scale + 0.5f));
        lote.tira(e, v, 4, ((D.prim >> 3) & 1u) != 0); // IIP
        lote.enviar(placaDev, pass);
    });
}

// PX21 V80tv (etapa 19): A 19CB40 SEM LISTA. A funcao do jogo continua fazendo as contas (animacao e matrizes das camadas); as cinco
// gravacoes dela viram pedidos do PC: estado inicial, mascara da 2a camada, mistura/repeticao, o desenho e o estado final. A textura
// tambem nao e mais enviada pela lista: o desenho le o objeto dela direto. Camada fora do formato conhecido: a original faz aquela
// camada (o estado pedido antes continua valendo). PX21_FLUXO_NATIVO=2 calcula e compara com o que a original escreveu.
struct Chamada { bool alvoOk = false, native = false; uint64_t frame = 0, xyoffset = 0, scissor = 0, test = 0, zbuf = 0; std::vector<Desenho> esperados; };
inline Chamada &chamada() { static thread_local Chamada c; return c; }
struct ContasTv { std::atomic<uint64_t> camadas{0}, original{0}, iguais{0}, diferentes{0}, quantidade{0}; };
inline ContasTv &contasTv() { static ContasTv c; return c; }
inline float rf(const uint8_t *m, uint32_t a) { const uint32_t v = r32(m, a); float f; std::memcpy(&f, &v, 4); return f; }
inline void relatorioTv() {
    static int64_t prox = 0; const int64_t t = px21relogio::segundos(); if (t < prox) return; prox = t + 10;
    
}
// 0x19CC40, depois de o jogo ligar o alvo. true = estado inicial pedido; seguir em 0x19CCFC.
inline bool inicio(uint8_t *m, R5900Context *ctx) {
    Chamada &C = chamada(); const px21fluxo::UltimoAlvo &u = px21fluxo::ultimoAlvo();
    C.esperados.clear(); C.native = false; C.alvoOk = u.ok && px21fluxo::ligada(px21fluxo::kCenario);
    const uint32_t c = GPR_U32(ctx, 18);
    C.frame = u.frame; C.xyoffset = u.xyoffset; C.scissor = u.scissor; C.test = r64(m, c + 0x438u); C.zbuf = r64(m, c + 0x3B8u);
    if (!C.alvoOk || px21fluxo::modo() != 1) return false;
    C.native = true; relatorioTv();
    px21fluxo::pedir(m, c, px21fluxo::kCenario, {{false, 0x47, C.test}, {false, 0x4E, C.zbuf}});
    m[(c + 0x3B1u) & kRam] = 1; m[(c + 0x3B2u) & kRam] = 0;
    SET_GPR_S32(ctx, 22, int32_t(GPR_U32(ctx, 29) + 0x60u)); // s6: cantos da tela
    SET_GPR_U64(ctx, 23, GPR_U64(ctx, 8));                   // s7 = contexto + 0x60
    SET_GPR_S32(ctx, 15, -1); SET_GPR_S32(ctx, 14, 3); ctx->f[0] = 1.0f;
    return true;
}
// 0x19D4B0, com a matriz da camada pronta em sp+0x110. true = camada pedida (sem enviar textura nem pacote).
inline bool camada(uint8_t *m, R5900Context *ctx, PS2Runtime *runtime) {
    Chamada &C = chamada();
    if (!C.alvoOk) return false;
    const uint32_t c = GPR_U32(ctx, 18), s0 = GPR_U32(ctx, 16), alvo = GPR_U32(ctx, 21), k = GPR_U32(ctx, 17), spv = GPR_U32(ctx, 29);
    const auto original = [&] { contasTv().original.fetch_add(1, std::memory_order_relaxed); return false; };
    if (k == 1u) // a 2a camada em diante nao mexe no alfa do alvo
        C.frame = uint64_t((r32(m, alvo + 0x18u) >> 5) | ((r32(m, alvo) >> 6) << 16) | (r32(m, alvo + 0x1Cu) << 24)) | (0xFF000000ull << 32);
    if (spv >= 0x70000000u) return original();
    const uint64_t tag = r64(m, px21end::E_267E20), regs = r64(m, px21end::E_267E28), prim = (tag >> 47) & 0x7FFu;
    if ((tag & 0x7FFFu) != 1u || !((tag >> 46) & 1u) || ((tag >> 58) & 3u) || ((tag >> 60) & 15u) != 9u || (regs & 0xFFFFFFFFFull) != 0x525252521ull ||
        (prim & 7u) != 4u || (prim & 0x300u) || !((prim >> 4) & 1u)) return original();
    const bool zte = ((C.test >> 16) & 1u) != 0, zSempre = ((C.test >> 17) & 3u) == 1u, zmsk = ((C.zbuf >> 32) & 1u) != 0;
    if ((zte && !zSempre) || !zmsk) return original();
    Desenho D;
    px21dois::Textura &tx = D.tex;
    const uint32_t obj = r32(m, s0) & kRam & ~3u;
    if (!obj || px21dois::lerTextura(m, obj, tx) >= 0) return original();
    const uint32_t mistura = m[(s0 + 0x14u) & kRam];
    D.runtime = runtime; D.rdram = m; D.prim = prim;
    D.frame = C.frame; D.xyoffset = C.xyoffset; D.scissor = C.scissor; D.test = C.test;
    D.alpha = r64(m, c + 0x3C8u + 8u * mistura); D.clamp = m[(s0 + 0x15u) & kRam]; D.tex1 = tx.tex1;
    D.rgba = r32(m, s0 + 0x10u);
    float M[4][2]; for (uint32_t i = 0; i < 4u; ++i) { M[i][0] = rf(m, spv + 0x110u + 16u * i); M[i][1] = rf(m, spv + 0x114u + 16u * i); }
    const float pz = rf(m, spv + 8u), pw = rf(m, spv + 12u);
    for (uint32_t i = 0; i < 4u; ++i) {
        const float px = rf(m, spv + 0xF0u + 4u * i), py = rf(m, spv + 0x100u + 4u * i);
        float st[2];
        for (int e = 0; e < 2; ++e) { float a = M[0][e] * px; const float b = M[1][e] * py; a = a + b; const float z = M[2][e] * pz; a = a + z; const float w = M[3][e] * pw; st[e] = a + w; }
        D.s[i] = st[0]; D.t[i] = st[1]; D.q[i] = 1.0f;
        const uint32_t cantos = r32(m, spv + 0x60u);
        D.x[i] = (i & 2u) ? cantos >> 16 : cantos & 0xFFFFu; D.y[i] = (i & 1u) ? cantos >> 16 : cantos & 0xFFFFu;
    }
    if (px21fluxo::modo() != 1) { C.esperados.push_back(std::move(D)); return false; } // confere na saida
    tx.fnvTex = px21dois::chaveImagem(m, tx);
    if (tx.palObj) tx.fnvPal = px21dois::cacheChaves().chave(m, tx.palDados, tx.palBytes);
    if (px21dois::conhecidas().ee.insert(px21dois::marcaTextura(tx)).second) {
        tx.copiaImg = px21dois::copiaImagem(m, tx);
        if (tx.palObj) tx.copiaPal = px21dois::copiar(m, tx.palDados, tx.palBytes);
    }
    std::vector<px21fluxo::Item> itens;
    if (k == 1u) itens.push_back({false, 0x4C, C.frame});
    itens.push_back({false, 0x42, D.alpha}); itens.push_back({false, 0x08, D.clamp});
    auto cmd = std::make_shared<Desenho>(std::move(D));
    px21quadro::OrigemV80ip og(2);
    itens.push_back({true, 0, px21quadro::registrar([cmd](px21quadro::Destino &d) { executar(*cmd, d); })});
    itens.push_back({false, 0x00, prim});
    px21fluxo::pedir(m, c, px21fluxo::kCenario, std::move(itens));
    m[(c + 0x3B0u) & kRam] = uint8_t(mistura);
    // PX21 V80zzs (ceu cinza da 24_01, usuario 26/12/2026): a original liga a textura da camada (contexto+0x2C = ela). A camada direta nao
    // liga; sem dizer isso ao jogo, a textura do ceu continuava "ja ligada" de um quadro para o outro, nao era ligada de novo e o ceu saia
    // com o TEX0 que sobrou do fim do quadro (a propria tela). 0 = nenhuma ligada: a proxima e sempre ligada. PX21_RELIGA=0: como antes.
    static const bool religa = [] { const char *e = PX21_CHAVE("PX21_RELIGA"); return !(e && e[0] == '0'); }();
    if (religa) w32(m, c + 0x2Cu, 0u);
    contasTv().camadas.fetch_add(1, std::memory_order_relaxed);
    return true;
}
// 0x19D90C, depois de o jogo devolver o alvo anterior. true = estado final pedido; seguir em 0x19D9F4.
inline bool fim(uint8_t *m, R5900Context *ctx) {
    if (!chamada().native) return false;
    const uint32_t c = GPR_U32(ctx, 18), spv = GPR_U32(ctx, 29), z = r32(m, spv + 0x26Cu), te = r32(m, spv + 0x270u);
    px21fluxo::pedir(m, c, px21fluxo::kCenario, {{false, 0x4E, r64(m, c + 0x3B8u + 8u * z)}, {false, 0x47, r64(m, c + 0x430u + 8u * te)}, {false, 0x42, r64(m, c + 0x3C8u)}, {false, 0x08, 0}});
    m[(c + 0x3B2u) & kRam] = uint8_t(z); m[(c + 0x3B1u) & kRam] = uint8_t(te); m[(c + 0x3B0u) & kRam] = 0;
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 18)); // a1 = contexto, para a chamada seguinte
    return true;
}

} // namespace px21cen2d
