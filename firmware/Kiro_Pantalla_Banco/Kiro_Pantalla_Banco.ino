// Banco de medicion con estados FIJOS (se quedan hasta pedir otro por serial). J1 pines 2-5 = CS, DC, SDA, SCL.
// 1: las cuatro en alto a 2 mA | 2: alto a 12 mA | 3: bajo | 4: cuadrada 1 kHz (multimetro ~1.65 V) | 0: pantalla sin energia, lineas bajas
const int L[] = {27, 28, 3, 2};
char est = '1';
void aplicar() {
  digitalWrite(5, est == '0' ? HIGH : LOW);   // Q1: LOW = J1 pin 7 con energia
  for (int p : L) {
    noTone(p); pinMode(p, OUTPUT);
    gpio_set_drive_strength(p, est == '2' || est == '4' ? GPIO_DRIVE_STRENGTH_12MA : GPIO_DRIVE_STRENGTH_2MA);
    digitalWrite(p, est == '1' || est == '2');
  }
}
void setup() { Serial.begin(115200); pinMode(5, OUTPUT); aplicar(); }
void loop() {
  if (Serial.available()) { int c = Serial.read(); if (c >= '0' && c <= '4') { est = c; aplicar(); } }
  if (est == '4') { static uint32_t t = 0; static bool h = false; if (micros() - t >= 500) { t = micros(); h = !h; for (int p : L) digitalWrite(p, h); } }
  static uint32_t m = 0;
  if (millis() - m > 1000) { m = millis(); if (est == '4') Serial.println("estado 4 (cuadrada 1 kHz)"); else Serial.printf("estado %c | lee pin2=%d pin3=%d pin4=%d pin5=%d\n", est, digitalRead(27), digitalRead(28), digitalRead(3), digitalRead(2)); }
}
