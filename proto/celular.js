// Seção "Painel no celular" da Início (protótipo): o painel de verdade (prints da 1.27) anima dentro do celular
// com os toques. Roda só com a seção na tela.
(function () {
  'use strict';
  var box = document.getElementById('pd-app');
  if (!box) return;
  var en = window.SITE_LANG === 'en', root = window.SITE_ROOT || '';
  var still = window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  var tela = box.querySelector('.pd-cel canvas');
  var passos = box.querySelectorAll('.pd-passos li');
  var dir = root + 'img/painel/' + (en ? 'en' : 'pt') + '/';
  var W = 780, H = 1624, K = 2, TOPO = 88, IH = 1536;  // prints de 390x768 em 2x, abaixo da barra de status
  var CICLO = 14.5;
  // toques medidos no painel (px de 390 de largura)
  var T = { card: en ? [16, 445, 173, 203] : [16, 505, 173, 203], nav0: [0, 694, 78, 74], nav4: [78, 694, 78, 74], nav1: [156, 694, 78, 74], play: [157, 414, 76, 76] };
  var CENAS = [  // [início, imagem, como entra]
    [0, 'relogio'], [1.9, 'relogio-globo', 'fade'], [4.3, 'miniapps', 'lado'], [6.9, 'foco-parado', 'lado'], [8.5, 'foco', 'fade']
  ];
  var TOQUES = [[1.5, 'card'], [3.9, 'nav4'], [6.5, 'nav1'], [8.1, 'play']];
  var PASSO = [[0, 0], [4.3, 1], [6.9, 2]];
  var imgs = {};
  CENAS.forEach(function (c) { var i = new Image(); i.src = dir + c[1] + '.png'; imgs[c[1]] = i; });

  var clamp = function (v) { return Math.max(0, Math.min(1, v)); };
  var fase = function (t, a, b) { return clamp((t - a) / (b - a)); };
  var suave = function (x) { return 1 - Math.pow(1 - x, 3); };
  var ctx = tela.getContext('2d');

  function img(nome, x) { ctx.drawImage(imgs[nome], x, TOPO, W, IH); }
  function status() {
    ctx.fillStyle = '#0b0b0d'; ctx.fillRect(0, 0, W, TOPO);
    ctx.fillStyle = '#f2f2f2'; ctx.font = '600 30px -apple-system, "SF Pro Text", "Segoe UI", system-ui, sans-serif';
    ctx.textBaseline = 'middle'; ctx.fillText('9:41', 66, 50);
    // sinal, Wi-Fi e bateria
    for (var i = 0; i < 4; i++) ctx.fillRect(560 + i * 11, 58 - (i + 1) * 5, 7, (i + 1) * 5 + 2);
    ctx.beginPath(); ctx.moveTo(626, 60); ctx.arc(626, 60, 22, -2.36, -0.79); ctx.closePath(); ctx.fill();
    ctx.lineWidth = 2.5; ctx.strokeStyle = 'rgba(242,242,242,.55)'; ctx.beginPath(); ctx.roundRect(668, 38, 46, 24, 7); ctx.stroke();
    ctx.fillRect(672, 42, 34, 16); ctx.fillStyle = 'rgba(242,242,242,.55)'; ctx.fillRect(716, 45, 3, 10);
  }
  function desenha(t) {
    ctx.fillStyle = '#0b0b0d'; ctx.fillRect(0, 0, W, H);
    var k = 0; for (var i = 0; i < CENAS.length; i++) if (t >= CENAS[i][0]) k = i;
    var atual = CENAS[k], ant = CENAS[k - 1];
    var e = suave(fase(t, atual[0], atual[0] + (atual[2] === 'lado' ? 0.45 : 0.35)));
    if (ant && e < 1) {
      if (atual[2] === 'lado') {
        img(ant[1], -W * 0.25 * e);
        ctx.save(); ctx.shadowColor = 'rgba(0,0,0,.5)'; ctx.shadowBlur = 40;
        img(atual[1], W * (1 - e)); ctx.restore();
      } else {
        img(ant[1], 0);
        ctx.globalAlpha = e; img(atual[1], 0); ctx.globalAlpha = 1;
      }
    } else img(atual[1], 0);
    status();
    // o dedo: um círculo que aperta e se abre
    TOQUES.forEach(function (q) {
      var p = fase(t, q[0] - 0.35, q[0] + 0.45);
      if (p <= 0 || p >= 1) return;
      var r = T[q[1]], cx = (r[0] + r[2] / 2) * K, cy = (r[1] + r[3] / 2) * K + TOPO;
      var desce = fase(p, 0, 0.45), sobe = fase(p, 0.45, 1);
      ctx.fillStyle = 'rgba(255,255,255,' + (0.38 * (1 - sobe)) + ')';
      ctx.beginPath(); ctx.arc(cx, cy, (34 - 8 * desce + 50 * sobe), 0, 7); ctx.fill();
      if (sobe > 0) { ctx.strokeStyle = 'rgba(255,255,255,' + (0.5 * (1 - sobe)) + ')'; ctx.lineWidth = 3; ctx.beginPath(); ctx.arc(cx, cy, 30 + 70 * sobe, 0, 7); ctx.stroke(); }
    });
    // abre e fecha o ciclo no preto
    var negro = 1 - suave(fase(t, 0, 0.5)) + suave(fase(t, CICLO - 0.6, CICLO));
    if (negro > 0) { ctx.fillStyle = 'rgba(0,0,0,' + clamp(negro) + ')'; ctx.fillRect(0, 0, W, H); }
    var p = 0; PASSO.forEach(function (x) { if (t >= x[0]) p = x[1]; });
    passos.forEach(function (li, i) { li.classList.toggle('on', i === p); });
  }

  var visivel = false, inicio = 0, pausa = 0, raf = 0, ultimo = 0;
  function quadro(agora) {
    raf = requestAnimationFrame(quadro);
    if (!visivel || agora - ultimo < 33) return;
    ultimo = agora;
    var t = ((agora - inicio) / 1000) % CICLO;
    desenha(t);
  }
  var pronto = Promise.all(CENAS.map(function (c) { var i = imgs[c[1]]; return i.decode ? i.decode().catch(function () {}) : null; }));
  pronto.then(function () {
    if (still) { desenha(9); return; }
    desenha(0.6);
    new IntersectionObserver(function (es) {
      var v = es[0].isIntersecting, agora = performance.now();
      if (v && !inicio) inicio = agora; else if (v && pausa) inicio += agora - pausa;
      pausa = v ? 0 : agora; visivel = v;
      if (v && !raf) raf = requestAnimationFrame(quadro);
    }, { threshold: 0.35 }).observe(box);
  });
})();
