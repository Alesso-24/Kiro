// kiro_light_sleep.h  (RECETA B: reposo ligero con WFI + clock gating, CPU sigue "viva")
// Autor: agente A (investigacion). Compila con Arduino-Pico 6.3.0 (RP2350, ARM). SIN PROBAR EN PLACA.
//
// La CPU, la SRAM y los pines quedan intactos: al despertar se continua en la linea siguiente (sin reinicio,
// sin perder variables, sin tocar pines). Coste: unos mA (ver informe) en vez de decenas de uA.
// Despierta por: alarma AON (POWMAN) y/o boton (GPIO nivel bajo).
//
// Nivel L1 (kiroLightSleep): solo SLEEP_EN (compuertas de reloj durante WFI). No cambia PLLs: al despertar
//        todo esta como estaba. Es el mas seguro.
// Nivel L2 (kiroLightSleepSlow): ademas baja clk_sys/ref a XOSC 12 MHz y apaga PLLs durante el sueno y
//        luego los restaura (ahorra los mA de los PLLs). Mas riesgo: toca relojes (SPI, USB, ADC).
#pragma once
#include <Arduino.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/powman.h"
#include "hardware/structs/scb.h"
#include "pico/runtime_init.h"

namespace kls {
static volatile bool woke = false;
static void aonIrq() {
  powman_timer_disable_alarm();   // el compare es >=: hay que desarmarlo o seguiria disparando
  woke = true;
}
static void gpioIrq(uint, uint32_t) { woke = true; }

// Duerme hasta wakeAtMs (reloj POWMAN, ms absolutos) o hasta que el GPIO btn quede en nivel bajo (btn<0: sin boton).
// Devuelve true si desperto por el boton, false si por alarma/otro.
static bool sleepCore(uint64_t wakeAtMs, int btn) {
  woke = false;
  const int aonIrqNum = POWMAN_IRQ_TIMER;
  irq_set_exclusive_handler(aonIrqNum, aonIrq);
  irq_set_enabled(aonIrqNum, true);
  if (wakeAtMs) powman_timer_enable_alarm_at_ms(wakeAtMs);

  if (btn >= 0) {
    gpio_set_input_enabled(btn, true);
    gpio_set_irq_enabled_with_callback(btn, GPIO_IRQ_LEVEL_LOW, true, gpioIrq);
  }

  // Relojes que SI siguen durante el sueno: solo el de la interfaz POWMAN (para la alarma).
  // El IRQ de GPIO nivel no necesita reloj de sistema (igual que en low_power_sleep_until_gpio_pin_state).
  clock_dest_bitset_t keep = clock_dest_bitset_none();
  clock_dest_bitset_add(&keep, CLK_DEST_REF_POWMAN);
  clock_gate_sleep_en(&keep);

  scb_hw->scr |= M33_SCR_SLEEPDEEP_BITS;                  // sueno profundo del M33 (como el SDK)
  while (!woke && !(btn >= 0 && gpio_get(btn) == 0)) __wfi();
  scb_hw->scr &= ~M33_SCR_SLEEPDEEP_BITS;

  // Restaurar TODAS las compuertas de reloj para el WFI normal posterior (el SDK hace lo mismo)
  clock_dest_bitset_t all = clock_dest_bitset_all();
  clock_gate_sleep_en(&all);

  bool byBtn = (btn >= 0 && gpio_get(btn) == 0);
  powman_timer_disable_alarm();
  irq_set_enabled(aonIrqNum, false);
  if (btn >= 0) {
    gpio_set_irq_enabled(btn, GPIO_IRQ_LEVEL_LOW, false);
    gpio_acknowledge_irq(btn, GPIO_IRQ_LEVEL_LOW);
  }
  return byBtn;
}
}  // namespace kls

// L1: seguro. Mantiene PLLs. Con CPU a 250 MHz esperar del orden de 5-7 mA (medido por el SDK en Pico 2 con
// PLLs activos; ver informe). Para pruebas de que "el reloj POWMAN sigue" y de que el boton despierta.
inline bool kiroLightSleep(uint64_t wakeAtMs, int btn) {
  return kls::sleepCore(wakeAtMs, btn);
}

// L2: baja a XOSC 12 MHz, apaga PLLs, duerme, y restaura con la receta del core (set_sys_clock_khz) mas lo
// que hace Kiro_Eyes en setup() (clk_peri = clk_sys). IMPORTANTE: el SPI y el DMA de pantalla deben estar
// quietos (pushWait()) y el USB desconectado/sin uso (el reloj USB se para: el puerto serie se cae).
inline bool kiroLightSleepSlow(uint64_t wakeAtMs, int btn, uint32_t fCpuKhz = 250000) {
  uint32_t irq = save_and_disable_interrupts();
  clock_configure(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC, 0, XOSC_HZ, XOSC_HZ);
  clock_configure(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLK_REF, 0, XOSC_HZ, XOSC_HZ);
  clock_stop(clk_adc); clock_stop(clk_usb);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, XOSC_HZ, XOSC_HZ);
  pll_deinit(pll_sys); pll_deinit(pll_usb);
  restore_interrupts(irq);

  bool byBtn = kls::sleepCore(wakeAtMs, btn);

  // Restaurar relojes como el arranque: runtime_init_clocks() deja PLL_USB 48 MHz y clk_adc/clk_usb;
  // luego el core de Arduino-Pico sube la CPU con set_sys_clock_khz(F_CPU/1000, true).
  runtime_init_clocks();
  set_sys_clock_khz(fCpuKhz, true);
  uint32_t fsys = clock_get_hz(clk_sys);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, fsys, fsys);
  return byBtn;
}
