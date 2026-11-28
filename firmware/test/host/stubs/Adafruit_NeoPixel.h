#pragma once
#include <stdint.h>
#include <vector>
typedef uint16_t neoPixelType;
#define NEO_RGB 0x06
#define NEO_RBG 0x09
#define NEO_GRB 0x52
#define NEO_GBR 0xA1
#define NEO_BRG 0x58
#define NEO_BGR 0xA4
#define NEO_KHZ800 0x0000
class Adafruit_NeoPixel {
 public:
  std::vector<uint32_t> px; int shows=0;
  Adafruit_NeoPixel(uint16_t n, int16_t, neoPixelType): px(n,0) {}
  void begin(){} void clear(){ std::fill(px.begin(),px.end(),0);} void show(){shows++;}
  void setPixelColor(uint16_t i, uint8_t r, uint8_t g, uint8_t b){ if(i<px.size()) px[i]=(r<<16)|(g<<8)|b; }
};
