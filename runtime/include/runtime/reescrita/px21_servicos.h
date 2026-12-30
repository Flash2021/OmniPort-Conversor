// PX21 V81y: o que o PC faz no lugar do PS2: controle, saves, opcoes do menu e CGs.
#pragma once
#include <cstdint>
#include "ps2_runtime.h"

// PX21 V80wv (etapa 12, parte 1): CONTROLE NATIVO. O jogo so fala com o controle por duas funcoes do EE: 0x123180 (liga) e 0x123348 (le as
// duas portas a cada quadro e monta o estado que o resto do jogo usa). As duas agora sao nossas: leem o retrato da janela (SDL) e gravam
// o estado direto, sem a biblioteca de controle do PS2 (scePad*), sem SIO2 e sem IOP. Vibracao: o jogo ja calculava os dois motores, mas
// a imitacao respondia que o controle tinha motores demais e ele desistia; agora vao para o controle do PC.
// Botoes e teclas trocaveis no settings.ini: "botao_cruz = a", "tecla_cruz = X, Space" (nomes do SDL). V80xv: e o
// unico caminho. Portavel: C++17 + px21_janela.h.
namespace px21controle {
PS2Runtime::RecompiledFunction lookup(uint32_t pc);
// teclado e controles do PC -> pacote (d[2..3] botoes ativos em 0; d[4..7] RX RY LX LY)
void lerDispositivos(int porta, uint8_t *d);
} // namespace px21controle

// PX21 V80ww (etapa 15): SAVES EM ARQUIVOS DO PC, sem cartao de memoria. Um arquivo por slot do jogo: saves/slot1.sav, slot2.sav, slot3.sav.
// O slot e SO o nome do arquivo (nada dentro dele diz o numero): renomear slot1.sav para slot2.sav muda o save de slot.
// O jogo pedia tudo por uma funcao (0x134EA8, uma vez por quadro: formatar, preparar, salvar, carregar); ela agora e nossa e le/grava os
// arquivos direto. Gravacao numa thread, em arquivo temporario trocado no fim: faltar luz no meio nao estraga o save.
// Arquivo (little-endian): "B10SAVE\0", versao 1, tamanho 8176, FNV-1a 64 dos dados, hora (s desde 1970), zeros ate 64 | 8176 bytes do jogo.
// O save antigo (pasta BASLUS-21661) e convertido na primeira abertura e a pasta vira "antigo_ps2" (nada e apagado).
// Arquivo estragado: o slot aparece vazio (os outros seguem valendo) e, se o jogador salvar nele, o estragado e guardado com outro nome.
// V80wx: e o unico caminho (a biblioteca do cartao e os modulos MCMAN/MCSERV sairam). Portavel: C++17.
namespace px21saves {
PS2Runtime::RecompiledFunction lookup(uint32_t pc);
bool gravando(); // o fechamento do jogo espera a gravacao terminar
} // namespace px21saves

// PX21 V80ri (etapa 9, parte 7): OPCOES DO PC NO MENU DE OPCOES DO PROPRIO JOGO (decisao do usuario: nada de menu sobreposto).
// Os roteiros "Ben10OptionsScreen" (menu principal e pausa do mapa) e "Ben10InGameOptionsScreen" (pausa da fase) do jogo
// (interpretador sub_00193B00; mapa no CONTINUIDADE 64.477) ganham a linha "PC Settings" antes
// de "Accept Settings":
//   - remendos de 1 byte no codigo do roteiro (conferidos antes): limite do cursor (var0E) 6 -> 7 e "Accept" passa a ser o indice 7;
//     a altura do "Accept" desce uma linha (93 -> 131). O indice 6 e a nossa linha (o roteiro nao tem acao para ele);
//   - a linha e a sub-pagina sao desenhadas pelas MESMAS funcoes de texto do jogo (ass_DisplayTextCol / ass_DisplayText, com a
//     escala e a fonte que o roteiro acabou de pôr), interceptando ass_DisplayText (0x16DEE8) quando quem desenha e o objeto do
//     Ben10OptionsScreen;
//   - X na linha abre a sub-pagina com as opcoes do px21menu (filtradas por plataforma/hardware; as de um valor so aparecem travadas);
//     cima/baixo escolhem, esquerda/direita/X mudam, triangulo volta (e grava o px21.ini). Enquanto ela esta aberta o controle nao e
//     repassado ao jogo (ps2_pad.cpp chama controle() depois da repeticao de gravacao: os testes automaticos tambem a exercitam).
// PX21_OPCOES_JOGO=0 desliga (o menu do jogo fica original). Portavel: so C++17.

namespace px21opcoesjogo {
bool ligado();
PS2Runtime::RecompiledFunction lookup(uint32_t pc); // ass_DisplayText interceptado
void informarRam(uint8_t *ram);                     // V80rz: RAM do EE (o "16:9" do jogo acompanha a proporcao desde o inicio)
void controle(uint8_t *dados, int porta = 0); /* V80zv: 0 ou 1 */                     // porta 0, dados do pad (ativo em 0); chamada na thread do jogo
} // namespace px21opcoesjogo

// PX21 V80os (etapa 7, parte 7b): PLAYER DE CG NATIVO (FFmpeg) no lugar da biblioteca Bink recompilada no EE.
// O player do jogo (CBinkPlayer: Play 0x118508, Update 0x117960, Stop 0x118760) continua o mesmo; as funcoes da API Bink que ele
// chama (mapa V80or, CONTINUIDADE 64.454) passam a ser do PC:
//   0x12BAB0 (abre o arquivo, chamado pelo Play)  -> so anota o nome do .bik (e chama a original: o jogo fecha esse arquivo depois)
//   0x1A7EA0 BinkOpen   -> abre o .bik da wad-pasta com o FFmpeg; HBINK na memoria do EE (malloc do jogo) com os campos que o
//                          jogo le (+0 largura, +4 altura, +8 quadros, +0xC quadro atual, +0x10 ultimo copiado, +0x14/+0x18 taxa,
//                          +0x1C erro de leitura, +0x20 flags, +0x28 tamanho do cabecalho)
//   0x1AA828 BinkWait   -> dorme ate a hora do quadro (no lugar da espera ativa de ate 50.000 voltas no Count) e devolve 0
//   0x1A9800 BinkDoFrame-> pega o quadro ja decodificado por uma thread propria (e solta o audio desse quadro)
//   0x1AADF0 BinkCopyToBuffer -> grava o RGBA na RAM do EE com a MESMA conta do conversor do jogo (0x1b59d0; conferida bit a bit:
//                          0 diferencas em 860.160 pixels, verificacoes_v80/V80or_bink_cor/formula.cpp)
//   0x1A9E10 BinkNextFrame, 0x1AAA70 BinkPause, 0x1AA260 BinkGoto, 0x1AA668 BinkClose
// Audio: binkaudio do FFmpeg -> 48 kHz estereo -> canal 0 do mixer do PC (mesma entrada do ADMA das CGs), quadro a quadro.
// Sem a biblioteca Bink no EE: sem leitura assincrona pelo IOP (travamentos das secoes 22/24) e sem depender do Count.
// HBINK que nao e nosso (ex.: o nome nao foi anotado) segue pela funcao original. Padrao LIGADO desde a V80rd; PX21_BINK_NATIVO=0 volta a biblioteca do jogo.
// Portavel: C++17 + FFmpeg (LGPL, biblioteca dinamica).

namespace px21binknativo {
bool ligado();
PS2Runtime::RecompiledFunction lookup(uint32_t pc);
}
