// Texto de pacote em bebas, outfit ou righteous (sem "overlay") pinta um retângulo com a cor "bg" da camada, ou com o
// "bg" do pacote quando a camada não tem. Se o que está embaixo do texto é um cartão (rect/circle) de outra cor, o
// número aparece dentro de um quadrado (era o Bento: o relógio com o fundo da tela por cima do cartão). A camada
// "weather" usa o mesmo "bg" para recortar a lua: num cartão de outra cor, o recorte sai da cor errada.
// Confere, em cada faces/*.json, que o "bg" efetivo de cada uma é a cor do último cartão sob o seu meio.
// Limite conhecido: cartão com "when" diferente do da camada é ignorado (um cartão "when": "weather" sob um texto
// sem "when" não é conferido).
const fs = require('fs'), path = require('path');
const dir = path.join(__dirname, '..', 'faces');
const PINTA = new Set(['bebas', 'outfit', 'righteous']);
const cor = c => (typeof c === 'string' ? c.toLowerCase() : c);
let falhas = 0, textos = 0;
for (const f of fs.readdirSync(dir).filter(n => n.endsWith('.json') && n !== 'catalog.json').sort()) {
  const p = JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'));
  const fundo = cor(p.bg || '#000000'), L = p.layers || [];
  L.forEach((t, i) => {
    const icone = t.type === 'weather';
    if (!icone && (t.type !== 'text' || !PINTA.has(t.font) || t.overlay)) return;
    textos++;
    const sz = t.size || 2, al = t.align || 'left';
    // o ícone é desenhado centrado em x, y; o texto a partir de y, alinhado em x
    const px = icone || al === 'center' ? t.x : al === 'right' ? t.x - sz / 4 : t.x + sz / 4, py = icone ? t.y : t.y + sz / 2;
    let sob = fundo, de = 'fundo do pacote';
    for (let k = 0; k < i; k++) {
      const r = L[k];
      if (r.when && r.when !== t.when) continue;  // cartão que só aparece em outra condição
      const dentro = r.type === 'rect' ? px >= r.x && px < r.x + (r.w || 0) && py >= r.y && py < r.y + (r.h || 0)
        : r.type === 'circle' ? (px - r.x) ** 2 + (py - r.y) ** 2 <= (r.r || 0) ** 2 : false;
      if (dentro) { sob = cor(r.color); de = `camada ${k + 1} (${r.type})`; }
    }
    const usa = cor(t.bg || p.bg || '#000000');
    if (sob && usa !== sob) {
      falhas++;
      console.log(`${f}: camada ${i + 1} (${icone ? 'weather' : JSON.stringify(t.text).slice(0, 24)}) pinta ${usa} sobre ${sob} da ${de}: ponha "bg": "${sob}"${icone ? '' : ' ou "overlay": true'}`);
    }
  });
}
console.log(`pacotes: ${textos} textos e ícones com fundo conferidos, ${falhas} com quadrado`);
process.exit(falhas ? 1 : 0);
