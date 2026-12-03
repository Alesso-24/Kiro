// Diagnostico de las lineas de la pantalla (puede quedar soldada): 1) autoprueba de lineas hundidas y puentes
// 2) fase para multimetro: una sola linea en 3.3 V durante 6 s, las demas en 0 V.
const int L[] = {27, 28, 3, 2};
const char* N[] = {"J1 pin 2 CS  (D1)", "J1 pin 3 DC  (D2)", "J1 pin 4 SDA (D10)", "J1 pin 5 SCL (D8)"};
void bajas() { for (int p : L) { pinMode(p, OUTPUT); digitalWrite(p, LOW); } }
// Puentes: una linea en LOW y las otras con pull-up interno (el pull-down del RP2350 da falsos, errata E9).
void autoprueba() {
  int fallos = 0;
  Serial.println("--- AUTOPRUEBA ---");
  for (int i = 0; i < 4; i++) {
    bajas(); gpio_set_drive_strength(L[i], GPIO_DRIVE_STRENGTH_2MA);
    digitalWrite(L[i], HIGH); delayMicroseconds(300); int h = digitalRead(L[i]);
    digitalWrite(L[i], LOW);
    for (int k = 0; k < 4; k++) if (k != i) pinMode(L[k], INPUT_PULLUP);
    delay(5);
    Serial.printf("%s sube: %s", N[i], h ? "OK" : "NO (algo la jala a GND)"); if (!h) fallos++;
    for (int k = 0; k < 4; k++) if (k != i && !digitalRead(L[k])) {
      pinMode(L[i], INPUT_PULLUP); delay(5); bool sola = !digitalRead(L[k]);   // sigue baja aun soltando la otra: fuga a GND
      pinMode(L[i], OUTPUT); digitalWrite(L[i], LOW);
      Serial.printf(" | %s %s", sola ? "FUGA a GND en" : "PUENTE con", N[k]); fallos++; delay(5);
    }
    Serial.println();
  }
  bajas();
  Serial.printf("--- autoprueba: %d fallos ---\n", fallos);
}
void setup() { Serial.begin(115200); pinMode(5, OUTPUT); digitalWrite(5, LOW); }
void loop() {
  autoprueba(); delay(1000);
  for (int i = 0; i < 4; i++) { bajas(); digitalWrite(L[i], HIGH); Serial.printf("AHORA en 3.3 V solo: %s\n", N[i]); delay(6000); }
}
