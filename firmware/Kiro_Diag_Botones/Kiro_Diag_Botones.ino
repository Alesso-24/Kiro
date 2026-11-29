// Reporta cambios de los botones: BTN1=GPIO0 (azul, D6), BTN2=GPIO4 (verde, D9). INPUT_PULLUP, activo en LOW.
int last0 = -1, last4 = -1;
void setup(){ Serial.begin(115200); pinMode(0, INPUT_PULLUP); pinMode(4, INPUT_PULLUP); }
void loop(){
  int a = digitalRead(0), b = digitalRead(4);
  if (a != last0 || b != last4) { Serial.printf("t=%lu ms  AZUL(D6)=%s  VERDE(D9)=%s\n", millis(), a ? "suelto" : "APRETADO", b ? "suelto" : "APRETADO"); last0 = a; last4 = b; }
  delay(5);
}
