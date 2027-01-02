<p align="center">
  <img src="docs/logo.svg" alt="Smalltv PomoDesk" width="96" />
</p>

<h1 align="center">Smalltv Pomo Desk</h1>

<p align="center">
  <a href="https://github.com/davicorrea0/smalltv-pomodoro/actions/workflows/firmware.yml"><img src="https://github.com/davicorrea0/smalltv-pomodoro/actions/workflows/firmware.yml/badge.svg?branch=main&amp;event=push" alt="Build"></a>
  <a href="https://github.com/davicorrea0/smalltv-pomodoro/releases/latest"><img src="https://img.shields.io/github/v/release/davicorrea0/smalltv-pomodoro?label=release&amp;color=ff5a47" alt="release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue.svg" alt="GPL-3.0"></a>
  <img src="https://img.shields.io/badge/platform-ESP8266%20%7C%20SmallTV%20Ultra-informational" alt="ESP8266, SmallTV Ultra">
</p>

<p align="center">
  <a href="https://github.com/davicorrea0/smalltv-pomodoro/releases/latest"><img src="https://img.shields.io/badge/Download-ff5a47?style=for-the-badge&amp;logo=github&amp;logoColor=white" alt="Download"></a>
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/en/docs.html"><img src="https://img.shields.io/badge/Read_the_docs-161a20?style=for-the-badge&amp;logo=readthedocs&amp;logoColor=white" alt="Read the docs"></a>
</p>

**Open-source firmware for the GeekMagic SmallTV Ultra (ESP8266), and it keeps growing.** A focus timer, many animated clock faces, weather, a photo and GIF album and Home Assistant miniapps, in nine languages (including downloadable language packs), with signed updates. No account, no cloud, no cable to install. The pixel art tomato is the mascot.

<!-- GIF: rendered by the firmware simulator (same drawing code as the clock, 2x nearest neighbour). When the video of the real clock exists, replace docs/hero.gif (same name) and link the video below it. -->
<p align="center"><img src="docs/hero.gif" width="327" alt="Simulated SmallTV Ultra running Smalltv Pomo Desk, in a loop: a focus session ends and the short break starts; the World face scrolls into Flip (turning to the next minute); then the animated faces of 1.26.0: a spinning globe (Globo), a little room (Quartinho), a koi pond and two spaceship scenes"></p>

<p align="center"><sub>Rendered by the firmware simulator: the same drawing code as the clock, pixel for pixel.</sub></p>

<p align="center">
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/en/gallery.html"><img src="https://img.shields.io/badge/Browse_the_clock_faces-ff5a47?style=for-the-badge&amp;logo=probot&amp;logoColor=white" alt="Browse the clock faces"></a>
</p>

<p align="center"><sub>
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/en/docs.html#primeiros-passos">Install guide</a> ·
  <a href="https://davicorrea0.github.io/smalltv-pomodoro/en/releases.html">Releases</a> ·
  <a href="docs/README.pt.md">Em português</a>
</sub></p>

## Why

- **Easy to use, right from your browser.** No technical background or coding required. Open the panel on your phone or computer to try a clock face on the display before switching, start a focus session, or add a miniapp. Settings save as you go, and Wi-Fi and diagnostics have their own place under Settings. [See the panel on desktop and mobile](docs/PAINEL.md).
- **A focus timer that isn't your phone.** A progress ring, the end time and a tomato that reacts: focused while you work, a coffee on the break, asleep when paused, a jump when a phase ends. It keeps a year of daily sessions on the clock, and a plant grows with your streak, up to a golden tomato.
- **Installs without a cable.** You upload it from the clock's own factory web page, like a normal update. Some units need a small loader first ([details](#install)).
- **Updates you can trust.** Network updates are signed (RSA-2048) and the clock checks the whole file before it switches. If something still goes wrong, a **recovery mode with no button** (power-cycle it 3 times) lets you reflash it.
- **Many faces, one small file each.** A set comes built in, and many more are in the [online gallery](https://davicorrea0.github.io/smalltv-pomodoro/en/gallery.html) that install from the panel without updating the firmware.
- **In your language.** English, Portuguese and Spanish are built in, with French, German and Russian in beta — plus downloadable screen language packs for Chinese (中文), Korean (한국어) and Turkish (Türkçe) in beta. Days, months and messages are translated, and the screen supports accented letters. Speak another language? You're warmly invited to review translations or help add yours in [issue #152](https://github.com/davicorrea0/smalltv-pomodoro/issues/152) (or see [Contributing](#contributing)). The panel fits phones and computers, with a small [focus game](https://davicorrea0.github.io/smalltv-pomodoro/en/game.html) (streak, garden, achievements, a card of your day) and a photo/GIF album.

## Is this my device?

| Device | Chip | Works? |
|---|---|---|
| **GeekMagic SmallTV Ultra** | ESP8266 | ✅ Yes. This is the device the firmware is made and tested on. |
| GeekMagic SmallTV (original, not Ultra) | ESP8266 | ❔ Not tested. Do not flash it unless you can reflash over serial. |
| GeekMagic SmallTV Pro, other ESP32 / ESP32-C2 clocks | ESP32 | ❌ No. Different chip; do not flash it. |

Not sure? On the Ultra the factory firmware is branded *Ultra* (its web page shows a version like `Ultra-V9.0.x`), and uploading a large firmware there fails with `Not Enough Space` (the loader in step 2 handles that). [smalltv-mod's table](https://github.com/giovi321/smalltv-mod#which-one-do-i-have) has photos of each model.

## Install

You need the clock, a phone or computer on the same Wi-Fi, and a **2.4 GHz** network (the ESP8266 has no 5 GHz).

1. **Download** the latest `.bin` from [Releases](https://github.com/davicorrea0/smalltv-pomodoro/releases/latest).
2. **Upload it** on the clock's factory web page (open the IP shown on its screen) under **Firmware Upgrade**. The clock restarts by itself.
   - Got `ERROR[4]: Not Enough Space`? The factory update space varies between units. First upload the loader [`smalltv-mod-loader.bin`](https://github.com/giovi321/smalltv-mod/releases/tag/v2.8.2) (from giovi321/smalltv-mod v2.8.2), join the open network `SmallTV-Loader` and upload this firmware at `http://192.168.4.1/update`.
     - **The screen goes black with the loader, and that is normal.** The clock is on and waiting for the next step.
     - **Do not unplug it until the Pomodoro screen (the Wi-Fi QR code) appears.** The clock restarts by itself after the upload.
3. **Connect it to Wi-Fi.** If it does not join your network by itself, scan the QR code on its screen with your phone and pick your network. If it does not connect, do not unplug the clock to try again: 3 restarts in a row, each under 30 s, open [recovery mode](#if-something-goes-wrong) (safe, but confusing).
4. **Open the panel** at the IP shown on the screen (or `http://smalltv.local/`). Later updates are one tap in the panel.

> Installing formats the clock's file storage, so photos from the factory firmware are not kept. The saved Wi-Fi stays; settings start from scratch.

The [step-by-step guide](https://davicorrea0.github.io/smalltv-pomodoro/en/docs.html#primeiros-passos) has screenshots, how to find the panel and what to do if something fails.

### If something goes wrong

If the clock freezes or keeps restarting, **unplug it and plug it back in 3 times in a row, leaving it on for less than 30 seconds each time**. It opens **recovery mode**: join the `SmallTV-Recuperacao` network (the password is on the screen) and open `http://192.168.4.1` to upload a firmware, reset the settings or download your focus history. It also accepts [GeekMagic's original firmware](https://github.com/GeekMagicClock/smalltv-ultra), but that way back has not been tested on a real clock since the 1.24 memory layout: save a backup in the panel first and be ready for a serial reflash if the screen stays black. If even recovery mode does not open, see [docs/RECUPERACAO.md](docs/RECUPERACAO.md) for a serial reflash.

If the panel shows *"Could not download the panel from the website"* with *"Painel invalido"* below it (common after trying other firmwares), see [docs/PAINEL-NAO-ABRE.md](docs/PAINEL-NAO-ABRE.md).

What the screen shows during an update, and how to switch to another firmware with the SmallTV Loader: [docs/ATUALIZACAO.en.md](docs/ATUALIZACAO.en.md).

## Features

- **Pomodoro** with focus, short and long breaks, a daily goal, the activity you are doing (read, study, code, tasks, draw) and the end time on screen.
- **Focus history:** a year of daily sessions, a streak, a garden of the year, 10 achievements and a pixel art card of your day to share.
- **Animated clock faces**, some built in (Tomato, Flip, Neon, Retro LCD, Words, Forecast, World and more) and many installable ones. Pick favourites and the clock rotates between them.
- **Weather** from [Open-Meteo](https://open-meteo.com/) with no API key: a 5-day forecast, °C or °F, and a warning when rain starts within the hour (the tomato opens its umbrella).
- **Photos and GIFs.** The browser crops photos to 240×240 and uploads GIFs as they are.
- **Night brightness** that follows sunset and sunrise, or a fixed schedule.
- **Alexa**, with no account or skill: start, pause and stop the timer by voice on your local network.
- **Panel** with an optional password, backup and restore, diagnostics and test builds for whoever wants them early.

<p align="center"><img src="docs/img/painel/miniapps-desktop.png" width="640" alt="Panel on a computer, Mini apps tab"> <img src="docs/img/painel/foco-celular.png" width="180" alt="Panel on a phone, Focus tab"></p>

Every tab and card of the panel, with pictures: [docs/PAINEL.md](docs/PAINEL.md) (in Portuguese).

See every face in the [gallery](https://davicorrea0.github.io/smalltv-pomodoro/en/gallery.html), what changed in each [release](https://davicorrea0.github.io/smalltv-pomodoro/en/releases.html), and how to use it all in the [docs](https://davicorrea0.github.io/smalltv-pomodoro/en/docs.html). The full list and the technical details are in [docs/TECHNICAL.md](docs/TECHNICAL.md).

See what’s planned in the [roadmap](docs/ROADMAP.md).

## New in 1.27.0

- **Miniapp store.** Home, Music (the track playing on a Windows PC, with the cover) and AI usage, one app each, installed from the panel.
- **Your PC and your home on the clock.** An alert when Claude Code is waiting for you, and short messages from Home Assistant or a script (`POST /api/notify`).
- **Animated weather icons** in Weather, Matrix, Forecast, Forecast cards, Forecast LCD and Flip, with switches in Appearance to keep them still and to hide the focus count.
- **A Pomodoro that survives a restart.** A focus or break picks up where it was after an update or a restart.
- **Saved networks.** The clock remembers up to three other Wi-Fi networks and joins the strongest known one if the current one is missing.

## What improved in 1.26.6–1.26.10

- **Wi-Fi.** The Wi-Fi connection at startup was reworked. If the saved network is missing, the setup page stays open instead of restarting every 5 minutes, and the clock reconnects by itself when the network comes back.
- **Change Wi-Fi from the panel.** Scan and switch networks in Settings; the new one is saved only if it connects.
- **A simpler panel.** Settings are grouped and collapsed, with a clock status card (with *Copy diagnostics*), a memory map and the Wi-Fi signal, plus a new Miniapps tab.

## What improved in 1.26.2–1.26.5

- **Security.** The clock cuts off uploads that take too long. The panel warns when it has no password, and the Home Assistant key has its own limit on failed attempts. See the [security policy](SECURITY.md).
- **Weather.** If the service stops responding, the clock keeps showing the last reading for up to an hour.
- **Photos and GIFs.** They use less memory, screen colours are more accurate, and GIFs play at the speed set in the file.
- **Focus sessions and miniapps.** Create and save your own focus sessions in the panel. Miniapps can show data from Home Assistant on the clock.

## FAQ

<details>
<summary><b>Can I go back to the original firmware?</b></summary>

Recovery mode accepts any firmware, including GeekMagic's `.bin`. Your photos and focus history stay behind, so save a backup in the panel first. Since the 1.24 memory layout, this way back has not been tested on a real clock yet.

</details>
<details>
<summary><b>Does it need the internet or an account?</b></summary>

No account. With internet it gets the time, the weather (Open-Meteo) and updates from this project's website. The timer and the faces work offline once the time is set, as long as the clock stays plugged in.

</details>
<details>
<summary><b>Can I use it just as a clock, without the Pomodoro?</b></summary>

Yes. The Pomodoro screen only shows up when someone starts a focus from the panel (Focus tab), Alexa or Home Assistant; otherwise the clock stays on its faces and photos. To skip even the daily focus count, pick faces without it: Weather, Forecast, Forecast cards, Forecast LCD, Analog, Words, World and World watch, plus many in the gallery. Matrix, Flip, Neon, Retro LCD and Tomato show the day's focus count.

</details>
<details>
<summary><b>Will the photos on my clock survive the install?</b></summary>

No: installing formats the file storage. The saved Wi-Fi stays; settings start from scratch. Upload your photos again from the panel.

</details>
<details>
<summary><b>Is it safe?</b></summary>

The clock checks every update (size, CRC, full decompression and the project's signature) before it switches, and the current firmware keeps running if anything fails. Flashing any third-party firmware is still at your own risk.

</details>
<details>
<summary><b>Where do I report a problem?</b></summary>

In [Issues](https://github.com/davicorrea0/smalltv-pomodoro/issues), in English or Portuguese. The *Diagnostics* card in the panel (why it last restarted, memory, Wi-Fi signal) helps a lot.

</details>
<details>
<summary><b>How do I wipe the clock before giving it away or selling it?</b></summary>

Open [recovery mode](#if-something-goes-wrong) and tap **Erase all personal data**. It erases the saved Wi-Fi, settings and passwords, photos and GIFs, downloaded faces, alert URLs and focus history, then restarts fresh.

</details>

## Contributing

**Using an AI assistant?** Start with [`AGENTS.md`](AGENTS.md). It points to the face, pixel art, animation, miniapp and firmware guides, and explains how to test a contribution.

**Want an AI to design a screen without editing firmware?** The [Pomo Desk MCP](tools/pomo-desk-mcp/README.md) turns a description into an installable clock face or a live-data miniapp, with a preview you can review before importing it.

Bug reports, ideas and "it works on my unit" reports are welcome in [Issues](https://github.com/davicorrea0/smalltv-pomodoro/issues).

- **New face without compiling:** a small `.json` package, see [docs/PACOTES.en.md](docs/PACOTES.en.md) (Portuguese original: [PACOTES.md](docs/PACOTES.md)) and the [`faces/`](faces) folder. Design and sharing guidelines: [docs/PACOTES.en.md#design-guidelines](docs/PACOTES.en.md#design-guidelines).
- **Built-in face or code:** the [simulator](docs/TECHNICAL.md#screen-simulator) renders every screen on your PC without flashing; how to build and test is in [docs/TECHNICAL.md](docs/TECHNICAL.md#building).
- **Pixel art:** each sprite is a text file in [`assets/`](assets) ([how](docs/TECHNICAL.md#asset-library)).
- **Translations (all languages welcome!).** We already ship English, Portuguese, Spanish, French, German, Russian, plus downloadable packs for Chinese (中文), Korean (한국어) and Turkish (Türkçe) — and we want to reach even more! Native speakers of any language are invited to review existing translations or help add a new language and screen pack (`scripts/idiomas/` and `web/i18n*.json`) in [issue #152](https://github.com/davicorrea0/smalltv-pomodoro/issues/152) or with a pull request.
- **Security issues:** report them privately, see [SECURITY.md](SECURITY.md).

Small pull requests, one topic each, are easiest to review. Every firmware change runs the simulator and the build on GitHub Actions.

⭐ If you like it, a star helps other owners of this clock find the project.

## Credits

<details>
<summary>Fonts, libraries and ideas this firmware builds on</summary>

- Pinout: [ESPHome devices: GeekMagic Ultra](https://devices.esphome.io/devices/geekmagic-ultra/)
- Panel colour order and the loader for the space error: [giovi321/smalltv-mod](https://github.com/giovi321/smalltv-mod)
- Ideas for recovery mode, update checks, backup and flash savings: [michaeldale/smartclock-oss](https://github.com/michaeldale/smartclock-oss) (reimplemented; no code copied)
- Animated weather icons in the Forecast face list (redrawing only the icon column, off-screen): idea and parts of the code from [FPV-dB/WeatherClock](https://github.com/FPV-dB/WeatherClock) (GPL-3.0), a fork of this project; the 24 x 24 pixel art icons are our own
- LCD face digits: [DSEG7 Classic](https://github.com/keshikan/DSEG) (keshikan, SIL Open Font License 1.1, see `licenses/DSEG-LICENSE.txt`); the segment outlines were extracted from the font and are drawn as polygons
- Flip face digits: [Bebas Neue](https://github.com/dharmatype/Bebas-Neue) (Dharma Type, SIL Open Font License 1.1, see `licenses/BebasNeue-OFL.txt`), also converted to polygons
- `outfit` and `righteous` package fonts: [Outfit](https://github.com/Outfitio/Outfit-Fonts) (The Outfit Project Authors) and [Righteous](https://fonts.google.com/specimen/Righteous) (Astigmatic), SIL Open Font License 1.1, see `licenses/`; digit outlines generated by `sim/fontgen.js`
- Chinese, Japanese and Korean labels in the example faces in `docs/idiomas/`: [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) 12px, release 2026.11.10 (TakWolf, with glyphs from Ark Pixel Font and Cubic 11; SIL Open Font License 1.1, see `licenses/FusionPixel-OFL.txt`; Korean hangul from [Galmuri](https://github.com/quiple/galmuri) by Lee Minseo, SIL Open Font License 1.1, see `licenses/Galmuri-OFL.txt`), drawn as sprites by `sim/texto_sprite.py`
- [uzlib](https://github.com/pfalcon/uzlib) (Paul Sokolovsky, zlib license, see `licenses/uzlib-LICENSE.txt`), the decompressor from the ESP8266 core, used to check compressed updates
- [JPEGDEC](https://github.com/bitbank2/JPEGDEC) 1.8.4 (BitBank Software, Apache License 2.0, see `licenses/JPEGDEC-LICENSE.txt`), included in `smalltv-pomodoro/src/JPEGDEC` with changes: its color and range lookup tables (7.7 KB) are computed at the start of each decode and freed at the end instead of living in RAM all the time, hardening against corrupt files (marked `SmallTV` in the code), and the modes the clock does not use were removed (RGB8888, 8-bit gray and dithered output, EXIF thumbnail, `openFLASH`)
- [AnimatedGIF-LowMem](https://github.com/davicorrea0/AnimatedGIF-LowMem) (our low-RAM fork of BitBank Software's [AnimatedGIF](https://github.com/bitbank2/AnimatedGIF), Apache License 2.0, see `licenses/AnimatedGIF-LICENSE.txt`), already used here in `smalltv-pomodoro/src/AnimatedGIF` with `GIF_PROFILE_TRANSIENT`, integrated sequential/LZW bounds hardening, word-sized bit reader and leaner code with fewer abstractions; `gif.inl` is named `gif_inl.h` for Arduino builds. This firmware uses RAW scanline callbacks, without Turbo or a framebuffer.
- `sinf`/`cosf` in `smalltv-pomodoro/trig.cpp`: fdlibm (Sun Microsystems, as converted to float in newlib; see `licenses/fdlibm-LICENSE.txt`), with the same results as the toolchain's math library up to 2^7·π/2 rad (every angle the clock uses), but without its 1 KB of RAM tables
- Libraries: Adafruit GFX and ST7789, ArduinoJson

</details>

GeekMagic and SmallTV are trademarks of their owners. This is an independent project, not affiliated with GeekMagic.

## License

[GNU GPL v3](LICENSE) (GPL-3.0-or-later): you can use, study, change and share the code, the pixel art and the clock faces. If you distribute a modified version, or a firmware built from it, it must also be released under the GPL with its source code.

Third-party parts keep their own licenses (copies in [`licenses/`](licenses)):

- The digit outlines derived from DSEG7, Bebas Neue, Outfit and Righteous (in `smalltv-pomodoro/fonts.cpp` and the faces that use them) remain under the SIL Open Font License 1.1.
- The Chinese, Japanese and Korean glyph bitmaps in the example faces in `docs/idiomas/`, drawn from Fusion Pixel Font and Galmuri, remain under the SIL Open Font License 1.1.
- uzlib (`smalltv-pomodoro/src/uzlib/`) is under the zlib license.
- QR generation uses [Project Nayuki's QR Code generator 1.8.0](https://github.com/nayuki/QR-Code-generator/tree/v1.8.0/c), under the MIT license (`licenses/qrcodegen-MIT.txt`).
- JPEGDEC (`smalltv-pomodoro/src/JPEGDEC/`) is under the Apache License 2.0.
- AnimatedGIF (`smalltv-pomodoro/src/AnimatedGIF/`, from our `davicorrea0/AnimatedGIF-LowMem` fork) is under the Apache License 2.0. Security limits are also documented in `docs/GIF-SECURITY.md`.
