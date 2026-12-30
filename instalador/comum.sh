# PX21 V81v: partes comuns do Instalar.sh e do Desinstalar.sh (portugues ou ingles, conforme o sistema)
. "$(dirname "${BASH_SOURCE[0]}")/jogo.conf" || exit 1
case "${LANGUAGE:-${LC_ALL:-${LC_MESSAGES:-$LANG}}}" in pt*) PT=1;; *) PT=;; esac
t() { [ -n "$PT" ] && printf '%s' "$1" || printf '%s' "$2"; }
J=""; [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && [ -z "$SEM_JANELA" ] && for p in kdialog zenity; do command -v $p >/dev/null && { J=$p; break; }; done
diz() { echo "$2"; case $J in kdialog) kdialog --title "$NOME" --$([ "$1" = erro ] && echo error || echo msgbox) "$2";; zenity) zenity --title="$NOME" --$([ "$1" = erro ] && echo error || echo info) --no-markup --text="$2";; esac 2>/dev/null; }
# pergunta TEXTO VALOR_SEM_JANELA(s/n)
pergunta() { case $J in kdialog) kdialog --title "$NOME" --yesno "$1" 2>/dev/null;; zenity) zenity --title="$NOME" --question --no-markup --text="$1" 2>/dev/null;; *) if [ -t 0 ] && [ -z "$SEM_JANELA" ]; then local r; read -r -p "$1 [$(t s/n y/n)] " r; case $r in [sSyY]*) return 0;; *) return 1;; esac; else [ "$2" = s ]; fi;; esac; }
# steam_fecha: 0 = fechada; 1 = a pessoa nao quer reiniciar; 2 = nao fechou. Nunca a forca
steam_estado() { eval "$("$ATALHO" estado 2>/dev/null | grep -E '^(achou|aberta|jogo|baixando)=[0-9]+$|^modos="[a-z ]*"$')"; }
steam_chama() { case " $modos " in *" normal "*) command -v steam >/dev/null && { (setsid steam "$@" >/dev/null 2>&1 &); return; };; esac; case " $modos " in *" flatpak "*) (setsid flatpak run com.valvesoftware.Steam "$@" >/dev/null 2>&1 &);; *" snap "*) (setsid snap run steam "$@" >/dev/null 2>&1 &);; esac; }
steam_fecha() {
    REABRIR=; [ "$aberta" = 1 ] || return 0; local m; m=$(t "A Steam está aberta e só lê a lista de jogos quando abre. Reiniciar a Steam agora?" "Steam is open and only reads its game list on startup. Restart Steam now?")
    [ "$baixando" = 1 ] && m="$(t "ATENÇÃO: pode haver um DOWNLOAD em andamento. Ele para e continua depois." "WARNING: a DOWNLOAD may be in progress. It will stop and resume later.")"$'\n\n'"$m"
    [ "$jogo" = 1 ] && m="$(t "ATENÇÃO: há um JOGO RODANDO pela Steam. Salve e feche o jogo antes de responder Sim." "WARNING: a GAME IS RUNNING through Steam. Save and close it before answering Yes.")"$'\n\n'"$m"
    pergunta "$m" n || return 1; steam_chama -shutdown; local i; for i in $(seq 1 120); do steam_estado; [ "$aberta" = 1 ] || { sleep 1; REABRIR=1; return 0; }; sleep 0.5; done; return 2; }
