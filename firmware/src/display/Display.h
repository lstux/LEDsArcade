#pragma once
#include <Arduino.h>
#include <vector>
#include "Mapping.h"

class Adafruit_NeoPixel;
struct DisplayCfg;

struct RGB {
  uint8_t r = 0, g = 0, b = 0;
  constexpr RGB() = default;
  constexpr RGB(uint8_t r_, uint8_t g_, uint8_t b_) : r(r_), g(g_), b(b_) {}
  static RGB hex(uint32_t c) { return RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); }
  RGB scaled(uint8_t s) const { return RGB((r * (s + 1)) >> 8, (g * (s + 1)) >> 8, (b * (s + 1)) >> 8); }
  bool isBlack() const { return !(r | g | b); }
};

RGB hsv(uint8_t h, uint8_t s, uint8_t v);
RGB blend(RGB a, RGB b, uint8_t t);  // t=0 -> a, 255 -> b

// Display Engine (spec §4) : framebuffer logique + sortie matérielle.
// Les applications ne voient que cette surface virtuelle.
class Display {
 public:
  Display() = default;
  ~Display();
  Display(const Display&) = delete;
  Display& operator=(const Display&) = delete;
  void begin(const DisplayCfg& cfg);
  void reconfigure(const DisplayCfg& cfg);  // dimensions, mapping, broche…

  int width() const { return w_; }
  int height() const { return h_; }

  void setPixel(int x, int y, RGB c);
  RGB getPixel(int x, int y) const;
  void clear(RGB c = RGB());
  void fill(RGB c) { clear(c); }
  void fade(uint8_t keep);  // multiplie tout le framebuffer par keep/256
  void drawLine(int x0, int y0, int x1, int y1, RGB c);
  void drawRect(int x, int y, int w, int h, RGB c);
  void fillRect(int x, int y, int w, int h, RGB c);

  // Texte 3x5. Renvoie la largeur rendue (ou qui serait rendue).
  int drawText(int x, int y, const char* s, RGB c);
  static int textWidth(const char* s);
  // Chiffres 5x7 (horloge). Renvoie la largeur.
  int drawBigDigit(int x, int y, int digit, RGB c);

  void show();
  void setBrightness(uint8_t b) { brightness_ = b; }
  uint8_t brightness() const { return brightness_; }
  uint32_t estimatedCurrent() const { return lastCurrent_; }
  int ledCount() const { return (int)map_.size(); }

 private:
  int w_ = 0, h_ = 0;
  std::vector<RGB> fb_;
  std::vector<uint16_t> map_;
  Adafruit_NeoPixel* strip_ = nullptr;
  uint8_t brightness_ = 40;
  uint16_t maxCurrent_ = 2000;
  uint32_t lastCurrent_ = 0;
  uint8_t order_[3] = {1, 0, 2};
};

extern Display display;
