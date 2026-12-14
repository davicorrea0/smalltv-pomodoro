// Promoção de uma versão de teste (beta) a estável, sem recompilar: usado por scripts/publicar.sh --promover <versão>.
//
// A versão promovida é a MESMA que está no beta (os arquivos são copiados byte a byte de firmware/beta[/l2]/ para
// firmware[/l2]/), então a entrada do latest.json é a do beta.json com:
//  - file/gz apontando para a pasta estável (nunca para beta/, que o próximo beta sobrescreve);
//  - as notas de notas/<versão>.json do main (sem marca de teste nem a ponte do beta: ver conferirNotas);
//  - a data da promoção.
// O latest.json sai do scripts/ponte.cjs (topo = ponte do estável, "l2" = a versão promovida, se ela não couber na
// janela antiga). Testado pelo sim/promover_test.cjs.
const P = require('./ponte.cjs');

const MARCA_TESTE = /\((teste|test|prueba)\)/i;
// "Inclui tudo da 1.26.2:" (o cabeçalho dos itens de uma versão anterior) pode citar a ponte do beta
const INCLUI = /^(Inclui tudo da|Includes everything from|Incluye todo lo de la) [0-9.]+:$/;

// Problemas das notas do estável (lista vazia = ok). As notas vêm de notas/<versão>.json do origin/main e NÃO são
// reescritas aqui: o mesmo texto vai para o latest.json, para o release e para a página Versões. Recusa marca de
// teste e menção à ponte do beta quando ela não é a do estável (no beta a ponte é a 1.26.2; no estável, a 1.26.1).
function conferirNotas(notas, { ponteBeta, ponteEstavel } = {}) {
  const erros = [];
  for (const l of ['pt', 'en', 'es']) if (!notas || !Array.isArray(notas[l]) || !notas[l].length) erros.push('notas sem ' + l);
  const ponte = ponteBeta && ponteBeta !== ponteEstavel
    ? new RegExp('(^|[^0-9.])' + ponteBeta.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + '(?![0-9]|\\.[0-9])') : null;
  for (const [l, itens] of Object.entries(notas || {})) for (const t of Array.isArray(itens) ? itens : []) {
    if (MARCA_TESTE.test(t)) erros.push(l + ': marca de versão de teste em "' + t.slice(0, 60) + '…"');
    if (ponte && ponte.test(t) && !INCLUI.test(t)) erros.push(l + ': cita a ponte do beta (' + ponteBeta + '; no estável é a ' + ponteEstavel + ') em "' + t.slice(0, 60) + '…"');
  }
  return erros;
}

// A entrada da versão no beta.json (topo ou l2), ou null.
function entradaBeta(beta, versao) {
  if (!beta) return null;
  if (beta.l2 && beta.l2.version === versao) return { entrada: beta.l2, l2: true };
  if (beta.version === versao) { const { l2, ponte, ...t } = beta; return { entrada: t, l2: false }; }
  return null;
}

// Monta o latest.json novo. latest/beta: os JSON que estão no site; data: AAAA-MM-DD; notas: notas/<versão>.json.
// Devolve { json, prefixoBeta, prefixoEstavel, cabe, ponteBeta, ponteEstavel, errosNotas } (prefixos: "beta/l2/" → "l2/", "beta/" → "").
function montarLatest({ latest, beta, versao, data, notas }) {
  const e = entradaBeta(beta, versao);
  if (!e) throw new Error('a versão ' + versao + ' não está no beta.json do site (nem no topo nem no l2)');
  const b = e.entrada;
  const prefixoBeta = e.l2 ? 'beta/l2/' : 'beta/';
  if (b.file !== prefixoBeta + 'smalltv-pomodoro.bin' || b.gz !== prefixoBeta + 'smalltv-pomodoro.bin.gz')
    throw new Error('a entrada de ' + versao + ' no beta.json não aponta para ' + prefixoBeta + ' (file=' + b.file + ', gz=' + b.gz + ')');
  const cabe = P.cabeJanela(b.size, b.gzsize || 0);
  if (e.l2 === cabe) throw new Error('a ' + versao + (cabe ? ' cabe' : ' não cabe') + ' na janela antiga, mas está ' + (e.l2 ? 'no l2' : 'no topo') + ' do beta.json');
  if (latest && P.vnum(latest.version) >= P.vnum(versao)) throw new Error('o topo do latest.json já é a ' + latest.version + ': nada a promover');
  if (latest && latest.l2 && P.vnum(latest.l2.version) >= P.vnum(versao)) throw new Error('o l2 do latest.json já é a ' + latest.l2.version);
  const prefixoEstavel = prefixoBeta.slice('beta/'.length);  // "l2/" ou ""
  // ponte do estável: a atual do latest.json (se a versão vai para o l2) ou a própria versão (se vira o topo)
  const ponteEstavel = cabe ? versao : latest && latest.version;
  const nova = {
    ...b, date: data,
    file: prefixoEstavel + 'smalltv-pomodoro.bin', gz: prefixoEstavel + 'smalltv-pomodoro.bin.gz',
    notes: notas,
  };
  const ponteBeta = e.l2 ? beta.version : null;
  const json = P.montar({ atual: latest, reserva: null, nova, cabe });
  return { json, prefixoBeta, prefixoEstavel, cabe, ponteBeta, ponteEstavel, errosNotas: conferirNotas(notas, { ponteBeta, ponteEstavel }) };
}

module.exports = { conferirNotas, entradaBeta, montarLatest, MARCA_TESTE };

