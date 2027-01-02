// Loja (protótipo): mostradores do catálogo e embutidos, miniapps, e uma prévia ao vivo no detail que roda o
// firmware em WebAssembly (sim/smalltv-wasm.js), com clima, hora, focos, Pomodoro e os estados de exemplo dos miniapps.
(function () {
  var root = window.SITE_ROOT || '', en = window.SITE_LANG === 'en';
  function T(pt, ing) { return en ? ing : pt; }
  var still = window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches;
  var FW_ATUAL = '1.27.0';
  // protótipo: simulador e prévias da 1.27.1 (ícone do clima animado nos pacotes de clima)
  var WASM = root + 'proto/sim1271/smalltv-sim.wasm?v=1271a';
  var V1271 = { 'bebas-gigante': 1, pilula: 1, infografico: 1, modular: 1, bento: 1 };
  var ARQ1271 = { bento: 1, 'bebas-gigante': 1 };  // pacotes que mudaram na 1.27.1 (Bebas: máxima/mínima numa linha)
  var NOVOS = ['aquario', 'fogueira', 'inverno', 'gato-soneca', 'astronauta', 'janela'];
  var DESTAQUE = NOVOS.concat(['globo', 'quartinho', 'koi', 'odisseia-estelar']);
  var ESTILOS = en ? [['all', 'All'], ['anim', 'Animated'], ['pixel', 'Pixel art'], ['digital', 'Digital'], ['analogico', 'Analog'], ['retro', 'Retro'], ['esportivo', 'Sporty'], ['builtin', 'On the clock']]
    : [['all', 'Todos'], ['anim', 'Animados'], ['pixel', 'Pixel art'], ['digital', 'Digital'], ['analogico', 'Analógico'], ['retro', 'Retrô'], ['esportivo', 'Esportivo'], ['builtin', 'Já no relógio']];
  var ESTILO_APP = { vidro: T('Vidro', 'Glass'), player: 'Player', mini: 'Mini', trio: 'Trio', arcade: 'Arcade', 'clawd-rosto': T('Rosto do Clawd', 'Clawd face'), clawd: 'Clawd', codex: 'Codex', 'clawd-mesa': T('Clawd na mesa', 'Clawd at the desk'), combinado: T('Claude e Codex', 'Claude and Codex') };
  var LCD = [6, 10];  // embutidos com o tom verde
  var WX = {
    sol: { n: T('Sol', 'Sun'), t: 23.4, tmin: 14, tmax: 27, hum: 44, code: 1, rainIn: 0 },
    chuva: { n: T('Chuva', 'Rain'), t: 19, tmin: 15, tmax: 21, hum: 86, code: 61, rainIn: 0 },
    tempestade: { n: T('Tempestade', 'Storm'), t: 18, tmin: 14, tmax: 20, hum: 94, code: 95, rainIn: 5 },
    frio: { n: T('Frio', 'Cold'), t: 8, tmin: 4, tmax: 12, hum: 65, code: 3, rainIn: 0 },
    neve: { n: T('Neve', 'Snow'), t: -2, tmin: -5, tmax: 1, hum: 80, code: 71, rainIn: 0 }
  };
  var HORAS = { manha: { n: T('Manhã', 'Morning'), h: 8, m: 14, day: true }, tarde: { n: T('Tarde', 'Afternoon'), h: 14, m: 37, day: true }, noite: { n: T('Noite', 'Night'), h: 21, m: 41, day: false } };
  var FOCOS = { 0: T('Nenhum', 'None'), 3: T('3 de 8', '3 of 8'), 8: T('Meta batida', 'Goal reached') };

  var faces = [], packs = [], apps = [], estilo = 'all', ordem = 'novos', q = '';
  var $ = function (id) { return document.getElementById(id); };
  function el(t, c, x) { var e = document.createElement(t); if (c) e.className = c; if (x != null) e.textContent = x; return e; }
  function norm(s) { return String(s || '').toLowerCase().normalize('NFD').replace(/[̀-ͯ]/g, ''); }
  function kb(n) { return (n / 1024).toLocaleString('pt-BR', { maximumFractionDigits: 1 }) + ' KB'; }
  function img(src, alt) { var i = new Image(240, 240); i.src = src; i.alt = alt || ''; i.loading = 'lazy'; i.decoding = 'async'; return i; }
  function verNum(v) { return String(v || '0').split('.').reduce(function (a, x) { return a * 1000 + (+x || 0); }, 0); }
  function curta(v) { return String(v).replace(/\.0$/, ''); }
  var cache = {};
  function texto(url) { return cache[url] || (cache[url] = fetch(url).then(function (r) { if (!r.ok) throw new Error(url); return r.text(); })); }

  // ---------- ranking ----------
  // Cada mostrador tem um arquivinho num release fixo do GitHub, e o GitHub soma quantas vezes ele foi baixado. Ao
  // baixar um mostrador, a loja também busca o arquivinho dele: sem cookie, sem identificador e sem dizer de que página veio.
  // Conta uma vez por navegador, por dia. A loja mostra só a ordem, e só com downloads suficientes.
  var RANK_REPO = 'davicorrea0/smalltv-pomodoro', RANK_TAG = 'contador-mostradores', RANK_MIN = 20, RANK_TOP = 3;
  var rank = {};
  function contaDownload(id) {
    try {
      if (navigator.globalPrivacyControl || navigator.doNotTrack === '1') return;
      var hoje = new Date().toISOString().slice(0, 10), v = JSON.parse(localStorage.getItem('lj-baixados') || '{}');
      if (v.dia !== hoje) v = { dia: hoje, ids: [] };
      if (v.ids.indexOf(id) >= 0) return;
      v.ids.push(id);
      localStorage.setItem('lj-baixados', JSON.stringify(v));
      fetch('https://github.com/' + RANK_REPO + '/releases/download/' + RANK_TAG + '/' + encodeURIComponent(id) + '.txt',
        { mode: 'no-cors', credentials: 'omit', referrerPolicy: 'no-referrer', cache: 'no-store', keepalive: true }).catch(function () {});
    } catch (e) { /* sem localStorage ou sem rede: o download segue normal */ }
  }
  function leRanking() {
    return fetch('https://api.github.com/repos/' + RANK_REPO + '/releases/tags/' + RANK_TAG)
      .then(function (r) { return r.ok ? r.json() : Promise.reject(r.status); })
      .then(function (rel) {
        var l = (rel.assets || []).map(function (a) { return { id: a.name.replace(/\.txt$/, ''), n: a.download_count }; })
          .filter(function (a) { return a.n >= RANK_MIN && packs.some(function (p) { return p.id === a.id; }); })
          .sort(function (a, b) { return b.n - a.n || (a.id < b.id ? -1 : 1); });
        if (l.length < RANK_TOP) return;  // poucos dados: uma ordem com dois ou três downloads não diz nada
        l.forEach(function (a, i) { rank[a.id] = i + 1; });
        var o = el('option', null, T('Mais baixados', 'Most downloaded')); o.value = 'baixados';
        $('lj-ord').appendChild(o);
        desenha();
      }).catch(function () {});
  }

  // ---------- prévia ao vivo ----------
  var simP = null, SIM = null;
  function getSim() {
    if (!simP) simP = window.SmallTVSim.create(WASM).then(function (s) { SIM = s; s.setLang(en ? 1 : 0); s.setCity('Florianopolis'); return s; });
    return simP;
  }
  var pv = null, raf = 0, t0 = 0, lastStep = -1, queue = [], lastQ = 0, ctx = null, token = 0;

  function aplicaPomo(el) {
    if (pv.pomo) SIM.setPomodoro({ phase: 1, running: true, remainingMs: Math.max(0, 18 * 60000 + 31000 - el), totalMs: 25 * 60000, cycleDone: 1, longEvery: 4, today: pv.focos, dailyGoal: 8, activity: 2, streak: 5 });
    else SIM.setPomodoro({ phase: 0, today: pv.focos, dailyGoal: 8, streak: 5 });
  }
  function aplicaAmbiente() {
    var w = WX[pv.wx], h = HORAS[pv.hora];
    SIM.setWeather({ on: true, t: w.t, tmin: w.tmin, tmax: w.tmax, hum: w.hum, code: w.code, day: h.day, rainIn: w.rainIn, fahr: false });
    SIM.setDisplay({ warm: 0, lcdGreen: !!pv.lcd, brightness: 100 });
    SIM.setAccentHex(pv.cor || '#f2f2f2');
  }
  function passo(el, full) {
    var h = HORAS[pv.hora];
    SIM.setTime(new Date(new Date(2026, 10, 16, h.h, h.m, 55).getTime() + el), { hour12: !!pv.h12 });
    SIM.setMs((1000 + el) >>> 0);
    aplicaPomo(el);
    if (!(pv.item.builtin && pv.item.idx === 5)) {  // só o Flip tem quadros intermediários que valem mostrar
      SIM.render(full || pv.item.kind === 'app');  // miniapps: a capa de exemplo do simulador cobre a tela toda, então redesenha tudo
      ctx.putImageData(new ImageData(new Uint8ClampedArray(SIM.rgba()), 240, 240), 0, 0);
      return;
    }
    var fr = SIM.renderFrames(full);
    if (fr.length > 2) {  // o giro das plaquinhas do Flip: toca os quadros guardados
      queue = fr.filter(function (f, k) { return k % 2 === 0 || k === fr.length - 1; });
      ctx.putImageData(queue.shift(), 0, 0); lastQ = performance.now();
    } else ctx.putImageData(fr[fr.length - 1], 0, 0);
  }
  function loop(now) {
    raf = requestAnimationFrame(loop);
    if (document.hidden || !pv) return;
    if (queue.length) { if (now - lastQ >= 40) { ctx.putImageData(queue.shift(), 0, 0); lastQ = now; } return; }
    var el = now - t0, st = Math.floor(el / 100);
    if (st === lastStep) return;
    lastStep = st; passo(el, false);
  }
  function carregaItem() {
    var meu = ++token, it = pv.item;
    var dados = it.builtin ? Promise.resolve(null) : texto(it.file);
    var est = it.kind === 'app' ? texto(root + 'miniapps/estados/' + it.id + '.json').then(JSON.parse).catch(function () { return null; }) : Promise.resolve(null);
    return Promise.all([getSim(), dados, est]).then(function (r) {
      if (meu !== token) return;
      if (it.kind === 'app' && r[2] && !pv.estados) { pv.estados = r[2].estados; if (pv.estado == null) pv.estado = r[2].capa || 0; controles(); }
      SIM.clearAppData();
      if (it.builtin) { SIM.unloadPack(); SIM.setTheme(it.idx); }
      else {
        var ok = SIM.loadPack(r[1]);
        if (!ok.ok) throw new Error(ok.err);
        SIM.setCoverGlass(it.id === 'musica-vidro');
        enviaEstado();
      }
      aplicaAmbiente();
      $('lj-live').hidden = false; $('lj-s-img').hidden = true;
      queue = []; passo(performance.now() - t0, true);
      if (!raf && !still) raf = requestAnimationFrame(loop);
    }).catch(function () { $('lj-live').hidden = true; $('lj-s-img').hidden = false; $('lj-ctl').hidden = true; });
  }
  function enviaEstado() {
    if (!pv.estados) return;
    SIM.clearAppData();
    var e = pv.estados[pv.estado] || pv.estados[0];
    (e.envios || []).forEach(function (x) { var o = { ttl: 86400, values: x.values }; if (x.live) o.live = x.live; SIM.putAppData(o); });
  }
  function muda(k, v) {
    pv[k] = v;
    if (!SIM) return;
    if (k === 'estado') enviaEstado();
    aplicaAmbiente();
    queue = []; passo(performance.now() - t0, true);
    controles();
  }
  function para() { if (raf) cancelAnimationFrame(raf); raf = 0; pv = null; token++; queue = []; }

  // ---------- controles ao lado da prévia ----------
  function linha(rotulo, opcoes, chave) {
    var d = el('div', 'lj-row'); d.appendChild(el('span', 'lb', rotulo));
    var g = el('div', 'seg');
    opcoes.forEach(function (o) {
      var b = el('button', null, o[1]); b.type = 'button';
      b.setAttribute('aria-pressed', String(pv[chave]) === String(o[0]));
      b.onclick = function () { muda(chave, o[0]); };
      g.appendChild(b);
    });
    d.appendChild(g); return d;
  }
  function controles() {
    var c = $('lj-ctl'); c.textContent = ''; c.hidden = false;
    var it = pv.item;
    if (it.kind === 'app') {
      if (pv.estados) c.appendChild(linha(T('Situação', 'State'), pv.estados.map(function (e, i) { return [i, (en && e.en) || e.n]; }), 'estado'));
      c.appendChild(linha(T('Hora', 'Time'), Object.keys(HORAS).map(function (k) { return [k, HORAS[k].n]; }), 'hora'));
      return;
    }
    c.appendChild(linha(T('Clima', 'Weather'), Object.keys(WX).map(function (k) { return [k, WX[k].n]; }), 'wx'));
    c.appendChild(linha(T('Hora', 'Time'), Object.keys(HORAS).map(function (k) { return [k, HORAS[k].n]; }), 'hora'));
    c.appendChild(linha(T('Focos do dia', 'Focus today'), Object.keys(FOCOS).map(function (k) { return [+k, FOCOS[k]]; }), 'focos'));
    c.appendChild(linha('Pomodoro', [[false, T('Parado', 'Stopped')], [true, T('Em foco', 'Focusing')]], 'pomo'));
    if (it.builtin) {
      c.appendChild(linha(T('Formato', 'Format'), [[false, '24 h'], [true, '12 h']], 'h12'));
      if (LCD.indexOf(it.idx) >= 0) c.appendChild(linha(T('Tom verde', 'Green tint'), [[false, T('Desligado', 'Off')], [true, T('Ligado', 'On')]], 'lcd'));
      else {
        var d = el('div', 'lj-row'); d.appendChild(el('span', 'lb', T('Cor dos números', 'Digit color')));
        var g = el('div', 'seg cores');
        ['#f2f2f2', '#ff5a47', '#60c454', '#4aa3ff', '#ffc23d', '#c08bff'].forEach(function (h) {
          var b = el('button', 'cor'); b.type = 'button'; b.style.background = h; b.setAttribute('aria-label', T('Cor ', 'Color ') + h);
          b.setAttribute('aria-pressed', (pv.cor || '#f2f2f2') === h); b.onclick = function () { muda('cor', h); };
          g.appendChild(b);
        });
        d.appendChild(g); c.appendChild(d);
      }
    }
  }

  // ---------- detalhe ----------
  function fact(k, v, cls) { var dl = $('lj-s-facts'); dl.appendChild(el('dt', null, k)); dl.appendChild(el('dd', cls, v)); }
  function abrir(it, grupo) {
    para();
    pv = { item: it, wx: 'sol', hora: 'tarde', focos: 3, pomo: false, lcd: false, cor: null, h12: false, estado: null, estados: null };
    $('lj-s-img').src = it.anim && !still ? it.anim : it.preview; $('lj-s-img').alt = T('Prévia de ', 'Preview of ') + it.name;
    $('lj-s-img').hidden = false; $('lj-live').hidden = true;
    $('lj-s-name').textContent = grupo && grupo.itens.length > 1 ? grupo.nome + ': ' + it.estilo : it.name;
    var por = $('lj-s-by'); por.textContent = '';
    if (it.author) { por.appendChild(document.createTextNode(T('por ', 'by '))); var a = el('button', 'autor', it.author); a.type = 'button'; a.onclick = function () { $('lj-sheet').close(); buscar(it.author); }; por.appendChild(a); }
    else por.textContent = it.builtin ? T('Já vem no relógio', 'Comes with the clock') : '';
    $('lj-s-desc').textContent = it.desc;
    $('lj-s-facts').textContent = '';
    if (it.builtin) fact(T('Compatível', 'Compatible'), T('Vem em todas as versões', 'Included in every version'), 'ok');
    else {
      fact(T('Compatível', 'Compatible'), verNum(it.fw) <= verNum(FW_ATUAL) ? T('Funciona na versão atual (', 'Works on the current version (') + curta(FW_ATUAL).replace(/\.0$/, '') + T('), desde a ', '), since ') + curta(it.fw) : T('Precisa da ', 'Needs ') + curta(it.fw), 'ok');
      fact(T('Ocupa no relógio', 'Space on the clock'), kb(it.size));
    }
    if (grupo) fact(T('Precisa', 'Needs'), grupo.precisa);
    var ac = $('lj-s-acts'); ac.textContent = '';
    var ins = el('a', 'btn primary small', it.builtin ? T('Escolher no painel', 'Pick it in the panel') : T('Instalar pelo painel', 'Install from the panel')); ins.href = 'http://smalltv.local/'; ins.target = '_blank'; ins.rel = 'noopener';
    ac.appendChild(ins);
    if (it.doc) { var how = el('a', 'btn small', T('Como configurar', 'How to set it up')); how.href = it.doc; ac.appendChild(how); }
    if (!it.builtin) { var d = el('a', 'btn small ghost', T('Baixar .json', 'Download .json')); d.href = it.file; d.download = it.id + '.json'; if (it.kind === 'face') d.addEventListener('click', function () { contaDownload(it.id); }); ac.appendChild(d); }
    $('lj-s-note').textContent = (it.builtin ? T('Abre o painel do seu relógio (smalltv.local), na mesma rede Wi-Fi. Escolha na aba Relógio.', 'Opens your clock\'s panel (smalltv.local), on the same Wi-Fi network. Pick it in the Clock tab.') : T('Abre o painel do seu relógio (smalltv.local), na mesma rede Wi-Fi. ', 'Opens your clock\'s panel (smalltv.local), on the same Wi-Fi network. ') + (it.kind === 'app' ? T('Instale na aba Miniapps.', 'Install it in the Miniapps tab.') : T('Instale na aba Relógio, sem baixar nada.', 'Install it in the Clock tab, nothing to download.'))) + (it.credit ? ' ' + it.credit : '');
    parecidos(it);
    $('lj-ctl').hidden = true;
    var dlg = $('lj-sheet'); if (!dlg.open) dlg.showModal();
    dlg.querySelector('.inner').scrollTop = 0;
    history.replaceState(null, '', '#' + it.id);
    t0 = performance.now(); lastStep = -1;
    controles();
    carregaItem();
  }
  function parecidos(it) {
    var box = $('lj-s-rel'); box.textContent = '';
    if (it.kind === 'app') { box.parentNode.hidden = true; return; }
    var tag = (it.tags || [])[0];
    var l = faces.filter(function (f) { return f !== it && (f.tags || []).indexOf(tag) >= 0; }).sort(function (a, b) { return (b.anim ? 1 : 0) - (a.anim ? 1 : 0); }).slice(0, 6);
    box.parentNode.hidden = !l.length;
    l.forEach(function (f) {
      var b = el('button', 'rel'); b.type = 'button'; b.appendChild(img(f.preview, '')); b.appendChild(el('span', null, f.name));
      b.onclick = function () { abrir(f); }; box.appendChild(b);
    });
  }

  // ---------- grade ----------
  var ROTULO = {}; ESTILOS.forEach(function (e) { ROTULO[e[0]] = e[1]; });
  function kb(n) { return n ? Math.max(1, Math.round(n / 1024)) + ' KB' : ''; }
  // cartão no jeito das lojas de relógio de pixel: a tela num "aparelho", nome, categoria, autor e etiquetas
  function faceCard(f) {
    var c = el('button', 'lj-card'); c.type = 'button';
    var pvw = el('div', 'pv'); var cb = el('div', 'cubo'); cb.appendChild(img(f.anim && !still ? f.anim : f.preview, T('Prévia de ', 'Preview of ') + f.name)); pvw.appendChild(cb);
    if (rank[f.id] <= RANK_TOP) pvw.appendChild(el('span', 'lj-flag', 'TOP ' + rank[f.id]));
    else if (f.novo) pvw.appendChild(el('span', 'lj-flag', T('NOVO', 'NEW')));
    pvw.appendChild(el('span', 'play', T('Testar', 'Try it'))); c.appendChild(pvw);
    var bd = el('div', 'bd');
    bd.appendChild(el('h3', null, f.name));
    var mt = el('div', 'mt');
    var cat = el('span', 'cat', ROTULO[(f.tags || [])[0]] || (f.builtin ? T('No firmware', 'In the firmware') : T('Mostrador', 'Clock face'))); mt.appendChild(cat);
    mt.appendChild(el('span', 'au', f.builtin ? 'SmallTV PomoDesk' : (f.author || '')));
    bd.appendChild(mt);
    var bs = el('div', 'lj-badges');
    if (f.builtin) bs.appendChild(el('span', 'lj-b fw', T('no relógio', 'on the clock')));
    if (f.anim) bs.appendChild(el('span', 'lj-b', T('animado', 'animated')));
    if (f.size) bs.appendChild(el('span', 'lj-b', kb(f.size)));
    bd.appendChild(bs);
    c.appendChild(bd);
    c.onclick = function () { abrir(f); };
    return c;
  }
  function appCard(grupo) {
    var cur = grupo.itens[0];
    var c = el('div', 'lj-card lj-app'); c.tabIndex = 0; c.setAttribute('role', 'button');
    var pvw = el('div', 'pv'); var im = img(cur.preview, T('Prévia de ', 'Preview of ') + cur.name); var cb = el('div', 'cubo'); cb.appendChild(im); pvw.appendChild(cb); pvw.appendChild(el('span', 'play', T('Ao vivo', 'Live'))); c.appendChild(pvw);
    var bd = el('div', 'bd'); bd.appendChild(el('h3', null, grupo.nome)); bd.appendChild(el('p', null, grupo.desc || cur.desc));
    if (grupo.itens.length > 1) {
      var st = el('div', 'styles');
      grupo.itens.forEach(function (it, i) {
        var b = el('button', null, it.estilo); b.type = 'button'; b.setAttribute('aria-pressed', i === 0);
        b.onclick = function (ev) { ev.stopPropagation(); cur = it; im.src = it.preview; st.querySelectorAll('button').forEach(function (x) { x.setAttribute('aria-pressed', x === b); }); };
        st.appendChild(b);
      });
      bd.appendChild(st);
    }
    bd.appendChild(el('div', 'lj-need', T('PRECISA: ', 'NEEDS: ') + grupo.precisa.toUpperCase()));
    c.appendChild(bd);
    c.onclick = function () { abrir(cur, grupo); };
    c.onkeydown = function (e) { if (e.key === 'Enter') abrir(cur, grupo); };
    grupo.itens.forEach(function (it) { it.grupo = grupo; });
    return c;
  }
  function filtra(f) {
    if (q && norm(f.name + ' ' + f.desc + ' ' + (f.author || '') + ' ' + (f.tags || []).join(' ')).indexOf(q) < 0) return false;
    if (estilo === 'all') return true;
    if (estilo === 'anim') return !!f.anim;
    if (estilo === 'builtin') return !!f.builtin;
    return (f.tags || []).indexOf(estilo) >= 0;
  }
  var ORD = {
    novos: function (a, b) { return (b.novo - a.novo) || ((b.anim ? 1 : 0) - (a.anim ? 1 : 0)) || ((a.builtin ? 1 : 0) - (b.builtin ? 1 : 0)); },
    nome: function (a, b) { return a.name.localeCompare(b.name, en ? 'en' : 'pt'); },
    baixados: function (a, b) { return (rank[a.id] || 1e6) - (rank[b.id] || 1e6) || ORD.novos(a, b); },
    leves: function (a, b) { return (a.size || 0) - (b.size || 0); }
  };
  function desenha() {
    var g = $('lj-faces'); g.textContent = '';
    var l = faces.filter(filtra).sort(ORD[ordem]);
    l.forEach(function (f) { g.appendChild(faceCard(f)); });
    if (!l.length) g.appendChild(el('p', 'lj-empty', T('Nada encontrado. Tente outra palavra ou outro estilo.', 'Nothing found. Try another word or another style.')));
    $('lj-destaque').hidden = !!q || estilo !== 'all';
    $('lj-faces-h').textContent = q || estilo !== 'all' ? l.length + (l.length === 1 ? T(' mostrador', ' clock face') : T(' mostradores', ' clock faces')) : T('Todos os mostradores', 'All clock faces');
    ['lj-casa', 'lj-pc'].forEach(function (id) {
      $(id).querySelectorAll('.lj-card').forEach(function (c) { c.hidden = !!q && norm(c.textContent).indexOf(q) < 0; });
    });
  }
  function buscar(t) { $('lj-q').value = t; q = norm(t); aba('faces'); desenha(); $('lj-q').scrollIntoView({ block: 'center' }); }
  function aba(t) {
    document.querySelectorAll('.lj-tabs button').forEach(function (x) { x.setAttribute('aria-selected', x.dataset.tab === t); });
    $('tab-faces').hidden = t !== 'faces'; $('tab-apps').hidden = t !== 'apps';
  }

  ESTILOS.forEach(function (e) {
    var b = el('button', null, e[1]); b.type = 'button'; b.setAttribute('aria-pressed', e[0] === 'all');
    b.onclick = function () { estilo = e[0]; $('lj-chips').querySelectorAll('button').forEach(function (x) { x.setAttribute('aria-pressed', x === b); }); desenha(); };
    $('lj-chips').appendChild(b);
  });
  $('lj-ord').onchange = function () { ordem = this.value; desenha(); };
  $('lj-q').oninput = function () { q = norm(this.value.trim()); desenha(); };
  document.querySelectorAll('.lj-tabs button').forEach(function (b) { b.onclick = function () { aba(b.dataset.tab); }; });
  $('lj-x').onclick = function () { $('lj-sheet').close(); };
  $('lj-sheet').onclick = function (e) { if (e.target === this) this.close(); };
  $('lj-sheet').addEventListener('close', function () { if (this.open) return; para(); history.replaceState(null, '', location.pathname); });  // o evento chega depois: se já reabriu, não desliga a prévia nova
  ctx = $('lj-live').getContext('2d');

  var base = function (u, dir) { return /^https?:/.test(u) ? u : root + dir + u; };
  Promise.all([
    fetch(root + 'catalog/index.json').then(function (r) { return r.json(); }),
    fetch(root + 'miniapps/index.json').then(function (r) { return r.json(); })
  ]).then(function (res) {
    packs = res[0].faces.map(function (f) {
      return { kind: 'face', id: f.id, name: (en && f.name_en) || f.name, desc: (en && f.desc_en) || f.desc, author: f.author, size: f.size, fw: f.fw, tags: f.tags || [],
        file: ARQ1271[f.id] ? root + 'proto/cat1271/' + f.id + '.json' : base(f.file, 'catalog/'),
        preview: V1271[f.id] ? root + 'proto/cat1271/' + f.id + '.png' : base(f.preview, 'catalog/'),
        anim: V1271[f.id] ? root + 'proto/cat1271/' + f.id + '.gif' : (f.anim ? base(f.anim, 'catalog/') : null), novo: NOVOS.indexOf(f.id) >= 0 };
    });
    var bi = (window.BUILTIN_FACES || []).map(function (f, i) { return { kind: 'face', id: 'embutido-' + f.id, idx: i, name: f.name, desc: f.desc, tags: f.tags || [], preview: f.preview, builtin: true, novo: false }; });
    faces = packs.concat(bi);
    $('n-faces').textContent = faces.length;
    var dest = DESTAQUE.map(function (id) { return packs.filter(function (x) { return x.id === id; })[0]; }).filter(Boolean);
    dest.slice(0, 8).forEach(function (f) { $('lj-rail').appendChild(faceCard(f)); });
    apps = res[1].apps.map(function (a) {
      var est = a.id.replace(/^(musica|tokensmall|casa)-/, '');
      return { kind: 'app', id: a.id, name: (en && a.name_en) || a.name, desc: (en && a.desc_en) || a.desc, size: a.size, fw: a.fw, group: a.group, doc: a.doc, credit: (en && a.credit_en) || a.credit, author: a.author,
        file: base(a.file, 'miniapps/'), preview: base(a.preview, 'miniapps/'), estilo: ESTILO_APP[est] || a.name };
    });
    var casa = apps.filter(function (a) { return a.group === 'casa'; });
    casa.forEach(function (a) { $('lj-casa').appendChild(appCard({ nome: a.name, itens: [a], precisa: 'Home Assistant' })); });
    var mus = apps.filter(function (a) { return a.group === 'musica'; });
    var ia = apps.filter(function (a) { return a.group === 'ia'; });
    if (mus.length) $('lj-pc').appendChild(appCard({ nome: T('Música', 'Music'), desc: T('A música que toca no PC, com a capa do álbum e o progresso.', 'The music playing on your PC, with the album cover and progress.'), itens: mus, precisa: T('script no PC', 'PC script') }));
    if (ia.length) $('lj-pc').appendChild(appCard({ nome: T('Uso de IA', 'AI usage'), desc: T('Quanto do limite do Claude, do Codex e do Antigravity você já usou, com mascotes.', 'How much of your Claude, Codex and Antigravity limits you have used, with mascots.'), itens: ia, precisa: T('TokenSmall no PC', 'TokenSmall on the PC') }));
    $('n-apps').textContent = casa.length + (mus.length ? 1 : 0) + (ia.length ? 1 : 0);
    desenha();
    leRanking();
    var h = decodeURIComponent(location.hash.slice(1));
    if (h) {
      var f = faces.concat(apps).filter(function (x) { return x.id === h; })[0];
      if (f) { if (f.kind === 'app') aba('apps'); abrir(f, f.grupo); }
    }
  });
})();
