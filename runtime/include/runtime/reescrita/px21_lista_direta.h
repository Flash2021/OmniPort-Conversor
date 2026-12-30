// PX21 V80uc (etapa 19, parte 5): PEDIDO DE DESENHO. Um envio do jogo vira um vetor destes, na ordem, executado na thread de desenho
// (PS2Memory::ListaPc::executarPedido). Era o arquivo das referencias dentro da lista da VIF1 (V80to), que nao existe mais.
// As imagens dos envios usam a copia que o lado do EE acabou de conferir (px21pacotes::envioV80kx), sem copiar de novo. So C++17.
#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "runtime/reescrita/px21_hash_rapido.h"

namespace px21lista {
using Bytes = std::shared_ptr<const std::vector<uint8_t>>;
struct Reg { uint8_t r; uint64_t v; };
// PX21 V80wb: faixa dentro do vetor unico de registros do envio (vive junto com os pedidos; antes: um vetor por pedido)
struct Faixa { const Reg *p = nullptr; uint32_t n = 0, ini = 0; const Reg *begin() const { return p; } const Reg *end() const { return p + n; } bool empty() const { return n == 0; } };
struct Ref { Bytes img; uint64_t fnv = 0; uint32_t end = 0, bytes = 0; Faixa regs; uint32_t grupo = 0 /* V80tw: lotes de modelo */; uint32_t particulas = 0 /* V80tx */; uint32_t marca = 0 /* V80ua: comando (px21quadro), so no envio direto */; }; // V80tu: + regs = so estado; // img vazio = programa (endereco e tamanho na RAM)
// imagens guardadas durante este envio (endereco dos dados na RAM -> copia). So a thread do jogo.
struct Imagem { Bytes b; uint64_t fnv = 0; };
inline std::unordered_map<uint32_t, Imagem> &imagensDoEnvio() { static thread_local std::unordered_map<uint32_t, Imagem> m; return m; }
inline void novoEnvio() { imagensDoEnvio().clear(); }
inline void viuImagem(uint32_t end, const Bytes &b, uint64_t fnv) { imagensDoEnvio()[end] = {b, fnv}; }
} // namespace px21lista
