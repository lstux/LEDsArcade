#pragma once
#include <stdint.h>
#include <vector>

// Conversion coordonnées logiques -> index physique de LED (spec §4.3).
// Fonction pure, sans dépendance Arduino : testable sur PC.
struct MappingParams {
  int panelW = 32, panelH = 16;
  int tilesX = 1, tilesY = 1;
  bool serpentine = true;
  int startCorner = 0;  // 0 HG, 1 HD, 2 BG, 3 BD
  bool vertical = false;
  bool tileSerpentine = false;
  int rotation = 0;  // quarts de tour horaires
  bool mirrorX = false, mirrorY = false;
};

inline int physW(const MappingParams& p) { return p.panelW * p.tilesX; }
inline int physH(const MappingParams& p) { return p.panelH * p.tilesY; }
inline int logicalW(const MappingParams& p) { return (p.rotation & 1) ? physH(p) : physW(p); }
inline int logicalH(const MappingParams& p) { return (p.rotation & 1) ? physW(p) : physH(p); }

// Index de LED pour un point physique (px, py), origine en haut à gauche.
inline int physicalIndex(const MappingParams& p, int px, int py) {
  int tx = px / p.panelW, ty = py / p.panelH;
  int lx = px % p.panelW, ly = py % p.panelH;
  // Ordre des panneaux : par lignes, éventuellement en serpentin.
  int tcol = (p.tileSerpentine && (ty & 1)) ? (p.tilesX - 1 - tx) : tx;
  int tile = ty * p.tilesX + tcol;
  // Coin de départ du câblage à l'intérieur d'un panneau.
  if (p.startCorner == 1 || p.startCorner == 3) lx = p.panelW - 1 - lx;
  if (p.startCorner == 2 || p.startCorner == 3) ly = p.panelH - 1 - ly;
  int idx;
  if (p.vertical) {
    int y = (p.serpentine && (lx & 1)) ? (p.panelH - 1 - ly) : ly;
    idx = lx * p.panelH + y;
  } else {
    int x = (p.serpentine && (ly & 1)) ? (p.panelW - 1 - lx) : lx;
    idx = ly * p.panelW + x;
  }
  return tile * p.panelW * p.panelH + idx;
}

// Table logique -> physique, calculée une seule fois par configuration.
inline std::vector<uint16_t> buildMap(const MappingParams& p) {
  const int PW = physW(p), PH = physH(p);
  const int LW = logicalW(p), LH = logicalH(p);
  std::vector<uint16_t> map((size_t)LW * LH);
  for (int y = 0; y < LH; y++) {
    for (int x = 0; x < LW; x++) {
      int lx = p.mirrorX ? LW - 1 - x : x;
      int ly = p.mirrorY ? LH - 1 - y : y;
      int px, py;
      switch (p.rotation & 3) {
        case 1: px = PW - 1 - ly; py = lx; break;
        case 2: px = PW - 1 - lx; py = PH - 1 - ly; break;
        case 3: px = ly; py = PH - 1 - lx; break;
        default: px = lx; py = ly; break;
      }
      map[(size_t)y * LW + x] = (uint16_t)physicalIndex(p, px, py);
    }
  }
  return map;
}
