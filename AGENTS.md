# Smalltv Pomo Desk contribution guide

For contributors and coding assistants working in this repository. If a directory has its own `AGENTS.md`, read it too. Start with a real example, follow the format already in use, and keep the PR about one change.

## Start with the right guide

| What you want to make | Read first |
| --- | --- |
| Installable clock face (`.json`, no firmware rebuild) | [Face packages and limits](docs/PACOTES.en.md), [design checklist](docs/PACOTES.en.md#design-guidelines), and a similar package in [`faces/`](faces/). |
| Animated pixel art | [Sprite sources and palettes](docs/TECHNICAL.md#asset-library), [animated sprites](docs/PACOTES.en.md#animated-sprites), and [scene animation and drawing cost (PT)](docs/PACOTES.md#animação-em-cenas). |
| Miniapp with live data | [Miniapp design and states (PT)](docs/DESIGN-MINIAPPS.md) and [package format 2](docs/PACOTES.en.md#format-2-firmware-1260). |
| Built-in face, firmware, or panel code | [Built-in face guide (PT)](docs/CRIAR_MOSTRADOR.md), [repository layout](docs/TECHNICAL.md#repository-layout), and [build and test commands](docs/TECHNICAL.md#building). |
| Experimental PXS1 scene | [Preview PR #252](https://github.com/davicorrea0/smalltv-pomodoro/pull/252). This preview uses the binary `.pxs` format, separate from the installable JSON face format. Only target it if the working branch includes the engine and its tools. |

## Art, motion and display

- Design for the actual 240 × 240 RGB565 display, not a large web mockup. Keep essential text at least 12 px from the edges, make the time readable at a glance, and check low brightness and amber night tint.
- Follow the existing package limits. For JSON faces use calm motion at up to 10 fps; avoid strobing and full-screen redraws. Give small sprites different tempos and check the worst redraw frame, not just the average. Use artwork with compatible rights and credit any remix.
- In miniapps, keep the clock visible and distinguish no data, stale data and failure from a real zero. Match the published data fields. Don't invent layer types, fonts or variables: use the examples and package reference.

## Firmware and pull requests

- On the ESP8266, redraw only what changed, avoid large buffers and per-pixel floating-point work, and keep constant tables in `PROGMEM` where the code already follows that pattern. For built-in animation loops use `uiFrameHook()` between frames so Wi-Fi can keep running.
- Edit asset and panel sources, not their generated headers by hand. Use `sim/build.sh` for previews and redraw checks; for runtime changes also use `sim/testes.sh` where supported and `./compilar.sh` to build and check firmware size. See the build guide for prerequisites.
- Include the source package or code, a simulator PNG or photo for visual changes, and a short note on what ran. For a miniapp, cover normal, missing and stale/failure states; for a face, check day/night and offline behavior. Say when you haven't tested a physical clock.
- Share a downloadable face with its JSON and image in [issue #84](https://github.com/davicorrea0/smalltv-pomodoro/issues/84), or open a small PR for code or documentation. Keep any firmware publication, OTA rollout or signing outside a contribution unless a maintainer explicitly requests it.
