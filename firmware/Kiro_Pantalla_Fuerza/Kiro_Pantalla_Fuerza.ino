// Mide cuanto jala una fuga en las lineas de pantalla: fase A pull-up interno (debil), B salida 2 mA, C salida 12 mA. 12 s cada una.
const int L[] = {27, 28, 3, 2};   // J1 pines 2,3,4,5
void setup() { Serial.begin(115200); pinMode(5, OUTPUT); digitalWrite(5, LOW); }
void fase(const char* n, int modo) {
  for (int p : L) {
    if (!modo) pinMode(p, INPUT_PULLUP);
    else { pinMode(p, OUTPUT); gpio_set_drive_strength(p, modo == 1 ? GPIO_DRIVE_STRENGTH_2MA : GPIO_DRIVE_STRENGTH_12MA); digitalWrite(p, HIGH); }
  }
  for (int i = 0; i < 12; i++) { Serial.printf("%s | pin2=%d pin3=%d pin4=%d pin5=%d\n", n, digitalRead(27), digitalRead(28), digitalRead(3), digitalRead(2)); delay(1000); }
}
void loop() { fase("A PULL-UP DEBIL", 0); fase("B SALIDA 2mA", 1); fase("C SALIDA 12mA", 2); }
