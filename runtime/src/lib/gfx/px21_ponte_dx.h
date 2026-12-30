// PX21 V80zq: DISPOSITIVO 12 AUXILIAR DO DIRECT3D 11. FSR 3.1/4, DLSS, XeSS e as geracoes de quadros so existem (ou so existem inteiros) no Direct3D 12:
// o jogo desenha no 11 e entrega as imagens, por textura compartilhada na MESMA placa, a um dispositivo 12 que amplia, gera e, com a geracao ligada,
// mostra na tela. A espera entre os dois e feita na placa (cerca compartilhada), nunca na CPU. Pede Windows 10 e placa de nivel 11_0; sem isso o 11 fica
// como sempre foi (FSR 1).
#pragma once
#if defined(_WIN32)
#include "runtime/gfx/px21_rhi.h"
#include <windows.h>
#include <memory>
#include <string>
namespace px21rhi {
enum class Partilha { Cor, Profundidade, Movimento, Saida }; // RGBA8; R32F; RG16F; RGBA8 que a ampliacao escreve
class Auxiliar12 {
public:
    virtual ~Auxiliar12() = default;
    virtual Dispositivo &disp() = 0;
    virtual ImagemId partilhar(uint32_t w, uint32_t h, Partilha p, HANDLE &alca) = 0; // quem chama fecha a alca depois de abrir
    virtual HANDLE cerca() = 0;                 // idem
    virtual void esperar(uint64_t valor) = 0;   // a fila do 12 espera o 11
    virtual void sinalizar(uint64_t valor) = 0; // manda o que esta gravado e avisa o 11
    virtual void largarTela() = 0;              // solta a tela (uma janela so pode ter uma)
};
std::unique_ptr<Auxiliar12> criarAuxiliar12(const LUID &placa, HWND janela, std::string &motivo);
}
#endif
