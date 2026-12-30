# Conversor PS2 -> PC (separado do Ben 10)
Projeto publico: tudo o que e preciso para converter e montar esta nesta pasta.

## converter/
**Comando unico:** `converter.py JOGO.iso PASTA` (ou o executavel do PS2) -> `PASTA/final` (codigo de PC, declaracoes e tabela de funcoes) e `PASTA/RELATORIO.md`
(convertidas, recusadas por motivo, pecas do sistema que faltam). Etapa pronta e pulada; `REFAZER=1` refaz. Precisa do PS2Recomp compilado (`PASTA_BUILD`).
- `disco.py`: le a ISO, acha o executavel e, se o disco trouxer, a lista de nomes (mesmo dentro dos pacotes do jogo).
- `nomes.py`: da nome as funcoes (lista do disco e base `conhecidas.json`), so quando o codigo e unico dos dois lados. `ponteiros.py`: acha as funcoes que so sao chamadas por endereco guardado e separa codigo de dados e de tabelas de desvio.
1. analisar e recompilar: PS2Recomp.
2. `limpar.py`: nome por endereco, chamada direta, salto por tabela local, volta de chamada deixa de ser entrada, diagnosticos fora. Troca tambem as contas que o PS2Recomp faz diferente do aparelho (arredondar, raiz, inverso da raiz, desvio de 64 bits, vf0) e marca as esperas girando (`esperas.py`).
- `enxertar.py`: motor igual ao de um jogo pronto -> as pecas de PC daquele jogo entram sozinhas nas funcoes identicas, com os enderecos traduzidos, e `px21_enderecos.h` sai preenchido; o que nao da fica em `ENXERTOS.txt`.
3. `passar.py`: registradores do PS2 viram variaveis. Trecho nosso que nao se traduz vira funcao a parte (`ilhas`).
4. `ligar.py`: olha o jogo inteiro; tira cargas e devolucoes, pilha -> variavel (segue a pilha pelos caminhos de verdade: `equilibra`), chamadas diretas; chamada por ponteiro lembra o ultimo destino e espera girando dorme (`px21_girando.h`). `fora.json` = fora da regra.
0. `reconhecer.py ver ELF PASTA`: diz se o motor e o mesmo, quais funcoes ja tem versao de PC e preenche `px21_enderecos.h`. `reconhecer.py aprender` guarda um jogo resolvido em `conhecidas.json`.
5. Conferir as contas: `VELHAS=PASTA/2_limpo lotes_jogo.sh PASTA/final SAIDA 60 LISTA` (compara cada funcao com a original, valores sorteados).

## sistema/
Pecas do sistema da Sony (kernel, arquivos, som, video, controle, cartao), completas. O Ben 10 usa uma versao podada. Compilam. Video `.pss` (MPEG-2) decodifica pelo FFmpeg e foi conferido fora do jogo com `testes_pss.sh` (quadros e fim iguais aos do ffmpeg); dentro de um jogo ainda nao rodou.

## runtime/ (qualquer jogo)
Mais de 200 arquivos, inclusive o runtime do PS2Recomp ja modificado. **Os unicos a mudar por jogo sao `px21_jogo.h`** (nome, executavel do disco, pasta) **e `px21_icone_janela.h`** (feito por `converter/icone_janela.py ICONE.png`).
Video (Vulkan, OpenGL, D3D11, D3D12, Metal), FSR/XeSS/MetalFX, CGs em HD, ritmo dos quadros, memoria nos 4 sistemas, fibras, janela, controles, pastas, configuracoes, opcoes (`px21_menu.cpp`), voz, som, gravar e repetir partida, medidores.
`px21_chaves.h`: na versao final as chaves de teste nao existem (PX21_FINAL=0 traz de volta). `terceiros_ffx/`: ponte para o FSR 3; o SDK da AMD e baixado a parte.

## mesmo_motor/ (jogos do motor do Ben 10: Secret Saturdays; o Alien Force usa OUTRO)
Quem organiza e desenha o quadro (`px21_renderizador.cpp`), cenario, personagens, particulas, 2D, menu de PC dentro do menu do jogo (`px21_opcoes_jogo.cpp`), saves, som do jogo.
`modelo/px21_enderecos.h` = enderecos do Ben 10. O do jogo novo sai preenchido em `PASTA/final/enderecos`; linha com FALTA = conferir a mao.
Jogo de outro motor: aproveitar daqui so como exemplo.

## instalador/ e hd/
`jogo.conf` = o que muda por jogo (nome, executavel, tamanho). Atalho, Steam (normal, Flatpak, Snap), desinstalador que pergunta antes de apagar saves. So Linux por enquanto. `exemplo_*` = como o Ben 10 le a ISO e monta o ZIP.
`hd/`: aumentar texturas, montar pacotes `.pak`, CGs a 60 quadros.

## Conferir
Refazer o jogo inteiro a partir da ISO: `jogos/ben10_protector/construir.sh` (provado em 30/12/2026: 4.813 arquivos, compila e abre).

## Provado
- Ben 10 Protector (jogo inteiro rodando) e Alien Force so na conversao (28/12/2026): 10.063 funcoes, 0 recusadas, 0 pecas faltando; contas de 360 funcoes conferidas, 0 diferenca real (6 avisos: 4 lixo na metade alta de vf31, 2 volta para endereco sorteado).

## Ainda falta
- Funcao do mesmo motor que mudou no jogo novo: passar as pecas a mao (lista em `ENXERTOS.txt`).
- Montar e abrir outro jogo: nunca foi feito.
