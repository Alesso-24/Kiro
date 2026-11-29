// power_policy.h  (Kiro, informe docs/ingenieria/04-energia-y-bateria.md)
// Politica de bateria baja con histeresis. C++ puro, sin dependencias de Arduino ni del SDK:
// se puede probar en el arnes de PC. NO esta integrado en firmware\ (lo integra el asistente principal).
//
// Todos los voltajes son LECTURAS del medidor de la XIAO (GPIO19 alto, analogRead(29) x 3.3/4095 x 2),
// NO voltajes reales de la pila: cerca de 3.4 V el LDO de 3.3 V de la XIAO puede estar cerca de su
// caida y la referencia del ADC (la propia rueda de 3V3) baja, lo que hace que la lectura salga ALTA
// (ESTIMACION, ver informe seccion 4.2). Calibrar con el multimetro (informe seccion 7, medicion M8)
// y ajustar PP_V_OFFSET.
#pragma once
#include <stdint.h>

namespace pp {

// ---------------- Umbrales (voltios de lectura filtrada y compensada) ----------------
constexpr float PP_V_WARN_ENTER   = 3.50f;  // aviso: "bateria baja" (ojos rojos, sin dramatismo)
constexpr float PP_V_WARN_EXIT    = 3.56f;  // sale del aviso (histeresis 60 mV)
constexpr float PP_V_SLEEP_ENTER  = 3.40f;  // guardar hora y entrar a reposo profundo
constexpr float PP_V_SLEEP_EXIT   = 3.47f;  // solo se considera "recuperada" tras cargar
constexpr float PP_V_LOCKOUT      = 3.33f;  // al despertar con menos que esto: parpadeo rojo y a dormir de nuevo
constexpr float PP_V_ABSOLUTE_MIN = 3.20f;  // por debajo: no encender pantalla, solo dormir (proteger la pila)
constexpr float PP_V_OFFSET       = 0.00f;  // correccion de calibracion (multimetro - lectura), a medir

// ---------------- Compensacion por carga ----------------
// V_pila ~= V_lectura + R_int * I_carga. R_int es ESTIMACION (celda pequena + cable + JST), medir con M9.
constexpr float PP_R_INT_OHM      = 0.30f;
constexpr float PP_I_SCREEN_ON_A  = 0.065f; // ESTIMACION del consumo con pantalla (informe seccion 1)
constexpr float PP_I_SCREEN_OFF_A = 0.003f;

// ---------------- Muestreo y filtro ----------------
constexpr uint32_t PP_SAMPLE_MS_DAY   = 1000;     // pantalla encendida: 1 lectura/s (como hoy)
constexpr uint32_t PP_SAMPLE_MS_NIGHT = 60000;    // reposo ligero: 1 lectura/min (el divisor de la XIAO solo se enciende al leer)
constexpr int      PP_MEDIAN_N        = 5;        // mediana de las ultimas 5 lecturas ya promediadas (16 muestras ADC cada una)
constexpr int      PP_CONFIRM_DAY     = 30;       // lecturas seguidas bajo el umbral antes de actuar (30 s de dia)
constexpr int      PP_CONFIRM_NIGHT   = 3;        // 3 min de noche (la carga es constante, hay menos ruido)
constexpr uint32_t PP_AFTER_UNPLUG_MS = 60000;    // tras quitar USB, esperar 60 s a que el voltaje se relaje antes de decidir

// ---------------- Persistencia ----------------
constexpr uint32_t PP_SAVE_PERIOD_MIN = 60;       // guardar hora en flash como maximo cada 60 min (desgaste)

enum class BattLevel : uint8_t { Ok = 0, Warn = 1, SleepNow = 2, Lockout = 3 };

struct Policy {
  float    ring[PP_MEDIAN_N] = {0};
  int      ringN = 0, ringPos = 0;
  BattLevel level = BattLevel::Ok;
  int      belowCount = 0;
  uint32_t unplugAtMs = 0;
  bool     prevUsb = false;
  float    filtered = 0;

  static float median5(const float* a, int n) {
    float t[PP_MEDIAN_N];
    for (int i = 0; i < n; i++) t[i] = a[i];
    for (int i = 1; i < n; i++) { float k = t[i]; int j = i - 1; while (j >= 0 && t[j] > k) { t[j + 1] = t[j]; j--; } t[j + 1] = k; }
    return t[n / 2];
  }

  // vRaw: lectura ya promediada (16 muestras ADC). screenOn: pantalla encendida durante la lectura.
  // usb: USB enumerado o cargador detectado por tendencia (ya existe en pollBattery).
  // night: true en reposo ligero (cambia el numero de confirmaciones).
  // Devuelve el nivel; "SleepNow" significa: guardar hora (Clock::save) y llamar a deep sleep con el reloj contando.
  BattLevel update(float vRaw, bool screenOn, bool usb, bool night, uint32_t nowMs) {
    float comp = (screenOn ? PP_I_SCREEN_ON_A : PP_I_SCREEN_OFF_A) * PP_R_INT_OHM;
    float v = vRaw + comp + PP_V_OFFSET;
    ring[ringPos] = v; ringPos = (ringPos + 1) % PP_MEDIAN_N; if (ringN < PP_MEDIAN_N) ringN++;
    filtered = median5(ring, ringN);

    if (usb) {                       // cargando: la lectura esta inflada (+0.1 a +0.2 V, ESTIMACION): no se decide nada
      level = BattLevel::Ok; belowCount = 0; prevUsb = true; return level;
    }
    if (prevUsb) { prevUsb = false; unplugAtMs = nowMs; ringN = 0; ringPos = 0; }   // reinicia el filtro al quitar el cable
    if (nowMs - unplugAtMs < PP_AFTER_UNPLUG_MS && unplugAtMs != 0) return level;    // relajacion post-carga

    int need = night ? PP_CONFIRM_NIGHT : PP_CONFIRM_DAY;
    // Estado actual manda sobre la histeresis: se sube de nivel con "enter", se baja solo con "exit".
    if (filtered < PP_V_ABSOLUTE_MIN) { level = BattLevel::Lockout; return level; }
    if (filtered < PP_V_SLEEP_ENTER) { if (++belowCount >= need) level = BattLevel::SleepNow; }
    else belowCount = 0;

    if (level == BattLevel::SleepNow || level == BattLevel::Lockout) {
      if (filtered > PP_V_SLEEP_EXIT) level = BattLevel::Warn;   // solo ocurre tras cargar (sube >70 mV)
    } else if (level == BattLevel::Warn) {
      if (filtered > PP_V_WARN_EXIT) level = BattLevel::Ok;
    } else {
      if (filtered < PP_V_WARN_ENTER) level = BattLevel::Warn;
    }
    return level;
  }

  // Llamar al despertar de deep sleep (boton): true = mostrar un parpadeo rojo de 1.5 s y volver a dormir sin cargar.
  static bool lockoutOnWake(float vFilteredScreenOff, bool usb) {
    return !usb && vFilteredScreenOff < PP_V_LOCKOUT;
  }
};

}  // namespace pp
