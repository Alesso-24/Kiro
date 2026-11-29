// Circadian.h - ciclo de sueno de Kiro: horario personal, cansancio, deuda de sueno y fases.
// LOGICA PURA: sin hardware, sin dependencias de EyesCore (compila solo con g++). Solo usa <math.h>/<stdint.h>.
//
// Entrada:  circ.step(dt, segundoDelDia 0..86399, horaConfiable)  +  circ.touch() cada vez que alguien toca un boton.
// Salida:   campos "efecto" (multiplicadores y banderas) que EyesCore.h lee. Si la hora NO es confiable (o
//           circ.enabled = false) circ.active = false y TODOS los efectos quedan neutros (1, 0, false):
//           EyesCore vuelve al comportamiento antiguo por inactividad.
// No toca el rng de EyesCore (usa su propio generador), asi que con active=false el motor es bit a bit igual.
//
// Modelo (detalle y justificacion en docs/ingenieria/05-comportamiento-circadiano.md):
//   horario personal (de rasgos + semilla): acostarse 21:00-24:00, necesidad 7-9 h, despertar ~06:00-08:30
//   cansancio 0..1 : sube despierto (~0.047/h, x1.8 pasada su hora de acostarse, x(1+0.08*deuda)), baja dormido
//   deuda de sueno (horas, 0..6): noches cortas la suben, noches largas la pagan; alarga la noche siguiente
//   fases: DIA, SOMNOLIENTO, DESVELADO (pasada su hora, despierto), DORMIDO, SIESTA, DESPERTANDO
#pragma once
#include <stdint.h>
#include <math.h>

enum CircPhase : uint8_t { CP_DAY, CP_DROWSY, CP_NIGHTWATCH, CP_ASLEEP, CP_NAP, CP_WAKING, CP_NPH };
static const char* const CIRC_PHASE_NAME[CP_NPH] = {"dia", "somnoliento", "desvelado", "dormido", "siesta", "despertando"};

struct Circ {
  // ---- configuracion ----
  bool enabled = true;          // interruptor general
  bool active = false;          // enabled && hora confiable (lo recalcula step)
  float sleepy = .5f, energy = 1, grumpyTrait = .5f;   // rasgos de la criatura
  float bedH = 22.5f, needH = 8, wakeH = 6.5f;         // horario personal (horas del dia)
  uint32_t lcg = 1;             // generador propio
  // ---- estado ----
  uint8_t phase = CP_DAY;
  double tired = 0.3, debt = 0;     // double: el incremento por tick (1e-5) se perderia en float
  bool synced = false, haveImport = false, inNight = false, ignoreNight = false;
  float nightDurH = 8;          // duracion de la noche en curso (congelada al acostarse)
  float sleptNightS = 0, napS = 0, napMaxS = 0, napCool = 0, asleepS = 0, wakeS = 0, wakeDurS = 240, idle = 0;
  float grump = 0;              // mal humor dinamico 0..1 (despertares bruscos), decae solo
  int woken = 0;                // despertares por boton esta noche
  int nights = 0, napsToday = 0, syncs = 0;   // syncs: veces que re-derivo la fase desde la hora (diagnostico)
  float microCd = 30;
  float acc = 0, prevTod = -1;
  // ---- salida (neutra cuando !active) ----
  bool wantSleep = false;       // debe estar dormido (EyesCore: bostezo -> X_SLEEP)
  bool deep = false;            // sueno profundo (EyesCore: X_DIMSLEEP)
  bool wantDisplayOff = false;  // la pantalla puede apagarse (solo noche + sueno profundo)
  float yawnMul = 1, yawnAdd = 0, blinkMul = 1, lazyMul = 1, lid = 0, grumpBias = 0, tf = 0;
  bool microFlag = false, wokenFlag = false;   // eventos de un solo uso (los consume EyesCore)

  // ---------------------------------------------------------------- utilidades
  static float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
  static float hash01(uint32_t s, uint32_t k) { uint32_t n = s * 2654435761u + k * 40503u + 0x9E3779B9u; n = (n ^ (n >> 15)) * 2246822519u; n = (n ^ (n >> 13)) * 3266489917u; n ^= n >> 16; return (n & 0xFFFFFF) / 16777216.0f; }
  float rnd() { lcg = lcg * 1664525u + 1013904223u; return ((lcg >> 8) & 0xFFFF) / 65536.0f; }
  static float wrapH(float h) { while (h < 0) h += 24; while (h >= 24) h -= 24; return h; }
  bool asleep() const { return phase == CP_ASLEEP || phase == CP_NAP; }
  float riseRate() const { return .75f / 16.0f / 3600.0f; }                      // /s: 0.75 tras 16 h despierto
  float fallRate() const { return .85f / (needH * 3600.0f); }                    // /s
  float previewNightH() const { float d = needH + .5f * (float)fminf((float)debt, 4.0f); return d > 10.5f ? 10.5f : d; }

  // ---------------------------------------------------------------- configuracion desde rasgos
  void configure(float sleepyTrait, float energyTrait, float grumpy, uint32_t seed) {
    sleepy = clamp01(sleepyTrait); energy = energyTrait; grumpyTrait = clamp01(grumpy);
    float u1 = hash01(seed, 1), u2 = hash01(seed, 2);
    bedH = 21.0f + 2.25f * (1 - sleepy) + .75f * u1 + .25f * (energy - 1.0f);   // sleepy=1 -> 21:00-21:45, sleepy=0 -> 23:15-24:00
    bedH = fminf(24.0f, fmaxf(21.0f, bedH));
    needH = 7.0f + 2.0f * clamp01(.35f * sleepy + .65f * u2);
    if (needH < 30.0f - bedH) needH = 30.0f - bedH;     // despertar no antes de las 06:00 (los que se acuestan temprano necesitan 8-9 h)
    if (needH > 9.0f) needH = 9.0f;
    wakeH = wrapH(bedH + needH);
    lcg = seed * 747796405u + 2891336453u; if (!lcg) lcg = 1;
    synced = false;                // re-derivar fase desde la hora
  }
  void resetState() { tired = .3; debt = 0; phase = CP_DAY; haveImport = false; synced = false; inNight = false; grump = 0; woken = 0; nights = 0; napsToday = 0; napCool = 0; }

  // persistencia (otro agente la guarda en flash): solo hace falta el cansancio y la deuda
  void exportState(float* t, float* d) const { *t = (float)tired; *d = (float)debt; }
  void importState(float t, float d) { tired = clamp01(t); debt = d < 0 ? 0 : (d > 6 ? 6 : d); haveImport = true; synced = false; }

  // persistencia compacta para sobrevivir a un reposo profundo con arranque en frio (cabe en los registros scratch de POWMAN):
  // flags de 11 bits = fase(3) | enNoche(1) | ignorarNoche(1) | despertares(4) | siestas(2)
  uint16_t packFlags() const {
    return (uint16_t)((phase & 7) | (inNight ? 8 : 0) | (ignoreNight ? 16 : 0) | ((woken > 15 ? 15 : woken) << 5) | ((napsToday > 3 ? 3 : napsToday) << 9));
  }
  void unpackState(uint16_t fl, float t, float d, float nightH, float sleptS, float savedTod) {
    phase = fl & 7; if (phase >= CP_NPH) phase = CP_DAY;
    inNight = (fl & 8) != 0; ignoreNight = (fl & 16) != 0; woken = (fl >> 5) & 15; napsToday = (fl >> 9) & 3;
    tired = clamp01(t); debt = d < 0 ? 0 : (d > 6 ? 6 : d);
    nightDurH = nightH < 4 ? 8 : (nightH > 11 ? 11 : nightH); sleptNightS = sleptS < 0 ? 0 : sleptS;
    asleepS = asleep() ? 700.0f : 0.0f; napS = 0; napMaxS = 1800; wakeS = 0; wakeDurS = 240; idle = 0; grump = 0; microCd = 30; acc = 0;
    prevTod = savedTod; synced = true; haveImport = false;
  }

  // ---------------------------------------------------------------- interaccion
  // un boton / evento del usuario. Si dormia: despierta de mal humor y vuelve a dormir antes.
  void touch() {
    float wasIdle = idle; (void)wasIdle; idle = 0;
    if (!active) return;
    if (phase == CP_ASLEEP) {
      float remain = 1; if (inNight) { float m = wrapH(prevTod / 3600.0f - bedH); remain = clamp01(1 - m / nightDurH); }
      grump += .40f + .35f * remain; if (grump > 1) grump = 1;       // cuanto mas lejos de su hora de despertar, peor
      woken++; wokenFlag = true; asleepS = 0;
      phase = inNight ? CP_NIGHTWATCH : CP_WAKING; wakeS = 0; wakeDurS = 180;
    } else if (phase == CP_NAP) {
      grump += .30f; if (grump > 1) grump = 1;
      endNap(); wokenFlag = true; phase = CP_WAKING; wakeS = 0; wakeDurS = 120;
    } else if (inNight && tired > .6f) { grump += .04f; if (grump > 1) grump = 1; }   // lo mantienen despierto de noche
  }
  void endNap() { debt -= napS / 3600.0f * .5f; if (debt < 0) debt = 0; napCool = 3600; napS = 0; napsToday++; }

  // ---------------------------------------------------------------- paso de tiempo
  // dt grande (apagado/dormant con el reloj corriendo): se procesa en bloques de 30 s, sin limite practico (tope 24 h)
  void step(float dt, float tod, bool trusted) {
    active = enabled && trusted;
    if (!active) { neutral(); acc = 0; synced = false; prevTod = -1; return; }
    if (dt > 86400.0f) dt = 86400.0f;
    tod = fminf(fmaxf(tod, 0.0f), 86399.99f);
    if (synced && prevTod >= 0 && dt < 90.0f) {                   // salto del reloj (alguien lo corrigio): re-sincronizar
      float e = tod - (prevTod + dt); if (e > 43200) e -= 86400; if (e < -43200) e += 86400;
      if (e > 600 || e < -600) synced = false;
    }
    if (!synced) { sync(tod); }
    if (dt >= 90.0f) {                                            // salto largo: simular por bloques
      float t0 = tod - dt; float done = 0;
      while (done + 30.0f <= dt) { done += 30.0f; tick(30.0f, wrapSec(t0 + done)); }
      float rest = dt - done; if (rest > 0) { tick(rest, tod); }
      acc = 0; prevTod = tod; computeOut(); return;
    }
    acc += dt; prevTod = tod;
    while (acc >= 1.0f) { acc -= 1.0f; tick(1.0f, tod); }
    computeOut();
  }
  static float wrapSec(float s) { while (s < 0) s += 86400.0f; while (s >= 86400.0f) s -= 86400.0f; return s; }

  void neutral() {
    wantSleep = deep = wantDisplayOff = false; yawnMul = 1; yawnAdd = 0; blinkMul = 1; lazyMul = 1; lid = 0; grumpBias = 0; tf = 0;
    microFlag = wokenFlag = false;
  }

  // primera hora confiable (o tras un salto): deducir en que punto del dia esta
  void sync(float tod) {
    float h = tod / 3600.0f, m = wrapH(h - bedH), pv = previewNightH();
    napS = 0; asleepS = 0; sleptNightS = 0; wakeS = 0; woken = 0; idle = 0; microCd = 30; napCool = 0; napsToday = 0;
    if (m < pv) {                  // es de noche: asumimos que lleva un rato despierto (recien encendido); no cuenta para la deuda
      inNight = true; nightDurH = pv; ignoreNight = true; phase = CP_NIGHTWATCH;
      if (!haveImport) tired = .7f;
    } else {
      inNight = false; ignoreNight = false; phase = CP_DAY;
      float since = wrapH(h - wakeH); if (since > 17) since = 17;
      if (!haveImport) tired = clamp01(riseRate() * since * 3600.0f * (1 + .08f * (float)debt));
    }
    haveImport = false; synced = true; acc = 0; syncs++;
  }

  // un tick de `s` segundos (1 s normalmente, hasta 30 s en saltos largos)
  void tick(float s, float tod) {
    float h = tod / 3600.0f, m = wrapH(h - bedH);
    idle += s; if (grump > 0) { grump -= s / 900.0f; if (grump < 0) grump = 0; }   // el mal humor se va en ~15 min
    if (napCool > 0) napCool -= s;
    // --- entrar / salir de la noche
    if (!inNight && m < 2.0f) {                                    // cruzo su hora de acostarse
      inNight = true; ignoreNight = false; nightDurH = previewNightH(); sleptNightS = 0; woken = 0;
    }
    if (inNight && m >= nightDurH) finishNight();
    // --- dinamica por fase
    switch (phase) {
      case CP_ASLEEP: {
        tired -= fallRate() * s; if (tired < 0) tired = 0;
        asleepS += s; if (inNight) sleptNightS += s;
        break;
      }
      case CP_NAP: {
        tired -= fallRate() * 1.4f * s; if (tired < 0) tired = 0;
        napS += s; asleepS += s;
        if (napS > napMaxS || tired < .40f) { endNap(); phase = CP_WAKING; wakeS = 0; wakeDurS = 150; grump += .1f; if (grump > 1) grump = 1; asleepS = 0; }
        break;
      }
      default: {                                                   // despierto: se cansa
        double r = riseRate() * (1 + .08 * debt);
        if (inNight && m >= 0) r *= 1.8;                           // pasada su hora de acostarse sube mas rapido
        tired += r * s; if (tired > 1) tired = 1;
        if (phase == CP_WAKING) { wakeS += s; if (wakeS > wakeDurS) phase = CP_DAY; }
        if (inNight) {
          float grace = 150.0f - 100.0f * (float)tired; if (woken > 0) grace *= .7f; if (grace < 45) grace = 45;   // cuanto mas cansado, antes se duerme (nunca menos de 45 s: no se duerme entre toque y toque)
          if (idle > grace) { phase = CP_ASLEEP; asleepS = 0; wakeS = 0; }
          else phase = (woken > 0 || m > 1.0f) ? CP_NIGHTWATCH : CP_DROWSY;   // despierto pasada su hora: "desvelado"
        } else {
          float toBed = wrapH(bedH - h);                           // horas hasta acostarse
          if (phase != CP_WAKING) phase = (toBed < .75f || tired > .72f) ? CP_DROWSY : CP_DAY;
          // siesta: solo de dia, entre 30 min despues de despertar y 3 h antes de acostarse
          float sinceW = wrapH(h - wakeH);
          float napThr = .80f - .06f * (float)fminf((float)debt, 3.0f);
          if (phase != CP_WAKING && napCool <= 0 && napsToday < 3 && sinceW > .5f && toBed > 3.0f && tired > napThr && idle > 90.0f) {
            phase = CP_NAP; napS = 0; asleepS = 0;
            napMaxS = (1200.0f + 1800.0f * sleepy) * (1 + .3f * (float)fminf((float)debt, 3.0f) / 3.0f); if (napMaxS > 5400.0f) napMaxS = 5400.0f;
          }
        }
        // microsiestas: solo muy cansado y sin que lo toquen
        microCd -= s;
        if (tired > .82 && idle > 12.0f && microCd <= 0 && phase != CP_WAKING) {
          float rate = .008f * (float)((tired - .82) / .18) * (.6f + .8f * sleepy);
          if (rnd() < rate * s) { microFlag = true; microCd = 90.0f + 90.0f * rnd(); }   // una cada ~3 min como maximo
        }
      }
    }
  }

  // fin de la noche: balance de sueno -> deuda
  void finishNight() {
    inNight = false;
    if (!ignoreNight) {
      float slept = sleptNightS / 3600.0f;
      float deficit = needH - .25f - slept;
      if (deficit > 0) debt += .8f * deficit; else debt -= (slept - needH > 0 ? slept - needH : 0);
      debt = fminf(6.0, fmax(0.0, debt));
      nights++;
    }
    ignoreNight = false; woken = 0; sleptNightS = 0; napsToday = 0;
    if (phase == CP_ASLEEP) {                                     // despierta solo por la manana
      phase = CP_WAKING; wakeS = 0; wakeDurS = 240.0f + 60.0f * (float)fminf((float)debt, 6.0f);
      grump += .12f + .06f * (float)fminf((float)debt, 5.0f); if (grump > 1) grump = 1; asleepS = 0;
    } else if (phase == CP_NIGHTWATCH || phase == CP_DROWSY) { phase = CP_DAY; }   // paso la noche en vela
  }

  // ---------------------------------------------------------------- salidas
  void computeOut() {
    bool slp = asleep();
    wantSleep = slp;
    float remainS = inNight ? (nightDurH - wrapH(prevTod / 3600.0f - bedH)) * 3600.0f : 1e9f;
    deep = phase == CP_ASLEEP && asleepS > 600.0f && remainS > 900.0f;
    wantDisplayOff = deep && inNight;
    float t = (float)tired; tf = clamp01((t - .5f) / .5f);
    float drows = phase == CP_DROWSY ? 1.0f : 0.0f, wk = (phase == CP_WAKING) ? 1.0f : 0.0f, nw = (phase == CP_NIGHTWATCH && woken > 0) ? 1.0f : 0.0f;
    yawnMul = 1 + 5 * tf + 2 * drows + 3 * wk + 3 * nw; if (yawnMul > 10) yawnMul = 10;
    yawnAdd = .9f * tf + .5f * drows + .6f * wk + .5f * nw;
    blinkMul = 1 + .9f * tf + .3f * drows + .4f * wk;
    lazyMul = 1 + .5f * tf + .2f * wk;
    lid = .30f * tf * (.6f + .4f * sleepy) + .12f * wk; if (lid > .32f) lid = .32f;
    float g = grump + .45f * (tf > .4f ? (tf - .4f) / .6f : 0.0f) * (.5f + grumpyTrait) + .10f * clamp01(((float)debt) / 4.0f) * wk;
    grumpBias = clamp01(g);
  }
};

Circ circ;   // instancia unica (la usa EyesCore.h)
