// PX21 V80ti (etapa 10, parte 5: SKINNING NA PLACA). Tipos neutros (so C++17) divididos pelo leitor dos modelos no EE
// (px21_skin_gpu.h / px21_cenario_ee.h) e pelo Gravador (px21_gravador.cpp), sem um incluir o outro.
//
// Como um jogo de PC: a malha do personagem vai para a placa na POSE FIXA (os registros de 32 B que o laco do skinning da VU0
// le) e fica parada na arena dos modelos (mesmos bytes todo quadro = acerto na arena, sem copia). Por quadro so vao os OSSOS
// (as paletas: as linhas da memoria de dados da VU0 que o pedaco usou, ate 4 KB cada) e o vertex shader faz a mesma formula da
// V80pi/pl (posicao com 3 ossos e pesos 12.12; normal x16 em byte, FTOI4). Antes a CPU fazia essa conta vertice a vertice
// (px21skingpu::substituir) e a malha mudava todo quadro (falta na arena: hash + copia de 48 B por vertice).
//
// Formato do vertice "na pose fixa" (os mesmos 3 QW de 48 B; o shader sabe pelo bit 4 de uModo.x):
//   QW0 = posicao da pose fixa (x, y, z em float) e w = ossos: iM & 255 | (iN1 & 255) << 8 | (iN2 & 255) << 16 | paleta << 24
//         (a VU0 mascara o endereco em 4 KB: linha = (vi + r) & 255, entao 8 bits bastam);
//   QW1 = como sempre (u, v, marcas);
//   QW2 = x: normal0 | normal1 << 16, y: normal2 | peso0 << 16, z: peso1 | peso2 << 16 (int16 12.12); w como sempre.
// A paleta k do lote (k = 0..5) esta no buffer dos lotes a partir da linha (QW) guardada nos .w que o shader nao usa:
//   uLuzCor.w, uAmbiente.w, uLuz1Dir.w, uLuz1Cor.w, uLuz2Dir.w, uLuz2Cor.w (bits de int; o Gravador preenche).
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace px21skinplaca {

constexpr uint32_t kPaletasLote = 6u;   // paletas por lote (os 6 .w livres das constantes)
constexpr uint32_t kLinhasPaleta = 256u; // 4 KB da memoria de dados da VU0 (o shader le base + ((vi + r) & 255))
constexpr int32_t kBitModo = 4;          // uModo.x & 4 = vertices na pose fixa, deformados no shader
// indices (em floats) dos .w das constantes do lote que guardam o comeco de cada paleta
constexpr uint32_t kSlotW[kPaletasLote] = {23u, 27u, 35u, 39u, 43u, 47u};

struct Info {
    std::shared_ptr<const std::vector<uint8_t>> paletas[kPaletasLote]; // as linhas de cada paleta (ate 4 KB; o resto e zero)
    uint32_t nPaletas = 0;
    float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0}; // caixa (espaco do objeto) que contem TODOS os vertices deformados
};

// o Gravador diz se o backend aceita (buffer de armazenamento sem fatias; no OpenGL 3.3 os lotes vao em blocos uniformes de
// 16 KB e as paletas nao cabem): sem ele o EE faz a formula na CPU, como antes.
inline std::atomic<bool> &aceita() { static std::atomic<bool> v{false}; return v; }

} // namespace px21skinplaca
