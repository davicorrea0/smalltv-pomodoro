// Promoção de beta a estável (scripts/promover.cjs, usado pelo publicar.sh --promover): monta o latest.json novo a
// partir do latest.json e do beta.json do site, com os tamanhos reais de 29/11 (estável 1.26.1, beta 1.26.2 + l2 1.26.5).
const assert = require('assert');
const M = require('../scripts/promover.cjs'), P = require('../scripts/ponte.cjs');

const ent = (version, size, gzsize, dir, notes) => ({
  version, date: '2026-11-29', file: dir + 'smalltv-pomodoro.bin', size, gz: dir + 'smalltv-pomodoro.bin.gz', gzsize,
  layout: '4m2m', panel: 'panel-' + version + '.html.gz', psri: 'sha256-x', sig: 'S' + version, gzsig: 'G' + version, notes });
const notas = {
  pt: ['Versão 1.26.5 (teste): segurança', 'Só para relógios no 4M2M: quem está numa versão antiga recebe primeiro a 1.26.2, que faz a troca, e depois a 1.26.5', 'Inclui tudo da 1.26.4:', 'Clima: na 1.26.3 a resposta chegava cortada'],
  en: ['Version 1.26.5 (test): security', 'older versions first get 1.26.2, which does the switch'],
  es: ['Versión 1.26.5 (prueba): seguridad', 'reciben primero la 1.26.2, que hace el cambio'],
};
// as notas do estável (notas/1.26.5.json depois do PR de notas): sem marca de teste, ponte 1.26.1
const notasEst = { pt: ['Versão 1.26.5: segurança', 'quem está numa versão antiga recebe primeiro a 1.26.1', 'Inclui tudo da 1.26.2:'], en: ['Version 1.26.5: security'], es: ['Versión 1.26.5: seguridad'] };
const latest = { ...ent('1.26.1', 586560, 433446, '', { pt: ['1.26.1'], en: ['1.26.1'], es: ['1.26.1'] }), ponte: 1 };
const beta = { ...ent('1.26.2', 596192, 441063, 'beta/', { pt: ['b'], en: ['b'], es: ['b'] }), ponte: 1, l2: ent('1.26.5', 618880, 458169, 'beta/l2/', notas) };
const congelado = JSON.stringify({ latest, beta });

// 1) o caso real: a 1.26.5 (não cabe na janela antiga) vai para o l2 do latest.json; o topo continua a ponte 1.26.1
assert(!P.cabeJanela(618880, 458169));
const r = M.montarLatest({ latest, beta, versao: '1.26.5', data: '2026-12-01', notas: notasEst });
assert.strictEqual(r.cabe, false); assert.strictEqual(r.prefixoBeta, 'beta/l2/'); assert.strictEqual(r.prefixoEstavel, 'l2/');
const j = r.json;
assert.strictEqual(j.version, '1.26.1'); assert.strictEqual(j.ponte, 1);
const { l2: _l2, ...topo } = j;
assert.deepStrictEqual(topo, latest, 'o topo (a ponte) fica exatamente como estava');
assert.strictEqual(j.l2.version, '1.26.5');
assert.strictEqual(j.l2.file, 'l2/smalltv-pomodoro.bin'); assert.strictEqual(j.l2.gz, 'l2/smalltv-pomodoro.bin.gz');
assert(!JSON.stringify(j).includes('beta/'), 'o latest.json nunca aponta para beta/ (o próximo beta sobrescreve)');
assert.strictEqual(j.l2.date, '2026-12-01');
for (const k of ['size', 'gzsize', 'layout', 'panel', 'psri', 'sig', 'gzsig']) assert.strictEqual(j.l2[k], beta.l2[k], k + ' igual ao do beta');
assert(!j.l2.ponte && !j.l2.l2);
// notas: exatamente as de notas/<versão>.json (sem reescrita), e conferidas
assert.deepStrictEqual(j.l2.notes, notasEst); assert.deepStrictEqual(r.errosNotas, []);
assert.strictEqual(r.ponteBeta, '1.26.2'); assert.strictEqual(r.ponteEstavel, '1.26.1');
assert(!/\((teste|test|prueba)\)/i.test(JSON.stringify(j)));
assert.strictEqual(JSON.stringify({ latest, beta }), congelado, 'não altera os JSON de entrada');
// o que cada painel instala: o antigo vê a ponte; o novo num relógio 4M2M vê a 1.26.5
assert.strictEqual(P.ofertaAntigo(j).version, '1.26.1');
assert.strictEqual(P.ofertaNovo(j, true).version, '1.26.5'); assert.strictEqual(P.ofertaNovo(j, false).version, '1.26.1');

// 2) notas do beta (com "(teste)" e a ponte 1.26.2) são apontadas, não reescritas
const rb = M.montarLatest({ latest, beta, versao: '1.26.5', data: 'd', notas });
assert.deepStrictEqual(rb.json.l2.notes, notas);
const e = rb.errosNotas.join('\n');
assert(/pt: marca de versão de teste/.test(e) && /en: marca/.test(e) && /es: marca/.test(e), e);
assert(/pt: cita a ponte do beta \(1\.26\.2; no estável é a 1\.26\.1\)/.test(e) && /en: cita a ponte/.test(e) && /es: cita a ponte/.test(e), e);
// só a versão inteira conta como a ponte (1.26.2 sim; 1.26.20, 11.26.2 e 1.26.2.1 não)
const cn = t => M.conferirNotas({ pt: [t], en: ['x'], es: ['y'] }, { ponteBeta: '1.26.2', ponteEstavel: '1.26.1' });
assert.strictEqual(cn('a 1.26.20, 11.26.2 e 1.26.2.1').length, 0);
assert.strictEqual(cn('a (1.26.2)').length, 1); assert.strictEqual(cn('Inclui tudo da 1.26.2:').length, 0);
assert.strictEqual(cn('Inclui tudo da 1.26.2: e a ponte').length, 1); assert.strictEqual(cn('Testes: (testes)').length, 0);
assert.deepStrictEqual(M.conferirNotas({ pt: ['a'] }), ['notas sem en', 'notas sem es']);

// 3) recusas: versão fora do beta, já promovida, beta apontando para outra pasta, sem ponte no estável
assert.throws(() => M.montarLatest({ latest, beta, versao: '1.26.4', data: 'd', notas: notasEst }), /não está no beta\.json/);
assert.throws(() => M.montarLatest({ latest: j, beta, versao: '1.26.5', data: 'd', notas: notasEst }), /l2 do latest\.json já é a 1\.26\.5/);
assert.throws(() => M.montarLatest({ latest, beta: { ...beta, l2: { ...beta.l2, gz: 'l2/smalltv-pomodoro.bin.gz' } }, versao: '1.26.5', data: 'd', notas: notasEst }), /não aponta para beta\/l2\//);
const { ponte: _p, ...semPonte } = latest;
assert.throws(() => M.montarLatest({ latest: semPonte, beta, versao: '1.26.5', data: 'd', notas: notasEst }), /versão-ponte/);

// 4) uma versão de teste que cabe na janela (topo do beta) vira o topo e a ponte do estável, em firmware/
const b2 = { ...ent('1.26.2', 596192, 441063, 'beta/', { pt: ['b'], en: ['b'], es: ['b'] }), ponte: 1, l2: beta.l2 };
const r2 = M.montarLatest({ latest, beta: b2, versao: '1.26.2', data: '2026-12-01', notas: { pt: ['Versão 1.26.2'], en: ['x'], es: ['y'] } });
assert.strictEqual(r2.cabe, true); assert.strictEqual(r2.prefixoEstavel, '');
assert.strictEqual(r2.json.version, '1.26.2'); assert.strictEqual(r2.json.ponte, 1); assert.strictEqual(r2.json.file, 'smalltv-pomodoro.bin');
assert.strictEqual(r2.json.notes.pt[0], 'Versão 1.26.2'); assert(!r2.json.l2); assert.deepStrictEqual(r2.errosNotas, []);
assert.throws(() => M.montarLatest({ latest: r2.json, beta: b2, versao: '1.26.2', data: 'd', notas: notasEst }), /topo do latest\.json já é a 1\.26\.2/);

console.log('promover: ok (1.26.5 vai para o l2 do latest.json com a ponte 1.26.1, sem beta/, notas do repo conferidas)');
