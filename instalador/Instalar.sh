#!/bin/bash
# Instala o jogo com a sua ISO americana original. Se parar no meio, abra de novo: ele continua.
# Sem janelas: SEM_JANELA=1 PASTA=/destino [ATALHO_JOGO=s|n] [STEAM=s|n] ./Instalar.sh jogo.iso
A="$(dirname "$(readlink -f "$0")")"; cd "$A" || exit 1; . "$A/bibliotecas/comum.sh" || exit 1
ATALHO="$A/bibliotecas/steam_atalho"; chmod +x bibliotecas/extrair_iso bibliotecas/pacotes "$ATALHO" 2>/dev/null
falha() { diz erro "$(echo "$1" | grep ERRO | sed 's/^ERRO: //')"; exit 1; }
[ -e jogo.dat ] || { diz erro "$(t "Falta o arquivo jogo.dat. Extraia o ZIP inteiro antes de abrir o instalador." "jogo.dat is missing. Extract the whole ZIP before opening the installer.")"; exit 1; }
[ "$(id -u)" = 0 ] && { diz erro "$(t "Não abra como administrador (root)." "Do not run as root.")"; exit 1; }
# 1) a ISO
ISO=$1; [ -z "$ISO" ] && ISO=$(find . -maxdepth 1 -iname '*.iso' | head -n 1)
if [ -z "$ISO" ]; then q=$(t "Escolha a $ISO_PT" "Choose your $ISO_EN"); case $J in kdialog) ISO=$(kdialog --title "$q" --getopenfilename "$HOME" "*.iso *.ISO|ISO" 2>/dev/null);; zenity) ISO=$(zenity --title="$q" --file-selection --file-filter="ISO | *.iso *.ISO" 2>/dev/null);; *) diz erro "$(t "Coloque a ISO do jogo nesta pasta e abra de novo." "Put the game ISO in this folder and open again.")"; exit 1;; esac; [ -z "$ISO" ] && exit 1; fi
ISO=$(readlink -f "$ISO"); [ -f "$ISO" ] || { diz erro "$(t "Não achei a ISO." "ISO not found.")"; exit 1; }
# 2) a pasta (ja preenchida com a padrao)
D=${PASTA:-$HOME/Games/$PADRAO}; if [ -z "$PASTA" ]; then q=$(t "Onde instalar o jogo? ($((ESPACO_MB/1000)),$((ESPACO_MB%1000/100)) GB)" "Where to install the game? ($((ESPACO_MB/1000)).$((ESPACO_MB%1000/100)) GB)"); case $J in kdialog) D=$(kdialog --title "$NOME" --inputbox "$q" "$D" 2>/dev/null) || exit 1;; zenity) D=$(zenity --title="$NOME" --entry --text="$q" --entry-text="$D" --width=600 2>/dev/null) || exit 1;; esac; fi
case $D in "~"*) D=$HOME${D#\~};; /*) ;; *) diz erro "$(t "Escreva o caminho completo da pasta." "Type the full path of the folder.")"; exit 1;; esac
D=${D%/}; case $D in *[\"\\\$\`]*|*$'\n'*|"") diz erro "$(t "Esse nome de pasta tem um caractere que não dá para usar." "That folder name has a character that cannot be used.")"; exit 1;; esac
[ -d "$D" ] && [ ! -e "$D/.omniport" ] && [ -n "$(ls -A "$D" 2>/dev/null)" ] && D="$D/$PADRAO" # pasta com outras coisas: cria uma dentro
mkdir -p "$D" 2>/dev/null && [ -w "$D" ] || { diz erro "$(t "Não consigo gravar nessa pasta." "Cannot write to that folder.")"; exit 1; }
D=$(readlink -f "$D"); [ "$D" = "$A" ] && { diz erro "$(t "Escolha uma pasta diferente da do instalador." "Choose a folder other than the installer's.")"; exit 1; }
if [ ! -e "$D/$EXE" ] && [ "$(df -Pm "$D" | awk 'NR==2 {print $4}')" -lt "$ESPACO_MB" ]; then diz erro "$(t "Falta espaço: são precisos $ESPACO_MB MB livres." "Not enough space: $ESPACO_MB MB are needed.")"; exit 1; fi
QA=${ATALHO_JOGO:-s}; [ -z "$ATALHO_JOGO" ] && [ -n "$J" ] && { pergunta "$(t "Criar um atalho na área de trabalho?" "Create a desktop shortcut?")" s && QA=s || QA=n; }
steam_estado; QS=n; [ "${achou:-0}" -gt 0 ] && { if [ -n "$STEAM" ]; then QS=$STEAM; else pergunta "$(t "Adicionar o jogo à sua Steam, com as imagens?" "Add the game to your Steam library, with artwork?")" n && QS=s; fi; }
[ -n "$J" ] && command -v notify-send >/dev/null && notify-send "$NOME" "$(t "Instalando. Aguarde a mensagem de pronto." "Installing. Wait for the finished message.")" 2>/dev/null
# 3) o jogo
: > "$D/.omniport"; exec 3>&1
echo "$(t "[1 de 2] Copiando os dados da ISO" "[1 of 2] Copying data from the ISO")"; E=$(bibliotecas/extrair_iso "$ISO" "$D" 2>&1 >&3) || falha "$E"
echo "$(t "[2 de 2] Preparando o jogo, as CGs e as texturas" "[2 of 2] Preparing game, movies and textures")"; E=$(bibliotecas/pacotes abrir jogo.dat "$D" 2>&1 >&3) || falha "$E"
rm -f "${D:?}"/CGs/*.bik "${D:?}"/CGs/*.BIK # as CGs originais ja viraram o cgs.pak
mkdir -p "$D/config" "$D/saves" "$D/cache"; cp -r licencas LEIA-ME.txt LICENCAS.md CREDITOS.md Desinstalar.sh "$D/"; cp bibliotecas/comum.sh bibliotecas/jogo.conf bibliotecas/steam_atalho "$D/bibliotecas/"; cp -r imagens "$D/"; chmod +x "$D/Desinstalar.sh" "$D/$EXE" "$D/bibliotecas/steam_atalho"
# 4) atalhos
M="${XDG_DATA_HOME:-$HOME/.local/share}/applications"; mkdir -p "$M"; desktop() { printf '[Desktop Entry]\nType=Application\nName=%s\nExec="%s"\nPath=%s\nIcon=%s\nCategories=Game;\nTerminal=false\n' "$NOME" "${D//%/%%}/$EXE" "$D" "$D/imagens/icone.png"; }
desktop > "$M/$ID.desktop"
if [ "$QA" = s ]; then T=$(xdg-user-dir DESKTOP 2>/dev/null); if [ -d "$T" ] && [ "$T" != "$HOME" ]; then desktop > "$T/$ID.desktop"; chmod +x "$T/$ID.desktop"; gio set "$T/$ID.desktop" metadata::trusted true 2>/dev/null; echo "$T/$ID.desktop" > "$D/bibliotecas/atalho.txt"; fi; fi
FIM=""; if [ "$QS" = s ]; then steam_fecha; r=$?
    case " $modos " in *" flatpak "*) flatpak override --user --filesystem="$D" com.valvesoftware.Steam 2>/dev/null;; esac # a Steam em Flatpak so abre o que esta em pasta liberada
    if "$D/bibliotecas/steam_atalho" por "$NOME" "$D/$EXE" "$D" "$D/imagens/icone.png" "$D/imagens" "$D/bibliotecas/steam.txt"; then [ $r = 0 ] || FIM=$'\n\n'"$(t "Ele aparece na Steam quando você fechar e abrir a Steam (Steam > Sair)." "It shows up after you exit and reopen Steam (Steam > Exit).")"; else FIM=$'\n\n'"$(t "Não consegui adicionar à Steam. O resto está pronto." "Could not add it to Steam. Everything else is ready.")"; fi
    [ -n "$REABRIR" ] && steam_chama; fi
diz ok "$(t "Pronto! Abra pelo atalho ou pelo menu do sistema. A ISO e esta pasta do instalador não são mais necessárias." "Done! Open it from the shortcut or the system menu. The ISO and this installer folder are no longer needed.")$FIM"
