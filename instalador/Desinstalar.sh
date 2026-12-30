#!/bin/bash
# Remove o jogo, os atalhos e o que foi posto na Steam. Pergunta antes de apagar os saves.
# Sem janelas: SEM_JANELA=1 CONFIRMO=s [APAGAR_SAVES=s] ./Desinstalar.sh
D="$(dirname "$(readlink -f "$0")")"; cd "$D" || exit 1; . "$D/bibliotecas/comum.sh" || exit 1; ATALHO="$D/bibliotecas/steam_atalho"
[ -e "$D/.omniport" ] && [ -e "$D/$EXE" ] && [ "$D" != "$HOME" ] && [ "$D" != / ] || { diz erro "$(t "Esta não parece ser a pasta do jogo. Não apaguei nada." "This does not look like the game folder. Nothing was removed.")"; exit 1; }
pidof "$EXE" >/dev/null && { diz erro "$(t "Feche o jogo antes." "Close the game first.")"; exit 1; }
if [ -n "$J" ] || [ -z "$CONFIRMO" ]; then pergunta "$(t "Remover o jogo deste computador?" "Remove the game from this computer?")"$'\n\n'"$D" n || exit 1; elif [ "$CONFIRMO" != s ]; then exit 1; fi
S=${APAGAR_SAVES:-n}; [ -z "$APAGAR_SAVES" ] && { pergunta "$(t "Apagar também os SAVES e as configurações? (Não = eles ficam na pasta)" "Delete your SAVES and settings too? (No = they stay in the folder)")" n && S=s; }
if [ -s bibliotecas/steam.txt ]; then steam_estado; steam_fecha; "$ATALHO" tirar "$D/$EXE" "$D/bibliotecas/steam.txt" "$D/imagens"; [ -n "$REABRIR" ] && steam_chama; fi
F=${XDG_DATA_HOME:-$HOME/.local/share}/flatpak/overrides/com.valvesoftware.Steam; [ -f "$F" ] && grep -qF "$D" "$F" && awk -v d="$D" 'BEGIN{FS=OFS="="} $1=="filesystems"{n=split($2,x,";");s="";for(i=1;i<=n;i++)if(x[i]!=""&&x[i]!=d)s=s x[i] ";";if(s!="")print $1,s;next}{print}' "$F" > "$F.novo" && mv "$F.novo" "$F"
a=$(cat bibliotecas/atalho.txt 2>/dev/null); case $a in */$ID.desktop) rm -f "$a";; esac; rm -f "${XDG_DATA_HOME:-$HOME/.local/share}/applications/$ID.desktop"
[ "$S" = s ] && rm -rf "${D:?}/saves" "${D:?}/config"
for x in dados CGs hud gamepad languages textures cache licencas imagens bibliotecas; do rm -rf "${D:?}/$x"; done
rm -f "${D:?}/$EXE" "${D:?}/LEIA-ME.txt" "${D:?}/LICENCAS.md" "${D:?}/CREDITOS.md" "${D:?}/.omniport" "${D:?}/Desinstalar.sh"; cd /; rmdir "$D" 2>/dev/null
[ -d "$D" ] && diz ok "$(t "Pronto. Os seus saves (ou outros arquivos seus) ficaram em:" "Done. Your saves (or other files of yours) were kept in:") $D" || diz ok "$(t "Pronto, tudo removido." "Done, everything was removed.")"
