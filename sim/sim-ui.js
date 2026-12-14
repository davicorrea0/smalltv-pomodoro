// sim-ui.js — integra o simulador C++ em WebAssembly na home, no zoom da galeria e na página do simulador.
(function () {
  'use strict';

  var en = window.SITE_LANG === 'en';
  var root = window.SITE_ROOT || '';
  var still = !!(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);
  var simPromise = null;

  function getSim() {
    if (!simPromise && window.SmallTVSim) {
      simPromise = window.SmallTVSim.create(root + 'sim/smalltv-sim.wasm?v=82f2a221');
    }
    return simPromise || Promise.reject(new Error('SmallTVSim unavailable'));
  }

  var ACTIVITIES = [
    { id: 0, pt: 'Ler', en: 'Read' },
    { id: 1, pt: 'Estudar', en: 'Study' },
    { id: 2, pt: 'Programar', en: 'Code' },
    { id: 3, pt: 'Tarefas', en: 'Tasks' },
    { id: 4, pt: 'Desenhar', en: 'Draw' }
  ];

  var WEATHER_PRESETS = {
    sun:   { pt: 'Sol 23°C', en: 'Clear 23°C', on: true, t: 23.4, tmin: 14.2, tmax: 27.1, hum: 44, code: 1, day: true, rainIn: 0 },
    rain:  { pt: 'Chuva 19°C', en: 'Rain 19°C', on: true, t: 19.0, tmin: 15.0, tmax: 21.0, hum: 86, code: 61, day: true, rainIn: 0 },
    soon:  { pt: 'Chuva em 15 min', en: 'Rain in 15m', on: true, t: 21.0, tmin: 16.0, tmax: 24.0, hum: 78, code: 3, day: true, rainIn: 15 },
    cold:  { pt: 'Frio 8°C', en: 'Cold 8°C', on: true, t: 8.0, tmin: 4.0, tmax: 12.0, hum: 65, code: 3, day: true, rainIn: 0 },
    hot:   { pt: 'Calor 34°C', en: 'Hot 34°C', on: true, t: 34.0, tmin: 23.0, tmax: 36.0, hum: 38, code: 0, day: true, rainIn: 0 },
    storm: { pt: 'Tempestade', en: 'Storm', on: true, t: 18.0, tmin: 14.0, tmax: 20.0, hum: 94, code: 95, day: false, rainIn: 5 }
  };

  function el(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text != null) e.textContent = text;
    return e;
  }

  function cToF(c) { return c * 9 / 5 + 32; }

  function applyEnv(sim, cfg) {
    sim.setLang(cfg.lang != null ? cfg.lang : (en ? 1 : 0));
    var base = cfg.useRealTime ? new Date() : new Date(2026, 9, 20, cfg.hour, cfg.min, new Date().getSeconds());
    var utcOff = cfg.useRealTime ? undefined : -3 * 3600;
    sim.setTime(base, { utcOff: utcOff, hour12: !!cfg.hour12 });
    sim.setAccentHex(cfg.accent || '#ff5a47');
    var wx = WEATHER_PRESETS[cfg.weatherKey || 'sun'] || WEATHER_PRESETS.sun;
    var isDay = wx.day === false ? false : (cfg.dayOverride != null ? !!cfg.dayOverride : (base.getHours() >= 6 && base.getHours() < 19));
    var fahr = !!cfg.fahr;
    sim.setWeather({
      on: wx.on,
      t: fahr ? cToF(wx.t) : wx.t,
      tmin: fahr ? cToF(wx.tmin) : wx.tmin,
      tmax: fahr ? cToF(wx.tmax) : wx.tmax,
      hum: wx.hum,
      code: wx.code,
      day: isDay,
      rainIn: wx.rainIn,
      fahr: fahr
    });
    sim.setDisplay({
      warm: cfg.warm != null ? cfg.warm : 0,
      lcdGreen: !!cfg.lcdGreen,
      brightness: cfg.brightness != null ? cfg.brightness : 100
    });
  }

  function formatMMSS(ms) {
    var sec = Math.max(0, Math.ceil(ms / 1000));
    var m = Math.floor(sec / 60);
    var s = sec % 60;
    return String(m).padStart(2, '0') + ':' + String(s).padStart(2, '0');
  }

  // ---------- 1. Hero automático ao vivo na página inicial ----------
  function initHero() {
    var screen = document.querySelector('.hero .device .screen');
    if (!screen || document.getElementById('sim-workbench') || typeof WebAssembly !== 'object') return;

    var gif = screen.querySelector('img');
    var cap = document.querySelector('.hero .device-caption');
    var canvas = document.createElement('canvas');
    canvas.width = 240;
    canvas.height = 240;
    canvas.className = 'px';
    canvas.setAttribute('aria-label', en ? 'Live SmallTV Pomodoro clock showcase' : 'Demonstração ao vivo do SmallTV Pomodoro');
    screen.appendChild(canvas);

    var SLIDE_MS = 4500;
    // dados de exemplo dos miniapps (os mesmos de sim/miniapps-estados no repositório)
    var TK = { tk_c5: '42', tk_c5r: '2h13', tk_c7: '71% 3d', tk_x5: '63', tk_x5r: '3h20', tk_x7: '12% 5d' };
    var MU = { mu_st: 'PLAY', mu_tit: 'Time', mu_art: 'Pink Floyd', mu_pos: 142, mu_dur: 413 };
    var SHOWCASE = [
      { kind: 'builtin', faceIdx: 3, wx: 'sun', pt: 'Clima', en: 'Weather' },
      { kind: 'pack', id: 'globo', pt: 'Globo', en: 'Globe' },
      { kind: 'app', id: 'tokensmall-trio', data: TK, pt: 'Uso de IA', en: 'AI usage' },
      { kind: 'pack', id: 'gato-soneca', pt: 'Soneca', en: 'Catnap' },
      { kind: 'builtin', faceIdx: 8, wx: 'rain', pt: 'Previsão', en: 'Forecast' },
      { kind: 'pack', id: 'quartinho', pt: 'Quartinho', en: 'Cozy Room' },
      { kind: 'pack', id: 'pilula', wx: 'rain', pt: 'Pílula', en: 'Pill' },
      { kind: 'app', id: 'musica-player', data: MU, live: { mu_pos: [1, 0, 413] }, pt: 'Música', en: 'Music' },
      { kind: 'pack', id: 'fogueira', pt: 'Fogueira', en: 'Campfire' },
      { kind: 'builtin', faceIdx: 0, wx: 'storm', pt: 'Matriz', en: 'Matrix' },
      { kind: 'pack', id: 'inverno', pt: 'Natal', en: 'Christmas' },
      { kind: 'app', id: 'tokensmall-arcade', data: TK, pt: 'Uso de IA', en: 'AI usage' },
      { kind: 'pack', id: 'aquario', pt: 'Aquário', en: 'Aquarium' },
      { kind: 'pack', id: 'bebas-gigante', wx: 'sun', pt: 'Bebas Gigante', en: 'Giant Bebas' },
      { kind: 'builtin', faceIdx: 9, wx: 'cold', pt: 'Previsão em cartões', en: 'Forecast cards' },
      { kind: 'pomo', pt: 'Pomodoro', en: 'Pomodoro' },
      { kind: 'pack', id: 'astronauta', pt: 'Astronauta', en: 'Astronaut' },
      { kind: 'builtin', faceIdx: 5, wx: 'sun', turn: true, pt: 'Flip', en: 'Flip' },
      { kind: 'app', id: 'musica-vidro', data: MU, live: { mu_pos: [1, 0, 413] }, pt: 'Música', en: 'Music' },
      { kind: 'pack', id: 'janela', pt: 'Janela', en: 'Window' },
      { kind: 'pack', id: 'infografico', wx: 'cold', pt: 'Infográfico', en: 'Infograph' },
      { kind: 'builtin', faceIdx: 10, wx: 'soon', lcd: true, ms: 6500, pt: 'Previsão LCD', en: 'LCD forecast' },
      { kind: 'pack', id: 'koi', pt: 'Koi', en: 'Koi' },
      { kind: 'builtin', faceIdx: 6, wx: 'sun', lcd: true, ms: 6500, pt: 'LCD retrô', en: 'Retro LCD' },
      { kind: 'pack', id: 'modular', wx: 'storm', pt: 'Modular', en: 'Modular' },
      { kind: 'builtin', faceIdx: 4, wx: 'hot', pt: 'Neon', en: 'Neon' },
      { kind: 'builtin', faceIdx: 1, wx: 'sun', pt: 'Tomate', en: 'Tomato' }
    ];

    var packCache = {};
    var packPending = {};
    function fetchPack(id, dir) {
      if (id in packCache) return Promise.resolve(packCache[id]);
      if (packPending[id]) return packPending[id];
      packPending[id] = fetch(root + (dir || 'catalog/') + encodeURIComponent(id) + '.json')
        .then(function (r) { return r.ok ? r.text() : null; })
        .then(function (txt) {
          packCache[id] = txt || null;
          return packCache[id];
        })
        .catch(function () {
          packCache[id] = null;
          return null;
        });
      return packPending[id];
    }

    var faces = window.BUILTIN_FACES || [];
    var simRef = null;
    var activeIdx = 0;
    var pomoRem = 18 * 60000;
    var pomoTot = 25 * 60000;
    var ms = 0;
    var slideElapsed = 0;
    var slideStartMin = 0;
    var lcdLit = false;
    var turnQueue = [];
    var envDone = false;
    var lastTick = performance.now();

    function paintFrame(forceFull) {
      if (!simRef) return;
      var item = SHOWCASE[activeIdx];
      // no Flip o ambiente vai uma vez só: aplicar de novo a cada quadro redesenha a tela inteira e o giro não aparece
      if (!item.turn || !envDone) applyEnv(simRef, {
        lang: en ? 1 : 0,
        useRealTime: true,
        weatherKey: item.wx || 'sun',
        warm: 0,
        accent: '#ff5a47',
        lcdGreen: !!item.lcd && slideElapsed > 2200  // o LCD começa normal e acende o verde
      });
      envDone = true;
      // Flip: começa 2,5 s antes da virada do minuto, para as plaquinhas girarem na tela
      if (item.turn) simRef.setTime(new Date(slideStartMin - 2500 + slideElapsed));
      simRef.setMs(ms);
      if (item.kind === 'pomo') {
        simRef.setPomodoro({
          phase: 1,
          running: true,
          remainingMs: pomoRem,
          totalMs: pomoTot,
          cycleDone: 2,
          longEvery: 4,
          today: 3,
          dailyGoal: 8,
          activity: 2,
          streak: 5,
          celebrate: false
        });
      } else if (item.kind === 'builtin') {
        simRef.setPomodoro({ phase: 0, today: 3, dailyGoal: 8, streak: 5 });
        simRef.setTheme(Math.min(item.faceIdx, faces.length - 1));
      } else {
        simRef.setPomodoro({ phase: 0, today: 3, dailyGoal: 8, streak: 5 });
      }
      if (item.turn) {
        // o giro das plaquinhas roda dentro de um render só: os quadros vão para a fila e saem um por passo
        var frs = simRef.renderFrames(!!forceFull);
        var ctx = canvas.getContext('2d');
        if (frs.length > 2) turnQueue = frs.filter(function (f, i) { return i % 2 === 0 || i === frs.length - 1; });
        else if (ctx) ctx.putImageData(frs[frs.length - 1], 0, 0);
        return;
      }
      simRef.renderToCanvas(canvas, !!forceFull);
    }

    function activateSlide(startIdx) {
      if (!simRef) return false;
      for (var tries = 0; tries < SHOWCASE.length; tries++) {
        var idx = (startIdx + tries) % SHOWCASE.length;
        var item = SHOWCASE[idx];
        if (item.kind === 'pack' || item.kind === 'app') {
          var raw = packCache[item.id];
          if (!raw) continue;
          var res = simRef.loadPack(raw);
          if (!res.ok) {
            packCache[item.id] = null;
            continue;
          }
        } else {
          simRef.unloadPack();
        }
        simRef.clearAppData();
        if (item.kind === 'app') {
          var env = { ttl: 3600, values: item.data };
          if (item.live) env.live = item.live;
          simRef.putAppData(env);
          if (simRef.setCoverGlass) simRef.setCoverGlass(item.id === 'musica-vidro');
        }
        activeIdx = idx;
        slideElapsed = 0;
        slideStartMin = Math.floor(Date.now() / 60000) * 60000;
        lcdLit = false;
        turnQueue = [];
        envDone = false;
        if (item.kind === 'pomo') {
          pomoRem = 18 * 60000;
        }
        if (cap) {
          cap.textContent = (en ? item.en : item.pt) + ' · ' + (en ? 'live in WebAssembly' : 'ao vivo em WebAssembly');
        }
        paintFrame(true);
        return true;
      }
      return false;
    }

    Promise.all([getSim(), fetchPack('globo')]).then(function (res) {
      simRef = res[0];
      activateSlide(0);
      canvas.classList.add('on');
      if (gif) { gif.classList.remove('on'); gif.hidden = true; }

      SHOWCASE.forEach(function (item) {
        if ((item.kind === 'pack' || item.kind === 'app') && item.id !== 'globo') fetchPack(item.id, item.kind === 'app' ? 'miniapps/' : null);
      });

      if (still) {
        setInterval(function () {
          if (!document.hidden) paintFrame(false);
        }, 15000);
        return;
      }

      // fora da tela (rolou para baixo) o laço para, como em aba escondida
      var onScreen = true;
      if ('IntersectionObserver' in window) {
        new IntersectionObserver(function (es) { onScreen = es[0].isIntersecting; }).observe(canvas);
      }
      lastTick = performance.now();
      setInterval(function () {
        if (document.hidden || !onScreen) {
          lastTick = performance.now();
          return;
        }
        var now = performance.now();
        var dt = Math.min(200, now - lastTick);
        lastTick = now;
        ms = (ms + dt) | 0;
        slideElapsed += dt;
        var item = SHOWCASE[activeIdx];
        if (item.kind === 'pomo') {
          pomoRem = pomoRem > dt ? pomoRem - dt : pomoTot;
        }
        if (slideElapsed >= (SHOWCASE[activeIdx].ms || SLIDE_MS)) {
          activateSlide((activeIdx + 1) % SHOWCASE.length);
          return;
        }
        if (turnQueue.length) {
          var c2 = canvas.getContext('2d');
          if (c2) c2.putImageData(turnQueue.shift(), 0, 0);
        } else if (item.lcd && !lcdLit && slideElapsed > 2200) {
          lcdLit = true;
          paintFrame(true);  // o tom verde muda a tela inteira
        } else if (item.kind !== 'builtin' || item.turn || (ms % 200) < 55) {
          paintFrame(false);
        }
      }, 50);
    }).catch(function () {
      // Sem WebAssembly: o GIF estático continua na tela normalmente.
    });
  }

  // ---------- 2. Zoom ao vivo na galeria ----------
  function initGalleryZoomHook() {
    var dlg = document.getElementById('zoom');
    if (!dlg || typeof WebAssembly !== 'object') return;
    var stage = dlg.querySelector('.zoom-stage');
    var zoomImg = document.getElementById('zoom-img');
    var zoomCanvas = document.getElementById('zoom-canvas');
    var tools = document.getElementById('zoom-tools');
    var openSim = document.getElementById('zoom-sim');
    if (!stage || !zoomImg || !zoomCanvas || !tools) return;

    var timer = null;
    var active = null;
    var zState = {
      night: false,
      rain: false,
      goal: false,
      warm: false,
      ms: 0,
      spriteBytes: 0,
      loaded: false,
      err: ''
    };

    var btnNight = el('button', 'sim-pill', en ? 'Night' : 'Noite');
    var btnRain = el('button', 'sim-pill', en ? 'Rain' : 'Chuva');
    var btnGoal = el('button', 'sim-pill', en ? 'Goal hit' : 'Meta');
    var btnWarm = el('button', 'sim-pill', en ? 'Warm' : 'Quente');
    var ramBadge = el('span', 'zoom-ram', '');
    [btnNight, btnRain, btnGoal, btnWarm].forEach(function (b) { b.type = 'button'; });
    tools.append(btnNight, btnRain, btnGoal, btnWarm, ramBadge);

    var simRef = null;
    function syncTools() {
      btnNight.setAttribute('aria-pressed', String(zState.night));
      btnRain.setAttribute('aria-pressed', String(zState.rain));
      btnGoal.setAttribute('aria-pressed', String(zState.goal));
      btnWarm.setAttribute('aria-pressed', String(zState.warm));
      ramBadge.hidden = !(active && active.kind === 'pkg' && zState.loaded);
      if (!ramBadge.hidden) {
        ramBadge.textContent = (zState.spriteBytes / 1024).toFixed(1).replace('.', en ? '.' : ',') + ' / 8 KB';
      }
    }

    function renderModal(forceFull) {
      if (!simRef || !active || !zState.loaded) return;
      applyEnv(simRef, {
        lang: en ? 1 : 0,
        useRealTime: false,
        hour: zState.night ? 22 : 14,
        min: 37,
        weatherKey: zState.rain ? 'rain' : 'sun',
        dayOverride: !zState.night,
        warm: zState.warm ? 85 : 0,
        accent: '#ff5a47'
      });
      simRef.setMs(zState.ms);
      simRef.setPomodoro({
        phase: 0,
        today: zState.goal ? 8 : 3,
        dailyGoal: 8,
        streak: zState.goal ? 7 : 3,
        celebrate: false
      });
      if (active.kind === 'builtin') {
        simRef.setTheme(active.num | 0);
      }
      simRef.renderToCanvas(zoomCanvas, !!forceFull);
      zoomCanvas.classList.add('on');
    }

    btnNight.addEventListener('click', function () { zState.night = !zState.night; syncTools(); renderModal(true); });
    btnRain.addEventListener('click', function () { zState.rain = !zState.rain; syncTools(); renderModal(true); });
    btnGoal.addEventListener('click', function () { zState.goal = !zState.goal; syncTools(); renderModal(true); });
    btnWarm.addEventListener('click', function () { zState.warm = !zState.warm; syncTools(); renderModal(true); });
    function closeZoom() {
      if (timer) { clearInterval(timer); timer = null; }
      active = null;
      zState.loaded = false;
      zoomCanvas.classList.remove('on');
      if (simRef) simRef.unloadPack();
    }
    dlg.addEventListener('close', closeZoom);

    window.SmallTVZoom = {
      open: function (f) {
        closeZoom();
        active = f;
        zState.night = false;
        zState.rain = false;
        zState.goal = false;
        zState.warm = false;
        zState.ms = 0;
        zState.loaded = false;
        if (openSim) {
          var base = root + (en ? 'en/simulator.html' : 'simulador.html');
          openSim.href = f.kind === 'pkg' && f.id
            ? base + '?pkg=' + encodeURIComponent(f.id)
            : base + '?face=' + (f.num | 0);
        }
        syncTools();

        var myFace = f;
        Promise.all([
          getSim(),
          f.kind === 'pkg' ? fetch(f.file).then(function (r) { return r.text(); }) : Promise.resolve(null)
        ]).then(function (res) {
          if (active !== myFace) return;
          simRef = res[0];
          if (myFace.kind === 'pkg') {
            var r = simRef.loadPack(res[1]);
            if (!r.ok) return;
            zState.spriteBytes = r.spriteBytes;
          }
          zState.loaded = true;
          syncTools();
          renderModal(true);
          if (!still) {
            var last = performance.now();
            timer = setInterval(function () {
              if (!dlg.open || document.hidden || active !== myFace) {
                last = performance.now();
                return;
              }
              var now = performance.now();
              zState.ms = (zState.ms + Math.min(200, now - last)) | 0;
              last = now;
              renderModal(false);
            }, 50);
          }
        }).catch(function () {});
      },
      close: closeZoom
    };
  }

  // ---------- 3. Página completa do simulador & editor ----------
  var MODELS = [
    { pt: 'Um bloco', en: 'One block', slots: [[12, 12, 216, 216, 'F']] },
    { pt: 'Duas linhas', en: 'Two rows', slots: [[12, 12, 216, 104, 'W'], [12, 124, 216, 104, 'W']] },
    { pt: 'Destaque e dois', en: 'Hero and two', slots: [[12, 12, 216, 128, 'H'], [12, 148, 104, 80, 'S'], [124, 148, 104, 80, 'S']] }
  ];
  var KINDS = {
    hora:  { pt: 'Hora', en: 'Time', t: '{HH}:{MM}', small: 0, fonts: ['bebas', 'pixel'] },
    data:  { pt: 'Data', en: 'Date', t: '{WD} {DD} {MON}', small: '{DD}/{MO}', fonts: ['pixel'] },
    temp:  { pt: 'Temperatura', en: 'Temperature', t: '{TEMP}°', small: 0, fonts: ['pixel'] },
    texto: { pt: 'Texto', en: 'Text', t: '', small: 0, fonts: ['pixel'] }
  };
  var ED_COLORS = [
    { pt: 'Branco', en: 'White', v: '#f2eee6' },
    { pt: 'Cor do relógio', en: 'Accent color', v: 'accent' },
    { pt: 'Verde', en: 'Green', v: '#46d27e' },
    { pt: 'Âmbar', en: 'Amber', v: '#ffb020' },
    { pt: 'Vermelho', en: 'Red', v: '#ff5a47' }
  ];
  var SZ = {
    'hora.bebas': { F: [84, 84], W: [84, 80], H: [84, 84], S: [40, 40] },
    'hora.pixel': { F: [7, 7], W: [7, 7], H: [7, 7] },
    'temp.pixel': { F: [8, 8], W: [8, 8], H: [8, 8], S: [5, 5] },
    'data.pixel': { F: [3, 3], W: [3, 3], H: [3, 3], S: [3, 3] },
    'texto.pixel': { F: [4, 4], W: [3, 3], H: [3, 3], S: [2, 2] }
  };
  var TXTMAX = { F: 9, W: 12, H: 12, S: 8 };
  var LBLMAX = { F: 18, W: 18, H: 18, S: 8 };

  function buildEditorPack(draft) {
    var clean = function (s) { return String(s || '').replace(/[^\x20-\x7a|~°À-ÿ]/g, '').trim(); };
    var layers = [];
    var M = MODELS[draft.m] || MODELS[2];
    M.slots.forEach(function (s, i) {
      var b = draft.b[i] || {};
      var k = KINDS[b.c] ? b.c : 'hora';
      var K = KINDS[k];
      var fList = (k === 'hora' && s[4] === 'S') ? ['bebas'] : K.fonts;
      var f = fList.indexOf(b.f) >= 0 ? b.f : fList[0];
      var lb = clean(b.l).slice(0, LBLMAX[s[4]]);
      var size = SZ[k + '.' + f][s[4]][lb ? 1 : 0];
      var col = ED_COLORS.some(function (c) { return c.v === b.k; }) ? b.k : '#f2eee6';
      var txt = k === 'texto' ? clean(b.t).slice(0, TXTMAX[s[4]]) : ((s[4] === 'S' && K.small) || K.t);
      var top = s[1] + (lb ? 24 : 0), h = s[3] - (lb ? 24 : 0);
      var fh = f === 'pixel' ? 8 * size : size;
      if (lb) layers.push({ type: 'text', x: s[0], y: s[1], font: 'pixel', size: 2, color: '#8c887f', text: lb });
      if (txt) layers.push({ type: 'text', x: s[0], y: top + ((h - fh) >> 1), font: f, size: size, color: col, text: txt });
    });
    var idSlug = clean(draft.n).toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '').slice(0, 14) || 'tela';
    return {
      format: 1,
      id: 'ed-' + idSlug,
      name: clean(draft.n).slice(0, 24) || (en ? 'My watch face' : 'Meu mostrador'),
      author: '',
      desc: en ? 'Built in the web simulator' : 'Feito no simulador web',
      bg: '#000000',
      layers: layers
    };
  }

  function initWorkbench() {
    var wb = document.getElementById('sim-workbench');
    if (!wb || typeof WebAssembly !== 'object') return;

    var canvas = document.getElementById('sim-canvas');
    var statusEl = document.getElementById('sim-status');
    var ramEl = document.getElementById('sim-ram');
    var btnPause = document.getElementById('sim-pause');
    var btnShot = document.getElementById('sim-shot');
    var errBox = document.getElementById('sim-json-err');
    var jsonArea = document.getElementById('sim-json-text');
    var appDataArea = document.getElementById('sim-appdata-text');
    var fieldsBadge = document.getElementById('sim-json-fields');
    var ramFill = document.getElementById('sim-ram-fill');
    var ramText = document.getElementById('sim-ram-text');

    var faces = window.BUILTIN_FACES || [];
    var catalogItems = [];

    var st = {
      tab: 'clock',         // 'clock' | 'editor'
      editorSub: 'visual',  // 'visual' | 'json'
      source: 'builtin',    // 'builtin' | 'pack'
      faceIdx: Math.min(1, faces.length - 1),
      pkgId: '',
      pkgName: '',
      pkgJson: '',
      pomoPhase: 0,         // 0=idle, 1=work, 2=short, 3=long
      pomoRun: true,
      pomoRem: 18 * 60000,
      pomoTot: 25 * 60000,
      pomoPauseBlink: false,
      celebrate: false,
      activity: 2,
      today: 3,
      dailyGoal: 8,
      streak: 5,
      useRealTime: true,
      hour: 14,
      min: 37,
      hour12: false,
      weatherKey: 'sun',
      fahr: false,
      lang: en ? 1 : 0,
      accent: '#ff5a47',
      warm: 0,
      lcdGreen: false,
      pausedAnim: still,
      ms: 0,
      spriteBytes: 0,
      fields: '',
      packOk: false,
      packErr: ''
    };

    var draft = { m: 2, n: '', b: [{ c: 'hora' }, { c: 'data' }, { c: 'temp' }] };
    var simRef = null;
    var lastTick = performance.now();

    function applyPackToSim(jsonStr) {
      st.pkgJson = jsonStr;
      if (!simRef) return;
      var res = simRef.loadPack(jsonStr);
      st.packOk = res.ok;
      st.packErr = res.err;
      st.spriteBytes = res.spriteBytes;
      st.fields = res.fields;
      if (res.ok) {
        st.source = 'pack';
        st.pomoPhase = 0;
        if (errBox) { errBox.hidden = true; errBox.textContent = ''; }
      } else {
        if (errBox) { errBox.hidden = false; errBox.textContent = res.err || 'JSON inválido'; }
      }
      updateRamUi();
    }

    function updateRamUi() {
      var used = st.packOk ? st.spriteBytes : 0;
      var pct = Math.min(100, Math.round(used * 100 / 8192));
      if (ramFill) {
        ramFill.style.width = pct + '%';
        ramFill.className = 'ram-fill' + (pct > 85 ? ' high' : pct > 60 ? ' mid' : '');
      }
      if (ramText) {
        ramText.textContent = used + ' / 8192 B (' + pct + '%)';
      }
      if (fieldsBadge) {
        fieldsBadge.textContent = st.fields
          ? (en ? 'External fields: ' : 'Campos externos: ') + st.fields
          : (en ? 'No external x.* fields' : 'Sem campos externos x.*');
      }
      if (ramEl) {
        if (st.source === 'pack' && st.packOk) {
          ramEl.textContent = (st.pkgName || 'JSON') + ' · ' + used + ' / 8192 B';
        } else if (st.pomoPhase > 0) {
          ramEl.textContent = 'Pomodoro · ' + formatMMSS(st.pomoRem);
        } else {
          var f = faces[st.faceIdx];
          ramEl.textContent = '#' + st.faceIdx + ' ' + (f ? f.name : '');
        }
      }
    }

    function renderScreen(forceFull) {
      if (!simRef || !canvas) return;
      applyEnv(simRef, {
        lang: st.lang,
        useRealTime: st.useRealTime,
        hour: st.hour,
        min: st.min,
        hour12: st.hour12,
        weatherKey: st.weatherKey,
        fahr: st.fahr,
        warm: st.warm,
        lcdGreen: st.lcdGreen,
        accent: st.accent
      });
      simRef.setMs(st.ms);
      if (st.pomoPhase > 0) {
        simRef.setPomodoro({
          phase: st.pomoPhase,
          running: st.pomoRun && !st.pomoPauseBlink,
          remainingMs: st.pomoRem,
          totalMs: st.pomoTot,
          cycleDone: 2,
          longEvery: 4,
          today: st.today,
          dailyGoal: st.dailyGoal,
          activity: st.activity,
          streak: st.streak,
          celebrate: st.celebrate
        });
      } else {
        simRef.setPomodoro({
          phase: 0,
          today: st.today,
          dailyGoal: st.dailyGoal,
          streak: st.streak,
          celebrate: false
        });
      }
      if (st.source === 'builtin' && st.pomoPhase === 0) {
        simRef.setTheme(st.faceIdx);
      } else if (st.source === 'pack' && st.pomoPhase === 0 && st.packOk) {
        simRef.setTheme(200);
      }
      simRef.renderToCanvas(canvas, !!forceFull);
      updateRamUi();
    }

    // ---- Tab switching ----
    var tabButtons = wb.querySelectorAll('[data-sim-tab]');
    var tabPanels = wb.querySelectorAll('[data-sim-panel]');
    function setTab(name) {
      st.tab = name;
      tabButtons.forEach(function (b) {
        var on = b.dataset.simTab === name;
        b.setAttribute('aria-pressed', String(on));
      });
      tabPanels.forEach(function (p) {
        p.hidden = p.dataset.simPanel !== name;
      });
      if (name === 'editor') {
        if (st.editorSub === 'visual') syncVisualPack(true);
        else if (jsonArea && jsonArea.value.trim()) {
          applyPackToSim(jsonArea.value);
          renderScreen(true);
        }
      }
    }
    tabButtons.forEach(function (b) {
      b.addEventListener('click', function () { setTab(b.dataset.simTab); });
    });

    // ---- Builtin grid ----
    var builtinWrap = document.getElementById('sim-builtins');
    var builtinBtns = [];
    function syncBuiltins() {
      builtinBtns.forEach(function (b, idx) {
        b.setAttribute('aria-pressed', String(st.source === 'builtin' && st.pomoPhase === 0 && st.faceIdx === idx));
      });
    }
    if (builtinWrap) {
      faces.forEach(function (f, idx) {
        var b = el('button', 'sim-pill', '#' + idx + ' ' + f.name);
        b.type = 'button';
        b.addEventListener('click', function () {
          st.source = 'builtin';
          st.faceIdx = idx;
          st.pomoPhase = 0;
          if (pkgSelect) pkgSelect.value = '';
          syncBuiltins();
          syncPomoBtns();
          renderScreen(true);
        });
        builtinWrap.appendChild(b);
        builtinBtns.push(b);
      });
    }

    // ---- Catalog dropdown (tab 1 & tab 3) ----
    var pkgSelect = document.getElementById('sim-pkg-select');
    var edPkgSelect = document.getElementById('sim-ed-load');
    function loadCatalogPackById(id, openInEditor) {
      var item = catalogItems.find(function (x) { return x.id === id; });
      if (!item) return Promise.resolve();
      return fetch(item.fileUrl).then(function (r) { return r.text(); }).then(function (txt) {
        st.pkgId = item.id;
        st.pkgName = item.name;
        if (jsonArea) jsonArea.value = txt;
        applyPackToSim(txt);
        syncBuiltins();
        syncPomoBtns();
        if (openInEditor) {
          setEditorSub('json');
        }
        renderScreen(true);
      });
    }
    if (pkgSelect) {
      pkgSelect.addEventListener('change', function () {
        if (!pkgSelect.value) return;
        loadCatalogPackById(pkgSelect.value, false);
      });
    }
    if (edPkgSelect) {
      edPkgSelect.addEventListener('change', function () {
        if (!edPkgSelect.value) return;
        loadCatalogPackById(edPkgSelect.value, true);
      });
    }

    // ---- Pomodoro controls ----
    var pomoWrap = document.getElementById('sim-pomo-phases');
    var pomoSpecs = [
      { key: 'off', pt: 'Relógio', en: 'Clock', phase: 0, run: false, rem: 0, tot: 0, cel: false },
      { key: 'work', pt: 'Foco', en: 'Focus', phase: 1, run: true, rem: 18 * 60000, tot: 25 * 60000, cel: false },
      { key: 'short', pt: 'Pausa', en: 'Break', phase: 2, run: true, rem: 4 * 60000, tot: 5 * 60000, cel: false },
      { key: 'long', pt: 'Pausa longa', en: 'Long break', phase: 3, run: true, rem: 12 * 60000, tot: 15 * 60000, cel: false },
      { key: 'pause', pt: 'Pausado', en: 'Paused', phase: 1, run: false, rem: 18 * 60000, tot: 25 * 60000, cel: false },
      { key: 'done', pt: 'Fim de fase', en: 'Phase done', phase: 2, run: true, rem: 5 * 60000, tot: 5 * 60000, cel: true }
    ];
    var pomoBtns = [];
    var activePomoKey = 'off';
    function syncPomoBtns() {
      pomoBtns.forEach(function (pair) {
        pair.b.setAttribute('aria-pressed', String(st.pomoPhase > 0 && activePomoKey === pair.k || (st.pomoPhase === 0 && pair.k === 'off')));
      });
    }
    if (pomoWrap) {
      pomoSpecs.forEach(function (sp) {
        var b = el('button', 'sim-pill', en ? sp.en : sp.pt);
        b.type = 'button';
        b.addEventListener('click', function () {
          activePomoKey = sp.key;
          st.pomoPhase = sp.phase;
          st.pomoRun = sp.run;
          st.pomoPauseBlink = sp.key === 'pause';
          st.pomoRem = sp.rem;
          st.pomoTot = sp.tot;
          st.celebrate = sp.cel;
          syncBuiltins();
          syncPomoBtns();
          renderScreen(true);
        });
        pomoWrap.appendChild(b);
        pomoBtns.push({ k: sp.key, b: b });
      });
    }

    var actWrap = document.getElementById('sim-activities');
    if (actWrap) {
      var actBtns = ACTIVITIES.map(function (a) {
        var b = el('button', 'sim-pill', en ? a.en : a.pt);
        b.type = 'button';
        b.setAttribute('aria-pressed', String(a.id === st.activity));
        b.addEventListener('click', function () {
          st.activity = a.id;
          actBtns.forEach(function (x, i) { x.setAttribute('aria-pressed', String(i === a.id)); });
          renderScreen(true);
        });
        actWrap.appendChild(b);
        return b;
      });
    }

    function bindRange(id, outId, formatFn, onChange) {
      var r = document.getElementById(id);
      var out = document.getElementById(outId);
      if (!r) return;
      var sync = function () {
        var v = +r.value;
        if (out) out.textContent = formatFn(v);
        return v;
      };
      sync();
      r.addEventListener('input', function () {
        onChange(sync());
        renderScreen(false);
      });
    }

    bindRange('sim-today', 'sim-today-val', function (v) { return v + ' / 8'; }, function (v) { st.today = v; });
    bindRange('sim-streak', 'sim-streak-val', function (v) { return v + (en ? ' d' : ' d'); }, function (v) { st.streak = v; });

    // ---- Time & Environment ----
    var realTimeChk = document.getElementById('sim-real-time');
    var hourRange = document.getElementById('sim-hour');
    var hourVal = document.getElementById('sim-hour-val');
    function syncHourText() {
      if (!hourRange || !hourVal) return;
      var mins = +hourRange.value;
      st.hour = Math.floor(mins / 60);
      st.min = mins % 60;
      hourVal.textContent = String(st.hour).padStart(2, '0') + ':' + String(st.min).padStart(2, '0');
    }
    if (realTimeChk && hourRange) {
      var d0 = new Date();
      hourRange.value = d0.getHours() * 60 + d0.getMinutes();
      syncHourText();
      realTimeChk.addEventListener('change', function () {
        st.useRealTime = realTimeChk.checked;
        hourRange.disabled = st.useRealTime;
        renderScreen(true);
      });
      hourRange.disabled = realTimeChk.checked;
      hourRange.addEventListener('input', function () {
        st.useRealTime = false;
        realTimeChk.checked = false;
        hourRange.disabled = false;
        syncHourText();
        renderScreen(false);
      });
    }

    var wxWrap = document.getElementById('sim-weather');
    if (wxWrap) {
      var wxBtns = Object.keys(WEATHER_PRESETS).map(function (k) {
        var p = WEATHER_PRESETS[k];
        var b = el('button', 'sim-pill', en ? p.en : p.pt);
        b.type = 'button';
        b.setAttribute('aria-pressed', String(k === st.weatherKey));
        b.addEventListener('click', function () {
          st.weatherKey = k;
          wxBtns.forEach(function (x, i) {
            x.setAttribute('aria-pressed', String(Object.keys(WEATHER_PRESETS)[i] === k));
          });
          renderScreen(true);
        });
        wxWrap.appendChild(b);
        return b;
      });
    }

    var langSel = document.getElementById('sim-lang');
    if (langSel) {
      langSel.value = String(st.lang);
      langSel.addEventListener('change', function () {
        st.lang = +langSel.value;
        renderScreen(true);
      });
    }

    var fahrChk = document.getElementById('sim-fahr');
    if (fahrChk) {
      fahrChk.addEventListener('change', function () {
        st.fahr = fahrChk.checked;
        renderScreen(true);
      });
    }

    var h12Chk = document.getElementById('sim-h12');
    if (h12Chk) {
      h12Chk.addEventListener('change', function () {
        st.hour12 = h12Chk.checked;
        renderScreen(true);
      });
    }

    var lcdChk = document.getElementById('sim-lcd-green');
    if (lcdChk) {
      lcdChk.addEventListener('change', function () {
        st.lcdGreen = lcdChk.checked;
        renderScreen(false);
      });
    }

    bindRange('sim-warm', 'sim-warm-val', function (v) { return v + '%'; }, function (v) { st.warm = v; });

    var accentWrap = document.getElementById('sim-accents');
    if (accentWrap) {
      var SWATCHES = ['#ff5a47', '#f2eee6', '#46d27e', '#4f8dff', '#ffb020', '#e86bff'];
      var swBtns = SWATCHES.map(function (hex) {
        var b = el('button', 'sim-swatch');
        b.type = 'button';
        b.style.background = hex;
        b.setAttribute('aria-label', hex);
        b.setAttribute('aria-pressed', String(hex === st.accent));
        b.addEventListener('click', function () {
          st.accent = hex;
          swBtns.forEach(function (x, i) { x.setAttribute('aria-pressed', String(SWATCHES[i] === hex)); });
          renderScreen(true);
        });
        accentWrap.appendChild(b);
        return b;
      });
    }

    // ---- Tab 3: Editor visual & JSON ----
    var edSubBtns = wb.querySelectorAll('[data-ed-sub]');
    var edVisualEl = document.getElementById('sim-ed-visual');
    var edJsonEl = document.getElementById('sim-ed-json');

    function setEditorSub(sub) {
      st.editorSub = sub;
      edSubBtns.forEach(function (b) { b.setAttribute('aria-pressed', String(b.dataset.edSub === sub)); });
      if (edVisualEl) edVisualEl.hidden = sub !== 'visual';
      if (edJsonEl) edJsonEl.hidden = sub !== 'json';
      if (sub === 'visual') syncVisualPack(true);
    }
    edSubBtns.forEach(function (b) {
      b.addEventListener('click', function () { setEditorSub(b.dataset.edSub); });
    });

    function syncVisualPack(load) {
      var pack = buildEditorPack(draft);
      var txt = JSON.stringify(pack, null, 2);
      st.pkgName = pack.name;
      if (jsonArea) jsonArea.value = txt;
      if (load && simRef) {
        applyPackToSim(txt);
        renderScreen(true);
      }
    }

    function drawVisualForm() {
      if (!edVisualEl) return;
      edVisualEl.innerHTML = '';

      var mRow = el('div', 'sim-pills');
      MODELS.forEach(function (M, idx) {
        var b = el('button', 'sim-pill', en ? M.en : M.pt);
        b.type = 'button';
        b.setAttribute('aria-pressed', String(idx === draft.m));
        b.addEventListener('click', function () {
          draft.m = idx;
          drawVisualForm();
          syncVisualPack(true);
        });
        mRow.appendChild(b);
      });
      edVisualEl.append(el('div', 'sim-lbl', en ? 'Layout' : 'Modelo'), mRow);

      MODELS[draft.m].slots.forEach(function (slot, idx) {
        var b = draft.b[idx] = draft.b[idx] || { c: 'texto' };
        var k = KINDS[b.c] ? b.c : 'hora';
        var box = el('div', 'ed-block');
        box.appendChild(el('strong', null, (en ? 'Block ' : 'Bloco ') + (idx + 1)));
        var grid = el('div', 'ed-grid');

        var mkSel = function (lbl, opts, val, onChg) {
          var w = el('label', 'ed-field', lbl);
          var s = el('select');
          opts.forEach(function (o) {
            var op = el('option', null, o[1]);
            op.value = o[0];
            op.selected = o[0] === val;
            s.appendChild(op);
          });
          s.addEventListener('change', function () { onChg(s.value); });
          w.appendChild(s);
          grid.appendChild(w);
        };

        var mkInp = function (lbl, val, max, ph, onInp) {
          var w = el('label', 'ed-field', lbl);
          var inp = el('input');
          inp.type = 'text';
          inp.maxLength = max;
          inp.value = val || '';
          inp.placeholder = ph;
          inp.addEventListener('input', function () { onInp(inp.value); });
          w.appendChild(inp);
          grid.appendChild(w);
        };

        mkSel(en ? 'Shows' : 'Mostra', Object.keys(KINDS).map(function (kk) {
          return [kk, en ? KINDS[kk].en : KINDS[kk].pt];
        }), k, function (v) { b.c = v; drawVisualForm(); syncVisualPack(true); });

        var fOpts = (k === 'hora' && slot[4] === 'S') ? ['bebas'] : KINDS[k].fonts;
        if (fOpts.length > 1) {
          mkSel(en ? 'Font' : 'Fonte', [
            ['bebas', en ? 'Large numbers' : 'Números grandes'],
            ['pixel', 'Pixel']
          ], fOpts.indexOf(b.f) >= 0 ? b.f : fOpts[0], function (v) {
            b.f = v; syncVisualPack(true);
          });
        }

        mkSel(en ? 'Color' : 'Cor', ED_COLORS.map(function (c) {
          return [c.v, en ? c.en : c.pt];
        }), ED_COLORS.some(function (c) { return c.v === b.k; }) ? b.k : '#f2eee6', function (v) {
          b.k = v; syncVisualPack(true);
        });

        if (k === 'texto') {
          mkInp(en ? 'Text' : 'Texto', b.t, TXTMAX[slot[4]], en ? 'e.g. HELLO' : 'ex.: BOM DIA', function (v) {
            b.t = v; syncVisualPack(true);
          });
        }
        mkInp(en ? 'Label' : 'Rótulo', b.l, LBLMAX[slot[4]], en ? 'optional' : 'opcional', function (v) {
          b.l = v; syncVisualPack(true);
        });

        box.appendChild(grid);
        edVisualEl.appendChild(box);
      });

      var nameRow = el('label', 'ed-field', en ? 'Face name' : 'Nome do mostrador');
      var nameInp = el('input');
      nameInp.type = 'text';
      nameInp.maxLength = 24;
      nameInp.value = draft.n || '';
      nameInp.placeholder = en ? 'My watch face' : 'Meu mostrador';
      nameInp.addEventListener('input', function () {
        draft.n = nameInp.value;
        syncVisualPack(false);
      });
      nameRow.appendChild(nameInp);
      edVisualEl.appendChild(nameRow);
    }
    drawVisualForm();

    var jsonDebounce = null;
    if (jsonArea) {
      jsonArea.addEventListener('input', function () {
        clearTimeout(jsonDebounce);
        jsonDebounce = setTimeout(function () {
          applyPackToSim(jsonArea.value);
          if (st.packOk) renderScreen(true);
        }, 180);
      });
    }

    var fileInp = document.getElementById('sim-json-file');
    if (fileInp) {
      fileInp.addEventListener('change', function () {
        var f = fileInp.files && fileInp.files[0];
        if (!f) return;
        f.text().then(function (txt) {
          st.pkgName = f.name.replace(/\.json$/i, '');
          if (jsonArea) jsonArea.value = txt;
          setEditorSub('json');
          applyPackToSim(txt);
          if (st.packOk) renderScreen(true);
        });
      });
    }

    if (appDataArea) {
      var appDebounce = null;
      appDataArea.addEventListener('input', function () {
        clearTimeout(appDebounce);
        appDebounce = setTimeout(function () {
          if (!simRef) return;
          var val = appDataArea.value.trim();
          if (!val) {
            simRef.clearAppData();
            renderScreen(true);
            return;
          }
          try {
            var parsed = JSON.parse(val);
            simRef.clearAppData();
            var r = simRef.putAppData(parsed);
            if (!r.ok && errBox) {
              errBox.hidden = false;
              errBox.textContent = 'appData: ' + r.err;
            } else if (errBox && st.packOk) {
              errBox.hidden = true;
            }
            renderScreen(true);
          } catch (e) {
            if (errBox) { errBox.hidden = false; errBox.textContent = 'appData JSON inválido'; }
          }
        }, 200);
      });
    }

    var dlBtn = document.getElementById('sim-json-dl');
    if (dlBtn) {
      dlBtn.addEventListener('click', function () {
        var txt = (jsonArea && jsonArea.value) || JSON.stringify(buildEditorPack(draft), null, 2);
        var blob = new Blob([txt], { type: 'application/json' });
        var a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        var fname = 'mostrador.json';
        try { var j = JSON.parse(txt); if (j && j.id) fname = j.id + '.json'; } catch (e) {}
        a.download = fname;
        a.click();
        setTimeout(function () { URL.revokeObjectURL(a.href); }, 4000);
      });
    }

    if (btnPause) {
      var syncPauseLabel = function () {
        btnPause.textContent = st.pausedAnim
          ? (en ? 'Resume' : 'Retomar')
          : (en ? 'Pause' : 'Pausar');
      };
      syncPauseLabel();
      btnPause.addEventListener('click', function () {
        st.pausedAnim = !st.pausedAnim;
        syncPauseLabel();
      });
    }

    if (btnShot) {
      btnShot.addEventListener('click', function () {
        if (!canvas) return;
        var a = document.createElement('a');
        a.href = canvas.toDataURL('image/png');
        a.download = (st.source === 'pack' && st.pkgId ? st.pkgId : 'smalltv-' + st.faceIdx) + '.png';
        a.click();
      });
    }

    // Fetch catalog items for selectors
    fetch(root + 'catalog/index.json', { cache: 'no-cache' })
      .then(function (r) { return r.ok ? r.json() : Promise.reject(); })
      .then(function (data) {
        var base = new URL(root + 'catalog/index.json', location.href);
        var arr = Array.isArray(data) ? data : (data.faces || []);
        catalogItems = arr.filter(function (f) { return f && f.id && f.file; }).map(function (f) {
          return {
            id: f.id,
            name: (en && f.name_en) || f.name,
            fileUrl: new URL(f.file, base).href
          };
        });
        [pkgSelect, edPkgSelect].forEach(function (sel) {
          if (!sel) return;
          catalogItems.forEach(function (item) {
            var opt = el('option', null, item.name);
            opt.value = item.id;
            sel.appendChild(opt);
          });
        });
        var q = new URLSearchParams(location.search);
        var pkg = q.get('pkg');
        if (pkg && simRef) {
          if (pkgSelect) pkgSelect.value = pkg;
          loadCatalogPackById(pkg, location.hash === '#editor');
        }
      }).catch(function () {});

    // Read query params and hash
    var params = new URLSearchParams(location.search);
    if (params.has('face')) {
      var fi = parseInt(params.get('face'), 10);
      if (!isNaN(fi) && fi >= 0 && fi < faces.length) st.faceIdx = fi;
    }

    getSim().then(function (sim) {
      simRef = sim;
      if (statusEl) statusEl.textContent = en ? 'WebAssembly · C++' : 'WebAssembly · C++ real';
      syncBuiltins();
      syncPomoBtns();

      if (location.hash === '#editor') {
        setTab('editor');
      } else if (params.get('pkg') && catalogItems.length) {
        if (pkgSelect) pkgSelect.value = params.get('pkg');
        loadCatalogPackById(params.get('pkg'), false);
      } else {
        renderScreen(true);
      }

      setInterval(function () {
        if (document.hidden || st.pausedAnim) {
          lastTick = performance.now();
          return;
        }
        var now = performance.now();
        var dt = Math.min(200, now - lastTick);
        lastTick = now;
        st.ms = (st.ms + dt) | 0;
        if (st.pomoPhase > 0 && st.pomoRun && !st.celebrate) {
          st.pomoRem = st.pomoRem > dt ? st.pomoRem - dt : st.pomoTot;
        }
        if (st.pomoPhase > 0 || st.source === 'pack' || (st.ms % 200) < 55) {
          renderScreen(false);
        }
      }, 50);
    }).catch(function () {
      if (statusEl) statusEl.textContent = en ? 'Failed to load WebAssembly simulator' : 'Falha ao carregar o simulador WebAssembly';
    });
  }

  document.addEventListener('DOMContentLoaded', function () {
    // o hero só baixa o .wasm depois que a página carregou; até lá fica o GIF
    if (document.readyState === 'complete') initHero();
    else window.addEventListener('load', initHero, { once: true });
    initGalleryZoomHook();
    initWorkbench();
  });
})();
