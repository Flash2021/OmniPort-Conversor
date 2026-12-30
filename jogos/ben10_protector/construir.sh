#!/bin/bash
# Refaz o port a partir da SUA ISO americana (SLUS-21661). Uso: construir.sh JOGO.iso PASTA   (SO_CONVERTER=1 para antes de compilar)
set -euo pipefail; A=$(cd "$(dirname "$0")" && pwd); R=$(cd "$A/../.." && pwd); ISO=$(realpath "$1"); S=$(realpath -m "$2"); mkdir -p "$S"
T=$(awk -v n="$(nproc)" '/MemAvailable/ {m=int($2/1300000); if(m<1)m=1; print (m<n)?m:n}' /proc/meminfo)
cmake -S "$R/ps2recomp" -B "$S/ferramentas" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPS2X_BUILD_TEST=OFF -DPS2X_BUILD_STUDIO=OFF -DPS2X_BUILD_RUNTIME=OFF
cmake --build "$S/ferramentas" --target ps2_recomp ps2_analyzer --parallel "$T"
[ -x "$R/converter/ferramentas/ps2_recomp" ] || bash "$R/converter/compilar_tradutor.sh" "$R/ps2recomp" "$S/ferramentas" "$R/sistema/include"
PASTA_BUILD="$S/ferramentas" PARTES="${PARTES:-3}" python3 -I "$R/converter/converter.py" "$ISO" "$S/convertido"
F="$S/convertido/final"; [ -f "$S/convertido/final/ps2_recompiled_functions.h" ]
mkdir -p "$F/enderecos/runtime/reescrita"; cp "$R/mesmo_motor/modelo/px21_enderecos.h" "$A"/px21_*.h "$F/enderecos/runtime/reescrita/"
if [ -f "$A/mudancas.mud" ] && [ ! -f "$S/convertido/.mudancas" ]; then # tres funcoes que o conversor nao resolve sozinho
    g++ -std=c++17 -O2 -w "$A/aplicar_mudancas.cpp" -o "$S/aplicar"; rm -rf "${S:?}/tres" "${S:?}/tres_final"; mkdir -p "$S/tres" "$S/tres_final"
    for f in sub_0012EEA0_0x12eea0 sub_00148178_0x148178 sub_00160D40_0x160d40; do cp "$F/$f.cpp" "$S/tres/"; done
    "$S/aplicar" "$S/tres" "$A/mudancas.mud" "$S/tres_final"; cp "$S"/tres_final/*.cpp "$F/"; touch "$S/convertido/.mudancas"; fi
echo "convertido em $F"; [ -z "${SO_CONVERTER:-}" ] || exit 0
cmake -S "$R" -B "$S/obra" -G Ninja -DJOGO="$F" -DNOME_EXE=ProtectorOfEarth -DTERCEIROS="$R/terceiros" -DCMAKE_BUILD_TYPE=Release
cmake --build "$S/obra" --target ps2EntryRunner --parallel "$T"; echo "pronto: $S/obra/ProtectorOfEarth"
