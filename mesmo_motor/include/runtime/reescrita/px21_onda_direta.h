// PX21 V80tz (etapa 19, parte 4): ONDA NA TELA ("WorldRipple", funcao 154120 com alguma das 8 camadas acesa) SEM LISTA E SEM VU1.
// O jogo copia a cena para um alvo proprio (fbp 371) e desenha, por camada, uma malha de 33 x 33 pontos no mundo cujos pontos sobem e
// descem em 4 ondas; a textura e a propria cena, lida onde o ponto estaria SEM a onda (por isso a imagem parece entortar).
// O jogo continua calculando a matriz e os parametros da camada e grava o bloco no espaco livre da lista; camada() le o bloco, faz aqui as
// contas do programa da VU1 (familia 4, 0x0698 / 0x0730, traduzidas do microcodigo) e devolve o espaco. A malha e a mesma que a 14CC50
// monta em 0x268A00: x = 1 - coluna/16, y = 1 - linha/16, distancia = x2 + y2. Portavel (sem intrinsecos).
#pragma once
#include "runtime/reescrita/px21_efeitos_diretos.h"
#include "runtime/reescrita/px21_copia_brilho.h"
#include "runtime/reescrita/px21_pacotes_ee.h"

namespace px21onda {
using px21fluxo::Item; using px21fluxo::r32; using px21fluxo::r64; using px21partes::kRam;
struct Estado { bool ativa = false; uint32_t cursor = 0; std::atomic<uint64_t> camadas{0}, quadros{0}; };
inline Estado &estado() { static Estado e; return e; }
inline Item pedido(uint8_t *m, PS2Runtime *rt, px21pacotes::Desenho &&D) {
    auto C = std::make_shared<px21pacotes::Comando>(); C->runtime = rt; C->rdram = m; C->desenhos.push_back(std::move(D));
    Item i; i.marca = true; i.v = px21quadro::registrar([C](px21quadro::Destino &d) { px21pacotes::executar(*C, d); });
    return i;
}
inline void base(const uint8_t *m, px21pacotes::Desenho &D) { // recorte e CLAMP do pacote fixo da copia (contexto 2)
    const auto v = [m](uint32_t k) { return r64(m, px21brilho::kPacote + 16u + k * 16u); };
    D.ctx = 1; D.scissor = v(1); D.clamp = v(2); D.tex1 = v(6); D.texAlvo = true;
}
// Comeco do quadro com camada acesa: copia da cena para o fbp 371 (o pacote fixo: 20 tiras 1 para 1 = um retangulo so)
inline Item copiaDaCena(uint8_t *m, PS2Runtime *rt) {
    const auto v = [m](uint32_t k) { return r64(m, px21brilho::kPacote + 16u + k * 16u); };
    px21pacotes::Desenho D; base(m, D);
    D.prim = (v(5) & ~0x7u) | 0x116u; D.test = v(3); D.zbuf = v(4); D.tex0 = v(7); D.frame = v(8);
    const float w = float(((D.scissor >> 16) & 0x7FFu) + 1u), h = float(((D.scissor >> 48) & 0x7FFu) + 1u);
    px21desenho2d::Vertice2D a, b; a.q = b.q = 1.0f; b.x = b.s = w; b.y = b.t = h;
    D.v = {a, b}; D.zs = {0u, 0u};
    estado().quadros.fetch_add(1, std::memory_order_relaxed);
    return pedido(m, rt, std::move(D));
}
// seno por polinomio, como na VU1 (entrada 0..pi/2)
inline float seno(float a) { const float q = a * a, q2 = q * q; return a + a * -0.166667f * q + a * 0.00833303f * q2 + a * -0.000198074f * q * q2 + a * 2.60189e-06f * q2 * q2; }
// Entrada da 154120. true = quadro resolvido (nenhuma camada acesa, o caso de sempre); false = a original segue, com cada bloco trocado.
inline bool brilho(uint8_t *m, PS2Runtime *rt, uint32_t o, uint32_t lista) {
    Estado &E = estado(); E.ativa = false;
    bool acesa = false; for (uint32_t i = 0; i < 8u; ++i) acesa = acesa || (r32(m, o + 0x61Cu + i * 0x60u) & 0x7FFFFFFFu) != 0u;
    if (!acesa) return px21efeitos::brilho(m, o, lista);
    if (!px21efeitos::soPrograma(px21fluxo::kBrilho) || !px21brilho::pacoteOk(m)) return false;
    std::vector<Item> itens; itens.reserve(18);
    for (uint32_t k = 0; k < 9u; ++k) itens.push_back({false, px21brilho::kRegs[k], r64(m, px21brilho::kPacote + 16u + k * 16u)});
    itens.push_back(copiaDaCena(m, rt));
    for (const auto &r : std::initializer_list<std::pair<uint8_t, uint64_t>>{{0x43, 0x44u}, {0x19, 0x720000006C00ull}, {0x48, 0x50000u}, {0x4F, 0x010000DCu}, {0x4D, 0xA0050u}, {0x07, 0x2A802AE60ull}, {0x15, 0x24u}, {0x09, 0x6FC009FC00Aull}})
        itens.push_back({false, r.first, r.second});
    px21fluxo::pedir(m, lista - 0x60u, px21fluxo::kBrilho, std::move(itens));
    E.ativa = true; E.cursor = r32(m, lista);
    return false;
}
// Depois que o jogo gravou o bloco de uma camada em [lista+8, lista): params em +0x20 (4 QW) e matriz em +0x60.
inline void camada(uint8_t *m, PS2Runtime *rt, uint32_t lista) {
    Estado &E = estado(); if (!E.ativa) return;
    const uint32_t ini0 = r32(m, lista + 8u), ini = ini0 & kRam, fim = r32(m, lista) & kRam;
    if (fim <= ini || fim - ini > 1024u || r32(m, ini + 12u) != 0x6C098000u) return; // camada apagada
    float p[4][4], M[4][4]; std::memcpy(p, m + ini + 32u, 64); std::memcpy(M, m + ini + 96u, 64);
    const uint64_t tag = r64(m, ini + 16u);
    px21partes::w32(m, lista, ini0); // devolve o espaco
    px21pacotes::Desenho D; base(m, D);
    D.prim = ((tag >> 47) & 0x7FFu) | 0x100u; // coordenada de textura ja em texels
    D.alpha = 0x44u; D.test = 0x50000u; D.zbuf = 0x010000DCu; D.frame = 0xA0050u; D.tex1 = 0x24u; D.clamp = 0x6FC009FC00Aull; D.tex0 = 0x2A802AE60ull;
    if (!(D.prim & 0x10u)) D.texAlvo = false;
    struct Pt { px21desenho2d::Vertice2D v; uint32_t z; bool fora; };
    const auto ponto = [&](uint32_t col, uint32_t lin) {
        const float x = 1.0f - float(col) / 16.0f, y = 1.0f - float(lin) / 16.0f, r = x * x + y * y; float onda = 0.0f;
        for (int k = 0; k < 4; ++k) { float a = std::fabs((p[0][k] - r) * p[1][k]); a = a < 1.0f ? a : 1.0f; onda += p[2][k] * seno((1.0f - a) * 1.57079f); }
        float P[4], Q[4];
        for (int k = 0; k < 4; ++k) { Q[k] = M[3][k] + M[0][k] * x + M[1][k] * y; P[k] = Q[k] + M[2][k] * onda; } // com e sem a onda
        const float iw = P[3] != 0.0f ? 1.0f / P[3] : 0.0f, iq = Q[3] != 0.0f ? 1.0f / Q[3] : 0.0f, sx = P[0] * iw, sy = P[1] * iw;
        Pt r0; r0.fora = std::fabs(sx - 2048.0f) > 1000.0f || std::fabs(sy - 2048.0f) > 1000.0f || !(P[3] >= 0.25f); // os 3 do triangulo: nao desenha
        r0.v.x = sx - 1728.0f; r0.v.y = sy - 1824.0f; r0.v.q = 1.0f; // XYOFFSET_2 do jogo
        r0.v.s = Q[0] * iq - 1.68701f * 1024.0f; r0.v.t = Q[1] * iq - 1.78076f * 1024.0f;
        uint8_t *c[3] = {&r0.v.r, &r0.v.g, &r0.v.b};
        for (int k = 0; k < 3; ++k) { const float f = 128.0f + (p[3][k] * 128.0f - 128.0f) * std::fabs(onda); *c[k] = uint8_t(f <= 0.0f ? 0.0f : f >= 255.0f ? 255.0f : f); }
        const float al = P[3] * 448.0f - 112.0f; r0.v.a = uint8_t(al <= 0.0f ? 0.0f : al >= 128.0f ? 128.0f : al); // some encostado na camera
        const float z = P[2] * iw; r0.z = z > 0.0f ? uint32_t(z < 16777215.0f ? z : 16777215.0f) : 0u;
        return r0;
    };
    D.v.reserve(32u * 68u); D.zs.reserve(32u * 68u); D.adc.reserve(32u * 68u); D.temAdc = true;
    std::vector<Pt> cima(33), baixo(33); for (uint32_t c = 0; c < 33u; ++c) baixo[c] = ponto(c, 0);
    for (uint32_t l = 0; l < 32u; ++l) { // uma tira por linha; os 2 primeiros de cada tira nao fecham triangulo
        cima.swap(baixo); for (uint32_t c = 0; c < 33u; ++c) baixo[c] = ponto(c, l + 1u);
        bool f1 = false, f2 = false;
        for (uint32_t k = 0; k < 66u; ++k) {
            const Pt &q = (k & 1u) ? baixo[k / 2u] : cima[k / 2u];
            D.v.push_back(q.v); D.zs.push_back(q.z); D.adc.push_back(k < 2u || q.fora || f1 || f2); f2 = f1; f1 = q.fora;
        }
    }
    if (!px21pacotes::aplicarAdc(D) || D.v.size() < 3u) return;
    E.camadas.fetch_add(1, std::memory_order_relaxed);
    static std::atomic<int> mostras{0}; mostras . fetch_add ( 1 ); 
    std::vector<Item> itens; itens.push_back(pedido(m, rt, std::move(D)));
    px21fluxo::pedir(m, lista - 0x60u, px21fluxo::kBrilho, std::move(itens));
}
// Fim do comeco da 154120 (estado, copia e programa da VU1 ja pedidos direto): devolve o espaco que a original gravou
inline void comeco(uint8_t *m, uint32_t lista) { if (estado().ativa) px21partes::w32(m, lista, estado().cursor); }
} // namespace px21onda
