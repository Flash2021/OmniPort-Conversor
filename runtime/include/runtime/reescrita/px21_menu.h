// PX21 V80qw (etapa 9f): OPCOES DO PC (renderizador, VSync, limite de quadros, tela larga, logica a 60). Elas entram no menu de opcoes
// DO PROPRIO JOGO (decisao do usuario, 01/12/2026: nada de menu sobreposto); aqui ficam so os valores, os textos de cada valor e a
// gravacao no px21.ini do usuario (~/.config/ben10-px21 ou %APPDATA%\ben10-px21; as outras linhas ficam como estao).
// Todas valem na hora, menos o renderizador (a API e escolhida na partida). V80rk/V80rl.
// Portavel: so C++17.
#pragma once
#include <cstdint> // V80zr

namespace px21menu {

int quantas();                 // numero de opcoes
const char *nome(int o);       // nome da opcao (UTF-8, portugues)
const char *valor(int o);      // texto do valor atual
bool reinicia(int o);          // vale so na proxima abertura
bool faltaReiniciar();         // V82a: alguma opcao escolhida so passa a valer reabrindo o jogo
bool fixa(int o);              // V80rf: so um valor nesta plataforma (ex.: renderizador no Mac/iPhone = Metal): mostra, nao muda
void mudar(int o, int passo);  // proximo (+1) / anterior (-1) valor
bool salvarOpcoes();           // grava no px21.ini do usuario
int limiteQuadros();           // valor vivo (0 = sem limite)
bool vsync();                  // V80rk: valor vivo (o renderizador troca o modo de apresentacao na hora)
bool logica60();               // V80rk: valor vivo (logica a 60 passos/s)
// V80rm: "Aspect Ratio" = Hor+ de PC (camera alarga so o horizontal; HUD na proporcao; imagem na proporcao escolhida), vale na hora
// V80xj: tamanho (pixels inteiros) que a imagem do jogo ocupa numa janela W x H; w, h = tamanho da imagem de origem. Conta unica de todas as APIs.
void tamanhoImagem(float W, float H, float w, float h, uint32_t &ow, uint32_t &oh);
// V80xj: pixels da placa por pixel do jogo (640x447 mostrados) para a opcao "Resolucao" nesta janela; nunca maior que a janela
void escalaDaTela(float W, float H, float &ex, float &ey);
const char *texturasEscolhidas(); // V80xb: subpasta de textures/ escolhida agora (troca na hora)
float proporcaoAtual();        // largura/altura da imagem do jogo agora (4/3 .. 32/9; "Auto" = a da janela)
bool telaCheia();              // V80rn: valor vivo (a janela troca entre janela e tela cheia sem borda na hora)
void informarEscalas(unsigned bits); // V80zk: o Gravador diz quais ampliadores extras a placa roda (bit 3 FSR 4, 4 DLSS, 5 XeSS)
void informarGeradores(unsigned bits); // V80zl: geracao de quadros que a placa roda (bit = valor de geracaoQuadros)
void ligarGeracao(bool temporal);     // V80zl: o Gravador diz se a ampliacao temporal esta valendo
int geracaoQuadros();          // V80zm: 0 desligada, 1 FSR 3, 2 FSR 4, 3 a 5 DLSS 2x a 4x, 6 a 8 XeSS 2x a 4x (escolha viva)
int geracaoMultiplo();         // V80zm: quadros mostrados por quadro do jogo (2 a 4), ja limitado pelo monitor
bool geracaoAtiva();           // V80zl: escolhida, aceita pela placa e com a ampliacao temporal ligada
int escalaImagem();            // V80ro: valor vivo da escala da imagem: 0 desligada, 1 FSR 1 (px21fsr1, no Gravador)
bool antialiasing();           // PX21 V80xl: suavizar as bordas da cena 3D (na hora)
int cel();                     // PX21 V80xw: cel shading vivo, em bits: personagens | cenario << 7 | efeitos << 14 | modo << 21 (0..100; 0 = desligado)
int celContorno();             // PX21 V80xw: forca do contorno (0..100)
int anisotropia();             // PX21 V80xk4: nivel vivo do filtro anisotropico (0 desligado, 1 = 4x, 2 = 8x, 3 = 16x)
float distanciaDesenho();      // PX21 V80wf: fator vivo da distancia de desenho (1 = original)
bool imagemLarga();            // proporcao > 4:3 (os pontos do motor que liam o modo 16:9 do jogo leem isto)
float fatorHud();              // (4/3)/A: no lugar do 0,75 fixo do jogo (HUD, textos, sprites)
float fatorHudInverso();       // A*3/4: no lugar do 4/3 fixo (proporcao da camera, paineis)
float proporcaoImagem(float largura, float altura); // renderizador, a cada apresentacao: informa a janela; devolve A
void informarMonitor(float largura, float altura);  // renderizador, ao abrir: proporcoes mais largas que o monitor nao aparecem
void informarMonitores(int n, const char *const *nomes); // V80yv: monitores conectados (nome curto para o menu)
int monitorPedido();           // V80yv: monitor escolhido no menu/ini (indice do SDL)
void monitorAtual(int i);      // V80yv: a janela esta agora neste monitor (arrastada)
void informarHzMonitor(int hz);  // V80ry: janela, ao abrir: frequencia do monitor (0 = desconhecida)
int hzMonitor();                 // V80ry
const char *nomeJogo(int o);   // V80ri: nome para o menu do jogo (ingles, sem acento)
const char *valorJogo(int o);  // V80ri: valor para o menu do jogo

} // namespace px21menu
