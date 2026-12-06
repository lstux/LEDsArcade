#pragma once
// Mouvement mesuré par un accéléromètre optionnel (MPU-6050…), dans le repère de la matrice.
// Portable : les jeux n'en connaissent que cette structure, jamais le module lui-même.
#include <cstdint>

// Capacités offertes par les capteurs présents ; chaque jeu déclare celles qu'il exige.
enum : uint32_t {
  CAP_TILT = 1u << 0,   // inclinaison (gravité dans le plan de la matrice)
  CAP_SHAKE = 1u << 1,  // secousses
};

struct MotionState {
  bool present = false;      // module détecté et lu
  float x = 0, y = 0, z = 0;  // gravité en g, x vers la droite, y vers le bas de la matrice, calibrage appliqué
  float rawX = 0, rawY = 0;  // même chose sans le calibrage (sert à calibrer)
  float gyro = 0;            // vitesse de rotation, °/s
  uint32_t shakes = 0;       // compteur de secousses
  uint32_t seq = 0;          // nombre de lectures
};

inline uint32_t motionCaps(const MotionState& m) { return m.present ? (CAP_TILT | CAP_SHAKE) : 0; }

// Orientation du module par rapport à la matrice :
// bit 0 = échange X et Y, bit 1 = inverse X, bit 2 = inverse Y (après l'échange).
void mapAxes(uint8_t axes, float sx, float sy, float& x, float& y);

// Filtre les mesures brutes et met à jour l'état. Portable, testé sur PC.
class MotionFilter {
 public:
  void reset() { first_ = true; shakeHold_ = 0; }
  // ax, ay, az : accélération mesurée (g) ; gyroDps : norme de la rotation (°/s).
  void feed(float ax, float ay, float az, float gyroDps, uint8_t axes, float offX, float offY, uint32_t dtMs,
            MotionState& out);

 private:
  bool first_ = true;
  float fx_ = 0, fy_ = 0, fz_ = 0, fg_ = 0;
  uint32_t shakeHold_ = 0;  // ms restantes avant de compter une nouvelle secousse
};

// Direction de la gravité quantifiée en 8 directions (sable…) ; 0,0 si la matrice est presque à plat.
void gravityDir(float x, float y, float deadZone, int& dx, int& dy);
