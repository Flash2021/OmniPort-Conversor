// PX21 V80ex (etapa 5b, caminho direto): decodificacao de textura DIRETO dos bytes que o jogo envia (sem a
// memoria de video imitada do GS). O jogo manda cada textura e cada paleta como uma imagem linear (envio IMAGE
// do GIF: pixel i em (i % largura, i / largura)). No caminho atual esses bytes sao embaralhados na VRAM imitada
// e depois lidos de volta texel a texel; aqui vao direto para RGBA, uma vez so, e a imagem fica na placa
// (px21_texturas_chave.h), identificada pela mesma chave FNV-1a dos bytes (indice.tsv / paletas_registro.tsv).
//
// Resultado IGUAL ao texel() + clutColor() + LoadClut do GS nativo (px21_renderizador.cpp / gs_cpu_backend.cpp):
// cores cruas do GS (alfa 0x80 = 1.0), TEXA nos formatos de 24/16 bits, CSM1 com os bits 3 e 4 do indice
// trocados, CSA, CSM2. Conferido por tools/teste_textura_direta_v80ex.cpp contra a VRAM imitada (GSMem).
//
// Condicao para valer igual: a paleta foi enviada a partir do canto (0,0) da pagina do CBP (o caso do jogo:
// 16x16 para 8 bits, 8x2 para 4 bits). Os formatos H (T8H/T4HL/T4HH) nao sao enviados assim (sao leituras de
// alvo) e ficam no caminho do GS.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace px21texdireta {

// Mesmos codigos do GS (gs_types.h), repetidos aqui para o cabecalho nao depender do GS imitado.
constexpr uint32_t kCT32 = 0x00, kCT24 = 0x01, kCT16 = 0x02, kCT16S = 0x0A, kT8 = 0x13, kT4 = 0x14;

struct Formato {
    uint32_t psm = kCT32;   // formato da textura
    uint32_t cpsm = kCT32;  // formato da paleta (CT32, CT24, CT16, CT16S)
    uint32_t csm = 0;       // 0 = CSM1, 1 = CSM2
    uint32_t csa = 0;       // deslocamento da paleta (TEX0.CSA)
    uint32_t cou = 0, cov = 0, cbw = 1; // so CSM2 (TEXCLUT): coluna (x16), linha e largura (x64) da paleta
    uint8_t ta0 = 0, ta1 = 0x80; bool aem = false; // TEXA
};

inline uint32_t rgba5551To8888(uint32_t c) {
    return ((c & 0x1Fu) << 3) | (((c >> 5) & 0x1Fu) << 11) | (((c >> 10) & 0x1Fu) << 19) | (((c >> 15) & 1u) << 31);
}

inline uint32_t aplicarTexa(const Formato &f, uint32_t psm, uint32_t texel) {
    if (psm == kCT32) return texel;
    const bool rgbZero = (texel & 0x00FFFFFFu) == 0u;
    uint32_t a = texel >> 24;
    if (psm == kCT24) a = (f.aem && rgbZero) ? 0u : f.ta0;
    else if (psm == kCT16 || psm == kCT16S) a = (a & 0x80u) ? f.ta1 : ((f.aem && rgbZero) ? 0u : f.ta0);
    return (texel & 0x00FFFFFFu) | (a << 24);
}

inline uint32_t trocaCsm1(uint32_t i) { return (i & ~0x18u) | ((i & 0x08u) << 1u) | ((i & 0x10u) >> 1u); }

inline bool formatoSuportado(uint32_t psm) {
    return psm == kCT32 || psm == kCT24 || psm == kCT16 || psm == kCT16S || psm == kT8 || psm == kT4;
}
inline bool paletaSuportada(uint32_t cpsm) { return cpsm == kCT32 || cpsm == kCT24 || cpsm == kCT16 || cpsm == kCT16S; }

// Bytes de uma imagem linear de largura x altura no formato (T4: 2 pixels por byte, nibble baixo primeiro).
inline size_t bytesDaImagem(uint32_t psm, uint32_t largura, uint32_t altura) {
    const size_t n = size_t(largura) * altura;
    switch (psm) {
    case kCT32: return n * 4u;
    case kCT24: return n * 3u;
    case kCT16: case kCT16S: return n * 2u;
    case kT8: return n;
    case kT4: return (n + 1u) / 2u;
    default: return 0;
    }
}

// Pixel cru (antes do TEXA) da imagem linear: CT32 = palavra, CT24 = 3 bytes, CT16 = meia palavra.
inline uint32_t pixelCru(const uint8_t *p, uint32_t psm, size_t i) {
    switch (psm) {
    case kCT32: { uint32_t v; std::memcpy(&v, p + i * 4u, 4); return v; }
    case kCT24: return uint32_t(p[i * 3u]) | (uint32_t(p[i * 3u + 1u]) << 8) | (uint32_t(p[i * 3u + 2u]) << 16);
    case kCT16: case kCT16S: return uint32_t(p[i * 2u]) | (uint32_t(p[i * 2u + 1u]) << 8);
    case kT8: return p[i];
    case kT4: return (p[i >> 1] >> ((i & 1u) * 4u)) & 0xFu;
    default: return 0;
    }
}

// Paleta pronta (256 cores RGBA cruas) para um indice de 8 ou 4 bits, como o LoadClut + clutColor do GS.
// paleta = bytes do envio da paleta; larguraPaleta = largura (pixels) desse envio; n = bytes.
inline bool montarPaleta(const Formato &f, const uint8_t *paleta, size_t n, uint32_t larguraPaleta, uint32_t cores[256]) {
    if (!paletaSuportada(f.cpsm) || !paleta || !larguraPaleta) return false;
    const bool dezesseis = f.cpsm == kCT16 || f.cpsm == kCT16S;
    const uint32_t bpp = dezesseis ? 2u : (f.cpsm == kCT24 ? 3u : 4u);
    const bool quatro = f.psm == kT4;
    const uint32_t base = (f.csa & (dezesseis ? 0x1Fu : 0x0Fu)) << 4u;
    const uint32_t total = quatro ? 16u : 256u;
    for (uint32_t src = 0; src < total; ++src) {
        // Entrada do envio da paleta que o GS usa para este indice (posicao x, y na imagem enviada).
        uint32_t x, y;
        if (f.csm == 0u) {
            uint32_t entrada = src;
            if (!dezesseis && !quatro) { // CT32/CT24, 8 bits: blocos de 16 com CSA (clutColor) e carga a partir de CSA
                entrada = std::min<uint32_t>((src & 0xF0u) + base, 240u) + (src & 0x0Fu);
            }
            const uint32_t s = trocaCsm1(entrada);
            x = s & 0x0Fu; y = s >> 4u;
        } else {
            x = (f.cou << 4u) + src; y = f.cov; // CSM2: linha da paleta (largura do envio em pixels)
        }
        const size_t i = size_t(y) * larguraPaleta + x;
        if ((i + 1u) * bpp > n) return false;
        uint32_t c = pixelCru(paleta, f.cpsm, i);
        if (dezesseis) c = rgba5551To8888(c);
        if (f.cpsm != kCT32) c = aplicarTexa(f, f.cpsm, c);
        cores[src] = c;
    }
    for (uint32_t src = total; src < 256u; ++src) cores[src] = cores[src & 0x0Fu];
    return true;
}

// PX21 V80ff: CLUT como o 2D do jogo a deixa (sub_00199A68). O jogo manda DOIS registros depois de enviar a paleta:
//   TEX0_1 = TEX0 da textura com PSM trocado para T8 (CSA/CLD da paleta, +0x14 do objeto da paleta): carrega a paleta
//            INTEIRA (256 cores) no buffer da CLUT;
//   TEX2_1 = TEX0 da textura com o byte 7 (CSA/CLD) do objeto da textura (+0x0D): formato real e o bloco CSA.
// Com CLD 0 no TEX2 nao ha recarga: um T4 usa as 16 cores do bloco CSA da paleta de 256 (barra de vida, Omnitrix...).
// Antes (montarPaleta) o T4 sempre usava as 16 primeiras cores -> cor errada. Mesmas contas do LoadClut/clutColor do GS
// (conferidas em teste_textura_direta_v80ex.cpp). CLD 4/5 (carrega se CBP != CBP0/1): tratado como sem recarga, porque
// a carga T8 logo antes usou o mesmo CBP. Entradas fora do envio da paleta ficam 0 (na VRAM seriam outros dados).
inline bool montarPaletaDuasCargas(const Formato &f, uint32_t cldDesenho, uint32_t csaCarga, uint32_t cldCarga,
                                   const uint8_t *paleta, size_t n, uint32_t larguraPaleta, uint32_t cores[256]) {
    if (!paletaSuportada(f.cpsm) || !paleta || !larguraPaleta) return false;
    const bool dezesseis = f.cpsm == kCT16 || f.cpsm == kCT16S;
    const uint32_t bpp = dezesseis ? 2u : (f.cpsm == kCT24 ? 3u : 4u);
    const uint32_t csaMask = dezesseis ? 0x1Fu : 0x0Fu;
    uint16_t clut[512] = {};
    auto carregar = [&](uint32_t psm, uint32_t csa) {
        const bool quatro = psm == kT4;
        const uint32_t total = quatro ? 16u : 256u;
        const uint32_t destino = (csa & csaMask) << 4u;
        const bool sufixo = f.csm == 0u && !dezesseis && !quatro;
        for (uint32_t entrada = sufixo ? destino : 0u; entrada < total; ++entrada) {
            uint32_t x, y;
            if (f.csm == 0u) { const uint32_t s = trocaCsm1(entrada); x = s & 0x0Fu; y = s >> 4u; }
            else { x = (f.cou << 4u) + entrada; y = f.cov; }
            const size_t i = size_t(y) * larguraPaleta + x;
            const uint32_t cru = (i + 1u) * bpp <= n ? pixelCru(paleta, f.cpsm, i) : 0u;
            const uint32_t d = (sufixo ? entrada : destino + entrada) & (dezesseis ? 0x1FFu : 0x0FFu);
            if (dezesseis) clut[d] = uint16_t(cru);
            else { clut[d] = uint16_t(cru & 0xFFFFu); clut[d + 256u] = uint16_t(cru >> 16u); }
        }
    };
    if (cldCarga) carregar(kT8, csaCarga);
    if (cldDesenho >= 1u && cldDesenho <= 3u) carregar(f.psm, f.csa);
    const bool quatro = f.psm == kT4;
    const uint32_t base = (f.csa & csaMask) << 4u;
    for (uint32_t src = 0; src < (quatro ? 16u : 256u); ++src) {
        uint32_t ci = (base + src) & (dezesseis ? 0x1FFu : 0x0FFu);
        if (!dezesseis && f.csm == 0u && !quatro) ci = std::min<uint32_t>((src & 0xF0u) + base, 240u) + (src & 0x0Fu);
        uint32_t c;
        if (f.cpsm == kCT32) c = uint32_t(clut[ci]) | (uint32_t(clut[ci + 256u]) << 16);
        else if (f.cpsm == kCT24) c = aplicarTexa(f, kCT24, (uint32_t(clut[ci]) | (uint32_t(clut[ci + 256u]) << 16)) & 0x00FFFFFFu);
        else c = aplicarTexa(f, f.cpsm, rgba5551To8888(clut[ci]));
        cores[src] = c;
    }
    if (quatro) for (uint32_t src = 16u; src < 256u; ++src) cores[src] = cores[src & 0x0Fu];
    return true;
}

// Imagem RGBA (largura*altura palavras, linha 0 = topo) a partir do envio da textura (e da paleta, se houver).
inline bool decodificar(const Formato &f, const uint8_t *bytes, size_t n, uint32_t largura, uint32_t altura,
                        const uint8_t *paleta, size_t nPaleta, uint32_t larguraPaleta, std::vector<uint32_t> &rgba) {
    if (!formatoSuportado(f.psm) || !bytes || !largura || !altura || n < bytesDaImagem(f.psm, largura, altura)) return false;
    const size_t total = size_t(largura) * altura;
    rgba.resize(total);
    if (f.psm == kT8 || f.psm == kT4) {
        uint32_t cores[256];
        if (!montarPaleta(f, paleta, nPaleta, larguraPaleta, cores)) return false;
        if (f.psm == kT8) for (size_t i = 0; i < total; ++i) rgba[i] = cores[bytes[i]];
        else for (size_t i = 0; i < total; ++i) rgba[i] = cores[(bytes[i >> 1] >> ((i & 1u) * 4u)) & 0xFu];
        return true;
    }
    if (f.psm == kCT32) { std::memcpy(rgba.data(), bytes, total * 4u); return true; }
    for (size_t i = 0; i < total; ++i) {
        uint32_t c = pixelCru(bytes, f.psm, i);
        if (f.psm != kCT24) c = rgba5551To8888(c);
        rgba[i] = aplicarTexa(f, f.psm, c);
    }
    return true;
}

} // namespace px21texdireta
