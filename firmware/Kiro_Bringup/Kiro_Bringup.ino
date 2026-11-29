// Kiro_Bringup - diagnostico de la PCB Kiro v1 (XIAO RP2350). NO usa pantalla.
// Pinout PCB: D0=GPIO26 VBAT_DIV, D1=27 CS, D2=28 DC, D3=5 DISP_PWR(LOW=ON), D4=6 SDA, D5=7 SCL,
//             D6=0 BTN1, D7=1 LIS_INT2, D8=2 SCK, D9=4 BTN2, D10=3 MOSI
// Serial 115200: 'r' repetir diagnostico completo | 'p' alterna DISP_PWR (LOW=ON) | 'a' alterna lectura continua del acelerometro
#include <Wire.h>

struct P { const char* name; int gpio; bool extPullup; };
// extPullup = linea con pull-up externo en la PCB (se espera HIGH aun con pull-down interno)
const P PINS[] = {
  {"D0 VBAT_DIV", 26, false}, {"D1 DISP_CS", 27, false}, {"D2 DISP_DC", 28, false},
  {"D3 DISP_PWR", 5, true},   {"D4 I2C_SDA", 6, true},   {"D5 I2C_SCL", 7, true},
  {"D6 BTN1", 0, false},      {"D7 LIS_INT2", 1, false}, {"D8 SPI_SCK", 2, false},
  {"D9 BTN2", 4, false},      {"D10 SPI_MOSI", 3, false},
};
const int NP = sizeof(PINS) / sizeof(PINS[0]);
uint8_t lisAddr = 0;
bool streamAcc = true;
bool dispPwrOn = false;

void pinTest() {
  Serial.println("\n== 1) Prueba de lineas (sin periferico activo) ==");
  Serial.println("linea          pull-up  pull-down  veredicto");
  for (int i = 0; i < NP; i++) {
    int g = PINS[i].gpio;
    pinMode(g, INPUT_PULLUP);   delay(3); int up = digitalRead(g);
    pinMode(g, INPUT_PULLDOWN); delay(3); int dn = digitalRead(g);
    pinMode(g, INPUT);
    const char* v;
    if (up == 0 && dn == 0)      v = "!! CORTO A GND (o boton apretado)";
    else if (up == 1 && dn == 1) v = PINS[i].extPullup ? "ok (pull-up externo)" : "alto fijo: corto a 3V3 o pull-up externo";
    else                         v = "ok (flotante/libre)";
    Serial.printf("%-14s %d        %d          %s\n", PINS[i].name, up, dn, v);
  }
}

uint8_t rd(uint8_t a, uint8_t r) {
  Wire1.beginTransmission(a); Wire1.write(r);
  if (Wire1.endTransmission(false) != 0) return 0xFF;
  if (Wire1.requestFrom((int)a, 1) != 1) return 0xFF;
  return Wire1.read();
}
void wr(uint8_t a, uint8_t r, uint8_t v) { Wire1.beginTransmission(a); Wire1.write(r); Wire1.write(v); Wire1.endTransmission(); }

void i2cTest() {
  Serial.println("\n== 2) I2C (Wire1: SDA=GPIO6, SCL=GPIO7) ==");
  Wire1.setSDA(6); Wire1.setSCL(7); Wire1.begin(); Wire1.setClock(100000);
  int found = 0; lisAddr = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire1.beginTransmission(a);
    if (Wire1.endTransmission() == 0) { Serial.printf("  dispositivo en 0x%02X\n", a); found++; }
  }
  if (!found) Serial.println("  NADA responde en el bus (chip sin contacto, sin 3V3, o lineas abiertas)");
  for (uint8_t a = 0x18; a <= 0x19; a++) {
    uint8_t w = rd(a, 0x0F);
    if (w != 0xFF) {
      Serial.printf("  0x%02X WHO_AM_I = 0x%02X %s\n", a, w, w == 0x33 ? "-> LIS3DH OK" : "(distinto de 0x33)");
      if (w == 0x33) lisAddr = a;
    }
  }
  if (lisAddr) {
    wr(lisAddr, 0x20, 0x57);   // 100 Hz, ejes XYZ on
    wr(lisAddr, 0x23, 0x88);   // BDU + alta resolucion, +-2 g
    wr(lisAddr, 0x1F, 0xC0);   // ADC + sensor de temperatura on
    Serial.printf("  acelerometro configurado en 0x%02X\n", lisAddr);
  } else Serial.println("  LIS3DH NO detectado");
}

void accRead() {
  if (!lisAddr) return;
  Wire1.beginTransmission(lisAddr); Wire1.write(0x28 | 0x80);
  Wire1.endTransmission(false);
  if (Wire1.requestFrom((int)lisAddr, 6) != 6) { Serial.println("lectura acc fallo"); return; }
  int16_t x = Wire1.read(); x |= Wire1.read() << 8;
  int16_t y = Wire1.read(); y |= Wire1.read() << 8;
  int16_t z = Wire1.read(); z |= Wire1.read() << 8;
  // alta resolucion 12 bits justificados a izquierda, 1 mg/LSB a +-2 g -> (>>4)
  float gx = (x >> 4) * 0.001f, gy = (y >> 4) * 0.001f, gz = (z >> 4) * 0.001f;
  Serial.printf("[ACC] x=%+.3f y=%+.3f z=%+.3f g  |a|=%.3f  INT2=%d\n", gx, gy, gz, sqrtf(gx*gx+gy*gy+gz*gz), digitalRead(1));
}

void miscTest() {
  Serial.println("\n== 3) Varios ==");
  analogReadResolution(12);
  uint32_t s = 0; for (int i = 0; i < 16; i++) s += analogRead(26);
  Serial.printf("  D0 VBAT_DIV: raw=%lu  -> %.3f V en el pin (sin bateria debe ser ~0 V)\n", (unsigned long)(s / 16), (s / 16.0f) * 3.3f / 4095.0f);
  Serial.printf("  Temperatura del chip RP2350: %.1f C\n", analogReadTemp());
  Serial.printf("  Botones (LOW=apretado): BTN1(D6)=%d BTN2(D9)=%d\n", digitalRead(0), digitalRead(4));
}

void setup() {
  Serial.begin(115200);
  uint32_t t = millis(); while (!Serial && millis() - t < 4000) {}
  pinMode(5, INPUT);   // DISP_PWR sin forzar: el gate del BSS84 lo gobierna su pull-up
  Serial.println("\n##### Kiro_Bringup #####");
  pinTest();
  i2cTest();
  miscTest();
  Serial.println("\nComandos: r = repetir | p = DISP_PWR on/off | a = stream acelerometro on/off");
}

void loop() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'r') { pinTest(); i2cTest(); miscTest(); }
    else if (c == 'a') { streamAcc = !streamAcc; Serial.printf("stream acc %d\n", (int)streamAcc); }
    else if (c == 'p') {
      dispPwrOn = !dispPwrOn;
      if (dispPwrOn) { pinMode(5, OUTPUT); digitalWrite(5, LOW); } else { pinMode(5, OUTPUT); digitalWrite(5, HIGH); }
      Serial.printf("DISP_PWR GPIO5 = %s (display %s). Mide VCC en el header J1.\n", dispPwrOn ? "LOW" : "HIGH", dispPwrOn ? "ENCENDIDO" : "apagado");
    }
  }
  static uint32_t last = 0;
  if (streamAcc && millis() - last > 500) { last = millis(); accRead(); }
}
