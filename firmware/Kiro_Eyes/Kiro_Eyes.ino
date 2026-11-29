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
#include <math.h>
#include <EEPROM.h>
#include <tusb.h>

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
uint32_t spiHz = 41700000UL;   // con CPU a 250 MHz: 25 / 31 / 42 / 62 MHz posibles. Serial "f" lo cambia en vivo.
#define FRAME_US 16667UL  // objetivo 60 fps

#include "EyesCore.h"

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
void displayReinit(bool cycle) {
  pushWait();
  if (cycle) { displayPower(false); delay(120); displayPower(true); delay(40); }
  tft.begin(spiHz);
  tft.setRotation(2);
  forceFull = true;     // reenviar el cuadro completo
  reinitDone = true;
}

struct Btn { uint8_t pin; bool down; bool longDone; uint32_t t0; uint32_t lastChg; };
Btn bBlue = {BTN_BLUE, false, false, 0, 0}, bGreen = {BTN_GREEN, false, false, 0, 0};
bool comboDone = false;

// ---------- Criatura guardada (PROVISIONAL): la semilla se guarda en flash; al encender NO vuelve a nacer; verde 5 s = renacer y guardar la nueva ----------
const uint32_t SEED_MAGIC = 0xA110C0DFu;
bool loadSeed(uint32_t* seed) {
  EEPROM.begin(16);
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

// ---------- Apagado (deep sleep): azul mantenido 3 s. Pantalla y energia off, el RP2350 entra en modo DORMANT (oscilador
// detenido, ~microamperios) y despierta con el boton azul (nivel bajo en GPIO0). Al despertar se reinicia limpio: la criatura
// guardada se conserva (no nace de nuevo). Serial 'z' = apagar ahora (prueba). ----------
bool blueSleepDone = false;
void goToSleep() {
  Serial.println("apagando: deep sleep (despierta con el boton azul)");
  Serial.flush();
  pushWait();
  tft.sendCommand(0x28);   // DISPOFF
  tft.sendCommand(0x10);   // SLPIN
  delay(20);
  displayPower(false);     // Q1 corta la energia del display
  const int lines[4] = {PIN_SCK, PIN_MOSI, PIN_CS, PIN_DC};
  for (int i = 0; i < 4; i++) { pinMode(lines[i], OUTPUT); digitalWrite(lines[i], LOW); }   // display sin energia: nada de corriente por sus diodos
  pinMode(19, OUTPUT); digitalWrite(19, LOW);   // divisor de bateria de la XIAO apagado
  while (digitalRead(BTN_BLUE) == LOW) delay(10);   // esperar a que sueltes el boton (si no, despertaria al instante)
  delay(100);
  pinMode(BTN_BLUE, INPUT_PULLUP);
  gpio_acknowledge_irq(BTN_BLUE, GPIO_IRQ_LEVEL_LOW);
  save_and_disable_interrupts();
  clock_configure(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC, 0, XOSC_HZ, XOSC_HZ);   // relojes al cristal y se apaga lo demas
  clock_configure(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLK_REF, 0, XOSC_HZ, XOSC_HZ);
  clock_stop(clk_adc); clock_stop(clk_usb); clock_stop(clk_peri);
  pll_deinit(pll_sys); pll_deinit(pll_usb);
  rosc_hw->ctrl = (ROSC_CTRL_ENABLE_VALUE_DISABLE << ROSC_CTRL_ENABLE_LSB);   // apagar el oscilador de anillo
  gpio_set_dormant_irq_enabled(BTN_BLUE, GPIO_IRQ_LEVEL_LOW, true);
  xosc_dormant();          // se detiene aqui hasta que el boton azul se aprieta
  rp2040.restart();        // despierta: reinicio limpio (relojes, USB, pantalla)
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
  if (want != plugged) { if (busy()) dbgBusy++; else { if (want) { evPlug(now); dbgPlug++; } else { evUnplug(now); dbgUnplug++; } plugged = want; } }   // al enchufar: una reaccion; al desenchufar: nada
}

void pollSerial(uint32_t now) {
  static bool usbOn = false;
  while (Serial.available()) {
    int c = Serial.read();
    if (c >= '1' && c <= '9') { evSet(c - '0', now, 4000); Serial.printf("expr %d\n", c - '0'); }
    else if (c == 't') evTheme(now);
    else if (c == 'p') evPoke(now);
    else if (c == 'w') evWink();
    else if (c == 'g') evPlay(now);
    else if (c == 'u') { usbOn = !usbOn; evUsb(now, usbOn); }
    else if (c == ' ') evNextExpr(now);
    else if (c == 'f') { static int fi = 2; const uint32_t F[4] = {25000000UL, 31300000UL, 41700000UL, 62500000UL}; fi = (fi + 1) % 4; spiHz = F[fi]; Serial.printf("SPI %lu Hz\n", (unsigned long)spiHz); }
    else if (c == '?') Serial.printf("[ID] criatura=%d pupila=%d espejo=%d guardada=%d naciendo=%d\n", G.pal, G.pupil, (int)cr.mir, (int)birthSkip, (int)(birthVar >= 0));
    else if (c == 'b') { userSim = !userSim; simBatt = userSim; Serial.printf("bateria simulada %d\n", (int)simBatt); }
    else if (c == 'C') { boltOff = !boltOff; Serial.printf("rayitos off=%d\n", (int)boltOff); }
    else if (c == 'V') Serial.printf("[BAT] %.3f V  %.0f %%  real=%d sim=%d usb=%d susp=%d cargando=%d enchufes=%lu desenchufes=%lu busy=%lu up=%lus\n", battV, battPct, (int)battReal, (int)simBatt, (int)tud_mounted(), (int)tud_suspended(), (int)plugged, (unsigned long)dbgPlug, (unsigned long)dbgUnplug, (unsigned long)dbgBusy, (unsigned long)(millis() / 1000));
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
  Serial.begin(115200);
  pinMode(BTN_BLUE, INPUT_PULLUP);
  pinMode(BTN_GREEN, INPUT_PULLUP);
  delay(5);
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
  uint32_t sd = 0;
  bool have = loadSeed(&sd);
  if (!have) { sd = rp2040.hwrand32(); saveSeed(sd); }   // primera vez: nace y se guarda
  birthSkip = have;                                       // si ya hay criatura guardada NO vuelve a nacer
  coreInit(millis(), sd);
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

  coreFrame(now, dtm);
  uint32_t tr = micros() - ts;

  // enviar solo las filas que de verdad cambiaron respecto al cuadro anterior (fb vs shown): menos datos por SPI = mas fps y menos rasgado
  int y0 = H, y1 = -1;
  if (forceFull || fullAlways) { y0 = 0; y1 = H - 1; forceFull = false; }
  else for (int y = 0; y < H; y++) {
    const uint32_t* pa = (const uint32_t*)(fb + y * W); const uint32_t* pb = (const uint32_t*)(shown + y * W);
    bool diff = false;
    for (int k = 0; k < W / 2; k++) if (pa[k] != pb[k]) { diff = true; break; }
    if (diff) { if (y0 == H) y0 = y; y1 = y; }
  }
  uint32_t tw0 = micros();
  pushWait();   // el envio anterior debe haber terminado
  uint32_t tw = micros() - tw0;
  uint16_t* t = fb; fb = shown; shown = t;   // 'shown' = recien dibujado
  if (y1 >= y0) pushStart(shown, y0, y1);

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
