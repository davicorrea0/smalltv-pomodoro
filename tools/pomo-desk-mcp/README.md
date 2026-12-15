# SmallTV PomoDesk MCP

Create visualizers and live miniapps for SmallTV PomoDesk from an MCP client. Give it a short description, choose a layout and sample value, and get the screen as the clock draws it, plus the complete JSON package to install. You stay in control of what goes on your clock.

## Build the preview

The preview is drawn by the firmware's own parser and renderer, compiled for your computer by the [screen simulator](../../docs/TECHNICAL.md#screen-simulator). Build it once, and again after the firmware changes. It needs Node.js, [zig](https://ziglang.org) (or a 32-bit capable g++) and the Adafruit GFX and ArduinoJson libraries listed in [Building](../../docs/TECHNICAL.md#building). From the repository root, in a POSIX shell (Git Bash on Windows):

```shell
sh sim/build.sh
git checkout -- faces/ docs/ smalltv-pomodoro/web.h
```

The second line restores files the build regenerates; run it only if you have no edits of your own in them. Without this step everything else still works, and the preview tools answer with these instructions.

## Connect it

Clone the full repository and run this from its root with Node.js 22 or newer:

```shell
npm --prefix tools/pomo-desk-mcp ci
npm --prefix tools/pomo-desk-mcp test
```

The MCP client launches the server over stdio. Add this entry in clients that accept an `mcpServers` JSON configuration. Use the absolute path to your checkout (Windows example):

```json
{
  "mcpServers": {
    "pomo-desk": {
      "command": "node",
      "args": ["C:/Projects/smalltv-pomodoro/tools/pomo-desk-mcp/server.mjs"]
    }
  }
}
```

In clients that use a TOML configuration:

```toml
[mcp_servers.pomo-desk]
command = "node"
args = ["/absolute/path/to/smalltv-pomodoro/tools/pomo-desk-mcp/server.mjs"]
```

If the client cannot find Node, use the absolute path to the Node executable as `command`. Node resolves the project files relative to the server script, so the working directory does not matter.

## Remote option: Cloudflare Workers (Streamable HTTP + WASM)

To expose `pomo-desk-mcp` over a single `https://.../mcp` URL without asking users to clone the repo or compile C++, use [`cloudflare/`](cloudflare/README.md). It compiles the real firmware renderer to `wasm32-wasi` with Zig, bundles the reference docs/examples, and runs Streamable HTTP inside Cloudflare Workers (`workerd`).

```json
{
  "mcpServers": {
    "pomo-desk": {
      "url": "https://pomo-desk-mcp.<subdomain>.workers.dev/mcp"
    }
  }
}
```

See [tools/pomo-desk-mcp/cloudflare/README.md](cloudflare/README.md) for local `wrangler dev`, deployment, and CI setup.

## Design before generating

The server advertises the authoring workflow to clients when they connect. Start with **get_authoring_brief** and select **clock_face**, **animated_scene** or **miniapp**. The result covers hierarchy, typography, safe areas, night tint, pixel art, animation and memory budgets. It links tool IDs for the project's original guides and examples (such as Bento, the Aquarium and the washing machine), plus the cases the design must pass in the firmware simulator.

**create_visualizer** builds a starter, not a gallery-ready design. Its response includes a preview, the relevant brief, examples and a review checklist. For a design of your own, edit the package JSON and call **preview_package** after each change. Use **get_guidelines** for the full package, pixel art and miniapp specifications; use **validate_face_package** as a partial preflight, not proof of visual quality. Retest a live view with a normal value, zero, no data and errors actually reported by its sender.

Before any art the server asks the client to read two things: **`animation_engine`** (how frames, motion and redraw really work, with three small recipes) and **`pixel_art`** (how to draw the sprites as rows of text). Scenes add **`full_screen_scene`**.

Two worked examples are drawn for this server, each with the script that writes it in [`showcase/`](showcase): a full-screen animated scene (`showcase_scene`) and a live miniapp with normal, thirsty, no signal and no data screens (`showcase_miniapp`, fields `pl_um` and `pl_est`).

## What to ask for

> Make me a mint room-temperature miniapp called Bedroom. Bind it to `rm_temp`, show the unit as `C`, and preview it with 22. Give me the file to install and the sample body to send from Home Assistant.

1. **`list_visualizers`** lists the clock, numeric metric, gauge and text status templates.
2. **`create_visualizer`** takes a template, short title, package ID and optionally a palette and sample. Miniapps also need a unique, prefixed field name. It returns `packageJson` (save it as the given `filename`), a PNG preview and a sample data body if needed. Miniapps show `--` and a NO DATA notice while their field is missing or expired, and keep a real zero.
3. Import the package in your SmallTV PomoDesk web panel: **Miniapps → Install miniapp from a file**, or **Clock → More faces → Install from a file** for the clock template. The generated live-data miniapps require firmware 1.26.2 or later. Use the [Home Assistant setup guide](../../docs/HOME-ASSISTANT.md) to wire up real values. A sample is never sent by the MCP.

### Preview

**`preview_package`** takes the package text as `json` and optional sample values as `data`, for example `{"rm_temp": 22}`. It returns one PNG with several 240×240 frames and a short report:

- miniapps: your sample, every field at zero, no data, each exact value the package tests for (`"when": "x.field=VALUE"`, up to four) and 23:59 at night; clock faces: day, night and no weather;
- text that falls off the screen or comes closer than 12 px to an edge, with its JSON path (`layers[2]`);
- when the firmware refuses a package, its own message and the layer path.

`"view": "animation"` shows eight moments over `seconds` (default 8) and the pixels written per frame, average and worst, next to the figures of the busiest gallery face. `"view": "sprites"` shows every sprite enlarged, or all frames of the one named in `sprite`, over the package `bg` or over a `background` color of your choice.

The firmware silently ignores some mistakes, such as an unknown color name or a number written as text, so look at the picture. Night amber tint and backlight level are not simulated.

![Gauge miniapp in four states: sample, zero, no data and night](../../docs/img/mcp/preview-states.png)

### Guides and preflight

- **`get_guidelines`** takes an ID: `face_format` (English), `face_format_pt` (authoritative), `miniapp_design`, `native_faces`, `home_assistant`, `pixel_art`, `contributing`, `firmware`, `animation_engine`, or `full_screen_scene`.
- **`get_face_example`** returns the original gallery package for `large_clock`, `animated_campfire`, `animated_tomato`, `live_lights`, `smart_plugs`, `washer`, `bento_clock`, `room_clock`, `animated_aquarium`, `living_pond`, `showcase_scene`, or `showcase_miniapp`.
- **`validate_face_package`** takes the exact package text as `json` and an optional `filename`. It checks JSON, format, ID, UTF-8 file size, layer and overlay constraints, sprite dimensions and palettes, motion timelines, text storage, and live conditions. `valid: true` means these checks passed, not that the firmware will accept or render the face. Check remaining constraints in [the guide](../../docs/PACOTES.en.md), then look at it with `preview_package` and test on the device before claiming compatibility.

PXS1 `.pxs` scenes use a separate binary format; do not treat them as JSON. This server does not build, convert or validate them.

The server is read-only: no arbitrary file reads, HTTP requests, firmware uploads, flash, or automatic publishing. The only program it starts is the preview renderer, which receives the package over standard input and writes no files. The only files returned are the whitelisted project docs and examples from the checkout. The runtime uses the [official TypeScript MCP SDK](https://ts.sdk.modelcontextprotocol.io/v2/serving/stdio). The test launches the actual server and calls its tools through the official client. The renderer tests are skipped until the preview is built.
