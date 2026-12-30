# Conversor de jogos de PS2 para PC

Transforma o executável de um jogo de PlayStation 2 em código C++ que compila como programa de PC. É construído sobre o [PS2Recomp](https://github.com/ran-j/PS2Recomp) e acrescenta conversão para código mais próximo do de PC, vídeo, som, controles e menus.

**Nenhum jogo acompanha.** Você precisa ter a sua própria ISO.

## Refazer o Ben 10: Protector of Earth

O primeiro jogo feito com ele é o [Ben 10: Protector of Earth - OmniPort](https://github.com/Flash2021/Ben10-ProtectorOfEarth-OmniPort). As funções do próprio jogo não são publicadas: o conversor as gera a partir da sua ISO, e o resultado é igual ao código usado no port.

Com a ISO americana (SLUS-21661), num Linux com g++, CMake, Ninja, Git e Python 3:

```
jogos/ben10_protector/construir.sh jogo.iso pasta_de_saida
```

Ele monta as ferramentas, lê a ISO (sem alterar), converte e compila. A conversão leva poucos minutos; a compilação demora bem mais e usa mais de 1 GB de memória por tarefa. O FFmpeg, o SDL2, o Vulkan e o shaderc precisam estar instalados, com os arquivos de desenvolvimento.

O resultado é só o programa. Texturas, vídeos em alta definição e línguas vêm no pacote pronto do jogo.

## Outro jogo

```
python3 converter/converter.py jogo.iso pasta
```

Sai em `pasta/final`, com um relatório do que foi convertido e do que falta. **Não espere um jogo pronto:** cada jogo ainda pede trabalho no vídeo, no som e nos menus. Até agora só o Protector of Earth foi montado e jogado.

## Pastas

| Pasta | O que é |
|---|---|
| `converter` | o conversor, com um comando único |
| `ps2recomp` | analisador e tradutor do PS2Recomp, com as nossas mudanças |
| `runtime` | o que serve a qualquer jogo: vídeo, som, janela, controles, opções |
| `sistema`, `iop` | peças do sistema do PS2 refeitas para PC |
| `mesmo_motor` | o que é do motor do Ben 10 |
| `jogos/ben10_protector` | o que é só deste jogo |
| `terceiros` | FidelityFX da AMD e cabeçalhos |
| `instalador` | instalador de Linux |

`LEIAME.md` traz as notas técnicas.

## Estado

- **Linux:** funciona. **Windows:** compilado com MinGW e testado pelo Wine.
- **macOS (Metal) e Android:** o código existe, mas nunca foi testado nesses aparelhos.

## Licença

GNU GPL versão 3 (`LICENSE`), a mesma do PS2Recomp. As peças de terceiros seguem as próprias licenças.
