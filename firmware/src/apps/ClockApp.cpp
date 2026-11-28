#include "ClockApp.h"
#include <time.h>

bool ClockApp::timeValid() {
  time_t t = time(nullptr);
  return t > 1700000000;  // après nov. 2023 : l'heure a été réglée
}

void ClockApp::update(uint32_t dt, uint32_t now) {
  now_ = now;
  scroll_ += dt * 0.02f;  // 20 px/s pour le défilement
}

void ClockApp::handleInput(const InputEvent& e) {
  if (e.phase == Phase::PRESS && (e.key == Key::ACTION || e.key == Key::SELECT)) dateFirst_ = !dateFirst_;
}

void ClockApp::render(Display& d) {
  d.clear();
  const int W = d.width(), H = d.height();
  const RGB col = RGB::hex(cfg_.color);
  const RGB dcol = RGB::hex(cfg_.dateColor);

  if (!timeValid()) {
    const char* s = "--:--";
    int tw = Display::textWidth(s);
    if (tw <= W) d.drawText((W - tw) / 2, (H - 5) / 2, s, col.scaled(120));
    else d.drawText(W - ((int)scroll_ % (tw + W)), (H - 5) / 2, s, col.scaled(120));
    return;
  }

  time_t t = time(nullptr);
  struct tm tm;
  localtime_r(&t, &tm);
  int hh = tm.tm_hour;
  if (!cfg_.h24) {
    hh %= 12;
    if (hh == 0) hh = 12;
  }
  const int mm = tm.tm_min;
  const bool colon = !cfg_.blinkColon || (tm.tm_sec % 2 == 0);
  char date[8];
  snprintf(date, sizeof date, "%02d/%02d", tm.tm_mday, tm.tm_mon + 1);
  char hm[8];
  snprintf(hm, sizeof hm, "%02d%c%02d", hh, colon ? ':' : ' ', mm);

  // --- Grande horloge 5x7
  if (W >= 25 && H >= 7) {
    const bool withDate = cfg_.showDate && H >= 14;
    const int blockH = withDate ? 7 + 2 + 5 : 7;
    const int y0 = (H - blockH) / 2;
    const int x0 = (W - 25) / 2;
    int x = x0;
    x += d.drawBigDigit(x, y0, hh / 10, col) + 1;
    x += d.drawBigDigit(x, y0, hh % 10, col) + 1;
    if (colon) {
      d.setPixel(x, y0 + 2, col);
      d.setPixel(x, y0 + 4, col);
    }
    x += 2;
    x += d.drawBigDigit(x, y0, mm / 10, col) + 1;
    d.drawBigDigit(x, y0, mm % 10, col);
    if (withDate) {
      int tw = Display::textWidth(date);
      d.drawText((W - tw) / 2, y0 + 9, date, dcol);
    }
    // Barre des secondes sur la dernière ligne si la place le permet.
    if (H >= 16 && y0 + blockH < H - 1) {
      int len = (W * (tm.tm_sec + 1)) / 60;
      for (int i = 0; i < len; i++) d.setPixel(i, H - 1, col.scaled(40));
    }
    return;
  }

  // --- Petite horloge 3x5 sur une ligne
  int tw = Display::textWidth("00:00");
  if (W >= tw && H >= 5) {
    const bool withDate = cfg_.showDate && H >= 11;
    const int blockH = withDate ? 11 : 5;
    const int y0 = (H - blockH) / 2;
    const int x0 = (W - tw) / 2;
    // Rendu chiffre par chiffre pour que le ':' clignotant ne décale rien.
    char buf[2] = {0, 0};
    int x = x0;
    for (int i = 0; i < 5; i++) {
      buf[0] = hm[i];
      if (i == 2) {
        if (colon) d.drawText(x, y0, ":", col);
        x += 2;
      } else {
        d.drawText(x, y0, buf, col);
        x += 4;
      }
    }
    if (withDate) {
      int dw = Display::textWidth(date);
      d.drawText((W - dw) / 2, y0 + 6, date, dcol);
    }
    return;
  }

  // --- Heures et minutes empilées
  if (W >= 7 && H >= 11) {
    char a[3], b[3];
    snprintf(a, sizeof a, "%02d", hh);
    snprintf(b, sizeof b, "%02d", mm);
    const int y0 = (H - 11) / 2, x0 = (W - 7) / 2;
    d.drawText(x0, y0, a, col);
    d.drawText(x0, y0 + 6, b, colon ? col : col.scaled(160));
    return;
  }

  // --- Défilement (matrices 8x8 et plus petites)
  char line[24];
  snprintf(line, sizeof line, "%02d:%02d  %s", hh, mm, date);
  if (!cfg_.showDate) snprintf(line, sizeof line, "%02d:%02d", hh, mm);
  int lw = Display::textWidth(line) + W;
  int x = W - ((int)scroll_ % lw);
  d.drawText(x, (H - 5) / 2, line, col);
}
