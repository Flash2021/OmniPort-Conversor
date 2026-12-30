// PX21 V80hm (fim da 5f, caminho para o item 7): texturas do EE para TODO desenho que ainda chega pelo caminho antigo
// (pacotes do EE pela VIF1 DIRECT, familias 4/7 da VU1, 0210 antes de aprovado). O EE (px21_cenario_ee.h) publica, a cada
// lista mandada a VIF1, o mapa "lugar/formato na VRAM (TEX0) -> ultima textura enviada para ele" lido da RAM (V80hl). O
// renderizador procura nele ANTES de decodificar da VRAM imitada. Lugar que recebeu duas texturas diferentes na mesma
// lista fica de fora (ambiguo: o caminho antigo decide). PX21_TEXTURA_EE_GERAL=1 liga (padrao desligado).
#pragma once
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <unordered_map>
namespace px21dois { struct Textura; }
namespace px21texglob {
using Mapa = std::unordered_map<uint64_t, std::shared_ptr<const px21dois::Textura>>;
// Mesma mascara do bateTex: TBP, TBW, PSM, TW, TH e CBP/CPSM/CSM/CSA.
constexpr uint64_t kMascara = 0x3FFFFFFFFull | (((1ull << 24) - 1ull) << 37);
struct Publicado {
    std::mutex mx;
    std::shared_ptr<const Mapa> mapa;
    uint8_t *rdram = nullptr;
};
inline Publicado &publicado() { static Publicado p; return p; }
inline void publicar(std::shared_ptr<const Mapa> m, uint8_t *rdram) {
    Publicado &p = publicado();
    std::lock_guard<std::mutex> lk(p.mx);
    p.mapa = std::move(m);
    p.rdram = rdram;
}
inline std::shared_ptr<const Mapa> ler(uint8_t *&rdram) {
    Publicado &p = publicado();
    std::lock_guard<std::mutex> lk(p.mx);
    rdram = p.rdram;
    return p.mapa;
}
inline bool comPaleta(uint32_t psm) { return psm == 0x13u || psm == 0x14u || psm == 0x1Bu || psm == 0x24u || psm == 0x2Cu; }
// Chave a partir dos campos do TEX0 do desenho (GSTex0Reg). Sem paleta, os campos da CLUT nao contam (como no bateTex).
inline uint64_t chave(uint32_t tbp, uint32_t tbw, uint32_t psm, uint32_t tw, uint32_t th, uint32_t cbp, uint32_t cpsm, uint32_t csm, uint32_t csa) {
    uint64_t k = uint64_t(tbp & 0x3FFFu) | (uint64_t(tbw & 0x3Fu) << 14) | (uint64_t(psm & 0x3Fu) << 20) | (uint64_t(tw & 0xFu) << 26) |
                 (uint64_t(th & 0xFu) << 30);
    if (comPaleta(psm & 0x3Fu))
        k |= (uint64_t(cbp & 0x3FFFu) << 37) | (uint64_t(cpsm & 0xFu) << 51) | (uint64_t(csm & 1u) << 55) | (uint64_t(csa & 0x1Fu) << 56);
    return k;
}
// A mesma chave a partir do TEX0 de 64 bits guardado na Textura do EE
inline uint64_t chaveDeTex0(uint64_t x) {
    return chave(uint32_t(x & 0x3FFFu), uint32_t((x >> 14) & 0x3Fu), uint32_t((x >> 20) & 0x3Fu), uint32_t((x >> 26) & 0xFu),
                 uint32_t((x >> 30) & 0xFu), uint32_t((x >> 37) & 0x3FFFu), uint32_t((x >> 51) & 0xFu), uint32_t((x >> 55) & 1u),
                 uint32_t((x >> 56) & 0x1Fu));
}
} // namespace px21texglob
