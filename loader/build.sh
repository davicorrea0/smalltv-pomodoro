#!/bin/sh
# Compila o loader com o mesmo arduino-cli e o mesmo núcleo do Pomodoro (esp8266:esp8266@3.1.2), como o compilar.sh
# da raiz: build.float= (sem printf de decimais) e lwIP leve (ip=lm2n). O layout é 4M1M, o mesmo do loader que já
# passou no relógio; o firmware instalado depois usa o layout dele.
# Teto: 315.920 bytes, o tamanho do smalltv-mod-loader v2.8.2, o que sabemos que o atualizador de fábrica aceita.
set -eu
cd "$(dirname "$0")"
CLI="${ARDUINO_CLI:-arduino-cli}"
PY="${PYTHON:-python3}"
LIMITE="${LIMITE_LOADER:-315920}"
sk=build/sketch/smalltv-loader
rm -rf build/sketch build/out
mkdir -p "$sk" build/out dist
cp src/loader.cpp src/loader_font.h src/board_esp8266.h "$sk/"
printf '// O código está em loader.cpp (compilado com -DLOADER_BUILD).\n' > "$sk/smalltv-loader.ino"
"$CLI" compile --fqbn "esp8266:esp8266:generic:eesz=4M1M,ip=lm2n" --build-property "build.float=" \
  --build-property "compiler.cpp.extra_flags=-DLOADER_BUILD" \
  --build-path build/obj --output-dir build/out "$sk" > build/compilar.log 2>&1 || { cat build/compilar.log; exit 1; }
grep -E "IROM|IRAM|DATA|RODATA|BSS" build/compilar.log || true
image=build/out/smalltv-loader.ino.bin
"$PY" verify_image.py "$image" --max-bytes "$LIMITE"
cp "$image" dist/smalltv-loader.bin
cp LICENSE.smalltv-mod NOTICE README.md dist/
cp ../LICENSE dist/LICENSE.smalltv-pomodoro
cp src/loader_font.h dist/Adafruit-font-source-and-notice.h
(cd dist && sha256sum smalltv-loader.bin > SHA256SUMS.txt)
echo "loader: $(wc -c < "$image") bytes (teto $LIMITE)"
