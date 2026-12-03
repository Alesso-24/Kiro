// Para medir con multimetro: pantalla con energia y las 4 lineas de datos (J1 pines 2-5) alternando 3.3 V / 0 V cada 3 s.
const int L[] = {27, 28, 3, 2};   // CS (D1), DC (D2), MOSI (D10), SCK (D8)
void setup() { Serial.begin(115200); pinMode(5, OUTPUT); digitalWrite(5, LOW); for (int p : L) pinMode(p, OUTPUT); }
void loop() {
  static bool h = false; h = !h;
  for (int p : L) digitalWrite(p, h);
  Serial.println(h ? "J1 pines 2-5 = 3.3 V" : "J1 pines 2-5 = 0 V");
  delay(3000);
}
