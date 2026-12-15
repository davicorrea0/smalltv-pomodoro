# Remote Pomo Desk MCP on Cloudflare Workers

Streamable HTTP MCP endpoint backed by the real C++ firmware renderer compiled to WebAssembly (`wasm32-wasi` via Zig).

Once deployed, clients connect using a single URL (`https://<your-worker>.workers.dev/mcp`) with zero local cloning, C++ toolchains, or Node setup required by end users.

## Endpoints

- `GET /` and `GET /health` -> JSON metadata & tool list (`200`)
- `POST /mcp` (and `GET` / `DELETE` / `OPTIONS /mcp`) -> MCP Streamable HTTP endpoint

## Prerequisites for building & deploying

- Node.js `>= 22`
- [Zig](https://ziglang.org/) (`0.14+` or `0.17` via WinGet / Homebrew)
- `Adafruit_GFX_Library` and `ArduinoJson` under `~/Documents/Arduino/libraries/` (or override `GFX=...` and `JSON=...`)

## Local build, test & `workerd` check

```sh
npm --prefix tools/pomo-desk-mcp ci
npm --prefix tools/pomo-desk-mcp/cloudflare ci
npm --prefix tools/pomo-desk-mcp/cloudflare run build
npm --prefix tools/pomo-desk-mcp/cloudflare test
npm --prefix tools/pomo-desk-mcp/cloudflare run dev
```

When running `npm run dev`, Wrangler starts Cloudflare's local `workerd` runtime at `http://127.0.0.1:8787/mcp`.

## Deploy to Cloudflare Workers Free Tier

1. Authenticate Wrangler once:

```sh
npx --prefix tools/pomo-desk-mcp/cloudflare wrangler login
```

2. Build WASM, verify tests, and deploy:

```sh
npm --prefix tools/pomo-desk-mcp/cloudflare run deploy
```

Wrangler prints your live URL, e.g. `https://pomo-desk-mcp.<subdomain>.workers.dev/mcp`.

### Client snippet (remote URL)

For MCP clients supporting HTTP URLs (Claude, Cursor, Antigravity, VS Code):

```json
{
  "mcpServers": {
    "pomo-desk": {
      "url": "https://pomo-desk-mcp.<subdomain>.workers.dev/mcp"
    }
  }
}
```

## CI Auto-Deploy (`.github/workflows/deploy-mcp-worker.yml`)

Add repository secret `CLOUDFLARE_API_TOKEN` (Workers Scripts: Edit) and optional variable/secret `CLOUDFLARE_ACCOUNT_ID`. Pushing changes under `tools/pomo-desk-mcp/**`, `faces/**`, `docs/**`, or `smalltv-pomodoro/**` compiles the `.wasm`, runs both Node and Cloudflare tests, and deploys automatically.
