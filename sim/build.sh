#!/bin/sh
# Gera assets.h, compila e roda o simulador; gera out/*.png, out/folha.png e out/assets.png.
# Requer: zig (https://ziglang.org), node e a biblioteca Adafruit GFX instalada pelo arduino-cli.
cd "$(dirname "$0")"
mkdir -p out out/tomate_anim
node ../scripts/idiomas-gerar.cjs --check --sim-inc out/lang_test.inc || { echo "ERRO: tabela de idiomas ausente, inválida ou desatualizada"; exit 1; }
# módulos: todo modulos/*.cpp precisa de #include "modulos/x.cpp" no main.cpp (compila como um arquivo só) e vice-versa
FW=../smalltv-pomodoro
for f in "$FW"/modulos/*.cpp; do
  grep -q "^#include \"modulos/$(basename "$f")\"" "$FW/main.cpp" || { echo "ERRO: modulos/$(basename "$f") não tem #include no main.cpp; o arquivo ficaria fora do firmware (acrescente a linha ao lado dos outros)"; exit 1; }
done
for m in $(sed -n 's/^#include "\(modulos\/[^"]*\.cpp\)".*/\1/p' "$FW/main.cpp"); do
  [ -f "$FW/$m" ] || { echo "ERRO: main.cpp inclui $m, mas o arquivo não existe"; exit 1; }
done
# o arduino-cli compila src/ inteira (bibliotecas embutidas são ok): .cpp solto na raiz de src/ ou cópia de módulo em src/ seria compilado em dobro
for f in "$FW"/src/*.cpp $(for g in "$FW"/modulos/*.cpp; do find "$FW/src" -name "$(basename "$g")"; done); do
  [ -f "$f" ] && { echo "ERRO: $f em src/ seria compilado em dobro pelo arduino-cli (módulos ficam em modulos/, incluídos pelo main.cpp)"; exit 1; }
done
ZIG=$(command -v zig)
if [ -z "$ZIG" ] && [ -n "$LOCALAPPDATA" ]; then  # Windows: zig instalado pelo winget fora do PATH do shell
  ZIG=$(ls "$(cygpath -u "$LOCALAPPDATA")"/Microsoft/WinGet/Packages/zig.zig*/zig-*/zig.exe 2>/dev/null | head -1)
fi
[ -z "$ZIG" ] && ! command -v g++ >/dev/null && { echo "zig (ou g++ com multilib) não encontrado"; exit 1; }
node ../assets/gerar.js || exit 1  # assets/*.txt -> smalltv-pomodoro/assets.h
# o firmware é compilado sem printf/scanf de float (compilar.sh): %f e companhia não imprimiriam nada
if grep -nE "%[-+ #0-9.]*[fFeEgG]|toFloat|atof|strtod|scanf" ../smalltv-pomodoro/*.cpp ../smalltv-pomodoro/modulos/*.cpp ../smalltv-pomodoro/*.h; then
  echo "use números inteiros ou String(x, casas) em vez de float no printf/scanf"; exit 1
fi
# o main.cpp esvazia stopWaveform/_stopPWM do core (sem PWM nem tom: o brilho é sigma-delta em hardware). Quem chamar
# analogWrite, tone ou startWaveform precisa tirar os dois stubs de lá; o link da CI também falha (símbolo duplicado)
if grep -rnE "analogWrite(Freq|Range)?[[:space:]]*\(|(^|[^_A-Za-z0-9.])(no)?[tT]one[[:space:]]*\(|startWaveform[[:space:]]*\(" ../smalltv-pomodoro --include=*.cpp --include=*.h --include=*.c | grep -v "/web\.h:"; then
  echo "PWM/tom no firmware: tire os stubs de stopWaveform/_stopPWM do main.cpp antes de usar analogWrite, tone ou startWaveform"; exit 1
fi
# ws_parse.h especializa métodos do servidor HTTP: só vale se uma única unidade de compilação (main.cpp) o instancia
if grep -lE '#include <ESP8266WebServer.h>' ../smalltv-pomodoro/*.cpp ../smalltv-pomodoro/*.h ../smalltv-pomodoro/modulos/*.cpp | grep -vE '/(app|ws_parse)\.h$'; then
  echo "só o app.h (via ws_parse.h) pode incluir ESP8266WebServer.h"; exit 1
fi
if grep -lE '#include "(\.\./)?app\.h"' ../smalltv-pomodoro/*.cpp ../smalltv-pomodoro/*.h | grep -vE '/main\.cpp$'; then
  echo "só o main.cpp (que inclui os modulos/) pode incluir o app.h: outra unidade instanciaria o servidor sem o ws_parse.h"; exit 1
fi
GFX="${GFX:-$HOME/Documents/Arduino/libraries/Adafruit_GFX_Library}"
node tint_test.cjs out/tint_test.inc || exit 1
node editor_modelos.cjs out/editor-modelos.txt || exit 1  # modelos do editor do painel, conferidos pelo simulador
node pacote_fundo_test.cjs || exit 1
for l in zh ko tr; do node ../scripts/idioma-pacote.cjs $l out/lang-$l.pack > /dev/null || exit 1; done  # pacote de idioma: telas em chinês e fuzz do leitor  # texto de pacote com quadrado de outra cor em cima do cartão
# Windows: executável Windows de 32 bits; Linux (também o build automático do GitHub): Linux de 32 bits, estático
if [ -n "$LOCALAPPDATA" ]; then TARGET=x86-windows-gnu; BIN=sim.exe; else TARGET=x86-linux-musl; BIN=sim; fi
# sem zig (Linux): o g++ de 32 bits (pacote g++-multilib), o mesmo dos testes de GIF e JPEG; com
# _FILE_OFFSET_BITS=64, senão o readdir de 32 bits falha em pastas com inode grande (WSL) e os pacotes ficam de fora
if [ -n "$ZIG" ]; then CXX="$ZIG c++ -target $TARGET"; else CXX="g++ -m32 -D_FILE_OFFSET_BITS=64"; fi
$CXX -O1 -std=c++17 -DARDUINO=100 -DARDUINOJSON_USE_DOUBLE=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_PROGMEM=0 -Ishim -I"$GFX" -I"${JSON:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}" sim.cpp ../smalltv-pomodoro/ui.cpp ../smalltv-pomodoro/lang_pack.cpp ../smalltv-pomodoro/face_*.cpp ../smalltv-pomodoro/facepack.cpp ../smalltv-pomodoro/appdata.cpp ../smalltv-pomodoro/fonts.cpp ../smalltv-pomodoro/trig.cpp ../smalltv-pomodoro/src/qrcodegen/qrcodegen.cpp "$GFX/Adafruit_GFX.cpp" -o "$BIN" || exit 1
$CXX -O1 -std=c++17 -DARDUINO=100 -DARDUINOJSON_USE_DOUBLE=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_PROGMEM=0 -Ishim -I"$GFX" -I"${JSON:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}" previa_miniapp.cpp ../smalltv-pomodoro/ui.cpp ../smalltv-pomodoro/lang_pack.cpp ../smalltv-pomodoro/face_*.cpp ../smalltv-pomodoro/facepack.cpp ../smalltv-pomodoro/appdata.cpp ../smalltv-pomodoro/fonts.cpp ../smalltv-pomodoro/trig.cpp ../smalltv-pomodoro/src/qrcodegen/qrcodegen.cpp "$GFX/Adafruit_GFX.cpp" -o "out/previa_miniapp${BIN#sim}" || exit 1
./"$BIN"; r=$?
node png.js > /dev/null
node transicao_lcd.js
node faces.js
node catalog.js || exit 1
node previas_miniapps.js --conferir || exit 1
$CXX -O1 -std=c++17 -w -Ishim brilho_test.cpp -o "out/brilho_$BIN" && "./out/brilho_$BIN" || exit 1
$CXX -O1 -std=c++17 -w sessao_rtc_test.cpp -o "out/sessao_rtc_$BIN" && "./out/sessao_rtc_$BIN" || exit 1
$CXX -O1 -std=c++17 -w -I../smalltv-pomodoro album_clock_test.cpp -o "out/album_clock_$BIN" && "./out/album_clock_$BIN" || exit 1
$CXX -O1 -std=c++17 -w crash_x_test.cpp -o "out/crash_x_$BIN" && "./out/crash_x_$BIN" || exit 1
node brilho_loop_test.cjs out/brilho_loop.cpp && $CXX -O1 -std=c++17 -w out/brilho_loop.cpp -o "out/brilho_loop_$BIN" && "./out/brilho_loop_$BIN" || exit 1
node sessoes_test.cjs out/sessoes.cpp && $CXX -O1 -std=c++17 -w out/sessoes.cpp -o "out/sessoes_$BIN" && "./out/sessoes_$BIN" || exit 1
node sessoes_lista_painel.cjs || exit 1
node painel_test.cjs || exit 1
node idioma_painel_test.cjs || exit 1
node carregador_test.cjs || exit 1
node state_cfg_test.cjs out/state_cfg.cpp && $CXX -O1 -std=c++17 -w out/state_cfg.cpp -o "out/state_cfg_$BIN" && "./out/state_cfg_$BIN" || exit 1
$CXX -O1 -std=c++17 album_shuffle_test.cpp -o "out/album_shuffle_$BIN" && "./out/album_shuffle_$BIN" || exit 1
node clima_leitura_test.cjs out/clima_leitura.cpp && $CXX -O1 -std=c++17 -w out/clima_leitura.cpp -o "out/clima_leitura_$BIN" && "./out/clima_leitura_$BIN" || exit 1
node pressao_test.cjs out/pressao.cpp && $CXX -O1 -std=c++17 -DARDUINOJSON_USE_DOUBLE=0 -I"${JSON:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}" out/pressao.cpp -o "out/pressao_$BIN" && "./out/pressao_$BIN" || exit 1
node ponte_test.cjs || exit 1
node promover_test.cjs || exit 1
node site_seo_test.cjs || exit 1
node fuso_test.cjs || exit 1
node ../web/build.js
exit $r
