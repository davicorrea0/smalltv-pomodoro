#!/bin/sh
# Banco de testes do loader no PC (Linux/WSL, g++): envia um firmware de verdade pelo /update de mentira e confere
# o que é aceito e recusado; grava as telas em build/telas/*.ppm. Uso: sh loader/teste/teste.sh firmware.bin
set -eu
[ $# -eq 1 ] || { echo "uso: sh loader/teste/teste.sh firmware.bin"; exit 2; }
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
cd "$(dirname "$0")/.."
mkdir -p build/telas
${CXX:-g++} -std=c++17 -Wall -Werror -DLOADER_BUILD -Iteste/stub teste/loader_teste.cpp -o build/loader_teste
./build/loader_teste "$bin" build/telas
