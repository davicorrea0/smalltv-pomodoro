// Gerador de idiomas: o texto pt/es de tr() aceita os acentos que a fonte da tela desenha e recusa o resto.
const assert = require('assert');
const { validarLiteralPt, fnv1a } = require('../scripts/idiomas-gerar.cjs');
for (const ok of ['Clima indisponível', 'MODO DE RECUPERAÇÃO', 'Não atualizou', '¿Borrar?', '¡meta lograda!', 'o 1º', 'la 1.ª', 'PRONÓSTICO', 'Ñandú'])
  assert.strictEqual(validarLiteralPt(ok), null, ok);
for (const ruim of ['preço €5', 'Győr', 'Œuvre', 'Привет', 'a\\n'])
  assert.notStrictEqual(validarLiteralPt(ruim), null, ruim);
// o firmware faz o FNV-1a sobre os bytes UTF-8 do literal: o mesmo valor que o gerador grava em lang_tr.h
const bytes = Buffer.from('Previsão', 'utf8');
let h = 2166136261 >>> 0;
for (const b of bytes) { h ^= b; h = Math.imul(h, 16777619) >>> 0; }
assert.strictEqual(fnv1a('Previsão'), h);
assert.notStrictEqual(fnv1a('Previsão'), fnv1a('Previsao'));
console.log('gerador de idiomas: acentos pt/es aceitos, fora da fonte recusados: ok');
