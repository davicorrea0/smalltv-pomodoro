#!/usr/bin/env python3
"""
Painel local interativo de testes para cenas pxscene (PXS1 / .pxs) + SmallTV na rede.
Uso: python pesquisas/pxscene-demo/painel_teste.py [--port 8790] [--host 192.168.1.103]
"""

from __future__ import annotations

import argparse
import base64
import http.client
import ipaddress
import json
import os
import pathlib
import struct
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DEMO_DIR = pathlib.Path(__file__).resolve().parent
DEFAULT_TV = "192.168.1.103"


def valid_tv_host(host: str) -> str:
    h = (host or "").strip()
    if not h or any(c.isspace() or c in "/\\?#" for c in h):
        raise ValueError("host invalido")
    addr, _, port = h.rpartition(":")
    target = addr if _ else h
    if target.lower().endswith(".local") and len(target) <= 63:
        return h
    ip = ipaddress.IPv4Address(target)
    if not (ip.is_private or ip.is_loopback or ip.is_link_local):
        raise ValueError("apenas IP local ou .local")
    return h


def read_pxs_meta(path: pathlib.Path) -> dict | None:
    try:
        raw = path.read_bytes()
        if len(raw) < 74 or raw[:4] != b"PXS1":
            return None
        _, ver, flags, w, h, scale, fps, pal_cnt, pal_cols, n_ops, n_lay, pid, pname = struct.unpack(
            "<4sHHHHBBBBBB24s32s", raw[:74]
        )
        return {
            "file": path.name,
            "size": len(raw),
            "id": pid.split(b"\x00", 1)[0].decode("utf-8", "replace"),
            "name": pname.split(b"\x00", 1)[0].decode("utf-8", "replace"),
            "w": w,
            "h": h,
            "scale": scale,
            "fps": fps,
            "palCount": pal_cnt,
            "palColors": pal_cols or 256,
            "nOps": n_ops,
            "nLayers": n_lay,
        }
    except Exception:
        return None


def tv_get(host: str, path: str) -> tuple[int, bytes]:
    host = valid_tv_host(host)
    req = urllib.request.Request(f"http://{host}{path}", headers={"Host": host, "X-SmallTV": "1"})
    with urllib.request.urlopen(req, timeout=6) as r:
        return r.status, r.read()


def tv_post_form(host: str, path: str, form: dict) -> tuple[int, bytes]:
    host = valid_tv_host(host)
    data = urllib.parse.urlencode(form).encode("ascii")
    req = urllib.request.Request(
        f"http://{host}{path}",
        data=data,
        headers={
            "Host": host,
            "X-SmallTV": "1",
            "Content-Type": "application/x-www-form-urlencoded",
        },
    )
    with urllib.request.urlopen(req, timeout=8) as r:
        return r.status, r.read()


def tv_install(host: str, filename: str, pxs_bytes: bytes, png_bytes: bytes | None) -> tuple[int, str]:
    host = valid_tv_host(host)
    bnd = b"----PxScenePanelBoundary9c2e"
    parts = [
        b"--" + bnd + b"\r\n"
        + f'Content-Disposition: form-data; name="face"; filename="{filename}"\r\n'.encode("utf-8")
        + b"Content-Type: application/octet-stream\r\n\r\n"
        + pxs_bytes
        + b"\r\n"
    ]
    if png_bytes:
        parts.append(
            b"--" + bnd + b"\r\n"
            + b'Content-Disposition: form-data; name="preview"; filename="preview.png"\r\n'
            + b"Content-Type: image/png\r\n\r\n"
            + png_bytes
            + b"\r\n"
        )
    parts.append(b"--" + bnd + b"--\r\n")
    body = b"".join(parts)
    conn = http.client.HTTPConnection(host, 80, timeout=30)
    conn.request(
        "POST",
        "/api/faceinstall",
        body=body,
        headers={
            "Host": host,
            "X-SmallTV": "1",
            "Content-Type": "multipart/form-data; boundary=" + bnd.decode("ascii"),
            "Content-Length": str(len(body)),
        },
    )
    resp = conn.getresponse()
    txt = resp.read().decode("utf-8", "replace")
    conn.close()
    return resp.status, txt


HTML_PAGE = r"""<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8">
<title>pxscene (PXS1) — Painel de Testes &amp; SmallTV</title>
<style>
  :root { color-scheme: dark; }
  * { box-sizing: border-box; }
  body { margin:0; font-family: system-ui, -apple-system, sans-serif; background:#0b0f16; color:#e6edf3; padding:20px; }
  .wrap { max-width:1120px; margin:auto; display:grid; grid-template-columns: 520px 1fr; gap:20px; align-items:start; }
  @media (max-width: 960px) { .wrap { grid-template-columns: 1fr; } }
  .card { background:#141923; border:1px solid #283142; border-radius:16px; padding:18px; }
  .bezel { background:#0c1018; border:2px solid #2b3547; border-radius:18px; padding:16px; display:flex; flex-direction:column; align-items:center; }
  canvas { display:block; image-rendering: pixelated; border-radius:8px; background:#000; }
  h1 { font-size:19px; margin:0 0 6px; }
  h2 { font-size:14px; text-transform:uppercase; letter-spacing:.06em; color:#8fa3bf; margin:0 0 10px; }
  .sub { font-size:13px; color:#8b9bb4; margin-bottom:12px; }
  .row { display:flex; gap:8px; flex-wrap:wrap; align-items:center; margin:8px 0; }
  button { background:#1e2636; color:#e6edf3; border:1px solid #334059; border-radius:9px; padding:7px 12px; font-size:13px; cursor:pointer; }
  button:hover { border-color:#5b78a8; }
  button.on { background:#1f6feb; border-color:#388bfd; color:#fff; }
  button.accent { background:#e25544; border-color:#f06c5b; color:#fff; font-weight:600; }
  button.green { background:#238636; border-color:#2ea043; color:#fff; font-weight:600; }
  input[type=text] { background:#0d1117; border:1px solid #30363d; color:#e6edf3; border-radius:8px; padding:7px 10px; font-size:13px; width:160px; }
  .scenes { display:grid; grid-template-columns: repeat(auto-fill, minmax(195px, 1fr)); gap:10px; margin-bottom:10px; }
  .sc { background:#0f141e; border:1px solid #273145; border-radius:11px; padding:10px; cursor:pointer; text-align:left; }
  .sc.on { border-color:#388bfd; background:#152033; }
  .sc b { display:block; font-size:14px; margin-bottom:3px; }
  .sc span { font-size:12px; color:#8b9bb4; }
  .stats { font-family: ui-monospace, monospace; font-size:12px; background:#0b0f16; border:1px solid #252e3f; border-radius:10px; padding:10px; line-height:1.6; white-space:pre-wrap; }
  .chips { display:flex; flex-wrap:wrap; gap:6px; margin-top:8px; }
  .chip { background:#182030; border:1px solid #2d3950; border-radius:8px; padding:5px 10px; font-size:12px; cursor:pointer; }
  .chip.act { background:#1f6feb; border-color:#388bfd; color:#fff; }
  #toast { position:fixed; bottom:18px; right:18px; background:#1f6feb; color:#fff; padding:10px 14px; border-radius:10px; font-size:13px; display:none; box-shadow:0 8px 24px rgba(0,0,0,.45); }
  .layers { display:grid; grid-template-columns: 1fr 1fr; gap:4px 12px; font-size:12px; margin-top:8px; }
</style>
</head>
<body>
<div class="wrap">
  <div class="card bezel">
    <canvas id="tv" width="240" height="240" style="width:480px;height:480px;"></canvas>
    <div class="row" style="margin-top:14px;justify-content:center;">
      <button id="btnDay" class="on" onclick="setPal(0)">Dia</button>
      <button id="btnNight" onclick="setPal(1)">Noite</button>
      <button id="btnHud" class="on" onclick="toggleHud()">HUD Relógio</button>
      <button id="btnZoom" class="on" onclick="toggleZoom()">Zoom 2×</button>
      <label style="font-size:12px;"><input type="checkbox" id="chkPal" checked> Cycling/Pulse</label>
    </div>
    <div id="layerBox" class="layers"></div>
    <div id="sceneStats" class="stats" style="width:100%;margin-top:12px;">Carregando cena...</div>
  </div>

  <div style="display:flex;flex-direction:column;gap:16px;">
    <div class="card">
      <h1>Painel de Testes <code>pxscene</code> (<code>PXS1</code>)</h1>
      <div class="sub">Selecione uma cena gerada, inspecione cada camada ao vivo no emulador JS de scanlines e envie direto para o SmallTV.</div>
      <h2>Cenas disponíveis em <code>pesquisas/pxscene-demo/</code></h2>
      <div id="scenes" class="scenes"></div>
      <div class="row">
        <label style="font-size:13px;">Ou abrir arquivo local <code>.pxs</code>: <input id="fileIn" type="file" accept=".pxs"></label>
      </div>
    </div>

    <div class="card">
      <h2>SmallTV na Rede Local</h2>
      <div class="row">
        <label style="font-size:13px;">IP / Host:</label>
        <input id="tvHost" type="text" value="DEFAULT_HOST">
        <button onclick="refreshTv()">Atualizar estado</button>
        <button class="green" onclick="pushAndActivate()">Enviar &amp; Ativar cena atual</button>
        <button onclick="previewCurrent()">Prévia 15 s</button>
      </div>
      <div id="tvStats" class="stats" style="margin-top:10px;">Consultando relógio...</div>
      <h2 style="margin-top:14px;">Troca rápida no relógio</h2>
      <div id="tvFaces" class="chips"></div>
    </div>
  </div>
</div>
<div id="toast"></div>

<script>
let curScene = null;
let curPal = 0, showHud = true, zoom2x = true;
const layerEnabled = [];
let bin = null, dv = null, P = null, startMs = performance.now();

function toast(msg, err) {
  const el = document.getElementById('toast');
  el.textContent = msg;
  el.style.background = err ? '#b91c1c' : '#1f6feb';
  el.style.display = 'block';
  clearTimeout(el._t);
  el._t = setTimeout(() => el.style.display = 'none', 3200);
}

function setPal(i) {
  curPal = i;
  document.getElementById('btnDay').classList.toggle('on', i === 0);
  document.getElementById('btnNight').classList.toggle('on', i === 1);
}
function toggleHud() { showHud = !showHud; document.getElementById('btnHud').classList.toggle('on', showHud); }
function toggleZoom() {
  zoom2x = !zoom2x;
  const c = document.getElementById('tv');
  c.style.width = zoom2x ? '480px' : '240px';
  c.style.height = zoom2x ? '480px' : '240px';
  document.getElementById('btnZoom').classList.toggle('on', zoom2x);
}

function u8(o) { return bin[o]; }
function u16(o) { return dv.getUint16(o, true); }
function i16(o) { return dv.getInt16(o, true); }
function u32(o) { return dv.getUint32(o, true); }

function rleDecodeRow(start, width, out) {
  let q = start, x = 0;
  while (x < width) {
    const ctrl = bin[q++];
    if (ctrl < 128) {
      const c = ctrl + 1;
      for (let k = 0; k < c && x < width; k++) out[x++] = bin[q++];
    } else {
      const c = (ctrl - 128) + 2;
      const v = bin[q++];
      for (let k = 0; k < c && x < width; k++) out[x++] = v;
    }
  }
  return q;
}

function parsePxs(buf, filename) {
  bin = new Uint8Array(buf);
  dv = new DataView(bin.buffer);
  if (String.fromCharCode(...bin.slice(0, 4)) !== 'PXS1') throw new Error('Arquivo PXS1 inválido');
  const W = u16(8), H = u16(10), SCALE = u8(12), FPS = u8(13), PAL_CNT = u8(14), PAL_COLS = u8(15) || 256, N_OPS = u8(16), N_LAY = u8(17);
  const id = new TextDecoder().decode(bin.slice(18, 42)).split('\0')[0];
  const name = new TextDecoder().decode(bin.slice(42, 74)).split('\0')[0] || id;

  let p = 74;
  const palettes = [];
  for (let k = 0; k < PAL_CNT; k++) {
    const arr = new Uint16Array(PAL_COLS);
    for (let i = 0; i < PAL_COLS; i++) arr[i] = u16(p + i * 2);
    palettes.push(arr);
    p += PAL_COLS * 2;
  }
  const palOps = [];
  for (let i = 0; i < N_OPS; i++) {
    palOps.push({ op: u8(p), st: u8(p+1), cnt: u8(p+2), per: u16(p+3), param: u8(p+5) });
    p += 6;
  }
  const layers = [];
  for (let i = 0; i < N_LAY; i++) {
    layers.push({ type: u8(p), x: i16(p+1), y: i16(p+3), w: u16(p+5), h: u16(p+7), vx: i16(p+9), vy: i16(p+11), fps: u8(p+13), off: u32(p+14), len: u32(p+18) });
    p += 22;
  }
  const decoded = layers.map(L => {
    if (L.type === 0 || L.type === 1) {
      const offs = [];
      for (let y = 0; y < L.h; y++) offs.push(L.off + L.h * 2 + u16(L.off + y * 2));
      if (L.type === 1) {
        const rows = offs.map(o => { const r = new Uint8Array(L.w); rleDecodeRow(o, L.w, r); return r; });
        return { rows };
      }
      return { offs };
    } else {
      const nf = u8(L.off + 2);
      const frames = [];
      for (let f = 0; f < nf; f++) {
        const fo = L.off + u16(L.off + 3 + f * 2);
        const x0 = u8(fo), y0 = u8(fo+1), cw = u8(fo+2), ch = u8(fo+3);
        let q = fo + 4;
        const rows = [];
        for (let r = 0; r < ch; r++) {
          const row = new Uint8Array(cw);
          q = rleDecodeRow(q, cw, row);
          rows.push(row);
        }
        frames.push({ x0, y0, cw, ch, rows });
      }
      return { nf, frames };
    }
  });

  P = {
    filename, id, name, size: bin.length, W, H, SCALE, FPS, PAL_CNT, PAL_COLS,
    palettes, palOps, layers, decoded,
    lineIdx: new Uint8Array(W), tmpRow: new Uint8Array(W), active565: new Uint16Array(PAL_COLS),
    imgData: document.getElementById('tv').getContext('2d').createImageData(240, 240)
  };
  curScene = { filename, id, name, bytes: bin };
  layerEnabled.length = 0;
  const lb = document.getElementById('layerBox');
  lb.innerHTML = '';
  const typeNames = ['STATIC', 'SCROLL', 'SPRITE'];
  layers.forEach((L, idx) => {
    layerEnabled.push(true);
    const lab = document.createElement('label');
    lab.innerHTML = `<input type="checkbox" checked> L${idx} ${typeNames[L.type]} (${L.len} B)`;
    lab.querySelector('input').onchange = e => { layerEnabled[idx] = e.target.checked; };
    lb.appendChild(lab);
  });
  document.getElementById('sceneStats').textContent =
    `Cena: ${name} (${id}) — ${filename}\n` +
    `Arquivo: ${bin.length} B (${(bin.length/1024).toFixed(2)} KB) | ${W}×${H} @ ${SCALE}× → ${W*SCALE}×${H*SCALE}\n` +
    `FPS alvo: ${FPS} | Paletas: ${PAL_CNT} × ${PAL_COLS} cores RGB565 | Canais: ${N_OPS} | Camadas: ${N_LAY}`;
  startMs = performance.now();
}

function drawFrame() {
  if (P) {
    const tMs = Math.floor(performance.now() - startMs);
    const pi = Math.min(curPal, P.PAL_CNT - 1);
    const basePal = P.palettes[pi];
    P.active565.set(basePal);

    if (document.getElementById('chkPal').checked) {
      for (const op of P.palOps) {
        if (op.op === 1) {
          const sh = Math.floor(((tMs % op.per) * op.cnt) / op.per) % op.cnt;
          for (let i = 0; i < op.cnt; i++) P.active565[op.st + i] = basePal[op.st + ((i - sh + op.cnt) % op.cnt)];
        } else if (op.op === 2) {
          const ph = (tMs % op.per) / op.per;
          const wv = 0.5 - 0.5 * Math.cos(2 * Math.PI * ph);
          for (let i = 0; i < op.cnt; i++) {
            const c0 = basePal[op.st + i], c1 = basePal[op.st + Math.min(op.cnt - 1, i + 1)];
            const r0=(c0>>11)&31, g0=(c0>>5)&63, b0=c0&31, r1=(c1>>11)&31, g1=(c1>>5)&63, b1=c1&31;
            const k = wv * (op.param === 2 ? 0.85 : 0.72);
            P.active565[op.st + i] = (Math.round(r0+(r1-r0)*k)<<11)|(Math.round(g0+(g1-g0)*k)<<5)|Math.round(b0+(b1-b0)*k);
          }
        }
      }
    }
    const lut = new Uint32Array(P.PAL_COLS);
    for (let i = 0; i < P.PAL_COLS; i++) {
      const v = P.active565[i];
      const r5=(v>>11)&31, g6=(v>>5)&63, b5=v&31;
      const r=(r5<<3)|(r5>>2), g=(g6<<2)|(g6>>4), b=(b5<<3)|(b5>>2);
      lut[i] = (255<<24)|(b<<16)|(g<<8)|r;
    }
    const pix32 = new Uint32Array(P.imgData.data.buffer);
    pix32.fill(0xFF000000);
    const { W, H, SCALE, layers, decoded, lineIdx, tmpRow } = P;
    const offX = Math.max(0, Math.floor((240 - W * SCALE) / 2));
    const offY = Math.max(0, Math.floor((240 - H * SCALE) / 2));

    for (let y = 0; y < H; y++) {
      lineIdx.fill(1);
      for (let li = 0; li < layers.length; li++) {
        if (!layerEnabled[li]) continue;
        const L = layers[li], D = decoded[li];
        if (L.type === 0) {
          if (y >= L.y && y < L.y + L.h) {
            rleDecodeRow(D.offs[y - L.y], L.w, tmpRow);
            if (li === 0 && L.x === 0 && L.w === W) lineIdx.set(tmpRow);
            else for (let x = 0; x < L.w; x++) if (tmpRow[x] && L.x + x >= 0 && L.x + x < W) lineIdx[L.x + x] = tmpRow[x];
          }
        } else if (L.type === 1) {
          if (y >= L.y && y < L.y + L.h) {
            const ox = ((Math.round(tMs * L.vx / 256000) % L.w) + L.w) % L.w;
            const oy = ((Math.round(tMs * L.vy / 256000) % L.h) + L.h) % L.h;
            const ty = (y - L.y - oy + L.h) % L.h;
            const srow = D.rows[ty];
            for (let x = 0; x < W; x++) {
              const c = srow[(x - ox + L.w) % L.w];
              if (c) lineIdx[x] = c;
            }
          }
        } else {
          const fi = Math.floor(tMs * (L.fps || 10) / 1000) % D.nf;
          const fr = D.frames[fi];
          const sy0 = L.y + fr.y0;
          if (y >= sy0 && y < sy0 + fr.ch) {
            const srow = fr.rows[y - sy0];
            const sx0 = L.x + fr.x0;
            for (let x = 0; x < fr.cw; x++) if (srow[x] && sx0 + x >= 0 && sx0 + x < W) lineIdx[sx0 + x] = srow[x];
          }
        }
      }
      for (let sy = 0; sy < SCALE; sy++) {
        const yy = offY + y * SCALE + sy;
        if (yy < 0 || yy >= 240) continue;
        const rowBase = yy * 240 + offX;
        for (let x = 0; x < W; x++) {
          const col = lut[lineIdx[x]];
          for (let sx = 0; sx < SCALE; sx++) pix32[rowBase + x * SCALE + sx] = col;
        }
      }
    }
    const ctx = document.getElementById('tv').getContext('2d');
    ctx.putImageData(P.imgData, 0, 0);
    if (showHud) {
      const d = new Date();
      const hh = String(d.getHours()).padStart(2, '0'), mm = String(d.getMinutes()).padStart(2, '0');
      ctx.font = 'bold 38px system-ui, sans-serif';
      ctx.fillStyle = '#0e1826';
      for (const [ox, oy] of [[-1,0],[1,0],[0,-1],[0,1],[0,2],[1,2]]) ctx.fillText(`${hh}:${mm}`, 14+ox, 44+oy);
      ctx.fillStyle = '#ffffff';
      ctx.fillText(`${hh}:${mm}`, 14, 44);
      ctx.font = 'bold 12px system-ui, sans-serif';
      ctx.fillStyle = '#0e1826';
      for (const [ox, oy] of [[-1,0],[1,0],[0,-1],[0,1]]) ctx.fillText('QUA 02 DEZ  |  23°', 14+ox, 60+oy);
      ctx.fillStyle = '#e0f6ff';
      ctx.fillText('QUA 02 DEZ  |  23°', 14, 60);
    }
  }
  requestAnimationFrame(drawFrame);
}
requestAnimationFrame(drawFrame);

async function loadScenes() {
  const list = await (await fetch('/api/scenes')).json();
  const box = document.getElementById('scenes');
  box.innerHTML = '';
  list.forEach((s, idx) => {
    const b = document.createElement('button');
    b.className = 'sc';
    b.innerHTML = `<b>${s.name}</b><span>${s.file} · ${(s.size/1024).toFixed(1)} KB · ${s.w}×${s.h}@${s.scale}×</span>`;
    b.onclick = async () => {
      document.querySelectorAll('.sc').forEach(x => x.classList.remove('on'));
      b.classList.add('on');
      const buf = await (await fetch('/api/scene/' + encodeURIComponent(s.file))).arrayBuffer();
      parsePxs(buf, s.file);
    };
    box.appendChild(b);
    if (idx === 0) b.click();
  });
}

document.getElementById('fileIn').onchange = async e => {
  const f = e.target.files[0];
  if (!f) return;
  document.querySelectorAll('.sc').forEach(x => x.classList.remove('on'));
  parsePxs(await f.arrayBuffer(), f.name);
};

async function refreshTv() {
  const host = document.getElementById('tvHost').value.trim();
  try {
    const [st, faces] = await Promise.all([
      (await fetch('/tv/state?host=' + encodeURIComponent(host))).json(),
      (await fetch('/tv/faces?host=' + encodeURIComponent(host))).json()
    ]);
    const c = st.cfg || {}, d = st.diag || {}, fs = st.fs || {};
    document.getElementById('tvStats').textContent =
      `SmallTV v${st.ver} (${host}) | Tema: ${c.theme} | Pacote ativo: ${c.pkg || '(nativo)'}\n` +
      `Heap livre: ${st.heap} B | Maior bloco: ${st.blk} B | MinHeap: ${d.minheap} B | MinBlk: ${d.minblk} B\n` +
      `Carga (pack): ${d.pack} ms | Desenho (draw): ${d.draw} ms | Loops/s: ${d.lps} | Exceções: ${d.exc}\n` +
      `LittleFS: ${Math.round((fs.used||0)/1024)} / ${Math.round((fs.total||0)/1024)} KB`;

    const fb = document.getElementById('tvFaces');
    fb.innerHTML = '';
    let tIdx = 0;
    faces.forEach(f => {
      const chip = document.createElement('button');
      const isPkg = !!f.pkg;
      const myTheme = isPkg ? null : tIdx++;
      const active = isPkg ? (c.theme === 200 && c.pkg === f.pkg) : (c.theme === myTheme);
      chip.className = 'chip' + (active ? ' act' : '');
      chip.textContent = f.n + (isPkg ? ' (.pxs/.json)' : '');
      chip.onclick = async () => {
        await fetch('/tv/select', {
          method: 'POST',
          headers: {'Content-Type': 'application/json'},
          body: JSON.stringify(isPkg ? { host, pkg: f.pkg } : { host, theme: myTheme })
        });
        toast('Mostrador trocado para ' + f.n);
        setTimeout(refreshTv, 800);
      };
      fb.appendChild(chip);
    });
  } catch (e) {
    document.getElementById('tvStats').textContent = 'Erro ao conectar no SmallTV: ' + e;
  }
}

function bytesToB64(u8) {
  let s = '';
  for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode(...u8.subarray(i, i + 0x8000));
  return btoa(s);
}

async function pushAndActivate() {
  if (!curScene) return;
  const host = document.getElementById('tvHost').value.trim();
  const dataUrl = document.getElementById('tv').toDataURL('image/png');
  const prevB64 = dataUrl.split(',')[1];
  toast('Enviando ' + curScene.filename + ' para ' + host + '...');
  const r = await fetch('/tv/install', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({
      host,
      filename: curScene.filename,
      pxs_b64: bytesToB64(curScene.bytes),
      preview_b64: prevB64,
      activate: true
    })
  });
  const res = await r.json();
  if (!r.ok) return toast('Erro: ' + (res.error || r.status), true);
  toast('Instalado e ativo: ' + res.id);
  setTimeout(refreshTv, 1200);
}

async function previewCurrent() {
  if (!curScene) return;
  const host = document.getElementById('tvHost').value.trim();
  const r = await fetch('/tv/preview', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({ host, pkg: curScene.id })
  });
  if (r.ok) toast('Prévia de 15 s iniciada no relógio!');
  else toast('Erro ao iniciar prévia', true);
}

loadScenes();
refreshTv();
setInterval(refreshTv, 4000);
</script>
</body>
</html>
"""


class Handler(BaseHTTPRequestHandler):
    default_tv = DEFAULT_TV

    def log_message(self, fmt, *args):
        pass

    def send_json(self, code: int, obj):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def read_json(self) -> dict:
        n = int(self.headers.get("Content-Length", "0"))
        return json.loads(self.rfile.read(n).decode("utf-8"))

    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(u.query)
        if u.path == "/":
            body = HTML_PAGE.replace("DEFAULT_HOST", self.default_tv).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if u.path == "/api/scenes":
            items = []
            for p in sorted(DEMO_DIR.glob("*.pxs"), key=lambda x: x.stat().st_mtime, reverse=True):
                m = read_pxs_meta(p)
                if m:
                    items.append(m)
            self.send_json(200, items)
            return
        if u.path.startswith("/api/scene/"):
            name = os.path.basename(urllib.parse.unquote(u.path[len("/api/scene/"):]))
            target = DEMO_DIR / name
            if not name.endswith(".pxs") or not target.is_file():
                self.send_error(404)
                return
            data = target.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        if u.path in ("/tv/state", "/tv/faces"):
            host = (qs.get("host") or [self.default_tv])[0]
            try:
                st, body = tv_get(host, "/api/state" if u.path == "/tv/state" else "/api/faces")
                self.send_response(st)
                self.send_header("Content-Type", "application/json; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            except Exception as e:
                self.send_json(502, {"error": str(e)})
            return
        self.send_error(404)

    def do_POST(self):
        u = urllib.parse.urlparse(self.path)
        try:
            body = self.read_json()
            host = body.get("host", self.default_tv)
            if u.path == "/tv/install":
                pxs = base64.b64decode(body["pxs_b64"])
                png = base64.b64decode(body["preview_b64"]) if body.get("preview_b64") else None
                fn = os.path.basename(body.get("filename") or "cena.pxs")
                st, txt = tv_install(host, fn, pxs, png)
                if st != 200:
                    self.send_json(st, {"error": txt})
                    return
                res = json.loads(txt)
                if body.get("activate", True):
                    tv_post_form(host, "/api/settings", {"pkg": res["id"]})
                self.send_json(200, res)
                return
            if u.path == "/tv/select":
                form = {"pkg": body["pkg"]} if "pkg" in body else {"theme": str(body["theme"])}
                st, _ = tv_post_form(host, "/api/settings", form)
                self.send_json(st, {"ok": 1})
                return
            if u.path == "/tv/preview":
                form = {"c": "preview", "pkg": body["pkg"]} if "pkg" in body else {"c": "preview", "t": str(body.get("t", 0))}
                st, _ = tv_post_form(host, "/api/cmd", form)
                self.send_json(st, {"ok": 1})
                return
            self.send_error(404)
        except Exception as e:
            self.send_json(500, {"error": str(e)})


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8790)
    ap.add_argument("--host", default=DEFAULT_TV)
    args = ap.parse_args()
    Handler.default_tv = args.host
    srv = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print(f"Painel pxscene rodando em http://127.0.0.1:{args.port} (SmallTV padrao: {args.host})", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
