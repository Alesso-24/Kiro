// test_powman_sleep.ino : banco de pruebas para las recetas A (P1.x) y B (reposo ligero).
// Compilar: arduino-cli compile --fqbn rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2 --build-property "compiler.cpp.extra_flags=-IC:/Users/jordi/OneDrive/Escritorio/Kiro/docs/ingenieria/snippets" test_powman_sleep
// NO es el firmware de Kiro. Subirlo SOBRESCRIBE Kiro_Eyes (respaldo en respaldos/v38_intro_kiro/).
// Pantalla/Q1 no se tocan aqui: poner la placa SIN pantalla o apagar Q1 (GPIO5 HIGH) al inicio.
// Serial 115200. Boton azul = GPIO0 (activo bajo). Comandos:
//   t          imprime reloj POWMAN (ms), fuente, motivo del arranque
//   a <s>      receta A: dormir <s> segundos en P1.7 (alarma) + boton azul
//   l <s>      receta B nivel L1: reposo ligero <s> s (alarma) + boton
//   L <s>      receta B nivel L2: ademas XOSC 12 MHz sin PLLs
//   c <s>      autocalibracion LPOSC: corre <s> s en LPOSC y compara con micros() (XOSC)
//   z          fija reloj POWMAN en 0 (detiene y arranca)
#include "kiro_pstate_sleep.h"
#include "kiro_light_sleep.h"

static const int BTN = 0;
static const int PIN_DISP_PWR = 5;

static void report(const char* tag) {
  uint32_t t = powman_hw->timer;
  Serial.printf("[%s] powman=%llu ms  run=%d usingXOSC=%d usingLPOSC=%d  fromP1=%d src=%u  chip_reset=0x%08lx\n",
                tag, (unsigned long long)kiroNowMs(), (int)powman_timer_is_running(),
                (int)((t & POWMAN_TIMER_USING_XOSC_BITS) != 0), (int)((t & POWMAN_TIMER_USING_LPOSC_BITS) != 0),
                (int)kiroWokeFromPstate(), (unsigned)kiroLastPwrupSource(), (unsigned long)powman_hw->chip_reset);
}

void setup() {
  pinMode(PIN_DISP_PWR, OUTPUT); digitalWrite(PIN_DISP_PWR, HIGH);   // Q1 off
  pinMode(BTN, INPUT_PULLUP);
  Serial.begin(115200);
  delay(1500);
  bool fromP1 = kiroWokeFromPstate();
  kiroTimerBegin(0);
  if (fromP1) kiroAfterPstateWake();
  Serial.println(fromP1 ? "== DESPERTE DE P1 ==" : "== arranque normal ==");
  report("boot");
}

void loop() {
  if (!Serial.available()) return;
  int c = Serial.read();
  if (c == '\n' || c == '\r' || c == ' ') return;
  uint32_t secs = Serial.parseInt();
  if (c == 't') report("now");
  else if (c == 'z') { powman_timer_stop(); powman_timer_set_ms(0); powman_timer_start(); report("zero"); }
  else if (c == 'a') {
    report("antes A"); Serial.printf("durmiendo %lu s (P1.7)\n", (unsigned long)secs); Serial.flush();
    while (digitalRead(BTN) == LOW) delay(10);
    int rc = kiroPstateSleep(kiroNowMs() + secs * 1000ULL, BTN, true);
    Serial.printf("NO durmio, rc=%d\n", rc);
  } else if (c == 'l' || c == 'L') {
    report("antes B"); Serial.printf("reposo ligero %lu s (%s)\n", (unsigned long)secs, c == 'L' ? "L2" : "L1"); Serial.flush();
    while (digitalRead(BTN) == LOW) delay(10);
    uint64_t t0 = kiroNowMs(); uint32_t m0 = millis();
    bool byBtn = (c == 'L') ? kiroLightSleepSlow(t0 + secs * 1000ULL, BTN) : kiroLightSleep(t0 + secs * 1000ULL, BTN);
    Serial.begin(115200);   // L2 para clk_usb: el CDC puede haberse caido
    Serial.printf("desperte por %s; delta powman=%llu ms, delta millis=%lu ms\n", byBtn ? "BOTON" : "alarma",
                  (unsigned long long)(kiroNowMs() - t0), (unsigned long)(millis() - m0));
    report("despues B");
  } else if (c == 'c') {
    powman_timer_set_1khz_tick_source_lposc();      // OTP
    uint64_t p0 = kiroNowMs(); uint64_t u0 = time_us_64();
    delay(secs * 1000);
    uint64_t p1 = kiroNowMs(); uint64_t u1 = time_us_64();
    double ratio = (double)(p1 - p0) * 1000.0 / (double)(u1 - u0);   // >1: LPOSC cuenta de mas (va rapido)
    Serial.printf("[cal] powman(LPOSC)=%llu ms, XOSC=%llu us, ratio=%.5f (1.00000 = exacto)\n",
                  (unsigned long long)(p1 - p0), (unsigned long long)(u1 - u0), ratio);
    powman_timer_set_1khz_tick_source_xosc();
  }
}
