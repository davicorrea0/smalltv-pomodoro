#!/bin/sh
# Compila o simulador real em C++ (ui.cpp, face_*.cpp, facepack.cpp, fonts.cpp, assets.h) para WebAssembly (wasm32-wasi).
# O .wasm vai para o gh-pages (sim/), nunca para o main. Compile sempre a partir de uma tag publicada, para o site
# mostrar só o que existe numa versão; release que muda tela recompila e troca os ?v= do site.
# Requer: zig (https://ziglang.org), node e as bibliotecas Adafruit GFX + ArduinoJson instaladas pelo arduino-cli.
set -e
cd "$(dirname "$0")/../.."

ZIG=${ZIG:-$(command -v zig || true)}
if [ -z "$ZIG" ] && [ -n "$LOCALAPPDATA" ]; then
  ZIG=$(ls "$(cygpath -u "$LOCALAPPDATA")"/Microsoft/WinGet/Packages/zig.zig*/zig-*/zig.exe 2>/dev/null | head -1)
fi
[ -n "$ZIG" ] || { echo "ERRO: zig não encontrado"; exit 1; }

GFX="${GFX:-$HOME/Documents/Arduino/libraries/Adafruit_GFX_Library}"
JSON="${JSON:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}"
[ -f "$GFX/Adafruit_GFX.cpp" ] || { echo "ERRO: Adafruit_GFX.cpp não encontrado em $GFX"; exit 1; }
[ -f "$JSON/ArduinoJson.h" ] || { echo "ERRO: ArduinoJson.h não encontrado em $JSON"; exit 1; }

node assets/gerar.js >/dev/null

OUT=sim/wasm/smalltv-sim.wasm
"$ZIG" c++ -target wasm32-wasi -Oz -std=c++17 -fno-exceptions -fno-rtti -mexec-model=reactor \
  -DARDUINO=100 -DARDUINOJSON_USE_DOUBLE=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
  -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_PROGMEM=0 \
  -Isim/shim -Ismalltv-pomodoro -I"$GFX" -I"$JSON" \
  sim/wasm/sim_wasm.cpp \
  smalltv-pomodoro/ui.cpp \
  smalltv-pomodoro/face_*.cpp \
  smalltv-pomodoro/facepack.cpp \
  smalltv-pomodoro/appdata.cpp \
  smalltv-pomodoro/fonts.cpp \
  smalltv-pomodoro/lang_pack.cpp \
  smalltv-pomodoro/trig.cpp \
  smalltv-pomodoro/src/qrcodegen/qrcodegen.cpp \
  "$GFX/Adafruit_GFX.cpp" \
  -o "$OUT"

node -e '
const fs = require("fs"), zlib = require("zlib");
const b = fs.readFileSync(process.argv[1]);
const gz = zlib.gzipSync(b, { level: 9 });
const m = new WebAssembly.Module(b);
const imps = WebAssembly.Module.imports(m).map(i => `${i.module}.${i.name}`);
console.log(`wasm: ${b.length} B (${(b.length / 1024).toFixed(1)} KB), gzip ${gz.length} B (${(gz.length / 1024).toFixed(1)} KB); imports: [${imps.join(", ")}]`);
' "$OUT"

node sim/wasm/test_wasm.cjs
