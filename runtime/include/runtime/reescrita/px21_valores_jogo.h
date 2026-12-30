// PX21 V80ut (etapa 19, parte 7a): VALORES DO JOGO das chaves que antes precisavam ser ligadas por variavel de ambiente
// (roteiros/jogar.sh). Quem lia PX21_CHAVE("PX21_X") dessas chaves agora le px21jogo::valor("PX21_X"): sempre o valor do jogo,
// sem depender do ambiente (port de PC: nada de variavel para o jogo sair certo). Chave fora da lista: o ambiente, como antes.
// Os caminhos desligados atras dessas chaves vao saindo modulo a modulo. So C++17. Portavel.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdlib>
#include <cstring>

namespace px21jogo {
inline const char *valor(const char *k) {
    if (std::strcmp(k, "PX21_MARCAS_PC") == 0) return "1";
    if (std::strcmp(k, "PX21_LOJA_ENVIOS") == 0) return "2";
    if (std::strcmp(k, "PX21_ESTADO_QUADRO") == 0) return "2";
    if (std::strcmp(k, "PX21_QUADRO_NATIVO") == 0) return "1";
    if (std::strcmp(k, "PX21_2D_DIRETO") == 0) return "1";
    if (std::strcmp(k, "PX21_COPIA_BRILHO") == 0) return "1";
    if (std::strcmp(k, "PX21_MODELOS_GPU") == 0) return "1";
    if (std::strcmp(k, "PX21_5F_CENARIO") == 0) return "1";
    if (std::strcmp(k, "PX21_5F_MODELOS") == 0) return "1";
    if (std::strcmp(k, "PX21_5F_TEXTURA_EE") == 0) return "1";
    if (std::strcmp(k, "PX21_5F_RESTO") == 0) return "1";
    if (std::strcmp(k, "PX21_TEXTURA_EE_GERAL") == 0) return "1";
    if (std::strcmp(k, "PX21_5F_PACOTES_EE") == 0) return "1";
    if (std::strcmp(k, "PX21_PARTICULAS_F7") == 0) return "1";
    if (std::strcmp(k, "PX21_BLOOM_PC") == 0) return "1";
    if (std::strcmp(k, "PX21_SKIN_GPU") == 0) return "1";
    if (std::strcmp(k, "PX21_BRILHO_NITIDO") == 0) return "1";
    if (std::strcmp(k, "PX21_BRILHO_MODERNO") == 0) return "1";
    if (std::strcmp(k, "PX21_LUZ_PIXEL") == 0) return "1";
    if (std::strcmp(k, "PX21_CORTE_VRAM") == 0) return "1";
    if (std::strcmp(k, "PX21_SEM_RESERVAS") == 0) return "1";
    if (std::strcmp(k, "PX21_ESTADO_LOTES_EE") == 0) return "1";
    if (std::strcmp(k, "PX21_ESTADO_MODELOS_EE") == 0) return "1";
    if (std::strcmp(k, "PX21_ALVOS_EE") == 0) return "1";
    return std::getenv(k);
}
} // namespace px21jogo
