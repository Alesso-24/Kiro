// kiro_pstate_sleep.h  (RECETA A: reposo profundo P1.x con POWMAN, reloj AON corriendo)
// Autor: agente A (investigacion). Compila con Arduino-Pico 6.3.0, FQBN rp2040:rp2040:seeed_xiao_rp2350
// SIN PROBAR EN PLACA (el agente B debe verificar). Replica a mano lo que hace pico_low_power (SDK 2.x)
// sin enlazar low_power.c (ese objeto exige simbolos __persistent_data_start__/end__ que el linker de
// Arduino-Pico no define).
//
// Idea: el nucleo conmutado (CPU, perifericos, USB, PLLs, XOSC) se APAGA. Solo vive el dominio AON:
// temporizador POWMAN (reloj de Kiro), registros SCRATCH0..7, alarma y wake por GPIO.
// Al despertar: ARRANQUE COMPLETO (setup() otra vez, como un reinicio), pero el temporizador sigue.
#pragma once
#include <Arduino.h>
#include "pico/stdlib.h"
#include "hardware/powman.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/structs/powman.h"
#include "hardware/regs/powman.h"

// ---------------------------------------------------------------- reloj base
// Llamar en setup(). Si el temporizador no corre (primer arranque tras POR), lo pone en startMs y lo arranca.
// Despierto se usa XOSC (preciso); antes de dormir se pasa a LPOSC (lo hace kiroPstateSleep).
inline void kiroTimerBegin(uint64_t startMs) {
  if (!powman_timer_is_running()) {
    powman_timer_set_ms(startMs);
    powman_timer_start();
  }
  powman_timer_set_1khz_tick_source_xosc();   // exige clk_ref = XOSC (es lo normal tras el arranque)
}
inline uint64_t kiroNowMs() { return powman_timer_get_ms(); }

// ---------------------------------------------------------------- motivo del arranque
inline bool kiroWokeFromPstate() { return (powman_hw->chip_reset & POWMAN_CHIP_RESET_HAD_SWCORE_PD_BITS) != 0; }
// 0 = reset de chip, 1..4 = GPIO wake 0..3, 5 = debugger, 6 = alarma
inline uint8_t kiroLastPwrupSource() { return (uint8_t)(powman_hw->last_swcore_pwrup & 0x7f); }
// Tras despertar de P1: limpiar fuentes de wake y volver a XOSC.
inline void kiroAfterPstateWake() {
  powman_disable_all_wakeups();
  powman_timer_set_1khz_tick_source_xosc();
}

// ---------------------------------------------------------------- dormir
// Prepara todo y apaga el nucleo. NO vuelve si tiene exito (el despertar es un arranque nuevo).
// Devuelve <0 solo si no pudo dormir (p.ej. boton ya pulsado = wake pendiente => PICO_ERROR_PRECONDITION_NOT_MET).
//   wakeAtMs   : instante absoluto POWMAN (ms) de la alarma; 0 = sin alarma
//   wakeGpio   : GPIO de despertar (nivel); -1 = ninguno
//   activeLow  : true si el boton lleva a GND al pulsarlo (pull-up)
//   lposcHz    : frecuencia LPOSC medida/calibrada (Hz); 0 = valor de OTP de fabrica
// ANTES de llamar: pantalla apagada (Q1), lineas SPI a nivel bajo, GPIO19 bajo, y para cada pin de
// bateria/ADC sin uso: gpio_set_input_enabled(pin,false) (errata E9: IE habilitado con tension intermedia = fuga).
inline int kiroPstateSleep(uint64_t wakeAtMs, int wakeGpio, bool activeLow, uint32_t lposcHz = 0) {
  powman_disable_all_wakeups();

  // 1. El temporizador debe estar en LPOSC (el XOSC se detiene con el nucleo; el sistema lo revierte
  //    solo, pero se hace explicito como en el SDK) y con la frecuencia calibrada.
  if (lposcHz) powman_timer_set_1khz_tick_source_lposc_with_hz(lposcHz);
  else         powman_timer_set_1khz_tick_source_lposc();

  // 2. Un depurador conectado impediria dormir.
  powman_set_debug_power_request_ignored(true);

  // 3. Estado de reposo = P1.7 (nucleo, XIP y ambas SRAM apagados, el mas bajo). Estado al despertar = el actual (P0.0).
  const powman_power_state sleepState = POWMAN_POWER_STATE_NONE;
  const powman_power_state wakeState = powman_get_power_state();
  if (!powman_configure_wakeup_state(sleepState, wakeState)) return PICO_ERROR_INVALID_STATE;

  // 4. Arranque normal al despertar (vector POWMAN desactivado). SCRATCH0..7 quedan para uso propio.
  powman_hw->boot[0] = 0; powman_hw->boot[1] = 0; powman_hw->boot[2] = 0; powman_hw->boot[3] = 0;

  // 5. Regulador de nucleo a modo bajo consumo (hay que desbloquear VREG para que pueda cambiar)
  hw_set_bits(&powman_hw->vreg_ctrl, POWMAN_PASSWORD_BITS | POWMAN_VREG_CTRL_UNLOCK_BITS);

  // 6. Fuentes de despertar
  if (wakeAtMs) powman_enable_alarm_wakeup_at_ms(wakeAtMs);
  if (wakeGpio >= 0) powman_enable_gpio_wakeup(0, (uint32_t)wakeGpio, /*edge=*/false, /*high=*/!activeLow);

  // 7. Pedir el estado y esperar a que ambos nucleos hagan WFI
  uint32_t irq = save_and_disable_interrupts();
  int rc = powman_set_power_state(sleepState);
  if (rc != PICO_OK) {            // p.ej. wake ya pendiente (REQ_IGNORED) o estado invalido
    powman_disable_all_wakeups();
    restore_interrupts(irq);
    return rc;
  }
  while (true) __wfi();           // el chip se apaga aqui; al despertar arranca de cero
  return 0;                       // inalcanzable
}
