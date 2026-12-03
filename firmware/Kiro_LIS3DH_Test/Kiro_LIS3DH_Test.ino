// Prueba completa del LIS3DH: lineas, escaneo I2C, WHO_AM_I, self-test, INT2, errores de bus y lecturas.
// XIAO RP2350: SDA=D4(GPIO6), SCL=D5(GPIO7) en Wire1, INT2=D7(GPIO1). Repite en bucle; serial 115200.
#include <Wire.h>
#include <initializer_list>
const uint8_t A = 0x18;
const int SDA_P = 6, SCL_P = 7, INT2_P = 1;

bool wr(uint8_t r, uint8_t v) { Wire1.beginTransmission(A); Wire1.write(r); Wire1.write(v); return Wire1.endTransmission() == 0; }
bool rdn(uint8_t r, uint8_t* b, int n) {
  Wire1.beginTransmission(A); Wire1.write(n > 1 ? (r | 0x80) : r);
  if (Wire1.endTransmission(false)) return false;
  if (Wire1.requestFrom((int)A, n) != n) return false;
  for (int i = 0; i < n; i++) b[i] = Wire1.read();
  return true;
}
// promedio de 20 muestras en cuentas de 10 bits (modo normal, +-2 g)
bool avg(float* o) {
  float s[3] = {0, 0, 0}; uint8_t b[6];
  delay(100);
  for (int i = 0; i < 20; i++) { delay(12); if (!rdn(0x28, b, 6)) return false; for (int k = 0; k < 3; k++) s[k] += (int16_t)(b[2 * k] | (b[2 * k + 1] << 8)) / 64; }
  for (int k = 0; k < 3; k++) o[k] = s[k] / 20;
  return true;
}
void test() {
  Serial.println("\n===== PRUEBA LIS3DH =====");
  int fallos = 0;
  Wire1.end();
  pinMode(SDA_P, INPUT); pinMode(SCL_P, INPUT); delay(5);
  int sda = digitalRead(SDA_P), scl = digitalRead(SCL_P);
  Serial.printf("1 lineas en reposo: SDA=%d SCL=%d (deben ser 1)\n", sda, scl);
  if (!sda || !scl) { Serial.println("RESULTADO: FALLA, bus pegado a GND o sin 3V3. No se continua."); return; }
  Wire1.setSDA(SDA_P); Wire1.setSCL(SCL_P); Wire1.begin(); Wire1.setClock(100000); Wire1.setTimeout(25, true);
  int n = 0; bool found = false;
  Serial.print("2 escaneo:");
  for (uint8_t a = 0x08; a < 0x78; a++) { Wire1.beginTransmission(a); if (Wire1.endTransmission() == 0) { Serial.printf(" 0x%02X", a); n++; if (a == A) found = true; } }
  Serial.println(n ? "" : " nada");
  if (!found) { Serial.println("RESULTADO: FALLA, no responde 0x18"); return; }
  if (n != 1) { fallos++; Serial.println("  aviso: deberia responder solo 0x18"); }
  uint8_t id = 0; rdn(0x0F, &id, 1);
  Serial.printf("3 WHO_AM_I = 0x%02X (debe ser 0x33)\n", id); if (id != 0x33) fallos++;

  // errores de comunicacion a 100 y 400 kHz
  for (uint32_t f : {100000UL, 400000UL}) {
    Wire1.setClock(f); int err = 0; uint8_t v;
    for (int i = 0; i < 2000; i++) { if (!rdn(0x0F, &v, 1) || v != id) err++; uint8_t p = (i * 37) & 0xFF, q = 0; if (!wr(0x32, p & 0x7F) || !rdn(0x32, &q, 1) || q != (p & 0x7F)) err++; }
    Serial.printf("4 bus a %lu kHz: %d errores en 4000 operaciones\n", (unsigned long)(f / 1000), err); if (err) fallos++;
  }
  Wire1.setClock(100000); wr(0x32, 0);

  // INT2 -> D7: invertir polaridad cambia el nivel en reposo
  pinMode(INT2_P, INPUT_PULLDOWN);
  wr(0x25, 0x00); delay(5); int bajo = digitalRead(INT2_P);
  wr(0x25, 0x02); delay(5); int alto = digitalRead(INT2_P);
  wr(0x25, 0x00); delay(5); int bajo2 = digitalRead(INT2_P);
  bool i2 = !bajo && alto && !bajo2;
  Serial.printf("5 INT2 en D7: %d -> %d -> %d  %s\n", bajo, alto, bajo2, i2 ? "OK" : "FALLA (revisar cable D7 o pin 9)"); if (!i2) fallos++;

  // self-test del sensor (datasheet: cambio entre 17 y 360 cuentas en cada eje)
  wr(0x23, 0x80); wr(0x20, 0x57); float a0[3], a1[3];
  bool ok = avg(a0); wr(0x23, 0x82); ok = ok && avg(a1); wr(0x23, 0x80);
  if (!ok) { Serial.println("6 self-test: lectura fallo"); fallos++; }
  else for (int k = 0; k < 3; k++) { float d = fabsf(a1[k] - a0[k]); bool e = d >= 17 && d <= 360; Serial.printf("6 self-test eje %c: %.0f  %s\n", 'X' + k, d, e ? "OK" : "FALLA"); if (!e) fallos++; }

  delay(100);
  if (avg(a0)) {
    float g[3]; for (int k = 0; k < 3; k++) g[k] = a0[k] * 0.0039f;
    float m = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
    Serial.printf("7 gravedad: X %+.2f Y %+.2f Z %+.2f g | total %.2f (quieto debe ser ~1.00)\n", g[0], g[1], g[2], m); if (m < 0.8f || m > 1.2f) fallos++;
  } else fallos++;
  Serial.printf("RESULTADO: %d fallos\n", fallos);
}
void setup() { Serial.begin(115200); delay(1500); }
void loop() {
  test();
  uint32_t t = millis();
  while (millis() - t < 8000) {   // lecturas en vivo para inclinar la placa
    uint8_t b[6];
    if (rdn(0x28, b, 6)) Serial.printf("  en vivo: X %+.2f Y %+.2f Z %+.2f\n", ((int16_t)(b[0] | (b[1] << 8)) / 64) * 0.0039f, ((int16_t)(b[2] | (b[3] << 8)) / 64) * 0.0039f, ((int16_t)(b[4] | (b[5] << 8)) / 64) * 0.0039f);
    delay(500);
  }
}
