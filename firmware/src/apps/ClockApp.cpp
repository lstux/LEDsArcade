#include "ClockApp.h"
#include <time.h>

bool ClockApp::timeValid() {
  time_t t = time(nullptr);
  return t > 1700000000;  // après nov. 2023 : l'heure a été réglée
}

static const uint32_t INFO_MS = 4000;  // durée de chaque information

// Couleur de la température : bleu (froid) → vert → rouge (chaud).
static RGB tempColor(float t) {
  float k = (t + 5) / 40;  // -5 °C … 35 °C
  if (k < 0) k = 0;
  if (k > 1) k = 1;
  return hsv((uint8_t)(170 - k * 170), 220, 255);
}

int ClockApp::infos(Info* out, const char* date) const {
  int n = 0;
  if (cfg_.showDate) {
    snprintf(out[n].text, sizeof out[n].text, "%s", date);
    out[n].color = RGB::hex(cfg_.dateColor);
    out[n++].arrow = -2;
  }
  if (!cfg_.showEnv) return n;
  if (env_.hasTemp) {
    const float t = env_.tempC;
    if (t > -10 && t < 100) snprintf(out[n].text, sizeof out[n].text, "%.1f\x01" "C", t);
    else snprintf(out[n].text, sizeof out[n].text, "%d\x01" "C", (int)lroundf(t));
    out[n].color = tempColor(t);
    out[n++].arrow = -2;
  }
  if (env_.hasHum) {
    snprintf(out[n].text, sizeof out[n].text, "%d%%", (int)lroundf(env_.hum));
    out[n].color = RGB(60, 180, 255);
    out[n++].arrow = -2;
  }
  if (env_.hasPress) {
    snprintf(out[n].text, sizeof out[n].text, "%d", (int)lroundf(env_.pressHpa));
    out[n].color = RGB(200, 200, 200);
    out[n++].arrow = env_.trendValid ? (int8_t)trendDir(env_) : -2;
  }
  return n;
}

bool ClockApp::pick(Info& out, const char* date) const {
  Info all[4];
  const int n = infos(all, date);
  if (!n) return false;
  out = all[(now_ / INFO_MS) % n];
  return true;
}

int ClockApp::infoWidth(const Info& i) {
  return Display::textWidth(i.text) + (i.arrow > -2 ? 4 : 0);
}

void ClockApp::drawInfo(Display& d, int x, int y, const Info& i) {
  x += d.drawText(x, y, i.text, i.color);
  if (i.arrow > -2) {
    static const char* const A[3] = {"\x03", "\x04", "\x02"};
    static const RGB C[3] = {RGB(255, 120, 0), RGB(120, 120, 120), RGB(0, 220, 90)};
    d.drawText(x + 1, y, A[i.arrow + 1], C[i.arrow + 1]);
  }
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

  Info info;
  const bool hasInfo = pick(info, date);

  // --- Grande horloge 5x7
  if (W >= 25 && H >= 7) {
    const bool withDate = hasInfo && H >= 14;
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
    if (withDate) drawInfo(d, (W - infoWidth(info)) / 2, y0 + 9, info);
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
    const bool withDate = hasInfo && H >= 11;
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
    if (withDate) drawInfo(d, (W - infoWidth(info)) / 2, y0 + 6, info);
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
  char line[64];
  int len = snprintf(line, sizeof line, "%02d:%02d", hh, mm);
  Info all[4];
  const int n = infos(all, date);
  for (int i = 0; i < n && len < (int)sizeof line - 20; i++)
    len += snprintf(line + len, sizeof line - len, "  %s", all[i].text);
  (void)dcol;
  int lw = Display::textWidth(line) + W;
  int x = W - ((int)scroll_ % lw);
  d.drawText(x, (H - 5) / 2, line, col);
}
