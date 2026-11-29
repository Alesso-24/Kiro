// Prueba de la PCB Kiro v1 (XIAO RP2350 + LIS3DHTR + Q1 + divisor de bateria)
// Pinout de la PCB (GPIO del core RP2350):
//   I2C1: SDA = GPIO6 (D4), SCL = GPIO7 (D5)   | LIS3DH direccion 0x18 (SDO/SA0 a GND)
//   LIS_INT2 = GPIO1 (D7)                       | DISP_PWR = GPIO5 (D3), LOW = display ON
//   VBAT_DIV = GPIO26 (D0, ADC0)                | BTN1 = GPIO0 (D6), BTN2 = GPIO4 (D9)
// Serial 115200:  s = escanear I2C   a = leer acelerometro (10 lecturas)   p = alternar DISP_PWR
//                 d = diagnostico de lineas SDA/SCL/INT2   v = leer VBAT_DIV  b = leer botones                      ? = ayuda
#include <Wire.h>

const int PIN_SDA = 6, PIN_SCL = 7, PIN_INT2 = 1, PIN_DISP_PWR = 5, PIN_VBAT = 26, PIN_BTN1 = 0, PIN_BTN2 = 4;
const uint8_t LIS_ADDR = 0x18;
bool dispOn = false;

bool lisRead(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire1.beginTransmission(LIS_ADDR);
  Wire1.write(reg | (n > 1 ? 0x80 : 0));   // bit 7 = autoincremento
  if (Wire1.endTransmission(false) != 0) return false;
  if (Wire1.requestFrom((int)LIS_ADDR, (int)n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire1.read();
  return true;
}
bool lisWrite(uint8_t reg, uint8_t v) {
  Wire1.beginTransmission(LIS_ADDR); Wire1.write(reg); Wire1.write(v);
  return Wire1.endTransmission() == 0;
}

void scanI2C() {
  int found = 0;
  Serial.println("Escaneando I2C1 (SDA=GPIO6, SCL=GPIO7)...");
  for (uint8_t a = 1; a < 127; a++) {
    Wire1.beginTransmission(a);
    if (Wire1.endTransmission() == 0) { Serial.printf("  dispositivo en 0x%02X\n", a); found++; }
  }
  if (!found) Serial.println("  NADA: revisar soldadura de SDA/SCL/VDD del LIS3DHTR y pull-ups R1/R2");
  uint8_t who = 0;
  if (lisRead(0x0F, &who, 1)) {
    Serial.printf("WHO_AM_I (0x0F) = 0x%02X  -> %s\n", who, who == 0x33 ? "OK, es un LIS3DH" : "VALOR INESPERADO (se esperaba 0x33)");
  } else Serial.println("WHO_AM_I: sin respuesta en 0x18 (si apareció 0x19, SDO/SA0 esta a 3V3 en vez de GND)");
}

void readAccel() {
  if (!lisWrite(0x20, 0x57)) { Serial.println("No se pudo configurar el LIS3DH"); return; }   // 100 Hz, ejes XYZ
  lisWrite(0x23, 0x00);   // +-2 g
  delay(30);
  for (int i = 0; i < 10; i++) {
    uint8_t b[6];
    if (!lisRead(0x28, b, 6)) { Serial.println("Lectura fallida"); return; }
    int16_t x = (int16_t)(b[0] | (b[1] << 8)) >> 4, y = (int16_t)(b[2] | (b[3] << 8)) >> 4, z = (int16_t)(b[4] | (b[5] << 8)) >> 4;
    Serial.printf("  x=%5d  y=%5d  z=%5d   (1 g ~ 1000 con +-2 g)  INT2=%d\n", x, y, z, digitalRead(PIN_INT2));
    delay(200);
  }
}

// Diagnostico de lineas: detecta pull-ups externos (R1/R2 en la PCB) y cortos a GND/3V3
void diagLines() {
  Wire1.end();
  const int pins[3] = {PIN_SDA, PIN_SCL, PIN_INT2};
  const char* nm[3] = {"SDA(GPIO6)", "SCL(GPIO7)", "INT2(GPIO1)"};
  for (int i = 0; i < 3; i++) {
    pinMode(pins[i], INPUT_PULLDOWN); delay(5); int dn = digitalRead(pins[i]);
    pinMode(pins[i], INPUT_PULLUP);   delay(5); int up = digitalRead(pins[i]);
    pinMode(pins[i], INPUT);          delay(5); int fl = digitalRead(pins[i]);
    const char* v = (dn && up) ? "ALTO fuerte: pull-up externo presente (R1/R2 OK) o corto a 3V3"
                  : (!dn && !up) ? "BAJO fuerte: corto a GND (o pin sin conexion a la PCB y atraido a GND)"
                  : "flotante: sin pull-up externo (la XIAO podria no estar en la PCB, o R1/R2 sin soldar)";
    Serial.printf("  %-12s pulldown=%d pullup=%d flotante=%d -> %s\n", nm[i], dn, up, fl, v);
  }
  Wire1.setSDA(PIN_SDA); Wire1.setSCL(PIN_SCL); Wire1.begin(); Wire1.setClock(100000);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_DISP_PWR, OUTPUT); digitalWrite(PIN_DISP_PWR, HIGH);   // display OFF al inicio
  pinMode(PIN_INT2, INPUT);
  pinMode(PIN_BTN1, INPUT_PULLUP); pinMode(PIN_BTN2, INPUT_PULLUP);
  analogReadResolution(12);
  Wire1.setSDA(PIN_SDA); Wire1.setSCL(PIN_SCL); Wire1.begin(); Wire1.setClock(100000);
  delay(1500);
  Serial.println("PCB_Test listo. Teclas: s=I2C  a=acelerometro  p=DISP_PWR  v=VBAT  b=botones  ?=ayuda");
}

void loop() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 's') scanI2C();
    else if (c == 'a') readAccel();
    else if (c == 'd') diagLines();
    else if (c == 'p') { dispOn = !dispOn; digitalWrite(PIN_DISP_PWR, dispOn ? LOW : HIGH); Serial.printf("DISP_PWR=%s -> medir VCC_DISP: %s\n", dispOn ? "LOW" : "HIGH", dispOn ? "debe ser ~3.3 V" : "debe ser ~0 V"); }
    else if (c == 'v') { uint32_t s = 0; for (int i = 0; i < 16; i++) s += analogRead(PIN_VBAT); float v = (s / 16.0f) * 3.3f / 4095.0f; Serial.printf("VBAT_DIV = %.3f V  -> bateria ~ %.3f V (x2)\n", v, v * 2); }
    else if (c == 'b') Serial.printf("BTN1(D6)=%s  BTN2(D9)=%s\n", digitalRead(PIN_BTN1) ? "suelto" : "PRESIONADO", digitalRead(PIN_BTN2) ? "suelto" : "PRESIONADO");
    else if (c == '?') Serial.println("s=I2C  a=acelerometro  p=DISP_PWR  v=VBAT  b=botones");
  }
}
