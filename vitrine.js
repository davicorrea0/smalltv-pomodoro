// Cartões da grade "Uma tela para cada momento" (index.html e en/index.html): cada tela é o firmware de verdade rodando em
// WebAssembly (o mesmo simulador do relógio do topo), desenhada num canvas por cima do PNG, que fica como reserva.
// Só desenha os cartões que estão na tela, devagar; com "reduzir movimento" desenha uma vez e para.
(function () {
  'use strict';
  var root = window.SITE_ROOT || '', en = window.SITE_LANG === 'en';
  var still = !!(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);
  var cards = [].slice.call(document.querySelectorAll('.vt-tela[data-tela]'));
  if (!cards.length || typeof WebAssembly !== 'object' || !window.SmallTVSim) return;

  var TK = { tk_c5: '42', tk_c5r: '2h13', tk_c7: '71% 3d', tk_x5: '63', tk_x5r: '3h20', tk_x7: '12% 5d' };
  var MU = { mu_st: 'PLAY', mu_tit: 'Time', mu_art: 'Pink Floyd', mu_pos: 142, mu_dur: 413 };
  var LV = { lv_est: 'LAVANDO', lv_txt: 'ENXAGUE', lv_pct: 70, lv_min: 18 };
  var LOJA = ['globo', 'gato-soneca', 'aquario', 'inverno'];
  var SPEC = {
    relogio:   { kind: 'builtin', face: 5, wx: 'sun' },
    foco:      { alt: [{ kind: 'pomo', phase: 1, rem: 18 * 60000, tot: 25 * 60000 }, { kind: 'pomo', phase: 2, rem: 4 * 60000, tot: 5 * 60000 }] },
    clima:     { kind: 'builtin', face: 8, wx: 'rain' },
    tomatinho: { kind: 'builtin', face: 1, wx: 'sun' },
    musica:    { kind: 'app', id: 'musica-player', data: MU, live: { mu_pos: [1, 0, 413] } },
    ia:        { kind: 'app', id: 'tokensmall-trio', data: TK },
    casa:      { kind: 'app', id: 'casa-lavadora', data: LV },
    loja:      { kind: 'pack', id: 'globo' }
  };
  var WX = {
    sun:  { t: 23.4, tmin: 14.2, tmax: 27.1, hum: 44, code: 1, day: true, rainIn: 0 },
    rain: { t: 19.0, tmin: 15.0, tmax: 21.0, hum: 86, code: 61, day: true, rainIn: 0 }
  };

  var texts = {}, pending = {}, current = null, sim = null;
  function fetchPack(id) {
    if (id in texts || pending[id]) return;
    var dir = /^(casa|musica|tokensmall)/.test(id) ? 'miniapps/' : 'catalog/';
    pending[id] = fetch(root + dir + id + '.json').then(function (r) { return r.ok ? r.text() : null; })
      .then(function (t) { texts[id] = t; }, function () { texts[id] = null; });
  }

  var items = cards.map(function (box) {
    var canvas = document.createElement('canvas');
    canvas.width = 240; canvas.height = 240;
    canvas.className = 'px';
    canvas.setAttribute('aria-hidden', 'true');
    box.appendChild(canvas);
    var it = { box: box, canvas: canvas, spec: SPEC[box.dataset.tela], seen: false, last: 0, on: false };
    if (!it.spec) return null;
    if ('IntersectionObserver' in window) {
      new IntersectionObserver(function (es) { it.seen = es[0].isIntersecting; if (it.seen) { it.last = 0; } }, { rootMargin: '80px' }).observe(box);
    } else it.seen = true;
    return it;
  }).filter(Boolean);

  function paint(it, now) {
    var sp = it.spec, id;
    if (sp.alt) sp = sp.alt[still ? 0 : Math.floor(now / 4500) % sp.alt.length];
    id = sp.id;
    if (sp.kind === 'pack') id = LOJA[Math.floor(now / 4500) % LOJA.length];
    if (id) { fetchPack(id); if (!texts[id]) return false; }
    sim.setLang(en ? 1 : 0);
    sim.setTime(new Date(), {});
    sim.setAccentHex('#ff5a47');
    var w = WX[sp.wx || 'sun'];
    sim.setWeather({ on: true, t: w.t, tmin: w.tmin, tmax: w.tmax, hum: w.hum, code: w.code, day: w.day, rainIn: w.rainIn });
    sim.setDisplay({ warm: 0, lcdGreen: false, brightness: 100 });
    sim.setMs(now | 0);
    if (sp.kind === 'pack' || sp.kind === 'app') {
      if (current !== id) {
        var r = sim.loadPack(texts[id]);
        if (!r.ok) { texts[id] = null; return false; }
        current = id;
      }
      sim.clearAppData();
      if (sp.kind === 'app') {
        // os dados são reenviados a cada quadro, o que zera o relógio do 'live': o valor corrente é calculado aqui
        var vals = {}, k;
        for (k in sp.data) vals[k] = sp.data[k];
        for (k in sp.live || {}) vals[k] = (sp.data[k] + Math.floor(now / 1000) * sp.live[k][0]) % sp.live[k][2];
        var env = { ttl: 3600, values: vals };
        if (sp.live) env.live = sp.live;
        sim.putAppData(env);
      }
      sim.setPomodoro({ phase: 0, today: 3, dailyGoal: 8, streak: 5 });
    } else {
      if (current) { sim.unloadPack(); current = null; }
      sim.clearAppData();
      if (sp.kind === 'pomo') {
        var left = Math.max(1000, sp.rem - (now % (sp.rem - 1000)));
        sim.setPomodoro({ phase: sp.phase, running: true, remainingMs: left, totalMs: sp.tot, cycleDone: 2, longEvery: 4, today: 3, dailyGoal: 8, activity: 2, streak: 5, celebrate: false });
      } else {
        sim.setPomodoro({ phase: 0, today: 3, dailyGoal: 8, streak: 5 });
        sim.setTheme(sp.face);
      }
    }
    sim.renderToCanvas(it.canvas, true);
    if (!it.on) { it.on = true; it.canvas.classList.add('on'); }
    return true;
  }

  window.SmallTVSim.create(root + 'sim/smalltv-sim.wasm?v=82f2a221').then(function (s) {
    sim = s;
    var t0 = performance.now();
    if (still) {
      var tries = 0, tick = setInterval(function () {
        var all = true;
        items.forEach(function (it) { if (!it.on && !paint(it, 3000)) all = false; });
        if (all || ++tries > 40) clearInterval(tick);
      }, 250);
      return;
    }
    var rr = 0;
    setInterval(function () {
      if (document.hidden) return;
      var now = performance.now() - t0, n = items.length, done = 0;
      for (var k = 0; k < n && done < 2; k++) {
        var it = items[(rr + k) % n];
        if (!it.seen || now - it.last < 160) continue;
        it.last = now;
        paint(it, now);
        done++;
        rr = (rr + k + 1) % n;
        break;
      }
    }, 50);
  }).catch(function () { /* sem WebAssembly: ficam os PNGs */ });
})();
