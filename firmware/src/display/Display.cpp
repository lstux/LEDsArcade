#include "Display.h"
#include <Adafruit_NeoPixel.h>
#include "Font.h"
#include "../core/Config.h"

Display display;

RGB hsv(uint8_t h, uint8_t s, uint8_t v) {
  uint8_t region = h / 43;
  uint8_t rem = (h - region * 43) * 6;
  uint8_t p = (v * (255 - s)) >> 8;
  uint8_t q = (v * (255 - ((s * rem) >> 8))) >> 8;
  uint8_t t = (v * (255 - ((s * (255 - rem)) >> 8))) >> 8;
  switch (region) {
    case 0: return RGB(v, t, p);
    case 1: return RGB(q, v, p);
    case 2: return RGB(p, v, t);
    case 3: return RGB(p, q, v);
    case 4: return RGB(t, p, v);
    default: return RGB(v, p, q);
  }
}

RGB blend(RGB a, RGB b, uint8_t t) {
  return RGB(a.r + (((int)b.r - a.r) * t) / 255, a.g + (((int)b.g - a.g) * t) / 255,
             a.b + (((int)b.b - a.b) * t) / 255);
}

static neoPixelType orderType(const String& o) {
  if (o == "RGB") return NEO_RGB;
  if (o == "RBG") return NEO_RBG;
  if (o == "GBR") return NEO_GBR;
  if (o == "BRG") return NEO_BRG;
  if (o == "BGR") return NEO_BGR;
  return NEO_GRB;
}

Display::~Display() { delete strip_; }

void Display::begin(const DisplayCfg& cfg) { reconfigure(cfg); }

void Display::reconfigure(const DisplayCfg& cfg) {
  MappingParams p;
  p.panelW = cfg.panelW;
  p.panelH = cfg.panelH;
  p.tilesX = cfg.tilesX;
  p.tilesY = cfg.tilesY;
  p.serpentine = cfg.serpentine;
  p.startCorner = cfg.startCorner;
  p.vertical = cfg.vertical;
  p.tileSerpentine = cfg.tileSerpentine;
  p.rotation = cfg.rotation;
  p.mirrorX = cfg.mirrorX;
  p.mirrorY = cfg.mirrorY;

  w_ = logicalW(p);
  h_ = logicalH(p);
  map_ = buildMap(p);
  fb_.assign((size_t)w_ * h_, RGB());
  brightness_ = cfg.brightness;
  maxCurrent_ = cfg.maxCurrent;

  uint16_t n = (uint16_t)map_.size();
  neoPixelType type = orderType(cfg.colorOrder) + NEO_KHZ800;
  if (strip_) {
    strip_->clear();
    strip_->show();
    delete strip_;
    strip_ = nullptr;
  }
  strip_ = new Adafruit_NeoPixel(n, cfg.pin, type);
  strip_->begin();
  strip_->clear();
  strip_->show();
}

void Display::setPixel(int x, int y, RGB c) {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
  fb_[(size_t)y * w_ + x] = c;
}

RGB Display::getPixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return RGB();
  return fb_[(size_t)y * w_ + x];
}

void Display::clear(RGB c) { std::fill(fb_.begin(), fb_.end(), c); }

void Display::fade(uint8_t keep) {
  for (auto& p : fb_) p = p.scaled(keep);
}

void Display::drawLine(int x0, int y0, int x1, int y1, RGB c) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    setPixel(x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void Display::drawRect(int x, int y, int w, int h, RGB c) {
  if (w <= 0 || h <= 0) return;
  drawLine(x, y, x + w - 1, y, c);
  drawLine(x, y + h - 1, x + w - 1, y + h - 1, c);
  drawLine(x, y, x, y + h - 1, c);
  drawLine(x + w - 1, y, x + w - 1, y + h - 1, c);
}

void Display::fillRect(int x, int y, int w, int h, RGB c) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) setPixel(i, j, c);
}

// ------------------------------------------------------------------ texte
// Décode un caractère UTF-8 et le ramène à la police (majuscules, accents
// français simplifiés).
static char normalize(const char*& s) {
  uint8_t c = (uint8_t)*s++;
  if (c == 0xC3 && *s) {
    uint8_t d = (uint8_t)*s++;
    d |= 0x20;  // minuscule
    if (d >= 0xA0 && d <= 0xA5) return 'A';
    if (d == 0xA7) return 'C';
    if (d >= 0xA8 && d <= 0xAB) return 'E';
    if (d >= 0xAC && d <= 0xAF) return 'I';
    if (d >= 0xB2 && d <= 0xB6) return 'O';
    if (d >= 0xB9 && d <= 0xBC) return 'U';
    return '?';
  }
  if (c >= 0x80) {  // autre séquence UTF-8 : on la saute
    while (((uint8_t)*s & 0xC0) == 0x80) s++;
    return '?';
  }
  if (c >= 'a' && c <= 'z') c -= 32;
  return (char)c;
}

static const Glyph3* findGlyph(char c) {
  for (const auto& g : FONT3x5)
    if (g.ch == c) return &g;
  return nullptr;
}

static bool isNarrow(char c) { return c == ':' || c == '.' || c == '!' || c == ',' || c == '\''; }

static int glyphWidth(char c) {
  if (c == ' ') return 2;
  return isNarrow(c) ? (c == ',' ? 2 : 1) : 3;
}

int Display::textWidth(const char* s) {
  int w = 0;
  bool first = true;
  while (*s) {
    char c = normalize(s);
    if (!first) w += 1;
    w += glyphWidth(c);
    first = false;
  }
  return w;
}

int Display::drawText(int x, int y, const char* s, RGB color) {
  int cx = x;
  bool first = true;
  while (*s) {
    char c = normalize(s);
    if (!first) cx += 1;
    first = false;
    const Glyph3* g = findGlyph(c);
    int gw = glyphWidth(c);
    if (g && c != ' ') {
      // Pour les glyphes étroits, on ne garde que les colonnes utiles.
      int colStart = 0;
      if (isNarrow(c)) colStart = (c == ',') ? 0 : 1;
      for (int row = 0; row < 5; row++) {
        uint8_t bits = (g->rows >> (3 * (4 - row))) & 7;
        for (int col = 0; col < gw; col++) {
          if (bits & (4 >> (col + colStart))) setPixel(cx + col, y + row, color);
        }
      }
    }
    cx += gw;
  }
  return cx - x;
}

int Display::drawBigDigit(int x, int y, int d, RGB c) {
  if (d < 0 || d > 9) return 5;
  for (int row = 0; row < 7; row++)
    for (int col = 0; col < 5; col++)
      if (DIGITS5x7[d][row] & (0x10 >> col)) setPixel(x + col, y + row, c);
  return 5;
}

// ------------------------------------------------------------------ sortie
void Display::show() {
  if (!strip_) return;
  const size_t n = fb_.size();
  // Estimation du courant : 20 mA par canal à pleine intensité + 1 mA de repos.
  uint32_t sum = 0;
  for (size_t i = 0; i < n; i++) sum += fb_[i].r + fb_[i].g + fb_[i].b;
  uint32_t mA = (uint32_t)((uint64_t)sum * brightness_ * 20 / (255ULL * 255ULL)) + n;
  uint16_t scale = 256;
  if (maxCurrent_ > 0 && mA > maxCurrent_) {
    uint32_t avail = maxCurrent_ > n ? maxCurrent_ - n : 1;
    scale = (uint16_t)max<uint32_t>(1, (uint32_t)256 * avail / (mA - n));
    mA = maxCurrent_;
  }
  lastCurrent_ = mA;
  uint32_t k = (uint32_t)(brightness_ + 1) * scale;  // /65536
  for (size_t i = 0; i < n; i++) {
    const RGB& p = fb_[i];
    strip_->setPixelColor(map_[i], (p.r * k) >> 16, (p.g * k) >> 16, (p.b * k) >> 16);
  }
  strip_->show();
}
