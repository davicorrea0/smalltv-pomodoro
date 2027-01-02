// facepack.cpp — motor dos mostradores instaláveis (pacotes JSON). Formato: docs/PACOTES.md
//
// Ao carregar, o JSON vira estruturas compactas na RAM (≈40 bytes por camada + sprites em 1, 2 ou
// 4 bits por pixel, só com o recorte visível de cada quadro) e é descartado. A cada quadro, cada camada
// calcula uma "assinatura" do que mostraria (texto resolvido, ângulo, largura da barra...). Só as camadas
// cuja assinatura mudou marcam áreas sujas; essas áreas são repintadas com recorte (uiClip), redesenhando
// por cima todas as camadas que as tocam, na ordem — sem piscar a tela toda.

#include "lang_pack.h"
#include "facepack.h"
#include "json_cap.h"
#include "appdata.h"
#include "face_calendar.h"
#include "ui_kit.h"
#include "utf8_pixel.h"
#include <ArduinoJson.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

bool (*uiDrawImage)(const char *path, int x, int y) = nullptr;
uint32_t (*uiLiveImageVer)() = nullptr;

enum : uint8_t { L_RECT, L_CIRCLE, L_LINE, L_TEXT, L_SPRITE, L_MASCOT, L_WEATHER, L_BAR, L_HAND, L_IMAGE, L_ARC, L_TICKS, L_PLANT, L_TYPES };
enum : uint8_t { F_PIXEL, F_DM, F_GEO, F_DSEG, F_BEBAS, F_OUTFIT, F_RIGHTEOUS, F_FONTS };
enum : uint8_t { A_LEFT, A_CENTER, A_RIGHT };
enum : uint8_t { W_ALWAYS, W_DAY, W_NIGHT, W_RAIN, W_DRY, W_WX, W_NOWX, W_GOAL, W_NOGOAL, W_STREAK,
               W_CLEAR, W_CLOUDS, W_FOG, W_SNOW, W_STORM, W_WHENS };  // céu (1.28.0+), pelos códigos do weatherText
enum : uint8_t { V_SEC, V_MIN, V_HOUR, V_FOCOS, V_HUM, V_VARS };
static const char TYPES[] PROGMEM = "rect\0circle\0line\0text\0sprite\0mascot\0weather\0bar\0hand\0image\0arc\0ticks\0plant";
static const char FONTS[] PROGMEM = "pixel\0dm\0geo\0dseg\0bebas\0outfit\0righteous";
static const char ALIGNS[] PROGMEM = "left\0center\0right";
static const char WHENS[] PROGMEM = "always\0day\0night\0rain\0dry\0weather\0noweather\0goal\0nogoal\0streak\0clear\0clouds\0fog\0snow\0storm";
static const char VARS[] PROGMEM = "sec\0min\0hour\0focos\0hum";
static const char MOODS[] PROGMEM = "feliz\0dormindo\0focado\0relax\0comemorando\0guarda-chuva\0cachecol\0oculos\0auto";
// chaves das camadas lidas no formato 2 (filtro da carga, sem "text", "file" e "motion", lidos à parte); fora da função-modelo, senão o PROGMEM não vale
static const char LAYER_KEYS[] PROGMEM = "type\0x\0y\0w\0h\0r\0max\0x2\0y2\0len\0tail\0count\0size\0font\0align\0when\0mood\0value\0"
    "color\0color2\0track\0off\0stroke\0bg\0glow\0spread\0base\0pulse\0sprite\0overlay\0fps\0"
    "period\0";
static const int32_t C_NONE = -1, C_ACCENT = -2;
// Formato 2 (1.26.0): até 16 quadros e 8.192 B crus, "motion" e "overlay". O formato 1 continua com 8 quadros
// e 6.144 B, e o firmware recusa no formato 1 o que só o 2 tem (a 1.25.0 recusaria o pacote com outra mensagem).
// Chaves e nomes novos do formato 2 vão para a flash (no ESP8266 o .rodata das strings ocupa RAM); o simulador não tem
// PROGMEM no ArduinoJson, então lá ficam como texto comum.
#if defined(ESP8266) || defined(ARDUINO_ARCH_ESP8266)
#define JK(s) F(s)
#else
#define JK(s) s
#endif
static const uint8_t MAX_LAYERS = 48, MAX_SPRITES = 12, MAX_FRAMES = 16, V1_FRAMES = 8, MAX_MOTION = 12, MAX_TEXT = 48;
static const uint16_t MAX_SPR_BYTES = 8192, V1_SPR_BYTES = 6144, V1_FILE = 16384, MAX_POOL = 1536;  // arquivo: até 24 KB (album.cpp)

struct Layer {
  uint8_t type, font, align, when, var, size;
  uint8_t mot, ov;         // mot: movimento (posição em motPool, 0xFF = parado); ov: texto por cima do que já está desenhado
  int16_t x, y, w, h, r, mx;
  int32_t c1, c2;
  uint16_t str;            // texto/arquivo (posição no pool) ou sprite (posição em spr)
  int16_t bx, by, bw, bh;  // caixa da última vez que foi desenhada
  uint32_t sig;            // 0 = invisível
  uint8_t tr;              // texto com uma versão por idioma (pt, en, es em sequência no pool)
  uint8_t gl, gs;          // brilho: 1 = tem, e o alcance em px (1-3)
  uint16_t gc, gb, gp;     // brilho: cor, cor da superfície sob o halo (0xFFFF = fundo do pacote) e período do pulso em ms (0 = fixo)
};
struct Box { int16_t x, y, w, h; };
// mot e ov ocupam o enchimento que já existia antes de c1: 48 camadas não podem crescer
static_assert(sizeof(Layer) == 56, "Layer cresceu: cada byte conta 48 vezes no pacote carregado");

// Movimento de um sprite: posição absoluta em 2 a 6 pontos no tempo, em volta (o último ponto fecha o período).
// Fica num bloco à parte, só para as camadas que têm movimento (até MAX_MOTION).
struct MotionKey { uint16_t t; int16_t x, y; };
struct Motion { uint16_t period; uint8_t n; MotionKey k[6]; };
static Motion *motPool = nullptr;

// Condições e valores ligados a dados empurrados (POST /api/apps/data, appdata.h), só no formato 2:
// "when": "x.campo", "x.campo=VALOR", "x.campo>N", ">=N", "<N", "<=N", e "!" na frente para negar;
// "value"/"max": "x.campo" em bar e arc (inteiro). Até XREF_MAX referências diferentes por pacote,
// guardadas num bloco à parte, alocado junto com o pacote (só quando ele usa alguma): 0 B de RAM fixa.
static const uint8_t XREF_MAX = 12, W_XREF = 16, W_XNOT = 32, V_XREF = 16;  // when: 16-27 sim, 32-43 negado; value/max: 16-27
static const uint8_t W_MOON = W_XNOT + XREF_MAX;  // when: 44-51, uma condição por fase
enum XOp : uint8_t { XOP_TRUTHY = 0, XOP_EQ = 1, XOP_GT = 2, XOP_GE = 3, XOP_LT = 4, XOP_LE = 5 };
struct XRef { char k[APPDATA_NAME + 1]; char v[APPDATA_VALUE + 1]; uint8_t op; int32_t num; };
static XRef *xref = nullptr;
static uint8_t nXref = 0;
static_assert(W_XREF >= W_WHENS && W_XNOT >= W_XREF + XREF_MAX && V_XREF >= V_VARS, "faixas de when/value se sobrepõem");

static bool parseInt32Strict(const char *s, int32_t &out) {
  if (!s || !*s) return false;
  const char *p = s;
  if (*p == '-') p++;
  if (*p < '0' || *p > '9') return false;
  for (; *p; p++)
    if (*p < '0' || *p > '9') return false;
  errno = 0;
  char *end = nullptr;
  long v = strtol(s, &end, 10);
  if (errno != 0 || end != p || v < INT32_MIN || v > INT32_MAX) return false;
  out = (int32_t)v;
  return true;
}

// "x.campo", "x.campo=VALOR" ou "x.campo[>|>=|<|<=]N" (sem o "!"): devolve o índice na tabela, -1 se não começa
// com "x.", -2 se é inválido (nome, valor, operador ou tabela cheia) ou falta memória
static int xrefAdd(const char *s, bool allowOp = true) {
  if (!s || s[0] != 'x' || s[1] != '.') return -1;
  s += 2;
  const char *op = s;
  while (*op && ((*op >= 'a' && *op <= 'z') || (*op >= '0' && *op <= '9') || *op == '_')) op++;
  size_t kl = (size_t)(op - s);
  if (kl < 1 || kl > APPDATA_NAME) return -2;
  XRef r;
  memset(&r, 0, sizeof r);
  memcpy(r.k, s, kl);
  if (*op == 0) {
    r.op = XOP_TRUTHY;
  } else if (!allowOp) {
    return -2;
  } else if (*op == '=') {
    if (strlen(op + 1) > APPDATA_VALUE) return -2;
    strcpy(r.v, op + 1);
    r.op = XOP_EQ;
  } else if (*op == '>' || *op == '<') {
    bool gt = *op == '>';
    bool eq = op[1] == '=';
    if (!parseInt32Strict(op + (eq ? 2 : 1), r.num)) return -2;
    r.op = gt ? (eq ? XOP_GE : XOP_GT) : (eq ? XOP_LE : XOP_LT);
  } else {
    return -2;
  }
  for (uint8_t i = 0; i < nXref; i++)
    if (!memcmp(&xref[i], &r, sizeof r)) return i;
  if (nXref >= XREF_MAX) return -2;
  if (!xref && !(xref = (XRef *)calloc(XREF_MAX, sizeof(XRef)))) return -2;
  xref[nXref] = r;
  return nXref++;
}

static Layer *lay = nullptr;
static uint8_t nLay = 0;
static char *pool = nullptr;
static uint16_t poolUsed = 0, poolCap = 0;
static uint8_t *spr = nullptr;
static uint16_t sprUsed = 0, sprRaw = 0;  // bytes usados em spr; sprRaw = soma crua, só para o teto
static uint16_t bgColor = 0;
static char pkId[24], pkName[32], pkDesc[64], pkAuthor[32];

bool facePackLoaded() { return lay != nullptr; }
uint16_t facePackSpriteBytes() { return sprUsed; }
const char *facePackId() { return pkId; }
const char *facePackName() { return pkName; }
const char *facePackDesc() { return pkDesc; }
const char *facePackAuthor() { return pkAuthor; }

// Campos de fora que o pacote carregado lê (when/value com "x." e {x.campo} nos textos), sem repetir, separados por
// vírgula: "lv_est,lv_pct". Vazio = mostrador comum; com algum campo = miniapp. Para a lista do painel e o rodízio.
// junta "a" à lista "a,b,c" de out (até n com o 0), sem repetir; o que não cabe fica de fora
static void fieldAdd(char *out, size_t n, size_t &o, const char *k, size_t kl) {
  for (const char *p = out; *p;) {
    const char *e = strchr(p, ',');
    size_t l = e ? (size_t)(e - p) : strlen(p);
    if (l == kl && !memcmp(p, k, kl)) return;
    p += l + (e ? 1 : 0);
  }
  if (o + (o ? 1 : 0) + kl + 1 > n) return;
  if (o) out[o++] = ',';
  memcpy(out + o, k, kl);
  o += kl;
  out[o] = 0;
}

void FieldScan::feed(char c) {
  bool nome = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
  if (mode) {
    if (nome && kl <= APPDATA_NAME) {
      k[kl++] = c;
      return;
    }
    if (kl >= 1 && kl <= APPDATA_NAME && (mode == 1 ? c == '}' : c == '"' || c == '=' || c == '>' || c == '<')) {
      size_t oo = o;
      fieldAdd(out, sizeof out, oo, k, kl);
      o = (uint8_t)oo;
    }
    mode = 0;
  }
  w = w << 8 | (uint8_t)c;
  uint32_t m3 = w & 0xFFFFFFu;
  if (m3 == ('{' << 16 | 'x' << 8 | '.') || m3 == ('{' << 16 | 't' << 8 | '.')) mode = 1;
  else if (m3 == ('"' << 16 | 'x' << 8 | '.') || w == ((uint32_t)'"' << 24 | '!' << 16 | 'x' << 8 | '.')) mode = 2;
  if (mode) kl = 0;
}

void facePackFields(char *out, size_t n) {
  size_t o = 0;
  out[0] = 0;
  auto add = [&](const char *k, size_t kl) { fieldAdd(out, n, o, k, kl); };
  for (uint8_t i = 0; i < nXref; i++) add(xref[i].k, strlen(xref[i].k));
  for (uint16_t i = 0; i + 3 < poolUsed; i++) {
    if (pool[i] != '{' || (pool[i + 1] != 'x' && pool[i + 1] != 't') || pool[i + 2] != '.') continue;
    size_t kl = 0;
    const char *k = pool + i + 3;
    while (i + 3 + kl < poolUsed && kl <= APPDATA_NAME && ((k[kl] >= 'a' && k[kl] <= 'z') || (k[kl] >= '0' && k[kl] <= '9') || k[kl] == '_')) kl++;
    if (kl >= 1 && kl <= APPDATA_NAME && i + 3 + kl < poolUsed && k[kl] == '}') add(k, kl);
  }
}

void facePackUnload() {
  free(motPool);
  motPool = nullptr;
  free(xref);
  xref = nullptr;
  nXref = 0;
  free(lay);
  free(pool);
  free(spr);
  lay = nullptr;
  pool = nullptr;
  spr = nullptr;
  nLay = 0;
  poolUsed = poolCap = sprUsed = sprRaw = 0;
  pkId[0] = pkName[0] = pkDesc[0] = pkAuthor[0] = 0;
}

// ---------- leitura ----------
// `list`: nomes na flash, separados por \0 (ver TYPES, FONTS...)
static uint8_t pick(const char *s, PGM_P list, uint8_t n, uint8_t def) {
  if (!s) return def;
  for (uint8_t i = 0; i < n; i++, list += strlen_P(list) + 1)
    if (!strcmp_P(s, list)) return i;
  return 255;
}

static int32_t parseColor(const char *s, int32_t def) {
  if (!s) return def;
  if (s[0] == '#' && strlen(s) == 7) {
    long c = strtol(s + 1, nullptr, 16);
    return uiRgb(c >> 16, (c >> 8) & 255, c & 255);
  }
  static const char NAMES[] PROGMEM = "accent\0none\0bg\0card\0card2\0text\0muted\0dim\0work\0short\0long\0sun\0cloud\0rain";
  static const int32_t COLORS[] PROGMEM = {C_ACCENT, C_NONE, BG, CARD, CARD2, TEXT, MUTED, DIM, WORK, SHORT, LONG, SUN, CLOUD, RAIN};
  PGM_P n = NAMES;
  for (uint8_t i = 0; i < sizeof COLORS / sizeof COLORS[0]; i++, n += strlen_P(n) + 1)
    if (!strcmp_P(s, n)) return (int32_t)pgm_read_dword(&COLORS[i]);
  return def;
}

static uint16_t addStr(const char *s) {
  uint16_t off = poolUsed;
  size_t n = strlen(s);
  if (poolUsed + n + 1 > poolCap) return 0xFFFF;
  memcpy(pool + poolUsed, s, n + 1);
  poolUsed += n + 1;
  return off;
}

// ---------- movimento: tudo conferido antes de alocar ----------
// "motion": {"period": ms, "keys": [{"t", "x", "y"}, ...]}: 2 a 6 pontos, t do 0 ao period, sempre crescente
static bool loadMotion(JsonObjectConst m, Motion &out, char *err, size_t len, int layer) {
  JsonArrayConst keys = m[JK("keys")];
  int period = m[JK("period")] | 0;
  if (period < 100 || period > 60000 || keys.size() < 2 || keys.size() > 6) {
    snprintf_P(err, len, PSTR("camada %d: motion com period 100-60000 e 2 a 6 pontos"), layer);
    return false;
  }
  out.period = period;
  out.n = 0;
  for (JsonObjectConst key : keys) {
    if (!key[JK("t")].is<int>() || !key[JK("x")].is<int>() || !key[JK("y")].is<int>()) {
      snprintf_P(err, len, PSTR("camada %d: ponto do motion precisa de t, x e y"), layer);
      return false;
    }
    int t = key[JK("t")], x = key[JK("x")], y = key[JK("y")];
    if (t < 0 || t > period || x < -480 || x > 480 || y < -480 || y > 480 || (!out.n && t != 0) || (out.n && t <= out.k[out.n - 1].t)) {
      snprintf_P(err, len, PSTR("camada %d: ponto do motion fora do limite ou fora de ordem"), layer);
      return false;
    }
    out.k[out.n++] = {(uint16_t)t, (int16_t)x, (int16_t)y};
  }
  if (out.k[out.n - 1].t != period) {
    snprintf_P(err, len, PSTR("camada %d: o ultimo ponto do motion precisa de t = period"), layer);
    return false;
  }
  return true;
}

// id seguro: letras minúsculas, números, '-' e '_'
static void safeId(const char *s, char *out, size_t n) {
  size_t o = 0;
  for (; s && *s && o + 1 < n; s++) {
    char c = *s;
    if (c >= 'A' && c <= 'Z') c += 32;
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') out[o++] = c;
    else if (c == ' ' && o && out[o - 1] != '-') out[o++] = '-';
  }
  out[o] = 0;
}

// Fonte do JSON em memória (o simulador): o mesmo leitor que o ArduinoJson usa com arquivos
struct MemIn {
  const char *p;
  size_t n, i;
  int read() { return i < n ? (uint8_t)p[i++] : -1; }
  size_t readBytes(char *b, size_t m) {
    size_t k = n - i < m ? n - i : m;
    memcpy(b, p + i, k);
    i += k;
    return k;
  }
};

// ---------- sprites compactados na RAM ----------
// Cada sprite em `spr`:
//   [0] w  [1] h  [2] n (cores)  [3] fps << 4 | (quadros - 1)  (até 16 quadros; leia sempre com sprNf)
//   [4 ..] paleta: n x RGB565 (alto, baixo)
//   tabela: um uint16 por quadro (alto, baixo) = posição do quadro, contada do início do sprite
//   quadro: [x0][y0][cw][ch] = recorte só com os pixels visíveis (cw = 0: quadro vazio) e os pixels do recorte,
//           linha a linha, em 1, 2 ou 4 bits (pelo número de cores: 1, até 3, até 15; 0 = transparente).
// Quadros com as mesmas linhas no JSON são guardados uma vez só (a tabela aponta para o mesmo lugar).
// Pior caso (quadros cheios, mais de 3 cores, nenhum repetido): a conta crua + 6 B por quadro (4 do recorte e 2 da
// tabela), ou seja, até ~576 B acima do teto público com 12 sprites de 8 quadros. O oráculo do sim confere esse limite.
static uint8_t sprBits(uint8_t n) { return n <= 1 ? 1 : n <= 3 ? 2 : 4; }

// valor (0 = transparente, 1..n = cor) da letra `c` da linha; como sempre, vale a última letra igual da paleta
static uint8_t sprKey(const char *keys, uint8_t n, char c) {
  uint8_t v = 0;
  for (uint8_t i = 0; i < n; i++)
    if (keys[i] == c) v = i + 1;
  return v;
}

// Mede (out = nullptr) ou escreve (out = destino zerado) o sprite e devolve o tamanho em bytes. As duas coisas
// passam pelo mesmo código, e quem chama confere que o escrito tem o tamanho medido.
static size_t sprEncode(JsonArrayConst fr, JsonArrayConst px1, uint8_t w, uint8_t h, uint8_t nf, uint8_t fps,
                        const char *keys, const uint16_t *colors, uint8_t n, uint8_t *out) {
  const uint8_t bits = sprBits(n);
  size_t at = 4 + n * 2 + nf * 2;
  if (out) {
    out[0] = w;
    out[1] = h;
    out[2] = n;
    out[3] = fps << 4 | (nf - 1);
    for (uint8_t i = 0; i < n; i++) {
      out[4 + i * 2] = colors[i] >> 8;
      out[5 + i * 2] = colors[i] & 255;
    }
  }
  for (uint8_t k = 0; k < nf; k++) {
    JsonArrayConst px = fr.isNull() ? px1 : fr[k].as<JsonArrayConst>();
    uint8_t same = k;  // quadro anterior com as mesmas linhas
    for (uint8_t j = 0; j < k && same == k; j++) {
      JsonArrayConst pj = fr[j];
      uint8_t r = 0;
      while (r < h && !strcmp(px[r] | "", pj[r] | "")) r++;
      if (r == h) same = j;
    }
    size_t pos = at;
    if (same < k) pos = out ? (out[4 + n * 2 + same * 2] << 8 | out[5 + n * 2 + same * 2]) : 0;
    else {
      int x0 = w, y0 = h, x1 = -1, y1 = -1;  // recorte
      for (uint8_t r = 0; r < h; r++) {
        const char *row = px[r] | "";
        for (uint8_t c = 0; c < w && row[c]; c++)
          if (sprKey(keys, n, row[c])) {
            if (c < x0) x0 = c;
            if (c > x1) x1 = c;
            if (r < y0) y0 = r;
            if (r > y1) y1 = r;
          }
      }
      uint8_t cw = x1 < 0 ? 0 : x1 - x0 + 1, ch = x1 < 0 ? 0 : y1 - y0 + 1;
      if (out) {
        uint8_t *q = out + at;
        q[0] = cw ? x0 : 0;
        q[1] = cw ? y0 : 0;
        q[2] = cw;
        q[3] = ch;
        uint16_t i = 0;
        for (uint8_t r = 0; r < ch; r++) {
          const char *row = px[y0 + r] | "";
          size_t len = strlen(row);
          for (uint8_t c = 0; c < cw; c++, i++) {
            uint8_t v = (size_t)(x0 + c) < len ? sprKey(keys, n, row[x0 + c]) : 0;
            q[4 + i * bits / 8] |= v << (8 - bits - i * bits % 8);
          }
        }
      }
      at += 4 + (cw * ch * bits + 7) / 8;
    }
    if (out) {
      out[4 + n * 2 + k * 2] = pos >> 8;
      out[5 + n * 2 + k * 2] = pos & 255;
    }
  }
  return at;
}

// Lê o pacote em passadas com filtro, direto da fonte (arquivo ou memória), em vez de montar a árvore do
// arquivo inteiro: com ~31 KB de heap livre, um JSON acima de ~10 KB dava "NoMemory". O pico de memória da
// carga é a maior árvore viva somada ao que já foi alocado, então a ordem importa:
//  1. passada mínima: "format" e os nomes dos sprites (a árvore é liberada logo);
//  2. uma passada por sprite, crescendo `spr` no tamanho exato de cada um;
//  3. passada das camadas e dos metadados; só então `lay` e `pool`.
// Assim a árvore das camadas não fica viva durante as passadas dos sprites, e `lay`/`pool` não ocupam a RAM
// enquanto os sprites são lidos. `rewind` volta a fonte ao início.
template <class In, class Rew>
static bool loadFrom(In &in, Rew rewind, size_t size, char *err, size_t errLen) {
  facePackUnload();
  char sprName[MAX_SPRITES][24];
  uint16_t sprOff[MAX_SPRITES];
  uint8_t ns = 0, fmt = 0;
  bool v2 = size > V1_FILE;  // usa algo que só o formato 2 tem (ver MAX_FRAMES); a 1.25.0 recusa arquivo acima de 16 KB
  {
    JsonCapAlloc jcap(4096);
    JsonDocument doc(&jcap);
    {
      JsonDocument filter;
      filter[JK("format")] = true;
      filter[JK("sprites")]["*"][JK("fps")] = true;  // só para ter as chaves; os sprites vêm um por vez, abaixo
      rewind();
      DeserializationError e = deserializeJson(doc, in, DeserializationOption::Filter(filter));
      if (e) {
        snprintf_P(err, errLen, PSTR("JSON invalido: %s"), e.c_str());
        return false;
      }
    }
    int f = doc[JK("format")] | 0;
    if (f != 1 && f != 2) {
      snprintf_P(err, errLen, PSTR("formato desconhecido (use \"format\": 1 ou 2)"));
      return false;
    }
    fmt = f;
    for (JsonPairConst kv : doc[JK("sprites")].as<JsonObjectConst>()) {
      if (ns >= MAX_SPRITES || strlen(kv.key().c_str()) >= sizeof sprName[0]) {
        snprintf_P(err, errLen, PSTR("sprite \"%s\": ate 32x32 e no maximo %d sprites"), kv.key().c_str(), MAX_SPRITES);
        return false;
      }
      strcpy(sprName[ns++], kv.key().c_str());
    }
  }

  // sprites, um por vez, compactados (ver sprEncode)
  for (uint8_t si = 0; si < ns; si++) {
    JsonCapAlloc jcap(32768);
    JsonDocument sd(&jcap);
    {
      JsonDocument filter;
      filter[JK("sprites")][sprName[si]] = true;
      rewind();
      DeserializationError e = deserializeJson(sd, in, DeserializationOption::Filter(filter));
      if (e) {
        facePackUnload();
        snprintf_P(err, errLen, PSTR("JSON invalido: %s"), e.c_str());
        return false;
      }
    }
    JsonObjectConst sp = sd[JK("sprites")][sprName[si]];
    JsonObjectConst palObj = sp[JK("pal")];
    JsonArrayConst fr = sp[JK("frames")], px0 = fr.isNull() ? sp[JK("px")] : fr[0];
    size_t w0 = px0.size() ? strlen(px0[0] | "") : 0, h0 = px0.size(), nf0 = fr.isNull() ? 1 : fr.size();
    int fps = sp[JK("fps")] | 4;
    if (!w0 || w0 > 32 || h0 > 32) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sprite \"%s\": ate 32x32 e no maximo %d sprites"), sprName[si], MAX_SPRITES);
      return false;
    }
    if (nf0 < 1 || nf0 > MAX_FRAMES || fps < 1 || fps > 10) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sprite \"%s\": de 1 a %d quadros e \"fps\" de 1 a 10"), sprName[si], MAX_FRAMES);
      return false;
    }
    for (size_t k = 1; k < nf0; k++)
      if (fr[k].size() != h0 || strlen(fr[k][0] | "") != w0) {
        facePackUnload();
        snprintf_P(err, errLen, PSTR("sprite \"%s\": todos os quadros precisam ter o mesmo tamanho"), sprName[si]);
        return false;
      }
    // teto público: tamanho cru, sempre com 15 cores por sprite (a conta que a doc e a galeria usam)
    size_t add = 4 + 15 * 2 + nf0 * ((w0 * h0 + 1) / 2);
    if (sprRaw + add > MAX_SPR_BYTES) {
      size_t tot = sprRaw + add;
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sprites grandes demais: %d bytes no total (maximo %d)"), (int)tot, MAX_SPR_BYTES);
      return false;
    }
    sprRaw += add;
    if (nf0 > V1_FRAMES || sprRaw > V1_SPR_BYTES) v2 = true;
    uint8_t w = w0, h = h0, n = 0, nf = nf0;
    char keys[16];
    uint16_t colors[15];
    for (JsonPairConst c : palObj) {
      if (n == 15 || strlen(c.key().c_str()) != 1) {
        snprintf_P(err, errLen, PSTR("sprite \"%s\": paleta com ate 15 cores de 1 caractere"), sprName[si]);
        facePackUnload();
        return false;
      }
      keys[n] = c.key().c_str()[0];
      int32_t col = parseColor(c.value().as<const char *>(), 0);
      colors[n++] = col < 0 ? 0 : col;
    }
    // alocação exata, já compactada (a árvore da passada das camadas, mais adiante, aproveita o resto)
    JsonArrayConst px1 = sp[JK("px")];
    size_t sz = sprEncode(fr, px1, w, h, nf, fps, keys, colors, n, nullptr);
    uint8_t *ns_ = sprUsed + sz <= 0xFFFF ? (uint8_t *)realloc(spr, sprUsed + sz) : nullptr;
    if (!ns_) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sem memoria para o pacote"));
      return false;
    }
    spr = ns_;
    sprOff[si] = sprUsed;
    memset(spr + sprUsed, 0, sz);
    if (sprEncode(fr, px1, w, h, nf, fps, keys, colors, n, spr + sprUsed) != sz) {  // medida e escrita divergiram
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sprite \"%s\": erro interno ao compactar"), sprName[si]);
      return false;
    }
    sprUsed += sz;
  }

  bool hasMot = false, hasTxt = false;
  // Corta strings gigantes (> 64 B, ou textos >= MAX_TEXT / acima do pool) para 48 'x' antes de irem ao StringPool:
  // um pacote de 24 KB com 48 textos distintos estouraria os 15 KB já no deserializeJson; na validação, >= 48 B é recusado.
  // Exceção: "name", "desc", "author" e "id" do topo (a 1ª vez de cada) são só encurtados para até 63 B (o pkDesc),
  // num ponto que não parte escape nem caractere UTF-8, como era antes do formato 2 (com 'x' a descrição virava "xxxx").
  struct CapIn {
    In &in;
    char b[66], last = 0;
    uint8_t i = 0, len = 0, depth = 0, seen = 0;
    bool isTxt = false, isMeta = false;
    uint16_t tot = 0;
    int read() {
      if (i < len) return (uint8_t)b[i++];
      int c = in.read();
      if (c != '"') {
        if (c == '{' || c == '[') depth++;
        else if ((c == '}' || c == ']') && depth) depth--;
        if (c > ' ') last = c;
        return c;
      }
      i = len = 0;
      int d = -1;
      uint8_t cut = 0, u = 0;  // cut: onde dá para fechar a string; u: dígitos que ainda faltam de um \uXXXX
      for (bool esc = false;;) {
        d = in.read();
        if (d < 0) break;
        if (!esc && !u && (d & 0xC0) != 0x80 && len <= 63) cut = len;
        if (len <= 65) b[len++] = d;
        if (u) u--;
        else if (esc) { esc = false; if (d == 'u') u = 4; }
        else if (d == '\\') esc = true;
        else if (d == '"') break;
      }
      uint8_t sLen = d == '"' && len ? len - 1 : len;
      bool meta = false;
      if (last == '{' || last == ',') {
        isTxt = (sLen == 2 && ((b[0] == 'p' && b[1] == 't') || (b[0] == 'e' && (b[1] == 'n' || b[1] == 's')))) ||
                (sLen == 4 && (!memcmp(b, "text", 4) || !memcmp(b, "file", 4)));
        uint8_t m = depth != 1 ? 0 : sLen == 2 && !memcmp(b, "id", 2) ? 1 : sLen == 4 && !memcmp(b, "name", 4) ? 2 :
                    sLen == 4 && !memcmp(b, "desc", 4) ? 4 : sLen == 6 && !memcmp(b, "author", 6) ? 8 : 0;
        isMeta = m && !(seen & m);  // chave repetida volta ao 'x': no máximo 4 strings encurtadas por leitura
        seen |= m;
      } else if (last == ':') {
        if (isTxt) {
          tot += sLen + 1;
          if (sLen >= MAX_TEXT || tot > MAX_POOL + 512) len = 66;
        }
        meta = isMeta && depth == 1;
      }
      last = '"';
      if (len > 65 && meta && d == '"') {
        b[cut] = '"';
        len = cut + 1;
      } else if (len > 65) {
        memset(b, 'x', MAX_TEXT);
        b[MAX_TEXT] = '"';
        len = d < 0 ? MAX_TEXT : MAX_TEXT + 1;
      }
      return '"';
    }
    size_t readBytes(char *p, size_t m) {
      size_t k = 0;
      while (k < m) { int c = read(); if (c < 0) break; p[k++] = c; }
      return k;
    }
  };
  auto loadTexts = [&](JsonArrayConst tl) -> bool {
    size_t pcap = 1;
    uint8_t i = 0;
    for (JsonObjectConst l : tl) {
      if (i >= nLay) break;
      const Layer &L = lay[i++];
      if (L.type == L_TEXT && l[JK("text")].is<JsonObjectConst>()) {
        JsonObjectConst tx = l[JK("text")];
        const char *pt = tx[JK("pt")] | "";
        size_t npt = strlen(pt), nen = strlen(tx[JK("en")] | pt), nes = strlen(tx[JK("es")] | pt);
        if (npt >= MAX_TEXT || nen >= MAX_TEXT || nes >= MAX_TEXT) pcap = MAX_POOL + 1;
        else pcap += npt + nen + nes + 3;
      } else if (L.type == L_TEXT || L.type == L_IMAGE) {
        const char *s = (L.type == L_TEXT ? l[JK("text")] : l[JK("file")]) | "";
        size_t n = strlen(s);
        if (n >= MAX_TEXT) pcap = MAX_POOL + 1;
        else pcap += n + 1;
      }
      if (pcap > MAX_POOL) {
        snprintf_P(err, errLen, PSTR("camada %d: texto grande demais"), i);
        facePackUnload();
        return false;
      }
    }
    pool = (char *)malloc(pcap);
    if (!pool) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sem memoria para o pacote"));
      return false;
    }
    poolCap = pcap;
    pool[0] = 0;
    poolUsed = 1;  // posição 0 = texto vazio
    i = 0;
    for (JsonObjectConst l : tl) {
      if (i >= nLay) break;
      Layer &L = lay[i++];
      if (L.type == L_TEXT && l[JK("text")].is<JsonObjectConst>()) {  // um texto por idioma, em sequência no pool
        JsonObjectConst tx = l[JK("text")];
        const char *pt = tx[JK("pt")] | "";
        L.str = addStr(pt);
        addStr(tx[JK("en")] | pt);
        addStr(tx[JK("es")] | pt);
        L.tr = 1;
      } else if (L.type == L_TEXT) L.str = addStr(l[JK("text")] | "");
      else if (L.type == L_IMAGE) L.str = addStr(l[JK("file")] | "");
    }
    return true;
  };
  // camadas e metadados (no formato 2, sem "text", "file" e "motion", lidos depois em passadas próprias: somar
  // 48 textos ou 12 caminhos de movimento à árvore das 48 camadas passaria de 15 KB)
  {
  JsonCapAlloc jcap(15360);
  JsonDocument doc(&jcap);
  {
    JsonDocument filter;
    filter[JK("bg")] = true;
    filter[JK("name")] = true;
    filter[JK("desc")] = true;
    filter[JK("author")] = true;
    filter[JK("id")] = true;
    if (fmt == 2) {
      // todas as chaves que as camadas usam, menos "text", "file" e "motion".
      // O filtro maior custa ~1 KB a mais durante a leitura; o formato 1 continua com o filtro de antes (mesmo pico)
      char k[12];
      for (PGM_P p = LAYER_KEYS; pgm_read_byte(p); p += strlen_P(p) + 1) {
        strcpy_P(k, p);
        filter[JK("layers")][0][k] = true;
      }
    } else filter[JK("layers")] = true;  // no formato 1 o "motion" não vale; se aparecer, a passada do movimento recusa
    rewind();
    CapIn cap = {in};
    DeserializationError e = deserializeJson(doc, cap, DeserializationOption::Filter(filter));
    if (e) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("JSON invalido: %s"), e.c_str());
      return false;
    }
  }
  JsonArrayConst layers = doc[JK("layers")];
  if (layers.isNull() || layers.size() == 0 || layers.size() > MAX_LAYERS) {
    facePackUnload();
    snprintf_P(err, errLen, PSTR("\"layers\" precisa ter de 1 a %d camadas"), MAX_LAYERS);
    return false;
  }
  lay = (Layer *)calloc(layers.size(), sizeof(Layer));
  if (!lay) {
    facePackUnload();
    snprintf_P(err, errLen, PSTR("sem memoria para o pacote"));
    return false;
  }

  // camadas
  for (JsonObjectConst l : layers) {
    Layer &L = lay[nLay];
    L.type = pick(l[JK("type")] | (const char *)nullptr, TYPES, L_TYPES, 255);
    if (L.type == 255) {
      snprintf_P(err, errLen, PSTR("camada %d: tipo desconhecido"), nLay + 1);
      facePackUnload();
      return false;
    }
    L.mot = 0xFF;
    L.x = l[JK("x")] | 0;
    L.y = l[JK("y")] | 0;
    L.w = l[JK("w")] | 0;
    L.h = l[JK("h")] | 0;
    L.r = l[JK("r")] | 0;
    L.mx = l[JK("max")] | 0;
    if (L.type == L_LINE) {
      L.w = l[JK("x2")] | 0;
      L.h = l[JK("y2")] | 0;
    } else if (L.type == L_HAND) {
      L.w = l[JK("len")] | 60;
      L.h = l[JK("tail")] | 0;
    } else if (L.type == L_TICKS) {
      L.w = l[JK("len")] | 8;
      L.mx = l[JK("count")] | 12;
    }
    uint8_t defSize = L.type == L_TEXT ? 2 : L.type == L_WEATHER ? 10 : L.type == L_ARC ? 10 : L.type == L_LINE || L.type == L_HAND || L.type == L_TICKS ? 3 : 1;
    L.size = l[JK("size")] | defSize;
    // Limites de desenho: um raio de 30000 ou 30000 marcas prenderia o relógio num quadro só (watchdog) e
    // ele cairia na recuperação. Os mostradores da galeria usam no máximo ~480 de coordenada, raio 170,
    // 60 marcas e traço 26.
    bool stroke = L.type == L_LINE || L.type == L_HAND || L.type == L_TICKS || L.type == L_ARC;
    if (abs(L.x) > 960 || abs(L.y) > 960 || abs(L.w) > 960 || abs(L.h) > 960 || L.r < 0 || L.r > 360 ||
        (L.type == L_TICKS && (L.mx < 1 || L.mx > 120 || abs(L.w) > 240)) || (stroke && L.size > 64)) {
      snprintf_P(err, errLen, PSTR("camada %d: tamanho ou posicao fora do limite"), nLay + 1);
      facePackUnload();
      return false;
    }
    L.font = pick(l[JK("font")] | (const char *)nullptr, FONTS, F_FONTS, F_PIXEL);
    L.align = pick(l[JK("align")] | (const char *)nullptr, ALIGNS, 3, A_LEFT);
    const char *ws = l[JK("when")] | (const char *)nullptr;
    bool wnot = ws && ws[0] == '!';
    int xw = xrefAdd(wnot ? ws + 1 : ws);
    if (ws && !strncmp_P(ws, PSTR("time.moon="), 10)) {
      L.when = ws[10] >= '0' && ws[10] <= '7' && !ws[11] ? W_MOON + ws[10] - '0' : 255;
    } else {
      L.when = xw >= 0 ? (wnot ? W_XNOT : W_XREF) + xw : xw == -2 || wnot ? 255 : pick(ws, WHENS, W_WHENS, W_ALWAYS);
    }
    int xv = L.type == L_BAR || L.type == L_ARC ? xrefAdd(l[JK("value")] | (const char *)nullptr, false) : -1;
    if (L.type == L_BAR || L.type == L_ARC) {
      if (l[JK("max")].is<const char *>()) {
        int xm = xrefAdd(l[JK("max")].as<const char *>(), false);
        if (xm < 0) {
          snprintf_P(err, errLen, PSTR("camada %d: max invalido"), nLay + 1);
          facePackUnload();
          return false;
        }
        L.mx = (int16_t)-(xm + 1);
        v2 = true;
      } else {
        int m = l[JK("max")] | 0;
        L.mx = m > 0 ? (int16_t)(m > 32767 ? 32767 : m) : 0;
      }
    }
    if (xw >= 0 || xv >= 0) v2 = true;  // dados de fora: só no formato 2 (o formato 1 recusa, mais abaixo)
    L.var = L.type == L_MASCOT ? pick(l[JK("mood")] | (const char *)nullptr, MOODS, 9, 8)
                     : xv >= 0 ? V_XREF + xv : xv == -2 ? 255 : pick(l[JK("value")] | (const char *)nullptr, VARS, V_VARS, V_SEC);
    if (L.font == 255 || L.align == 255 || L.when == 255 || L.var == 255) {
      snprintf_P(err, errLen, PSTR("camada %d: font/align/when/value/mood invalido"), nLay + 1);
      facePackUnload();
      return false;
    }
    if (l[JK("overlay")] | false) {  // dígitos com borda suave por cima do que já está desenhado, sem fundo
      if (L.type != L_TEXT || (L.font != F_BEBAS && L.font != F_OUTFIT && L.font != F_RIGHTEOUS)) {
        snprintf_P(err, errLen, PSTR("camada %d: \"overlay\" so em texto bebas, outfit ou righteous"), nLay + 1);
        facePackUnload();
        return false;
      }
      L.ov = 1;
      v2 = true;
    }
    int32_t defC1 = L.type == L_RECT || L.type == L_CIRCLE ? CARD : L.type == L_BAR || L.type == L_ARC ? WORK : TEXT;
    L.c1 = parseColor(l[JK("color")] | (const char *)nullptr, defC1);
    const char *c2 = l[JK("color2")] | (const char *)nullptr;  // aceita também os apelidos abaixo
    if (!c2) c2 = l[JK("track")] | (const char *)nullptr;
    if (!c2) c2 = l[JK("off")] | (const char *)nullptr;
    if (!c2) c2 = l[JK("stroke")] | (const char *)nullptr;
    if (!c2) c2 = l[JK("bg")] | (const char *)nullptr;
    L.c2 = parseColor(c2, C_NONE);
    if (L.type == L_TEXT && l[JK("glow")].is<const char *>()) {  // halo que pulsa atrás do texto
      int gs = l[JK("spread")] | 2, gp = l[JK("pulse")] | 0;
      L.gl = 1;
      L.gs = gs < 1 ? 1 : gs > 3 ? 3 : gs;
      L.gc = parseColor(l[JK("glow")], 0);
      L.gb = l[JK("base")].is<const char *>() ? parseColor(l[JK("base")], 0) : 0xFFFF;
      L.gp = gp <= 0 ? 0 : gp < 400 ? 400 : gp > 10000 ? 10000 : gp;
    }
    if (L.type == L_TEXT || L.type == L_IMAGE) hasTxt = true;
    else if (L.type == L_SPRITE) {
      const char *sn = l[JK("sprite")] | "";
      L.str = 0xFFFF;
      for (uint8_t i = 0; i < ns; i++)
        if (!strcmp(sprName[i], sn)) L.str = sprOff[i];
      if (L.str == 0xFFFF) {
        snprintf_P(err, errLen, PSTR("camada %d: sprite \"%s\" nao existe"), nLay + 1, sn);
        facePackUnload();
        return false;
      }
    }
    if (!l[JK("motion")].isNull()) hasMot = true;
    nLay++;
  }
  if (fmt == 1 && !loadTexts(layers)) return false;
  bgColor = (uint16_t)parseColor(doc[JK("bg")] | (const char *)nullptr, BG);
  const char *pnm = doc[JK("name")] | (const char *)nullptr;
  if (pnm) snprintf_P(pkName, sizeof pkName, PSTR("%s"), pnm);
  else strcpy_P(pkName, PSTR("Sem nome"));
  snprintf_P(pkDesc, sizeof pkDesc, PSTR("%s"), doc[JK("desc")] | "");
  snprintf_P(pkAuthor, sizeof pkAuthor, PSTR("%s"), doc[JK("author")] | "");
  for (char *t : {pkName, pkDesc, pkAuthor})  // uma linha só (vão para o .txt de metadados)
    for (; *t; t++)
      if (*t == '\n' || *t == '\r') *t = ' ';
  safeId(doc[JK("id")] | pkName, pkId, sizeof pkId);
  if (!pkId[0]) strcpy_P(pkId, PSTR("pacote"));
  }  // a árvore das camadas sai da memória aqui

  if (fmt == 2 && hasTxt) {
    JsonCapAlloc jcap(8192);
    JsonDocument td(&jcap);
    {
      JsonDocument filter;
      filter[JK("layers")][0][JK("text")] = true;
      filter[JK("layers")][0][JK("file")] = true;
      rewind();
      CapIn cap = {in};
      DeserializationError e = deserializeJson(td, cap, DeserializationOption::Filter(filter));
      if (e) {
        facePackUnload();
        snprintf_P(err, errLen, PSTR("JSON invalido: %s"), e.c_str());
        return false;
      }
    }
    if (!loadTexts(td[JK("layers")])) return false;
  }

  // movimento: uma passada só com o "motion" de cada camada, depois de lay/pool alocados e da árvore das camadas solta
  // (só no formato 2 ou se apareceu "motion": os pacotes do formato 1 não pagam a passada a mais)
  if (fmt == 2 || hasMot) {
    JsonCapAlloc jcap(8192);
    JsonDocument md(&jcap);
    {
      JsonDocument filter;
      filter[JK("layers")][0][JK("motion")] = true;
      rewind();
      DeserializationError e = deserializeJson(md, in, DeserializationOption::Filter(filter));
      if (e) {
        facePackUnload();
        snprintf_P(err, errLen, PSTR("JSON invalido: %s"), e.c_str());
        return false;
      }
    }
    JsonArrayConst ml = md[JK("layers")];
    uint8_t nMot = 0;
    for (JsonObjectConst l : ml)
      if (!l[JK("motion")].isNull()) nMot++;
    if (nMot > MAX_MOTION) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("no maximo %d camadas com \"motion\""), MAX_MOTION);
      return false;
    }
    if (nMot && !(motPool = (Motion *)malloc(nMot * sizeof(Motion)))) {
      facePackUnload();
      snprintf_P(err, errLen, PSTR("sem memoria para o pacote"));
      return false;
    }
    uint8_t i = 0, motUsed = 0;
    for (JsonObjectConst l : ml) {
      if (i >= nLay) break;  // a mesma lista de camadas da passada anterior
      if (!l[JK("motion")].isNull()) {
        if (lay[i].type != L_SPRITE) {
          snprintf_P(err, errLen, PSTR("camada %d: \"motion\" so em sprite"), i + 1);
          facePackUnload();
          return false;
        }
        if (!loadMotion(l[JK("motion")], motPool[motUsed], err, errLen, i + 1)) {
          facePackUnload();
          return false;
        }
        lay[i].mot = motUsed++;
        v2 = true;
      }
      i++;
    }
  }
  if (fmt == 1 && v2) {
    facePackUnload();
    snprintf_P(err, errLen, PSTR("use \"format\": 2 (motion, overlay, dados x., mais de 8 quadros, 6 KB de sprites ou 16 KB)"));
    return false;
  }
  return true;
}

bool facePackLoad(char *json, size_t len, char *err, size_t errLen) {
  MemIn in = {json, len, 0};
  return loadFrom(in, [&] { in.i = 0; }, len, err, errLen);
}

#ifdef ESP8266
bool facePackLoadFile(File &f, char *err, size_t errLen) {
  return loadFrom(f, [&] { f.seek(0); }, f.size(), err, errLen);
}
#endif

// texto da camada no idioma da tela
static const char *layerText(const Layer &L) {
  const char *p = pool + L.str;
  int li = uiLang < 3 ? uiLang : 1;
  if (L.tr)
    for (int i = 0; i < li; i++) p += strlen(p) + 1;
  return p;
}

// ---------- variáveis e condições ----------
static bool varLatin = false;  // camada em fonte só ASCII: com o pacote de idioma, dia e mês em inglês
static MoonPhase cachedMoon(const tm &date) {
  static int dayKey = -1;
  static MoonPhase moon;
  const int key = date.tm_year * 512 + date.tm_yday;
  if (key != dayKey) {
    moon = moonForDate(date);
    dayKey = key;
  }
  return moon;
}

// {F1_WD}, {F1_TMAX}, {F1_TMIN} e {F1_RAIN}: previsão de amanhã (F1) até daqui a 4 dias (F4). "--" sem dado.
static bool forecastVariable(const char *k, const UiState &s, char *v, size_t n) {
  if (k[0] != 'F' || k[1] < '1' || k[1] >= '0' + UI_DAYS || k[2] != '_') return false;
  const uint8_t i = k[1] - '0';
  const UiDay &d = s.wx.d[i];
  const bool ok = s.weatherOn && s.wx.ok && i < s.wx.nd;
  int x;
  k += 3;
  if (!strcmp_P(k, PSTR("WD"))) {
    snprintf_P(v, n, PSTR("%s"), s.timeOk ? WD[(s.now.tm_wday + i) % 7] : "--");
    return true;
  }
  if (!strcmp_P(k, PSTR("TMAX"))) x = d.tmax;
  else if (!strcmp_P(k, PSTR("TMIN"))) x = d.tmin;
  else if (!strcmp_P(k, PSTR("RAIN"))) x = d.rain == 255 ? INT16_MIN : d.rain;
  else return false;
  ok && x != INT16_MIN ? snprintf_P(v, n, PSTR("%d"), x) : snprintf_P(v, n, PSTR("--"));
  return true;
}

static void variable(const char *k, const UiState &s, char *v, size_t n) {
  v[0] = 0;
  bool t = s.timeOk, wx = s.weatherOn && s.wx.ok;
  const struct tm &m = s.now;
  if (forecastVariable(k, s, v, n)) return;
  if (k[0] == 'x' && k[1] == '.') {  // dado empurrado de fora (POST /api/apps/data); "--" se ausente ou vencido
    const char *x = appDataGet(k + 2, s.ms);
    snprintf_P(v, n, PSTR("%s"), x ? x : "--");
  } else if (k[0] == 't' && k[1] == '.') {  // segundos inteiros >= 0 formatados em M:SS ou H:MM:SS
    int32_t sec = 0;
    if (!parseInt32Strict(appDataGet(k + 2, s.ms), sec) || sec < 0) {
      snprintf_P(v, n, PSTR("--:--"));
    } else {
      if (sec > 359999) sec = 359999;
      long h = sec / 3600, mn = (sec % 3600) / 60, sc = sec % 60;
      if (h > 0) snprintf_P(v, n, PSTR("%ld:%02ld:%02ld"), h, mn, sc);
      else snprintf_P(v, n, PSTR("%ld:%02ld"), mn, sc);
    }
  } else if (!strcmp_P(k, PSTR("HH"))) t ? snprintf_P(v, n, PSTR("%02d"), displayHour(s)) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("H"))) t ? snprintf_P(v, n, PSTR("%d"), displayHour(s)) : snprintf_P(v, n, PSTR("-"));
  else if (!strcmp_P(k, PSTR("MM"))) t ? snprintf_P(v, n, PSTR("%02d"), m.tm_min) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("SS"))) t ? snprintf_P(v, n, PSTR("%02d"), m.tm_sec) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("WD"))) {
    if (t && varLatin && uiLang == LANG_PACK) uiWdLatin(m.tm_wday, v, n);
    else snprintf_P(v, n, PSTR("%s"), t ? WD[m.tm_wday] : "");
  }
  else if (!strcmp_P(k, PSTR("DD"))) t ? snprintf_P(v, n, PSTR("%02d"), m.tm_mday) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("MON"))) {
    if (t && varLatin && uiLang == LANG_PACK) uiMoLatin(m.tm_mon, v, n);
    else snprintf_P(v, n, PSTR("%s"), t ? MO[m.tm_mon] : "");
  }
  else if (!strcmp_P(k, PSTR("MO"))) t ? snprintf_P(v, n, PSTR("%02d"), m.tm_mon + 1) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("YYYY"))) t ? snprintf_P(v, n, PSTR("%d"), m.tm_year + 1900) : snprintf_P(v, n, PSTR("----"));
  else if (!strcmp_P(k, PSTR("WK"))) t ? snprintf_P(v, n, PSTR("%d"), isoWeek(m)) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("time.moon"))) t ? snprintf_P(v, n, PSTR("%d"), cachedMoon(m).phase) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("time.illum"))) t ? snprintf_P(v, n, PSTR("%d"), cachedMoon(m).percent) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("AMPM"))) snprintf_P(v, n, PSTR("%s"), t && m.tm_hour >= 12 ? "PM" : "AM");
  else if (!strcmp_P(k, PSTR("TEMP"))) wx ? snprintf_P(v, n, PSTR("%d"), (int)lroundf(s.wx.t)) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("TMIN"))) wx ? snprintf_P(v, n, PSTR("%d"), (int)lroundf(s.wx.tmin)) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("TMAX"))) wx ? snprintf_P(v, n, PSTR("%d"), (int)lroundf(s.wx.tmax)) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("HUM"))) wx ? snprintf_P(v, n, PSTR("%d"), s.wx.hum) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("PRESS"))) wx && s.wx.press ? snprintf_P(v, n, PSTR("%d"), s.wx.press) : snprintf_P(v, n, PSTR("--"));
  else if (!strcmp_P(k, PSTR("UNIT"))) snprintf_P(v, n, PSTR("%s"), s.fahr ? "F" : "C");
  else if (!strcmp_P(k, PSTR("RAIN"))) snprintf_P(v, n, PSTR("%s"), wx ? rainSoonText(s.wx.rainIn) : "");
  else if (!strcmp_P(k, PSTR("WX"))) snprintf_P(v, n, PSTR("%s"), wx ? weatherText(s.wx.code) : "");
  else if (!strcmp_P(k, PSTR("CITY"))) snprintf_P(v, n, PSTR("%s"), s.city ? s.city : "");
  else if (!strcmp_P(k, PSTR("FOCOS"))) snprintf_P(v, n, PSTR("%u"), s.today);
  else if (!strcmp_P(k, PSTR("META"))) snprintf_P(v, n, PSTR("%u"), s.dailyGoal);
  else if (!strcmp_P(k, PSTR("STREAK"))) snprintf_P(v, n, PSTR("%u"), s.streak);
  else if (!strcmp_P(k, PSTR("BEST"))) snprintf_P(v, n, PSTR("%u"), s.best);
  else if (!strcmp_P(k, PSTR("IP"))) snprintf_P(v, n, PSTR("%s"), s.ip ? s.ip : "");
}

static void resolve(const Layer &L, const UiState &s, char *out, size_t n) {
  const char *tpl = layerText(L);
  varLatin = L.font != F_PIXEL;
  size_t o = 0;
  for (const char *p = tpl; *p && o + 1 < n;) {
    const char *e = *p == '{' ? strchr(p, '}') : nullptr;
    if (e && e - p - 1 < 12) {  // "x." + nome de até 8 + folga
      char key[12], v[32];
      memcpy(key, p + 1, e - p - 1);
      key[e - p - 1] = 0;
      variable(key, s, v, sizeof v);
      for (const char *q = v; *q && o + 1 < n;) out[o++] = *q++;
      p = e + 1;
    } else out[o++] = *p++;
  }
  out[o] = 0;
}

static bool isRain(const UiState &s) {
  int c = s.wx.code;
  return s.weatherOn && s.wx.ok && ((c >= 51 && c <= 67) || (c >= 80 && c <= 82) || c >= 95);
}

static bool isDay(const UiState &s) {
  if (s.weatherOn && s.wx.ok) return s.wx.day;
  return !s.timeOk || (s.now.tm_hour >= 6 && s.now.tm_hour < 18);
}

// No hemisfério sul a Lua aparece espelhada: o desenho (sprite) da fase N é o da fase 8 - N. Textos usam a fase real.
static bool cond(uint8_t w, const UiState &s, bool sprite = false) {
  if (w >= W_MOON) {
    if (!s.timeOk) return false;
    uint8_t p = cachedMoon(s.now).phase;
    if (sprite && s.lat10 < 0) p = (8 - p) % 8;
    return p == w - W_MOON;
  }
  if (w >= W_XREF) {
    bool no = w >= W_XNOT;
    const XRef &r = xref[w - (no ? W_XNOT : W_XREF)];
    const char *v = appDataGet(r.k, s.ms);
    bool yes = false;
    if (v) {
      if (r.op == XOP_TRUTHY) yes = v[0] && strcmp(v, "0");
      else if (r.op == XOP_EQ) yes = !strcmp(v, r.v);
      else {
        int32_t lhs = 0;
        if (parseInt32Strict(v, lhs)) {
          yes = r.op == XOP_GT ? lhs > r.num
              : r.op == XOP_GE ? lhs >= r.num
              : r.op == XOP_LT ? lhs < r.num
                               : lhs <= r.num;
        }
      }
    }
    return no ? !yes : yes;
  }
  const bool wx = s.weatherOn && s.wx.ok;
  const int c = s.wx.code;
  switch (w) {
    case W_DAY: return isDay(s);
    case W_NIGHT: return !isDay(s);
    case W_RAIN: return isRain(s);
    case W_DRY: return !isRain(s);
    case W_WX: return wx;
    case W_NOWX: return !wx;
    case W_GOAL: return s.today >= s.dailyGoal;
    case W_NOGOAL: return s.today < s.dailyGoal;
    case W_STREAK: return s.streak > 0;
    case W_CLEAR: return wx && c >= 0 && c <= 1;
    case W_CLOUDS: return wx && (c == 2 || c == 3);
    case W_FOG: return wx && (c == 45 || c == 48);
    case W_SNOW: return wx && ((c >= 71 && c <= 77) || c == 85 || c == 86);
    case W_STORM: return wx && c >= 95;
  }
  return true;
}

// Humor automático do tomate: dorme à noite, guarda-chuva na chuva, comemora a meta...
static uint8_t autoMood(const UiState &s) {
  if (!isDay(s)) return FACE_SLEEP;
  if (isRain(s)) return FACE_UMBRELLA;
  if (s.today >= s.dailyGoal && s.today) return FACE_CHEER;
  if (s.weatherOn && s.wx.ok && uiTempC(s, s.wx.t) < 15) return FACE_SCARF;  // em °C, qualquer que seja a unidade da tela
  if (s.weatherOn && s.wx.ok && uiTempC(s, s.wx.t) > 28) return FACE_SHADES;
  return FACE_HAPPY;
}

static int value(const Layer &L, const UiState &s, int &mx) {
  if (L.var >= V_XREF) {  // campo empurrado: inteiro de 0 para cima ("--", ausente ou texto valem 0)
    const char *v = appDataGet(xref[L.var - V_XREF].k, s.ms);
    long n = v ? strtol(v, nullptr, 10) : 0;
    mx = 100;
    return n < 0 ? 0 : n > 100000 ? 100000 : (int)n;
  }
  switch (L.var) {
    case V_MIN: mx = 60; return s.timeOk ? s.now.tm_min : 0;
    case V_HOUR: mx = 24; return s.timeOk ? s.now.tm_hour : 0;
    case V_FOCOS: mx = s.dailyGoal ? s.dailyGoal : 1; return s.today;
    case V_HUM: mx = 100; return s.weatherOn && s.wx.ok ? s.wx.hum : 0;
  }
  mx = 60;
  return s.timeOk ? s.now.tm_sec : 0;
}

static int resolvedMax(const Layer &L, const UiState &s, int defMx) {
  if (L.mx > 0) return L.mx;
  if (L.mx < 0) {
    int32_t m = 0;
    if (parseInt32Strict(appDataGet(xref[-L.mx - 1].k, s.ms), m) && m > 0) return m > 100000 ? 100000 : (int)m;
    return 0;
  }
  return defMx;
}

static float handAngle(const Layer &L, const UiState &s) {
  if (!s.timeOk) return 0;
  const struct tm &m = s.now;
  if (L.var == V_HOUR) return ((m.tm_hour % 12) + m.tm_min / 60.0f) * K_PI / 6;
  if (L.var == V_MIN) return m.tm_min * K_PI / 30;
  return m.tm_sec * K_PI / 30;
}

static uint16_t col(int32_t c, const UiState &s) { return c == C_ACCENT ? s.accent : (uint16_t)c; }

// ---------- texto nas 7 fontes ----------
// Percorre o texto; desenha se draw = true. Devolve a largura.
static int runText(const Layer &L, const char *str, int x, int y, bool draw, uint16_t fg, int32_t c2, int grow = 0) {
  const int sz = L.size, x0 = x;
  // pacote de idioma: a linha tem a altura do ideograma (fontHeight); o latim de 8*sz fica no meio dela
  const int packH = uiLang == LANG_PACK ? 12 * uiPackScale(sz) : 0, packDy = packH > 8 * sz ? (packH - 8 * sz) / 2 : 0;
  if (draw && L.font == F_PIXEL) G->cp437(true);  // o glifo 0xE1 do ß só é correto no modo CP437 real
  for (const unsigned char *p = (const unsigned char *)str; *p;) {
    uint16_t ch = *p;
    if (ch == 0xC2 && p[1] == 0xB0) {  // "°"
      p += 2;
      if (draw) degree(x, y + (L.font == F_PIXEL ? packDy : 0), L.font == F_PIXEL ? sz : (sz > 20 ? sz / 10 : 1), fg);
      x += L.font == F_PIXEL ? 4 * sz : sz / 3 + 4;
      continue;
    }
    if (L.font == F_PIXEL) {
      if (const uint16_t cp = uiPackNext(p)) {  // ideograma do pacote de idioma: na faixa de fontHeight
        const uint8_t k = uiPackScale(sz);
        const int y0 = y + (8 * sz > 12 * k ? (8 * sz - 12 * k) / 2 : 0);
        x += draw ? uiPackGlyph(x, y0, k, fg, cp) : 12 * k;
        continue;
      }
      ch = utf8ToCp437(p);
      if (!ch) continue;
    } else if (ch == 0xC3 && p[1]) {  // nas outras fontes, acentos continuam como a letra base
      ch = latin1Base(p[1]);
      p += 2;
    } else {
      p++;
      if (ch >= 0x80) continue;
    }
    switch (L.font) {
      case F_PIXEL:
        if (draw) uiDrawPixelGlyph(G, x, y + packDy, ch, fg, sz);
        x += 6 * sz;
        break;
      case F_DM: {
        const int p = sz;
        if (ch >= '0' && ch <= '9' || ch == '-') {
          if (draw) dmDigit(x, y, ch == '-' ? DM_MINUS : ch - '0', p, fg, c2 == C_NONE ? fg : (uint16_t)c2, c2 != C_NONE);
          x += 6 * p;
        } else if (ch == ':' || ch == '.') {
          if (draw) {
            if (ch == ':') G->fillRect(x + p, y + 2 * p, p, p, fg);
            G->fillRect(x + p, y + (ch == ':' ? 4 : 6) * p, p, p, fg);
          }
          x += 3 * p;
        } else x += 3 * p;
        break;
      }
      case F_GEO: {
        const float s10 = sz / 10.0f;
        const int sw = (L.w > 0 ? L.w : (sz / 10 > 2 ? sz / 10 : 2)) + grow;
        if (ch >= '0' && ch <= '9') {
          if (draw) geoDigit(x, y, ch - '0', s10, sw, fg);
          x += (int)(7.5f * s10);
        } else if (ch == ':') {
          if (draw) {
            G->fillCircle(x + 1.5f * s10, y + 3 * s10, sw / 2 + 1, fg);
            G->fillCircle(x + 1.5f * s10, y + 7 * s10, sw / 2 + 1, fg);
          }
          x += (int)(3 * s10);
        } else if (ch == '-') {  // menos: traço na altura do meio do dígito, com a espessura dele
          if (draw) G->fillRect(x + (int)s10, y + (int)(5 * s10) - sw / 2, (int)(3 * s10), sw, fg);
          x += (int)(6 * s10);
        } else x += (int)(3 * s10);
        break;
      }
      case F_DSEG: {
        const int dw = sz * 618 / 1000, adv = dw + sz / 10;
        if ((ch >= '0' && ch <= '9') || ch == '-') {  // 10 = o segmento do meio: o menos de um LCD
          if (draw) dsegDigit(x, y, sz, ch == '-' ? 10 : ch - '0', fg, c2 == C_NONE ? fg : (uint16_t)c2);  // off == on: só os acesos
          x += adv;
        } else if (ch == ':') {
          if (draw) {
            G->fillCircle(x + sz / 8, y + sz * 3 / 10, sz / 22 + 1, fg);
            G->fillCircle(x + sz / 8, y + sz * 7 / 10, sz / 22 + 1, fg);
          }
          x += sz / 4;
        } else x += adv;
        break;
      }
      case F_BEBAS:
      case F_OUTFIT:
      case F_RIGHTEOUS: {
        const VecFont &vf = L.font == F_BEBAS ? VF_BEBAS : L.font == F_OUTFIT ? VF_OUTFIT : VF_RIGHTEOUS;
        char one[2] = {(char)ch, 0};
        int w = vecWidth(vf, one, sz);
        if (draw && (ch == ':' || (ch >= '0' && ch <= '9'))) {
          if (L.ov) vecTextOver(vf, x, y, sz, one, fg);  // borda misturada com o que já está na faixa
          else vecText(vf, x, y, sz, one, fg, c2 == C_NONE ? bgColor : (uint16_t)c2);
        } else if (draw && ch == '-') {  // a fonte só tem dígitos e ":": o menos (temperatura negativa) é um traço
          const int t = sz / 12 > 2 ? sz / 12 : 2;
          if (!L.ov) G->fillRect(x, y, w, sz, c2 == C_NONE ? bgColor : (uint16_t)c2);
          G->fillRect(x + 1, y + sz / 2 - t / 2, w - 2, t, fg);
        }
        x += w;
        break;
      }
    }
  }
  return x - x0;
}

static int fontHeight(const Layer &L) {
  switch (L.font) {
    case F_PIXEL: {  // com o pacote de idioma, a linha cabe o ideograma de 12 px (24 px a partir do tamanho 3)
      const int h = 8 * L.size, k = uiLang == LANG_PACK ? 12 * uiPackScale(L.size) : 0;
      return h > k ? h : k;
    }
    case F_DM: return 7 * L.size;
    default: return L.size;
  }
}

// ---------- caixa, assinatura e desenho de cada camada ----------
static uint32_t fnv(uint32_t h, const void *data, size_t n) {
  const uint8_t *b = (const uint8_t *)data;
  while (n--) h = (h ^ *b++) * 16777619u;
  return h;
}

static Box handBox(const Layer &L, float a) {
  float sa = sinf(a), ca = cosf(a);
  int x0 = L.x - sa * L.h, y0 = L.y + ca * L.h, x1 = L.x + sa * L.w, y1 = L.y - ca * L.w;
  int p = L.size / 2 + 2;
  int bx = (x0 < x1 ? x0 : x1) - p, by = (y0 < y1 ? y0 : y1) - p;
  return {(int16_t)bx, (int16_t)by, (int16_t)(abs(x1 - x0) + 2 * p + 1), (int16_t)(abs(y1 - y0) + 2 * p + 1)};
}

static Box measure(const Layer &L, const UiState &s, const char *txt) {
  switch (L.type) {
    case L_RECT: case L_IMAGE: return {L.x, L.y, L.w, L.h};
    case L_CIRCLE: return {(int16_t)(L.x - L.r - 1), (int16_t)(L.y - L.r - 1), (int16_t)(2 * L.r + 3), (int16_t)(2 * L.r + 3)};
    case L_LINE: {
      int p = L.size / 2 + 2;
      return {(int16_t)((L.x < L.w ? L.x : L.w) - p), (int16_t)((L.y < L.h ? L.y : L.h) - p), (int16_t)(abs(L.w - L.x) + 2 * p + 1), (int16_t)(abs(L.h - L.y) + 2 * p + 1)};
    }
    case L_TEXT: {
      int w = runText(L, txt, 0, 0, false, 0, C_NONE), h = fontHeight(L);
      int x = L.align == A_CENTER ? L.x - w / 2 : L.align == A_RIGHT ? L.x - w : L.x;
      int pad = (L.font == F_GEO ? (L.w > 0 ? L.w : L.size / 10 + 2) : 2) + (L.gl ? L.gs : 0);
      // maiúscula com sinal na fonte pixel: o sinal fica acima da célula e a caixa sobe junto (redesenho sem resto)
      const int acima = L.font == F_PIXEL && textSinalAcima(txt) ? UTF8_SINAL_ACIMA * L.size : 0;
      return {(int16_t)(x - pad), (int16_t)(L.y - pad - acima), (int16_t)(w + 2 * pad), (int16_t)(h + 2 * pad + acima)};
    }
    case L_SPRITE: return {L.x, L.y, (int16_t)(spr[L.str] * L.size), (int16_t)(spr[L.str + 1] * L.size)};
    case L_MASCOT:
    case L_PLANT: return {L.x, L.y, (int16_t)(16 * L.size), (int16_t)(16 * L.size)};
    case L_WEATHER: {
      float sc = L.size / 10.0f;
      return {(int16_t)(L.x - 24 * sc), (int16_t)(L.y - 24 * sc), (int16_t)(48 * sc + 2), (int16_t)(52 * sc + 2)};
    }
    case L_BAR: return {L.x, L.y, L.w, L.h};
    case L_HAND: return handBox(L, handAngle(L, s));
    case L_ARC:
    case L_TICKS: return {(int16_t)(L.x - L.r - 2), (int16_t)(L.y - L.r - 2), (int16_t)(2 * L.r + 5), (int16_t)(2 * L.r + 5)};
  }
  return {0, 0, 0, 0};
}

// intensidade do brilho (0-7) no instante s.ms: onda suave só com inteiros
static uint8_t glowLevel(const Layer &L, const UiState &s) {
  if (!L.gp) return 7;
  int t = (uint32_t)s.ms % L.gp * 64 / L.gp, x = t < 32 ? t : 63 - t;
  return x * x * (93 - 2 * x) * 7 / 29791;
}

// mistura a e b em RGB565 (k de 0 a 256 = quanto de b)
static uint16_t mix565(uint16_t a, uint16_t b, int k) {
  int r = ((a >> 11) * (256 - k) + (b >> 11) * k) >> 8, g = (((a >> 5) & 63) * (256 - k) + ((b >> 5) & 63) * k) >> 8;
  int bl = ((a & 31) * (256 - k) + (b & 31) * k) >> 8;
  return r << 11 | g << 5 | bl;
}

// i-ésimo pixel (0 = transparente, 1..n = cor) dos pixels de um quadro compactado (ver sprEncode)
static inline uint8_t sprPixel(const uint8_t *px, uint8_t bits, int i) {
  int b = i * bits;
  return px[b >> 3] >> (8 - bits - (b & 7)) & ((1 << bits) - 1);
}

// número de quadros do sprite (1 a 16; ver o cabeçalho em sprEncode)
static inline uint8_t sprNf(const uint8_t *p) { return (p[3] & 15) + 1; }

// quadro do sprite no instante s.ms (1 quadro = parado); aritmética de 32 bits evita __moddi3 na IRAM
static uint8_t sprFrame(const Layer &L, const UiState &s) {
  uint8_t nf = sprNf(spr + L.str);
  if (nf <= 1) return 0;
  uint32_t fps = spr[L.str + 3] >> 4;
  uint32_t sec = s.ms / 1000u, rem = s.ms % 1000u;
  return (uint8_t)(((sec % nf) * (fps % nf) + (rem * fps) / 1000u) % nf);
}

// Sprite com "motion": a posição do instante s.ms vai para a própria camada (as posições do movimento são absolutas,
// e o x/y do JSON não é usado). Inteiros só; cada ponto vale até o próximo, e o último fecha a volta.
static void moveLayer(Layer &L, const UiState &s) {
  const Motion &m = motPool[L.mot];
  uint32_t t = s.ms % m.period;
  uint8_t i = 1;
  while (i + 1 < m.n && t >= m.k[i].t) i++;
  const MotionKey &a = m.k[i - 1], &b = m.k[i];
  int32_t dt = (int32_t)t - a.t, span = b.t - a.t;
  L.x = a.x + ((int32_t)b.x - a.x) * dt / span;
  L.y = a.y + ((int32_t)b.y - a.y) * dt / span;
}

static uint32_t signature(const Layer &L, const UiState &s, char *txt, size_t n) {
  uint32_t h = 2166136261u;
  txt[0] = 0;
  switch (L.type) {
    case L_TEXT: {
      resolve(L, s, txt, n);
      h = fnv(h, txt, strlen(txt));
      if (L.gl) { uint8_t g = glowLevel(L, s); h = fnv(h, &g, 1); }  // o pulso redesenha só a área do texto
      break;
    }
    case L_MASCOT: { uint8_t m = L.var == 8 ? autoMood(s) : L.var; h = fnv(h, &m, 1); break; }
    case L_PLANT: { const UiSprite *p = plantSprite(s.streak); h = fnv(h, &p, sizeof p); break; }
    case L_WEATHER: { int v = s.weatherOn && s.wx.ok ? s.wx.code * 2 + s.wx.day + 1 : 0; h = fnv(h, &v, sizeof v); break; }
    case L_BAR: {
      int mx, v = value(L, s, mx);
      mx = resolvedMax(L, s, mx);
      int fw = mx > 0 ? (int32_t)(v > mx ? mx : v) * L.w / mx : 0;
      h = fnv(h, &fw, sizeof fw);
      break;
    }
    case L_HAND: { int a = (int)(handAngle(L, s) * 1000); h = fnv(h, &a, sizeof a); break; }
    case L_ARC: {
      int mx, v = value(L, s, mx);
      mx = resolvedMax(L, s, mx);
      int q = mx > 0 ? (int32_t)(v > mx ? mx : v) * 720 / mx : 0;
      h = fnv(h, &q, sizeof q);
      break;
    }
    case L_SPRITE: if (sprNf(spr + L.str) > 1) { uint8_t f = sprFrame(L, s); h = fnv(h, &f, 1); } break;  // só animado muda
    case L_IMAGE:
      if (!strcmp(pool + L.str, "$live")) {
        uint32_t v = uiLiveImageVer ? uiLiveImageVer() : 0;
        h = fnv(h, &v, sizeof v);
      }
      break;
  }
  if (L.mot != 0xFF) {  // o sprite que anda muda de lugar (moveLayer já pôs a posição do instante)
    h = fnv(h, &L.x, sizeof L.x);
    h = fnv(h, &L.y, sizeof L.y);
  }
  return h | 1;  // nunca 0 (0 = invisível)
}

// Anel de espessura th e raio externo r, preenchido de 0 a f (fração) a partir do topo, no sentido
// horário, com pontas redondas; o resto em "track" (C_NONE = não desenha). Linha a linha em trechos
// (sem atan2 por pixel: o lado do ponto em relação ao raio final decide).
static void arcRing(int cx, int cy, int r, int th, float f, uint16_t c, int32_t track, const UiState &s) {
  if (th > r) th = r;
  int ri = r - th;
  float a = f * 2 * K_PI;
  int ex = (int)(sinf(a) * 1024), ey = (int)(-cosf(a) * 1024);
  auto inArc = [&](int dx, int dy) {
    if (f >= 1) return true;
    if (f <= 0) return false;
    long cr = (long)ex * dy - (long)ey * dx;  // < 0: antes do raio final
    if (f <= 0.5f) return (dx > 0 || (dx == 0 && dy < 0)) && cr < 0;
    return !(dx < 0 && cr >= 0);
  };
  for (int dy = -r; dy <= r; dy++) {
    int xo = (int)sqrtf((float)r * r - dy * dy + r), xi = abs(dy) < ri ? (int)sqrtf((float)ri * ri - dy * dy - ri) : -1;
    for (int side = 0; side < 2; side++) {
      int x0 = side ? (xi >= 0 ? xi + 1 : -xo) : -xo, x1 = side ? xo : (xi >= 0 ? -xi - 1 : -xo - 1);
      for (int x = x0; x <= x1;) {
        bool in = inArc(x, dy);
        int e = x;
        while (e + 1 <= x1 && inArc(e + 1, dy) == in) e++;
        if (in) G->drawFastHLine(cx + x, cy + dy, e - x + 1, c);
        else if (track != C_NONE) G->drawFastHLine(cx + x, cy + dy, e - x + 1, col(track, s));
        x = e + 1;
      }
    }
  }
  if (f > 0 && f < 1 && th > 3) {  // pontas redondas
    float rm = r - th / 2.0f;
    G->fillCircle(cx, cy - (int)rm, th / 2, c);
    G->fillCircle(cx + (int)(sinf(a) * rm), cy - (int)(cosf(a) * rm), th / 2, c);
  }
}

static void drawLayer(const Layer &L, const UiState &s, const char *txt) {
  uint16_t c1 = col(L.c1, s);
  switch (L.type) {
    case L_RECT:
      if (L.c1 != C_NONE) L.r ? G->fillRoundRect(L.x, L.y, L.w, L.h, L.r, c1) : G->fillRect(L.x, L.y, L.w, L.h, c1);
      if (L.c2 != C_NONE) G->drawRoundRect(L.x, L.y, L.w, L.h, L.r, col(L.c2, s));
      break;
    case L_CIRCLE:
      if (L.c1 != C_NONE) G->fillCircle(L.x, L.y, L.r, c1);
      if (L.c2 != C_NONE) G->drawCircle(L.x, L.y, L.r, col(L.c2, s));
      break;
    case L_LINE: thickLine(L.x, L.y, L.w, L.h, L.size, c1); break;
    case L_TEXT: {
      int w = runText(L, txt, 0, 0, false, 0, C_NONE);
      int x = L.align == A_CENTER ? L.x - w / 2 : L.align == A_RIGHT ? L.x - w : L.x;
      if (L.gl) {  // anéis de fora para dentro, cada um mais forte que o anterior
        static const int8_t D[8][2] PROGMEM = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
        int a = 96 + glowLevel(L, s) * 20;
        uint16_t gb = L.gb == 0xFFFF ? bgColor : L.gb;
        for (int r = L.gs; r >= 1; r--) {
          uint16_t gc = mix565(gb, L.gc, a * (L.gs - r + 1) / (L.gs + 1) / 2);
          if (L.font == F_GEO) runText(L, txt, x, L.y, true, gc, C_NONE, 2 * r);  // traço mais grosso: uma passada por anel
          else
            for (int k = 0; k < 8; k++)
              runText(L, txt, x + (int8_t)pgm_read_byte(&D[k][0]) * r, L.y + (int8_t)pgm_read_byte(&D[k][1]) * r, true, gc, C_NONE);
        }
      }
      runText(L, txt, x, L.y, true, c1, L.c2 == C_ACCENT ? s.accent : L.c2);
      break;
    }
    case L_SPRITE: {
      const uint8_t *p = spr + L.str, n = p[2], bits = sprBits(n), *pal = p + 4;
      uint8_t f = sprFrame(L, s);
      const uint8_t *q = p + (p[4 + n * 2 + f * 2] << 8 | p[5 + n * 2 + f * 2]), x0 = q[0], y0 = q[1], cw = q[2], ch = q[3];
      G->startWrite();
      for (int r = 0, i = 0; r < ch; r++)
        for (int c = 0; c < cw;) {
          uint8_t v = sprPixel(q + 4, bits, i), run = 1;
          while (c + run < cw && sprPixel(q + 4, bits, i + run) == v) run++;
          if (v) G->writeFillRect(L.x + (x0 + c) * L.size, L.y + (y0 + r) * L.size, run * L.size, L.size, pal[v * 2 - 2] << 8 | pal[v * 2 - 1]);
          c += run;
          i += run;
        }
      G->endWrite();
      break;
    }
    case L_MASCOT: mascot(L.x, L.y, L.size, L.var == 8 ? autoMood(s) : L.var); break;
    case L_PLANT: uiSprite(plantSprite(s.streak), L.x, L.y, L.size); break;
    case L_WEATHER:
      if (s.weatherOn && s.wx.ok) weatherIcon(L.x, L.y, L.size / 10.0f, s.wx.code, s.wx.day, L.c2 == C_NONE ? bgColor : col(L.c2, s));
      break;
    case L_BAR: {
      int mx, v = value(L, s, mx);
      mx = resolvedMax(L, s, mx);
      int fw = mx > 0 ? (int32_t)(v > mx ? mx : v) * L.w / mx : 0;
      if (L.c2 != C_NONE) G->fillRoundRect(L.x, L.y, L.w, L.h, L.r, col(L.c2, s));
      if (fw > 0) G->fillRoundRect(L.x, L.y, fw < 2 * L.r ? 2 * L.r : fw, L.h, L.r, c1);
      break;
    }
    case L_HAND: {
      float a = handAngle(L, s), sa = sinf(a), ca = cosf(a);
      thickLine(L.x - sa * L.h, L.y + ca * L.h, L.x + sa * L.w, L.y - ca * L.w, L.size, c1);
      break;
    }
    case L_ARC: {
      int mx, v = value(L, s, mx);
      mx = resolvedMax(L, s, mx);
      float frac = mx > 0 ? (float)(v > mx ? mx : v) / mx : 0.0f;
      arcRing(L.x, L.y, L.r, L.size, frac, c1, L.c2, s);
      break;
    }
    case L_TICKS:
      for (int i = 0; i < L.mx; i++) {
        float a = i * 2 * K_PI / L.mx, sa = sinf(a), ca = cosf(a);
        thickLine(L.x + sa * (L.r - L.w), L.y - ca * (L.r - L.w), L.x + sa * L.r, L.y - ca * L.r, L.size, c1);
      }
      break;
    case L_IMAGE:
      if (!uiDrawImage || !uiDrawImage(pool + L.str, L.x, L.y)) G->fillRect(L.x, L.y, L.w, L.h, uiRgb(70, 70, 76));
      break;
  }
}

// ---------- áreas sujas ----------
static bool overlap(const Box &a, const Box &b, int gap = 0) {
  return a.w > 0 && b.w > 0 && a.x < b.x + b.w + gap && b.x < a.x + a.w + gap && a.y < b.y + b.h + gap && b.y < a.y + a.h + gap;
}
static Box unite(const Box &a, const Box &b) {
  int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
  int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w, y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
  return {(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}
// Áreas sujas de um quadro incremental. Com 6, um pacote com muitas camadas mudando juntas (o koi: peixes, ondas,
// brilhos) juntava o excesso na primeira área, que crescia até quase a tela inteira: o quadro custava um desenho
// completo ou mais (436 ms no relógio, com o laço a 100 ms). 12 áreas (96 B de pilha) e, cheia, a nova área vai para
// a que menos cresce com ela.
static const int MAX_DIRTY = 12;
static int32_t boxArea(const Box &b) { return (int32_t)b.w * b.h; }
static void addDirty(Box *d, int &n, Box b) {
  if (b.w <= 0 || b.h <= 0) return;
  for (int i = 0; i < n; i++)
    if (overlap(d[i], b, 4)) {  // junta áreas que se tocam
      d[i] = unite(d[i], b);
      return;
    }
  if (n < MAX_DIRTY) {
    d[n++] = b;
    return;
  }
  int best = 0;
  int32_t menor = INT32_MAX;
  for (int i = 0; i < n; i++) {
    int32_t cresce = boxArea(unite(d[i], b)) - boxArea(d[i]);
    if (cresce < menor) {
      menor = cresce;
      best = i;
    }
  }
  d[best] = unite(d[best], b);
}

void facePackRender(const UiState &s, bool full) {
  if (!lay) {
    if (full) textC(120, 112, 2, MUTED, tr("Pacote ausente", "Face missing", "Esfera ausente"));
    return;
  }
  char txt[48];
  Box dirty[MAX_DIRTY];
  int nd = 0;
  for (int i = 0; i < nLay; i++) {
    Layer &L = lay[i];
    if (L.mot != 0xFF) moveLayer(L, s);  // posição do instante, usada abaixo e no desenho das faixas
    bool vis = cond(L.when, s, L.type == L_SPRITE);
    uint32_t sig = vis ? signature(L, s, txt, sizeof txt) : 0;
    if (!full && sig == L.sig) continue;
    Box nb = vis ? measure(L, s, txt) : Box{0, 0, 0, 0};
    if (!full) {
      addDirty(dirty, nd, {L.bx, L.by, L.bw, L.bh});
      addDirty(dirty, nd, nb);
    }
    L.sig = sig;
    L.bx = nb.x;
    L.by = nb.y;
    L.bw = nb.w;
    L.bh = nb.h;
  }
  // texto "overlay" só mistura a borda com o que já está numa faixa fora da tela: com ele, o desenho completo
  // também vai em faixas (direto na tela a borda ficaria binária e diferente do incremental)
  bool strips = false;
  for (int i = 0; i < nLay && !strips; i++) strips = lay[i].ov && lay[i].sig;
  if (full && strips) addDirty(dirty, nd, {0, 0, 240, 240});
  else if (full) {
    G->fillScreen(bgColor);
    for (int i = 0; i < nLay; i++)
      if (lay[i].sig) {
        if (lay[i].type == L_TEXT) resolve(lay[i], s, txt, sizeof txt);
        drawLayer(lay[i], s, txt);
      }
    return;
  }
  // cada área suja é desenhada fora da tela e vai pronta para ela (o ponteiro de segundos não pisca);
  // sem memória para a faixa, desenha direto com recorte, como antes
  struct Area { Box d; const UiState *s; char *txt; } area = {{0, 0, 0, 0}, &s, txt};
  auto paint = [](void *p) {
    Area &a = *(Area *)p;
    int rx0 = a.d.x > uiClip.x0 ? a.d.x : uiClip.x0;
    int ry0 = a.d.y > uiClip.y0 ? a.d.y : uiClip.y0;
    int rx1 = a.d.x + a.d.w < uiClip.x1 ? a.d.x + a.d.w : uiClip.x1;
    int ry1 = a.d.y + a.d.h < uiClip.y1 ? a.d.y + a.d.h : uiClip.y1;
    int start = 0;
    if (rx0 < rx1 && ry0 < ry1) {
      for (int i = (int)nLay - 1; i >= 0; i--) {
        const Layer &L = lay[i];
        if (L.sig && L.type == L_RECT && L.r == 0 && L.c1 != C_NONE &&
            L.x <= rx0 && L.y <= ry0 && L.x + L.w >= rx1 && L.y + L.h >= ry1) {
          start = i;
          break;
        }
      }
    }
    if (start == 0) G->fillRect(a.d.x, a.d.y, a.d.w, a.d.h, bgColor);
    Box cb = {uiClip.x0, uiClip.y0, (int16_t)(uiClip.x1 - uiClip.x0), (int16_t)(uiClip.y1 - uiClip.y0)};
    for (int i = start; i < nLay; i++) {
      const Layer &L = lay[i];
      Box lb = {L.bx, L.by, L.bw, L.bh};
      // a camada precisa tocar a área (que acabou de ser limpa) e a faixa que está sendo desenhada (uiClip): uma camada
      // fora da faixa não pinta nada nela e só gastava CPU
      if (!L.sig || !overlap(lb, a.d) || !overlap(lb, cb)) continue;
      if (L.type == L_TEXT) resolve(L, *a.s, a.txt, 48);
      drawLayer(L, *a.s, a.txt);
    }
  };
  for (int k = 0; k < nd; k++) {
    area.d = dirty[k];
    Box d = area.d;
    if (uiOffscreen(d.x, d.y, d.w, d.h, paint, &area)) continue;
    uiClipBegin(d.x, d.y, d.x + d.w, d.y + d.h);
    paint(&area);
    uiClipEnd();
  }
}

// ---------- cache binário pré-compilado (.fpk) ----------
// Cabeçalho + Layer[] (bx/by/bw/bh/sig zerados) + pool + spr + motPool + xref, protegido por CRC32.
struct FpkHead {
  uint32_t magic;      // "FPK1"
  uint16_t ver;        // 2 (v1.28: XRef com op/num, XREF_MAX=12)
  uint16_t layerSize;  // sizeof(Layer)
  uint16_t motSize;    // sizeof(Motion)
  uint16_t xrefSize;   // sizeof(XRef)
  uint32_t srcSize;    // tamanho do .json original (invalidação automática)
  uint32_t crc;        // CRC32 do cabeçalho (com crc=0) + corpo
  uint16_t bgColor;
  uint16_t poolUsed;
  uint16_t sprUsed;
  uint16_t sprRaw;
  uint8_t nLay, nMot, nXref, pad;
  char id[sizeof pkId];
  char name[sizeof pkName];
  char desc[sizeof pkDesc];
  char author[sizeof pkAuthor];
};
static const uint32_t FPK_MAGIC = 0x314B5046u;  // "FPK1"
static const uint16_t FPK_VER = 2;

static uint32_t fpkCrcUpdate(uint32_t crc, const void *data, size_t n) {
  static const uint32_t T[16] PROGMEM = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
    0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
    0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
  };
  const uint8_t *p = (const uint8_t *)data;
  for (size_t i = 0; i < n; i++) {
    crc ^= p[i];
    crc = (crc >> 4) ^ pgm_read_dword(&T[crc & 0x0Fu]);
    crc = (crc >> 4) ^ pgm_read_dword(&T[crc & 0x0Fu]);
  }
  return crc;
}

static uint8_t countMotionSlots() {
  if (!motPool || !lay) return 0;
  uint8_t mc = 0;
  for (uint8_t i = 0; i < nLay; i++)
    if (lay[i].mot != 0xFF && lay[i].mot + 1 > mc) mc = (uint8_t)(lay[i].mot + 1);
  return mc;
}

bool facePackSaveBin(size_t (*writeFn)(const void *, size_t, void *), void *ctx, uint32_t srcSize) {
  if (!lay || !writeFn) return false;
  uint8_t nMot = countMotionSlots();
  if (nMot > MAX_MOTION) return false;
  FpkHead h;
  memset(&h, 0, sizeof h);
  h.magic = FPK_MAGIC;
  h.ver = FPK_VER;
  h.layerSize = sizeof(Layer);
  h.motSize = sizeof(Motion);
  h.xrefSize = sizeof(XRef);
  h.srcSize = srcSize;
  h.bgColor = bgColor;
  h.poolUsed = poolUsed;
  h.sprUsed = sprUsed;
  h.sprRaw = sprRaw;
  h.nLay = nLay;
  h.nMot = nMot;
  h.nXref = nXref;
  memcpy(h.id, pkId, sizeof pkId);
  memcpy(h.name, pkName, sizeof pkName);
  memcpy(h.desc, pkDesc, sizeof pkDesc);
  memcpy(h.author, pkAuthor, sizeof pkAuthor);

  uint32_t crc = fpkCrcUpdate(0xFFFFFFFFu, &h, sizeof h);
  for (uint8_t i = 0; i < nLay; i++) {
    Layer copy = lay[i];
    copy.bx = copy.by = copy.bw = copy.bh = 0;
    copy.sig = 0;
    crc = fpkCrcUpdate(crc, &copy, sizeof copy);
  }
  if (poolUsed && pool) crc = fpkCrcUpdate(crc, pool, poolUsed);
  if (sprUsed && spr) crc = fpkCrcUpdate(crc, spr, sprUsed);
  if (nMot && motPool) crc = fpkCrcUpdate(crc, motPool, (size_t)nMot * sizeof(Motion));
  if (nXref && xref) crc = fpkCrcUpdate(crc, xref, (size_t)nXref * sizeof(XRef));
  h.crc = ~crc;

  if (writeFn(&h, sizeof h, ctx) != sizeof h) return false;
  for (uint8_t i = 0; i < nLay; i++) {
    Layer copy = lay[i];
    copy.bx = copy.by = copy.bw = copy.bh = 0;
    copy.sig = 0;
    if (writeFn(&copy, sizeof copy, ctx) != sizeof copy) return false;
  }
  if (poolUsed && pool && writeFn(pool, poolUsed, ctx) != poolUsed) return false;
  if (sprUsed && spr && writeFn(spr, sprUsed, ctx) != sprUsed) return false;
  if (nMot && motPool) {
    size_t mb = (size_t)nMot * sizeof(Motion);
    if (writeFn(motPool, mb, ctx) != mb) return false;
  }
  if (nXref && xref) {
    size_t xb = (size_t)nXref * sizeof(XRef);
    if (writeFn(xref, xb, ctx) != xb) return false;
  }
  return true;
}

bool facePackLoadBin(size_t (*readFn)(void *, size_t, void *), void *ctx, uint32_t wantSrcSize) {
  if (!readFn) return false;
  FpkHead h;
  if (readFn(&h, sizeof h, ctx) != sizeof h) return false;
  if (h.magic != FPK_MAGIC || h.ver != FPK_VER || h.layerSize != sizeof(Layer) ||
      h.motSize != sizeof(Motion) || h.xrefSize != sizeof(XRef) ||
      h.srcSize != wantSrcSize || h.nLay == 0 || h.nLay > MAX_LAYERS ||
      h.nMot > MAX_MOTION || h.nXref > XREF_MAX ||
      h.poolUsed > MAX_POOL || h.sprUsed > MAX_SPR_BYTES) return false;
  facePackUnload();
  size_t layBytes = (size_t)h.nLay * sizeof(Layer);
  lay = (Layer *)malloc(layBytes);
  if (!lay) return false;
  if (h.poolUsed && !(pool = (char *)malloc(h.poolUsed))) { facePackUnload(); return false; }
  if (h.sprUsed && !(spr = (uint8_t *)malloc(h.sprUsed))) { facePackUnload(); return false; }
  if (h.nMot && !(motPool = (Motion *)malloc((size_t)h.nMot * sizeof(Motion)))) { facePackUnload(); return false; }
  if (h.nXref && !(xref = (XRef *)malloc((size_t)h.nXref * sizeof(XRef)))) { facePackUnload(); return false; }

  if (readFn(lay, layBytes, ctx) != layBytes) { facePackUnload(); return false; }
  if (h.poolUsed && readFn(pool, h.poolUsed, ctx) != h.poolUsed) { facePackUnload(); return false; }
  if (h.sprUsed && readFn(spr, h.sprUsed, ctx) != h.sprUsed) { facePackUnload(); return false; }
  if (h.nMot) {
    size_t mb = (size_t)h.nMot * sizeof(Motion);
    if (readFn(motPool, mb, ctx) != mb) { facePackUnload(); return false; }
  }
  if (h.nXref) {
    size_t xb = (size_t)h.nXref * sizeof(XRef);
    if (readFn(xref, xb, ctx) != xb) { facePackUnload(); return false; }
  }
  uint32_t wantCrc = h.crc;
  h.crc = 0;
  uint32_t crc = fpkCrcUpdate(0xFFFFFFFFu, &h, sizeof h);
  crc = fpkCrcUpdate(crc, lay, layBytes);
  if (h.poolUsed) crc = fpkCrcUpdate(crc, pool, h.poolUsed);
  if (h.sprUsed) crc = fpkCrcUpdate(crc, spr, h.sprUsed);
  if (h.nMot) crc = fpkCrcUpdate(crc, motPool, (size_t)h.nMot * sizeof(Motion));
  if (h.nXref) crc = fpkCrcUpdate(crc, xref, (size_t)h.nXref * sizeof(XRef));
  if (~crc != wantCrc) { facePackUnload(); return false; }
  for (uint8_t i = 0; i < h.nLay; i++) {
    if (lay[i].mot != 0xFF && lay[i].mot >= h.nMot) { facePackUnload(); return false; }
  }

  bgColor = h.bgColor;
  poolUsed = poolCap = h.poolUsed;
  sprUsed = h.sprUsed;
  sprRaw = h.sprRaw;
  nLay = h.nLay;
  nXref = h.nXref;
  memcpy(pkId, h.id, sizeof pkId);
  pkId[sizeof pkId - 1] = 0;
  memcpy(pkName, h.name, sizeof pkName);
  pkName[sizeof pkName - 1] = 0;
  memcpy(pkDesc, h.desc, sizeof pkDesc);
  pkDesc[sizeof pkDesc - 1] = 0;
  memcpy(pkAuthor, h.author, sizeof pkAuthor);
  pkAuthor[sizeof pkAuthor - 1] = 0;
  return true;
}

#ifdef ESP8266
static size_t fpkFileWrite(const void *p, size_t n, void *ctx) {
  return ((File *)ctx)->write((const uint8_t *)p, n);
}
static size_t fpkFileRead(void *p, size_t n, void *ctx) {
  return ((File *)ctx)->read((uint8_t *)p, n);
}
bool facePackSaveBinFile(File &f, uint32_t srcSize) { return facePackSaveBin(fpkFileWrite, &f, srcSize); }
bool facePackLoadBinFile(File &f, uint32_t wantSrcSize) { return facePackLoadBin(fpkFileRead, &f, wantSrcSize); }
#endif
