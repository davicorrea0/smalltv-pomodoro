// Mostrador Tomatinho: companheiro animado em estilo QTrobot + cálice vivo em 2 tons.
// Desenhado 100 por cento em código (Flash PROGMEM + RGB565), sem ocupar o LittleFS.
// Registrado no fim de faces_list.h; reage aos dados do PC (pc_st / pc_tit / pc_pct), Pomodoro e clima.
#include "ui_kit.h"

namespace {

enum TomMood : uint8_t {
  TM_VIVO = 0,
  TM_FOCO,
  TM_BRONCA,
  TM_MUSICA,
  TM_IA,
  TM_FESTA,
  TM_QUENTE,
  TM_DORMINDO,
  TM_CALL,
  TM_PAUSA,
  TM_ALERTA,
  TM_CHUVA,
  TM_FRIO,
  TM_AMOR,
  TM_AGUA,
  TM_BUILD,
  TM_OCULOS,
  TM_SONO,
  TM_DUVIDA,
  TM_SURPRESA,
  TM_BUSCA,
  TM_ALONGA,
  TM_PRONTO_IA,
  TM_TROFEU,
  TM_PISCADA,
  TM_TRISTE,
  TM_COUNT
};

// Especificação estática de cada humor em Flash PROGMEM (0 B de RAM).
struct MoodSpec {
  uint16_t bg;
  uint16_t barCol;
  uint8_t cheekMix;   // 0 = sem bochecha; 1..100 = intensidade do coral sobre o fundo
  uint8_t eyeType;    // 0 = cápsula QT, 1 = arco para cima, 2 = arco para baixo
  uint8_t blinkT0;    // início da piscada em % do ciclo (0 = sem piscada)
  uint8_t blinkDur;   // duração da piscada em % do ciclo
  uint8_t blinkMin;   // abertura mínima em %
  int8_t eyeDy;       // deslocamento vertical do olho em relação a fy
  uint8_t eyeW;       // largura do olho (px)
  uint8_t eyeH2;      // altura do olho (ou do arco) em meios-pixels
  uint8_t eyeCut;     // recorte superior em % (0..100)
  int8_t eyeTilt2;    // inclinação do recorte esquerdo em meios-pixels (direito = -eyeTilt2)
  uint8_t eyeLw10;    // espessura do arco do olho em décimos de px
  int8_t browLyE;     // y esquerdo da sobrancelha esquerda - fy
  int8_t browLyD;     // y direito da sobrancelha esquerda - fy
  int8_t browRyE;     // y esquerdo da sobrancelha direita - fy
  int8_t browRyD;     // y direito da sobrancelha direita - fy
  uint8_t browW;      // largura da sobrancelha (px)
  int8_t browLArc10;  // curvatura da sobrancelha esquerda em décimos de px
  int8_t browRArc10;  // curvatura da sobrancelha direita em décimos de px
  uint8_t browLw10;   // espessura da sobrancelha em décimos de px
  int8_t elevExt;     // elevação base das pétalas externas
  int8_t elevInt;     // elevação base das pétalas internas
  int8_t spread;      // abertura base do cálice
  int8_t cauleDy;     // deslocamento vertical base da ponta do caule
};

static const MoodSpec MOOD_SPEC[TM_COUNT] PROGMEM = {
  // TM_VIVO
  {uiRgb(218, 22, 30), uiRgb(255, 232, 232), 28, 0, 46, 14, 14, 0, 30, 72, 0, 0, 0, -30, -30, -30, -30, 22, -35, -35, 65, 0, 0, 0, 0},
  // TM_FOCO
  {uiRgb(204, 18, 28), uiRgb(255, 224, 150), 0, 0, 56, 12, 16, 0, 30, 72, 22, 0, 0, -23, -22, -22, -23, 24, 0, 0, 65, -6, -4, -5, 0},
  // TM_BRONCA
  {uiRgb(176, 12, 22), uiRgb(255, 148, 156), 0, 0, 0, 0, 0, 2, 30, 72, 18, 13, 0, -26, -17, -17, -26, 26, 0, 0, 68, -18, -11, -4, 0},
  // TM_MUSICA (alterna cápsula <-> arco no ciclo)
  {uiRgb(214, 20, 38), uiRgb(95, 240, 224), 42, 0, 0, 0, 0, 0, 30, 72, 0, 0, 65, -32, -32, -32, -32, 22, -50, -50, 65, 0, 0, 0, 0},
  // TM_IA (sobrancelha direita erguida até iaAha)
  {uiRgb(212, 24, 30), uiRgb(255, 214, 68), 0, 0, 42, 8, 18, 0, 30, 72, 0, 0, 0, -26, -25, -31, -33, 22, 0, -60, 65, 0, 0, 0, 0},
  // TM_FESTA
  {uiRgb(228, 24, 36), uiRgb(150, 242, 130), 42, 1, 0, 0, 0, 2, 30, 28, 0, 0, 70, -30, -30, -30, -30, 24, -65, -65, 68, -3, 0, 4, 0},
  // TM_QUENTE
  {uiRgb(216, 32, 24), uiRgb(128, 232, 255), 0, 0, 0, 0, 0, 2, 30, 68, 30, -9, 0, -19, -26, -26, -19, 24, 0, 0, 65, 17, 14, -9, 4},
  // TM_DORMINDO
  {uiRgb(36, 16, 26), uiRgb(124, 156, 214), 0, 2, 0, 0, 0, 2, 28, 23, 0, 0, 58, -22, -22, -22, -22, 22, -25, -25, 60, 17, 23, -7, 5},
  // TM_CALL
  {uiRgb(200, 20, 40), uiRgb(92, 240, 136), 28, 0, 60, 12, 16, 0, 30, 72, 0, 0, 0, -30, -30, -30, -30, 22, -40, -40, 65, -4, -2, 0, 0},
  // TM_PAUSA
  {uiRgb(206, 32, 38), uiRgb(255, 224, 178), 34, 1, 0, 0, 0, 3, 28, 21, 0, 0, 58, -29, -29, -29, -29, 22, -40, -40, 62, 3, 2, 0, 0},
  // TM_ALERTA
  {uiRgb(210, 14, 22), uiRgb(255, 214, 68), 0, 0, 0, 0, 0, 0, 33, 78, 0, 0, 0, -36, -36, -36, -36, 23, -55, -55, 65, -17, -11, 6, 0},
  // TM_CHUVA
  {uiRgb(210, 22, 36), uiRgb(116, 200, 255), 32, 0, 50, 12, 16, 0, 30, 72, 0, 0, 0, -31, -31, -31, -31, 22, -42, -42, 65, -2, 0, 4, 0},
  // TM_FRIO
  {uiRgb(186, 26, 54), uiRgb(148, 210, 255), 34, 0, 0, 0, 0, 1, 29, 68, 22, -7, 0, -21, -26, -26, -21, 22, 0, 0, 62, 10, 10, -10, 0},
  // TM_AMOR
  {uiRgb(222, 28, 56), uiRgb(255, 174, 202), 52, 1, 0, 0, 0, 2, 29, 28, 0, 0, 68, -31, -31, -31, -31, 23, -60, -60, 65, -6, -3, 4, 0},
  // TM_AGUA
  {uiRgb(210, 26, 40), uiRgb(108, 224, 255), 34, 0, 52, 12, 15, 0, 30, 72, 0, 0, 0, -31, -31, -31, -31, 22, -40, -40, 65, -4, -2, 2, 0},
  // TM_BUILD
  {uiRgb(196, 18, 30), uiRgb(255, 198, 72), 0, 0, 64, 10, 16, 0, 30, 72, 18, 4, 0, -25, -21, -21, -25, 24, 0, 0, 66, -8, -5, -3, 0},
  // TM_OCULOS
  {uiRgb(220, 22, 26), uiRgb(255, 220, 96), 0, 0, 0, 0, 0, 0, 28, 64, 10, 0, 0, -26, -26, -29, -33, 24, 0, -45, 66, -4, -2, 4, 0},
  // TM_SONO
  {uiRgb(146, 18, 38), uiRgb(176, 164, 242), 22, 0, 24, 20, 18, 2, 30, 66, 44, -8, 0, -18, -24, -24, -18, 23, 0, 0, 62, 11, 10, -6, 3},
  // TM_DUVIDA
  {uiRgb(192, 20, 44), uiRgb(255, 218, 118), 0, 0, 58, 10, 16, 0, 30, 72, 28, 0, 0, -22, -20, -32, -36, 23, 0, -55, 65, -2, 2, 2, 0},
  // TM_SURPRESA
  {uiRgb(228, 22, 42), uiRgb(255, 232, 108), 48, 0, 0, 0, 0, -1, 34, 82, 0, 0, 0, -35, -35, -35, -35, 24, -60, -60, 65, -15, -9, 12, -3},
  // TM_BUSCA
  {uiRgb(206, 20, 36), uiRgb(128, 224, 255), 0, 0, 48, 10, 16, 0, 30, 72, 12, 0, 0, -28, -26, -28, -31, 23, -20, -40, 64, -3, -1, 1, 0},
  // TM_ALONGA
  {uiRgb(216, 24, 34), uiRgb(116, 242, 162), 38, 1, 0, 0, 0, 2, 30, 26, 0, 0, 68, -31, -31, -31, -31, 23, -55, -55, 66, -10, -6, 6, -2},
  // TM_PRONTO_IA
  {uiRgb(220, 24, 34), uiRgb(255, 220, 82), 36, 0, 55, 10, 16, 0, 31, 74, 0, 0, 0, -32, -32, -32, -32, 23, -48, -48, 65, -7, -4, 5, -1},
  // TM_TROFEU
  {uiRgb(224, 22, 32), uiRgb(255, 220, 78), 42, 1, 0, 0, 0, 2, 30, 27, 0, 0, 68, -32, -32, -32, -32, 24, -55, -55, 66, -8, -4, 6, -1},
  // TM_PISCADA
  {uiRgb(220, 22, 34), uiRgb(255, 226, 118), 44, 0, 0, 0, 0, 0, 30, 72, 0, 0, 0, -31, -31, -27, -29, 23, -45, -55, 65, -5, -2, 4, 0},
  // TM_TRISTE
  {uiRgb(168, 18, 36), uiRgb(136, 198, 255), 18, 0, 40, 16, 18, 2, 30, 70, 20, -11, 0, -18, -27, -27, -18, 24, 0, 0, 62, 14, 12, -8, 4},
};

// Retângulos sujos sem sobreposição por humor (w == 0 encerra a lista).
struct DirtyBox { uint8_t x, y, w, h; };

static const DirtyBox MOOD_DIRTY[TM_COUNT][4] PROGMEM = {
  // TM_VIVO
  {{12, 0, 216, 78}, {44, 86, 152, 106}, {0, 0, 0, 0}, {0, 0, 0, 0}},
  // TM_FOCO
  {{12, 0, 216, 78}, {44, 86, 152, 106}, {0, 0, 0, 0}, {0, 0, 0, 0}},
  // TM_BRONCA
  {{8, 0, 224, 84}, {44, 90, 152, 102}, {0, 0, 0, 0}, {0, 0, 0, 0}},
  // TM_MUSICA
  {{18, 0, 204, 88}, {0, 88, 18, 90}, {44, 88, 152, 102}, {222, 88, 18, 90}},
  // TM_IA
  {{12, 0, 216, 84}, {44, 86, 152, 106}, {0, 0, 0, 0}, {0, 0, 0, 0}},
  // TM_FESTA
  {{12, 0, 216, 88}, {30, 166, 18, 32}, {48, 88, 144, 100}, {192, 164, 22, 32}},
  // TM_QUENTE
  {{12, 0, 216, 78}, {28, 78, 24, 34}, {52, 94, 136, 96}, {192, 78, 26, 50}},
  // TM_DORMINDO
  {{12, 0, 216, 86}, {44, 98, 146, 92}, {176, 86, 20, 12}, {0, 0, 0, 0}},
  // TM_CALL
  {{12, 0, 216, 78}, {0, 86, 48, 88}, {48, 86, 148, 106}, {0, 0, 0, 0}},
  // TM_PAUSA
  {{12, 0, 216, 78}, {44, 88, 140, 102}, {184, 126, 26, 40}, {0, 0, 0, 0}},
  // TM_ALERTA
  {{12, 0, 216, 78}, {44, 82, 144, 110}, {188, 78, 22, 16}, {0, 0, 0, 0}},
  // TM_CHUVA
  {{14, 0, 212, 78}, {14, 78, 34, 122}, {48, 86, 142, 106}, {190, 78, 36, 122}},
  // TM_FRIO
  {{12, 0, 216, 78}, {20, 78, 20, 80}, {42, 86, 156, 124}, {202, 78, 20, 80}},
  // TM_AMOR
  {{12, 0, 216, 78}, {18, 78, 30, 30}, {48, 84, 144, 108}, {192, 78, 30, 30}},
  // TM_AGUA
  {{12, 0, 216, 78}, {44, 86, 146, 108}, {190, 134, 34, 66}, {0, 0, 0, 0}},
  // TM_BUILD
  {{12, 0, 216, 78}, {12, 102, 28, 76}, {44, 86, 152, 106}, {0, 0, 0, 0}},
  // TM_OCULOS
  {{12, 0, 216, 78}, {34, 86, 172, 108}, {0, 0, 0, 0}, {0, 0, 0, 0}},
  // TM_SONO
  {{12, 0, 216, 80}, {44, 88, 152, 108}, {0, 0, 0, 0}, {0, 0, 0, 0}},
  // TM_DUVIDA
  {{12, 0, 216, 80}, {44, 86, 148, 106}, {194, 86, 32, 46}, {0, 0, 0, 0}},
  // TM_SURPRESA
  {{8, 0, 224, 78}, {16, 86, 28, 86}, {46, 84, 148, 110}, {196, 86, 28, 86}},
  // TM_BUSCA
  {{12, 0, 216, 78}, {44, 86, 140, 106}, {184, 134, 48, 68}, {0, 0, 0, 0}},
  // TM_ALONGA
  {{8, 0, 224, 78}, {14, 96, 28, 92}, {44, 84, 152, 110}, {198, 96, 28, 92}},
  // TM_PRONTO_IA
  {{12, 0, 216, 78}, {44, 84, 146, 108}, {190, 78, 44, 50}, {0, 0, 0, 0}},
  // TM_TROFEU
  {{12, 0, 216, 78}, {42, 84, 148, 108}, {190, 134, 44, 68}, {0, 0, 0, 0}},
  // TM_PISCADA
  {{12, 0, 216, 78}, {44, 84, 148, 108}, {192, 86, 34, 44}, {0, 0, 0, 0}},
  // TM_TRISTE
  {{12, 0, 216, 80}, {44, 86, 152, 112}, {0, 0, 0, 0}, {0, 0, 0, 0}},
};

// Perfil orgânico da pétala estilizada (sin(pi * u^0.72)^0.76 * 255) em 10 pontos (0..9), sem powf em runtime
static const uint8_t PETAL_W[10] PROGMEM = {46, 166, 227, 252, 250, 229, 194, 148, 92, 46};

// Cores constantes do rosto e acessórios
static const uint16_t OLHO_DIA       = uiRgb(32, 18, 22);
static const uint16_t TRACO_NOITE    = uiRgb(222, 198, 210);
static const uint16_t SOBRANC_BASE   = uiRgb(96, 10, 18);
static const uint16_t SOBRANC_NOITE  = uiRgb(118, 86, 106);

static const uint16_t FOLHA_FLAT     = uiRgb(68, 184, 86);
static const uint16_t CAULE_FLAT     = uiRgb(46, 140, 62);
static const uint16_t FOLHA_QUENTE   = uiRgb(142, 170, 70);
static const uint16_t CAULE_QUENTE   = uiRgb(108, 134, 54);
static const uint16_t FOLHA_NOITE    = uiRgb(50, 112, 62);
static const uint16_t CAULE_NOITE    = uiRgb(36, 84, 46);

static const uint16_t BOCHECHA_CORAL = uiRgb(255, 120, 142);
static const uint16_t BOCA_CORAL     = uiRgb(255, 110, 132);
static const uint16_t OURO_FLAT      = uiRgb(255, 214, 68);
static const uint16_t FONE_PAD       = uiRgb(42, 20, 24);
static const uint16_t FONE_EQ        = uiRgb(95, 240, 224);
static const uint16_t SUOR_CIANO     = uiRgb(128, 232, 255);
static const uint16_t BOLHA_LAVANDA  = uiRgb(178, 198, 236);
static const uint16_t SONO_TEXTO     = uiRgb(196, 210, 240);
static const uint16_t CANECA_CREME   = uiRgb(255, 240, 224);
static const uint16_t CAFE_ESCURO    = uiRgb(110, 62, 42);
static const uint16_t CHUVA_CIANO    = uiRgb(116, 200, 255);
static const uint16_t CACHECOL_AZUL  = uiRgb(82, 162, 248);
static const uint16_t CACHECOL_PONTA = uiRgb(62, 138, 224);
static const uint16_t CACHECOL_FAIXA = uiRgb(156, 212, 255);
static const uint16_t AMOR_ROSA      = uiRgb(255, 178, 206);
static const uint16_t AGUA_CIANO     = uiRgb(88, 214, 255);
static const uint16_t AGUA_COPO      = uiRgb(226, 246, 255);
static const uint16_t OCULOS_ARM     = uiRgb(24, 14, 18);
static const uint16_t OCULOS_LENTE   = uiRgb(46, 36, 52);
static const uint16_t BUILD_OK       = uiRgb(150, 242, 130);
static const uint16_t LUPA_VIDRO     = uiRgb(166, 232, 255);
static const uint16_t ALONGA_MENTA   = uiRgb(116, 242, 162);
static const uint16_t TROFEU_SOMBRA  = uiRgb(196, 144, 28);
static const uint16_t TXT_DIA        = uiRgb(255, 228, 228);
static const uint16_t TXT_NOITE      = uiRgb(176, 186, 214);
static const uint16_t TRILHO_DIA     = uiRgb(144, 14, 22);
static const uint16_t TRILHO_NOITE   = uiRgb(24, 12, 20);

static const uint16_t CONFETE_COR[4] PROGMEM = {
  uiRgb(255, 220, 82),
  uiRgb(95, 240, 224),
  uiRgb(255, 164, 190),
  uiRgb(150, 242, 130),
};

// Estado pré-calculado uma única vez por quadro, reutilizado por todas as faixas de uiOffscreen.
struct TomFrame {
  TomMood mood;
  TomMood mouthMood;
  TomMood accMood;
  uint32_t tick;
  float t;           // 0..1 dentro do ciclo de 2 s (40 quadros contínuos a 50 ms)
  float s1, s2, a2;  // sin(2pi*t), sin(4pi*t) e |sin(4pi*t)| compartilhados
  uint16_t bg;
  uint16_t barCol;
  uint16_t corTraco;
  uint16_t corSobranc;
  uint16_t corBochecha;
  uint16_t cFolha;
  uint16_t cCaule;
  uint16_t corTxt;
  uint16_t corTrilho;
  bool night;
  bool hasCheek;
  bool iaAha;
  uint8_t progPct;
  uint8_t eyeType;
  uint8_t winkR;
  float fx, fy, bobX, bobY, gx, gy, bopMus, iaEnergia;
  float petalMidScale, mouthMorph, accAlpha, winkArcH;
  float calCx, calCy, sway, elevExt, elevInt, spread, cauleDx, cauleDy;
  float eyeW, eyeH, eyeY, eyeCut, eyeCutR, eyeTilt, eyeLw;
  float browLyE, browLyD, browRyE, browRyD, browW, browLArc, browRArc, browLw;
  char label[28];
  char clock[8];
};

// Fotografia compacta da última pose desenhada (para iniciar transições sem salto).
struct TomSnap {
  uint8_t mood, eyeType, progPct, hasCheek, iaAha, winkR;
  uint32_t tick;
  uint16_t bg, barCol, corTraco, corSobranc, corBochecha, cFolha, cCaule, corTxt, corTrilho;
  float t, s1, s2, a2, fx, fy, bobX, bobY, gx, gy, bopMus, iaEnergia, petalMidScale;
  float calCx, calCy, sway, elevExt, elevInt, spread, cauleDx, cauleDy;
  float eyeW, eyeH, eyeY, eyeCut, eyeCutR, eyeTilt, eyeLw;
  float browLyE, browLyD, browRyE, browRyD, browW, browLArc, browRArc, browLw;
};

static TomSnap snapOf(const TomFrame &f) {
  TomSnap s;
  s.mood = (uint8_t)f.mood;
  s.eyeType = f.eyeType;
  s.progPct = f.progPct;
  s.hasCheek = f.hasCheek ? 1u : 0u;
  s.iaAha = f.iaAha ? 1u : 0u;
  s.winkR = f.winkR;
  s.tick = f.tick;
  s.bg = f.bg;
  s.barCol = f.barCol;
  s.corTraco = f.corTraco;
  s.corSobranc = f.corSobranc;
  s.corBochecha = f.corBochecha;
  s.cFolha = f.cFolha;
  s.cCaule = f.cCaule;
  s.corTxt = f.corTxt;
  s.corTrilho = f.corTrilho;
  s.t = f.t; s.s1 = f.s1; s.s2 = f.s2; s.a2 = f.a2;
  s.fx = f.fx; s.fy = f.fy;
  s.bobX = f.bobX; s.bobY = f.bobY;
  s.gx = f.gx; s.gy = f.gy;
  s.bopMus = f.bopMus; s.iaEnergia = f.iaEnergia;
  s.petalMidScale = f.petalMidScale;
  s.calCx = f.calCx; s.calCy = f.calCy;
  s.sway = f.sway; s.elevExt = f.elevExt; s.elevInt = f.elevInt; s.spread = f.spread;
  s.cauleDx = f.cauleDx; s.cauleDy = f.cauleDy;
  s.eyeW = f.eyeW; s.eyeH = f.eyeH; s.eyeY = f.eyeY;
  s.eyeCut = f.eyeCut; s.eyeCutR = f.eyeCutR; s.eyeTilt = f.eyeTilt; s.eyeLw = f.eyeLw;
  s.browLyE = f.browLyE; s.browLyD = f.browLyD;
  s.browRyE = f.browRyE; s.browRyD = f.browRyD;
  s.browW = f.browW; s.browLArc = f.browLArc; s.browRArc = f.browRArc; s.browLw = f.browLw;
  return s;
}

static inline int16_t minI(int16_t a, int16_t b) { return a < b ? a : b; }
static inline int16_t maxI(int16_t a, int16_t b) { return a > b ? a : b; }

static inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
  return a + (b - a) * t;
}

static inline float easeIO(float t) {
  t = clampf(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

static inline float cycleU(uint32_t tick, uint16_t periodTicks, uint16_t phasePct) {
  uint32_t off = ((uint32_t)phasePct * periodTicks) / 100u;
  return (float)((tick + off) % periodTicks) / (float)periodTicks;
}

static inline bool clipHits(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
  return !uiClip.on || (x1 > uiClip.x0 && x0 < uiClip.x1 && y1 > uiClip.y0 && y0 < uiClip.y1);
}

static bool clipBox(float cx, float cy, int16_t rx, int16_t ry) {
  int16_t ix = (int16_t)cx, iy = (int16_t)cy;
  return clipHits(ix - rx, iy - ry, ix + rx, iy + ry);
}

static float sinT(float t, float k) {
  return sinf(t * k * K_PI);
}

static void copyUtf8Safe(char *dst, size_t cap, const char *src, uint8_t maxGlyphs = 22) {
  if (!cap) return;
  size_t i = 0;
  uint8_t glyphs = 0;
  const unsigned char *p = (const unsigned char *)src;
  while (p && *p && glyphs < maxGlyphs) {
    size_t clen = 1;
    if ((*p & 0xE0) == 0xC0) clen = 2;
    else if ((*p & 0xF0) == 0xE0) clen = 3;
    else if ((*p & 0xF8) == 0xF0) clen = 4;
    if (i + clen >= cap) break;
    bool ok = true;
    for (size_t k = 1; k < clen; k++) {
      if ((p[k] & 0xC0) != 0x80) { ok = false; break; }
    }
    if (!ok) {
      dst[i++] = '?';
      p++;
      glyphs++;
      continue;
    }
    for (size_t k = 0; k < clen; k++) dst[i++] = (char)*p++;
    glyphs++;
  }
  dst[i] = 0;
}

static const char *metaOkLabel() {
  return tr("META OK", "GOAL MET", "META OK");
}

static const char *moodDefLabel(TomMood m) {
  switch (m) {
    case TM_FOCO:     return tr("FOCO", "FOCUS", "FOCO");
    case TM_BRONCA:   return tr("BRONCA", "FOCUS!", "ATENCION");
    case TM_MUSICA:   return tr("MUSICA", "MUSIC", "MUSICA");
    case TM_IA:       return tr("IA", "AI", "IA");
    case TM_FESTA:    return tr("FESTA", "PARTY", "FIESTA");
    case TM_QUENTE:   return tr("QUENTE", "HOT", "CALOR");
    case TM_DORMINDO: return tr("AUSENTE", "AWAY", "AUSENTE");
    case TM_CALL:     return tr("EM CALL", "ON CALL", "EN CALL");
    case TM_PAUSA:    return tr("PAUSA", "BREAK", "PAUSA");
    case TM_ALERTA:   return tr("ALERTA", "ALERT", "ALERTA");
    case TM_CHUVA:    return tr("CHUVA", "RAIN", "LLUVIA");
    case TM_FRIO:     return tr("FRIO", "COLD", "FRIO");
    case TM_AMOR:     return tr("CARINHO", "LOVE", "CARINO");
    case TM_AGUA:     return tr("BEBA AGUA", "HYDRATE", "BEBE AGUA");
    case TM_BUILD:    return tr("COMPILANDO", "BUILDING", "COMPILANDO");
    case TM_OCULOS:   return tr("MODO PRO", "PRO MODE", "MODO PRO");
    case TM_SONO:     return tr("CANSADO", "SLEEPY", "CANSADO");
    case TM_DUVIDA:    return tr("HUMM...", "HMM...", "MMM...");
    case TM_SURPRESA:  return tr("UAU!", "WOW!", "GUAU!");
    case TM_BUSCA:     return tr("PROCURANDO", "SEARCHING", "BUSCANDO");
    case TM_ALONGA:    return tr("ALONGA!", "STRETCH!", "ESTIRA!");
    case TM_PRONTO_IA: return tr("IA PRONTA", "AI READY", "IA LISTA");
    case TM_TROFEU:    return tr("CAMPEAO!", "CHAMP!", "CAMPEON!");
    case TM_PISCADA:   return tr("BOA!", "NICE!", "BIEN!");
    case TM_TRISTE:    return tr("POXA...", "OH NO...", "UY...");
    default:           return tr("PRONTO", "READY", "LISTO");
  }
}

static void fillCapsula(float cx, float cy, float w, float h, uint16_t c) {
  if (w < 2.0f) w = 2.0f;
  if (h < 2.0f) h = 2.0f;
  int16_t x = lroundf(cx - w * 0.5f);
  int16_t y = lroundf(cy - h * 0.5f);
  int16_t iw = lroundf(w);
  int16_t ih = lroundf(h);
  int16_t r = (iw < ih ? iw : ih) / 2;
  if (r < 1) r = 1;
  G->fillRoundRect(x, y, iw, ih, r, c);
}

static void drawBezierArc(float x0, float y0, float x1, float y1, float x2, float y2,
                          float w, uint16_t c, int steps = 10) {
  float px = x0, py = y0;
  for (int i = 1; i <= steps; i++) {
    float t = i / (float)steps;
    float u = 1.0f - t;
    float nx = u * u * x0 + 2.0f * u * t * x1 + t * t * x2;
    float ny = u * u * y0 + 2.0f * u * t * y1 + t * t * y2;
    thickLine(px, py, nx, ny, w, c);
    px = nx;
    py = ny;
  }
}

static void drawRingStroke(float cx, float cy, float r, float w, uint16_t c, int steps = 18) {
  if (r < 2.0f) return;
  float px = cx + r, py = cy;
  for (int i = 1; i <= steps; i++) {
    float a = i * (2.0f * K_PI) / (float)steps;
    float nx = cx + cosf(a) * r;
    float ny = cy + sinf(a) * r;
    thickLine(px, py, nx, ny, w, c);
    px = nx;
    py = ny;
  }
}

// Pétala estilizada 100 por cento plana e arredondada, com recorte de faixa e zero vetores na pilha.
static void drawPetalaFlat(float rx, float ry, float mx, float my, float tx, float ty,
                           float largMax, uint16_t c) {
  int16_t pad = (int16_t)largMax + 6;
  int16_t ix0 = (int16_t)rx, ix1 = (int16_t)mx, ix2 = (int16_t)tx;
  int16_t iy0 = (int16_t)ry, iy1 = (int16_t)my, iy2 = (int16_t)ty;
  if (!clipHits(minI(ix0, minI(ix1, ix2)) - pad, minI(iy0, minI(iy1, iy2)) - pad,
                maxI(ix0, maxI(ix1, ix2)) + pad, maxI(iy0, maxI(iy1, iy2)) + pad)) return;

  const int N = 10;
  int16_t plx = 0, ply = 0, prx = 0, pry = 0;
  for (int i = 0; i < N; i++) {
    float u = i / (float)(N - 1);
    float inv = 1.0f - u;
    float cx = inv * inv * rx + 2.0f * inv * u * mx + u * u * tx;
    float cy = inv * inv * ry + 2.0f * inv * u * my + u * u * ty;
    float ddx = inv * (mx - rx) + u * (tx - mx);
    float ddy = inv * (my - ry) + u * (ty - my);
    float comp = sqrtf(ddx * ddx + ddy * ddy);
    if (comp < 0.01f) comp = 0.01f;
    float nx = -ddy / comp, ny = ddx / comp;
    float hw = (largMax * 0.5f) * (pgm_read_byte(&PETAL_W[i]) / 255.0f);
    if (hw < 1.8f) hw = 1.8f;
    int16_t lx = lroundf(cx + nx * hw), ly = lroundf(cy + ny * hw);
    int16_t dx = lroundf(cx - nx * hw), dy = lroundf(cy - ny * hw);
    if (i > 0) {
      int16_t qy0 = minI(minI(ply, pry), minI(ly, dy));
      int16_t qy1 = maxI(maxI(ply, pry), maxI(ly, dy)) + 1;
      if (!uiClip.on || (qy1 > uiClip.y0 && qy0 < uiClip.y1)) {
        G->fillTriangle(plx, ply, lx, ly, dx, dy, c);
        G->fillTriangle(plx, ply, dx, dy, prx, pry, c);
      }
    }
    plx = lx; ply = ly; prx = dx; pry = dy;
  }
  int16_t rTip = lroundf(largMax * 0.11f);
  if (rTip < 2) rTip = 2;
  G->fillCircle(lroundf(tx), lroundf(ty), rTip, c);
}

static void drawCaliceVivo(const TomFrame &ctx) {
  float cx = ctx.calCx, cy = ctx.calCy, sway = ctx.sway;
  float elevExt = ctx.elevExt, elevInt = ctx.elevInt, spread = ctx.spread;
  if (!clipBox(cx, 44.0f, 110, 44)) return;

  for (float s = -1.0f; s <= 1.0f; s += 2.0f) {
    drawPetalaFlat(cx + s * 9.0f, cy + 2.0f,
                   cx + s * (44.0f + spread * 0.5f), cy + 8.0f + elevExt * 0.48f,
                   cx + s * (78.0f + spread) + sway * 0.45f, cy + 21.0f + elevExt,
                   19.0f, ctx.cFolha);
    drawPetalaFlat(cx + s * 5.0f, cy + 5.0f,
                   cx + s * (24.0f + spread * 0.30f), cy + 18.0f + elevInt * 0.55f,
                   cx + s * (40.0f + spread * 0.45f) + sway * 0.35f, cy + 31.0f + elevInt,
                   17.5f, ctx.cFolha);
  }
  if (ctx.petalMidScale > 0.08f) {
    float s = ctx.petalMidScale;
    drawPetalaFlat(cx, cy + 4.0f,
                   cx + sway * 0.30f * s, cy + 4.0f + (11.0f + elevInt * 0.48f) * s,
                   cx + sway * 0.55f * s, cy + 4.0f + (20.0f + elevInt * 0.72f) * s,
                   14.0f * s, ctx.cFolha);
  }

  float tipY = cy - 11.0f + ctx.cauleDy;
  if (tipY < 6.0f) tipY = 6.0f;
  if (clipBox(cx, cy, 15, 16)) {
    uint16_t corCaule = ctx.iaEnergia > 0.05f ? mix(ctx.cCaule, OURO_FLAT, ctx.iaEnergia) : ctx.cCaule;
    drawBezierArc(cx, cy + 4.0f,
                  cx + ctx.cauleDx * 0.55f, cy - 4.0f + ctx.cauleDy * 0.5f,
                  cx + ctx.cauleDx, tipY,
                  7.2f, corCaule, 6);
    if (ctx.iaEnergia > 0.45f) {
      G->fillCircle(lroundf(cx + ctx.cauleDx), lroundf(tipY), 5, OURO_FLAT);
    } else {
      fillCapsula(cx, cy + 3.0f, 16.0f, 7.0f, ctx.cCaule);
    }
  }
}

// Olho estilo QTrobot: oval grafite macio + recorte opcional de pálpebra + apenas 2 brilhos brancos
static void drawOlhoQt(float cx, float cy, float w, float h, float gx, float gy,
                       uint16_t corOlho, uint16_t corFundo,
                       float corteTopo = 0.0f, float inclinacao = 0.0f) {
  if (w < 10.0f) w = 10.0f;
  if (h < 4.0f) h = 4.0f;
  if (h <= 9.0f) {
    drawBezierArc(cx - w * 0.48f, cy - 1.0f, cx, cy + 4.5f, cx + w * 0.48f, cy - 1.0f, 5.5f, corOlho, 8);
    return;
  }

  fillCapsula(cx, cy, w, h, corOlho);

  float yCorteMax = cy - h * 0.50f;
  if (corteTopo > 0.01f || fabsf(inclinacao) > 0.1f) {
    float yTop = cy - h * 0.54f - 8.0f;
    float yCut = cy - h * 0.50f + h * corteTopo;
    float yEsq = yCut - inclinacao;
    float yDir = yCut + inclinacao;
    yCorteMax = yEsq > yDir ? yEsq : yDir;
    int16_t xL = lroundf(cx - w * 0.65f);
    int16_t xR = lroundf(cx + w * 0.65f);
    int16_t yt = lroundf(yTop);
    int16_t ye = lroundf(yEsq);
    int16_t yd = lroundf(yDir);
    G->fillTriangle(xL, yt, xR, yt, xR, yd, corFundo);
    G->fillTriangle(xL, yt, xR, yd, xL, ye, corFundo);
  }

  float scaleH = h < 32.0f ? h / 32.0f : 1.0f;
  float r1 = 5.0f * (1.0f - corteTopo * 0.28f) * scaleH;
  if (r1 < 3.0f) r1 = 3.0f;
  float bx1 = clampf(cx - 5.2f + gx * 0.40f, cx - w * 0.36f + r1, cx + w * 0.36f - r1);
  float by1Min = yCorteMax + r1 + 2.8f;
  float by1Max = cy + h * 0.38f - r1;
  if (by1Min <= by1Max) {
    float by1 = clampf(cy - 6.8f + gy * 0.35f, by1Min, by1Max);
    G->fillCircle(lroundf(bx1), lroundf(by1), lroundf(r1), TEXT);

    const float r2 = 2.0f;
    float bx2 = clampf(cx + 5.8f + gx * 0.25f, cx - w * 0.34f + r2, cx + w * 0.34f - r2);
    float by2Min = yCorteMax + r2 + 2.5f;
    float by2Max = cy + h * 0.42f - r2;
    if (by2Min <= by2Max) {
      float by2 = clampf(cy + 7.2f + gy * 0.25f, by2Min, by2Max);
      float d = sqrtf((bx2 - bx1) * (bx2 - bx1) + (by2 - by1) * (by2 - by1));
      if (d > r1 + r2 + 2.5f) {
        G->fillCircle(lroundf(bx2), lroundf(by2), lroundf(r2), TEXT);
      }
    }
  }
}

static void drawOlhoArco(float cx, float cy, float w, float altura, bool paraCima, float larg, uint16_t cor) {
  drawBezierArc(cx - w * 0.5f, cy,
                cx, cy + (paraCima ? -altura : altura),
                cx + w * 0.5f, cy,
                larg, cor, 10);
}

// SEMPRE desenhar depois de drawOlhoQt para o corte da pálpebra nunca apagar as sobrancelhas
static void drawSobrancelhaQt(float cx, float yEsq, float yDir, float w, float arcoMeio, float larg, uint16_t cor) {
  float x0 = cx - w * 0.5f, x2 = cx + w * 0.5f;
  if (fabsf(arcoMeio) < 0.4f) {
    thickLine(x0, yEsq, x2, yDir, larg, cor);
  } else {
    drawBezierArc(x0, yEsq, cx, (yEsq + yDir) * 0.5f + arcoMeio, x2, yDir, larg, cor, 8);
  }
}

static void drawHalfEllipseOpen(float mx, float my, float larg, float alt, uint16_t corTraco, bool coralInner) {
  int16_t halfW = lroundf(larg * 0.5f);
  int16_t rAlt = lroundf(alt);
  int16_t icx = lroundf(mx), imy = lroundf(my);
  if (rAlt < 2) rAlt = 2;

  for (int16_t dy = 0; dy <= rAlt; dy++) {
    float frac = (float)(dy * dy) / (float)(rAlt * rAlt);
    float rad = 1.0f - frac;
    int16_t dx = rad > 0.0f ? lroundf(halfW * sqrtf(rad)) : 0;
    G->drawFastHLine(icx - dx, imy + dy, dx * 2 + 1, corTraco);
  }
  if (coralInner) {
    fillCapsula(mx, my + alt * 0.45f, larg * 0.48f, alt * 0.38f, BOCA_CORAL);
    thickLine(mx - larg * 0.46f, my, mx + larg * 0.46f, my, 3.8f, corTraco);
  }
}

static void drawSmile(float cx, float cy, float hw, float sag, float lw, uint16_t c) {
  drawBezierArc(cx - hw, cy, cx, cy + sag, cx + hw, cy, lw, c, 8);
}

static void drawWaveH(float cx, float cy, float hw, float dy1, float dy2, float lw, uint16_t c) {
  drawBezierArc(cx - hw, cy, cx - hw * 0.5f, cy + dy1, cx, cy, lw, c, 8);
  drawBezierArc(cx, cy, cx + hw * 0.5f, cy + dy2, cx + hw, cy, lw, c, 8);
}

static void drawWaveV(float x, float y, float dx, float dy, float lw, uint16_t c) {
  drawBezierArc(x, y, x + dx, y + dy * 0.5f, x, y + dy, lw, c, 6);
  drawBezierArc(x, y + dy, x - dx, y + dy * 1.5f, x, y + dy * 2.0f, lw, c, 6);
}

static void drawBoca(const TomFrame &ctx) {
  float fx = ctx.fx, my = ctx.fy + 24.0f;
  if (!clipBox(fx, my + 4.0f, 21, 17)) return;
  uint16_t corTraco = ctx.corTraco;
  float mm = ctx.mouthMorph;
  if (mm < 0.08f) {
    thickLine(fx - 7.0f, my, fx + 7.0f, my, 4.6f, corTraco);
    return;
  }
  switch (ctx.mouthMood) {
    case TM_VIVO:
      drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 11.0f, mm), 10.0f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      break;
    case TM_FOCO:
      thickLine(fx - 7.0f, my, fx + 7.0f, my, 4.6f, corTraco);
      break;
    case TM_BRONCA:
      drawSmile(fx, my + 4.0f * mm, lerpf(7.0f, 10.0f, mm), -9.5f * mm, lerpf(4.6f, 5.0f, mm), corTraco);
      break;
    case TM_MUSICA:
      fillCapsula(fx, my + 1.0f * mm, lerpf(14.0f, 11.5f + 2.5f * ctx.bopMus, mm), lerpf(4.6f, 13.5f + 3.0f * ctx.bopMus, mm), corTraco);
      break;
    case TM_IA:
      if (ctx.iaAha) {
        drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 11.0f, mm), 11.2f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      } else {
        fillCapsula(fx, my + 1.0f * mm, lerpf(14.0f, 10.0f, mm), lerpf(4.6f, 12.0f, mm), corTraco);
      }
      break;
    case TM_FESTA: {
      float alt = 14.0f * (0.92f + 0.14f * ctx.a2) * mm;
      if (alt < 2.6f) {
        thickLine(fx - 9.0f, my, fx + 9.0f, my, 4.6f, corTraco);
      } else {
        drawHalfEllipseOpen(fx, my - 4.0f * mm, lerpf(14.0f, 26.0f, mm), alt, corTraco, mm > 0.35f);
      }
      break;
    }
    case TM_QUENTE: {
      float amp = 3.0f + 0.7f * ctx.s2;
      drawWaveH(fx, my + 1.0f * mm, lerpf(7.0f, 12.0f, mm), (-amp - 1.0f) * mm, (amp + 1.0f) * mm, 4.6f, corTraco);
      break;
    }
    case TM_DORMINDO:
      if (mm < 0.35f) {
        thickLine(fx - 7.0f, my, fx + 7.0f, my, lerpf(4.6f, 3.0f, mm / 0.35f), corTraco);
      } else {
        float r = (5.0f + 1.5f * (0.5f + 0.5f * ctx.s1)) * mm;
        drawRingStroke(fx, my, r, 2.8f, corTraco, 14);
      }
      break;
    case TM_CALL: {
      uint8_t ph = (uint8_t)(((ctx.tick % 40u) * 3u) % 40u);
      if (ph < 14u) {
        fillCapsula(fx, my + 1.0f * mm, lerpf(14.0f, 11.5f, mm), lerpf(4.6f, 13.0f, mm), corTraco);
      } else if (ph < 26u) {
        float alt = 11.0f * mm;
        if (alt < 2.2f) thickLine(fx - lerpf(7.0f, 9.0f, mm), my, fx + lerpf(7.0f, 9.0f, mm), my, 4.6f, corTraco);
        else drawHalfEllipseOpen(fx, my - 3.0f * mm, lerpf(14.0f, 20.0f, mm), alt, corTraco, false);
      } else if (ph < 34u) {
        fillCapsula(fx, my + 1.0f * mm, lerpf(14.0f, 9.0f, mm), lerpf(4.6f, 10.0f, mm), corTraco);
      } else {
        drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 10.0f, mm), 9.5f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      }
      break;
    }
    case TM_PAUSA:
      drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 11.0f, mm), 9.5f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      break;
    case TM_ALERTA:
      fillCapsula(fx, my + 2.0f * mm, 14.0f, lerpf(4.6f, 16.0f, mm), corTraco);
      break;
    case TM_CHUVA:
      drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 10.5f, mm), 9.0f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      break;
    case TM_FRIO: {
      float amp = 2.8f + 0.9f * sinT(ctx.t, 16.0f);
      drawWaveH(fx, my + 1.0f * mm, lerpf(7.0f, 11.0f, mm), (-amp - 1.0f) * mm, (amp + 0.5f) * mm, lerpf(4.6f, 4.4f, mm), corTraco);
      break;
    }
    case TM_AMOR:
      drawWaveH(fx, my - 1.0f * mm, lerpf(7.0f, 12.0f, mm), 7.0f * mm, 7.0f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      break;
    case TM_AGUA:
      drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 10.5f, mm), (9.5f + 1.8f * ctx.a2) * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      break;
    case TM_BUILD:
      drawBezierArc(fx - lerpf(7.0f, 9.0f, mm), my + 1.0f * mm,
                    fx, my + (1.0f - 1.5f * ctx.a2) * mm,
                    fx + lerpf(7.0f, 9.0f, mm), my - 2.0f * mm, 4.6f, corTraco, 8);
      break;
    case TM_OCULOS:
      drawBezierArc(fx - lerpf(7.0f, 11.0f, mm), my + 1.0f * mm,
                    fx + 2.0f * mm, my + 8.5f * mm,
                    fx + lerpf(7.0f, 13.0f, mm), my - 4.5f * mm,
                    lerpf(4.6f, 5.0f, mm), corTraco, 8);
      break;
    case TM_SONO: {
      float yawn = 0.5f - 0.5f * cosf(ctx.t * 2.0f * K_PI);
      fillCapsula(fx, my + 2.0f * mm, lerpf(14.0f, 8.5f + 8.0f * yawn, mm),
                  lerpf(4.6f, 8.5f + 13.5f * yawn, mm), corTraco);
      if (yawn > 0.35f && mm > 0.45f) {
        fillCapsula(fx, my + (4.0f + 3.0f * yawn) * mm, 7.0f + 2.5f * yawn, 4.5f + 2.0f * yawn, BOCA_CORAL);
      }
      break;
    }
    case TM_DUVIDA:
      drawBezierArc(fx - lerpf(7.0f, 8.0f, mm), my + 2.5f * mm,
                    fx + 1.0f * mm, my - 2.0f * mm,
                    fx + lerpf(7.0f, 9.0f, mm), my + 1.5f * mm, 4.6f, corTraco, 8);
      break;
    case TM_SURPRESA:
      fillCapsula(fx, my + 2.0f * mm, lerpf(14.0f, 15.0f + 2.0f * ctx.a2, mm),
                  lerpf(4.6f, 17.0f + 3.0f * ctx.a2, mm), corTraco);
      if (mm > 0.45f) {
        fillCapsula(fx, my + 5.0f * mm, 8.0f * mm, 6.0f * mm, BOCA_CORAL);
      }
      break;
    case TM_BUSCA:
      fillCapsula(fx + 2.0f * mm, my + 1.0f * mm, lerpf(14.0f, 8.5f, mm), lerpf(4.6f, 9.0f, mm), corTraco);
      break;
    case TM_ALONGA:
      drawSmile(fx, my - 2.0f * mm, lerpf(7.0f, 11.5f, mm), 10.5f * mm, lerpf(4.6f, 4.8f, mm), corTraco);
      break;
    case TM_PRONTO_IA: {
      float alt = (11.0f + 1.5f * ctx.a2) * mm;
      if (alt < 2.6f) {
        thickLine(fx - 9.0f, my, fx + 9.0f, my, 4.6f, corTraco);
      } else {
        drawHalfEllipseOpen(fx, my - 3.0f * mm, lerpf(14.0f, 22.0f, mm), alt, corTraco, mm > 0.40f);
      }
      break;
    }
    case TM_TROFEU:
      drawSmile(fx, my - 3.0f * mm, lerpf(7.0f, 12.5f, mm), 12.0f * mm, lerpf(4.6f, 5.0f, mm), corTraco);
      break;
    case TM_PISCADA:
      drawBezierArc(fx - lerpf(7.0f, 9.5f, mm), my,
                    fx + 1.5f * mm, my + 8.5f * mm,
                    fx + lerpf(7.0f, 12.5f, mm), my - 4.0f * mm,
                    lerpf(4.6f, 4.8f, mm), corTraco, 8);
      break;
    case TM_TRISTE:
      drawSmile(fx, my + 5.0f * mm, lerpf(7.0f, 9.5f, mm), -8.0f * mm, lerpf(4.6f, 4.4f, mm), corTraco);
      break;
    default:
      break;
  }
}

static void drawEstrela4(float sx, float sy, float sr, uint16_t c) {
  int16_t ix = lroundf(sx), iy = lroundf(sy);
  int16_t rOuter = lroundf(sr);
  int16_t rMid = lroundf(sr * 0.28f);
  if (rMid < 1) rMid = 1;
  G->fillTriangle(ix, iy - rOuter, ix - rMid, iy, ix + rMid, iy, c);
  G->fillTriangle(ix, iy + rOuter, ix - rMid, iy, ix + rMid, iy, c);
  G->fillTriangle(ix - rOuter, iy, ix, iy - rMid, ix, iy + rMid, c);
  G->fillTriangle(ix + rOuter, iy, ix, iy - rMid, ix, iy + rMid, c);
}

static void drawCoracaoFlat(float cx, float cy, float s, uint16_t c) {
  int16_t r = lroundf(s);
  if (r < 2) r = 2;
  int16_t xL = lroundf(cx - s * 0.9f);
  int16_t xR = lroundf(cx + s * 0.9f);
  int16_t yc = lroundf(cy);
  G->fillCircle(xL, yc, r, c);
  G->fillCircle(xR, yc, r, c);
  G->fillTriangle(lroundf(cx - s * 1.85f), lroundf(cy + s * 0.25f),
                  lroundf(cx + s * 1.85f), lroundf(cy + s * 0.25f),
                  lroundf(cx), lroundf(cy + s * 2.3f), c);
}

static inline uint16_t accCol(const TomFrame &ctx, uint16_t c) {
  return ctx.accAlpha >= 0.99f ? c : mix(ctx.bg, c, ctx.accAlpha);
}

static void drawAcessorios(const TomFrame &ctx) {
  if (ctx.accAlpha <= 0.02f) return;
  switch (ctx.accMood) {
    case TM_BRONCA: {
      uint16_t cVap = accCol(ctx, TEXT);
      for (int idx = 0; idx < 2; idx++) {
        float lado = idx == 0 ? -1.0f : 1.0f;
        float u = cycleU(ctx.tick, 35, idx == 0 ? 18 : 34);
        float fade = sinf(K_PI * u);
        if (fade > 0.25f) {
          float escala = 0.55f + 0.58f * fade;
          float sx = 120.0f + lado * (78.0f + u * 10.0f);
          float sy = 64.0f - u * 30.0f;
          if (!clipBox(sx, sy, 17, 13)) continue;
          int16_t r1 = lroundf(7.4f * escala);
          int16_t r2 = lroundf(5.4f * escala);
          G->fillCircle(lroundf(sx), lroundf(sy), r1, cVap);
          G->fillCircle(lroundf(sx - lado * 7.4f * escala * 0.72f), lroundf(sy - 2.0f), r2, cVap);
        }
      }
      break;
    }

    case TM_MUSICA: {
      float bob = -ctx.bopMus * 4.0f;
      int16_t yPad = lroundf(92.0f + bob);
      bool leftPad = clipHits(0, yPad - 2, 18, yPad + 78);
      bool rightPad = clipHits(222, yPad - 2, 240, yPad + 78);
      if (leftPad || rightPad) {
        uint16_t cPad = accCol(ctx, FONE_PAD);
        uint16_t cEq = accCol(ctx, FONE_EQ);
        if (leftPad) G->fillRoundRect(-10, yPad, 24, 76, 10, cPad);
        if (rightPad) G->fillRoundRect(226, yPad, 24, 76, 10, cPad);
        for (int b = 0; b < 3; b++) {
          float altEq = 5.0f + 7.5f * fabsf(sinf((ctx.t * 4.0f + b * 0.28f) * K_PI));
          float ey = 130.0f + bob + (b - 1) * 11.0f;
          if (leftPad) fillCapsula(5.0f, ey, 4.5f, altEq, cEq);
          if (rightPad) fillCapsula(235.0f, ey, 4.5f, altEq, cEq);
        }
      }
      if (clipHits(186, 36, 218, 92)) {
        float u = cycleU(ctx.tick, 35, 42);
        float alphaN = sinf(K_PI * u);
        if (alphaN > 0.16f) {
          float nx = 198.0f + sinf(u * 2.0f * K_PI) * 4.0f;
          float ny = 78.0f - u * 28.0f;
          uint16_t cNota = mix(ctx.bg, TEXT, alphaN * 0.96f * ctx.accAlpha);
          fillCapsula(nx - 2.0f, ny + 7.0f, 7.5f, 6.5f, cNota);
          G->fillRect(lroundf(nx), lroundf(ny - 8.0f), 3, 15, cNota);
          drawBezierArc(nx + 1.0f, ny - 7.0f, nx + 8.0f, ny - 5.0f, nx + 10.0f, ny, 2.8f, cNota, 6);
        }
      }
      break;
    }

    case TM_IA:
      if (ctx.iaEnergia > 0.58f) {
        float forza = clampf((ctx.iaEnergia - 0.58f) / 0.42f, 0.0f, 1.0f);
        uint16_t cOuro = mix(ctx.bg, OURO_FLAT, (0.5f + 0.5f * forza) * ctx.accAlpha);
        if (clipHits(90, 0, 150, 16)) {
          float cxTip = 120.0f + ctx.s1 * 1.5f;
          float cyTip = 5.0f;
          thickLine(cxTip - 12.0f, cyTip, cxTip - 21.0f, cyTip - 4.0f, 2.4f, cOuro);
          thickLine(cxTip + 12.0f, cyTip, cxTip + 21.0f, cyTip - 4.0f, 2.4f, cOuro);
          thickLine(cxTip - 15.0f, cyTip + 5.0f, cxTip - 25.0f, cyTip + 3.0f, 2.4f, cOuro);
          thickLine(cxTip + 15.0f, cyTip + 5.0f, cxTip + 25.0f, cyTip + 3.0f, 2.4f, cOuro);
        }
        float sin6 = sinT(ctx.t, 6.0f);
        if (clipHits(60, 46, 80, 68)) {
          float sr1 = 7.2f * (0.65f + 0.35f * sin6) * forza;
          if (sr1 > 2.0f) drawEstrela4(70.0f, 58.0f, sr1, cOuro);
        }
        if (clipHits(160, 46, 180, 66)) {
          float sr2 = 6.0f * (0.65f - 0.35f * sin6) * forza;
          if (sr2 > 2.0f) drawEstrela4(170.0f, 56.0f, sr2, cOuro);
        }
      }
      break;

    case TM_FESTA: {
      static const int16_t BX[6] PROGMEM = {32, 54, 206, 188, 42, 198};
      static const int16_t BY[6] PROGMEM = {48, 72, 52, 76, 182, 178};
      static const uint8_t PH[6] PROGMEM = {0, 30, 15, 55, 70, 40};
      static const uint8_t CI[6] PROGMEM = {0, 1, 2, 3, 2, 0};
      for (int i = 0; i < 6; i++) {
        uint8_t phPct = pgm_read_byte(&PH[i]);
        float ph = phPct / 100.0f;
        float u = cycleU(ctx.tick, 40, phPct);
        float cxc = (float)(int16_t)pgm_read_word(&BX[i]) + sinf((ctx.t + ph) * 2.0f * K_PI) * 4.5f;
        float cyc = (float)(int16_t)pgm_read_word(&BY[i]) + u * 14.0f - 6.0f;
        int16_t ix = lroundf(cxc - 4.0f), iy = lroundf(cyc - 2.6f);
        if (!clipHits(ix - 1, iy - 1, ix + 9, iy + 7)) continue;
        uint16_t cor = mix(ctx.bg, pgm_read_word(&CONFETE_COR[pgm_read_byte(&CI[i])]), 0.94f * ctx.accAlpha);
        G->fillRoundRect(ix, iy, 8, 5, 1, cor);
      }
      break;
    }

    case TM_QUENTE: {
      if (clipHits(194, 62, 214, 124)) {
        float u = cycleU(ctx.tick, 35, 25);
        float alpha = clampf(u * 4.0f, 0.0f, 1.0f) * (1.0f - clampf((u - 0.75f) * 4.0f, 0.0f, 1.0f));
        if (alpha > 0.16f) {
          float sx = 204.0f;
          float sy = 74.0f + u * 36.0f;
          uint16_t cSuor = (alpha > 0.35f && ctx.accAlpha >= 0.99f)
                           ? SUOR_CIANO
                           : mix(ctx.bg, SUOR_CIANO, (alpha > 0.35f ? 1.0f : alpha * 2.5f) * ctx.accAlpha);
          G->fillTriangle(lroundf(sx), lroundf(sy - 10.0f),
                          lroundf(sx - 6.5f), lroundf(sy + 2.0f),
                          lroundf(sx + 6.5f), lroundf(sy + 2.0f), cSuor);
          G->fillCircle(lroundf(sx), lroundf(sy + 4.0f), 6, cSuor);
        }
      }
      if (clipHits(32, 70, 50, 108)) {
        float uh = cycleU(ctx.tick, 32, 30);
        float fadeH = sinf(K_PI * uh);
        if (fadeH > 0.18f) {
          float hx = 40.0f;
          float hy = 96.0f - uh * 14.0f;
          uint16_t cCalor = mix(ctx.bg, uiRgb(255, 214, 184), 0.78f * fadeH * ctx.accAlpha);
          drawWaveV(hx, hy + 8.0f, -5.0f, -8.0f, 2.4f, cCalor);
        }
      }
      break;
    }

    case TM_DORMINDO: {
      float resp = 0.5f + 0.5f * ctx.s1;
      float rb = 7.0f + resp * 8.5f;
      float bx = ctx.fx + 8.0f + rb * 0.75f;
      float by = ctx.fy + 22.0f - rb * 0.55f;
      if (clipHits((int16_t)(bx - rb - 4.0f), (int16_t)(by - rb - 4.0f),
                   (int16_t)(bx + rb + 4.0f), (int16_t)(by + rb + 4.0f))) {
        uint16_t cRim = mix(ctx.bg, BOLHA_LAVANDA, 0.90f * ctx.accAlpha);
        drawRingStroke(bx, by, rb, 2.0f, cRim, 18);
      }

      if (clipHits(174, 42, 218, 98)) {
        for (int i = 0; i < 2; i++) {
          float uz = cycleU(ctx.tick, 44, i == 0 ? 25 : 72);
          float fadeZ = sinf(K_PI * uz);
          if (fadeZ > 0.16f) {
            float zx = (i == 0 ? 176.0f : 194.0f) + uz * 9.0f;
            float zy = (i == 0 ? 86.0f : 68.0f) - uz * 22.0f;
            int16_t izx = lroundf(zx), izy = lroundf(zy);
            if (!clipHits(izx - 1, izy - 1, izx + (i == 0 ? 7 : 13), izy + (i == 0 ? 9 : 17))) continue;
            uint16_t cz = mix(ctx.bg, SONO_TEXTO, (0.25f + fadeZ * 0.75f) * ctx.accAlpha);
            text(izx, izy, i == 0 ? 1 : 2, cz, i == 0 ? "z" : "Z");
          }
        }
      }
      break;
    }

    case TM_CALL:
      if (clipHits(0, 88, 104, 176)) {
        float bob = ctx.bobY * 0.6f;
        int16_t yPad = lroundf(94.0f + bob);
        uint16_t cPad = accCol(ctx, FONE_PAD);
        G->fillRoundRect(-10, yPad, 24, 70, 10, cPad);
        drawBezierArc(10.0f, 146.0f + bob, 48.0f, 168.0f + bob, 92.0f, 166.0f + bob, 3.4f, cPad, 8);
        float pulse = 0.5f + 0.5f * ctx.s2;
        uint16_t cMic = accCol(ctx, mix(uiRgb(72, 204, 112), uiRgb(148, 255, 180), pulse));
        G->fillCircle(94, lroundf(166.0f + bob), 4, cMic);
      }
      break;

    case TM_PAUSA: {
      if (clipHits(176, 164, 224, 198)) {
        uint16_t cCaneca = accCol(ctx, CANECA_CREME);
        uint16_t cCafe = accCol(ctx, CAFE_ESCURO);
        G->fillRoundRect(178, 166, 32, 30, 7, cCaneca);
        G->fillRect(178, 166, 32, 10, cCaneca);
        G->fillRoundRect(182, 168, 24, 5, 2, cCafe);
        drawBezierArc(209.0f, 173.0f, 220.0f, 181.0f, 209.0f, 189.0f, 3.8f, cCaneca, 8);
      }
      if (clipHits(182, 126, 208, 166)) {
        for (int i = 0; i < 2; i++) {
          float u = cycleU(ctx.tick, 40, i == 0 ? 15 : 62);
          float fade = sinf(K_PI * u);
          if (fade > 0.20f) {
            float sx = i == 0 ? 188.0f : 200.0f;
            float sy = 160.0f - u * 20.0f;
            uint16_t cVap = mix(ctx.bg, CANECA_CREME, 0.72f * fade * ctx.accAlpha);
            drawWaveV(sx, sy + 6.0f, -4.0f, -8.0f, 2.2f, cVap);
          }
        }
      }
      break;
    }

    case TM_ALERTA:
      if (clipHits(190, 48, 206, 92)) {
        float pulse = 0.5f + 0.5f * ctx.s2;
        uint16_t cBang = accCol(ctx, mix(OURO_FLAT, TEXT, pulse * 0.65f));
        fillCapsula(198.0f, 62.0f, 7.0f + pulse * 1.2f, 24.0f, cBang);
        G->fillCircle(198, 84, lroundf(3.6f + pulse * 0.6f), cBang);
      }
      break;

    case TM_CHUVA:
      if (clipHits(14, 48, 50, 200) || clipHits(188, 48, 226, 200)) {
        static const int16_t RX[6] PROGMEM = {20, 33, 45, 195, 207, 220};
        static const uint8_t RPH[6] PROGMEM = {10, 52, 84, 28, 70, 42};
        for (int i = 0; i < 6; i++) {
          float u = cycleU(ctx.tick, 30, pgm_read_byte(&RPH[i]));
          float alpha = clampf(u * 6.0f, 0.0f, 1.0f) * clampf((1.0f - u) * 6.0f, 0.0f, 1.0f);
          if (alpha > 0.15f) {
            float dx = (float)(int16_t)pgm_read_word(&RX[i]);
            float dy = 56.0f + u * 134.0f;
            if (!clipHits((int16_t)(dx - 4.0f), (int16_t)(dy - 8.0f),
                          (int16_t)(dx + 4.0f), (int16_t)(dy + 8.0f))) continue;
            fillCapsula(dx, dy, 3.2f, 10.0f, mix(ctx.bg, CHUVA_CIANO, alpha * ctx.accAlpha));
          }
        }
      }
      break;

    case TM_FRIO: {
      float scX = 120.0f + ctx.bobX * 0.5f;
      int16_t ix = lroundf(scX);
      if (clipHits(ix - 70, 178, ix + 70, 210)) {
        uint16_t cScarf = accCol(ctx, CACHECOL_AZUL);
        uint16_t cStripe = accCol(ctx, CACHECOL_FAIXA);
        uint16_t cEnd = accCol(ctx, CACHECOL_PONTA);
        G->fillRoundRect(ix - 68, 180, 136, 16, 7, cScarf);
        G->fillRect(ix - 38, 181, 7, 14, cStripe);
        G->fillRect(ix - 4, 181, 7, 14, cStripe);
        G->fillRect(ix + 30, 181, 7, 14, cStripe);
        G->fillRoundRect(ix + 32, 192, 16, 15, 5, cEnd);
        G->fillRect(ix + 32, 199, 16, 3, cStripe);
      }
      for (int i = 0; i < 2; i++) {
        float u = cycleU(ctx.tick, 48, i == 0 ? 22 : 70);
        float alpha = sinf(K_PI * u);
        if (alpha > 0.20f) {
          int16_t fxFlake = lroundf((i == 0 ? 28.0f : 210.0f) + sinf(u * 2.0f * K_PI) * 3.0f);
          int16_t fyFlake = lroundf(58.0f + u * 88.0f);
          if (!clipHits(fxFlake - 4, fyFlake - 4, fxFlake + 5, fyFlake + 5)) continue;
          uint16_t cF = mix(ctx.bg, TEXT, alpha * 0.90f * ctx.accAlpha);
          G->drawFastHLine(fxFlake - 3, fyFlake, 7, cF);
          G->drawFastVLine(fxFlake, fyFlake - 3, 7, cF);
        }
      }
      break;
    }

    case TM_AMOR:
      for (int i = 0; i < 2; i++) {
        float u = cycleU(ctx.tick, 42, i == 0 ? 15 : 62);
        float alpha = sinf(K_PI * u);
        if (alpha > 0.20f) {
          float hx = (i == 0 ? 36.0f : 204.0f) + sinf(u * 2.0f * K_PI) * 3.0f;
          float hy = 90.0f - u * 38.0f;
          if (!clipHits((int16_t)(hx - 11.0f), (int16_t)(hy - 7.0f),
                        (int16_t)(hx + 11.0f), (int16_t)(hy + 13.0f))) continue;
          uint16_t cH = mix(ctx.bg, i == 0 ? AMOR_ROSA : TEXT, alpha * 0.94f * ctx.accAlpha);
          drawCoracaoFlat(hx, hy, 3.6f + 0.8f * alpha, cH);
        }
      }
      break;

    case TM_AGUA: {
      if (clipHits(190, 134, 224, 200)) {
        uint16_t cCopo = accCol(ctx, AGUA_COPO);
        uint16_t cAgua = accCol(ctx, AGUA_CIANO);
        uint16_t cBrilho = accCol(ctx, TEXT);
        G->fillRoundRect(191, 160, 28, 4, 2, cCopo);
        G->fillRoundRect(192, 162, 26, 34, 5, cCopo);
        G->fillRoundRect(195, 165, 20, 28, 3, mix(ctx.bg, AGUA_COPO, 0.22f * ctx.accAlpha));
        int16_t waterY = lroundf(171.0f + ctx.s1 * 2.5f);
        int16_t waterH = 193 - waterY;
        if (waterH > 4) {
          G->fillRoundRect(195, waterY, 20, waterH, 3, cAgua);
          G->fillRect(195, waterY, 20, 3, cBrilho);
        }
        G->fillRect(197, 169, 2, 18, cBrilho);
        for (int i = 0; i < 2; i++) {
          float u = cycleU(ctx.tick, 36, i == 0 ? 12 : 58);
          float alpha = sinf(K_PI * u);
          if (alpha > 0.18f) {
            float bx = (i == 0 ? 199.0f : 209.0f) + sinf(u * 2.0f * K_PI) * 2.0f;
            float by = 182.0f - u * 40.0f;
            if (by >= 137.0f) {
              G->fillCircle(lroundf(bx), lroundf(by), i == 0 ? 2 : 3,
                            mix(ctx.bg, AGUA_CIANO, alpha * 0.92f * ctx.accAlpha));
            }
          }
        }
      }
      break;
    }

    case TM_BUILD: {
      if (clipHits(12, 102, 40, 178)) {
        uint8_t step = (uint8_t)((ctx.tick % 40u) / 8u);
        uint16_t cDim = mix(ctx.bg, OLHO_DIA, 0.38f);
        for (int b = 0; b < 4; b++) {
          bool lit = (uint8_t)b <= step;
          uint16_t col = lit ? accCol(ctx, (b == 3 && step == 4) ? BUILD_OK : OURO_FLAT) : cDim;
          G->fillRoundRect(16, 160 - b * 16, 18, 11, 3, col);
        }
      }
      if (clipHits(196, 40, 224, 70)) {
        float sin6 = sinT(ctx.t, 6.0f);
        float sr1 = 5.5f + 1.5f * sin6;
        float sr2 = 4.2f - 1.2f * sin6;
        drawEstrela4(204.0f, 62.0f, sr1, accCol(ctx, OURO_FLAT));
        drawEstrela4(216.0f, 48.0f, sr2, accCol(ctx, TEXT));
      }
      break;
    }

    case TM_OCULOS: {
      float fx = ctx.fx, ey = ctx.eyeY;
      if (clipHits(34, 86, 206, 194)) {
        uint16_t cArm = accCol(ctx, OCULOS_ARM);
        uint16_t cLente = accCol(ctx, OCULOS_LENTE);
        int16_t iy = lroundf(ey);
        int16_t fxL = lroundf(fx - 72.0f);
        int16_t fxR = lroundf(fx + 16.0f);
        G->fillRect(lroundf(fx - 79.0f), iy - 9, 9, 5, cArm);
        G->fillRect(lroundf(fx + 70.0f), iy - 9, 9, 5, cArm);
        G->fillRect(lroundf(fx - 17.0f), iy - 9, 34, 6, cArm);
        G->fillRoundRect(fxL, iy - 17, 56, 36, 9, cArm);
        G->fillRoundRect(fxR, iy - 17, 56, 36, 9, cArm);
        G->fillRoundRect(fxL + 3, iy - 14, 50, 30, 7, cLente);
        G->fillRoundRect(fxR + 3, iy - 14, 50, 30, 7, cLente);
        float u = cycleU(ctx.tick, 40, 15);
        uint16_t cBrilho = mix(cLente, TEXT, 0.85f * ctx.accAlpha);
        for (int s = 0; s < 2; s++) {
          float lu = (u - s * 0.16f) / 0.28f;
          if (lu >= 0.0f && lu <= 1.0f) {
            float sx = (float)(s == 0 ? fxL + 3 : fxR + 3) + 11.0f + lu * 22.0f;
            thickLine(sx - 3.0f, ey + 9.0f, sx + 7.0f, ey - 9.0f, 3.0f, cBrilho);
          }
        }
      }
      break;
    }

    case TM_SONO:
      if (clipHits(203, 33, 224, 67)) {
        uint16_t cLua = mix(ctx.bg, SONO_TEXTO, 0.92f * ctx.accAlpha);
        G->fillCircle(212, 58, 7, cLua);
        G->fillCircle(216, 55, 6, ctx.bg);
        float sr = 2.8f + 1.2f * sinT(ctx.t, 4.0f);
        drawEstrela4(218.0f, 39.0f, sr, mix(ctx.bg, TEXT, 0.85f * ctx.accAlpha));
      }
      break;

    case TM_DUVIDA:
      if (clipHits(194, 86, 226, 132)) {
        uint16_t cQ = accCol(ctx, OURO_FLAT);
        float qy = 94.0f + ctx.s1 * 2.5f;
        drawBezierArc(202.0f, qy + 6.0f, 210.0f, qy - 2.0f, 218.0f, qy + 6.0f, 4.2f, cQ, 6);
        drawBezierArc(218.0f, qy + 6.0f, 218.0f, qy + 13.0f, 210.0f, qy + 15.0f, 4.2f, cQ, 6);
        thickLine(210.0f, qy + 15.0f, 210.0f, qy + 20.0f, 4.2f, cQ);
        G->fillCircle(210, lroundf(qy + 28.0f), 3, cQ);
      }
      break;

    case TM_SURPRESA: {
      float sin6 = sinT(ctx.t, 6.0f);
      float srA = 5.4f + 2.0f * sin6;
      float srB = 4.8f - 1.8f * sin6;
      uint16_t cA = accCol(ctx, OURO_FLAT);
      uint16_t cB = accCol(ctx, TEXT);
      if (clipHits(16, 86, 44, 172)) {
        drawEstrela4(28.0f, 100.0f, srA, cA);
        drawEstrela4(34.0f, 158.0f, srB, cB);
      }
      if (clipHits(196, 86, 224, 172)) {
        drawEstrela4(212.0f, 100.0f, srB, cB);
        drawEstrela4(206.0f, 158.0f, srA, cA);
      }
      break;
    }

    case TM_BUSCA:
      if (clipHits(184, 134, 232, 202)) {
        float lx = 204.0f + ctx.s1 * 4.0f;
        float ly = 162.0f + ctx.s2 * 4.0f;
        uint16_t cAro = accCol(ctx, OCULOS_ARM);
        uint16_t cVidro = mix(ctx.bg, LUPA_VIDRO, 0.72f * ctx.accAlpha);
        thickLine(lx + 7.5f, ly + 7.5f, lx + 17.5f, ly + 17.5f, 4.2f, cAro);
        G->fillCircle(lroundf(lx), lroundf(ly), 13, cAro);
        G->fillCircle(lroundf(lx), lroundf(ly), 9, cVidro);
        thickLine(lx - 4.5f, ly - 1.5f, lx - 1.5f, ly - 4.5f, 2.2f, accCol(ctx, TEXT));
      }
      break;

    case TM_ALONGA:
      for (int i = 0; i < 2; i++) {
        float u = cycleU(ctx.tick, 36, i == 0 ? 10 : 58);
        float alpha = sinf(K_PI * u);
        if (alpha <= 0.18f) continue;
        float cy = 176.0f - u * 66.0f;
        uint16_t cUp = mix(ctx.bg, ALONGA_MENTA, alpha * 0.94f * ctx.accAlpha);
        if (clipHits(14, 96, 42, 188)) {
          thickLine(20.0f, cy + 5.0f, 28.0f, cy - 3.0f, 3.0f, cUp);
          thickLine(28.0f, cy - 3.0f, 36.0f, cy + 5.0f, 3.0f, cUp);
        }
        if (clipHits(198, 96, 226, 188)) {
          thickLine(204.0f, cy + 5.0f, 212.0f, cy - 3.0f, 3.0f, cUp);
          thickLine(212.0f, cy - 3.0f, 220.0f, cy + 5.0f, 3.0f, cUp);
        }
      }
      break;

    case TM_PRONTO_IA:
      if (clipHits(190, 78, 234, 128)) {
        float swing = sinT(ctx.t, 8.0f) * 3.0f;
        float bx = 211.0f + swing * 0.4f;
        uint16_t cOuro = accCol(ctx, OURO_FLAT);
        uint16_t cRing = mix(ctx.bg, TEXT, (0.55f + 0.45f * ctx.a2) * ctx.accAlpha);
        G->fillCircle(lroundf(bx), 86, 3, cOuro);
        G->fillCircle(lroundf(bx), 96, 9, cOuro);
        G->fillTriangle(lroundf(bx - 12.0f), 110, lroundf(bx + 12.0f), 110, lroundf(bx), 91, cOuro);
        G->fillRoundRect(lroundf(bx - 13.0f), 108, 26, 5, 2, cOuro);
        G->fillCircle(lroundf(bx + swing), 116, 3, accCol(ctx, TROFEU_SOMBRA));
        drawBezierArc(bx - 15.0f, 92.0f, bx - 18.0f, 99.0f, bx - 15.0f, 106.0f, 2.2f, cRing, 5);
        drawBezierArc(bx + 15.0f, 92.0f, bx + 18.0f, 99.0f, bx + 15.0f, 106.0f, 2.2f, cRing, 5);
      }
      break;

    case TM_TROFEU:
      if (clipHits(190, 134, 234, 202)) {
        uint16_t cOuro = accCol(ctx, OURO_FLAT);
        uint16_t cSombra = accCol(ctx, TROFEU_SOMBRA);
        drawBezierArc(201.0f, 160.0f, 193.0f, 166.0f, 201.0f, 173.0f, 2.6f, cSombra, 6);
        drawBezierArc(221.0f, 160.0f, 229.0f, 166.0f, 221.0f, 173.0f, 2.6f, cSombra, 6);
        G->fillRoundRect(199, 155, 24, 22, 6, cOuro);
        G->fillRect(199, 155, 24, 10, cOuro);
        G->fillRect(209, 176, 4, 13, cSombra);
        G->fillRoundRect(202, 189, 18, 6, 2, cOuro);
        float sr = 3.2f + 1.8f * sinT(ctx.t, 6.0f);
        drawEstrela4(216.0f, 145.0f, sr, accCol(ctx, TEXT));
      }
      break;

    case TM_PISCADA:
      if (clipHits(192, 86, 226, 130)) {
        float sin6 = sinT(ctx.t, 6.0f);
        drawEstrela4(205.0f, 102.0f, 5.2f + 1.6f * sin6, accCol(ctx, OURO_FLAT));
        drawEstrela4(216.0f, 114.0f, 3.2f - 1.0f * sin6, accCol(ctx, TEXT));
      }
      break;

    case TM_TRISTE:
      if (clipHits(56, 146, 76, 188)) {
        float u = cycleU(ctx.tick, 44, 20);
        float alpha = sinf(K_PI * u);
        if (alpha > 0.16f) {
          float ty = 152.0f + u * 26.0f;
          uint16_t cLag = mix(ctx.bg, CHUVA_CIANO, alpha * 0.92f * ctx.accAlpha);
          G->fillTriangle(65, lroundf(ty - 6.0f), 60, lroundf(ty + 2.0f), 70, lroundf(ty + 2.0f), cLag);
          G->fillCircle(65, lroundf(ty + 3.0f), 5, cLag);
        }
      }
      break;

    default:
      break;
  }
}

static void drawScene(void *p) {
  const TomFrame &ctx = *(const TomFrame *)p;
  G->fillRect(0, 0, 240, 214, ctx.bg);

  drawCaliceVivo(ctx);

  float fx = ctx.fx, fy = ctx.fy;
  if (ctx.hasCheek && clipHits((int16_t)(fx - 69.0f), (int16_t)(fy + 15.0f),
                               (int16_t)(fx + 69.0f), (int16_t)(fy + 29.0f))) {
    fillCapsula(fx - 57.0f, fy + 22.0f, 18.0f, 8.0f, ctx.corBochecha);
    fillCapsula(fx + 57.0f, fy + 22.0f, 18.0f, 8.0f, ctx.corBochecha);
  }

  // Desenhar sempre os olhos ANTES das sobrancelhas para o recorte não cortar os traços acima
  for (int side = 0; side < 2; side++) {
    float ex = side == 0 ? fx - 44.0f : fx + 44.0f;
    if (!clipHits((int16_t)(ex - 25.0f), (int16_t)(fy - 45.0f),
                  (int16_t)(ex + 25.0f), (int16_t)(fy + 29.0f))) continue;
    if (side == 1 && ctx.winkR) {
      drawOlhoArco(ex, ctx.eyeY + 3.0f, 28.0f, ctx.winkArcH, true, 6.6f, ctx.corTraco);
    } else if (ctx.eyeType == 0) {
      drawOlhoQt(ex, ctx.eyeY, ctx.eyeW, ctx.eyeH, ctx.gx, ctx.gy,
                 ctx.corTraco, ctx.bg, side == 0 ? ctx.eyeCut : ctx.eyeCutR, side == 0 ? ctx.eyeTilt : -ctx.eyeTilt);
    } else {
      drawOlhoArco(ex, ctx.eyeY, ctx.eyeW, ctx.eyeH, ctx.eyeType == 1, ctx.eyeLw, ctx.corTraco);
    }
    drawSobrancelhaQt(ex, side == 0 ? ctx.browLyE : ctx.browRyE,
                      side == 0 ? ctx.browLyD : ctx.browRyD,
                      ctx.browW, side == 0 ? ctx.browLArc : ctx.browRArc, ctx.browLw, ctx.corSobranc);
  }

  drawBoca(ctx);
  drawAcessorios(ctx);
}

static void drawFooter(void *p) {
  const TomFrame &ctx = *(const TomFrame *)p;

  G->fillRect(0, 214, 240, 26, ctx.bg);
  text(12, 221, 1, ctx.corTxt, ctx.label);
  textR(228, 221, 1, ctx.corTxt, ctx.clock);

  G->fillRect(0, 237, 240, 3, ctx.corTrilho);
  int16_t fillW = (int16_t)((240u * ctx.progPct) / 100u);
  if (ctx.progPct > 0 && fillW < 2) fillW = 2;
  if (fillW > 0) G->fillRect(0, 237, fillW, 3, ctx.barCol);
}

static void paintAll(void *p) {
  drawScene(p);
  drawFooter(p);
}

static TomMood mapPcMood(uint8_t pcMood) {
  switch (pcMood) {
    case PC_FOCO:     return TM_FOCO;
    case PC_DISTR:    return TM_BRONCA;
    case PC_MUSICA:   return TM_MUSICA;
    case PC_CALL:     return TM_CALL;
    case PC_IA:       return TM_IA;
    case PC_FESTA:    return TM_FESTA;
    case PC_QUENTE:   return TM_QUENTE;
    case PC_AFK:      return TM_DORMINDO;
    case PC_PAUSA:    return TM_PAUSA;
    case PC_ALERTA:   return TM_ALERTA;
    case PC_CHUVA:    return TM_CHUVA;
    case PC_FRIO:     return TM_FRIO;
    case PC_AMOR:     return TM_AMOR;
    case PC_AGUA:     return TM_AGUA;
    case PC_BUILD:    return TM_BUILD;
    case PC_OCULOS:   return TM_OCULOS;
    case PC_SONO:      return TM_SONO;
    case PC_DUVIDA:    return TM_DUVIDA;
    case PC_SURPRESA:  return TM_SURPRESA;
    case PC_BUSCA:     return TM_BUSCA;
    case PC_ALONGA:    return TM_ALONGA;
    case PC_PRONTO_IA: return TM_PRONTO_IA;
    case PC_TROFEU:    return TM_TROFEU;
    case PC_PISCADA:   return TM_PISCADA;
    case PC_TRISTE:    return TM_TRISTE;
    default:           return TM_VIVO;
  }
}

static void resolveMoodAndFooter(const UiState &s, TomFrame &ctx) {
  const char *label = nullptr;

  if (s.phase != PH_IDLE) {
    if (s.celebrate) {
      ctx.mood = TM_FESTA;
      label = (s.dailyGoal && s.today >= s.dailyGoal) ? metaOkLabel() : moodDefLabel(TM_FESTA);
    } else if (!s.running) {
      ctx.mood = TM_PAUSA;
      label = tr("PAUSADO", "PAUSED", "PAUSADO");
    } else if (s.phase == PH_WORK) {
      if (s.pcMood == PC_DISTR || s.pcMood == PC_ALERTA || s.pcMood == PC_CALL ||
          s.pcMood == PC_AGUA || s.pcMood == PC_BUILD || s.pcMood == PC_ALONGA ||
          s.pcMood == PC_PRONTO_IA) {
        ctx.mood = mapPcMood(s.pcMood);
        label = (s.pcHint && s.pcHint[0]) ? s.pcHint : moodDefLabel(ctx.mood);
      } else {
        ctx.mood = TM_FOCO;
        uint8_t act = s.activity < ACT_COUNT ? s.activity : ACT_READ;
        label = uiActivityLabel(act);
      }
    } else if (s.pcMood == PC_AGUA || s.pcMood == PC_ALONGA) {
      ctx.mood = mapPcMood(s.pcMood);
      label = (s.pcHint && s.pcHint[0]) ? s.pcHint : moodDefLabel(ctx.mood);
    } else {
      ctx.mood = TM_PAUSA;
      label = uiPhaseLabel(s.phase);
    }

    uint32_t secs = (s.remainingMs + 999u) / 1000u;
    unsigned m = (unsigned)(secs / 60u);
    if (m > 99u) m = 99u;
    unsigned sec = (unsigned)(secs % 60u);
    snprintf_P(ctx.clock, sizeof ctx.clock, PSTR("%02u:%02u"), m, sec);
    ctx.progPct = (s.totalMs && s.remainingMs < s.totalMs)
                  ? (uint8_t)((uint32_t)(s.totalMs - s.remainingMs) * 100u / s.totalMs)
                  : 0;
  } else {
    if (s.pcMood != PC_NONE) {
      ctx.mood = mapPcMood(s.pcMood);
      label = (s.pcHint && s.pcHint[0]) ? s.pcHint : moodDefLabel(ctx.mood);
    } else {
      bool showWx = s.weatherOn && s.wx.ok;
      bool rain = showWx && (s.wx.rainIn > 0 || (s.wx.code >= 51 && s.wx.code <= 67) ||
                             (s.wx.code >= 80 && s.wx.code <= 82) || s.wx.code >= 95);
      bool cold = showWx && (((s.wx.code >= 71 && s.wx.code <= 77) || s.wx.code == 85 || s.wx.code == 86) ||
                             uiTempC(s, s.wx.t) <= 12.0f);
      bool hot = showWx && uiTempC(s, s.wx.t) >= 31.0f;
      bool night = s.nightMode ? (s.nightMode == 2) : (s.timeOk && (s.now.tm_hour >= 22 || s.now.tm_hour < 6));
      uint8_t sec60 = s.timeOk ? (uint8_t)(s.now.tm_sec % 60) : (uint8_t)((s.ms / 1000u) % 60u);

      if (s.celebrate || (s.dailyGoal && s.today >= s.dailyGoal)) {
        ctx.mood = TM_FESTA;
        label = metaOkLabel();
      } else if (night) {
        ctx.mood = TM_DORMINDO;
        label = tr("NOITE", "NIGHT", "NOCHE");
      } else if (rain && sec60 < (s.wx.rainIn > 0 ? 24u : 12u)) {
        ctx.mood = TM_CHUVA;
        label = moodDefLabel(TM_CHUVA);
      } else if (!rain && cold && sec60 < 12u) {
        ctx.mood = TM_FRIO;
        label = moodDefLabel(TM_FRIO);
      } else if (!rain && hot && sec60 < 12u) {
        ctx.mood = TM_QUENTE;
        label = moodDefLabel(TM_QUENTE);
      } else if (sec60 >= 36u && sec60 < 40u) {
        ctx.mood = TM_PISCADA;
        label = moodDefLabel(TM_PISCADA);
      } else {
        ctx.mood = TM_VIVO;
        label = moodDefLabel(TM_VIVO);
      }
    }

    if (s.pcMood != PC_NONE && s.pcProg >= 1 && s.pcProg <= 101) {
      ctx.progPct = (uint8_t)(s.pcProg - 1);
    } else if (s.dailyGoal) {
      uint16_t p = (uint16_t)((uint32_t)s.today * 100u / s.dailyGoal);
      ctx.progPct = p > 100u ? 100u : (uint8_t)p;
    } else {
      ctx.progPct = 25;
    }

    if (s.timeOk) {
      snprintf_P(ctx.clock, sizeof ctx.clock, PSTR("%02d:%02d"), displayHour(s), s.now.tm_min);
    } else {
      strcpy_P(ctx.clock, PSTR("--:--"));
    }
  }

  copyUtf8Safe(ctx.label, sizeof ctx.label, label ? label : "");
}

static void computeFrame(TomFrame &ctx, uint32_t tick) {
  MoodSpec sp;
  memcpy_P(&sp, &MOOD_SPEC[ctx.mood], sizeof sp);

  ctx.tick = tick;
  ctx.t = (tick % 40u) / 40.0f;
  ctx.mouthMood = ctx.mood;
  ctx.accMood = ctx.mood;
  ctx.mouthMorph = 1.0f;
  ctx.accAlpha = 1.0f;
  ctx.petalMidScale = ctx.mood == TM_IA ? 0.0f : 1.0f;

  ctx.bg = sp.bg;
  ctx.barCol = sp.barCol;
  ctx.night = ctx.mood == TM_DORMINDO;
  ctx.corTraco = ctx.night ? TRACO_NOITE : OLHO_DIA;
  ctx.corSobranc = ctx.night ? SOBRANC_NOITE : mix(ctx.bg, SOBRANC_BASE, 0.72f);
  ctx.hasCheek = sp.cheekMix > 0;
  if (ctx.hasCheek) ctx.corBochecha = mix(ctx.bg, BOCHECHA_CORAL, sp.cheekMix / 100.0f);
  ctx.cFolha = ctx.mood == TM_QUENTE ? FOLHA_QUENTE : (ctx.night ? FOLHA_NOITE : FOLHA_FLAT);
  ctx.cCaule = ctx.mood == TM_QUENTE ? CAULE_QUENTE : (ctx.night ? CAULE_NOITE : CAULE_FLAT);
  ctx.corTxt = ctx.night ? TXT_NOITE : TXT_DIA;
  ctx.corTrilho = ctx.night ? TRILHO_NOITE : TRILHO_DIA;

  float ang = ctx.t * 2.0f * K_PI;
  ctx.s1 = sinf(ang);
  ctx.s2 = sinf(ang * 2.0f);
  ctx.a2 = fabsf(ctx.s2);

  ctx.gx = 0.0f;
  ctx.gy = 0.0f;
  ctx.bobX = 0.0f;
  ctx.bobY = ctx.s1 * 2.2f;
  ctx.bopMus = 0.0f;
  ctx.iaEnergia = 0.0f;
  ctx.iaAha = false;

  ctx.sway = ctx.s1 * 3.5f;
  ctx.elevExt = (float)sp.elevExt;
  ctx.elevInt = (float)sp.elevInt;
  ctx.spread = (float)sp.spread;
  ctx.cauleDx = ctx.sway * 0.40f;
  ctx.cauleDy = (float)sp.cauleDy;

  switch (ctx.mood) {
    case TM_VIVO:
      if (ctx.t < 0.30f) {
        float u = easeIO(ctx.t / 0.30f);
        ctx.gx = u * 6.0f;
        ctx.gy = -u * 2.5f;
      } else if (ctx.t < 0.65f) {
        float u = easeIO((ctx.t - 0.30f) / 0.35f);
        ctx.gx = lerpf(6.0f, -6.0f, u);
        ctx.gy = lerpf(-2.5f, 1.5f, u);
      } else {
        float u = easeIO((ctx.t - 0.65f) / 0.35f);
        ctx.gx = lerpf(-6.0f, 0.0f, u);
        ctx.gy = lerpf(1.5f, 0.0f, u);
      }
      ctx.bobY = -ctx.s1 * 2.0f;
      break;

    case TM_FOCO: {
      float u = (tick % 20u) / 20.0f;
      ctx.gx = ctx.t < 0.80f ? lerpf(-6.0f, 6.0f, easeIO(u)) : lerpf(6.0f, 0.0f, (ctx.t - 0.80f) / 0.20f);
      ctx.gy = 2.0f;
      ctx.bobY = ctx.s1 * 1.2f;
      ctx.cauleDx = ctx.s1 * 2.0f;
      break;
    }

    case TM_BRONCA: {
      float trem = sinf(ctx.t * 16.0f * K_PI) * 2.0f;
      float calTrem = sinf(ctx.t * 14.0f * K_PI) * 1.8f;
      ctx.bobX = trem;
      ctx.bobY = cosf(ctx.t * 12.0f * K_PI) * 1.5f - 1.5f;
      ctx.gx = trem * 0.35f;
      ctx.gy = 1.5f;
      ctx.elevExt += calTrem;
      ctx.elevInt -= calTrem;
      ctx.cauleDx = calTrem * 0.8f;
      break;
    }

    case TM_MUSICA:
      ctx.bopMus = ctx.a2;
      ctx.bobX = ctx.s1 * 4.5f;
      ctx.bobY = -ctx.bopMus * 5.5f;
      ctx.gx = ctx.s1 * 3.5f;
      ctx.gy = -1.5f;
      ctx.elevExt = -ctx.bopMus * 10.0f + ctx.s2 * 2.5f;
      ctx.elevInt = -ctx.bopMus * 6.0f;
      ctx.spread = ctx.bopMus * 5.0f;
      ctx.cauleDx = ctx.s2 * 3.5f;
      break;

    case TM_IA:
      if (ctx.t < 0.48f) {
        ctx.iaEnergia = 0.25f + 0.20f * (ctx.t / 0.48f);
        ctx.gx = 5.5f;
        ctx.gy = -5.5f;
      } else {
        float u = (ctx.t - 0.48f) / 0.52f;
        float s1 = clampf(u * 1.35f, 0.0f, 1.0f);
        float s2 = easeIO(clampf(u * 1.8f, 0.0f, 1.0f));
        ctx.iaEnergia = 0.45f + 0.55f * sinf(s1 * K_PI * 0.5f);
        ctx.gx = lerpf(5.5f, 0.0f, s2);
        ctx.gy = lerpf(-5.5f, -1.0f, s2);
      }
      ctx.iaAha = ctx.t >= 0.50f;
      ctx.bobY = -ctx.iaEnergia * 2.8f;
      ctx.elevExt = -2.0f * ctx.iaEnergia;
      ctx.elevInt = 6.0f * ctx.iaEnergia;
      ctx.spread = 11.0f * ctx.iaEnergia;
      ctx.cauleDy = -3.0f * ctx.iaEnergia;
      ctx.cauleDx = ctx.s1 * 1.5f;
      break;

    case TM_FESTA:
      ctx.bobY = -ctx.a2 * 9.0f + 2.0f;
      ctx.bobX = ctx.s1 * 4.0f;
      ctx.elevExt -= 14.0f * ctx.a2;
      ctx.elevInt -= 7.0f * ctx.a2;
      ctx.spread += 11.0f * ctx.a2;
      ctx.cauleDy = -3.0f * ctx.a2;
      break;

    case TM_QUENTE: {
      float wilt = 17.0f + ctx.s1 * 2.0f;
      ctx.bobY = 4.0f + ctx.s1 * 2.0f;
      ctx.gy = 3.0f;
      ctx.elevExt = wilt;
      ctx.elevInt = wilt * 0.82f;
      break;
    }

    case TM_DORMINDO: {
      float breath = ctx.s1 * 2.4f;
      ctx.bobY = 3.0f + ctx.s1 * 2.2f;
      ctx.elevExt += breath;
      ctx.elevInt += breath;
      break;
    }

    case TM_CALL:
      ctx.bobX = ctx.s1 * 2.0f;
      ctx.bobY = ctx.s2 * 1.5f;
      ctx.gx = ctx.bobX * 0.5f;
      ctx.cauleDx = ctx.s2 * 2.0f;
      break;

    case TM_PAUSA:
      ctx.bobY = ctx.s1 * 2.0f;
      ctx.sway *= 0.7f;
      break;

    case TM_ALERTA:
      ctx.bobY = -ctx.a2 * 3.0f;
      ctx.gy = -1.5f;
      ctx.elevExt -= ctx.a2 * 2.0f;
      ctx.cauleDy = -3.0f * ctx.a2;
      break;

    case TM_CHUVA:
      ctx.gx = ctx.s1 * 4.0f;
      ctx.gy = -1.5f;
      ctx.bobY = -ctx.s1 * 1.5f;
      break;

    case TM_FRIO:
      ctx.bobX = sinf(ctx.t * 20.0f * K_PI) * 1.6f;
      ctx.bobY = 2.0f + cosf(ctx.t * 16.0f * K_PI) * 0.8f;
      ctx.gx = ctx.bobX * 0.4f;
      ctx.cauleDx = sinf(ctx.t * 20.0f * K_PI) * 1.2f;
      break;

    case TM_AMOR:
      ctx.bobY = -ctx.a2 * 4.5f;
      ctx.bobX = ctx.s1 * 2.5f;
      ctx.sway *= 1.6f;
      ctx.elevExt -= 4.0f * ctx.a2;
      break;

    case TM_AGUA:
      ctx.gx = 2.0f + 2.5f * (0.5f + 0.5f * ctx.s1);
      ctx.gy = 1.5f;
      ctx.bobY = -ctx.s1 * 2.0f;
      break;

    case TM_BUILD:
      ctx.gx = ctx.s1 * 5.0f;
      ctx.gy = 1.0f;
      ctx.bobY = ctx.s2 * 1.4f;
      ctx.cauleDx = ctx.s2 * 2.5f;
      break;

    case TM_OCULOS:
      ctx.bobX = ctx.s1 * 3.0f;
      ctx.bobY = -ctx.a2 * 2.0f;
      ctx.sway *= 0.8f;
      break;

    case TM_SONO:
      ctx.bobY = 2.5f + ctx.s1 * 2.4f;
      ctx.gy = 2.0f;
      ctx.elevExt += ctx.s1 * 1.8f;
      ctx.elevInt += ctx.s1 * 1.6f;
      break;

    case TM_DUVIDA:
      ctx.gx = 4.0f + ctx.s1 * 1.8f;
      ctx.gy = -2.5f;
      ctx.bobY = ctx.s1 * 1.5f;
      ctx.cauleDx = 5.0f + ctx.s1 * 2.0f;
      break;

    case TM_SURPRESA:
      ctx.bobY = -ctx.a2 * 5.0f;
      ctx.gy = -1.5f;
      ctx.elevExt -= 4.0f * ctx.a2;
      ctx.elevInt -= 2.5f * ctx.a2;
      ctx.spread += 4.0f * ctx.a2;
      ctx.cauleDy -= 2.0f * ctx.a2;
      break;

    case TM_BUSCA:
      ctx.gx = ctx.s1 * 5.0f;
      ctx.gy = 1.5f;
      ctx.bobY = ctx.s1 * 1.4f;
      break;

    case TM_ALONGA: {
      float stretch = 0.5f - 0.5f * cosf(ctx.t * 2.0f * K_PI);
      ctx.bobY = -stretch * 6.0f;
      ctx.elevExt -= stretch * 8.0f;
      ctx.elevInt -= stretch * 5.0f;
      ctx.spread += stretch * 6.0f;
      ctx.cauleDy -= stretch * 3.0f;
      break;
    }

    case TM_PRONTO_IA:
      ctx.bobY = -ctx.a2 * 3.5f;
      ctx.gx = 2.0f;
      ctx.gy = -1.5f;
      ctx.cauleDx = ctx.s2 * 2.5f;
      break;

    case TM_TROFEU:
      ctx.bobX = ctx.s1 * 2.5f;
      ctx.bobY = -ctx.a2 * 4.5f;
      ctx.elevExt -= 3.0f * ctx.a2;
      ctx.spread += 3.0f * ctx.a2;
      break;

    case TM_PISCADA:
      ctx.bobY = -ctx.s1 * 2.0f;
      ctx.gx = 1.5f;
      ctx.gy = -0.5f;
      break;

    case TM_TRISTE:
      ctx.bobY = 2.0f + ctx.s1 * 1.8f;
      ctx.gy = 2.0f;
      ctx.elevExt += ctx.s1 * 1.5f;
      ctx.elevInt += ctx.s1 * 1.2f;
      break;

    default:
      break;
  }

  ctx.calCx = 120.0f + ctx.bobX * 0.45f;
  ctx.calCy = 18.0f + ctx.bobY * 0.35f;
  ctx.fx = 120.0f + ctx.bobX + ctx.gx * 0.7f;
  ctx.fy = 136.0f + ctx.bobY + ctx.gy * 0.45f;

  float blink = 1.0f;
  if (sp.blinkDur) {
    float t0 = sp.blinkT0 * 0.01f, dur = sp.blinkDur * 0.01f;
    if (ctx.t > t0 && ctx.t < t0 + dur) {
      blink = fmaxf(sp.blinkMin * 0.01f, fabsf(cosf(((ctx.t - t0) / dur) * K_PI)));
    }
  }

  ctx.eyeType = sp.eyeType;
  ctx.winkR = (ctx.mood == TM_PISCADA) ? 1u : 0u;
  ctx.winkArcH = 12.5f;
  ctx.eyeW = (float)sp.eyeW;
  ctx.eyeH = sp.eyeH2 * 0.5f;
  ctx.eyeY = ctx.fy + (float)sp.eyeDy;
  ctx.eyeCut = sp.eyeCut / 100.0f;
  ctx.eyeCutR = (ctx.mood == TM_DUVIDA) ? 0.0f : ctx.eyeCut;
  ctx.eyeTilt = sp.eyeTilt2 * 0.5f;
  ctx.eyeLw = sp.eyeLw10 * 0.1f;

  ctx.browLyE = ctx.fy + (float)sp.browLyE;
  ctx.browLyD = ctx.fy + (float)sp.browLyD;
  ctx.browRyE = ctx.fy + (float)sp.browRyE;
  ctx.browRyD = ctx.fy + (float)sp.browRyD;
  ctx.browW = (float)sp.browW;
  ctx.browLArc = sp.browLArc10 * 0.1f;
  ctx.browRArc = sp.browRArc10 * 0.1f;
  ctx.browLw = sp.browLw10 * 0.1f;

  if (ctx.mood == TM_MUSICA) {
    float eyLift = -ctx.bopMus * 3.0f;
    if (ctx.t > 0.25f && ctx.t < 0.65f) {
      ctx.eyeType = 1;
      ctx.eyeW = 28.0f;
      ctx.eyeH = 12.5f;
      ctx.eyeY = ctx.fy + 4.0f;
    } else {
      ctx.eyeH = 36.0f + ctx.bopMus * 2.5f;
    }
    ctx.browLyE += eyLift;
    ctx.browLyD += eyLift;
    ctx.browRyE += eyLift;
    ctx.browRyD += eyLift;
  } else if (ctx.mood == TM_IA && ctx.iaAha) {
    ctx.eyeW = 31.0f;
    ctx.eyeH = 37.0f * blink;
    ctx.eyeY = ctx.fy - 2.0f;
    ctx.browLyE = ctx.browLyD = ctx.browRyE = ctx.browRyD = ctx.fy - 34.0f;
    ctx.browLArc = ctx.browRArc = -5.5f;
  } else if (ctx.eyeType == 0) {
    ctx.eyeH *= blink;
  }
}

static void blendPose(TomFrame &dst, const TomSnap &A, const TomFrame &B, float u) {
  float e = easeIO(u);
  float dip = sinf(u * K_PI);
  float open = fabsf(cosf(u * K_PI));

  dst.bg = mix(A.bg, B.bg, e);
  dst.barCol = mix(A.barCol, B.barCol, e);
  dst.corTraco = mix(A.corTraco, B.corTraco, e);
  dst.corSobranc = mix(A.corSobranc, B.corSobranc, e);
  dst.cFolha = mix(A.cFolha, B.cFolha, e);
  dst.cCaule = mix(A.cCaule, B.cCaule, e);
  dst.corTxt = mix(A.corTxt, B.corTxt, e);
  dst.corTrilho = mix(A.corTrilho, B.corTrilho, e);
  dst.progPct = (uint8_t)lroundf(lerpf((float)A.progPct, (float)B.progPct, e));

  if (A.hasCheek && B.hasCheek) {
    dst.hasCheek = true;
    dst.corBochecha = mix(A.corBochecha, B.corBochecha, e);
  } else if (A.hasCheek) {
    dst.hasCheek = e < 0.85f;
    dst.corBochecha = mix(A.corBochecha, dst.bg, easeIO(clampf(e / 0.85f, 0.0f, 1.0f)));
  } else if (B.hasCheek) {
    dst.hasCheek = e > 0.15f;
    dst.corBochecha = mix(dst.bg, B.corBochecha, easeIO(clampf((e - 0.15f) / 0.85f, 0.0f, 1.0f)));
  } else {
    dst.hasCheek = false;
  }

  dst.fx = lerpf(A.fx, B.fx, e);
  dst.fy = lerpf(A.fy, B.fy, e) + 3.5f * dip;
  dst.bobX = lerpf(A.bobX, B.bobX, e);
  dst.bobY = lerpf(A.bobY, B.bobY, e) + 3.5f * dip;
  dst.gx = lerpf(A.gx, B.gx, e);
  dst.gy = lerpf(A.gy, B.gy, e);
  dst.bopMus = lerpf(A.bopMus, B.bopMus, e);
  dst.iaEnergia = lerpf(A.iaEnergia, B.iaEnergia, e);
  dst.petalMidScale = lerpf(A.petalMidScale, B.petalMidScale, e);

  dst.calCx = lerpf(A.calCx, B.calCx, e);
  dst.calCy = lerpf(A.calCy, B.calCy, e) + 2.5f * dip;
  dst.sway = lerpf(A.sway, B.sway, e);
  dst.elevExt = lerpf(A.elevExt, B.elevExt, e) + 3.5f * dip;
  dst.elevInt = lerpf(A.elevInt, B.elevInt, e) + 2.0f * dip;
  dst.spread = lerpf(A.spread, B.spread, e) - 2.0f * dip;
  dst.cauleDx = lerpf(A.cauleDx, B.cauleDx, e);
  dst.cauleDy = lerpf(A.cauleDy, B.cauleDy, e) + 1.5f * dip;

  dst.browLyE = lerpf(A.browLyE, B.browLyE, e) + 3.5f * dip;
  dst.browLyD = lerpf(A.browLyD, B.browLyD, e) + 3.5f * dip;
  dst.browRyE = lerpf(A.browRyE, B.browRyE, e) + 3.5f * dip;
  dst.browRyD = lerpf(A.browRyD, B.browRyD, e) + 3.5f * dip;
  dst.browW = lerpf(A.browW, B.browW, e);
  dst.browLArc = lerpf(A.browLArc, B.browLArc, e);
  dst.browRArc = lerpf(A.browRArc, B.browRArc, e);
  dst.browLw = lerpf(A.browLw, B.browLw, e);

  dst.eyeW = lerpf(A.eyeW, B.eyeW, e);
  dst.eyeY = lerpf(A.eyeY, B.eyeY, e) + 3.5f * dip;
  dst.winkR = (u < 0.5f) ? A.winkR : B.winkR;
  dst.winkArcH = 12.5f * open;
  if (A.eyeType == 0 && B.eyeType == 0) {
    dst.eyeType = 0;
    dst.eyeH = lerpf(A.eyeH, B.eyeH, e) * fmaxf(0.14f, open);
    dst.eyeCut = lerpf(A.eyeCut, B.eyeCut, e);
    dst.eyeCutR = lerpf(A.eyeCutR, B.eyeCutR, e);
    dst.eyeTilt = lerpf(A.eyeTilt, B.eyeTilt, e);
    dst.eyeLw = lerpf(A.eyeLw, B.eyeLw, e);
  } else if (A.eyeType != 0 && B.eyeType != 0) {
    float sA = (A.eyeType == 1) ? -A.eyeH : A.eyeH;
    float sB = (B.eyeType == 1) ? -B.eyeH : B.eyeH;
    float sCur = lerpf(sA, sB, e);
    dst.eyeType = (sCur <= 0.0f) ? 1 : 2;
    dst.eyeH = fabsf(sCur);
    dst.eyeLw = lerpf(A.eyeLw, B.eyeLw, e);
  } else if (u < 0.5f) {
    dst.eyeType = A.eyeType;
    dst.eyeH = A.eyeType == 0 ? A.eyeH * fmaxf(0.14f, open) : A.eyeH * open;
    dst.eyeCut = A.eyeCut;
    dst.eyeCutR = A.eyeCutR;
    dst.eyeTilt = A.eyeTilt;
    dst.eyeLw = A.eyeType ? A.eyeLw : 5.5f;
  } else {
    dst.eyeType = B.eyeType;
    dst.eyeH = B.eyeType == 0 ? B.eyeH * fmaxf(0.14f, open) : B.eyeH * open;
    dst.eyeCut = B.eyeCut;
    dst.eyeCutR = B.eyeCutR;
    dst.eyeTilt = B.eyeTilt;
    dst.eyeLw = B.eyeType ? B.eyeLw : 5.5f;
  }

  if (u < 0.5f) {
    dst.mouthMood = (TomMood)A.mood;
    dst.iaAha = A.iaAha != 0;
    dst.t = A.t;
    dst.s1 = A.s1;
    dst.s2 = A.s2;
    dst.a2 = A.a2;
    dst.tick = A.tick;
    dst.mouthMorph = clampf(1.0f - u * 2.0f, 0.0f, 1.0f);
  } else {
    dst.mouthMood = B.mood;
    dst.iaAha = B.iaAha;
    dst.t = B.t;
    dst.s1 = B.s1;
    dst.s2 = B.s2;
    dst.a2 = B.a2;
    dst.tick = B.tick;
    dst.mouthMorph = clampf((u - 0.5f) * 2.0f, 0.0f, 1.0f);
  }

  if (A.mood == (uint8_t)B.mood) {
    dst.accMood = B.mood;
    dst.accAlpha = 1.0f;
  } else if (u < 0.45f) {
    dst.accMood = (TomMood)A.mood;
    dst.accAlpha = clampf(1.0f - u / 0.45f, 0.0f, 1.0f);
  } else if (u <= 0.55f) {
    dst.accMood = B.mood;
    dst.accAlpha = 0.0f;
  } else {
    dst.accMood = B.mood;
    dst.accAlpha = clampf((u - 0.55f) / 0.45f, 0.0f, 1.0f);
  }
}

static void paintDirtyScene(const TomFrame &ctx) {
  for (int i = 0; i < 4; i++) {
    DirtyBox b;
    memcpy_P(&b, &MOOD_DIRTY[ctx.mood][i], sizeof b);
    if (!b.w) break;
    uiPaint(false, b.x, b.y, b.w, b.h, drawScene, (void *)&ctx);
  }
}

}  // namespace

void themeTomatinho(const UiState &s, bool full) {
  static const uint32_t TRANS_MS = 400u;
  static uint8_t lastMood = 0xFF;
  static uint32_t lastTick = 0xFFFFFFFFu;
  static uint32_t lastMs = 0;
  static TomSnap lastDrawn;
  static TomSnap transFrom;
  static uint8_t lastProg = 0xFF;
  static char lastLabel[28] = "";
  static char lastClock[8] = "";
  static uint32_t transStartMs = 0;
  static bool transActive = false;

  TomFrame ctx;
  memset(&ctx, 0, sizeof ctx);
  resolveMoodAndFooter(s, ctx);

  bool moodChanged = full || lastMood >= TM_COUNT || (uint8_t)ctx.mood != lastMood;
  if (full || lastMood >= TM_COUNT) {
    transActive = false;
  } else if ((uint8_t)ctx.mood != lastMood) {
    if (s.ms != lastMs) {
      transFrom = lastDrawn;
      transStartMs = s.ms;
      transActive = true;
    } else {
      transActive = false;
    }
  }

  float transU = 1.0f;
  if (transActive) {
    uint32_t rawEl = s.ms - transStartMs;
    if (rawEl >= TRANS_MS - 50u) {
      transActive = false;
      moodChanged = true;
    } else {
      transU = (float)(rawEl + 50u) / (float)TRANS_MS;
    }
  }

  bool calm = !transActive && (ctx.mood == TM_DORMINDO || ctx.mood == TM_PAUSA);
  uint32_t tick = calm ? (s.ms / 100u) * 2u : (s.ms / 50u);
  computeFrame(ctx, tick);
  if (transActive) {
    TomFrame target = ctx;
    blendPose(ctx, transFrom, target, transU);
  }

  lastMs = s.ms;
  lastDrawn = snapOf(ctx);

  if (full || lastMood >= TM_COUNT || moodChanged || transActive) {
    uiPaint(full, 0, 0, 240, 240, paintAll, &ctx);
    lastMood = (uint8_t)ctx.mood;
    lastTick = tick;
    lastProg = ctx.progPct;
    strcpy(lastLabel, ctx.label);
    strcpy(lastClock, ctx.clock);
    return;
  }

  if (tick != lastTick) {
    paintDirtyScene(ctx);
    lastTick = tick;
  }

  if (ctx.progPct != lastProg || strcmp(ctx.label, lastLabel) != 0 || strcmp(ctx.clock, lastClock) != 0) {
    uiPaint(false, 0, 214, 240, 26, drawFooter, &ctx);
    lastProg = ctx.progPct;
    strcpy(lastLabel, ctx.label);
    strcpy(lastClock, ctx.clock);
  }
}
