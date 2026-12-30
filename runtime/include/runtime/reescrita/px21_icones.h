// PX21 V80xa (etapa 12): ICONES DE BOTAO POR MARCA DE CONTROLE e os textos da tela "Controller Layout".
// No jogo, os botoes no meio dos textos sao LETRAS (codigos 1 a 19) das duas folhas de letras. Com a marca do controle em uso
// (px21janela::marcaControle), o desenho da letra e trocado pela imagem da marca; o lugar e o espaco reservado na frase nao mudam.
// Sem imagem para a marca: a letra do jogo (botoes de PS2) = controle generico.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include "runtime/reescrita/px21_janela.h"

namespace px21icones {
// caixa = onde o desenho fica dentro da letra (x, y, largura, altura, em pontos da folha); [0] folha com letras de 36, [1] de 32
// (roteiros/caixas_icones.py). Ordem = codigo da letra - 1.
struct Icone { const char *nome; int32_t caixa[2][4]; };
constexpr uint32_t kQuantos = 19;
inline constexpr Icone kIcones[kQuantos] = {
    {"x", {{0, 6, 20, 20}, {0, 4, 20, 20}}},
    {"triangulo", {{0, 6, 20, 20}, {0, 4, 20, 20}}},
    {"circulo", {{0, 6, 20, 20}, {0, 4, 20, 20}}},
    {"quadrado", {{0, 6, 20, 20}, {0, 4, 20, 20}}},
    {"seta_cima", {{0, 8, 16, 16}, {0, 6, 16, 16}}},
    {"seta_baixo", {{0, 8, 16, 16}, {0, 6, 16, 16}}},
    {"analogico_esquerda", {{2, 0, 62, 32}, {2, 0, 62, 32}}},
    {"analogico_direita", {{0, 0, 62, 32}, {0, 0, 62, 32}}},
    {"l1", {{3, 7, 26, 18}, {3, 7, 26, 18}}},
    {"start", {{0, 4, 51, 21}, {0, 2, 51, 21}}},
    {"r1", {{2, 6, 28, 20}, {2, 4, 28, 20}}},
    {"x_pequeno", {{0, 8, 16, 16}, {0, 6, 16, 16}}},
    {"quadro_cinza", {{0, 8, 16, 16}, {0, 6, 16, 16}}},
    {"analogico", {{0, 4, 42, 25}, {0, 2, 42, 25}}},
    {"quadro_verde", {{0, 8, 16, 16}, {0, 6, 16, 16}}},
    {"direcional", {{2, 3, 28, 26}, {2, 3, 28, 26}}},
    {"l2", {{3, 7, 26, 18}, {3, 7, 26, 18}}},
    {"r2", {{2, 6, 28, 20}, {2, 4, 28, 20}}},
    {"r3", {{11, 3, 42, 25}, {11, 3, 42, 25}}},
};
constexpr uint64_t chave(const char *nome) { // FNV-1a de "icone/<nome>" (roteiros/pak_marca.py faz a mesma conta)
    uint64_t h = 1469598103934665603ull; for (const char *p = "icone/"; *p; ++p) h = (h ^ uint8_t(*p)) * 1099511628211ull;
    for (; *nome; ++nome) h = (h ^ uint8_t(*nome)) * 1099511628211ull; return h;
}
inline const Icone *porNome(const std::string &n) { for (const Icone &i : kIcones) if (n == i.nome) return &i; return nullptr; }
} // namespace px21icones
