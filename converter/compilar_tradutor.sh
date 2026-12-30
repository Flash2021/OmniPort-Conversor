#!/bin/bash
# PX21 V81x: compila o tradutor (ps2_recomp) DO CONVERSOR, com a lista completa de respostas do PC (a do jogo pronto ja foi enxugada). Sai em ferramentas/ps2_recomp
# uso: compilar_tradutor.sh PASTA_PS2RECOMP PASTA_BUILD PASTA_DA_LISTA
set -e; A=$(cd "$(dirname "$0")" && pwd); P=${1:-$A/../ps2recomp}; B=${2:-$P/build-ben10}
L=${3:-$A/../sistema/include}; [ -f "$L/ps2_call_list.h" ] || L=$A/../conversor_generico/sistema/include; [ -f "$L/ps2_call_list.h" ] || { echo "sem ps2_call_list.h"; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; mkdir -p "$T/lista" "$A/ferramentas"; cp "$L/ps2_call_list.h" "$L/ps2_runtime_calls.h" "$T/lista/"; D=$B/_deps
I="-I$T/lista -I$P/ps2xRecomp/include -I$D/elfio-src -I$D/libdwarf-src/src/lib/libdwarf -I$P/ps2xRuntime/include -I$D/fmt-src/include -I$D/toml11-src/include -I$D/rabbitizer-src/include -I$D/rabbitizer-src/tables -I$D/rabbitizer-src/tables/tables"
ls "$P"/ps2xRecomp/src/lib/*.cpp "$P/ps2xRecomp/src/runner/main.cpp" | xargs -P 4 -I{} sh -c 'nice c++ -DLIBDWARF_STATIC $0 -O1 -std=gnu++20 -c "$1" -o "$2/$(basename "$1").o"' "$I" {} "$T"
c++ "$T"/*.o -o "$A/ferramentas/ps2_recomp.novo" "$B/_deps/fmt-build/libfmt.a" "$B/_deps/libdwarf-build/src/lib/libdwarf/libdwarf.a" -lz -lzstd "$B/ps2xRecomp/librabbitizer.a"
strip "$A/ferramentas/ps2_recomp.novo"; mv "$A/ferramentas/ps2_recomp.novo" "$A/ferramentas/ps2_recomp"; ls -la "$A/ferramentas"
