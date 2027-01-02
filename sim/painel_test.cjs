// Restaurar backup do painel (web/index.html): cada etapa roda à parte e uma falha não impede as outras.
// Extrai o runSteps real do painel, confere a ordem/contabilidade e que todo texto novo tem inglês e espanhol.
const fs = require('fs'), path = require('path'), assert = require('assert');
const html = fs.readFileSync(path.join(__dirname, '../web/index.html'), 'utf8');

// Dicionários extras: cobrem exatamente o painel base, preservam os parâmetros e os mostradores nativos.
{
  const base = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8'));
  const de = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-de.json'), 'utf8'));
  const ru = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-ru.json'), 'utf8'));
  const fr = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-fr.json'), 'utf8'));
  const zh = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-zh.json'), 'utf8'));
  const tr = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-tr.json'), 'utf8'));
  const ko = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-ko.json'), 'utf8'));
  // cartões da galeria e da loja: todo id tem nome e descrição em todos os idiomas, e nenhum id sobra
  const ids = [...JSON.parse(fs.readFileSync(path.join(__dirname, '../faces/catalog.json'), 'utf8')).faces, ...JSON.parse(fs.readFileSync(path.join(__dirname, '../docs/exemplos/index.json'), 'utf8')).apps].map(e => e.id).sort();
  for (const [lang, c] of [['en', base.cat[0]], ['es', base.cat[1]], ['de', de.cat], ['ru', ru.cat], ['fr', fr.cat], ['zh', zh.cat], ['ko', ko.cat], ['tr', tr.cat]]) {
    assert.deepStrictEqual(Object.keys(c).filter(k => !ids.includes(k)), [], lang + ': cartão traduzido que não existe na galeria nem na loja');
    const semCartao = ids.filter(k => !c[k]);
    if (semCartao.length) console.log('AVISO ' + lang + ': cartão sem tradução (cai no nome do catálogo): ' + semCartao.join(', '));
    for (const k in c) assert(c[k].length == 2 && c[k].every(x => typeof x == 'string' && x.trim() && !/[<>`]/.test(x)), lang + ': cartão ' + k + ' precisa ser [nome, descrição]');
  }
  const keys = Object.keys(base.dict).sort(), params = s => (String(s).match(/\{\d+\}/g) || []).sort();
  for (const [lang, d] of [['de', de], ['ru', ru], ['fr', fr], ['zh', zh], ['ko', ko], ['tr', tr]]) {
    // chave órfã reprova; chave que falta só avisa (o painel cai em inglês), para não travar PRs que acrescentam textos
    const orfas = Object.keys(d.dict).filter(k => !(k in base.dict));
    assert.deepStrictEqual(orfas, [], lang + ': chaves que não existem no dicionário base');
    const faltam = keys.filter(k => !(k in d.dict));
    if (faltam.length) console.log('AVISO ' + lang + ': ' + faltam.length + ' texto(s) sem tradução (cai em inglês): ' + faltam.slice(0, 3).join(' | '));
    for (const k of Object.keys(d.dict)) {
      assert.strictEqual(typeof d.dict[k], 'string', lang + ': valor não textual em ' + k);
      assert(d.dict[k].trim(), lang + ': valor vazio em ' + k);
      assert.deepStrictEqual(params(d.dict[k]), params(k), lang + ': parâmetros diferentes em ' + k);
    }
    assert.strictEqual(d.builtin.length, base.builtin.length, lang + ': quantidade de mostradores nativos');
    d.builtin.forEach((b, i) => assert(Array.isArray(b) && b.length == 2 && b.every(x => typeof x == 'string' && x.trim()), lang + ': mostrador nativo ' + i + ' precisa ser [nome, descrição]'));
  }
  assert(!/[«»“”„‟‘’‚‛ёЁ]/.test(JSON.stringify(ru)), 'russo usa aspas curvas, guillemets ou ё');
  const alemão = JSON.stringify(de);
  assert(alemão.includes('ß') && alemão.includes('ü'), 'alemão precisa conter ß e ü');
  const francês = JSON.stringify(fr);
  assert(francês.includes('é') && francês.includes('è'), 'francês precisa conter é e è');
  assert(!/[<>`]|javascript:|\$\{/i.test(francês.replace(/<-0[34]>[34]/g, '')), 'francês sem HTML nem script');
  // t(): inglês é a própria chave; pt/es do arquivo base; os extras caem em inglês; respostas do firmware (pt) também
  const linha = p => { const i = html.indexOf(p); assert(i >= 0, p); return html.slice(i, html.indexOf('\n', i)); };
  const mk = (LG, I18N, I18X) => new Function('LG', 'I18N', 'I18X', linha('const FWT=') + linha('const tr=') + '; return t')(LG, I18N, I18X);
  const B = { 'Hello {0}': ['Olá {0}', 'Hola {0}'], Only: ['Só', 'Solo'], 'Storage full': ['Memoria cheia', 'Memoria llena'] }, X = o => [0, 0, 0, o, {}];
  assert.strictEqual(mk(1, {}, X({}))('Hello {0}', 'Ana'), 'Hello Ana');
  assert.strictEqual(mk(0, B, X({}))('Hello {0}', 'Ana'), 'Olá Ana');
  assert.strictEqual(mk(2, B, X({}))('Only'), 'Solo');
  assert.strictEqual(mk(3, B, X({ 'Hello {0}': 'Hallo {0}' }))('Hello {0}', 'Ana'), 'Hallo Ana');
  for (const l of [0, 2, 3, 4]) assert.strictEqual(mk(l, {}, X({}))('Hello {0}', 'Ana'), 'Hello Ana');  // sem dicionário: inglês
  const fw = mk(1, {}, X({}));
  const fwt = new Function(linha('const FWT=') + 'return FWT')();
  for (const k in fwt) { assert(base.dict[fwt[k]] && base.dict[fwt[k]][0] == k, 'resposta do firmware fora do dicionário: ' + k); assert.strictEqual(fw(k), fwt[k]); assert.strictEqual(mk(0, {}, X({}))(k), k); }
  assert.strictEqual(mk(2, B, X({}))('Memoria cheia'), 'Memoria llena');
  assert.strictEqual(new Function(linha('const BEN=') + 'return BEN')().length, base.builtin.length, 'nomes em inglês dos mostradores nativos');
  // share e editor só têm pt/en/es: o painel limita o idioma que passa para eles
  assert(html.includes('shareCard({spr,SPR,t,LG:LG<3?LG:1,') && html.includes("lang:LG<3?LANGS[LG]:'en'"), 'share/editor precisam de LG limitado a pt/en/es');
  console.log('painel: dicionários alemão, russo, francês, chinês e coreano e cartões da galeria completos, com parâmetros e mostradores válidos; t() cai em inglês, com e sem dicionário');
}

// Cidade do clima: translitera nomes para o formato ASCII do firmware e nunca grava nome vazio.
{
  const i = html.indexOf('function cityAscii('), cityAscii = new Function('return ' + html.slice(i, html.indexOf('\n', i)))();
  assert.strictEqual(cityAscii('Москва'), 'Moskva');
  assert.strictEqual(cityAscii('München'), 'Muenchen');
  assert.strictEqual(cityAscii('Санкт-Петербург'), 'Sankt-Peterburg');
  assert.strictEqual(cityAscii('Straße'), 'Strasse');
  assert.strictEqual(cityAscii('São Paulo'), 'Sao Paulo');
  assert.strictEqual(cityAscii('Київ'), 'Kyiv');
  assert.strictEqual(cityAscii('漢字', { latitude: 35.6895, longitude: 139.6917 }), '35.69,139.69');
  assert.strictEqual(cityAscii('漢字'), '?');
  assert.strictEqual(cityAscii('Ёлка'), 'Elka');
  assert.strictEqual(cityAscii('Щёлково'), 'Shchelkovo');
  assert.strictEqual(cityAscii('Подъезд Мальчик'), 'Podezd Malchik');
  assert.strictEqual(cityAscii('漢字', {}), '?');   // sem coordenadas: nunca lança
  const safe = cityAscii('Cidade "com\\barra e um nome longo demais para o limite');
  assert(safe.length <= 31 && !/["\\]/.test(safe), 'cidade fora do limite ou com aspas/barra');
  const city = html.slice(html.indexOf('// ---------- cidade'), html.indexOf('// ---------- fotos ----------'));
  assert(city.includes('const name=cityAscii(p.name,p);'), 'busca de cidade não chama cityAscii(p.name,p)');
  const click = city.slice(city.indexOf('b.onclick='));
  assert(!click.includes("replace(/[^\\x20-\\x7e]/g,'')"), 'normalização ASCII antiga ainda está solta no clique da cidade');
  console.log('painel: cidade transliterada para ASCII, limitada e com coordenadas quando o nome fica vazio');
}

// Ajustes > Memória: flash fecha no total, reserva nunca fica negativa, teto do linker e firmware antigo seguro.
{
  const line = s => { const i = html.indexOf(s); assert(i >= 0, s); return html.slice(i, html.indexOf('\n', i)); };
  const LINKMAX = +line('const LINKMAX=').match(/=(\d+)/)[1];
  const memCalc = new Function('LINKMAX', 'return ' + line('const memCalc=').replace(/^const memCalc=/, '').replace(/;$/, ''))(LINKMAX);
  const m = memCalc({ diag: { sk: 700000, fr: 1000000, fl: 4194304 }, fs: { used: 320000, total: 2000000, l2: 1 } });
  assert.strictEqual(m.sk + m.fr + m.fs + m.sys, m.fl, 'partes da flash precisam fechar no total');
  assert(m.sys >= 0 && m.room == 1044464 - 700000, 'reserva não negativa e teto menos programa');
  assert.strictEqual(memCalc({ diag: { sk: 3000000, fr: 2000000, fl: 4194304 }, fs: { total: 1 } }).sys, 0, 'sistema e reserva nunca fica negativo');
  assert.strictEqual(memCalc({ diag: { frag: 12 }, fs: { used: 1, total: 2 } }), null, 'firmware antigo esconde a barra de flash sem produzir NaN');
  assert(html.includes('[rf,u,h].forEach') && !html.includes("spk').lastChild"), 'a barra de RAM foi movida, não duplicada');
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  for (const k of ['Memory', 'Flash', 'RAM', 'Program: the space used by the clock firmware. Free for update: the area available for a new version. Files: photos, GIFs and faces. System and reserve: internal data and protected device space.',
    'Fixed RAM: what the system always reserves. In use: temporary memory occupied now. Free heap: what can still be used; the largest block shows what fits at once.', 'program', 'free for update', 'files', 'system and reserve', 'program room', '4M2M layout', 'old 4M3M layout', 'fixed RAM', 'free heap', 'largest block', 'fragmentation', 'lowest free since startup', 'smallest largest block since startup'])
    assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução pt/es: ' + k);
  console.log('painel: card Memória fecha a flash, limita a reserva, mostra o teto e aceita firmware antigo');
}
// Ajustes > Wi-Fi: digitar o nome de uma rede oculta mostra a senha e o Conectar, mesmo com o bloco já logo abaixo do campo
// (como na página recém-aberta e depois de "Procurar redes"); na 1.26.10 ele ficava escondido.
{
  const i = html.indexOf("$('wfh').oninput="), src = html.slice(i, html.indexOf('\n', i));
  const w = { hidden: true }, lb = { nextElementSibling: w, after(x) { this.nextElementSibling = x; } }, wfh = { value: '', closest: () => lb }, wfp = { placeholder: 'x' };
  const els = { wfh, wfp, wfpw: w, wfl: { querySelectorAll: () => [] } }, $ = id => els[id];
  new Function('$', 'let wfSel="x",wfSelSaved=true;' + src)($);
  wfh.oninput();
  assert(w.hidden, 'campo vazio não abre a senha');
  wfh.value = 'rede-oculta'; wfh.oninput();
  assert(!w.hidden && lb.nextElementSibling === w && wfp.placeholder === '', 'nome digitado precisa mostrar a senha e o Conectar logo abaixo');
  assert(html.includes('wfSaved(j.saved)') && html.includes("saved:'1'"), 'varredura atualiza contagem e envia saved=1 sem digitar senha');
  console.log('painel: rede oculta digitada mostra a senha e o Conectar');
}
const i = html.indexOf('async function runSteps('), runSteps = new Function('return ' + html.slice(i, html.indexOf('\n', i)))();
(async () => {
  const ran = [];
  const R = await runSteps([
    ['Faces', async () => ran.push('m')],
    ['Settings', async () => ran.push('a')],
    ['History', async () => { ran.push('h'); throw 'Backup invalido'; }],
    ['Notifications', async () => { ran.push('v'); throw new Error('falhou'); }],
    ['Photos and GIFs', async () => ran.push('f')]]);
  assert.deepStrictEqual(ran, ['m', 'a', 'h', 'v', 'f']);   // a falha do histórico não impediu as fotos
  assert.deepStrictEqual(R.ok, ['Faces', 'Settings', 'Photos and GIFs']);
  assert.deepStrictEqual(R.bad, [['History', 'Backup invalido'], ['Notifications', 'falhou']]);
  assert.deepStrictEqual((await runSteps([])).bad, []);
  // o handler usa as cinco etapas, o cartão de migração depende só das fotos e os textos estão traduzidos
  const h = html.slice(html.indexOf("$('rbk').onchange"), html.indexOf('// ---------- avisos de fim de fase'));
  for (const n of ['Faces', 'Settings', 'History', 'Notifications', 'Photos and GIFs']) assert(h.includes(`['${n}',`), n);
  assert(h.includes("if(!R.bad.some(x=>x[0]=='Photos and GIFs')&&st&&st.fs&&st.fs.mig)migDone()"));
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  const keys = ['Faces', 'Settings', 'History', 'Notifications', 'Photos and GIFs', 'Backup restored with failures.', 'Restored: {0}', 'Failed:',
    '{0} face(s) are not in the gallery and must be installed again from the file', '{0} photo(s)/GIF(s) did not fit and were left out'];
  for (const k of keys) assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução: ' + k);
  console.log('painel: restaurar backup segue após falha de uma etapa e resume o que entrou e o que falhou');
})();
// Filtro dos mostradores (web/index.html): os nativos precisam de estilos na ordem de faces_list.h, só o Flip anima,
// o filtro lê o campo anim do catálogo e todo texto novo tem inglês e espanhol.
{
  const reg = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/faces_list.h'), 'utf8'), ids = [...reg.replace(/^\/\/.*$/gm, '').matchAll(/X\(([A-Z_]+), /g)].map(m => m[1]);
  const BTAG = new Function('return ' + html.match(/BTAG=(\[[^\]]*\])/)[1])(), BANIM = new Function('return ' + html.match(/BANIM=(\[[^\]]*\])/)[1])();
  const sty = ['pixel', 'digital', 'analogico', 'retro', 'esportivo'];
  assert.strictEqual(BTAG.length, ids.length, 'um mostrador novo em faces_list.h precisa de estilos em BTAG (web/index.html)');
  assert(BTAG.every(s => s.split(' ').every(x => sty.includes(x))), 'estilo desconhecido em BTAG');
  assert.deepStrictEqual(BANIM.map(i => ids[i]), ['FLIP']);
  const mtok = new Function('return ' + html.match(/mtok=(m=>[^,]*),ftok/)[1])();
  assert.strictEqual(mtok(['pixel digital', 1]), 'pixel digital anim');
  assert.strictEqual(mtok(['retro', 0]), 'retro');
  assert.strictEqual(mtok(undefined), '');   // pacote fora do catálogo: sem estilo nem animação
  assert(html.includes("e.anim?1:0"), 'setMeta deve guardar se o pacote do catálogo é animado');
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  for (const k of ['All', 'Built-in', 'Downloaded', 'Animated', 'Digital', 'Pixel art', 'Analog', 'Retro', 'Sporty', 'No faces in this filter.',
    'No faces in this filter yet. Open the online gallery just below to see more.'])
    assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução: ' + k);
  console.log('painel: filtro dos mostradores com estilos para os ' + ids.length + ' nativos, só o Flip animado e textos traduzidos');
}
// Rodízio em lote (web/index.html): "Editar rodízio" monta a lista inteira e grava num POST só; "Tirar todos" pede
// confirmação; nada passa do teto do rotSet (album.cpp), que cortaria a lista em silêncio.
{
  const line = s => { const i = html.indexOf(s); assert(i >= 0, s); return html.slice(i, html.indexOf('\n', i)); };
  const rotMerge = new Function('return ' + line('const rotMerge=').replace(/^const rotMerge=/, '').replace(/;$/, ''))();
  const known = ['t:0', 't:1', 't:2', 'p:koi', 'p:bento'];
  // novos no fim, na ordem do toque; os que ficam mantêm o lugar; nada duplica
  assert.deepStrictEqual(rotMerge([], known, ['p:koi', 't:2', 't:0']), ['p:koi', 't:2', 't:0']);
  assert.deepStrictEqual(rotMerge(['t:1', 'p:koi'], known, ['t:1', 'p:koi', 't:0', 'p:bento']), ['t:1', 'p:koi', 't:0', 'p:bento']);
  assert.deepStrictEqual(rotMerge(['t:1', 'p:koi'], known, ['p:koi', 't:1']), ['t:1', 'p:koi']);   // desmarcar e remarcar não muda a ordem
  // desmarcados saem; chave sem cartão (pacote que não carregou ou foi removido) fica
  assert.deepStrictEqual(rotMerge(['t:1', 'p:velho', 'p:koi', 't:2'], known, ['t:2']), ['p:velho', 't:2']);
  assert.deepStrictEqual(rotMerge(['t:1', 'p:koi'], known, []), []);
  // teto igual ao do firmware (as ocorrências de 300 no código do rotSet, sem comentários)
  const ROTMAX = +html.match(/const ROTMAX=(\d+);/)[1];
  const album = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/modulos/album.cpp'), 'utf8');
  const rs = album.slice(album.indexOf('void rotSet('), album.indexOf('void rotLoop(')).replace(/\/\/.*$/gm, '');  // sem os comentários
  assert.deepStrictEqual(rs.match(/\b\d{3}\b/g), [String(ROTMAX), String(ROTMAX), String(ROTMAX)], 'ROTMAX do painel diferente do rotSet');
  // limite conferido no toque, ao salvar e no incluir de um: nunca grava pela metade
  const ed = html.slice(html.indexOf('function rotEdit('), html.indexOf('function rotToggle('));
  assert((ed.match(/rotOver\(/g) || []).length == 2, 'rotEdit confere o teto no toque e ao salvar');
  assert(line('function rotToggle(').includes('if(!on&&rotOver(n))return;'), 'rotToggle confere o teto');
  const toasts = [], rotOver = new Function('ROTMAX', 'toast', 't', 'return ' + line('const rotOver=').replace(/^const rotOver=/, '').replace(/;\s*\/\/.*$/, ''))(ROTMAX, m => toasts.push(m), x => x);
  assert(!rotOver(['x'.repeat(ROTMAX)]) && !toasts.length);   // no teto ainda cabe
  assert(rotOver(['x'.repeat(ROTMAX - 1), 'y']) && toasts.length == 1);   // a vírgula conta
  const big = Array.from({ length: 30 }, (_, i) => 'p:pacote-numero-' + String(i).padStart(2, '0'));
  assert(rotMerge([], big, big).join(',').length > ROTMAX);   // 13 nativos + 41 pacotes podem passar do teto
  // salvar: um POST só (rotPost), inclusive se só os tempos mudaram
  assert(ed.includes("ls==rotKeys().join(',')&&tt==old") && ed.includes("rotPost(ls,tt,'Rotation saved')") && (ed.match(/rotPost\(/g) || []).length == 1);
  assert(line('function rotPost(').includes('save({rot:l,rott:tt})') && line('function rotPost(').includes('s.cfg.rott!=tt'), 'rotPost grava e confere rodízio e tempos juntos');
  // tirar todos: cancelar não grava; confirmar grava a lista vazia uma vez; rodízio vazio nem pergunta
  const mk = (keys, ok) => { const calls = [], asked = [];
    const f = new Function('rotKeys', 'confirm', 't', 'rotPost', 'return ' + line('function rotClear('))(() => keys, q => (asked.push(q), ok), (s, ...a) => s.replace(/\{(\d)\}/g, (m, i) => a[i]), (...a) => calls.push(a));
    f(); return { calls, asked }; };
  assert.deepStrictEqual(mk(['t:1', 't:2'], false).calls, []);
  const yes = mk(['t:1', 't:2', 'p:koi'], true);
  assert.deepStrictEqual(yes.calls, [['', '', 'Rotation cleared']]);
  assert(yes.asked[0].includes('3 faces'));
  assert.deepStrictEqual(mk([], true), { calls: [], asked: [] });
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  for (const k of ['Edit rotation', 'Remove all from rotation', 'New ones go at the end, in the order tapped.', 'Default', '30 s', '1 min', '5 min', '15 min',
    'Choose an interval under "Rotate faces": without it, rotation stays stopped and per-face times do not apply.',
    'No more room on the clock', 'Rotation saved', 'Rotation saved. Choose the interval in "Rotate faces".',
    'The clock did not save it. Try again.', 'Remove the {0} faces from the rotation? The clock keeps the current one.', 'Rotation cleared', 'Cancel', 'Save'])
    assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução: ' + k);
  console.log('painel: rodízio em lote mantém a ordem, não duplica, preserva pacote sem cartão, respeita o teto de ' + ROTMAX + ' e confirma antes de esvaziar');
}
// Tempos por item: parse de rott, poda pela lista final e opção recebida fora das opções fixas.
{
  const line = s => { const i = html.indexOf(s); assert(i >= 0, s); return html.slice(i, html.indexOf('\n', i)); };
  const expr = line('const rotTimes=').replace(/^const rotTimes=/, '').replace(/;$/, '');
  const tempos = new Function('st', 'return (' + expr + ')()')({ cfg: { rott: 'p:casa=45,t:3=300' } });
  assert.deepStrictEqual(tempos, { 'p:casa': 45, 't:3': 300 });
  const str = new Function('return ' + line('const rotTimeStr=').replace(/^const rotTimeStr=/, '').replace(/;$/, ''))();
  assert.strictEqual(str(tempos, ['t:3']), 't:3=300', 'tempo de item retirado precisa ser podado');
  const ed = html.slice(html.indexOf('function rotEdit('), html.indexOf('function rotToggle('));
  assert(ed.includes("![30,60,300,900].includes(v)") && ed.includes("[[v,t('{0} s',v)]]"), 'valor fora da lista vira opção própria');
  assert(ed.includes('!rotTimeOver(tt)') && html.includes("rott:rotTimeStr(rotTimes(),n)"), 'teto e poda de rott antes de gravar');
  console.log('painel: tempos por item parseados, podados e com opção extra preservada');
}
// Editor de mostrador (web/editor.js, baixado do site só ao abrir): o painel só tem o botão e o carregador com SRI;
// todo texto do editor tem inglês e espanhol; o id é próprio (não substitui um pacote da galeria com o mesmo nome).
// A tabela de tamanhos é conferida pelo simulador (sim/editor_modelos.cjs e testEditorModels no sim.cpp).
{
  const src = fs.readFileSync(path.join(__dirname, '../web/editor.js'), 'utf8'), w = {};
  new Function('window', src)(w);
  const E = w.faceEditor;
  assert(html.includes('onclick="editor()">Create a face</button>'), 'botão do editor em "More faces"');
  const ld = html.slice(html.indexOf('async function editor('), html.indexOf('function closeSheet('));
  assert(ld.includes("s.src=SITE+'panel/editor-'+EDV+'.js';s.integrity=EDI;s.crossOrigin='anonymous'"), 'editor vem do site com SRI');
  assert(ld.includes("s.src='/editor.js'") && ld.includes('edJs=null'), 'painel de teste e nova tentativa sem internet');
  // textos: os de t('...') e os nomes de modelos, conteúdos, cores e campos
  const keys = new Set([...src.matchAll(/\bt\('([^']+)'/g)].map(m => m[1]));
  E.MODELS.forEach(m => keys.add(m[0]));
  Object.values(E.KINDS).forEach(k => keys.add(k[0]));
  for (const m of src.matchAll(/\b(?:sel|inp)\('([^']+)'/g)) keys.add(m[1]);
  for (const m of src.matchAll(/\['([^']+)', '(?:#|accent)/g)) keys.add(m[1]);   // cores
  for (const m of src.matchAll(/\['(?:bebas|pixel)', '([A-Z][^']+)'\]/g)) keys.add(m[1]);   // nomes das fontes
  keys.add('Opening the editor...');
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  for (const k of keys) assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução: ' + k);
  assert(keys.size >= 30, 'textos do editor: ' + keys.size);
  // id: "ed-" + nome + sufixo aleatório, dentro das regras do relógio (safeId, até 23)
  const safeId = new Function('return ' + html.match(/const safeId=(s=>\{[^\n]*?return o\})/)[1])();
  for (const n of ['Koi', 'Relógio da cozinha com nome bem comprido', '', '!!!']) {
    const id = E.newId(safeId, n);
    assert(/^ed-[a-z0-9-]{1,14}-[a-z0-9]{1,4}$/.test(id) && id.length <= 23 && safeId(id) == id, 'id: ' + id);
  }
  assert.notStrictEqual(E.newId(safeId, 'koi'), 'koi');
  console.log('painel: editor de mostrador sob demanda com SRI, ' + keys.size + ' textos traduzidos e id próprio');
}
// Página Miniapps (web/index.html): os pacotes que leem dados de fora ("x" do /api/faces) saem de Relógio e vão para a
// aba própria, logo abaixo de Relógio no menu; o cartão do Home Assistant mora lá; o mesmo envio de arquivo serve às duas
// páginas; o "Editar rodízio" lista os dois com um selo; e os textos novos têm inglês e espanhol.
{
  const isApp = new Function('return ' + html.match(/const isApp=(f=>[^;]*);/)[1])();
  assert(isApp({ x: 'lv_est,lv_pct' }) && !isApp({ x: '' }) && !isApp({}), 'isApp: só com campos de fora');
  assert(!isApp({ pkg: 'vinil', x: 'mu_st,mu_tit' }) && isApp({ pkg: 'musica-vidro', x: 'mu_st' }), 'isApp: o Vinil fica em Relógio');
  {  // noite em duas etapas: o aviso do painel segue a mesma conta do relógio (noite.h), em toda combinação de horas
    const fora = new Function('return ' + html.match(/fora=(\(a,b,o\)=>\{[^}]*\})/)[1])();
    const etapa = (cur, s, e, o) => { if (s == e) return 0; const l = (e - s + 1440) % 1440, p = (cur - s + 1440) % 1440; if (p >= l) return 0; const f = (o * 60 - s + 1440) % 1440; return f < l ? (p >= f ? 2 : 1) : 1440 - f <= 240 ? 2 : 1 };
    for (let s = 0; s < 24; s++) for (let e = 0; e < 24; e++) for (let o = 0; o < 24; o++) {
      let apaga = false; for (let h = 0; h < 24; h++) apaga = apaga || etapa(h * 60, s * 60, e * 60, o) == 2;
      assert.strictEqual(fora(s, e, o), !apaga, `noite ${s}-${e}, apagar às ${o}`);
    }
  }
  {  // ranking: só conta com o sim, uma vez por mostrador por dia; GPC, DNT e catálogo de teste nem perguntam
    const i = html.indexOf('const RANK='), src = html.slice(i, html.indexOf('// mudar de ideia', i)) + ';return{rankPref,rankConta}';
    const mk = (ls, nav, cai, rk = 0) => { const p = [], g = [], st = { cfg: { rk } }; return { p, g, st, ...new Function('localStorage', 'navigator', 'fetch', 'st', 'save', src)(ls, nav, (u, o) => { p.push([u, o]); return cai ? Promise.reject(1) : Promise.resolve() }, st, o => { g.push(o.rk); return Promise.reject(1) }) } };
    const a = mk({}, {}); assert.strictEqual(a.rankPref(), 0); a.rankPref(2).catch(() => {}); assert.strictEqual(a.rankPref(), 2); a.rankPref(1).catch(() => {}); assert.strictEqual(a.rankPref(), 1);
    assert.deepStrictEqual(a.g, [2, 1], 'ranking: a resposta vai para o relógio'); assert.strictEqual(mk({}, {}, false, 1).rankPref(), 1);
    const velho = mk({}, {}); delete velho.st.cfg.rk; assert.strictEqual(velho.rankPref(), 'x', 'ranking: firmware sem rk não pergunta');
    a.rankConta('koi'); a.rankConta('koi'); a.rankConta('duna');
    assert.deepStrictEqual(a.p.map(x => x[0].split('/').pop()), ['koi.txt', 'duna.txt'], 'ranking: um por mostrador por dia');
    assert(a.p.every(([u, o]) => u.startsWith('https://github.com/davicorrea0/smalltv-pomodoro/releases/download/contador-mostradores/') && o.credentials == 'omit' && o.referrerPolicy == 'no-referrer' && o.mode == 'no-cors'));
    const v = mk({ rankd: JSON.stringify({ d: '2020-01-01', i: ['koi'] }) }, {}, true); v.rankConta('koi'); assert.strictEqual(v.p.length, 1, 'ranking: outro dia conta, e GitHub fora do ar não quebra');
    for (const [ls, nav] of [[{}, { globalPrivacyControl: true }], [{}, { doNotTrack: '1' }], [{ catalog: 'x' }, {}], [{ site: 'x' }, {}], [null, {}]]) assert.strictEqual(mk(ls, nav).rankPref(1), 'x');
    const ligacao = [...html.matchAll(/rankConta\(|rankAsk\(/g)].length;
    assert(html.includes('.then(()=>rankPref(1)).then(()=>rankConta(id))'), 'ranking: só conta depois que o relógio gravou o sim');
    assert.strictEqual(html.split('delete c.lock;delete c.rk;').length, 3, 'ranking: o backup não leva a resposta, nem na ida nem na volta');
    assert.strictEqual(ligacao, 5, 'ranking: só a ficha da galeria conta (arquivo, editor e backup não)');
    assert.strictEqual(html.split("t('Count in the ranking')").length, 1, 'ranking: a ficha do mostrador não repete a opção');
    assert(/<h2>Security<[^]*?id="rkd"><summary>[^]*?id="rkc"[^]*?<h2>Updates</.test(html), 'ranking: a opção de tirar fica em Ajustes > Segurança');
    assert(html.includes("await loadFaces();return true}).catch(e=>{toast(t(String(e)));return false})"), 'install diz se deu certo');
  }
  {  // faixa do Metrô: o texto escolhido entra no pacote antes de instalar
    const i = html.indexOf('const faixaTxt='), [txt, faixa] = new Function(html.slice(i, html.indexOf('\nfunction faixaUI', i)) + ';return[faixaTxt,tarja]')();
    const novo = JSON.stringify({ layers: [{ type: 'rect' }, { type: 'text', text: { pt: 'LINHA' }, scroll: 200 }, { type: 'text', text: 'B' }] }), velho = JSON.stringify({ layers: [{ type: 'rect' }, { type: 'text', text: 'LINHA' }, { type: 'text', text: 'B' }] });
    const L = (j, k, s) => JSON.parse(faixa(j, k, s)).layers;
    assert.deepStrictEqual(L(novo, '', ''), JSON.parse(novo).layers, 'faixa: padrão não muda o pacote');
    assert.deepStrictEqual(L(novo, 'own', '   '), JSON.parse(novo).layers, 'faixa: frase vazia fica com o padrão');
    assert.strictEqual(L(novo, 'own', 'Café "às" 10 {HH} \\ \u{1F600}')[1].text, 'Café "às" 10 HH \\', 'faixa: aspas e acentos ficam; chaves e emoji saem');
    assert.strictEqual(L(novo, 'wx', '')[1].text, '{TEMP}° {WX}');
    assert(/\{FOCOS\}.*\{META\}/.test(L(novo, 'foco', '')[1].text.pt) && L(novo, 'foco', '')[2].text === 'B');
    assert(L(velho, 'own', 'OI')[1].scroll === 212 && L(novo, 'own', 'OI')[1].scroll === 200, 'faixa: pacote antigo ganha a janela');
    assert(Buffer.byteLength(txt('ç'.repeat(60))) <= 47 && txt('a'.repeat(60)).length === 47, 'faixa: até 47 bytes');
  }
  const bf = html.slice(html.indexOf('function buildFaces()'), html.indexOf('const rotKeys='));
  assert(bf.includes("(isApp(f)?a:f.pkg?d:g).appendChild(b)"), 'buildFaces: miniapp vai para #apps, não para Relógio');
  assert(html.includes("x:f.x||''"), 'loadFaces guarda os campos de fora de cada pacote');
  // aba: seção t4 depois da t3 (o tab() acende pela ordem das seções) e botão logo depois de Relógio no menu
  const t3 = html.indexOf('<section class="tab" id="t3">'), t4 = html.indexOf('<section class="tab" id="t4">');
  assert(t3 > 0 && t4 > t3 && html.indexOf('<section class="tab"', t3 + 10) == t4, 'a seção dos miniapps vem logo depois de Ajustes');
  const nav = html.slice(html.indexOf('<nav>'), html.indexOf('</nav>'));
  assert(nav.indexOf('data-t="0"') < nav.indexOf('data-t="4"') && nav.indexOf('data-t="4"') < nav.indexOf('data-t="1"'), 'Miniapps logo abaixo de Relógio');
  const pg = html.slice(t4, html.indexOf('</section>', t4));
  for (const id of ['id="apps"', 'id="appsnone"', 'id="apf"', 'id="hakey"', 'HOME-ASSISTANT.md']) assert(pg.includes(id), 'página Miniapps sem ' + id);
  assert(!html.slice(t3, t4).includes('id="hakey"'), 'o cartão do Home Assistant saiu de Ajustes');
  assert(html.includes("$('pkf').onchange=$('apf').onchange="), 'um envio só para mostrador e miniapp');
  assert(html.includes("if(i==4)appsLoad()"), 'a aba carrega o estado ao abrir');
  assert(html.includes("isApp(f)?[el('em','sel',t('mini app'))]:[]"), 'selo de miniapp no Editar rodízio');
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  for (const k of ['Mini apps', 'mini app', 'receiving data', 'no data now', 'Install a mini app from a file',
    'No mini apps installed. A mini app shows home data sent by Home Assistant on the clock, such as the washing machine, the lights or the plugs.',
    'Choose the mini app\'s .json. Tap a mini app to use it now or add it to the rotation, which is the same as the clock faces\'.'])
    assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução: ' + k);
  // mesma estrutura da aba Relógio: coluna com o cartão de cima (.side) e o Home Assistant/rodízio (.side2), e o corpo
  // com filtros, instalados, exemplos (instalação com um toque) e "Mais miniapps"
  for (const s of ['<div class="col1">', '<div class="side">', '<div class="side2">', '<div class="body">', 'id="apphero"', 'id="achips"', 'id="exa"', 'id="rotapps"', 'data-k="rotmin"', 'DESIGN-MINIAPPS.md'])
    assert(pg.includes(s), 'página Miniapps sem ' + s);
  assert(pg.indexOf('id="apps"') < pg.indexOf('id="exa"') && pg.indexOf('id="exa"') < pg.indexOf('id="apf"'), 'ordem: instalados, exemplos, mais miniapps');
  assert(html.includes("async function appsLoad(){exaLoad();"), 'os exemplos carregam ao abrir a aba');
  // loja: catálogo do site (docs/exemplos/index.json copiado pelo publicar.sh), origem fixa, sem gancho de teste
  assert(html.includes("const APPSCAT=SITE+'miniapps/'") && !html.includes('localStorage.raw') && !html.includes('localStorage.appscat'), 'loja: origem fixa no site');
  assert(/const r=await fetch\(APPSCAT\+e\.file\);if\(!r\.ok\)throw/.test(html), 'loja: resposta de erro (404) não pode virar pacote');
  assert(/if\(old\(e\)\)\{/.test(html.slice(html.indexOf('function exaSheet('))), 'loja: firmware antigo não instala, pede atualização');
  const loja = JSON.parse(fs.readFileSync(path.join(__dirname, '../docs/exemplos/index.json'), 'utf8')).apps;
  assert(loja.length >= 3, 'loja vazia');
  for (const e of loja) for (const k of ['id', 'name', 'file', 'preview', 'fw', 'fields', 'doc']) assert(e[k], 'loja: ' + e.id + ' sem ' + k);
  for (const e of loja.filter(e => e.group === 'ia')) assert(e.credit && /MIT/.test(e.credit) && /marca/.test(e.credit), 'loja: ' + e.id + ' sem crédito MIT e aviso de marca');
  const extra = ['de', 'ru', 'fr', 'zh', 'ko', 'tr'].map(l => JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n-' + l + '.json'), 'utf8')).dict);
  for (const k of ['Mini app on screen', 'Last mini app on screen', 'Not on screen now', 'No mini apps yet', 'Install one of the examples with one tap.', 'Rotation', 'Installed',
    'Mini apps store', 'How to set up on PC', 'More mini apps', 'With data', 'No data', 'No mini apps in this filter.', 'To make your own:', 'mini app design guide', 'example recipes',
    'Mini apps in the rotation: {0}. The rotation is shared with the faces.', 'No mini apps in the rotation. Tap a mini app and choose "Add to rotation".'])
    assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x) && extra.every(d => d[k]), 'sem tradução em todos os idiomas: ' + k);
  console.log('painel: página Miniapps abaixo de Relógio, com o cartão do Home Assistant; Relógio sem miniapps; rodízio com selo');
}
// Declarações que não podem virar comentário, avisos que não apagam os endereços guardados e dicionário sem protótipo.
(async () => {
  // `let shareJs` colado no fim de um comentário `//` sumia da página: "Compartilhar meu dia" dava ReferenceError (desde a 1.14)
  assert(/^let shareJs=null;/m.test(html), 'let shareJs=null precisa começar a linha (não pode ficar dentro de um comentário)');
  const sc = html.slice(html.lastIndexOf('<script'), html.lastIndexOf('</script>'));
  for (const l of sc.split('\n')) assert(!/\/\/.*\blet \w+=/.test(l.replace(/'[^']*'|"[^"]*"|`[^`]*`/g, '')), 'declaração dentro de comentário: ' + l.slice(0, 80));
  // avisos: sem ler os endereços do relógio, salvar ou testar mandaria campos vazios e apagaria o que estava guardado
  const run = async (loadOk) => {
    const sent = [], el = { hkw: { value: '' }, hkb: { value: '' } };
    const code = html.slice(html.indexOf('let hooksOk=false'), html.indexOf('// ---------- configurações (salva sozinho)'));
    const f = new Function('$', 'fetch', 'post', 'toast', 't', code + ';return {hooksLoad,hooksSave,hookTest}');
    const api = f(id => el[id], async () => { if (!loadOk) throw new Error('rede'); return { json: async () => ({ w: 'http://a', b: 'http://b' }) }; },
      async (u, b) => { sent.push(b.toString()); return { ok: true, status: 200, text: async () => '200' }; }, () => {}, s => s);
    return { api, sent, el };
  };
  let r = await run(false);
  await r.api.hooksLoad(); await r.api.hookTest('w'); await r.api.hooksSave();
  assert.deepStrictEqual(r.sent, [], 'leitura falhou: não pode salvar nem testar');
  r = await run(true);
  await r.api.hooksLoad();
  assert.strictEqual(r.el.hkw.value, 'http://a');
  await r.api.hooksSave();
  assert.deepStrictEqual(r.sent, ['w=http%3A%2F%2Fa&b=http%3A%2F%2Fb']);
  // nome de mostrador "constructor": não é tradução
  assert(html.includes('I18N=Object.create(null)'), 'I18N precisa ser um objeto sem protótipo');
  console.log('painel: compartilhar declarado, avisos só salvam depois de ler os endereços e o dicionário ignora nomes como "constructor"');
})();
// Envio de GIF e de fotos (web/index.html): o relógio mostra só o canto superior esquerdo de GIF acima de 240×240 e
// recusa acima de 480×480 (album.cpp, gifcheck.h); o painel avisa antes de enviar e confere o espaço livre.
(async () => {
  const j = html.indexOf('async function gifDim('), gifDim = new Function('return ' + html.slice(j, html.indexOf('\n', j)))();
  const hdr = (w, h) => new Blob([Buffer.from([0x47, 0x49, 0x46, 0x38, 0x39, 0x61, w & 255, w >> 8, h & 255, h >> 8, 0, 0])]);
  assert.deepStrictEqual(await gifDim(hdr(240, 240)), [240, 240]);
  assert.deepStrictEqual(await gifDim(hdr(498, 280)), [498, 280]);
  assert.deepStrictEqual(await gifDim(new Blob([Buffer.from('GIF89')])), [0, 0]);   // arquivo curto: sem aviso, o relógio decide
  // a recusa e o aviso usam as mesmas medidas do firmware
  const gifc = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/modulos/album.cpp'), 'utf8'), h = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/gifcheck.h'), 'utf8');
  // o desenho mora em album_gif_renderer.h: maior que 240 é cortado (centrado no topo, linhas fora da tela saem),
  // menor que 120 cresce em escala inteira
  const rend = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/album_gif_renderer.h'), 'utf8');
  assert(/gifCheck\(gifCheckRead, &file, 480, 480\)/.test(gifc) && /gh > 240 \? albumClk\.viewY0/.test(gifc) &&
         /int clipY0 = 0, int clipY1 = 240/.test(rend) && /if \(y < clipY0 \|\| y >= clipY1\) continue;/.test(rend),
         'o corte de GIF no relógio mudou: rever os avisos do painel');
  assert(h.includes('static const char *gifCheck('));
  const up = html.slice(html.indexOf("$('up').onchange="), html.indexOf("$('op').onsubmit="));
  assert(up.includes('gw>480||gh>480') && up.includes('gw>240||gh>240') && up.includes('room'), 'envio sem os avisos de GIF e de espaço');
  assert(html.includes("x.imageSmoothingQuality='high'"), 'foto reduzida sem suavização de qualidade');
  // o fluxo do envio, com o painel simulado: GIF só passa de 480 se o relógio aceitar, de 240 só com confirmação, e o espaço é conferido
  const flow = async (gifs, { free = 1e9, ok = true } = {}) => {
    const log = { sent: [], toasts: [], asked: [], alerts: [], gifDimCalls: 0 };
    const box = {};
    const code = html.slice(html.indexOf("$('up').onchange="), html.indexOf("$('op').onsubmit=")).replace(/^\$\('up'\)\.onchange=/, 'box.h=').replace(/;\s*$/, '');
    new Function('box', '$', 't', 'kb', 'toast', 'st', 'files', 'prep', 'fetch', 'confirm', 'gifDim', 'alert', code)(box, () => ({}), (s, ...a) => s.replace(/\{(\d)\}/g, (m, i) => a[i]),
      n => Math.round(n / 1024) + ' KB', m => log.toasts.push(m), { fs: { ok: true, total: free, used: 0 } }, () => {}, async f => (f.foto ? { blob: new Blob([Buffer.alloc(3000)]), name: f.name } : { blob: f, name: f.name }),
      async () => { log.sent.push(1); return { ok: true, text: async () => 'ok' }; }, m => (log.asked.push(m), ok), f => (log.gifDimCalls++, gifDim(f)), m => log.alerts.push(m));
    await box.h({ target: { files: gifs } });
    return log;
  };
  const g = (w, h, name = 'a.gif', size = 1000) => { const b = new Blob([Buffer.from([0x47, 0x49, 0x46, 0x38, 0x39, 0x61, w & 255, w >> 8, h & 255, h >> 8]), Buffer.alloc(size)]); b.name = name; return b; };
  let r = await flow([g(498, 280)]);
  assert.strictEqual(r.sent.length, 0); assert(r.alerts[0].includes('498×280') && r.alerts[0].includes('480×480'));   // recusado sem enviar
  r = await flow([g(498, 280, 'grande.gif'), g(240, 240, 'bom.gif')]);
  assert.strictEqual(r.sent.length, 1); assert(r.alerts[0].includes('grande.gif'));                                  // em lote, a recusa sobrevive ao "enviado" e ao próximo arquivo
  const foto = Object.assign(new Blob([Buffer.alloc(10)]), { name: 'a.jpg', foto: true });
  r = await flow([foto]);
  assert.strictEqual(r.sent.length, 1); assert.strictEqual(r.gifDimCalls, 0); assert.strictEqual(r.asked.length, 0);  // foto: não lê cabeçalho de GIF nem pergunta
  r = await flow([foto, foto, foto], { free: 16384, ok: true });
  assert.strictEqual(r.sent.length, 3); assert.strictEqual(r.asked.length, 1);                                       // sem espaço: uma pergunta por lote
  r = await flow([foto, foto, foto], { free: 16384, ok: false });
  assert.strictEqual(r.sent.length, 0); assert.strictEqual(r.asked.length, 1);                                       // "não" vale para o resto do lote
  r = await flow([g(300, 300)], { ok: false });
  assert.strictEqual(r.sent.length, 0); assert.strictEqual(r.asked.length, 1);                                       // cortado: não confirmou, não envia
  r = await flow([g(300, 300)], { ok: true });
  assert.strictEqual(r.sent.length, 1);                                                                              // cortado: confirmou
  r = await flow([g(240, 240)]);
  assert.strictEqual(r.sent.length, 1); assert.strictEqual(r.asked.length, 0);                                       // cabe: envia direto
  r = await flow([g(240, 240, 'a.gif', 40000)], { free: 30000, ok: false });
  assert.strictEqual(r.sent.length, 0); assert(r.asked[0].includes('Upload anyway'));                           // sem espaço: pergunta
  r = await flow([g(240, 240, 'a.gif', 5000), g(240, 240, 'b.gif', 5000)], { free: 16384 + 8192 + 4096, ok: false });
  assert.strictEqual(r.sent.length, 1); assert.strictEqual(r.asked.length, 1);                                       // o 1º cabe, o 2º já não (espaço descontado)
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  for (const k of ['GIF of {0}×{1}: the clock refuses anything above 480×480. Shrink the GIF before uploading.',
    'GIF of {0}×{1}: the clock shows only the top-left 240×240 corner. Upload anyway?', 'Only {0} free and {1} needed. Upload anyway?'])
    assert(dict[k] && dict[k].length == 2 && dict[k].every(x => x), 'sem tradução: ' + k);
  const note = [...html.matchAll(/<small>(Photos are cropped[^<]*)<\/small>/g)][0][1];
  assert(dict[note] && dict[note].every(x => x), 'a nota do álbum precisa de tradução');
  console.log('painel: avisa GIF acima de 240×240 (cortado) e de 480×480 (recusado), confere o espaço livre e reduz fotos com suavização alta');
})();

// Aba Fotos: as fotos passam na frente das prévias que já estão na fila, das menores para as maiores, com a
// mesma URL (&v=<tamanho>) na grade e na foto aberta; o backup ignora a cópia de 30 dias do navegador.
{
  const fn = html.match(/const imgQ=\[\];let imgBusy=false;\n(function qload[^\n]*\n)/)[1];
  const imgQ = [], loaded = [];
  const pump = () => {};
  const qload = new Function('imgQ', 'pump', fn + 'return qload')(imgQ, pump);
  qload({}, 'face1'); qload({}, 'face2');
  for (const [s, u] of [[3, 'big'], [1, 'small'], [2, 'mid']].sort((a, b) => a[0] - b[0])) qload({}, u, () => {}, 1);
  assert.deepStrictEqual(imgQ.map(x => x.src), ['small', 'mid', 'big', 'face1', 'face2'], 'fotos na frente, das menores para as maiores');
  qload({}, 'face3'); qload({}, 'outra', () => {}, 1);
  assert.deepStrictEqual(imgQ.map(x => x.src), ['small', 'mid', 'big', 'outra', 'face1', 'face2', 'face3'], 'prioridade nova entra depois das prioritárias, antes das prévias');
  assert(/fila\.sort\(\(a,b\)=>a\[0\]-b\[0\]\)\.forEach\(\(\[,i,u\]\)=>qload\(i,u,\(\)=>\{\},1\)\)/.test(html), 'files() enfileira as fotos com prioridade, por tamanho');
  const fsrc = html.slice(html.indexOf('function files()'), html.indexOf('function photoSheet('));
  assert(html.includes('.skel{') && html.includes('img.sk{') && fsrc.includes("class=\"sk\"") && fsrc.includes("d.className='skel'") && !fsrc.includes('loading="lazy"'), 'files() usa skeleton e img.sk sem loading=lazy na fila');
  assert(/\.scr\{[^}]*aspect-ratio:1/.test(html), '.scr precisa de aspect-ratio:1 para os skeletons não colapsarem');
  assert(/img\.sk\{[^}]*filter:blur\(/.test(html) && html.includes('.scr.lq::before{') && html.includes('__LQIP__'), 'blur-up LQIP esperado em web/index.html');
  assert(/function photoSheet[^\n]*i\.src=fsUrl\(x\)/.test(html), 'a foto aberta usa a mesma URL da grade');
  assert(/pega\('\/fs\?f='\+encodeURIComponent\(fl\[i\]\.n\),[^\n]*\{cache:'no-cache'\}\)/.test(html), 'o backup baixa o arquivo atual, sem o cache de 30 dias');
  const portal = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/modulos/web_portal.cpp'), 'utf8');
  assert(/max-age=2592000/.test(portal), '/fs guarda por 30 dias');
  console.log('painel: fotos na frente da fila (menores primeiro), mesma URL com tamanho na grade e na foto aberta, backup sem cache');
}

// Miniaturas e estados dos miniapps: a prévia guardada no relógio continua na fila; só miniapp tenta a capa
// publicada antes do catálogo. A tira de estados desaparece inteira se não estiver publicada, sem imagem quebrada.
{
  const src = html.match(/const faceImgs=(f=>[^\n]+);/)[1];
  const faceImgs = new Function('faceSrc', 'isApp', 'SITE', 'CATALOG', 'return ' + src)(
    f => '/face?pkg=' + f.pkg, f => !!f.x, 'https://site/', 'https://catalog/');
  assert.deepStrictEqual(faceImgs({ pkg: 'lavadora', x: 'lv_est,lv_txt' }), [
    '/face?pkg=lavadora', 'https://site/miniapps/lavadora.png', 'https://catalog/lavadora.png', null
  ], 'miniapp: relógio, site, catálogo e bloco com nome, nessa ordem');
  assert.deepStrictEqual(faceImgs({ pkg: 'koi', x: '' }), [
    '/face?pkg=koi', 'https://catalog/koi.png', null
  ], 'mostrador comum não pode tentar a pasta de miniapps');
  const bf = html.slice(html.indexOf('function buildFaces()'), html.indexOf('const rotKeys='));
  assert(bf.includes("si.loading='lazy';si.decoding='async';si.alt='';si.onerror=()=>w.remove()"), 'tira sem lazy/async ou sem sumir no erro');
  assert(bf.includes("si.src=SITE+'miniapps/'+encodeURIComponent(id)+'-estados.png'"), 'endereço da tira de estados');
  const apf = html.slice(html.indexOf("$('pkf').onchange=$('apf').onchange="), html.indexOf('// o pacote pede uma versão mínima'));
  assert(apf.indexOf("CATALOG+id+'.png'") < apf.indexOf("SITE+'miniapps/'+id+'.png'"), 'instalação só com JSON: catálogo antes da capa do miniapp');
  const pvSrc = html.match(/const pvLang=(.+?);  \/\//)[1], flSrc = html.match(/const faceLangUrls=([^\n]+);/)[1];
  const mkFl = LG => new Function('LG', 'LANGS', 'SITE', 'CATALOG', 'const pvLang=' + pvSrc + ';const faceLangUrls=' + flSrc + ';return faceLangUrls')(LG, ['pt','en','es','de','ru','fr','zh','ko','tr'], 'https://site/', 'https://catalog/');
  assert.deepStrictEqual(mkFl(0)({ t: 3 }, ['https://site/img/faces/face-3.png', null]), ['https://site/img/faces/face-3.png', null], 'pt mantém a URL padrão');
  assert.deepStrictEqual(mkFl(1)({ t: 3 }, ['https://site/img/faces/face-3.png', null]), ['https://site/img/faces/en/face-3.png', 'https://site/img/faces/face-3.png', null], 'en tenta prévia traduzida antes do fallback');
  assert.deepStrictEqual(mkFl(1)({ src: 'https://catalog/koi.png' }, ['https://catalog/koi.png', null]), ['https://catalog/en/koi.png', 'https://catalog/koi.png', null], 'galeria tenta pasta do idioma antes do fallback');
  assert.deepStrictEqual(mkFl(7)({ t: 3 }, ['https://site/img/faces/face-3.png', null]), ['https://site/img/faces/ko/face-3.png', 'https://site/img/faces/face-3.png', null], 'coreano usa a pasta ko');
  // instalado: a imagem do site no idioma do painel vem antes da guardada no relógio; miniapp continua como estava
  const inst = ['/face?pkg=koi', 'https://catalog/koi.png', null];
  assert.deepStrictEqual(mkFl(6)({ pkg: 'koi' }, inst), ['https://catalog/zh/koi.png', 'https://catalog/koi.png', '/face?pkg=koi', null], 'instalado em chinês');
  assert.deepStrictEqual(mkFl(0)({ pkg: 'koi' }, inst), ['https://catalog/koi.png', '/face?pkg=koi', null], 'instalado em português');
  assert.deepStrictEqual(mkFl(6)({ pkg: 'casa-luzes', x: 'l1' }, inst), inst, 'miniapp instalado não muda');
  assert(html.indexOf('setLang(panelLg(s))') > html.indexOf(' st=s;at=Date.now();'), 'load: st=s antes do setLang, senão a lista de idiomas mostra o anterior');
  // idioma 6 sem pacote: reenvia o escolhido neste navegador, uma vez; nunca com um pacote guardado (lpk) nem sem memória
  const lpc = html.slice(html.indexOf('function lpCheck('), html.indexOf('function langPack('));
  const manda = (cfg, m, ok = 1) => { const o = []; const f = new Function('LPK', 'localStorage', 'o', 'let lpSent=0;const langPack=(c)=>{lpSent=1;o.push(c)};' + lpc + ';return lpCheck')({ zh: ['v', 'i', 'aa'], ko: ['v', 'i', 'bb'] }, { lpc: m }, o); f({ cfg, fs: { ok } }); f({ cfg, fs: { ok } }); return o.join(); };
  assert.deepStrictEqual([manda({ lang: 6 }, 'ko'), manda({ lang: 6 }), manda({ lang: 6, lpk: 'ko' }, 'ko'), manda({ lang: 6 }, 'ko', 0), manda({ lang: 1 }, 'ko'), manda({ lang: 6, lp: { c: 'zh', crc: 'aa' } }, 'ko'), manda({ lang: 6, lp: { c: 'zh', crc: 'zz' } })], ['ko', '', '', '', '', '', 'zh']);
  assert.deepStrictEqual(mkFl(6)({ pkg: 'ed-meu' }, inst), inst, 'mostrador do editor não existe no site');
  // idioma do painel pelo estado do relógio: pacote zh = 6, ko = 7, tr = 8; idioma 6 sem pacote e sem escolha guardada = inglês
  const linha = s => { const i = html.indexOf(s); assert(i >= 0, s); return html.slice(i, html.indexOf('\n', i)); };
  const mkLg = lpc => new Function('LANGS', 'LPK', 'localStorage', linha('function lpCode(') + ';' + linha('function panelLg(') + ';return panelLg')(['pt','en','es','de','ru','fr','zh','ko','tr'], { zh: 1, ko: 1, tr: 1 }, { lpc });
  assert.strictEqual(mkLg('ko')({ cfg: { lang: 6, lp: { c: 'tr' } } }), 8);
  assert.strictEqual(mkLg('tr')({ cfg: { lang: 6 } }), 8);
  assert.deepStrictEqual([mkLg()({ cfg: { lang: 6, lp: { c: 'zh' } } }), mkLg('zh')({ cfg: { lang: 6, lp: { c: 'ko' } } }), mkLg('ko')({ cfg: { lang: 6 } }), mkLg()({ cfg: { lang: 6 } }), mkLg('ko')({ cfg: { lang: 4 } }), mkLg()({ cfg: { lang: 0 } })], [6, 7, 7, 1, 4, 0]);
  // pacote que este painel não conhece (de uma versão mais nova): inglês, mesmo com outra escolha guardada
  assert.deepStrictEqual([mkLg()({ cfg: { lang: 6, lp: { c: 'xx' } } }), mkLg('ko')({ cfg: { lang: 6, lp: { c: 'xx' } } })], [1, 1]);
  const dict = JSON.parse(fs.readFileSync(path.join(__dirname, '../web/i18n.json'), 'utf8')).dict;
  assert.deepStrictEqual(dict['Reads'], ['Lê', 'Lee']);
  console.log('painel: miniapp reserva capa no site antes do catálogo, mostrador comum não; tira some no erro e "Reads" está traduzido');
}

// Mostradores: /api/faces cortado no meio (Wi-Fi fraco, relógio ocupado) não deixa Relógio e Miniapps vazios.
// Três tentativas; se todas falharem, abrir a aba Relógio ou Miniapps tenta de novo.
(async () => {
  const fn = html.match(/\nfunction loadFaces\(n=0\)\{[\s\S]*?loadFaces\(n\+1\)\)\}\)\}/)[0];
  const run = async (falhas) => {
    let chamadas = 0, montou = 0;
    const env = {
      fetch: async () => { chamadas++; if (chamadas <= falhas) return { ok: true, json: async () => { throw SyntaxError('corte') } }; return { ok: true, json: async () => [{ n: 'A', d: '' }] } },
      setTimeout: f => f(), buildFaces: () => montou++, $: () => ({ dataset: {} }), st: null, metaTried: true, CATALOG: '', FACES: [],
    };
    const loadFaces = new Function(...Object.keys(env), fn + ';return loadFaces')(...Object.values(env));
    let erro = null;
    await loadFaces().catch(e => erro = e);
    return { chamadas, montou, erro };
  };
  let r = await run(2);
  assert.deepStrictEqual([r.chamadas, r.montou, r.erro], [3, 1, null], 'duas respostas cortadas e a terceira vem: a lista aparece');
  r = await run(5);
  assert.strictEqual(r.chamadas, 3); assert.strictEqual(r.montou, 0); assert(r.erro, 'depois de três falhas desiste (sem repetir para sempre)');
  assert(/if\(\(i==0\|\|i==4\)&&!FACES\.length\)facesOnce\(\)\.catch\(\(\)=>\{\}\);/.test(html), 'abrir Relógio ou Miniapps sem a lista tenta de novo');
  assert(/i18n\(\);loadI18n\(\);facesOnce\(\)\.catch\(\(\)=>\{\}\);/.test(html), 'a abertura do painel não deixa erro solto');
  // abertura na aba Relógio: a busca da abertura e a do tab(0) são o mesmo pedido
  const once = html.match(/\nlet facesReq=null;const facesOnce=[^\n]*\n/)[0];
  let pedidos = 0, soltar;
  const env = { fetch: () => { pedidos++; return new Promise(r => soltar = () => r({ ok: true, json: async () => [{ n: 'A', d: '' }] })) },
    setTimeout: f => f(), buildFaces: () => {}, $: () => ({ dataset: {} }), st: null, metaTried: true, CATALOG: '' };
  const fo = new Function(...Object.keys(env), 'let FACES=[];' + fn + once + ';return {facesOnce,len:()=>FACES.length}')(...Object.values(env));
  const a1 = fo.facesOnce(), a2 = fo.facesOnce();
  assert.strictEqual(pedidos, 1, 'abrir o painel na aba Relógio pede a lista uma vez só');
  soltar(); await a1; await a2;
  assert.strictEqual(fo.len(), 1);
  fo.facesOnce(); assert.strictEqual(pedidos, 2, 'depois de terminar, uma nova busca pode sair');
  console.log('painel: lista de mostradores tenta três vezes, uma busca por vez, e de novo ao abrir Relógio ou Miniapps');
})();

// Endereço por aba: /focus abre o Foco mesmo com outra aba guardada; "/" mostra a aba guardada no endereço sem criar
// histórico; trocar de aba empilha (o voltar do celular volta para a aba anterior) e o voltar troca de aba sem empilhar
// de novo; nomes fixos em inglês, na ordem dos índices, iguais aos do firmware (painel_etag_test.cjs).
{
  const abas = html.match(/\nconst ABAS=\[[^\n]*\n/)[0];
  const ini = html.match(/let t0=0;try\{t0=\+localStorage\.tab\|\|0\}catch\(e\)\{\}[^\n]*\naddEventListener\('popstate'[^\n]*/)[0];
  const end = html.match(/if\(ABAS\[i\]&&abaUrl\(\)!=i\)history\[abaPronta\?'pushState':'replaceState'\]\(null,'','\/'\+ABAS\[i\]\);abaPronta=1;/)[0];
  const abrir = (pathname, guardada) => {
    const location = { pathname }, ls = { tab: guardada }, trocas = [], pilha = [pathname], ouvintes = {};
    let curTab = 0, pos = 0;
    const history = {
      replaceState: (a, b, u) => { pilha[pos] = u; location.pathname = u },
      pushState: (a, b, u) => { pilha.splice(++pos); pilha.push(u); location.pathname = u },
    };
    const voltar = () => { location.pathname = pilha[--pos]; ouvintes.popstate() };
    const addEventListener = (n, f) => ouvintes[n] = f, poll = () => {}, sessLoad = () => {};
    let ABAS, abaUrl, abaPronta, tab;
    eval(abas.replace('const ', '').replace(',abaUrl=', ';abaUrl=').replace(';let abaPronta=0', ';abaPronta=0') +
      'tab=i=>{curTab=i;trocas.push(i);' + end + '};' + ini.replace(/localStorage/g, 'ls'));
    return { location, trocas, pilha, voltar, get pos() { return pos }, get cur() { return curTab }, tab: i => tab(i) };
  };
  assert.deepStrictEqual(html.match(/const ABAS=(\[[^\]]*\])/)[1], "['clock','focus','photos','settings','miniapps']", 'nomes fixos, na ordem dos índices de tab()');
  let r = abrir('/focus', 3);
  assert.deepStrictEqual([r.trocas, r.pilha], [[1], ['/focus']], '/focus abre o Foco mesmo com Ajustes guardado, sem regravar');
  r = abrir('/', 2);
  assert.deepStrictEqual([r.trocas, r.pilha], [[2], ['/photos']], '"/" abre a aba guardada e o endereço passa a mostrá-la, sem empilhar');
  r = abrir('/xyz', 0);
  assert.deepStrictEqual([r.trocas, r.pilha], [[0], ['/clock']], 'caminho desconhecido é ignorado');
  r.tab(4); r.tab(1); r.tab(1);
  assert.deepStrictEqual(r.pilha, ['/clock', '/miniapps', '/focus'], 'trocar de aba empilha; a mesma aba de novo não');
  r.voltar();
  assert.deepStrictEqual([r.cur, r.pilha.length, r.pos], [4, 3, 1], 'voltar troca para a aba anterior sem empilhar');
  r.voltar();
  assert.strictEqual(r.cur, 0, 'voltar de novo chega à primeira aba; mais um voltar sai do painel');
  assert(!/hashchange|location\.hash/.test(html), 'sem endereço por #');
  console.log('painel: endereço por aba (/clock, /focus, /photos, /settings, /miniapps) vale mais que a aba guardada, e o voltar volta de aba');
}

// Botão "Atualizar": o doUpdate manda o firmware por XMLHttpRequest (para mostrar o progresso), que não passa pelo
// fetch que põe o X-SmallTV; o /update (authOk -> panelOk) recusa sem ele. Roda o doUpdate real e confere os cabeçalhos.
{
  const ota = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/modulos/ota_update.cpp'), 'utf8');
  assert(/auto authOk = \[\] \{\s*if \(!panelOk\(\)\) return false;/.test(ota), 'o POST /update exige panelOk (X-SmallTV)');
  const ini = html.indexOf('async function doUpdate(){'), fim = html.indexOf('\n// ---------- backup', ini);
  assert(ini > 0 && fim > ini, 'doUpdate no painel');
  const rodar = async (upd) => {
    const enviados = [], el = () => ({ style: {}, classList: { add() {}, remove() {} }, querySelector: () => ({ style: {} }), textContent: '', innerHTML: '' });
    class XHR {
      constructor() { this.h = {}; this.upload = {} }
      open(m, u) { this.m = m; this.u = u }
      setRequestHeader(k, v) { this.h[k] = v }
      send(b) { enviados.push({ m: this.m, u: this.u, h: this.h, b }); this.status = 200; this.responseText = 'Update Success! Rebooting...'; this.onload() }
    }
    const blob = { size: 4 }, fetch = async () => ({ blob: async () => blob });
    let erro = null;
    const f = new Function('UPD', 'st', 'confirm', 't', '$', 'fetch', 'SITE', 'FormData', 'XMLHttpRequest', 'toast', 'showUpdate', 'location', 'setTimeout', 'backup',
      'let updating=false;' + html.slice(ini, fim) + ';return doUpdate');
    const doUpdate = f(upd, { fs: { l2: 1 } }, () => true, (s, ...a) => s.replace(/\{(\d)\}/g, (_, i) => a[i]), el, fetch, 'https://x/',
      class { append() {} }, XHR, m => { erro = m }, () => {}, { reload() {} }, () => {}, async () => true);
    await doUpdate();
    return { enviados, erro };
  };
  (async () => {
    for (const gz of [0, 1]) {
      const r = await rodar(gz ? { version: '9.9.9', gz: 'f.bin.gz', gzsig: 'AAA', gzsize: 4 } : { version: '9.9.9', file: 'f.bin', sig: 'BBB', size: 4 });
      assert.strictEqual(r.erro, null, 'atualização sem erro: ' + r.erro);
      assert.strictEqual(r.enviados.length, 1, 'um POST');
      const e = r.enviados[0];
      assert.deepStrictEqual([e.m, e.u], ['POST', '/update']);
      assert.strictEqual(e.h['X-SmallTV'], '1', 'o XHR do botão Atualizar leva X-SmallTV (' + (gz ? '.gz' : '.bin') + ')');
      assert.strictEqual(e.h['X-Firmware-Sig'], gz ? 'AAA' : 'BBB', 'e a assinatura do arquivo certo');
    }
    console.log('painel: o botão Atualizar manda X-SmallTV e a assinatura no POST /update (.bin e .bin.gz)');
  })().catch(e => { console.error(e); process.exit(1) });
}
// Backup do painel: só vale como completo (true) se TODAS as partes vieram; uma falha calada aqui vira perda de dados.
(async () => {
  const i = html.indexOf('async function backup(){'), src = html.slice(i, html.indexOf('\nfunction migDone()', i));
  const cheio = () => ({
    '/api/state': { ver: '1.28.0', cfg: { theme: 1, lock: 1 } }, '/api/stats': { days: [1] }, '/api/sessoes': { set: 1, l: 'a' },
    '/api/hooks': { start: 'x' }, '/api/faces': [{ pkg: 'meu', n: 'Meu' }, { n: 'LCD' }], '/api/files': { files: [{ n: '/image/a.jpg', s: 3 }] },
    '/fs?f=%2Fimage%2Fa.jpg': new Uint8Array([1, 2, 3]).buffer });
  const roda = async (muda = {}) => {
    const R = { ...cheio(), ...muda }, avisos = [], toasts = [], arquivos = [], pedidos = {};
    const fetch = async u => {
      pedidos[u] = (pedidos[u] || 0) + 1;
      let r = R[u]; if (typeof r == 'function') r = r(pedidos[u]);
      if (r === 'rede') throw new TypeError('Failed to fetch');
      const st = typeof r == 'number' ? r : 200;
      return { ok: st == 200, status: st, json: async () => r, arrayBuffer: async () => r };
    };
    const t = (k, ...a) => k.replace(/\{(\d)\}/g, (_, n) => a[n]);
    const f = new Function('fetch', 'document', 'URL', 'Blob', 'setTimeout', 'toast', 'alert', 't', 'b64', 'sessionCheck', 'FACES', src + ';return backup')(
      fetch, { querySelector: () => null, createElement: () => ({ click() {} }) }, { createObjectURL: () => 'x', revokeObjectURL() {} },
      class { constructor(p) { arquivos.push(JSON.parse(p[0])); } }, (fn, ms) => ms < 10000 && fn(), x => toasts.push(x), x => avisos.push(x), t,
      b => Buffer.from(b).toString('base64'), l => ({ lista: l }), []);
    return { ok: await f(), avisos, toasts, arq: arquivos[0], pedidos };
  };
  let r = await roda();
  assert.strictEqual(r.ok, true); assert.deepStrictEqual(r.avisos, []);
  assert.deepStrictEqual(r.arq.faces, ['meu'], 'a lista de mostradores vem do relógio, não da tela');
  assert.deepStrictEqual(r.arq.media, [{ n: '/image/a.jpg', d: 'AQID' }]);
  assert.strictEqual(r.arq.sessoes, 'a'); assert(!('lock' in r.arq.cfg));
  for (const [u, nome] of [['/api/stats', 'History'], ['/api/sessoes', 'Focus plans'], ['/api/hooks', 'Notifications'], ['/api/faces', 'Faces'], ['/api/files', 'Photos and GIFs'], ['/fs?f=%2Fimage%2Fa.jpg', 'Photos and GIFs (a.jpg)']])
    for (const falha of [500, 'rede']) {
      r = await roda({ [u]: falha });
      assert.strictEqual(r.ok, false, `${u} (${falha}) não pode passar por backup completo`);
      assert(r.arq && r.avisos.length == 1 && r.avisos[0].includes('Missing: ' + nome + '.'), `${u}: o aviso diz o que faltou`);
      assert.strictEqual(r.pedidos[u], 3, `${u}: três tentativas`);
      assert(!r.toasts.some(x => x.startsWith('Backup saved')), `${u}: sem mensagem de sucesso`);
    }
  r = await roda({ '/fs?f=%2Fimage%2Fa.jpg': new Uint8Array([1]).buffer });
  assert.strictEqual(r.ok, false, 'foto cortada no meio não conta como salva'); assert.deepStrictEqual(r.arq.media, []);
  {  // o relógio saiu da rede no meio das fotos: para depois de 3, sem repetir a espera em cada uma
    const files = [...Array(9)].map((_, k) => ({ n: `/image/${k}.jpg`, s: 1 })), muda = { '/api/files': { files } };
    for (const x of files) muda['/fs?f=' + encodeURIComponent(x.n)] = 'rede';
    r = await roda(muda);
    assert.strictEqual(r.ok, false); assert.strictEqual(Object.keys(r.pedidos).filter(u => u.startsWith('/fs')).length, 3);
    assert(r.avisos[0].includes('Photos and GIFs (0.jpg, 1.jpg, 2.jpg, +6)'), r.avisos[0]);
  }
  r = await roda({ '/api/hooks': n => n < 3 ? 'rede' : { start: 'x' } });
  assert.strictEqual(r.ok, true, 'uma falha passageira é repetida');
  r = await roda({ '/api/sessoes': 404 });
  assert.strictEqual(r.ok, true, 'firmware antigo sem /api/sessoes não é falha'); assert(!('sessoes' in r.arq));
  r = await roda({ '/api/state': 500 });
  assert.strictEqual(r.ok, false); assert(!r.arq, 'sem os ajustes não há arquivo');
  console.log('painel: backup só vale como completo com todas as partes; falha avisa o que faltou');
})().catch(e => { console.error(e); process.exit(1); });

// Restaurar backup: o mostrador que falta vem da galeria; se não está lá, da loja de miniapps; um download que falha conta como perdido
(async () => {
  const i = html.indexOf("$('rbk').onchange="), fim = html.indexOf('// ---------- avisos de fim de fase', i);
  const j = html.indexOf('async function runSteps('), passos = html.slice(j, html.indexOf('\n', j));
  const instalar = async (faces, falha) => {
    const pedidos = [], avisos = [], rbk = {}, resp = (corpo, ok = true) => ({ ok, status: ok ? 200 : 404, json: async () => corpo, text: async () => '', blob: async () => new Blob([JSON.stringify(corpo)]) });
    const rede = async (u, o) => {
      if (o && o.method === 'POST') { pedidos.push(JSON.parse(await o.body.get('face').text()).id); return resp({}); }
      if (u === 'G/index.json') return falha === 'galeria' ? Promise.reject(new TypeError('rede')) : resp({ faces: [{ id: 'gato', file: 'gato.json', preview: 'gato.png' }] });
      if (u === 'L/index.json') return resp({ apps: [{ id: 'musica-mini', file: 'musica-mini.json', preview: 'musica-mini.png' }] });
      return resp({ id: u.replace(/^.*\/|\.json$/g, '') }, u !== falha);
    };
    new Function('$', 'FACES', 'CATALOG', 'APPSCAT', 'fetch', 't', 'toast', 'alert', 'confirm', 'save', 'post', 'loadStats', 'loadFaces', 'sessLoad', 'files', 'st', 'filled', 'migDone', passos + html.slice(i, fim))(
      () => rbk, [], 'G/', 'L/', rede, (s, ...a) => s.replace('{0}', a[0]), x => avisos.push(x), x => avisos.push(x), () => true, async () => {}, async () => resp({}), async () => {}, async () => {}, async () => {}, () => {}, null, false, () => {});
    await rbk.onchange({ target: { value: '', files: [{ text: async () => JSON.stringify({ app: 'smalltv-pomodoro', cfg: { theme: 1 }, faces }) }] } });
    return { pedidos, fim: avisos.pop() };
  };
  let r = await instalar(['gato', 'musica-mini']);
  assert.deepStrictEqual(r.pedidos, ['gato', 'musica-mini']);
  assert.strictEqual(r.fim, 'Backup restored');
  r = await instalar(['gato', 'musica-mini'], 'galeria');   // sem a galeria, a loja continua valendo
  assert.deepStrictEqual(r.pedidos, ['musica-mini']);
  assert(r.fim.includes('1 face(s)'), r.fim);
  r = await instalar(['musica-mini'], 'L/musica-mini.json');   // 404 no arquivo: não instala a página de erro
  assert.deepStrictEqual(r.pedidos, []);
  assert(r.fim.includes('1 face(s)'), r.fim);
  r = await instalar(['feito-por-mim']);
  assert(r.fim.includes('1 face(s)'), r.fim);
  console.log('painel: restaurar backup busca o que falta na galeria e na loja de miniapps');
})().catch(e => { console.error(e); process.exit(1); });
