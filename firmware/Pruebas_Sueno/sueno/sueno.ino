// Banco de pruebas de reposo para Kiro (XIAO RP2350). NO es el firmware de produccion.
// Comandos por serial (una linea, letra + segundos):  L60 = reposo ligero 12 MHz con USB
//   U60 = reposo ligero 12 MHz sin USB | P60 = power-state con SRAM retenida | Q60 = power-state todo apagado
//   D60 = dormant con LPOSC y alarma POWMAN | X60 = dormant ROSC con alarma POWMAN (relojes minimos)
//   K60 = clock gating (deep sleep WFI) con LPOSC y alarma POWMAN | S = estado | R = reiniciar
// Todo termina con rp2040.restart() (el temporizador POWMAN sobrevive). Resultados en powman scratch[0..4].
#include <Arduino.h>
#include "hardware/powman.h"
#include "hardware/xosc.h"
#include "hardware/pll.h"
#include "hardware/clocks.h"
#include "hardware/structs/rosc.h"
#include "hardware/structs/clocks.h"
#include "hardware/structs/powman.h"
#include "hardware/structs/scb.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "pico/time.h"

#define BTN_BLUE 0
#define BTN_GREEN 4
#define DISP_PWR 5
#define MAGIC 0xA5000000u
static uint32_t rosc_measure_freq_khz() { return frequency_count_khz(CLOCKS_FC0_SRC_VALUE_ROSC_CLKSRC); }
static void rosc_set_dormant() { rosc_hw->dormant = ROSC_DORMANT_VALUE_DORMANT; while (!(rosc_hw->status & ROSC_STATUS_STABLE_BITS)); }
static void rosc_restart() { rosc_hw->ctrl = ROSC_CTRL_ENABLE_VALUE_ENABLE << ROSC_CTRL_ENABLE_LSB; while (!(rosc_hw->status & ROSC_STATUS_STABLE_BITS)); }

static uint32_t crcFlash() {
  const uint8_t *p = (const uint8_t *)(XIP_BASE + PICO_FLASH_SIZE_BYTES - 4096);
  uint32_t c = 0xFFFFFFFFu;
  for (int i = 0; i < 4096; i++) { c ^= p[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (-(int32_t)(c & 1))); }
  return ~c;
}

static void powmanInit() {
  if (!powman_timer_is_running()) {
    uint32_t f = powman_timer_get_lposc_calib_freq();
    Serial.printf("[B] POWMAN no corria; LPOSC calib=%lu Hz\n", (unsigned long)f);
    powman_timer_set_1khz_tick_source_lposc_with_hz(f ? f : 32768);
    powman_timer_set_ms(0);
    powman_timer_start();
  }
}

static void markStart(uint32_t kind, uint32_t dur) {
  powman_hw->scratch[0] = MAGIC | kind;
  powman_hw->scratch[1] = (uint32_t)powman_timer_get_ms();
  powman_hw->scratch[2] = millis();
  powman_hw->scratch[3] = dur;
  powman_hw->scratch[4] = 0;
}
static void markEnd() {   // lo llama el codigo despues de despertar, antes del restart
  powman_hw->scratch[4] = (uint32_t)powman_timer_get_ms();
}

static void finish() {
  markEnd();
  delay(5);
  rp2040.restart();
}

static bool alarmFired = false;
static bool tickCb(repeating_timer_t *) { return true; }

// 1) Reposo ligero: clk_sys 12 MHz (XOSC), WFI; alarma de timer cada 1 s para despertar.
static void lightSleep(uint32_t sec, bool usbOn) {
  Serial.printf("[S] kind=%s dur=%lu pm=%llu millis=%lu\n", usbOn ? "L" : "U", (unsigned long)sec,
                (unsigned long long)powman_timer_get_ms(), (unsigned long)millis());
  Serial.flush();
  markStart(usbOn ? 1 : 2, sec);
  uint64_t end = powman_timer_get_ms() + sec * 1000ull;
  static repeating_timer_t rt;
  add_repeating_timer_ms(1000, tickCb, nullptr, &rt);
  clock_configure(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC, 0, XOSC_HZ, XOSC_HZ);
  clock_configure(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLK_REF, 0, XOSC_HZ, XOSC_HZ);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, XOSC_HZ, XOSC_HZ);
  clock_stop(clk_adc);
  if (!usbOn) { irq_set_enabled(USBCTRL_IRQ, false); clock_stop(clk_usb); pll_deinit(pll_usb); }
  pll_deinit(pll_sys);
  rosc_hw->ctrl = (ROSC_CTRL_ENABLE_VALUE_DISABLE << ROSC_CTRL_ENABLE_LSB);
  uint32_t lastP = 0;
  while (powman_timer_get_ms() < end) {
    __wfi();
    uint32_t now = (uint32_t)powman_timer_get_ms();
    if (usbOn && now - lastP >= 10000) { lastP = now; Serial.printf("[L] hb pm=%lu millis=%lu\n", (unsigned long)now, (unsigned long)millis()); }
  }
  finish();
}

static void prepPstate() {
  powman_set_debug_power_request_ignored(true);
  powman_hw->boot[0] = 0; powman_hw->boot[1] = 0; powman_hw->boot[2] = 0; powman_hw->boot[3] = 0;
}

// 2) power-state sleep (SWCORE off) con alarma. keepSram: SRAM0+SRAM1 encendidas.
static void pstateSleep(uint32_t sec, bool keepSram) {
  Serial.printf("[S] kind=%s dur=%lu pm=%llu millis=%lu state=%lx\n", keepSram ? "P" : "Q", (unsigned long)sec,
                (unsigned long long)powman_timer_get_ms(), (unsigned long)millis(), (unsigned long)powman_get_power_state());
  Serial.flush();
  delay(20);
  markStart(keepSram ? 3 : 4, sec);
  powman_power_state p0 = powman_get_power_state();
  powman_power_state off = p0;
  off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_SWITCHED_CORE);
  off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_XIP_CACHE);
  if (!keepSram) {
    off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_SRAM_BANK0);
    off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_SRAM_BANK1);
  }
  bool ok = powman_configure_wakeup_state(off, p0);
  prepPstate();
  powman_enable_alarm_wakeup_at_ms(powman_timer_get_ms() + sec * 1000ull);
  // Respaldo: boton azul (nivel bajo) tambien despierta
  powman_enable_gpio_wakeup(0, BTN_BLUE, false, false);
  powman_hw->scratch[6] = 0; powman_hw->scratch[7] = 0;
  int rc = powman_set_power_state(off);
  Serial.printf("[S] config_ok=%d set_rc=%d\n", (int)ok, rc); Serial.flush();
  if (rc != PICO_OK) { powman_disable_all_wakeups(); return; }
  save_and_disable_interrupts();
  while (true) __wfi();
}

// 3) dormant que mantiene LPOSC/POWMAN. mode 0: clk_ref=LPOSC, clk_sys=ROSC aux, ROSC dormant + gating. mode 1: igual sin gating.
static void dormantLposc(uint32_t sec, int mode) {
  Serial.printf("[S] kind=%s dur=%lu pm=%llu millis=%lu\n", mode == 0 ? "D" : "X", (unsigned long)sec,
                (unsigned long long)powman_timer_get_ms(), (unsigned long)millis());
  Serial.flush();
  delay(30);
  markStart(mode == 0 ? 5 : 6, sec);
  uint32_t rf = rosc_measure_freq_khz() * 1000;
  gpio_acknowledge_irq(BTN_BLUE, GPIO_IRQ_LEVEL_LOW);
  save_and_disable_interrupts();
  powman_timer_set_1khz_tick_source_lposc();   // usa la frecuencia calibrada
  clock_configure_undivided(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_LPOSC_CLKSRC, 0, 32 * 1000);
  clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_ROSC_CLKSRC, rf);
  clock_stop(clk_adc); clock_stop(clk_usb);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, rf, rf);
  pll_deinit(pll_sys); pll_deinit(pll_usb);
  xosc_disable();
  powman_enable_alarm_wakeup_at_ms(powman_timer_get_ms() + sec * 1000ull);
  gpio_set_dormant_irq_enabled(BTN_BLUE, GPIO_IRQ_LEVEL_LOW, true);   // respaldo por boton
  if (mode == 0) { clocks_hw->sleep_en0 = CLOCKS_SLEEP_EN0_CLK_REF_POWMAN_BITS; clocks_hw->sleep_en1 = 0; }
  scb_hw->scr |= M33_SCR_SLEEPDEEP_BITS;
  rosc_set_dormant();
  // al despertar: ROSC vuelve solo
  rosc_restart();
  clocks_hw->sleep_en0 = ~0u; clocks_hw->sleep_en1 = ~0u;
  powman_disable_alarm_wakeup();
  markEnd();
  rp2040.restart();
}

// 3b) deep sleep (WFI con SLEEPDEEP + clock gating, clk_ref=LPOSC) despertando por alarma POWMAN (sin dormant de osciladores)
static void gatedSleep(uint32_t sec) {
  Serial.printf("[S] kind=K dur=%lu pm=%llu millis=%lu\n", (unsigned long)sec, (unsigned long long)powman_timer_get_ms(), (unsigned long)millis());
  Serial.flush();
  delay(30);
  markStart(7, sec);
  uint32_t rf = rosc_measure_freq_khz() * 1000;
  save_and_disable_interrupts();
  powman_timer_set_1khz_tick_source_lposc();
  clock_configure_undivided(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_LPOSC_CLKSRC, 0, 32 * 1000);
  clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_ROSC_CLKSRC, rf);
  clock_stop(clk_adc); clock_stop(clk_usb);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, rf, rf);
  pll_deinit(pll_sys); pll_deinit(pll_usb);
  xosc_disable();
  powman_enable_alarm_wakeup_at_ms(powman_timer_get_ms() + sec * 1000ull);
  irq_set_enabled(POWMAN_IRQ_TIMER, true);
  clocks_hw->sleep_en0 = CLOCKS_SLEEP_EN0_CLK_REF_POWMAN_BITS; clocks_hw->sleep_en1 = 0;
  scb_hw->scr |= M33_SCR_SLEEPDEEP_BITS;
  __wfi();
  clocks_hw->sleep_en0 = ~0u; clocks_hw->sleep_en1 = ~0u;
  markEnd();
  rp2040.restart();
}

static void bootReport() {
  uint32_t s0 = powman_hw->scratch[0];
  Serial.printf("[B] boot pm=%llu millis=%lu chip_reset=%08lx state=%lx crcFlash=%08lx tick_run=%d\n",
                (unsigned long long)powman_timer_get_ms(), (unsigned long)millis(),
                (unsigned long)powman_hw->chip_reset, (unsigned long)powman_get_power_state(), (unsigned long)crcFlash(),
                (int)powman_timer_is_running());
  if ((s0 & 0xFF000000u) == MAGIC) {
    Serial.printf("[B] scratch: kind=%lu pm_ini=%lu ms_ini=%lu dur=%lu pm_fin=%lu (pm_fin 0 = no llego a marcar)\n",
                  (unsigned long)(s0 & 0xFF), (unsigned long)powman_hw->scratch[1], (unsigned long)powman_hw->scratch[2],
                  (unsigned long)powman_hw->scratch[3], (unsigned long)powman_hw->scratch[4]);
    powman_hw->scratch[0] = 0;
  }
}

void setup() {
  Serial.begin(115200);
  uint32_t t = millis();
  while (!Serial && millis() - t < 6000) {}
  Serial.printf("[B] serial_listo_a=%lu ms\n", (unsigned long)millis());
  powmanInit();
  pinMode(BTN_BLUE, INPUT_PULLUP);
  pinMode(DISP_PWR, OUTPUT); digitalWrite(DISP_PWR, HIGH);   // pantalla SIN energia (fuera de la prueba)
  bootReport();
  Serial.println("[B] LISTO");
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last >= 5000) {
    last = millis();
    Serial.printf("[H] pm=%llu millis=%lu\n", (unsigned long long)powman_timer_get_ms(), (unsigned long)millis());
  }
  static char buf[16]; static int n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (n > 0) {
        buf[n] = 0; n = 0;
        uint32_t sec = atoi(buf + 1); if (sec == 0) sec = 60;
        switch (buf[0]) {
          case 'L': lightSleep(sec, true); break;
          case 'U': lightSleep(sec, false); break;
          case 'P': pstateSleep(sec, true); break;
          case 'Q': pstateSleep(sec, false); break;
          case 'D': dormantLposc(sec, 0); break;
          case 'X': dormantLposc(sec, 1); break;
          case 'K': gatedSleep(sec); break;
          case 'S': bootReport(); break;
          case 'R': Serial.println("[B] reiniciando"); Serial.flush(); delay(50); rp2040.restart(); break;
        }
      }
    } else if (n < 15) buf[n++] = c;
  }
}
