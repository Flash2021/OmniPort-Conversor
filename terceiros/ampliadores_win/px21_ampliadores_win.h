// PX21 V80zk: XeSS (Intel), DLSS (NVIDIA) e FSR 4 (AMD) no Vulkan do Windows, pela mesma interface do FSR 3.1 (px21_fsr31_vk.h).
// As DLLs oficiais ficam em "bibliotecas", ao lado do executavel, e sao abertas em tempo de execucao: sem elas o jogo abre igual e a opcao nao aparece.
#pragma once
#include "px21_fsr31_vk.h"
#include "px21_fg_vk.h" // V80zl
#include <vector>
namespace px21ampl {
enum class Tipo : int { FSR4 = 3, DLSS = 4, XeSS = 5 }; // os mesmos numeros de rhi::Escala e da opcao do menu
void pedirInstancia(std::vector<const char *> &ext);    // antes de vkCreateInstance
// antes de vkCreateDevice: f2 = inicio da corrente de recursos que o jogo pede (q12 e q13 fazem parte dela); t12/t13 = o que a placa tem. Devolve o inicio da corrente
void *pedirPlaca(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, std::vector<const char *> &ext, VkPhysicalDeviceFeatures2 &f2,
                VkPhysicalDeviceVulkan12Features &q12, VkPhysicalDeviceVulkan13Features &q13, const VkPhysicalDeviceVulkan12Features &t12, const VkPhysicalDeviceVulkan13Features &t13);
uint32_t aceitos(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d); // bit (1 << Tipo) = a placa roda; demora: chamar fora do quadro
std::unique_ptr<px21fg::Gerador> criarGeradorDlss(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo); // V80zl: DLSS-G (RTX 40 ou mais nova)
std::unique_ptr<px21fg::Gerador> criarGeradorFsr4(PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo); // V80zm: Radeon RX 9000 ou mais nova
std::unique_ptr<px21fsr31::Ampliador> criar(Tipo t, PFN_vkGetInstanceProcAddr gipa, VkInstance i, VkPhysicalDevice pd, VkDevice d, std::string &motivo);
}
