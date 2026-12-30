#pragma once
// PX21 V80ue (etapa 19): TESTES DE CONTATO DIRETO. O jogo guarda cada pedaco de malha de colisao num bloco proprio e mandava o bloco para a
// VU0 pelo canal 0 (DMA + VIF0), depois de carregar o programa pelo mesmo caminho. Aqui o bloco e lido da RAM do jogo direto para a mesa de
// trabalho do calculo e o calculo certo e chamado pela funcao do jogo (121388 e 121830: contato; 15F198: skinning).
#include "ps2_runtime.h"
#include "runtime/reescrita/px21_contato_malha.h" // V80zr: esfera x malha, escrito para o PC
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
namespace px21contato {
constexpr uint32_t kRam = 0x1FFFFFFu;
struct Contas { std::atomic<uint64_t> testes{0}, recusados{0}; };
inline Contas &contas() { static Contas c; return c; }
inline void estranho(const char *o, uint32_t a, uint32_t v) {
    
}
struct Leitura { uint32_t cl = 1, wl = 1; };
// so avancos, o passo de gravacao e vetores de 2 a 4 numeros de 32 bits (o que o leitor da VIF0 atendia)
// o bloco e um fluxo continuo (o comando pode estar no fim da etiqueta e os vetores no trecho seguinte): junta tudo antes de ler
inline std::vector<uint8_t> &fluxo() { static std::vector<uint8_t> v; return v; } // so a thread do jogo
inline void ler(uint8_t *mesa, uint32_t bloco) {
    const uint8_t *m = fluxo().data(); const uint32_t fim = uint32_t(fluxo().size()); uint32_t p = 0; Leitura L;
    while (p + 4u <= fim) {
        uint32_t w; std::memcpy(&w, m + p, 4); const uint32_t onde = p; p += 4u;
        const uint32_t op = (w >> 24) & 0x7Fu, imm = w & 0xFFFFu, num = ((w >> 16) & 0xFFu) ? ((w >> 16) & 0xFFu) : 256u;
        if (op == 0x01u) { L.cl = (imm & 0xFFu) ? (imm & 0xFFu) : 1u; L.wl = (imm >> 8) ? (imm >> 8) : 1u; continue; }
        if (op == 0x00u || op == 0x02u || op == 0x03u || op == 0x04u || op == 0x05u || op == 0x07u || op == 0x10u || op == 0x11u || op == 0x13u) continue;
        if ((op & 0x63u) != 0x60u || (op & 0x10u) || (imm & 0x8000u) || L.cl < L.wl) { estranho("codigo", bloco + onde, w); return; }
        const uint32_t n = ((op >> 2) & 3u) + 1u;
        if (p + num * n * 4u > fim) { estranho("tamanho", bloco + onde, w); return; }
        for (uint32_t i = 0; i < num; ++i, p += n * 4u) {
            const uint32_t d = (imm & 0x3FFu) + (i / L.wl) * L.cl + i % L.wl;
            if (d < 256u) std::memcpy(mesa + d * 16u, m + p, n * 4u);
        }
    }
}
inline void malhaNaMesa(const uint8_t *m, uint8_t *mesa, uint32_t bloco) {
    
    const auto trecho = [m](uint32_t a, uint32_t n) { fluxo().insert(fluxo().end(), m + a, m + a + n); }; fluxo().clear();
    uint32_t t = bloco & kRam & ~15u;
    for (uint32_t k = 0; k < 256u; ++k) {
        if (t + 16u > kRam) { estranho("endereco", bloco, t); return; }
        uint32_t w[2]; std::memcpy(w, m + t, 8);
        const uint32_t id = (w[0] >> 28) & 7u, tam = (w[0] & 0xFFFFu) * 16u, end = w[1] & kRam & ~15u;
        trecho(t + 8u, 8u); // 2 codigos guardados na propria etiqueta
        const bool fora = id == 0u || id == 3u || id == 4u; // dados em outro endereco
        const uint32_t dados = fora ? end : t + 16u;
        if (uint64_t(dados) + tam > kRam + 1ull) { estranho("dados", t, w[0]); return; }
        trecho(dados, tam);
        if (id == 7u || id == 0u) { ler(mesa, bloco); return; }
        if (id == 1u) t = dados + tam; else if (id == 2u) t = end; else if (fora) t += 16u; else { estranho("etiqueta", t, w[0]); return; }
    }
    estranho("bloco sem fim", bloco, 0);
}
inline void malha(const uint8_t *m, PS2Runtime *rt, uint32_t bloco) { if (uint8_t *mesa = rt->memory().getVU0Data()) malhaNaMesa(m, mesa, bloco); }
inline void calcular(R5900Context *ctx, PS2Runtime *rt) {
    // V80zr: matriz em vf1..4, centro em vf8, centro anterior em vf9, raio e alcance em vf27; malha no comeco da mesa e contatos a partir da linha 220
    uint8_t *mesa = rt->memory().getVU0Data(); const bool ok = mesa != nullptr;
    if (ok) {
        alignas(16) float matriz[16], centro[4], antes[4], raio[4]; for (int i = 0; i < 4; ++i) _mm_store_ps(matriz + i * 4, ctx->vu0_vf[1 + i]);
        _mm_store_ps(centro, ctx->vu0_vf[8]); _mm_store_ps(antes, ctx->vu0_vf[9]); _mm_store_ps(raio, ctx->vu0_vf[27]);
        Contato lista[kMaxContatos]; const uint32_t q = esferaMalha(matriz, reinterpret_cast<const float *>(mesa), 220u, centro, antes, raio, lista);
        static_assert(sizeof(Contato) == 32); std::memcpy(mesa + 220u * 16u, lista, q * sizeof(Contato)); ctx->vi[7] = uint16_t(q);
    }
    const uint64_t n = contas().testes.fetch_add(1, std::memory_order_relaxed) + 1u;
    if (!ok) { contas().recusados.fetch_add(1, std::memory_order_relaxed); ctx->vi[7] = 0; } // sem resultado = nenhum contato
}
} // namespace px21contato
