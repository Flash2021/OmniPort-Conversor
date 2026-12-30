// PX21 V80ul (etapa 19, parte 4): OS ULTIMOS EFEITOS DE TELA QUE AINDA ESCREVIAM NA LISTA. Cada funcao do jogo vira uma chamada direta:
//   1265C0  indice da nevoa/foco: bits 8-15 da profundidade da cena no alfa da cena (ou guardado para a 1269E8)
//   126C28  nevoa por tabela: cor e forca saem da paleta do objeto, pelo indice
//   1269E8  forca do foco (profundidade de campo) no alfa da cena, pela 2a paleta do objeto
//   14F408  canal verde -> alfa da textura da sombra
//   150018  cena desfocada por cima da cena (foco e brilho suave); as 8 passadas do PS2 viram 2
//   154EB0  desfoque de zoom (a cena ampliada por cima dela mesma)
//   150868  particulas que entortam a cena (tremor de calor); as contas da VU1 (familia 7, 0x2A60) feitas aqui
// No PS2 a leitura da profundidade era feita com tiras de 8 pixels lendo a memoria de video num formato errado de proposito; no PC o
// shader le a imagem de profundidade direto. Portavel: sem intrinsecos, shader em GLSL traduzido para todas as APIs.
#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_menu.h" // PX21 V80wp
#include "runtime/reescrita/px21_onda_direta.h"
#include "runtime/reescrita/px21_texturas_diretas.h"

namespace px21cena {
using px21fluxo::Item; using px21fluxo::r32; using px21fluxo::r64; using px21fluxo::rf; using px21partes::kRam;
enum Modo : int32_t { kIndiceNoAlfa = 1, kNevoa = 2, kForcaNoAlfa = 3, kCanalNoAlfa = 4, kReduzir = 5, kDesfocar = 6, kCompor = 7 };
struct Pedido { // um passe do shader
    int32_t modo = 0;
    px21quadro::Alvo alvo, fonte;             // fonte = alvo: le o proprio alvo (copia automatica da placa)
    int32_t largura = 640, altura = 448;      // area desenhada, em pixels do jogo
    uint64_t alpha = 0, teste = 0;            // ALPHA e TEST do jogo
    uint32_t zDesenho = 0xFFFFFFFFu;          // profundidade do retangulo do jogo (a nevoa so vale onde a cena esta atras dela)
    int32_t alfaCor = 128;                    // alfa da cor do retangulo
    bool alfaDaCena = false;                  // kCompor: forca = alfa da cena (foco) em vez da cor A
    float cor[3][4] = {};                     // kCompor: A (mistura), B e C (somas): vermelho, verde, azul, forca
    float desloca[4] = {};                    // B (x, y) e C (x, y)
    uint32_t pal[256] = {};
};
bool desenhar(const Pedido &P, px21quadro::Destino &d); // src/lib/reescrita/px21_efeitos_cena.cpp
void relatar(const char *quem);                          // PX21_RELATORIOS=1: 1a vez de cada efeito

// 126C28: o jogo escreve trechos na lista entre chamadas que precisam ficar; o cursor volta no fim de cada trecho.
inline uint32_t &cursorGuardado() { static uint32_t c = 0; return c; }
inline void guardar(uint8_t *m, uint32_t c) { cursorGuardado() = r32(m, (c & kRam) + 0x60u); }
// So devolve o que este quadro guardou (uma vez): com a nevoa desligada a 126C28 salta direto para o fim sem guardar nada, e devolver
// um valor velho recuava a lista inteira (1o teste da V80ul: fotos pretas). false = nada guardado.
inline bool devolver(uint8_t *m, uint32_t c) { uint32_t &g = cursorGuardado(); if (!g) return false; px21partes::w32(m, (c & kRam) + 0x60u, g); g = 0; return true; }

inline Item passe(std::vector<Pedido> &&l) {
    auto p = std::make_shared<std::vector<Pedido>>(std::move(l));
    Item i; i.marca = true; i.v = px21quadro::registrar([p](px21quadro::Destino &d) { for (const Pedido &q : *p) if (!desenhar(q, d)) break; });
    return i;
}
inline void pedir(uint8_t *m, uint32_t c, std::vector<Item> &&l) { px21fluxo::pedir(m, c, px21fluxo::kQuadro, std::move(l)); }
inline px21quadro::Alvo alvoDaCena(const uint8_t *m, uint32_t c) { // FRAME + ZBUF do contexto
    const uint32_t f = r32(m, c + 0x4B8u), z = r32(m, c + 0x3B8u); px21quadro::Alvo a;
    a.fbp = f & 0x1FFu; a.fbw = (f >> 16) & 0x3Fu; a.psm = (f >> 24) & 0x3Fu; a.zbp = z & 0x1FFu; a.zpsm = ((z >> 24) & 0xFu) | 0x30u; a.comZ = true;
    return a;
}
constexpr uint64_t kTelaToda = 0x01BF0000027F0000ull, kCorNeutra = 0x3F80000080808080ull;
// Paleta de 256 cores do objeto (PSMCT32, ordem CSM1). false = nao carregada.
inline bool paleta(const uint8_t *m, uint32_t o, uint32_t *pal) {
    px21envtex::Bloco b; o &= kRam;
    if (!o || !px21envtex::blocoSimples(m, r64(m, o + 0x18u), r64(m, o + 0x20u), r32(m, o + 0x28u), px21partes::r16(m, o + 0x2Cu), b) || b.vazio || b.bytes < 1024u) return false;
    for (uint32_t i = 0; i < 256u; ++i) pal[i] = r32(m, b.dados + 4u * ((i & 0xE7u) | ((i & 8u) << 1) | ((i & 16u) >> 1)));
    return true;
}

// ---------------------------------------------------------------- nevoa e foco
inline void indice(uint8_t *m, uint32_t c, uint32_t destino) { // 1265C0 (a1, a2)
    relatar("1265C0"); c &= kRam; std::vector<Item> l;
    l.push_back({false, 0x40, kTelaToda}); l.push_back({false, 0x41, kTelaToda});
    if ((destino & 0x3FFFu) != ((r32(m, c + 0x3B8u) & 0x1FFu) << 5)) { // na profundidade: so a 1269E8 le, e ela vai direto a fonte
        Pedido P; P.modo = kIndiceNoAlfa; P.alvo = P.fonte = alvoDaCena(m, c); std::vector<Pedido> v; v.push_back(P); l.push_back(passe(std::move(v)));
    }
    px21partes::w32(m, c + 0x92Cu, r32(m, c + 0x364u)); px21partes::w32(m, c + 0x2Cu, 0u); // como a original deixa
    px21partes::w8(m, c + 0x3B0u, 3); px21partes::w8(m, c + 0x3B1u, 1); px21partes::w8(m, c + 0x3B2u, 1); px21partes::w32(m, c + 0x4BCu, 0xFF000000u);
    for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x47, r64(m, c + 0x438u)}, {0x42, r64(m, c + 0x3E0u)}, {0x01, kCorNeutra}, {0x4E, r64(m, c + 0x3C0u)}, {0x4C, r64(m, c + 0x4B8u)}})
        l.push_back({false, r.first, r.second});
    pedir(m, c, std::move(l));
}
inline void nevoa(uint8_t *m, uint32_t o, uint32_t c) { // 126C28, entre o envio da tabela e os objetos transparentes
    relatar("126C28"); c &= kRam; std::vector<Item> l; Pedido P;
    P.modo = kNevoa; P.alvo = P.fonte = alvoDaCena(m, c); P.alpha = r64(m, c + 0x3C8u); P.teste = r64(m, c + 0x438u); P.zDesenho = 0xFFFFu;
    P.alfaCor = int32_t(rf(m, o + 0x10u) * 128.1f) & 0xFF;
    if (paleta(m, r32(m, o + 0x50u), P.pal)) { std::vector<Pedido> v; v.push_back(P); l.push_back(passe(std::move(v))); } else px21efeitos::raro("126C28 sem tabela");
    l.push_back({false, 0x4E, r64(m, c + 0x3B8u)}); l.push_back({false, 0x42, r64(m, c + 0x3E0u)});
    pedir(m, c, std::move(l));
}
inline void nevoaFim(uint8_t *m, uint32_t c) { // 126C28, estado final
    c &= kRam; pedir(m, c, {{false, 0x4C, r64(m, c + 0x4B8u)}, {false, 0x4E, r64(m, c + 0x3C0u)}, {false, 0x47, r64(m, c + 0x440u)}, {false, 0x42, r64(m, c + 0x3C8u)}, {false, 0x08, 0u}});
}
inline void foco(uint8_t *m, uint32_t o, uint32_t c) { // 1269E8 (a0, a1)
    relatar("1269E8"); c &= kRam; std::vector<Item> l; l.push_back({false, 0x40, kTelaToda}); l.push_back({false, 0x41, kTelaToda});
    Pedido P; P.modo = kForcaNoAlfa; P.alvo = P.fonte = alvoDaCena(m, c); P.teste = r64(m, c + 0x438u); P.zDesenho = 0xFFFFu;
    if (paleta(m, r32(m, o + 0x54u), P.pal)) { std::vector<Pedido> v; v.push_back(P); l.push_back(passe(std::move(v))); } else px21efeitos::raro("1269E8 sem tabela");
    l.push_back({false, 0x4C, uint64_t(r32(m, c + 0x4B8u)) | (0x00FFFFFFull << 32)}); l.push_back({false, 0x42, r64(m, c + 0x3E0u)});
    l.push_back({false, 0x08, 5u}); l.push_back({false, 0x01, kCorNeutra});
    px21partes::w32(m, c + 0x2Cu, 0u); px21partes::w8(m, c + 0x3B0u, 3);
    pedir(m, c, std::move(l));
}
// ---------------------------------------------------------------- sombra: verde -> alfa na textura de 128 x 128
inline void canalDaSombra(uint8_t *m, uint32_t c) { // 14F408 (a0)
    relatar("14F408"); c &= kRam; Pedido P; P.modo = kCanalNoAlfa; P.largura = P.altura = 128;
    P.alvo.fbp = (r32(m, r32(m, c + 0x920u) + 0x18u) >> 5) & 0x1FFu; P.alvo.fbw = 2; P.alvo.psm = 0; P.fonte = P.alvo;
    std::vector<Pedido> v; v.push_back(P); std::vector<Item> l; l.push_back(passe(std::move(v)));
    for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x47, r64(m, c + 0x468u)}, {0x40, 0x00FF0000007F0000ull}, {0x42, r64(m, c + 0x3E0u)}, {0x01, kCorNeutra}, {0x18, 0u}, {0x45, 0u},
                                                                             {0x3B, 0x8000000000ull}, {0x14, 1u}, {0x08, 0u}, {0x4E, 0x1010000DCull}})
        l.push_back({false, r.first, r.second});
    px21partes::w8(m, c + 0x3B1u, 7); px21partes::w8(m, c + 0x3B0u, 3);
    pedir(m, c, std::move(l));
}
// ---------------------------------------------------------------- cena desfocada por cima da cena
inline std::vector<Item> estadoDaCopia(uint64_t deslocamento) { // registros do contexto 2 que a original deixa
    std::vector<Item> l; for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x41, 0x01BF0000027F0000ull}, {0x19, deslocamento}, {0x48, 0x30000u}, {0x4F, 0x1010000DCull}, {0x15, 0x60u}, {0x07, 0x2A802AE60ull}, {0x4D, 0xA0050u}, {0x45, 0u}})
        l.push_back({false, r.first, r.second});
    return l;
}
// A, B, C = cor e forca; desl = deslocamento de B (x, y) e de C (x, y); peloAlfa = a forca de A vem do alfa da cena
inline void cenaDesfocada(uint8_t *m, uint32_t c, const float *A, const float *B, const float *C, const float *desl, bool peloAlfa) { // 150018
    relatar("150018"); const px21quadro::Alvo cena{0x50u, 10u, 0u}, meia{0x173u, 10u, 0u};
    std::vector<Pedido> v(3);
    v[0].modo = kReduzir; v[0].alvo = meia; v[0].fonte = cena; v[0].largura = 320; v[0].altura = 224;
    v[1] = v[0]; v[1].modo = kDesfocar; v[1].fonte = meia;
    v[2].modo = kCompor; v[2].alvo = cena; v[2].fonte = meia; v[2].alfaDaCena = peloAlfa;
    std::memcpy(v[2].cor[0], A, 16); std::memcpy(v[2].cor[1], B, 16); std::memcpy(v[2].cor[2], C, 16); std::memcpy(v[2].desloca, desl, 16);
    std::vector<Item> l = estadoDaCopia(B[3] != 0.0f || C[3] != 0.0f ? 0x720000006C00ull : 0x400000000000ull); l.push_back(passe(std::move(v)));
    pedir(m, c, std::move(l));
}
inline void cenaDesfocadaDoJogo(uint8_t *m, uint32_t a1, uint32_t a, uint32_t b, uint32_t cc, uint32_t d, uint32_t modo) {
    float V[4][4]; const uint32_t e[4] = {a, b, cc, d}; for (int i = 0; i < 4; ++i) std::memcpy(V[i], m + (e[i] & kRam & ~15u), 16);
    cenaDesfocada(m, (a1 & kRam) - 0x60u, V[0], V[1], V[2], V[3], modo == 1u);
}
// ---------------------------------------------------------------- zoom
inline void zoom(uint8_t *m, PS2Runtime *rt, uint32_t c, const float *z, const float *cor, uint32_t vezes) { // 154EB0
    relatar("154EB0"); std::vector<Item> l = estadoDaCopia(0u);
    if (!px21brilho::pacoteOk(m)) { px21efeitos::raro("154EB0"); return; }
    l.push_back(px21onda::copiaDaCena(m, rt));
    const uint64_t mistura = (uint64_t(uint32_t(int32_t(cor[3] * 128.0f)) & 0xFFu) << 32) | 0x64u;
    const auto lado = [](float k) { const int32_t i = int32_t(k * 128.0f); return uint8_t(i < 0 ? 0 : i > 255 ? 255 : i); };
    const auto copia = [&](uint64_t de, uint64_t para) {
        px21pacotes::Desenho D; px21onda::base(m, D);
        D.prim = 0x156u; D.alpha = mistura; D.test = 0x30000u; D.zbuf = 0x1010000DCull; D.frame = para; D.tex1 = 0x60u; D.clamp = 0x6FC009FC00Aull; D.tex0 = de;
        px21desenho2d::Vertice2D a, b; a.q = b.q = 1.0f; b.x = 640.0f; b.y = 448.0f;
        a.r = b.r = lado(cor[0]); a.g = b.g = lado(cor[1]); a.b = b.b = lado(cor[2]); a.a = b.a = 0x80;
        const float kx = z[2] / 320.0f, ky = z[3] / 224.0f;
        a.s = z[0] * kx + 0.5f; a.t = z[1] * ky + 0.5f; b.s = 640.0f - (640.0f - z[0]) * kx + 0.5f; b.t = 448.0f - (448.0f - z[1]) * ky + 0.5f;
        D.v = {a, b}; D.zs = {0u, 0u};
        l.push_back(px21onda::pedido(m, rt, std::move(D)));
    };
    const uint64_t cena = 0xA0050u, outra = 0xA0173u, texCena = 0x2A8028A00ull, texOutra = 0x2A802AE60ull;
    copia(texOutra, cena);
    vezes = vezes > 16u ? 16u : vezes; // o jogo usa poucas
    for (uint32_t i = 1; i < vezes; ++i) { copia(texCena, outra); copia(texOutra, cena); }
    pedir(m, c, std::move(l));
}
inline void zoomDoJogo(uint8_t *m, PS2Runtime *rt, uint32_t a1, uint32_t z, uint32_t cor, uint32_t vezes) {
    float a[4], b[4]; std::memcpy(a, m + (z & kRam & ~15u), 16); std::memcpy(b, m + (cor & kRam & ~15u), 16); zoom(m, rt, (a1 & kRam) - 0x60u, a, b, int32_t(vezes) < 0 ? 0u : vezes);
}
// ---------------------------------------------------------------- particulas que entortam a cena
struct Particula { float p[3], tamanho, seno, cosseno; uint8_t cor[4]; };
inline px21pacotes::Desenho tremor(const float M[4][4], float ex, float ey, const std::vector<Particula> &ps) {
    px21pacotes::Desenho D; D.prim = 0x156u; D.texAlvo = true; D.tex0 = ((((0x8000ull << 26) | 0xA680ull) << 18) | 0xA280ull) << 2; // a propria cena
    D.frameNaMarca = D.testNaMarca = D.xyNaMarca = D.scissorNaMarca = D.alphaNaMarca = D.clampNaMarca = D.tex1NaMarca = D.zbufNaMarca = true; // do estado do ponto
    D.v.reserve(ps.size() * 2u); D.zs.reserve(ps.size() * 2u);
    for (const Particula &q : ps) {
        float P[4]; for (int k = 0; k < 4; ++k) P[k] = M[3][k] + M[0][k] * q.p[0] + M[1][k] * q.p[1] + M[2][k] * q.p[2];
        if (!(P[3] > 0.0f)) continue;
        const float iw = 1.0f / P[3], x = P[0] * iw, y = P[1] * iw, z = P[2] * iw, hx = ex * q.tamanho * iw, hy = ey * q.tamanho * iw;
        if (std::fabs(x - 2048.0f) > 640.0f || std::fabs(y - 2048.0f) > 640.0f) continue; // fora da tela
        const float s = q.seno, k = q.cosseno;
        const auto maior = [](float a, float b) { return a > b ? a : b; };
        const float ax = maior(x - k * hx + s * hx, 1728.0f), ay = maior(y + s * hy + k * hy, 1824.0f), bx = maior(x + k * hx - s * hx, 1728.0f), by = maior(y - s * hy - k * hy, 1824.0f);
        px21desenho2d::Vertice2D a, b; a.q = b.q = 1.0f; a.x = ax; a.y = ay; b.x = bx; b.y = by;
        a.s = ax - 1728.0f; a.t = ay - 1823.0f; b.s = bx - 1728.0f; b.t = by - 1823.0f; // a cena 1 linha abaixo
        a.r = b.r = q.cor[0]; a.g = b.g = q.cor[1]; a.b = b.b = q.cor[2]; a.a = b.a = q.cor[3];
        const uint32_t zi = z > 0.0f ? uint32_t(z < 16777215.0f ? z : 16777215.0f) : 0u;
        D.v.push_back(a); D.v.push_back(b); D.zs.push_back(zi); D.zs.push_back(zi);
    }
    return D;
}
// V80um: cada particula rele a cena JA entortada pelas anteriores (o efeito soma onde se cobrem). Uma copia por particula seria cara: as
// que nao se tocam vao juntas; cada camada le uma copia nova. Ate 12 camadas (as demais entram na ultima).
inline void pedirTremor(uint8_t *m, PS2Runtime *rt, const px21pacotes::Desenho &D, std::vector<Item> &l) {
    constexpr uint32_t kCamadas = 12u; const size_t n = D.v.size() / 2u; std::vector<uint32_t> camada(n, 0u); uint32_t total = 0;
    struct Caixa { float x0, y0, x1, y1; }; std::vector<Caixa> cx(n);
    for (size_t i = 0; i < n; ++i) {
        const auto &a = D.v[2u * i], &b = D.v[2u * i + 1u];
        cx[i] = {std::min(a.x, b.x) - 1.0f, std::min(a.y, b.y) - 1.0f, std::max(a.x, b.x) + 1.0f, std::max(a.y, b.y) + 1.0f}; // +1: a linha vizinha lida
        for (size_t j = 0; j < i; ++j) if (cx[i].x0 < cx[j].x1 && cx[j].x0 < cx[i].x1 && cx[i].y0 < cx[j].y1 && cx[j].y0 < cx[i].y1) camada[i] = std::max(camada[i], camada[j] + 1u);
        camada[i] = std::min(camada[i], kCamadas - 1u); total = std::max(total, camada[i] + 1u);
    }
    for (uint32_t k = 0; k < total; ++k) {
        px21pacotes::Desenho E = D; E.v.clear(); E.zs.clear();
        for (size_t i = 0; i < n; ++i) if (camada[i] == k) { E.v.push_back(D.v[2u * i]); E.v.push_back(D.v[2u * i + 1u]); E.zs.push_back(D.zs[2u * i]); E.zs.push_back(D.zs[2u * i + 1u]); }
        l.push_back(px21onda::pedido(m, rt, std::move(E)));
    }
}
inline void particulas(uint8_t *m, PS2Runtime *rt, uint32_t c) { // 150868 (a0); a lista e a de 191B00
    relatar("150868"); c &= kRam;
    std::vector<Item> l; px21partes::w8(m, c + 0x3B1u, 2); px21partes::w8(m, c + 0x3B2u, 0);
    for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x47, r64(m, c + 0x440u)}, {0x4E, r64(m, c + 0x3B8u)}, {0x42, r64(m, c + 0x3E0u)}, {0x06, 0x0ull | ((((0x8000ull << 26) | 0xA680ull) << 18 | 0xA280ull) << 2)}})
        l.push_back({false, r.first, r.second});
    float M[4][4]; std::memcpy(M, m + c + 0x80u, 64);
    const float ey = rf(m, r32(m, c + 0x374u) + 0x54u) * -0.0058823531f, ex = r32(m, r32(m, px21end::E_266D14) + 4u) ? ey * px21menu::fatorHud() : ey; // V80wp: era 0,75 fixo
   
    const uint32_t nv = r32(m, c + 0x36Cu); const bool comNevoa = nv && (r32(m, nv) & 1u);
    const float longe = rf(m, c + 0x340u), passo = rf(m, c + 0x350u); const uint32_t tabela = r32(m, c + 0x370u);
    std::vector<Particula> ps; ps.reserve(100);
    uint32_t e = r32(m, r32(m, px21end::E_22259C) + 0xCu) & kRam;
    for (uint32_t guarda = 0; e && ps.size() < 100u && guarda < 65536u; ++guarda, e = r32(m, e) & kRam) {
        Particula q; for (int k = 0; k < 3; ++k) q.p[k] = rf(m, e + 0x20u + 4u * uint32_t(k));
        const float d = rf(m, c + 0x320u) * q.p[0] + rf(m, c + 0x324u) * q.p[1] + rf(m, c + 0x328u) * q.p[2] + rf(m, c + 0x32Cu); // distancia da camera
        if (!(d > 0.01f) || (comNevoa && !(d <= longe))) continue;
        const float perto = d < 1.5f ? d * 0.66666669f : 1.0f; // some ao encostar na camera
        float alfa = float(int16_t(px21partes::r16(m, e + 0x76u))) * perto;
        if (comNevoa) { const int32_t i = int32_t((d < 1.0f ? d : 1.0f) * passo); alfa *= float(px21partes::r8(m, tabela + uint32_t(i < 256 ? i : 255))) * 0.0039215689f; }
        const int32_t a = int32_t(alfa); if (comNevoa && !a) continue;
        for (uint32_t k = 0; k < 3u; ++k) q.cor[k] = uint8_t(px21partes::r16(m, e + 0x70u + 2u * k));
        q.cor[3] = uint8_t(a); q.tamanho = rf(m, e + 0x54u) * perto * 128.0f;
        const uint32_t ang = uint32_t(int32_t(float(px21partes::r16(m, e + 0x94u)) * 0.0015339808f * 1303.7972f));
        q.seno = rf(m, px21end::E_22A940 + 4u * (ang & 0x1FFFu)); q.cosseno = rf(m, px21end::E_22A940 + 4u * ((ang + 0x800u) & 0x1FFFu)); // tabela do jogo
        ps.push_back(q);
    }
    if (!ps.empty()) pedirTremor(m, rt, tremor(M, ex, ey, ps), l);
    for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x47, r64(m, c + 0x440u)}, {0x4E, r64(m, c + 0x3C0u)}, {0x42, r64(m, c + 0x3C8u)}}) l.push_back({false, r.first, r.second});
    px21partes::w32(m, c + 0x2Cu, 0u); px21partes::w8(m, c + 0x3B2u, 1); px21partes::w8(m, c + 0x3B0u, 0);
    pedir(m, c, std::move(l));
}
// ---------------------------------------------------------------- teste (PX21_TESTE_EFEITOS=1): mostra cada efeito por 2 segundos
void teste(uint8_t *m, PS2Runtime *rt, uint32_t c);
void preparar(px21gfx::Gravador *dev); // V80xk
} // namespace px21cena
