// Mide como se comporta cada linea al soltarla (sin pull interno): sube sola? baja sola?
struct P { const char* n; int g; };
const P PINS[] = {{"D0 VBAT_DIV",26},{"D1 DISP_CS",27},{"D2 DISP_DC",28},{"D3 DISP_PWR",5},{"D4 I2C_SDA",6},{"D5 I2C_SCL",7},
                  {"D6 BTN1",0},{"D7 LIS_INT2",1},{"D8 SPI_SCK",2},{"D9 BTN2",4},{"D10 SPI_MOSI",3}};
// devuelve microsegundos hasta que la linea llegue a 'target' tras soltarla; 9999 = nunca
int settle(int g, int from, int target) {
  pinMode(g, OUTPUT); digitalWrite(g, from); delayMicroseconds(300);
  pinMode(g, INPUT);
  uint32_t t = micros();
  while (micros() - t < 3000) { if (digitalRead(g) == target) return micros() - t; }
  return 9999;
}
void run() {
  Serial.println("\nlinea         suelta-desde-LOW(sube en us)  suelta-desde-HIGH(baja en us)  lectura-libre  diagnostico");
  for (auto& p : PINS) {
    int up = settle(p.g, 0, 1);      // desde 0, tiempo para llegar a 1
    int dn = settle(p.g, 1, 0);      // desde 1, tiempo para llegar a 0
    pinMode(p.g, INPUT); delay(5);
    int rd = digitalRead(p.g);
    const char* d;
    if (up < 100 && dn >= 9999) d = "pull-up a 3V3 (ok si es I2C/PWR)";
    else if (up >= 9999 && dn < 100) d = "!! CAMINO A GND (corto o chip sujetandola)";
    else if (up >= 9999 && dn >= 9999) d = "flotante (sin conexion)";
    else d = "ambiguo (resistivo)";
    Serial.printf("%-13s %-28d  %-29d  %-13d  %s\n", p.n, up, dn, rd, d);
  }
}
void recover() {
  Serial.println("\nRecuperacion SDA con SCL manejada activamente:");
  pinMode(6, INPUT);
  Serial.printf("  SDA antes=%d\n", digitalRead(6));
  pinMode(7, OUTPUT);
  for (int i = 0; i < 18; i++) { digitalWrite(7, LOW); delayMicroseconds(20); digitalWrite(7, HIGH); delayMicroseconds(20); }
  pinMode(7, INPUT);
  Serial.printf("  SDA despues de 18 pulsos reales=%d\n", digitalRead(6));
}
void setup() { Serial.begin(115200); }
void loop() { run(); recover(); delay(4000); }
