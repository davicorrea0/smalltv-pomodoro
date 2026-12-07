#!/usr/bin/env python3
"""
Compila, assina e envia firmware + painel web correspondente em um unico comando para o SmallTV.
Uso: python pesquisas/pxscene-demo/deploy_local.py [--host 192.168.1.103] [--no-build]
"""

from __future__ import annotations

import argparse
import base64
import gzip
import http.client
import json
import pathlib
import subprocess
import time
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[2]
BASH = r"C:\Program Files\Git\bin\bash.exe"


def run_step(cmd: list[str], cwd: pathlib.Path = ROOT) -> str:
    res = subprocess.run(cmd, cwd=str(cwd), capture_output=True, text=True, encoding="utf-8", errors="replace")
    if res.returncode != 0:
        raise RuntimeError(f"Falha em {' '.join(cmd)}:\n{res.stdout}\n{res.stderr}")
    return res.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="192.168.1.103")
    ap.add_argument("--no-build", action="store_true")
    ap.add_argument("--panel-only", action="store_true")
    args = ap.parse_args()
    host = args.host

    if not args.no_build and not args.panel_only:
        print("1. Gerando painel web e compilando firmware ESP8266 (4M2M)...")
        run_step(["node", "web/build.js"])
        out = run_step([BASH, "-lc", "sh compilar.sh"])
        for line in out.splitlines():
            if "RAM" in line or "firmware:" in line:
                print("  ", line)

    bin_p = ROOT / "build/smalltv-pomodoro.ino.bin"
    gz_p = ROOT / "build/smalltv-pomodoro.ino.bin.gz"

    if not args.panel_only:
        print("2. Conferindo .bin.gz e assinando OTA...")
        run_step(["node", "scripts/conferir-gz.cjs", str(bin_p), str(gz_p)])
        run_step(["node", "scripts/assinar.cjs", "sign", str(bin_p), str(gz_p)])
        sig_b64 = base64.b64encode((ROOT / "build/smalltv-pomodoro.ino.bin.gz.sig").read_bytes()).decode("ascii")

        gz_bytes = gz_p.read_bytes()
        print(f"3. Enviando OTA ({len(gz_bytes)} B) para http://{host}/update ...")
        bnd = b"----SmallTVDeployOta71b2"
        ota_body = (
            b"--" + bnd + b"\r\n"
            + b'Content-Disposition: form-data; name="firmware"; filename="smalltv-pomodoro.ino.bin.gz"\r\n'
            + b"Content-Type: application/gzip\r\n\r\n"
            + gz_bytes + b"\r\n"
            + b"--" + bnd + b"--\r\n"
        )
        conn = http.client.HTTPConnection(host, 80, timeout=120)
        conn.request(
            "POST",
            "/update",
            body=ota_body,
            headers={
                "Host": host,
                "X-SmallTV": "1",
                "X-Firmware-Sig": sig_b64,
                "Content-Type": "multipart/form-data; boundary=" + bnd.decode("ascii"),
                "Content-Length": str(len(ota_body)),
            },
        )
        try:
            resp = conn.getresponse()
            ota_txt = resp.read().decode("utf-8", "replace")
            print("   OTA resposta:", resp.status, ota_txt.strip())
            if resp.status != 200:
                raise RuntimeError(f"OTA falhou: {resp.status} {ota_txt}")
        except (TimeoutError, http.client.HTTPException) as exc:
            print(f"   Aviso durante resposta OTA ({exc}); conferindo reinicio em /api/state...")
        finally:
            conn.close()

        print("4. Aguardando reinicio do relogio...")
        time.sleep(6)
        want_sk = bin_p.stat().st_size
        for _ in range(30):
            try:
                with urllib.request.urlopen(urllib.request.Request(f"http://{host}/api/state", headers={"X-SmallTV": "1"}), timeout=4) as r:
                    st = json.loads(r.read().decode("utf-8"))
                    sk = st.get("diag", {}).get("sk")
                    print(f"   Online! heap={st['heap']} sk={sk} (esperado={want_sk}) ver={st.get('ver')}")
                    if sk != want_sk:
                        raise RuntimeError(f"OTA nao aplicou: sk={sk}, esperado={want_sk}")
                    break
            except RuntimeError:
                raise
            except Exception:
                time.sleep(1.5)
        else:
            raise RuntimeError("Relogio nao voltou apos OTA")

    panel_meta = json.loads((ROOT / "web/out/panel.json").read_text(encoding="utf-8"))
    panel_name = panel_meta["panel"]
    panel_gz = (ROOT / "web/out" / panel_name).read_bytes()
    print(f"5. Enviando painel {panel_name} ({len(panel_gz)} B) para /api/panel ...")
    pbnd = b"----SmallTVDeployPanel92d4"
    pbody = (
        b"--" + pbnd + b"\r\n"
        + b'Content-Disposition: form-data; name="p"; filename="panel.gz"\r\n'
        + b"Content-Type: application/gzip\r\n\r\n"
        + panel_gz + b"\r\n"
        + b"--" + pbnd + b"--\r\n"
    )
    conn = http.client.HTTPConnection(host, 80, timeout=20)
    conn.request(
        "POST",
        "/api/panel",
        body=pbody,
        headers={
            "Host": host,
            "X-SmallTV": "1",
            "Content-Type": "multipart/form-data; boundary=" + pbnd.decode("ascii"),
            "Content-Length": str(len(pbody)),
        },
    )
    pr = conn.getresponse()
    ptxt = pr.read().decode("utf-8", "replace")
    conn.close()
    print("   /api/panel:", pr.status, ptxt.strip())

    with urllib.request.urlopen(urllib.request.Request(f"http://{host}/", headers={"X-SmallTV": "1"}), timeout=6) as r:
        html = gzip.decompress(r.read()).decode("utf-8", "replace")
        print(f"6. Conferido GET /: ETag={r.headers.get('ETag')} html={len(html)} B (painel completo={'SmallTV Pomodoro' in html and len(html) > 50000})")


if __name__ == "__main__":
    main()
