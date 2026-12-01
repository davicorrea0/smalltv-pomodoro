// Promoção de uma versão de teste (beta) a estável, sem recompilar: usado por scripts/publicar.sh --promover <versão>.
//
// A versão promovida é a MESMA que está no beta (os arquivos são copiados byte a byte de firmware/beta[/l2]/ para
// firmware[/l2]/), então a entrada do latest.json é a do beta.json com:
//  - file/gz apontando para a pasta estável (nunca para beta/, que o próximo beta sobrescreve);
//  - as notas sem a marca de teste ("(teste)", "(test)", "(prueba)");
//  - a menção à ponte do beta trocada pela ponte do estável (no beta a ponte é a 1.26.2; no estável, a 1.26.1);
//  - a data da promoção.
// O latest.json sai do scripts/ponte.cjs (topo = ponte do estável, "l2" = a versão promovida, se ela não couber na
// janela antiga). Testado pelo sim/promover_test.cjs.
const P = require('./ponte.cjs');

const MARCA_TESTE = /\s*\((teste|test|prueba)\)/gi;

// Notas do estável: tira a marca de teste e troca a versão-ponte do beta pela do estável (palavra inteira).
function notasEstaveis(notas, { ponteBeta, ponteEstavel } = {}) {
  const troca = ponteBeta && ponteEstavel && ponteBeta !== ponteEstavel
    ? new RegExp('(^|[^0-9.])' + ponteBeta.replace(/\./g, '\\.') + '(?![0-9]|\\.[0-9])', 'g') : null;
  const out = {};
  for (const [lang, itens] of Object.entries(notas)) {
    out[lang] = itens.map(s => {
      let t = s.replace(MARCA_TESTE, '');
      if (troca) t = t.replace(troca, (m, a) => a + ponteEstavel);
      return t;
    });
  }
  return out;
}

// A entrada da versão no beta.json (topo ou l2), ou null.
function entradaBeta(beta, versao) {
  if (!beta) return null;
  if (beta.l2 && beta.l2.version === versao) return { entrada: beta.l2, l2: true };
  if (beta.version === versao) { const { l2, ponte, ...t } = beta; return { entrada: t, l2: false }; }
  return null;
}

// Monta o latest.json novo. latest/beta: os JSON que estão no site; data: AAAA-MM-DD.
// Devolve { json, prefixoBeta, prefixoEstavel, cabe } (prefixos: "beta/l2/" → "l2/", "beta/" → "").
function montarLatest({ latest, beta, versao, data }) {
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
    notes: notasEstaveis(b.notes, { ponteBeta: e.l2 ? beta.version : null, ponteEstavel }),
  };
  const json = P.montar({ atual: latest, reserva: null, nova, cabe });
  return { json, prefixoBeta, prefixoEstavel, cabe };
}

module.exports = { notasEstaveis, entradaBeta, montarLatest, MARCA_TESTE };

