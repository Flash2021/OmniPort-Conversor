// PX21 V80zj: FSR 3.1 (ampliacao temporal da AMD, FidelityFX SDK 1.1.4, MIT) no Vulkan. So grava comandos na lista recebida; quem chama
// garante que cor, profundidade e movimento ja estao em leitura e a saida em GENERAL, e elas voltam para esses mesmos estados.
#pragma once
#include <memory>
#include <string>
#include <vulkan/vulkan_core.h>
namespace px21fsr31 {
struct Quadro {
    VkImage cor = VK_NULL_HANDLE, profundidade = VK_NULL_HANDLE, movimento = VK_NULL_HANDLE, saida = VK_NULL_HANDLE;
    VkImageView vCor = VK_NULL_HANDLE, vProfundidade = VK_NULL_HANDLE, vMovimento = VK_NULL_HANDLE, vSaida = VK_NULL_HANDLE; // V80zk: o XeSS e o DLSS pedem as vistas
    VkFormat formatoCor = VK_FORMAT_R8G8B8A8_UNORM, formatoSaida = VK_FORMAT_R8G8B8A8_UNORM;
    uint32_t w = 0, h = 0, sw = 0, sh = 0;       // imagem da cena / saida
    float tremor[2] = {0, 0};                    // deslocamento da cena em pixels (direita/baixo positivos)
    float ms = 16.7f, nitidez = 0.0f, perto = 1.0f, longe = 1000.0f, campoV = 1.0f, metros = 1.0f; bool recomecar = false;
};                                               // movimento: posicao anterior - atual, em pixels da cena
class Ampliador {
public:
    static std::unique_ptr<Ampliador> criar(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo);
    virtual ~Ampliador() = default;              // a placa precisa ter terminado
    virtual bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) = 0; // verdadeiro = ja esta neste tamanho
    virtual bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) = 0; // recria (placa parada)
    virtual bool gravar(VkCommandBuffer cb, const Quadro &q) = 0;
};
void tremor(uint32_t quadro, uint32_t w, uint32_t sw, float &x, float &y); // sequencia do proprio FSR
}
