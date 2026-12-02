// Prueba del MPU (GY-521) en la PCB Kiro: I2C Wire1 SDA=GPIO6 (D4), SCL=GPIO7 (D5). Imprime escaneo, WHO_AM_I y lecturas.
#include <Wire.h>
uint8_t addr = 0;
uint8_t rd(uint8_t r) { Wire1.beginTransmission(addr); Wire1.write(r); if (Wire1.endTransmission(false)) return 0xFF; if (Wire1.requestFrom((int)addr, 1) != 1) return 0xFF; return Wire1.read(); }
void setup() {
  Serial.begin(115200); delay(1500);
  Wire1.setSDA(6); Wire1.setSCL(7); Wire1.begin(); Wire1.setClock(100000);
  Serial.println("== MPU test ==");
  for (uint8_t a = 0x08; a < 0x78; a++) { Wire1.beginTransmission(a); if (Wire1.endTransmission() == 0) { Serial.printf("dispositivo en 0x%02X\n", a); if (!addr && (a == 0x68 || a == 0x69)) addr = a; } }
  if (!addr) { Serial.println("MPU NO detectado"); return; }
  Serial.printf("WHO_AM_I = 0x%02X (0x68 = MPU6050, 0x70 = MPU6500, 0x71 = MPU9250)\n", rd(0x75));
  Wire1.beginTransmission(addr); Wire1.write(0x6B); Wire1.write(0); Wire1.endTransmission();   // despertar
}
void loop() {
  static uint32_t t = 0; if (millis() - t < 500) return; t = millis();
  if (!addr) { static uint8_t n = 0; if (n++ % 4 == 0) { Serial.println("MPU NO detectado en 0x68/0x69; escaneo:"); for (uint8_t a = 0x08; a < 0x78; a++) { Wire1.beginTransmission(a); if (Wire1.endTransmission() == 0) Serial.printf("  responde 0x%02X\n", a); } Serial.printf("SDA=%d SCL=%d (1 = alto)\n", digitalRead(6), digitalRead(7)); } return; }
  Wire1.beginTransmission(addr); Wire1.write(0x3B); Wire1.endTransmission(false);
  if (Wire1.requestFrom((int)addr, 14) != 14) { Serial.println("lectura fallo"); return; }
  int16_t v[7]; for (int i = 0; i < 7; i++) { uint8_t h = Wire1.read(), l = Wire1.read(); v[i] = (h << 8) | l; }
  Serial.printf("acc g: %+.2f %+.2f %+.2f | gyro d/s: %+.1f %+.1f %+.1f | temp %.1f C\n", v[0] / 16384.0, v[1] / 16384.0, v[2] / 16384.0, v[4] / 131.0, v[5] / 131.0, v[6] / 131.0, v[3] / 340.0 + 36.53);
}
