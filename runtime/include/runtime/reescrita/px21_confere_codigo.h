// PX21 V80zs: confere se um trecho do programa carregado e o esperado, pela soma dele (o trecho em si e do jogo e nao fica nas fontes)
#pragma once
#include <cstdint>
#include <cstring>
namespace px21 {
inline uint64_t somaCodigo(const uint8_t *p, uint32_t palavras) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < palavras; ++i) { uint32_t w; std::memcpy(&w, p + i * 4u, 4); h = (h ^ w) * 0x100000001b3ull; h ^= h >> 29; }
    return h;
}
template <uint32_t Endereco, uint32_t Palavras, uint64_t Soma> inline bool codigoConfere(const uint8_t *ram) {
    static bool certo = false; // o programa nao muda depois de carregado: basta conferir ate dar certo
    if (!certo && ram) certo = somaCodigo(ram + Endereco, Palavras) == Soma;
    return certo && ram;
}
}
