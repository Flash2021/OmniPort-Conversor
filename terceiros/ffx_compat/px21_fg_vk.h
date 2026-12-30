// PX21 V80zl: GERACAO DE QUADROS (quadro intermediario entre dois quadros do jogo). Contrato unico: quem chama nao sabe se e a da AMD (FSR 3,
// SDK 1.1.4, MIT, em qualquer placa com Vulkan) ou a da NVIDIA (DLSS-G, RTX 40 ou mais nova). So grava comandos na lista recebida; as entradas
// chegam em leitura (SHADER_READ_ONLY) e a saida em GENERAL, e voltam para os mesmos estados. Quem chama cuida do ritmo de mostrar os dois.
#pragma once
#include <memory>
#include <string>
#include <vulkan/vulkan_core.h>
namespace px21fg {
struct Quadro {
    VkImage pronta = VK_NULL_HANDLE, semHud = VK_NULL_HANDLE;  // imagem final do quadro novo; a mesma sem o HUD (nula = so a pronta). Mesmo formato
    VkImage profundidade = VK_NULL_HANDLE, movimento = VK_NULL_HANDLE, saida = VK_NULL_HANDLE; // profundidade invertida; movimento = anterior - atual em pixels da cena
    VkImageView vPronta = VK_NULL_HANDLE, vSemHud = VK_NULL_HANDLE, vProfundidade = VK_NULL_HANDLE, vMovimento = VK_NULL_HANDLE, vSaida = VK_NULL_HANDLE;
    float tremor[2] = {0, 0};                                  // o mesmo passado ao ampliador
    float ms = 16.7f, perto = 1.0f, longe = 1000.0f, campoV = 1.0f, metros = 1.0f; bool recomecar = false;
    float largura = 1.0f, paraAntes[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; // (DLSS) proporcao / (4:3); recorte deste quadro -> do anterior
    uint32_t indice = 1, total = 1;                            // V80zm: qual dos intermediarios (1..total); chamar em ordem, com as mesmas entradas
    uint64_t numero = 0;                                       // sobe de 1 em 1; pulo = recomeca
};
class Gerador {
public:
    static std::unique_ptr<Gerador> criarFsr(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo);
    virtual ~Gerador() = default;                              // a placa precisa ter terminado
    virtual uint32_t maximo() const { return 1; }              // V80zm: intermediarios por quadro que a placa faz (1 = 2x, 3 = 4x)
    virtual bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) = 0; // verdadeiro = ja esta neste tamanho
    virtual bool preparar(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, VkFormat f) = 0; // w,h = cena (profundidade/movimento); sw,sh = imagem final
    virtual bool gravar(VkCommandBuffer cb, const Quadro &q) = 0; // escreve em q.saida o quadro do MEIO entre o anterior e este
};
}
