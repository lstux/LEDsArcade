#include "Motion.h"
#include <cmath>

void mapAxes(uint8_t axes, float sx, float sy, float& x, float& y) {
  if (axes & 1) {
    float t = sx;
    sx = sy;
    sy = t;
  }
  x = (axes & 2) ? -sx : sx;
  y = (axes & 4) ? -sy : sy;
}

void MotionFilter::feed(float ax, float ay, float az, float gyroDps, uint8_t axes, float offX, float offY,
                        uint32_t dtMs, MotionState& out) {
  // L'accéléromètre mesure la réaction au poids : la gravité est l'opposé de la mesure.
  const float gx = -ax, gy = -ay, gz = -az;
  if (first_) {
    fx_ = gx;
    fy_ = gy;
    fz_ = gz;
    fg_ = gyroDps;
    first_ = false;
  } else {
    // Passe-bas (constante de temps ~60 ms) : lisse le bruit sans retard gênant.
    const float a = dtMs >= 60 ? 1.0f : dtMs / 60.0f;
    fx_ += (gx - fx_) * a;
    fy_ += (gy - fy_) * a;
    fz_ += (gz - fz_) * a;
    fg_ += (gyroDps - fg_) * a;
  }
  float mx, my;
  mapAxes(axes, fx_, fy_, mx, my);
  out.rawX = mx;
  out.rawY = my;
  out.x = mx - offX;
  out.y = my - offY;
  out.z = fz_;
  out.gyro = fg_;
  out.seq++;

  // Secousse : accélération brute très différente de 1 g.
  const float mag = std::sqrt(ax * ax + ay * ay + az * az);
  shakeHold_ = shakeHold_ > dtMs ? shakeHold_ - dtMs : 0;
  if (shakeHold_ == 0 && (mag > 1.8f || mag < 0.25f)) {
    out.shakes++;
    shakeHold_ = 400;
  }
}

void gravityDir(float x, float y, float deadZone, int& dx, int& dy) {
  dx = dy = 0;
  if (x * x + y * y < deadZone * deadZone) return;
  // 8 secteurs de 45° : on garde chaque composante si elle pèse assez (tan 22,5° ≈ 0,414).
  const float ax = std::fabs(x), ay = std::fabs(y);
  if (ax > ay * 0.414f) dx = x > 0 ? 1 : -1;
  if (ay > ax * 0.414f) dy = y > 0 ? 1 : -1;
}
