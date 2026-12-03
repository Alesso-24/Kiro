// Solo pantalla GC9A01 en la PCB Kiro v1: sin acelerometro, sin DMA, sin overclock, SPI lento (8 MHz).
// Cada vuelta corta y da energia por Q1, reinicia la pantalla y muestra rojo, verde, azul, blanco y un dibujo.
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
const int CS = 27, DC = 28, SCK_P = 2, MOSI_P = 3, PWR = 5;   // PWR (Q1): LOW = encendida
Adafruit_GC9A01A tft(&SPI, DC, CS, -1);
void paso(const char* n, uint16_t c) { tft.fillScreen(c); Serial.println(n); delay(1200); }
void setup() { Serial.begin(115200); pinMode(PWR, OUTPUT); digitalWrite(PWR, HIGH); delay(1000); }
void loop() {
  static uint32_t v = 0;
  SPI.end();
  for (int p : {CS, DC, SCK_P, MOSI_P}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  digitalWrite(PWR, HIGH); Serial.println("pantalla SIN energia"); delay(800);
  digitalWrite(PWR, LOW); digitalWrite(CS, HIGH); Serial.println("pantalla CON energia (J1 pin 7 = 3.3 V)"); delay(200);
  SPI.setSCK(SCK_P); SPI.setTX(MOSI_P);
  tft.begin(8000000); tft.setRotation(2);
  Serial.printf("vuelta %lu\n", (unsigned long)++v);
  paso("ROJO", GC9A01A_RED); paso("VERDE", GC9A01A_GREEN); paso("AZUL", GC9A01A_BLUE); paso("BLANCO", GC9A01A_WHITE);
  tft.fillScreen(GC9A01A_BLACK);
  tft.fillCircle(75, 120, 38, GC9A01A_CYAN); tft.fillCircle(165, 120, 38, GC9A01A_CYAN);
  tft.setTextColor(GC9A01A_WHITE); tft.setTextSize(3); tft.setCursor(84, 190); tft.print("KIRO");
  Serial.println("DIBUJO"); delay(5000);
}
