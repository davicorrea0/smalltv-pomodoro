// Codec QOI-565 BE / QA65 (nativo ST7789): carregado sob demanda pelo painel com SRI.
(function () {
  function encQ565Rect(u16, stride, fx, fy, fw, fh) {
    const idx = new Uint16Array(64), out = new Uint8Array(fw * fh * 3 + 16);
    let o = 0, px = 0, run = 0;
    for (let y = 0; y < fh; y++) {
      for (let x = 0; x < fw; x++) {
        const c = u16[(fy + y) * stride + fx + x], last = y == fh - 1 && x == fw - 1;
        if (c == px) {
          run++;
          if (run == 64 || last) { out[o++] = 128 | (run - 1); run = 0; }
          continue;
        }
        if (run) { out[o++] = 128 | (run - 1); run = 0; }
        const r = c >> 11, g = (c >> 5) & 63, b = c & 31, hs = (r * 3 + g * 5 + b * 7) & 63;
        if (idx[hs] == c) {
          out[o++] = hs;
        } else {
          const pr = px >> 11, pg = (px >> 5) & 63, pb = px & 31;
          let dr = r - pr, dg = g - pg, db = b - pb;
          dr = dr > 15 ? dr - 32 : dr < -16 ? dr + 32 : dr;
          dg = dg > 31 ? dg - 64 : dg < -32 ? dg + 64 : dg;
          db = db > 15 ? db - 32 : db < -16 ? db + 32 : db;
          if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
            out[o++] = 64 | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2);
          } else {
            const dgr = dr - dg, dgb = db - dg;
            if (dg >= -32 && dg <= 31 && dgr >= -8 && dgr <= 7 && dgb >= -8 && dgb <= 7) {
              out[o++] = 192 | (dg + 32);
              out[o++] = ((dgr + 8) << 4) | (dgb + 8);
            } else {
              out[o++] = 255;
              out[o++] = c >> 8;
              out[o++] = c & 255;
            }
          }
          idx[hs] = c;
        }
        px = c;
      }
    }
    return out.subarray(0, o);
  }

  function encQ565(im) {
    const w = im.width, h = im.height, d = im.data, n = w * h, u = new Uint16Array(n);
    for (let i = 0; i < n; i++) {
      const k = i * 4;
      u[i] = ((d[k] >> 3) << 11) | ((d[k + 1] >> 2) << 5) | (d[k + 2] >> 3);
    }
    const body = encQ565Rect(u, w, 0, 0, w, h), out = new Uint8Array(8 + body.length);
    out[0] = 81; out[1] = 53; out[2] = 54; out[3] = 53;
    out[4] = w & 255; out[5] = w >> 8; out[6] = h & 255; out[7] = h >> 8;
    out.set(body, 8);
    return out;
  }

  function decQ565(buf) {
    const u = new Uint8Array(buf);
    if (u.length < 8 || u[0] != 81 || u[2] != 54 || u[3] != 53) return '';
    const isA = u[1] == 65;
    if (!isA && u[1] != 53) return '';
    const cw = u[4] | (u[5] << 8), ch = u[6] | (u[7] << 8);
    if (!cw || !ch || cw > 240 || ch > 240) return '';
    let fx = 0, fy = 0, fw = cw, fh = ch, p = 8;
    if (isA) {
      if (u.length < 20) return '';
      fx = u[10] | (u[11] << 8);
      fy = u[12] | (u[13] << 8);
      fw = u[14] | (u[15] << 8);
      fh = u[16] | (u[17] << 8);
      p = 20;
      if (fx + fw > cw || fy + fh > ch) return '';
    }
    const c = document.createElement('canvas');
    c.width = cw;
    c.height = ch;
    const x = c.getContext('2d');
    if (isA) {
      x.fillStyle = '#000';
      x.fillRect(0, 0, cw, ch);
      if (!fw || !fh) return c.toDataURL();
    }
    const im = x.createImageData(fw, fh), d = im.data;
    const idx = new Uint16Array(64);
    let px = 0, run = 0, n = fw * fh;
    for (let i = 0; i < n; i++) {
      if (run > 0) run--;
      else {
        if (p >= u.length) return '';
        const t = u[p++];
        if (t == 255) {
          if (p + 1 >= u.length) return '';
          px = (u[p] << 8) | u[p + 1];
          p += 2;
          idx[(((px >> 11) * 3 + ((px >> 5) & 63) * 5 + (px & 31) * 7) & 63)] = px;
        } else {
          const op = t & 192;
          if (op == 0) px = idx[t & 63];
          else if (op == 64) {
            const r = ((px >> 11) + ((t >> 4) & 3) - 2) & 31;
            const g = (((px >> 5) & 63) + ((t >> 2) & 3) - 2) & 63;
            const b = ((px & 31) + (t & 3) - 2) & 31;
            px = (r << 11) | (g << 5) | b;
            idx[((r * 3 + g * 5 + b * 7) & 63)] = px;
          } else if (op == 128) run = t & 63;
          else {
            if (p >= u.length) return '';
            const b2 = u[p++], dg = (t & 63) - 32, dr = dg + ((b2 >> 4) & 15) - 8, db = dg + (b2 & 15) - 8;
            const r = ((px >> 11) + dr) & 31;
            const g = (((px >> 5) & 63) + dg) & 63;
            const b = ((px & 31) + db) & 31;
            px = (r << 11) | (g << 5) | b;
            idx[((r * 3 + g * 5 + b * 7) & 63)] = px;
          }
        }
      }
      const r = px >> 11, g = (px >> 5) & 63, b = px & 31, k = i * 4;
      d[k] = (r << 3) | (r >> 2);
      d[k + 1] = (g << 2) | (g >> 4);
      d[k + 2] = (b << 3) | (b >> 2);
      d[k + 3] = 255;
    }
    x.putImageData(im, fx, fy);
    return c.toDataURL();
  }

  async function encQA65(file) {
    if (typeof ImageDecoder != 'function') return null;
    try {
      const dec = new ImageDecoder({ data: await file.arrayBuffer(), type: 'image/gif' });
      await dec.tracks.ready;
      const fc = dec.tracks.selectedTrack.frameCount;
      if (fc < 2 || fc > 120) { dec.close(); return null; }
      const c = document.createElement('canvas');
      c.width = c.height = 240;
      const ctx = c.getContext('2d');
      let prev = null, parts = [new Uint8Array([81, 65, 54, 53, 240, 0, 240, 0, fc & 255, fc >> 8])];
      for (let i = 0; i < fc; i++) {
        const { image } = await dec.decode({ frameIndex: i });
        const dms = Math.max(20, Math.min(65535, Math.round((image.duration || 100000) / 1000)));
        if (i == 0) ctx.fillRect(0, 0, 240, 240);
        ctx.drawImage(image, 0, 0, Math.min(240, image.displayWidth), Math.min(240, image.displayHeight));
        image.close();
        const d = ctx.getImageData(0, 0, 240, 240).data, cur = new Uint16Array(57600);
        let x0 = 240, y0 = 240, x1 = -1, y1 = -1;
        for (let y = 0; y < 240; y++) {
          for (let x = 0; x < 240; x++) {
            const k = (y * 240 + x) * 4;
            const v = ((d[k] >> 3) << 11) | ((d[k + 1] >> 2) << 5) | (d[k + 2] >> 3);
            cur[y * 240 + x] = v;
            if (!prev || v != prev[y * 240 + x]) {
              if (x < x0) x0 = x;
              if (x > x1) x1 = x;
              if (y < y0) y0 = y;
              if (y > y1) y1 = y;
            }
          }
        }
        const fw = x1 >= x0 ? x1 - x0 + 1 : 0, fh = y1 >= y0 ? y1 - y0 + 1 : 0;
        const hdr = new Uint8Array(10), dv = new DataView(hdr.buffer);
        dv.setUint16(0, fw ? x0 : 0, true);
        dv.setUint16(2, fh ? y0 : 0, true);
        dv.setUint16(4, fw, true);
        dv.setUint16(6, fh, true);
        dv.setUint16(8, dms, true);
        parts.push(hdr);
        if (fw && fh) parts.push(encQ565Rect(cur, 240, x0, y0, fw, fh));
        prev = cur;
      }
      dec.close();
      return new Blob(parts);
    } catch (e) {
      return null;
    }
  }

  window.qoiCodec = { encQ565, encQA65, decQ565 };
})();
