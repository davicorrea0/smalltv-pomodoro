#!/bin/sh
set -eu
cd "$(dirname "$0")"
"${PIO:-pio}" run -e smalltv_loader
image=.pio/build/smalltv_loader/firmware.bin
# Build regression guard only, not a claim about space in all factory versions.
python3 verify_image.py "$image" --max-bytes 327680
mkdir -p dist
cp "$image" dist/pomo-desk-ultra-loader-experimental.bin
cp LICENSE.smalltv-mod NOTICE README.md dist/
cp ../LICENSE dist/LICENSE.pomo-desk
cp src/loader_font.h dist/Adafruit-font-source-and-notice.h
(cd dist && sha256sum pomo-desk-ultra-loader-experimental.bin > SHA256SUMS.txt)
