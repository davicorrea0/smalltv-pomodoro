#!/usr/bin/env node
// Pacote de idioma da tela (formato LNG1, ver smalltv-pomodoro/lang_pack_core.h): o relógio baixa pelo painel só o
// idioma que a pessoa escolhe, em vez de levar a fonte e os textos na flash de todo mundo.
//
// Fontes do pacote <código> (em scripts/idiomas/pacotes/):
//   <código>.json         traduções dos tr() (chave = texto em português, como em tr-ru.json), dias, meses e a ordem da data
//   <código>.glifos.json  bitmaps 12x12 de cada caractere fora do ASCII que as traduções usam
//
// Uso:
//   node scripts/idioma-pacote.cjs zh --glifos FONTE.bdf   refaz <código>.glifos.json a partir de uma fonte BDF de 12 px
//                                                           (só os caracteres usados; a fonte não entra no repositório)
//   node scripts/idioma-pacote.cjs zh --check              confere as traduções e os glifos (a CI roda)
//   node scripts/idioma-pacote.cjs zh SAIDA.pack           grava o pacote (o web/build.js usa montar())
//
// Regras (o firmware confere de novo o que é dele: layout, CRC, UTF-8 e os especificadores de printf):
//   - toda chave existe num tr() do firmware; até 47 bytes; mesmos especificadores de printf do português e do inglês;
//   - só ASCII imprimível e caracteres que têm glifo (sem acentos de 2 bytes: a fonte do pacote é só de 12 px);
//   - largura na tela (6 px por letra, 12 por ideograma) até a do inglês, salvo as chaves em "largura_ok";
//   - dias e meses até 6 bytes; o sufixo do dia ("@DSUF") até 7.
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { fnv1a, extractTrCalls, arquivosFirmware, especificadores, temPorcentagemSolta } = require('./idiomas-gerar.cjs');

const RAIZ = path.resolve(__dirname, '..');
const PASTA = path.join(__dirname, 'idiomas', 'pacotes');

function chamadasTr() {
  const unicos = new Map();
  for (const arquivo of arquivosFirmware()) {
    const codigo = fs.readFileSync(arquivo, 'utf8');
    for (const c of extractTrCalls(codigo, path.relative(RAIZ, arquivo))) if (!unicos.has(c.pt)) unicos.set(c.pt, c);
  }
  return unicos;
}

function largura(texto) {
  let w = 0;
  for (const c of texto) w += c.codePointAt(0) >= 0x800 ? 12 : 6;
  return w;
}

function lerFonte(codigo) {
  const fonte = JSON.parse(fs.readFileSync(path.join(PASTA, `${codigo}.json`), 'utf8'));
  if (fonte.codigo !== codigo || !/^[a-z][a-z-]{0,3}$/.test(codigo)) throw new Error(`${codigo}.json: "codigo" deve ser "${codigo}" (até 4 letras minúsculas)`);
  return fonte;
}

// Confere tudo; devolve { erros, avisos, itens, chars } sem gravar nada.
function conferir(codigo, glifos) {
  const fonte = lerFonte(codigo);
  const erros = [], avisos = [];
  const unicos = chamadasTr();
  const larguraOk = new Set(fonte.largura_ok || []);
  const itens = [];
  const chars = new Set();
  const usar = (onde, texto, max) => {
    const bytes = Buffer.byteLength(texto, 'utf8');
    if (!texto || bytes > max) erros.push(`${onde}: ${JSON.stringify(texto)} tem ${bytes} bytes (1 a ${max})`);
    for (const c of texto) {
      const n = c.codePointAt(0);
      if (n >= 0x20 && n <= 0x7e) {
        if ('"\'<>&\\'.includes(c)) erros.push(`${onde}: caractere não permitido ${JSON.stringify(c)}`);
        continue;
      }
      if (n < 0x800 || n > 0xffff || (n >= 0xd800 && n <= 0xdfff)) { erros.push(`${onde}: caractere ${JSON.stringify(c)} (U+${n.toString(16)}) fora do que o pacote desenha`); continue; }
      chars.add(c);
    }
  };
  if (fonte.ordem !== 0 && fonte.ordem !== 1) erros.push(`${codigo}.json: "ordem" deve ser 0 ou 1`);
  const cal = fonte.calendario || {};
  if (!Array.isArray(cal.dias) || cal.dias.length !== 7) erros.push(`${codigo}.json: calendario.dias precisa de 7 nomes (domingo primeiro)`);
  if (!Array.isArray(cal.meses) || cal.meses.length !== 12) erros.push(`${codigo}.json: calendario.meses precisa de 12 nomes`);
  (cal.dias || []).forEach((d, i) => { usar(`calendario.dias[${i}]`, d, 6); itens.push({ hash: fnv1a(`@WD${i}`), texto: d }); });
  (cal.meses || []).forEach((m, i) => { usar(`calendario.meses[${i}]`, m, 6); itens.push({ hash: fnv1a(`@MO${i}`), texto: m }); });
  if (cal.sufixo_dia) { usar('calendario.sufixo_dia', cal.sufixo_dia, 7); itens.push({ hash: fnv1a('@DSUF'), texto: cal.sufixo_dia }); }
  for (const [pt, tr] of Object.entries(fonte.textos || {})) {
    const onde = `${codigo}.json ${JSON.stringify(pt)}`;
    const c = unicos.get(pt);
    if (!c) { erros.push(`${onde}: chave órfã (o texto em português mudou ou saiu do firmware)`); continue; }
    usar(onde, tr, 47);
    if (temPorcentagemSolta(tr)) erros.push(`${onde}: % solto`);
    const s = JSON.stringify(especificadores(tr));
    if (s !== JSON.stringify(especificadores(c.pt)) || s !== JSON.stringify(especificadores(c.en))) erros.push(`${onde}: especificadores ${s} diferentes do português e do inglês`);
    if (largura(tr) > largura(c.en) && !larguraOk.has(pt)) erros.push(`${onde}: ${largura(tr)} px na tela, mais que o inglês ${JSON.stringify(c.en)} (${largura(c.en)} px); encurte ou ponha a chave em "largura_ok"`);
    itens.push({ hash: fnv1a(pt), texto: tr });
  }
  for (const k of larguraOk) if (!(k in (fonte.textos || {}))) erros.push(`${codigo}.json: "largura_ok" cita ${JSON.stringify(k)}, que não está em "textos"`);
  const faltam = [...unicos.keys()].filter(pt => !(pt in (fonte.textos || {}))).length;
  if (faltam) avisos.push(`${codigo}: ${faltam} de ${unicos.size} textos sem tradução (ficam em inglês)`);
  itens.sort((a, b) => a.hash - b.hash);
  for (let i = 1; i < itens.length; i++) if (itens[i].hash === itens[i - 1].hash) erros.push(`hash repetido 0x${itens[i].hash.toString(16)}`);
  if (glifos) for (const c of chars) if (!glifos[c]) erros.push(`${codigo}.glifos.json: falta o glifo de ${c} (U+${c.codePointAt(0).toString(16)}); rode com --glifos`);
  return { fonte, erros, avisos, itens, chars };
}

function lerGlifos(codigo) {
  const arq = path.join(PASTA, `${codigo}.glifos.json`);
  if (!fs.existsSync(arq)) return null;
  const j = JSON.parse(fs.readFileSync(arq, 'utf8'));
  const g = {};
  for (const [k, hex] of Object.entries(j.glifos || {})) {
    if (!/^[0-9a-f]{36}$/.test(hex)) throw new Error(`${codigo}.glifos.json: bitmap de ${k} precisa de 36 dígitos hex`);
    g[k] = Buffer.from(hex, 'hex');
  }
  return g;
}

// Monta o pacote LNG1 (Buffer). Lança erro se a conferência falhar.
function montar(codigo) {
  const glifos = lerGlifos(codigo);
  if (!glifos) throw new Error(`falta scripts/idiomas/pacotes/${codigo}.glifos.json (rode com --glifos FONTE.bdf)`);
  const { fonte, erros, itens, chars } = conferir(codigo, glifos);
  if (erros.length) throw new Error(erros.join('\n'));
  const cps = [...chars].sort((a, b) => a.codePointAt(0) - b.codePointAt(0));
  const nG = cps.length, nT = itens.length;
  const textos = [], offs = [];
  let o = 0;
  for (const it of itens) { offs.push(o); const b = Buffer.concat([Buffer.from(it.texto, 'utf8'), Buffer.alloc(1)]); textos.push(b); o += b.length; }
  if (o > 65535) throw new Error('textos passam de 64 KB');
  const oCP = 44, oBM = oCP + 2 * nG, oH = oBM + 18 * nG, oO = oH + 4 * nT, oS = oO + 2 * nT, size = oS + o;
  if (size > 16384) throw new Error(`pacote com ${size} bytes passa do teto de 16384`);
  const corpo = Buffer.alloc(size - 44);
  let p = 0;
  for (const c of cps) { corpo.writeUInt16LE(c.codePointAt(0), p); p += 2; }
  for (const c of cps) { glifos[c].copy(corpo, p); p += 18; }
  for (const it of itens) { corpo.writeUInt32LE(it.hash >>> 0, p); p += 4; }
  for (const x of offs) { corpo.writeUInt16LE(x, p); p += 2; }
  for (const b of textos) { b.copy(corpo, p); p += b.length; }
  const cab = Buffer.alloc(44);
  cab.write('LNG1', 0, 'latin1');
  cab[4] = 1;
  cab[5] = fonte.ordem;
  cab.write(codigo, 8, 'latin1');
  cab.writeUInt16LE(nG, 12); cab.writeUInt16LE(nT, 14);
  [oCP, oBM, oH, oO, oS, size].forEach((v, i) => cab.writeUInt32LE(v, 16 + 4 * i));
  cab.writeUInt32LE(zlib.crc32(corpo) >>> 0, 40);
  return Buffer.concat([cab, corpo]);
}

// Glifos 12x12 de uma fonte BDF de 12 px (como a Fusion Pixel 12px): linha de base na linha 10 (FONT_ASCENT).
function glifosDaFonte(codigo, bdf) {
  const { chars } = conferir(codigo, null);
  const g = new Map();
  let asc = 10, cur = null, bits = null;
  for (const ln of fs.readFileSync(bdf, 'utf8').split(/\r?\n/)) {
    const p = ln.trim().split(/\s+/);
    if (p[0] === 'FONT_ASCENT') asc = +p[1];
    else if (p[0] === 'ENCODING') cur = { cp: +p[1] };
    else if (p[0] === 'BBX' && cur) cur.bbx = p.slice(1, 5).map(Number);
    else if (p[0] === 'BITMAP' && cur) bits = [];
    else if (p[0] === 'ENDCHAR' && cur) { cur.bits = bits; g.set(cur.cp, cur); cur = null; bits = null; }
    else if (bits && p[0]) bits.push(p[0]);
  }
  const saida = {};
  for (const c of [...chars].sort()) {
    const e = g.get(c.codePointAt(0));
    if (!e) throw new Error(`a fonte não tem ${c} (U+${c.codePointAt(0).toString(16)})`);
    const [w, h, xo, yo] = e.bbx;
    const px = new Array(144).fill(0);
    e.bits.forEach((hex, r) => {
      const v = BigInt('0x' + hex), nb = hex.length * 4;
      for (let q = 0; q < w; q++) {
        if (!((v >> BigInt(nb - 1 - q)) & 1n)) continue;
        const x = xo + q, y = asc - (h + yo) + r;
        if (x < 0 || x > 11 || y < 0 || y > 11) throw new Error(`${c}: pixel fora da célula 12x12 (${x},${y})`);
        px[y * 12 + x] = 1;
      }
    });
    const b = Buffer.alloc(18);
    px.forEach((v, i) => { if (v) b[i >> 3] |= 0x80 >> (i & 7); });
    saida[c] = b.toString('hex');
  }
  return saida;
}

function principal() {
  const [codigo, ...resto] = process.argv.slice(2);
  if (!codigo) { console.error('uso: node scripts/idioma-pacote.cjs <código> (--check | --glifos FONTE.bdf | SAIDA.pack)'); process.exit(2); }
  const iG = resto.indexOf('--glifos');
  if (iG >= 0) {
    const bdf = resto[iG + 1];
    const glifos = glifosDaFonte(codigo, bdf);
    const fonte = lerFonte(codigo);
    const arq = path.join(PASTA, `${codigo}.glifos.json`);
    fs.writeFileSync(arq, JSON.stringify({ fonte: fonte.fonte || path.basename(bdf), licenca: fonte.licenca || '', glifos }, null, 1) + '\n');
    console.log(`${path.relative(RAIZ, arq)}: ${Object.keys(glifos).length} glifos`);
    return;
  }
  const glifos = lerGlifos(codigo);
  const { erros, avisos, itens, chars } = conferir(codigo, glifos || {});
  for (const a of avisos) console.warn(`AVISO: ${a}`);
  if (erros.length) { for (const e of erros) console.error(`ERRO: ${e}`); process.exitCode = 1; return; }
  const pack = montar(codigo);
  if (resto.includes('--check')) { console.log(`pacote ${codigo}: ok (${itens.length} textos, ${chars.size} glifos, ${pack.length} bytes)`); return; }
  if (!resto[0]) { console.error('falta o arquivo de saída'); process.exit(2); }
  fs.writeFileSync(resto[0], pack);
  console.log(`${resto[0]}: ${pack.length} bytes (${itens.length} textos, ${chars.size} glifos)`);
}

module.exports = { montar };
if (require.main === module) principal();
