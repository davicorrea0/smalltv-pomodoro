// passOk() real (extraída do fonte) contra o Basic de referência do Node: a conferência montada em fluxo, sem String,
// precisa aceitar exatamente "Basic " + base64("admin:" + senha) e recusar qualquer outro cabeçalho.
// Uso: node senha_basic_test.cjs saida.cpp
const fs = require('fs');
const source = require('./fonte.cjs');
const a = source.indexOf('static bool passOk() {'), b = source.indexOf('\n\nvoid askLogin()', a);
if (a < 0 || b < 0) throw Error('passOk não encontrada');
const passOk = source.slice(a, b);

const senhas = ['a', 'ab', 'abc', 'abcd', 'abcde', 'abcdef', '1234567', 'Senha#Forte/+=', 'x'.repeat(23), 'ção', 'a"b\\c', ':dois:pontos', 'ÿþ'];
const ok = s => 'Basic ' + Buffer.from('admin:' + s, 'latin1').toString('base64');
const bytes = s => '{' + [...Buffer.from(s, 'latin1')].join(',') + '}';
const casos = [];  // [senha, cabeçalho, esperado]
for (const s of senhas) {
  const sb = Buffer.from(s, 'utf8').toString('latin1');  // o que o navegador manda: bytes UTF-8
  const h = ok(sb);
  casos.push([sb, h, 1]);
  for (let i = 0; i < h.length; i++) {  // um caractere trocado em cada posição
    const m = h.slice(0, i) + (h[i] === 'A' ? 'B' : 'A') + h.slice(i + 1);
    casos.push([sb, m, 0]);
  }
  casos.push([sb, h.slice(0, -1), 0], [sb, h + 'A', 0], [sb, h.replace('Basic', 'basic'), 0], [sb, '', 0]);
  casos.push([sb, ok(sb + 'x'), 0], [sb, ok(sb.slice(0, -1)), 0], [sb, 'Basic ' + Buffer.from('root:' + sb, 'latin1').toString('base64'), 0]);
}
const lista = casos.map(([s, h, e]) => `{${bytes(s)},${bytes(h)},${e}}`).join(',\n');

fs.writeFileSync(process.argv[2], `#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using std::min;
#define PROGMEM
#define PSTR(s) (s)
typedef const char *PGM_P;
#define pgm_read_byte(p) (*(const uint8_t *)(p))
struct String {
  std::string s;
  size_t length() const { return s.size(); }
  char operator[](size_t i) const { return s[i]; }
};
struct Cfg { char otaPass[24]; } cfg;
struct Server {
  String hdr;
  const String &header(const char *) const { return hdr; }
} server;
${passOk}
struct Caso { std::vector<uint8_t> senha, cab; int esperado; };
int main() {
  static const Caso casos[] = {
${lista}
  };
  int falhas = 0, total = 0;
  for (const Caso &c : casos) {
    memset(cfg.otaPass, 0, sizeof cfg.otaPass);
    memcpy(cfg.otaPass, c.senha.data(), c.senha.size());
    server.hdr.s.assign(c.cab.begin(), c.cab.end());
    total++;
    if (passOk() != (c.esperado == 1)) { falhas++; printf("FALHA: senha de %zu bytes, cabecalho de %zu bytes, esperado %d\\n", c.senha.size(), c.cab.size(), c.esperado); }
  }
  // sem senha configurada, qualquer cabecalho passa
  memset(cfg.otaPass, 0, sizeof cfg.otaPass);
  server.hdr.s = "lixo";
  total++;
  if (!passOk()) { falhas++; printf("FALHA: sem senha deveria passar\\n"); }
  if (falhas) { printf("senha Basic: %d de %d casos falharam\\n", falhas, total); return 1; }
  printf("senha Basic: ok (%d casos: aceita so o Basic certo, recusa 1 caractere trocado em qualquer posicao, tamanho errado, usuario errado)\\n", total);
  return 0;
}
`);
