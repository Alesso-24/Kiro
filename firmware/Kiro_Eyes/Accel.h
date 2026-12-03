// LIS3DH (I2C1: SDA=D4/GPIO6, SCL=D5/GPIO7, 0x18). 50 Hz, +-4 g.
// Envia "A x y z" por serial (visor herramientas/serial/ojos_movimiento.py) y reacciona: moverla despierta, agitarla marea, sacudida fuerte enoja.
// Si el chip no esta o falla, todo lo demas sigue igual (reintenta cada 2 s). Incluir despues de EyesCore.h.
#pragma once
#include <Wire.h>

static bool imuOk = false;
static bool imuWr(uint8_t r, uint8_t v) { Wire1.beginTransmission(0x18); Wire1.write(r); Wire1.write(v); return Wire1.endTransmission() == 0; }
void imuOff() { if (imuOk) imuWr(0x20, 0x00); imuOk = false; }   // apagado del sensor antes de dormir
void imuPoll(uint32_t now) {
  static bool started = false; static uint32_t t = 0, tTry = 0, tShake = 0; static float lp[3], energy = 0;
  if (!started) { Wire1.setSDA(6); Wire1.setSCL(7); Wire1.begin(); Wire1.setClock(400000); Wire1.setTimeout(5, true); started = true; }
  if (!imuOk) {
    if (tTry && now - tTry < 2000) return;
    tTry = now ? now : 1; imuOk = imuWr(0x20, 0x57) && imuWr(0x23, 0x90); lp[0] = lp[1] = lp[2] = 0; energy = 0; tShake = now;
    return;
  }
  if (now - t < 20) return; t = now;
  uint8_t b[6];
  Wire1.beginTransmission(0x18); Wire1.write(0x28 | 0x80);
  if (Wire1.endTransmission(false) || Wire1.requestFrom(0x18, 6) != 6) { imuOk = false; return; }
  for (int i = 0; i < 6; i++) b[i] = Wire1.read();
  float v[3], d2 = 0;
  for (int k = 0; k < 3; k++) { v[k] = ((int16_t)(b[2 * k] | (b[2 * k + 1] << 8)) / 64) * 0.0078f; d2 += (v[k] - lp[k]) * (v[k] - lp[k]); }
  bool first = lp[0] == 0 && lp[1] == 0 && lp[2] == 0;
  for (int k = 0; k < 3; k++) lp[k] = first ? v[k] : lp[k] + (v[k] - lp[k]) * 0.12f;
  if (Serial && Serial.availableForWrite() > 40) Serial.printf("A %.3f %.3f %.3f\n", v[0], v[1], v[2]);
  if (first) return;
  float d = sqrtf(d2);
  energy = energy * 0.92f + d * 0.08f;
  if (d > 0.12f) wake(now);
  if (now - tShake > 3000) {
    if (energy > 0.85f) { evShake(now, true); tShake = now; }
    else if (energy > 0.32f) { evShake(now, false); tShake = now; }
  }
}
