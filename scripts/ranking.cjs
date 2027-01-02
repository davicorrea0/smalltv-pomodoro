// Contador de downloads dos mostradores (a ordem "Mais baixados" da loja do site).
//
// Uso: node scripts/ranking.cjs <pasta do site>            mostra o que falta e a contagem de hoje
//      node scripts/ranking.cjs <pasta do site> --enviar   envia o arquivo dos mostradores que ainda não têm um
//
// O release fixo "contador-mostradores" tem um arquivo <id>.txt por mostrador do catálogo. A loja busca esse arquivo
// quando alguém baixa o mostrador, e o GitHub soma em download_count: sem servidor, cookie ou identificador.
// Nunca apague nem reenvie um arquivo: a contagem dele voltaria a zero. Por isso este script só acrescenta.
// O release é um pré-lançamento, para nunca virar o "Latest", e o releases-page.cjs o ignora.
const fs = require('fs'), os = require('os'), path = require('path'), { execFileSync } = require('child_process');
const REPO = 'davicorrea0/smalltv-pomodoro', TAG = 'contador-mostradores';

function faltam(ids, assets) {
  const ja = new Set(assets.map(a => a.name));
  return ids.filter(id => !ja.has(id + '.txt'));
}

if (require.main === module) {
  const site = process.argv[2], enviar = process.argv.includes('--enviar');
  if (!site || site.startsWith('--')) { console.error('uso: node scripts/ranking.cjs <pasta do site> [--enviar]'); process.exit(1); }
  const ids = JSON.parse(fs.readFileSync(path.join(site, 'catalog', 'index.json'), 'utf8')).faces.map(f => f.id);
  const ruim = ids.filter(id => !/^[a-z0-9][a-z0-9-]*$/.test(id));
  if (ruim.length) { console.error('id fora do padrão: ' + ruim.join(', ')); process.exit(1); }
  const gh = (...a) => execFileSync('gh', a, { encoding: 'utf8', maxBuffer: 32 << 20 });
  const rel = JSON.parse(gh('api', `repos/${REPO}/releases/tags/${TAG}`));
  if (!rel.prerelease) { console.error(`o release ${TAG} tem que ser um pré-lançamento`); process.exit(1); }
  const assets = JSON.parse(gh('api', '--paginate', '--slurp', `repos/${REPO}/releases/${rel.id}/assets?per_page=100`)).flat();
  const novos = faltam(ids, assets);
  if (novos.length && enviar) {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ranking-'));
    const arqs = novos.map(id => { const f = path.join(dir, id + '.txt'); fs.writeFileSync(f, id + '\n'); return f; });
    gh('release', 'upload', TAG, '-R', REPO, ...arqs);  // sem --clobber: nunca troca um que já existe
    fs.rmSync(dir, { recursive: true });
  }
  console.log(novos.length ? `${enviar ? 'enviados' : 'faltam'}: ${novos.join(', ')}` : 'todos os mostradores têm contador');
  for (const a of assets.sort((x, y) => y.download_count - x.download_count).slice(0, 10)) console.log(String(a.download_count).padStart(6), a.name.replace(/\.txt$/, ''));
}
module.exports = { faltam };
