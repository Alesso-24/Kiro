// Envia el acelerometro LIS3DH por USB para el visor de PC (herramientas/serial/ojos_movimiento.py).
// SDA=D4(GPIO6), SCL=D5(GPIO7), Wire1, 0x18. Linea: "A x y z" en g, 50 veces por segundo, rango +-4 g.
#include <Wire.h>
const uint8_t A = 0x18;
bool ok = false;
bool wr(uint8_t r, uint8_t v) { Wire1.beginTransmission(A); Wire1.write(r); Wire1.write(v); return Wire1.endTransmission() == 0; }
bool init_lis() { return wr(0x20, 0x57) && wr(0x23, 0x90); }   // 100 Hz, XYZ; BDU, +-4 g, 10 bits
void setup() {
  Serial.begin(115200);
  Wire1.setSDA(6); Wire1.setSCL(7); Wire1.begin(); Wire1.setClock(400000); Wire1.setTimeout(25, true);
  ok = init_lis();
}
void loop() {
  static uint32_t t = 0; if (millis() - t < 20) return; t = millis();
  if (!ok) { delay(500); ok = init_lis(); Serial.println("E sin acelerometro"); return; }
  uint8_t b[6];
  Wire1.beginTransmission(A); Wire1.write(0x28 | 0x80);
  if (Wire1.endTransmission(false) || Wire1.requestFrom((int)A, 6) != 6) { ok = false; return; }
  for (int i = 0; i < 6; i++) b[i] = Wire1.read();
  float v[3]; for (int k = 0; k < 3; k++) v[k] = ((int16_t)(b[2 * k] | (b[2 * k + 1] << 8)) / 64) * 0.0078f;
  if (Serial) Serial.printf("A %.3f %.3f %.3f\n", v[0], v[1], v[2]);
}
