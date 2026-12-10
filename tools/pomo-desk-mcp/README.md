# Pomo Desk MCP

Create visualizers and live miniapps for Smalltv Pomo Desk from an AI client. Give it a short description, choose a layout and sample value, and get a 240×240 layout mockup and the complete JSON package to install. You stay in control of what goes on your clock.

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

In Codex's `config.toml`:

```toml
[mcp_servers.pomo-desk]
command = "node"
args = ["/absolute/path/to/smalltv-pomodoro/tools/pomo-desk-mcp/server.mjs"]
```

If the client cannot find Node, use the absolute path to the Node executable as `command`. Node resolves the project files relative to the server script, so the working directory does not matter.

## What to ask for

> Make me a mint room-temperature miniapp called Bedroom. Bind it to `rm_temp`, show the unit as `C`, and preview it with 22. Give me the file to install and the sample body to send from Home Assistant.

1. **`list_visualizers`** lists the clock, numeric metric, gauge and text status templates.
2. **`create_visualizer`** takes a template, short title, package ID and optionally a palette and sample. Miniapps also need a unique, prefixed field name. It returns `packageJson` (save it as the given `filename`), `previewSvg` (save it as an SVG to inspect in a browser) and a sample data body if needed. The SVG shows the layout; it does not reproduce the device's fonts or tint.
3. Import the package in your Pomo Desk web panel: **Miniapps → Install miniapp from a file**, or **Clock → More faces → Install from a file** for the clock template. The generated live-data miniapps require firmware 1.26.2 or later. Use the [Home Assistant setup guide](../../docs/HOME-ASSISTANT.md) to wire up real values. A sample is never sent by the MCP.

### Guides and preflight

- **`get_guidelines`** takes an ID: `face_format` (English), `face_format_pt` (authoritative), `miniapp_design`, `native_faces`, `home_assistant`, or `firmware`.
- **`get_face_example`** returns the original gallery package for `large_clock`, `animated_campfire`, `animated_tomato`, `live_lights`, or `undefined`.
- **`validate_face_package`** takes the exact package text as `json` and an optional `filename`. It checks JSON, format, ID, UTF-8 file size, basic layer rules and sprite budgets. `valid: true` means these checks passed, not that the firmware will accept or render the face. Check remaining constraints in [the guide](../../docs/PACOTES.en.md), then use the [simulator](../../docs/TECHNICAL.md#screen-simulator) and test on the device before claiming compatibility.

PXS1 `.pxs` scenes use a separate binary format; do not treat them as JSON. This server does not build, convert or validate them.

The server is read-only: no arbitrary file reads, HTTP requests, firmware uploads, flash, or automatic publishing. The only files returned are the whitelisted project docs and examples from the checkout. The runtime uses the [official TypeScript MCP SDK](https://ts.sdk.modelcontextprotocol.io/v2/serving/stdio). The test launches the actual server and calls its tools through the official client.
