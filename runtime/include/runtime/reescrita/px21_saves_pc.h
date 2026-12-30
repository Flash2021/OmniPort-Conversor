#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>
namespace px21saves {
enum class Lido { nenhum, ok, estragado };
void definirPasta(const std::filesystem::path &p); // uma vez, antes do primeiro uso
Lido lerSlot(uint32_t slot, uint8_t *dados, uint32_t tamanho);
bool gravarSlot(uint32_t slot, const std::vector<uint8_t> &dados);
}
