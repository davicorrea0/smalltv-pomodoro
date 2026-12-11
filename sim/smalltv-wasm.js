// smalltv-wasm.js — carregador e API JS para o simulador C++ real compilado em WebAssembly (smalltv-sim.wasm).
// Funciona tanto no navegador (window.SmallTVSim) quanto no Node.js (module.exports), sem dependências.
(function (root) {
  'use strict';

  var dec = typeof TextDecoder !== 'undefined' ? new TextDecoder('utf-8') : null;
  var enc = typeof TextEncoder !== 'undefined' ? new TextEncoder() : null;

  function utf8Decode(bytes) {
    if (dec) return dec.decode(bytes);
    return Buffer.from(bytes).toString('utf8');
  }

  function utf8Encode(str) {
    if (enc) return enc.encode(str);
    return Buffer.from(str, 'utf8');
  }

  function cstr(memBuf, ptr) {
    if (!ptr) return '';
    var u8 = new Uint8Array(memBuf);
    var end = ptr;
    while (end < u8.length && u8[end] !== 0) end++;
    return utf8Decode(u8.subarray(ptr, end));
  }

  function wrapInstance(instance) {
    var ex = instance.exports;
    if (typeof ex._initialize === 'function') ex._initialize();
    ex.sim_init();

    function writeBuf(str) {
      var bytes = utf8Encode(String(str || ''));
      var cap = ex.sim_json_cap();
      if (bytes.length >= cap) return -1;
      var ptr = ex.sim_json_buf();
      // Sempre cria a view na hora a partir de ex.memory.buffer para nunca segurar buffer após memory.grow()
      new Uint8Array(ex.memory.buffer, ptr, cap).set(bytes);
      return bytes.length;
    }

    var sim = {
      exports: ex,

      faces: function () {
        var n = ex.sim_face_count();
        var list = [];
        for (var i = 0; i < n; i++) {
          list.push({
            id: i,
            name: cstr(ex.memory.buffer, ex.sim_face_name(i)),
            desc: cstr(ex.memory.buffer, ex.sim_face_desc(i))
          });
        }
        return list;
      },

      setLang: function (lang) {
        ex.sim_set_lang(lang | 0);
      },

      setTime: function (date, opts) {
        var d = date instanceof Date ? date : new Date();
        var o = opts || {};
        var startOfYear = new Date(d.getFullYear(), 0, 1);
        var yday = Math.floor((d - startOfYear) / 86400000);
        var utcOff = o.utcOff != null ? o.utcOff | 0 : -d.getTimezoneOffset() * 60;
        ex.sim_set_time(
          d.getFullYear() - 1900,
          d.getMonth(),
          d.getDate(),
          d.getDay(),
          yday,
          d.getHours(),
          d.getMinutes(),
          d.getSeconds(),
          utcOff,
          o.hour12 ? 1 : 0
        );
      },

      setMs: function (ms) {
        ex.sim_set_ms(ms >>> 0);
      },

      setTheme: function (idx) {
        ex.sim_set_theme(idx | 0);
      },

      setAccentHex: function (hex) {
        var s = String(hex || '').replace('#', '');
        if (s.length !== 6) return;
        var r = parseInt(s.slice(0, 2), 16);
        var g = parseInt(s.slice(2, 4), 16);
        var b = parseInt(s.slice(4, 6), 16);
        if (isNaN(r) || isNaN(g) || isNaN(b)) return;
        ex.sim_set_accent(r, g, b);
      },

      setWeather: function (w) {
        var o = w || {};
        var on = o.on !== false ? 1 : 0;
        var t = Math.round((o.t != null ? o.t : 23.4) * 10);
        var tmin = Math.round((o.tmin != null ? o.tmin : 14.2) * 10);
        var tmax = Math.round((o.tmax != null ? o.tmax : 27.1) * 10);
        var hum = o.hum != null ? o.hum | 0 : 44;
        var code = o.code != null ? o.code | 0 : 2;
        var day = o.day !== false ? 1 : 0;
        var rainIn = o.rainIn != null ? o.rainIn | 0 : 0;
        var fahr = o.fahr ? 1 : 0;
        ex.sim_set_weather(on, t, tmin, tmax, hum, code, day, rainIn, fahr);
      },

      setCity: function (city) {
        var n = writeBuf(String(city || '').slice(0, 60));
        if (n >= 0) ex.sim_set_city(n);
      },

      setLoc: function (lat, lon, hasLoc) {
        ex.sim_set_loc(Math.round((lat || 0) * 10), Math.round((lon || 0) * 10), hasLoc === false ? 0 : 1);
      },

      setPomodoro: function (p) {
        var o = p || {};
        ex.sim_set_pomo(
          o.phase | 0,
          o.running ? 1 : 0,
          (o.remainingMs != null ? o.remainingMs : 25 * 60000) >>> 0,
          (o.totalMs != null ? o.totalMs : 25 * 60000) >>> 0,
          o.cycleDone | 0,
          o.longEvery != null ? o.longEvery | 0 : 4,
          o.today != null ? o.today | 0 : 3,
          o.dailyGoal != null ? o.dailyGoal | 0 : 8,
          o.activity | 0,
          o.streak != null ? o.streak | 0 : 5,
          o.best != null ? o.best | 0 : 9,
          o.celebrate ? 1 : 0
        );
      },

      setDisplay: function (d) {
        var o = d || {};
        ex.sim_set_display(
          o.warm != null ? o.warm | 0 : 0,
          o.lcdGreen ? 1 : 0,
          o.brightness != null ? o.brightness | 0 : 100
        );
      },

      setCoverGlass: function (on) {
        ex.sim_set_cover_glass(on ? 1 : 0);
      },

      invalidate: function () {
        ex.sim_invalidate();
      },

      loadPack: function (jsonInput) {
        var str = typeof jsonInput === 'string' ? jsonInput : JSON.stringify(jsonInput);
        var n = writeBuf(str);
        if (n < 0) {
          return { ok: false, err: 'pacote maior que 32 KB', spriteBytes: 0, fields: '' };
        }
        var ok = ex.sim_load_pack(n) === 1;
        return {
          ok: ok,
          err: ok ? '' : cstr(ex.memory.buffer, ex.sim_err_ptr()),
          spriteBytes: ok ? ex.sim_pack_sprite_bytes() : 0,
          fields: ok ? cstr(ex.memory.buffer, ex.sim_fields_ptr()) : ''
        };
      },

      unloadPack: function () {
        ex.sim_unload_pack();
      },

      putAppData: function (objOrStr, ttl) {
        var payload = objOrStr;
        if (typeof objOrStr === 'object' && objOrStr !== null && !('values' in objOrStr && 'ttl' in objOrStr)) {
          payload = { ttl: ttl != null ? ttl | 0 : 3600, values: objOrStr };
        }
        var str = typeof payload === 'string' ? payload : JSON.stringify(payload);
        var n = writeBuf(str);
        if (n < 0) return { ok: false, err: 'corpo maior que 32 KB' };
        var ok = ex.sim_appdata_put(n) === 1;
        return { ok: ok, err: ok ? '' : cstr(ex.memory.buffer, ex.sim_err_ptr()) };
      },

      clearAppData: function () {
        ex.sim_appdata_clear();
      },

      render: function (forceFull) {
        ex.sim_render(forceFull ? 1 : 0);
      },

      rgba: function () {
        var ptr = ex.sim_fb_rgba();
        return new Uint8ClampedArray(ex.memory.buffer, ptr, 240 * 240 * 4);
      },

      // Desenha e devolve os quadros intermediários (ImageData) de uma animação que roda num só render, como o giro
      // das plaquinhas do Flip; o último é a tela final.
      renderFrames: function (forceFull) {
        ex.sim_cap(1);
        ex.sim_render(forceFull ? 1 : 0);
        var n = ex.sim_cap_count(), out = [];
        var ptr = ex.sim_fb_rgba();
        for (var i = 0; i <= n; i++) {
          ex.sim_cap_frame(i < n ? i : -1);
          out.push(new ImageData(new Uint8ClampedArray(new Uint8ClampedArray(ex.memory.buffer, ptr, 240 * 240 * 4)), 240, 240));
        }
        ex.sim_cap(0);
        return out;
      },

      renderToCanvas: function (canvas, forceFull) {
        ex.sim_render(forceFull ? 1 : 0);
        if (!canvas) return;
        var ctx = canvas.getContext('2d');
        if (!ctx) return;
        var ptr = ex.sim_fb_rgba();
        var data = new Uint8ClampedArray(ex.memory.buffer, ptr, 240 * 240 * 4);
        var img = new ImageData(new Uint8ClampedArray(data), 240, 240);
        ctx.putImageData(img, 0, 0);
      }
    };
    return sim;
  }

  var wasiStub = {
    wasi_snapshot_preview1: {
      fd_close: function () { return 0; },
      fd_seek: function () { return 0; },
      fd_write: function () { return 0; }
    }
  };

  function fromBytes(bytes) {
    return WebAssembly.instantiate(bytes, wasiStub).then(function (res) {
      return wrapInstance(res.instance || res);
    });
  }

  function create(wasmUrl, opts) {
    var o = opts || {};
    var fetchOpts = {};
    if (o.integrity) {
      fetchOpts.integrity = o.integrity;
      fetchOpts.crossOrigin = 'anonymous';
    }
    if (o.mode) fetchOpts.mode = o.mode;
    var p = fetch(wasmUrl, fetchOpts);
    if (!o.integrity && typeof WebAssembly.instantiateStreaming === 'function') {
      return WebAssembly.instantiateStreaming(p, wasiStub).then(
        function (res) { return wrapInstance(res.instance); },
        function () {
          return fetch(wasmUrl, fetchOpts).then(function (r) {
            if (!r.ok) throw new Error('HTTP ' + r.status);
            return r.arrayBuffer();
          }).then(fromBytes);
        }
      );
    }
    return p.then(function (r) {
      if (!r.ok) throw new Error('HTTP ' + r.status);
      return r.arrayBuffer();
    }).then(fromBytes);
  }

  var api = { create: create, fromBytes: fromBytes };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.SmallTVSim = api;
})(typeof window !== 'undefined' ? window : globalThis);
