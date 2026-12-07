// Rotação automática de mostradores e tempos por item (/rotation.txt e /rotime.txt).
#include "../app.h"
#include "../rodizio.h"

// Lista "t:1,p:bento,..." (embutido pelo número, pacote pelo id) em /rotation.txt; a cada cfg.rotMin
// minutos, com o relógio parado (sem Pomodoro nem prévia), passa para o próximo. A troca não grava na
// EEPROM (seria uma gravação a cada troca): vale o que estiver salvo ao reiniciar.
String rotList;
String rotTimes;

// Troca do rodízio: a espera é o tempo DECORRIDO desde a última troca (não um prazo em millis(), que parece "no futuro"
// depois de 24,8 dias sem trocar, por exemplo se o rodízio for ligado só depois disso). Sem troca ainda, a primeira vale já.
static uint32_t rotAt = 0;
static bool rotArmed = false;

bool telaLivre(bool comAlbum) {
  uint32_t now = millis();
  return phase == IDLE && !previewActive() && (comAlbum || !inAlbum) && !vcomTestUntil && !colorTestRequested && !colorTestUntil &&
         !(bootHoldUntil && (int32_t)(now - bootHoldUntil) < 0) && !(alertUntil && (int32_t)(now - alertUntil) < 0) &&
         !recoveryMode && !portalMode && !screenDark();
}

static uint32_t rotDadosAgora;

static bool rotTemCampo(const char *campo) { return appDataGet(campo, rotDadosAgora) != nullptr; }

static bool rotPularPacote(const char *id) {
  char path[40];
  snprintf(path, sizeof path, "/faces/%s.txt", id);
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  f.setTimeout(0);
  char linha[104];
  for (int i = 0; i < 3; i++) {
    if (!f.available()) { f.close(); return false; }
    size_t n = f.readBytesUntil('\n', linha, sizeof linha - 1);
    if (n == sizeof linha - 1) { f.close(); return false; }
  }
  if (!f.available()) { f.close(); return false; }
  size_t n = f.readBytesUntil('\n', linha, sizeof linha - 1);
  f.close();
  if (n && linha[n - 1] == '\r') n--;
  linha[n] = 0;
  rotDadosAgora = millis();
  return rodPularMiniapp(linha, rotTemCampo);
}

// chave do mostrador que está na tela, no formato da lista: "t:N" ou "p:id"
static void rotChave(char *out, size_t n) {
  if (cfg.theme == THEME_PACK) snprintf(out, n, "p:%s", cfg.facePkg);
  else snprintf(out, n, "t:%u", (unsigned)cfg.theme);
}

// Quanto o mostrador que está na tela fica (ms): o tempo dele em /rotime.txt (só vale para item que está na lista) ou o
// "Trocar de mostrador". Cacheado por (theme, facePkg, rotMin) e invalidado em rotSet/rotTimesSet/rotTimesLoad: mudar
// qualquer um deles vale na hora, sem varrer rotList e rotTimes em toda volta do loop().
static uint32_t rotCacheMs = 0;
static uint8_t rotCacheTheme = 255, rotCacheMin = 0;
static char rotCachePkg[24] = "";
static bool rotCacheOk = false;

static uint32_t rotEspera() {
  if (rotCacheOk && rotCacheTheme == cfg.theme && rotCacheMin == cfg.rotMin &&
      (cfg.theme != THEME_PACK || !strcmp(rotCachePkg, cfg.facePkg)))
    return rotCacheMs;
  char cur[32];
  rotChave(cur, sizeof cur);
  uint16_t padrao = (uint16_t)cfg.rotMin * 60;
  rotCacheMs = (uint32_t)(rodNaLista(rotList.c_str(), cur) ? rodSegundos(rotTimes.c_str(), cur, padrao) : padrao) * 1000UL;
  rotCacheTheme = cfg.theme;
  rotCacheMin = cfg.rotMin;
  if (cfg.theme == THEME_PACK) strlcpy(rotCachePkg, cfg.facePkg, sizeof rotCachePkg);
  else rotCachePkg[0] = 0;
  rotCacheOk = true;
  return rotCacheMs;
}

// recomeça a contagem agora (a espera vem de rotEspera())
static void rotRecomecar() {
  rotAt = millis();
  rotArmed = true;
}

void rotSet(const String &v) {
  String s;
  s.reserve(min((size_t)300, v.length()) + 1);
  for (char c : v)  // só o formato da lista: nada de aspas ou barras no JSON do estado
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ':' || c == ',' || c == '-' || c == '_') s += c;
  if (s.length() > 300) {  // corta na última vírgula até o 300º; sem vírgula (lastIndexOf = -1, que o substring lê como "tudo") a lista é inválida
    int cut = s.lastIndexOf(',', 300);
    s = cut > 0 ? s.substring(0, cut) : String();
  }
  rotCacheOk = false;
  rotRecomecar();
  if (s == rotList) return;
  rotList = s;
  if (!fsOk) return;
  if (!s.length()) LittleFS.remove("/rotation.txt");
  else fsWriteAtomic("/rotation.txt", s.c_str(), s.length());
}

void rotLoop() {
  if (!cfg.rotMin || !rotList.length() || !telaLivre()) return;
  if (rotArmed && (uint32_t)(millis() - rotAt) < rotEspera()) return;
  char cur[32], anterior[32], primeiro[32] = "";
  rotChave(cur, sizeof cur);
  static char rotParou[32] = "";
  strlcpy(anterior, rotParou[0] ? rotParou : cur, sizeof anterior);
  int cargas = 0;
  for (int tries = 0; tries < 32; tries++) {
    char item[32];
    if (!rodProximo(rotList.c_str(), anterior, item, sizeof item)) break;
    if (!primeiro[0]) strlcpy(primeiro, item, sizeof primeiro);
    else if (!strcmp(item, primeiro)) break;
    strlcpy(anterior, item, sizeof anterior);
    if (!strcmp(item, cur)) {
      rotParou[0] = 0;
      rotRecomecar();
      return;
    }
    if (!strncmp(item, "t:", 2)) {
      int t = atoi(item + 2);
      if (t < 0 || t >= THEME_COUNT) continue;
      cfg.theme = t;
      facePackUnload();
    } else if (!strncmp(item, "p:", 2)) {
      const char *id = item + 2;
      if (rotPularPacote(id)) continue;
      cargas++;
      if (!loadPack(id)) {
        strlcpy(rotParou, item, sizeof rotParou);
        if (cargas >= 2) { rotAt = millis() - (rotEspera() - 2000); rotArmed = true; return; }  // tenta de novo em ~2 s
        continue;
      }
      cfg.theme = THEME_PACK;
      strlcpy(cfg.facePkg, id, sizeof cfg.facePkg);
    } else continue;
    rotParou[0] = 0;
    rotRecomecar();
    uiInvalidateSlide();
    return;
  }
  rotParou[0] = 0;
  rotRecomecar();
}

void rotTimesSet(const String &v) {
  char limpo[301];
  rodLimparTempos(v.c_str(), limpo, sizeof limpo);
  rotCacheOk = false;
  rotRecomecar();
  if (rotTimes == limpo) return;
  rotTimes = limpo;
  if (!fsOk) return;
  if (!rotTimes.length()) LittleFS.remove("/rotime.txt");
  else fsWriteAtomic("/rotime.txt", rotTimes.c_str(), rotTimes.length());
}

// Só no início: lê o /rotime.txt sem regravá-lo (o rotTimesSet grava) e sem rearmar a contagem.
void rotTimesLoad() {
  File f = fsOk ? LittleFS.open("/rotime.txt", "r") : File();
  if (!f) return;
  f.setTimeout(0);
  char buf[301], limpo[301];
  size_t n = f.readBytes(buf, sizeof buf - 1);
  f.close();
  buf[n] = 0;
  rodLimparTempos(buf, limpo, sizeof limpo);
  rotTimes = limpo;
  rotCacheOk = false;
}
