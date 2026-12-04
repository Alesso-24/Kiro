// Kiro_Eyes - ojos de gelatina "Lil Guy" a color para GC9A01 (240x240 redonda) con XIAO RP2350
//
// Fluidez / sin parpadeo:
//   * Se dibuja TODO en un framebuffer RGB565 en RAM (doble buffer) y nunca se toca la pantalla
//     mientras se dibuja (nada de fillScreen directo -> no hay parpadeo).
//   * El cuadro terminado se manda por DMA (SPI0 a 16 bits) mientras la CPU ya dibuja el siguiente.
//   * Solo se envian las filas que cambiaron (la zona de los ojos), no los 240 renglones.
//   * Bordes con anti-aliasing (cobertura por pixel), fisica con paso de tiempo real (dt).
//
// Pines: SCL=D8(GPIO2) SDA=D10(GPIO3) DC=D0(GPIO26) CS=D1(GPIO27) RST=D2(GPIO28)
//        Boton azul=D6(GPIO0)  Boton verde=D7(GPIO1)  (a GND, INPUT_PULLUP)
//
// Botones: azul corto = siguiente emocion | azul largo (0.8 s) = ver bateria
//          verde = amor mientras se mantiene | verde 5 s = renacer (criatura nueva, se guarda en EEPROM)
// Serial (115200) para pruebas: ver CLAUDE.md (seccion Serial).
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include "hardware/dma.h"
#include "hardware/spi.h"
#include "hardware/clocks.h"
#include "hardware/xosc.h"
#include "hardware/pll.h"
#include "hardware/structs/rosc.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/powman.h"
#include "hardware/watchdog.h"
#include "hardware/structs/powman.h"
#include <math.h>
#include <EEPROM.h>
#include <tusb.h>
#include "Clock.h"
#include "PowerPolicy.h"

// KIRO_PCB = 1: pinout de la PCB Kiro v1 (D2=DC, sin RST, DISP_PWR=D3, boton verde=D9). 0 = protoboard original.
#define KIRO_PCB 1
// KIRO_NO_BTN = 1: ignora los botones (en la PCB de prueba D9 esta a GND y simularia un verde apretado). Sin acelerometro: aun no se usa.
#define KIRO_NO_BTN 0
#define ALLOW_REBIRTH 1   // 1 = verde 5 s renace (borra la criatura). Serial R tambien.
#if KIRO_PCB
#define PIN_SCK 2
#define PIN_MOSI 3
#define PIN_DC 28
#define PIN_CS 27
#define PIN_RST -1            // RST del display fijo a 3V3 en la PCB: no hay reset por hardware
#define PIN_DISP_PWR 5        // gate de Q1 (BSS84): LOW = display con energia
#define BTN_BLUE 0
#define BTN_GREEN 4           // D9 (D7=GPIO1 es LIS_INT2 en la PCB)
#else
#define PIN_SCK 2
#define PIN_MOSI 3
#define PIN_DC 26
#define PIN_CS 27
#define PIN_RST 28
#define BTN_BLUE 0
#define BTN_GREEN 1
#endif
uint32_t spiHz = 12500000UL;   // modo suave (2026-12-04): J1 con puentes intermitentes. Serial "f" lo cambia en vivo.
#define FRAME_US 16667UL  // objetivo 60 fps

#include "EyesCore.h"
#include "Accel.h"

Adafruit_GC9A01A tft(&SPI, PIN_DC, PIN_CS, PIN_RST);
static uint16_t bufA[W * H] __attribute__((aligned(4)));
static uint16_t bufB[W * H] __attribute__((aligned(4)));
uint16_t* shown = bufB;   // el que se esta mandando / ya mandado
int dmaCh = -1;
bool dmaBusy = false;
bool fullAlways = false;   // PRUEBA (serial F): mandar siempre los 240 renglones
bool forceFull = false;  // tras un fallo de DMA/SPI se reenvia la pantalla completa

// ---------- Pantalla: envio por DMA ----------
void pushWait() {
  if (!dmaBusy) return;
  uint32_t tw = micros();   // con limite de tiempo: si el DMA/SPI se atora, se aborta en vez de congelar el firmware
  while (dma_channel_is_busy(dmaCh) && (micros() - tw) < 150000UL) {}
  if (dma_channel_is_busy(dmaCh)) { dma_channel_abort(dmaCh); forceFull = true; }
  tw = micros();
  while (spi_is_busy(spi0) && (micros() - tw) < 50000UL) {}
  // IMPORTANTE: el core NO restaura el formato si los ajustes no cambian; sin esto los comandos del
  // siguiente cuadro salen de 16 bits, la ventana se corrompe y la pantalla se congela / queda negra.
  spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  tft.endWrite();
  dmaBusy = false;
}

void pushStart(const uint16_t* buf, int y0, int y1) {
  int rows = y1 - y0 + 1;
  tft.startWrite();
  spi_set_baudrate(spi0, spiHz);
  tft.setAddrWindow(0, y0, W, rows);
  gpio_put(PIN_DC, 1);
  spi_set_format(spi0, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);  // 16 bits = RGB565 big-endian directo
  dma_channel_config c = dma_channel_get_default_config(dmaCh);
  channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
  channel_config_set_dreq(&c, spi_get_dreq(spi0, true));
  channel_config_set_read_increment(&c, true);
  channel_config_set_write_increment(&c, false);
  dma_channel_configure(dmaCh, &c, &spi_get_hw(spi0)->dr, buf + y0 * W, rows * W, true);
  dmaBusy = true;
}


// ---------- Reconexion en caliente de la pantalla (PCB) ----------
// El GC9A01 de 7 pines no tiene MISO ni RST por hardware: no se puede saber si esta conectado. Si la pantalla
// pierde contacto o energia vuelve en reposo (apagada y sin configurar). Solucion: cada HOT_MS se corta y vuelve
// la energia con Q1 (equivale a un reset) y se reinicializa; ~0.5 s de pantalla negra. 'H' lo activa/desactiva.
bool hotplug = false;   // activar con "H" por serial si la pantalla va apoyada sin soldar
uint32_t hotT = 0;
const uint32_t HOT_MS = 5000;
bool reinitDone = false;
void displayPower(bool on) {
#if KIRO_PCB
  pinMode(PIN_DISP_PWR, OUTPUT);
  digitalWrite(PIN_DISP_PWR, on ? LOW : HIGH);
#else
  (void)on;
#endif
}
// SCK, MOSI, DC y CS a 12 mA: margen frente a fugas leves en las soldaduras a mano de J1
static void lineasFuertes() { for (int p : {PIN_SCK, PIN_MOSI, PIN_DC, PIN_CS}) gpio_set_drive_strength(p, GPIO_DRIVE_STRENGTH_4MA); }
void displayReinit(bool cycle) {
  pushWait();
  if (cycle) { displayPower(false); delay(120); displayPower(true); delay(40); }
  tft.begin(spiHz);
  lineasFuertes();
  tft.setRotation(2);
  forceFull = true;     // reenviar el cuadro completo
  reinitDone = true;
}
#include "Salud.h"

struct Btn { uint8_t pin; bool down; bool longDone; uint32_t t0; uint32_t lastChg; };
Btn bBlue = {BTN_BLUE, false, false, 0, 0}, bGreen = {BTN_GREEN, false, false, 0, 0};
bool comboDone = false;

// ---------- Criatura guardada (PROVISIONAL): la semilla se guarda en flash; al encender NO vuelve a nacer; verde 5 s = renacer y guardar la nueva ----------
const uint32_t SEED_MAGIC = 0xA110C0DFu;
bool loadSeed(uint32_t* seed) {
  uint32_t magic = 0; EEPROM.get(0, magic);
  if (magic != SEED_MAGIC) return false;
  EEPROM.get(4, *seed);
  return true;
}
void saveSeed(uint32_t seed) { EEPROM.put(0, SEED_MAGIC); EEPROM.put(4, seed); EEPROM.commit(); }
void doRebirth(uint32_t now) {                  // boton verde 5 s: criatura nueva (forma, colores, personalidad), nace y se guarda
  uint32_t ns = rp2040.hwrand32();
  saveSeed(ns);
  evNewCreature(now, ns * 2246822519u + 374761393u);
  evBirth(now, (int)(ns >> 7));
  Serial.println("renacer: criatura nueva guardada");
}
bool greenRebirthDone = false;

// ---------- Reloj (POWMAN + Clock.h), ciclos de sueno y reposo profundo CON EL RELOJ CONTANDO ----------
// Medido en la placa (docs/ingenieria/02-pruebas-en-placa.md): el temporizador POWMAN sigue contando en el "power-state sleep"
// (nucleo y SRAM apagados), la alarma despierta a +N s exactos y scratch[0..5] y la flash quedan intactos. El despertar es un
// ARRANQUE EN FRIO: setup() lo detecta con scratch[0] y reconstruye criatura, reloj y ciclo sin encender la pantalla.
// El dormant anterior (xosc_dormant) paraba el reloj y se descarta.
#ifndef KIRO_PSTATE_SLEEP
#define KIRO_PSTATE_SLEEP 0   // 1 = reposo profundo POWMAN (colgaba la placa; sin resolver). 0 = reposo ligero seguro
#endif
#define KS_MAGIC 0x4B53u              // 'KS': marca (16 bits altos de scratch[0]) de que el chip esta o estuvo en reposo profundo
enum { KSF_TEST = 1, KSF_MANUAL = 2, KSF_LOWBAT = 4, KSF_NIGHT = 8, KSF_IDLE = 16 };   // motivo del reposo (4 bits)
static uint64_t clkRaw() { return powman_timer_get_ms(); }
static bool clkRead(size_t o, uint8_t* b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = EEPROM.read(o + i); return true; }
static bool clkWrite(size_t o, const uint8_t* b, size_t n) { for (size_t i = 0; i < n; i++) EEPROM.write(o + i, b[i]); return true; }
static bool clkCommit() { return EEPROM.commit(); }
kclock::Clock gClock;
kclock::BootKind gBootKind = kclock::BOOT_NUEVO;
pp::Policy gPol;
#define SLEEP_BROKEN_MAGIC 0xB0A0DEADu   // scratch[6]: el reposo profundo fallo (watchdog lo rescato); no se vuelve a intentar hasta quitar la pila
static bool sleepBroken() { return powman_hw->scratch[6] == SLEEP_BROKEN_MAGIC; }
bool allowSleepWithUsb = false;   // serial W1: probar el reposo profundo con USB conectado (solo para pruebas)
bool nightSleepNow = false;       // pantalla apagada por el ciclo nocturno
static char bootMsg[240] = "";    // el USB aun no enumera al arrancar: se imprime en loop() un poco despues
static bool restoredFromSleep = false, wokenByButton = false;
bool blueSleepDone = false;

static uint32_t u32f(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float f32u(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

static void powmanStart() {       // el temporizador sobrevive a reinicios; solo arranca si no corria (primer encendido o pila sin energia)
  if (!powman_timer_is_running()) {
    uint32_t f = powman_timer_get_lposc_calib_freq();
    powman_timer_set_1khz_tick_source_lposc_with_hz(f ? f : 32768);
    powman_timer_set_ms(0);
    powman_timer_start();
  }
}
static bool usbPresent(uint32_t waitMs) {
  uint32_t t = millis();
  while (millis() - t < waitMs) { if (tud_mounted() && !tud_suspended()) return true; delay(10); }
  return tud_mounted() && !tud_suspended();
}
static float readBattV() {        // lectura con pantalla apagada (las decisiones de bateria se toman asi)
  pinMode(19, OUTPUT); digitalWrite(19, HIGH);
  analogReadResolution(12);
  delay(20);
  uint32_t s = 0; for (int i = 0; i < 16; i++) s += analogRead(29);
  digitalWrite(19, LOW);
  return (s / 16.0f) * 3.3f / 4095.0f * 2.0f;
}
static uint32_t nightInterval() { // segundos hasta la proxima revision: cada 15 min, y la pantalla vuelve 15 min antes de despertar
  float m = Circ::wrapH(circ.prevTod / 3600.0f - circ.bedH);
  float s = (circ.nightDurH - m) * 3600.0f - 900.0f;
  if (s > 900.0f) s = 900.0f;
  if (s < 30.0f) s = 30.0f;
  return (uint32_t)s;
}
static void displaySleepCmds() { imuOff();   // pantalla fuera: DISPOFF + SLPIN, Q1 corta la energia, lineas a bajo (sin energia no deben empujar corriente)
  pushWait();
  tft.sendCommand(0x28);
  tft.sendCommand(0x10);
  delay(20);
  displayPower(false);
  const int lines[4] = {PIN_SCK, PIN_MOSI, PIN_CS, PIN_DC};
  for (int i = 0; i < 4; i++) { pinMode(lines[i], OUTPUT); digitalWrite(lines[i], LOW); }
}
// power-state sleep de POWMAN con alarma en `sec` segundos (y el boton azul como respaldo). No vuelve si todo sale bien.
// Apagado REAL (azul 3 s / bateria casi agotada): RP2350 en DORMANT (oscilador detenido, ~microamperios), despierta con el boton azul
// y reinicia limpio (la criatura se conserva). Probado en la placa el 2026-11-28. No cuenta el tiempo (no importa).
static void dormantUntilBlue() {
  pinMode(19, OUTPUT); digitalWrite(19, LOW);
  while (digitalRead(BTN_BLUE) == LOW) delay(10);
  delay(100);
  pinMode(BTN_BLUE, INPUT_PULLUP);
  gpio_acknowledge_irq(BTN_BLUE, GPIO_IRQ_LEVEL_LOW);
  save_and_disable_interrupts();
  clock_configure(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC, 0, XOSC_HZ, XOSC_HZ);
  clock_configure(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLK_REF, 0, XOSC_HZ, XOSC_HZ);
  clock_stop(clk_adc); clock_stop(clk_usb); clock_stop(clk_peri);
  pll_deinit(pll_sys); pll_deinit(pll_usb);
  rosc_hw->ctrl = (ROSC_CTRL_ENABLE_VALUE_DISABLE << ROSC_CTRL_ENABLE_LSB);
  gpio_set_dormant_irq_enabled(BTN_BLUE, GPIO_IRQ_LEVEL_LOW, true);
  xosc_dormant();
  rp2040.restart();
}
static void pstateSleep(uint32_t sec, uint8_t reason, bool saveFlash) {
#if !KIRO_PSTATE_SLEEP
  if (reason == KSF_MANUAL || reason == KSF_LOWBAT || reason == KSF_NIGHT || reason == KSF_IDLE) { gClock.saveNow(); dormantUntilBlue(); }
  // Reposo LIGERO (2026-11-29): el power-state sleep colgo la placa en pruebas (N20 y N30, incluso con VREG desbloqueado y watchdog),
  // asi que por defecto NO se usa. El chip sigue vivo con __wfi (el reloj y el circadiano siguen contando), pantalla ya apagada.
  // Despierta a los `sec` segundos o con el boton azul. Vuelve siempre.
  (void)reason; (void)saveFlash;
  Serial.printf("[SLEEP] reposo ligero %lu s (pantalla apagada, reloj activo)\n", (unsigned long)sec);
  uint32_t t0 = millis();
  while ((millis() - t0) / 1000UL < sec) {
    if (digitalRead(BTN_BLUE) == LOW) break;
    gClock.tick();
    __wfi();
  }
  return;
#endif
  if (sleepBroken()) { Serial.println("[SLEEP] reposo profundo desactivado (fallo antes): sigo despierto"); return; }
  float t, d; circ.exportState(&t, &d);
  if (saveFlash) gClock.saveNow();
  powman_hw->scratch[1] = u32f(t);
  powman_hw->scratch[2] = u32f(d);
  powman_hw->scratch[3] = gClock.epoch();
  powman_hw->scratch[4] = u32f(circ.nightDurH);
  powman_hw->scratch[5] = u32f(circ.sleptNightS);
  powman_hw->scratch[0] = ((uint32_t)KS_MAGIC << 16) | ((uint32_t)(reason & 0xF) << 11) | (circ.packFlags() & 0x7FF);
  pinMode(19, OUTPUT); digitalWrite(19, LOW);                       // divisor de bateria de la XIAO apagado
  pinMode(BTN_BLUE, INPUT_PULLUP);
  powman_power_state p0 = powman_get_power_state();
  powman_power_state off = p0;
  off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_SWITCHED_CORE);
  off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_XIP_CACHE);
  off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_SRAM_BANK0);
  off = powman_power_state_with_domain_off(off, POWMAN_POWER_DOMAIN_SRAM_BANK1);
  bool ok = powman_configure_wakeup_state(off, p0);
  powman_set_debug_power_request_ignored(true);
  powman_hw->boot[0] = 0; powman_hw->boot[1] = 0; powman_hw->boot[2] = 0; powman_hw->boot[3] = 0;
  powman_enable_alarm_wakeup_at_ms(powman_timer_get_ms() + (uint64_t)sec * 1000ull);
  powman_enable_gpio_wakeup(0, BTN_BLUE, false, false);             // respaldo: boton azul (nivel bajo)
  powman_hw->scratch[7] = 0;
  // Igual que el SDK (pico_low_power, prepare_for_pstate_change): tick del temporizador por LPOSC calibrada y VREG desbloqueado.
  // El core de Arduino-Pico sube el regulador a 1.15 V cuando F_CPU > 133 MHz (nuestro build es 250 MHz): sin el desbloqueo
  // el nucleo no se apaga y la placa se queda girando con las interrupciones apagadas (causa probable del cuelgue del 2026-11-29).
  powman_timer_set_1khz_tick_source_lposc();
  hw_set_bits(&powman_hw->vreg_ctrl, POWMAN_PASSWORD_BITS | POWMAN_VREG_CTRL_UNLOCK_BITS);
  int rc = ok ? powman_set_power_state(off) : -1;
  if (rc != PICO_OK) {                                              // no se pudo: seguir despierto
    powman_disable_all_wakeups();
    powman_hw->scratch[0] = 0;
    Serial.printf("[SLEEP] no se pudo entrar en reposo profundo (ok=%d rc=%d)\n", (int)ok, rc);
    return;
  }
  // Red de seguridad: si el nucleo NO se apaga (el watchdog vive en el nucleo conmutado, asi que si se apaga no molesta),
  // el watchdog reinicia la placa en 4 s y el arranque lo detecta (HAD_WATCHDOG_RESET_SWCORE sin HAD_SWCORE_PD).
  watchdog_enable(4000, true);
  save_and_disable_interrupts();
  while (true) __wfi();
}
// Apagado manual (azul 3 s): pantalla y energia fuera, reposo con alarma larga; el reloj sigue contando. Despierta con el boton azul.
void goToSleep() {
  Serial.println("apagando: reposo profundo con el reloj contando (despierta con el boton azul)");
  Serial.flush();
  displaySleepCmds();
  while (digitalRead(BTN_BLUE) == LOW) delay(10);   // esperar a que sueltes el boton (si no, despertaria al instante)
  delay(100);
  pstateSleep(12UL * 3600UL, KSF_MANUAL, true);
  displayReinit(true);                              // si no se pudo dormir, volver a encender la pantalla
}
// Bateria casi agotada: guardar la hora y dormir con el reloj contando; se revisa cada 3 h y solo se despierta tras cargar.
void lowBatSleep() {
  Serial.println("[BAT] bateria muy baja: guardo la hora y entro en reposo profundo con el reloj contando");
  Serial.flush();
  displaySleepCmds();
  pstateSleep(3UL * 3600UL, KSF_LOWBAT, true);
  displayReinit(true);
}
// Ciclo nocturno: pantalla apagada en el sueno profundo. Sin USB se entra en reposo profundo (se revisa cada 15 min);
// con USB conectado la pantalla se apaga pero el chip sigue corriendo (para depurar).
void enterNightMode() {
  Serial.printf("[NOCHE] sueno profundo: pantalla apagada (cansancio %.2f, deuda %.2f h)\n", (float)circ.tired, (float)circ.debt);
  displaySleepCmds();
  nightSleepNow = true;
  bool usb = tud_mounted() && !tud_suspended();
  if (!usb || allowSleepWithUsb) pstateSleep(nightInterval(), KSF_NIGHT, true);
}
void exitNightMode() {
  Serial.println("[NOCHE] fin del sueno profundo: enciendo la pantalla");
  nightSleepNow = false;
  displayReinit(true);
}

void pollButtons(uint32_t now) {
  Btn* bs[2] = {&bBlue, &bGreen};
  bool prevDown[2] = {bBlue.down, bGreen.down};
  bool rel[2] = {false, false};
  for (int i = 0; i < 2; i++) {
    Btn& b = *bs[i];
    bool p = digitalRead(b.pin) == LOW;
    if (p != b.down && now - b.lastChg > 20) {
      b.lastChg = now;
      b.down = p;
      if (p) { b.t0 = now; b.longDone = false; } else rel[i] = true;
    }
  }
  // Verde con fuga a GND (D9 medido a ~kOhm en la PCB): el verde solo cuenta tras verlo en ALTO 1.5 s seguidos desde el arranque.
  // Si esta pegado a GND (o ruidoso) se ignora por completo: ni ojos de amor ni renacer.
  static uint32_t greenHighSince = 0; static bool greenArmed = false;
  if (!bGreen.down) { if (!greenHighSince) greenHighSince = now ? now : 1; if (now - greenHighSince > 1500) greenArmed = true; }
  else { greenHighSince = 0; }
  (void)greenArmed; bGreen.down = false; rel[1] = false;   // BOTON VERDE DESACTIVADO (falsos): sin amor y sin renacer por verde
  { static uint32_t bt[8]; static uint8_t bn = 0;   // 8 pulsaciones azules muy rapidas (<4 s) = renacer
    if (rel[0] && !bBlue.longDone) { bt[bn % 8] = now; bn++; if (bn >= 8 && now - bt[bn % 8] < 4000) { bn = 0; doRebirth(now); rel[0] = false; } } }
  // verde = acariciar (mientras se mantiene); azul corto = emocion por un momento; azul largo = ver bateria
  if (bGreen.down) {
    evPet(now, true);
    // ALLOW_REBIRTH: 1 = verde mantenido 5 s renace (borra la criatura); 0 lo desactiva
    if (ALLOW_REBIRTH && !greenRebirthDone && now - bGreen.t0 > 5000) { greenRebirthDone = true; doRebirth(now); }   // verde 5 s = renacer
  } else { if (rel[1]) evPet(now, false); greenRebirthDone = false; }
  if (bBlue.down && !bBlue.longDone && now - bBlue.t0 > 800) { bBlue.longDone = true; wake(now); evThumbs(now); }
  if (!bBlue.down) blueSleepDone = false;
  if (bBlue.down && !blueSleepDone && now - bBlue.t0 > 3000) { blueSleepDone = true; goToSleep(); }   // azul 3 s = apagar
  if (rel[0] && !bBlue.longDone) evEmotion(now);
  (void)prevDown;
}

// ---------- Rendimiento ----------
uint32_t perfT0 = 0, perfFrames = 0, perfRenderSum = 0, perfRenderMax = 0, perfWaitSum = 0, perfRowsSum = 0;
bool perfOn = true;

// ---------- Bateria real (XIAO RP2350: GPIO29 = divisor /2, GPIO19 alto habilita la lectura) ----------
float battV = 0, battPct = 100;
bool battReal = false;
float battPctFromV(float v) {
  static const float V[9] = {3.30f, 3.50f, 3.60f, 3.70f, 3.80f, 3.90f, 4.00f, 4.10f, 4.20f};
  static const float P[9] = {0, 8, 20, 35, 50, 65, 80, 92, 100};
  if (v <= V[0]) return 0;
  if (v >= V[8]) return 100;
  for (int i = 1; i < 9; i++) if (v <= V[i]) return P[i - 1] + (P[i] - P[i - 1]) * (v - V[i - 1]) / (V[i] - V[i - 1]);
  return 100;
}
uint32_t dbgPlug = 0, dbgUnplug = 0, dbgBusy = 0;   // diagnostico (tecla V)
bool boltOff = false;      // 'C' por serial: apaga los rayitos (prueba de rendimiento)
bool userSim = false;      // 'b' por serial fuerza la bateria simulada
float battHist[4] = {0, 0, 0, 0};   // voltaje cada 10 s (para detectar carga sin USB de datos)
uint32_t battHistT = 0;
bool plugged = false;      // estado de "cargando" ya aplicado a la animacion
void pollBattery(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 1000 && last != 0) return;
  last = now;
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogRead(29);
  float v = (sum / 16.0f) * 3.3f / 4095.0f * 2.0f;
  if (v < 2.5f) { battReal = false; if (!userSim) simBatt = true; return; }   // sin lectura valida
  battReal = true;
  battV = battV == 0 ? v : battV * 0.8f + v * 0.2f;   // suavizado
  battPct = battPctFromV(battV);
  simBatt = userSim;
  if (!simBatt) energy = battPct;
  // historial cada 10 s para ver la tendencia (sube = esta cargando)
  if (battHist[0] == 0) for (int i = 0; i < 4; i++) battHist[i] = battV;
  if (now - battHistT >= 10000) { battHistT = now; for (int i = 3; i > 0; i--) battHist[i] = battHist[i - 1]; battHist[0] = battV; }
  // conectado = USB enumerado por un PC, o voltaje subiendo >6 mV en 30 s (cargador sin datos)
  float rise = battHist[0] - battHist[3];
  static bool trendOn = false;
  if (rise > 0.006f) trendOn = true; else if (rise < 0.001f) trendOn = false;
  static bool prevMounted = false;
  bool mounted = tud_mounted() && !tud_suspended();   // sin VBUS el USB queda "mounted" pero suspendido al quitar el cable
  if (prevMounted && !mounted) { trendOn = false; for (int i = 0; i < 4; i++) battHist[i] = battV; }   // se quito el cable: sin esperar a la tendencia
  prevMounted = mounted;
  bool want = mounted || trendOn;
  charging = want && !boltOff;   // rayitos en 'ver bateria' mientras haya cargador
  // politica de bateria baja con histeresis (docs/ingenieria/04): sin cargador y bajo el umbral, guardar la hora y dormir con el reloj contando
  static bool lowTrig = false;
  pp::BattLevel lvl = gPol.update(v, !nightSleepNow, want, nightSleepNow, now);
  if ((int)lvl >= (int)pp::BattLevel::SleepNow && !want && !lowTrig) { lowTrig = true; lowBatSleep(); }
  if (lvl == pp::BattLevel::Ok) lowTrig = false;
  if (want != plugged) { if (busy()) dbgBusy++; else { if (want) { evPlug(now); dbgPlug++; } else { evUnplug(now); dbgUnplug++; } plugged = want; } }   // al enchufar: una reaccion; al desenchufar: nada
}

void pollSerial(uint32_t now) {
  static bool usbOn = false;
  static char cmdKind = 0, cmdBuf[24]; static uint8_t cmdLen = 0; static uint32_t cmdT0 = 0;
  if (cmdKind && now - cmdT0 > 2000) cmdKind = 0;     // linea a medias: descartar
  while (Serial.available()) {
    int c = Serial.read();
    if (cmdKind) {                                      // captura de una linea (T<epoca>, T?, N<seg>, W0/W1)
      if (c == '\n' || c == '\r') {
        cmdBuf[cmdLen] = 0;
        if (cmdKind == 'T') {
          if (cmdBuf[0] == '?') Serial.printf("[CLK] epoch=%lu hora=%02lu:%02lu dia=%lu conf=%d deriva=%lu ppm arranque=%d escrituras=%lu\n", (unsigned long)gClock.epoch(), (unsigned long)(gClock.secondOfDay() / 3600), (unsigned long)(gClock.secondOfDay() / 60 % 60), (unsigned long)gClock.day(), (int)gClock.confidence(), (unsigned long)gClock.driftPpm(), (int)gBootKind, (unsigned long)gClock.writes());
          else { kclock::SyncResult r = gClock.sync(strtoull(cmdBuf, nullptr, 10)); if (r.ok) Serial.printf("[SYNC] OK epoch=%lu err=%ld conf=%d drift=%lu\n", (unsigned long)gClock.epoch(), (long)r.errorS, (int)gClock.confidence(), (unsigned long)r.driftPpm); else Serial.println("[SYNC] ERR rango"); }
          circSetTime(gClock.secondOfDay(), gClock.confidence() != kclock::DESCONOCIDA);
        } else if (cmdKind == 'N') {
          uint32_t sec = (uint32_t)atoi(cmdBuf); if (sec < 5) sec = 20;
          Serial.printf("[N] prueba: reposo profundo %lu s (epoch=%lu)\n", (unsigned long)sec, (unsigned long)gClock.epoch()); Serial.flush();
          displaySleepCmds(); pstateSleep(sec, KSF_TEST, true); displayReinit(true);
        } else if (cmdKind == 'W') { if (cmdBuf[0] == '2') { powman_hw->scratch[6] = 0; Serial.println("[W] marcador de reposo roto borrado"); } else { allowSleepWithUsb = cmdBuf[0] == '1'; Serial.printf("[W] reposo profundo con USB = %d roto=%d\n", (int)allowSleepWithUsb, (int)sleepBroken()); } }
        cmdKind = 0;
      } else if (cmdLen < 22) cmdBuf[cmdLen++] = (char)c;
      continue;
    }
    if (c == 'T' || c == 'N' || c == 'W') { cmdKind = (char)c; cmdLen = 0; cmdT0 = now; continue; }
    if (c == 'Q') { Serial.printf("[CIRC] activo=%d fase=%s cansancio=%.3f deuda=%.2f h acostarse=%.2f despertar=%.2f necesidad=%.2f hora=%02lu:%02lu conf=%d pantallaApagada=%d\n", (int)circ.active, CIRC_PHASE_NAME[circ.phase], (float)circ.tired, (float)circ.debt, circ.bedH, circ.wakeH, circ.needH, (unsigned long)(gClock.secondOfDay() / 3600), (unsigned long)(gClock.secondOfDay() / 60 % 60), (int)gClock.confidence(), (int)nightSleepNow); continue; }
    if (c >= '1' && c <= '9') { evSet(c - '0', now, 4000); Serial.printf("expr %d\n", c - '0'); }
    else if (c == 't') evTheme(now);
    else if (c == 'p') evPoke(now);
    else if (c == 'w') evWink();
    else if (c == 'g') evPlay(now);
    else if (c == 'u') { usbOn = !usbOn; evUsb(now, usbOn); }
    else if (c == ' ') evNextExpr(now);
    else if (c == 'f') { static int fi = 0; const uint32_t F[4] = {25000000UL, 31300000UL, 41700000UL, 62500000UL}; fi = (fi + 1) % 4; spiHz = F[fi]; Serial.printf("SPI %lu Hz\n", (unsigned long)spiHz); }
    else if (c == '?') Serial.printf("[ID] criatura=%d pupila=%d espejo=%d guardada=%d naciendo=%d\n", G.pal, G.pupil, (int)cr.mir, (int)birthSkip, (int)(birthVar >= 0));
    else if (c == 'b') { userSim = !userSim; simBatt = userSim; Serial.printf("bateria simulada %d\n", (int)simBatt); }
    else if (c == 'C') { boltOff = !boltOff; Serial.printf("rayitos off=%d\n", (int)boltOff); }
    else if (c == 'V') Serial.printf("[BAT] %.3f V  %.0f %%  real=%d sim=%d usb=%d susp=%d cargando=%d enchufes=%lu desenchufes=%lu busy=%lu up=%lus\n", battV, battPct, (int)battReal, (int)simBatt, (int)tud_mounted(), (int)tud_suspended(), (int)plugged, (unsigned long)dbgPlug, (unsigned long)dbgUnplug, (unsigned long)dbgBusy, (unsigned long)(millis() / 1000));
    else if (c == 'P') saludReintenta();
    else if (c == 'R') doRebirth(now);
    else if (c == 'n') { uint32_t ns = rp2040.hwrand32(); evNewCreature(now, ns * 2246822519u + 374761393u); evBirth(now, (int)(ns >> 7)); Serial.println("criatura nueva"); }
    else if (c == 'j') evLoud(now);
    else if (c == 'k') evShake(now, false);
    else if (c == 'K') evShake(now, true);
    else if (c == 'v') evThumbs(now);
    else if (c == 'x') evFlick(now);
    else if (c == 'i') { static bool cl = false; cl = !cl; evCold(now, cl); }
    else if (c == 'd') perfOn = !perfOn;
    else if (c == 'L') { birthLoop = !birthLoop; if (birthLoop) { evBirth(now, 0); introT = INTRO_DUR - 0.01f; } Serial.printf("bucle ruleta %d\n", (int)birthLoop); }
    else if (c == 'z') goToSleep();
    else if (c == 'B') {   // lectura cruda de los dos divisores de bateria (XIAO: GPIO29 con GPIO19 alto; PCB: D0=GPIO26, R3/R4 100k/100k)
      uint32_t a = 0, b = 0;
      for (int i = 0; i < 32; i++) { a += analogRead(29); b += analogRead(26); }
      float va = (a / 32.0f) * 3.3f / 4095.0f, vb = (b / 32.0f) * 3.3f / 4095.0f;
      Serial.printf("[ADC] XIAO GPIO29 raw=%lu pin=%.3f V -> bat=%.3f V | PCB GPIO26 raw=%lu pin=%.3f V -> bat=%.3f V (x2)\n",
                    (unsigned long)(a / 32), va, va * 2.0f, (unsigned long)(b / 32), vb, vb * 2.0f);
    }
    else if (c == 'H') { hotplug = !hotplug; Serial.printf("reconexion automatica %d (cada %lu ms)\n", (int)hotplug, (unsigned long)HOT_MS); }
    else if (c == 'I') { displayReinit(true); Serial.println("pantalla reinicializada (con ciclo de energia)"); }
    else if (c == 'F') { fullAlways = !fullAlways; Serial.printf("cuadro completo siempre %d\n", (int)fullAlways); }
  }
}

void setup() {
  pinMode(PIN_DISP_PWR, OUTPUT); digitalWrite(PIN_DISP_PWR, HIGH);   // Q1 apagado ya (la fuga de D3 lo deja medio encendido si el pin flota)
  powmanStart();
  Serial.begin(115200);
  pinMode(BTN_BLUE, INPUT_PULLUP);
  pinMode(BTN_GREEN, INPUT_PULLUP);
  delay(5);
  fb = bufA;
  EEPROM.begin(512);                 // semilla (0..15) + reloj (16..271)
  { kclock::Hal h; h.rawMs = clkRaw; h.read = clkRead; h.write = clkWrite; h.commit = clkCommit; gBootKind = gClock.begin(h); }
  uint32_t sd = 0;
  bool have = loadSeed(&sd);
  uint32_t s0 = powman_hw->scratch[0];
  uint32_t cr0 = powman_hw->chip_reset;
  if ((s0 >> 16) == KS_MAGIC && (cr0 & POWMAN_CHIP_RESET_HAD_WATCHDOG_RESET_SWCORE_BITS) && !(cr0 & POWMAN_CHIP_RESET_HAD_SWCORE_PD_BITS)) {
    powman_hw->scratch[6] = SLEEP_BROKEN_MAGIC;     // el reposo profundo fallo y el watchdog rescato la placa: no insistir
    powman_hw->scratch[0] = 0; s0 = 0;
    snprintf(bootMsg, sizeof bootMsg, "[SLEEP] el reposo profundo FALLO (rescate por watchdog, chip_reset=%08lx): desactivado hasta quitar la pila", (unsigned long)cr0);
  }
  if (have && (s0 >> 16) == KS_MAGIC) {            // ---- arranque en frio tras un reposo profundo: reconstruir sin encender la pantalla ----
    uint16_t lo = (uint16_t)(s0 & 0xFFFF); uint8_t reason = (lo >> 11) & 0xF; uint16_t cf = lo & 0x7FF;
    uint32_t sleepEp = powman_hw->scratch[3];
    float t = f32u(powman_hw->scratch[1]), d = f32u(powman_hw->scratch[2]), nh = f32u(powman_hw->scratch[4]), sl = f32u(powman_hw->scratch[5]);
    powman_hw->scratch[0] = 0;                      // consumir la marca: si algo falla, el siguiente arranque es normal
    birthSkip = true;
    coreInit(millis(), sd);
    uint32_t ep = gClock.epoch();
    float elapsed = ep > sleepEp ? (float)(ep - sleepEp) : 0.0f;
    bool trusted = gClock.confidence() != kclock::DESCONOCIDA;
    circ.unpackState(cf, t, d, nh, sl, (float)(sleepEp % 86400u));
    circCatchUp(elapsed, gClock.secondOfDay(), trusted);
    bool btn = digitalRead(BTN_BLUE) == LOW || digitalRead(BTN_GREEN) == LOW;
    bool usb = usbPresent(600);
    uint32_t nextS = 0; uint8_t nextReason = reason;
    if (!btn && !usb && !(reason & KSF_TEST)) {
      float v = readBattV();
      if (reason & KSF_MANUAL) nextS = 12UL * 3600UL;
      else if (reason & KSF_LOWBAT) { if (v < pp::PP_V_SLEEP_EXIT) nextS = 3UL * 3600UL; }
      else if (reason & KSF_NIGHT) {
        if (v < pp::PP_V_SLEEP_ENTER) { nextReason = KSF_LOWBAT; nextS = 3UL * 3600UL; }
        else if (circ.active && circ.wantDisplayOff) nextS = nightInterval();
      }
    }
    snprintf(bootMsg, sizeof bootMsg, "[WAKE] razon=%u hueco=%.0fs hora=%02lu:%02lu conf=%d fase=%s cansancio=%.3f deuda=%.2f activo=%d pantallaOff=%d btn=%d usb=%d sigueDurmiendo=%lu s arranque=%d",
             (unsigned)reason, elapsed, (unsigned long)(gClock.secondOfDay() / 3600), (unsigned long)(gClock.secondOfDay() / 60 % 60), (int)gClock.confidence(),
             CIRC_PHASE_NAME[circ.phase], (float)circ.tired, (float)circ.debt, (int)circ.active, (int)circ.wantDisplayOff, (int)btn, (int)usb, (unsigned long)nextS, (int)gBootKind);
    if (nextS) pstateSleep(nextS, nextReason, false);   // no vuelve (si no se pudo dormir, sigue con el arranque normal)
    restoredFromSleep = true; wokenByButton = btn;
  } else {
    snprintf(bootMsg, sizeof bootMsg, "[BOOT] reloj arranque=%d conf=%d hora=%02lu:%02lu", (int)gBootKind, (int)gClock.confidence(),
             (unsigned long)(gClock.secondOfDay() / 3600), (unsigned long)(gClock.secondOfDay() / 60 % 60));
  }
  if (digitalRead(BTN_BLUE) == LOW) blueSleepDone = true;     // azul apretado al despertar: no vuelve a dormirse hasta soltarlo
  if (digitalRead(BTN_GREEN) == LOW) greenRebirthDone = true;   // verde ya apretado (o a GND) al encender: no renace hasta soltarlo
  // El core deja clk_peri a 48 MHz (SPI maximo 24 MHz). Lo pasamos a la frecuencia de la CPU.
  uint32_t fsys = clock_get_hz(clk_sys);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, fsys, fsys);
  SPI.setSCK(PIN_SCK);
  SPI.setTX(PIN_MOSI);
  displayPower(true);   // PCB: encender el display (Q1) antes de inicializarlo
  delay(50);
  tft.begin(spiHz);
  lineasFuertes();
  tft.setRotation(2);
  tft.fillScreen(0);
  dmaCh = dma_claim_unused_channel(true);
  memset(bufA, 0, sizeof(bufA));
  memset(bufB, 0, sizeof(bufB));
  fb = bufA;
  birthPick = rp2040.hwrand32();   // que animacion de nacimiento toca
  pinMode(19, OUTPUT); digitalWrite(19, HIGH);   // habilita la lectura de bateria (GPIO29)
  analogReadResolution(12);
  delay(20);         // la lectura necesita unos ms tras habilitar GPIO19
  simBatt = false;   // bateria REAL; 'b' por serial alterna con la simulada
  pollBattery(millis());
  if (!battReal) simBatt = true;   // sin lectura valida (sin pila): simulada
  if (!restoredFromSleep) {
    if (!have) { sd = rp2040.hwrand32(); saveSeed(sd); }   // primera vez: nace y se guarda
    birthSkip = have;                                       // si ya hay criatura guardada NO vuelve a nacer
    coreInit(millis(), sd);
  } else if (wokenByButton) wake(millis());                 // lo despertaron con un boton: el ciclo lo registra (gruñe si era de noche)
  circSetTime(gClock.secondOfDay(), gClock.confidence() != kclock::DESCONOCIDA);
  perfT0 = millis();
}

void loop() {
  static uint32_t lastStart = micros();

  while ((uint32_t)(micros() - lastStart) < FRAME_US) {}   // limite a 60 fps
  uint32_t ts = micros();
  float dtm = (ts - lastStart) * 1e-6f;
  lastStart = ts;
  uint32_t now = millis();
  if (reinitDone) { dtm = FRAME_US * 1e-6f; reinitDone = false; }   // el reinicio bloquea ~0.5 s: no es un cuadro lento de verdad
  pollSerial(now);
#if KIRO_PCB
  if (hotplug && now - hotT >= HOT_MS) { hotT = now; displayReinit(true); }
#endif
#if !KIRO_NO_BTN
  pollButtons(now);
#endif
  pollBattery(now);
  // Sin actividad (botones/serial) 20 min = apagado DORMANT solo (maxima bateria). Con USB conectado no (carga/depuracion).
  { static uint32_t lastAct = 0; static bool pb = false;
    bool bd = bBlue.down || bGreen.down; if (bd != pb || bd) { pb = bd; lastAct = now; }
    if (Serial.available()) lastAct = now;
    if (now - lastAct > 20UL * 60UL * 1000UL && !(tud_mounted() && !tud_suspended())) {
      Serial.println("[IDLE] 20 min sin actividad: apagado DORMANT"); Serial.flush();
      displaySleepCmds(); pstateSleep(12UL * 3600UL, KSF_IDLE, true); displayReinit(true); lastAct = millis();
    } }
  // reloj y ciclo circadiano: 1 vez por segundo
  static uint32_t lastClk = 0; static uint8_t bootPrints = 0;
  if (now - lastClk >= 1000) { lastClk = now; gClock.tick(); circSetTime(gClock.secondOfDay(), gClock.confidence() != kclock::DESCONOCIDA); }
  if (bootMsg[0] && bootPrints < 3 && now > 1500UL + bootPrints * 700UL) { Serial.println(bootMsg); bootPrints++; }

  vivoFrame();                                         // modo vivo: cadenas de animaciones y ojos con inercia
  coreFrame(now, dtm);
  saludDibuja(now);
  { bool wantOff = circDisplayOff();   // sueno profundo nocturno: apagar la pantalla (y dormir si no hay USB)
    if (wantOff && !nightSleepNow) enterNightMode();
    else if (!wantOff && nightSleepNow) exitNightMode(); }
  if (!nightSleepNow) imuPoll(now);                    // acelerometro: reaccion al movimiento y datos para el visor
  if (nightSleepNow) { delay(60); return; }   // con USB: pantalla apagada y a bajo ritmo, sin enviar cuadros
  uint32_t tr = micros() - ts;

  // enviar solo las filas que de verdad cambiaron respecto al cuadro anterior (fb vs shown): menos datos por SPI = mas fps y menos rasgado
  int y0 = H, y1 = -1;
  { static uint32_t tFull = 0; if (now - tFull > 4000) { tFull = now; forceFull = true; } }   // redibujo completo cada 4 s: borra datos corruptos
  if (forceFull || fullAlways) { y0 = 0; y1 = H - 1; forceFull = false; }
  else for (int y = 0; y < H; y++) {
    const uint32_t* pa = (const uint32_t*)(fb + y * W); const uint32_t* pb = (const uint32_t*)(shown + y * W);
    bool diff = false;
    for (int k = 0; k < W / 2; k++) if (pa[k] != pb[k]) { diff = true; break; }
    if (diff) { if (y0 == H) y0 = y; y1 = y; }
  }
  uint32_t tw0 = micros();
  pushWait();   // el envio anterior debe haber terminado
  saludTick(now);                                      // vigila pines, acelerometro y bateria
  uint32_t tw = micros() - tw0;
  uint16_t* t = fb; fb = shown; shown = t;   // 'shown' = recien dibujado
  if (pantallaOn && y1 >= y0) pushStart(shown, y0, y1);   // pantalla solo si funciona (Salud.h)

  perfFrames++; perfRenderSum += tr; perfWaitSum += tw; perfRowsSum += (y1 >= y0 ? y1 - y0 + 1 : 0);
  if (tr > perfRenderMax) perfRenderMax = tr;
  if (now - perfT0 >= 1000) {
    if (perfOn)
      Serial.printf("[PERF] %lu fps | render avg %lu us max %lu us | espera DMA avg %lu us | filas %lu\n",
                    perfFrames, perfRenderSum / perfFrames, perfRenderMax, perfWaitSum / perfFrames,
                    perfRowsSum / perfFrames);
    perfT0 = now; perfFrames = perfRenderSum = perfRenderMax = perfWaitSum = perfRowsSum = 0;
  }
}
