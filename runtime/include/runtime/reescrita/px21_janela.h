// PX21 V80ps (etapa 9c): CAMADA DA JANELA. A janela, a imagem na tela, o teclado, os controles e as fotos passam por aqui, com
// dois motores: o raylib (como antes; padrao ate a conferencia) e o SDL2 (PX21_JANELA=sdl; vira o padrao depois de conferido e o
// raylib sai). O SDL e a base da janela propria da etapa 9 (contexto OpenGL e superficie Vulkan) e do controle nativo da etapa 12.
// No SDL: vsync de verdade no lugar da espera ativa do raylib (SetTargetFPS: ~2% do fio principal em glfwGetTime); a imagem e um
// retangulo desenhado com um shader proprio (OpenGL 3.3 core); o teclado e os controles sao lidos pela thread da janela num
// RETRATO atomico (a thread do jogo, que le o controle do PS2, nunca chama o SDL). Codigos de tecla/botao/eixo: os do raylib (os
// mesmos usados hoje em Pad.cpp/ps2_pad.cpp), traduzidos para o SDL aqui.
// Portavel: o SDL2 existe em Linux, Windows, macOS e Android; sem ele (PX21_TEM_SDL2 ausente) so o raylib.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace px21janela {

bool iniciar(int largura, int altura, const char *titulo); // cria a janela para a API escolhida (V80qk: so SDL2)
bool pronta();
void fechar();
void pedirFechar();                // V80zzj: opcao "Sair" dos menus: o mesmo caminho do botao de fechar (espera o salvamento)
bool deveFechar();                  // botao de fechar / Alt+F4

// entrada (codigos do raylib). Thread-safe: leem o retrato da ultima atualizacao da janela.
bool tecla(int codigoRaylib);
bool teclaApertada(int codigoRaylib); // borda de subida desde a atualizacao anterior
bool controle(int indice);
bool botao(int indice, int botaoRaylib);
float eixo(int indice, int eixoRaylib);
// PX21 V80wv (etapa 12): codigos do SDL, com os nomes dele ("Space", "Left Shift"; "a", "dpup", "lefttrigger"). -1 = desconhecido
int codigoTecla(const char *nome);
int codigoBotao(const char *nome);
bool teclaNativa(int codigo);
bool botaoNativo(int indice, int codigo);
// PX21 V80xa (etapa 12): MARCA do controle em uso, para os icones do jogo. Reconhecida pelo que o controle informa (fabricante, modelo,
// nome); vale a do ultimo aparelho usado e muda na hora. Sem opcao manual no jogo. Generico = os botoes de PS2 do proprio jogo.
enum class Marca : uint8_t { Generico, PS4, PS5, Xbox360, Xbox, Nintendo, EasySMX, OitoBitDo, Teclado, OitoBitDo2C /* V80zu: letras no lugar do Xbox (A embaixo) */, Quantas };
const char *nomeMarca(Marca m);      // tambem e o nome do pacote: gamepad/<nome>.pak e gamepad/<nome>/*.png
Marca marcaControle();               // ultimo controle usado (Generico = nenhum ligado)
void segurarIcones(bool sim);         // V80xr: aviso de controle desconectado na tela: ficam os icones do ultimo controle 1
bool tomarMudanca2();               // V80zza: a porta 2 ficou vazia porque o controle dela passou a ser o 1 (nao e queda: sem aviso)
bool temControle2();                 // V80xu: ha um controle no slot 2
void telaDoControle2(bool sim);      // V80xu: a tela de botoes aberta e a do controle 2 (so o desenho do controle muda de marca)
bool vendoControle2();
void avisoControle2(bool sim); // V80zzc: o aviso "controle 2 desconectado" esta na tela
bool avisandoControle2();
Marca marcaControle2();
bool tecladoEmUso();                 // o ultimo toque foi no teclado (ou nao ha controle)
// motores do controle (forte 0..255, leve ligado ou nao). Da thread do jogo; vale por 1/4 s: se o jogo parar de chamar, ela para
void vibrar(int indice, uint8_t forte, bool leve);

// PX21 V80pu (etapa 9d, fase 2): MODO VULKAN da janela SDL (PX21_GFX_API=vulkan com PX21_JANELA=sdl): a janela e criada com
// SDL_WINDOW_VULKAN e sem contexto OpenGL; quem apresenta e o renderizador Vulkan (swapchain na thread dele). Tipos neutros (sem
// vulkan.h aqui): instancia = VkInstance, superficie = VkSurfaceKHR (64 bits).
bool modoVulkan();                                         // a janela foi (ou sera) criada para o Vulkan
void *vistaMetalV80zs();                                   // V80zs: vista Metal da janela (Mac/iPhone; nulo nos outros)
void *janelaSdlV80qc();                                    // a janela SDL (backend OpenGL da px21rhi cria o proprio contexto)
bool extensoesVulkan(std::vector<const char *> &out);       // extensoes de instancia que a janela exige
bool criarSuperficieVulkan(void *instancia, uint64_t &superficie);
void tamanhoVulkan(int &w, int &h);                         // area de desenho em pixels (para a swapchain)
void tamanhoPixels(int &w, int &h);                         // V80ro: area de desenho em pixels em qualquer API (FSR 1 no Gravador)
void eventos();                                             // processa eventos/entrada (no modo Vulkan nao ha apresentar() da janela)

} // namespace px21janela
