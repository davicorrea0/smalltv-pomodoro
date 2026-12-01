#pragma once

#include <math.h>
#include <stdint.h>
#include <time.h>

inline int calendarYearDays(int year) {
  return 365 + (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

inline int isoWeek(const tm &date) {
  const int year = date.tm_year + 1900;
  // A quinta-feira determina o ano ISO. A primeira quinta-feira está na semana 1.
  int thursday = date.tm_yday + 3 - (date.tm_wday + 6) % 7;
  if (thursday < 0) thursday += calendarYearDays(year - 1);
  else if (thursday >= calendarYearDays(year)) return 1;
  return 1 + thursday / 7;
}

struct MoonPhase {
  uint8_t phase, percent;
};

inline MoonPhase moonForDate(const tm &date) {
  // Dias desde J2000.0 (2000-01-01 ao meio-dia), usando o meio-dia da data civil.
  const int y = date.tm_year + 1899;
  const int leapDays = y / 4 - y / 100 + y / 400;
  const int days = 365 * (y - 1999) + leapDays - (1999 / 4 - 1999 / 100 + 1999 / 400) + date.tm_yday;
  // Argumentos médios de Meeus, em graus. Mantém os maiores termos periódicos da
  // longitude lunar e a equação do centro do Sol para estimar a elongação.
  constexpr float rad = 0.01745329252f;
  float d = fmodf(297.8502f + 12.190749f * days, 360.0f);
  if (d < 0) d += 360;
  const float m = fmodf(357.5291f + 0.9856003f * days, 360.0f);
  const float mp = fmodf(134.9634f + 13.064993f * days, 360.0f);
  float angle = d + 6.289f * sinf(mp * rad) + 1.274f * sinf((2 * d - mp) * rad)
                + 0.658f * sinf(2 * d * rad) + 0.214f * sinf(2 * mp * rad)
                - 2.100f * sinf(m * rad);
  if (angle < 0) angle += 360;
  return {uint8_t(int((angle + 22.5f) / 45) % 8),
          uint8_t(50.5f - 50.0f * cosf(angle * rad))};
}
