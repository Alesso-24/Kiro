// soak_circadian.cpp - prueba de 7 dias del ciclo de sueno (Circadian.h + ganchos de EyesCore.h) en el PC.
// Compilar:  g++ -O2 herramientas/arnes/soak_circadian.cpp -o soak_circadian.exe
// Uso:       soak_circadian.exe [semilla1 semilla2 ...]      (por defecto 3 semillas; ~40 s cada una)
// No dibuja nada: llama a stepEngine() (es static pero vive en la misma unidad de compilacion que el include).
// Escenario por semilla (reloj simulado, empieza a las 12:00 del dia 0, 7 dias):
//   noche 0 normal | noche 1: boton a las ~02:00 (1 vez) y ~04:30 (2 veces seguidas) | noche 2: SIN DORMIR (lo tocan cada 40 s
//   desde 30 min antes de su hora hasta 1 h despues de su hora de despertar) | noches 3..6 normales (se recupera la deuda).
// Ademas: barrido de horarios (2000 criaturas), modelo puro 30 dias, equivalencia dt=1 s vs salto, hora no confiable, saltos de reloj.
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <string>
#include "../../firmware/Kiro_Eyes/EyesCore.h"

static int gFail = 0, gChecks = 0;
static void check(bool ok, const char* fmt, ...) {
  gChecks++; if (!ok) gFail++;
  char b[300]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  printf("  [%s] %s\n", ok ? "OK " : "FALLA", b);
}
static const char* hhmm(double clk) { static char b[8][16]; static int i = 0; i = (i + 1) & 7; double s = fmod(clk, 86400.0); snprintf(b[i], 16, "%02d:%02d", (int)(s / 3600), (int)fmod(s / 60, 60)); return b[i]; }

struct Smp { double clk; uint8_t ph, x; float tired, debt, gb; bool off, micro; };
static uint32_t ul = 99;
static float urnd() { ul = ul * 1664525u + 1013904223u; return ((ul >> 8) & 0xFFFF) / 65536.0f; }

// ------------------------------------------------------------------ simulacion de 7 dias con el motor completo
struct Run {
  std::vector<Smp> s; std::vector<double> pokes, micros;     // instantes de botones
  int phaseFlips = 0, microEvents = 0, angryOnPoke = 0, pokesWhileAsleep = 0; int exprNight[NEXPR] = {0};
};
static void runWeek(uint32_t seed, Run& R, bool verbose) {
  static uint16_t dummy[4]; fb = dummy;
  birthSkip = true; coreInit(0, seed); circ.resetState(); birthSkip = true;
  const double START = 12 * 3600.0, DAYS = 7; double clk = START; uint32_t now = 0; const float dt = 0.04f; DT = dt;
  circTrust = true;
  uint8_t lastPh = 255; int lastX = -1; double nextSample = 0, nextDayPoke = START + 600; bool lastMicro = false;
  bool pk1 = false, pk2 = false, pk3 = false; double sleeplessEnd = 0, sleeplessStart = 0, nextSleepless = 0;
  int pendingPokes = 0; double pendingAt = 0;
  double end = START + DAYS * 86400.0;   // 7 dias exactos (termina a las 12:00 del dia 7)
  circSetTime((uint32_t)fmod(clk, 86400.0), true);
  // la 1a llamada sincroniza; dar unos cuadros
  while (clk < end) {
    clk += dt; now += 40;
    int day = (int)(clk / 86400.0); double sod = fmod(clk, 86400.0);
    circSetTime((uint32_t)sod, true);
    // --- escenario de botones
    double bed = day * 86400.0 + circ.bedH * 3600.0, wakeN = bed + circ.nightDurH * 3600.0;
    // nota: nightDurH es de la noche en curso (se congela al acostarse); fuera de la noche vale la ultima
    if (day == 2 && !pk1 && sod >= 2 * 3600.0 && sod < 3 * 3600.0 && circ.phase == CP_ASLEEP) { pk1 = true; evEmotion(now); R.pokes.push_back(clk); }
    if (day == 2 && !pk2 && sod >= 4.5 * 3600.0 && sod < 5.5 * 3600.0 && circ.phase == CP_ASLEEP) { pk2 = true; pendingPokes = 2; pendingAt = clk; evEmotion(now); R.pokes.push_back(clk); }
    if (pendingPokes == 2 && clk >= pendingAt + 10) { pendingPokes = 0; evEmotion(now); R.pokes.push_back(clk); }
    // noche sin dormir: noche 2 = empieza en el dia 2 a la hora de acostarse (bedH del dia 2)
    if (day == 2 && !pk3 && sod >= circ.bedH * 3600.0 - 1800) { pk3 = true; sleeplessStart = clk; sleeplessEnd = 0; nextSleepless = clk; }
    if (pk3 && sleeplessEnd == 0 && circ.synced) { /* el fin se fija al ver pasar la hora de despertar */ }
    if (pk3 && sleeplessEnd == 0 && day == 3 && sod >= (circ.wakeH + 1.0f) * 3600.0 - 0.0) sleeplessEnd = clk;
    if (pk3 && sleeplessEnd == 0 && clk >= nextSleepless) { nextSleepless = clk + 40; evEmotion(now); R.pokes.push_back(clk); }
    // --- toques diurnos al azar (08:00-20:00, ~1 cada 12 min) fuera de la noche sin dormir
    if (clk >= nextDayPoke) { nextDayPoke = clk + 300 + urnd() * 900; if (!circ.inNight && sod > 7 * 3600.0 && sod < 20 * 3600.0 && !(pk3 && sleeplessEnd == 0)) { evEmotion(now); R.pokes.push_back(clk); } }
    (void)bed; (void)wakeN;
    bool wasAsleep = circ.phase == CP_ASLEEP || circ.phase == CP_NAP;
    int pokesBefore = (int)R.pokes.size(); (void)pokesBefore;
    stepEngine(dt);
    (void)wasAsleep;
    if (day == 2 && sod < 6 * 3600.0 && R.pokes.size() && clk - R.pokes.back() < dt * 1.5 && wasAsleep) { R.pokesWhileAsleep++; if (curX == X_ANGRY) R.angryOnPoke++; }
    if (circ.phase != lastPh) { if (lastPh != 255) R.phaseFlips++; if (verbose) printf("    d%d %s  fase %s -> %s  cansancio %.2f deuda %.2f  expr=%s\n", day, hhmm(clk), lastPh == 255 ? "-" : CIRC_PHASE_NAME[lastPh], CIRC_PHASE_NAME[circ.phase], circ.tired, circ.debt, XNAME[curX]); lastPh = circ.phase; }
    bool microNow = E.microEnd > 0; if (microNow && !lastMicro) { R.microEvents++; R.micros.push_back(clk); } lastMicro = microNow;
    if (curX != lastX) { lastX = curX; }
    if (clk >= nextSample) { nextSample = clk + 10; R.s.push_back({clk, circ.phase, (uint8_t)curX, (float)circ.tired, (float)circ.debt, circ.grumpBias, circDisplayOff(), microNow}); }
  }
}

// analisis de una noche k (acostarse del dia k) sobre las muestras
struct Night { double bed, asleepAt, wakeAt; float tBed, tWake; int flips, offToggles; double asleepFrac; float debtAfter; bool ok; };
static Night analyze(const Run& R, int k, double bedH, double needDur, bool allowPokes) {
  Night n = {}; n.bed = k * 86400.0 + bedH * 3600.0; double winEnd = n.bed + needDur * 3600.0;
  n.asleepAt = -1; n.wakeAt = -1; double lastT = -1; int offPrev = 0; double asleepS = 0, asleepSleepExpr = 0; uint8_t prevPh = 255;
  for (auto& m : R.s) {
    if (m.clk < n.bed - 600 || m.clk > winEnd + 7200) continue;
    if (m.clk <= n.bed + 5) n.tBed = m.tired;
    if (n.asleepAt < 0 && m.ph == CP_ASLEEP && m.clk >= n.bed - 600) n.asleepAt = m.clk;
    if (n.asleepAt >= 0 && n.wakeAt < 0 && m.ph != CP_ASLEEP && m.clk > n.asleepAt + 30 && m.clk >= winEnd - 300) { n.wakeAt = m.clk; n.tWake = m.tired; }
    if (m.ph == CP_ASLEEP && m.clk >= n.bed && m.clk <= winEnd) { asleepS += 10; if (m.x == X_SLEEP || m.x == X_DIMSLEEP) asleepSleepExpr += 10; }
    if (prevPh != 255 && m.ph != prevPh && m.clk >= n.bed - 600 && m.clk <= winEnd + 3600) n.flips++;
    prevPh = m.ph;
    int off = m.off ? 1 : 0; if (lastT >= 0 && off != offPrev && m.clk >= n.bed && m.clk <= winEnd + 1800) n.offToggles++; offPrev = off; lastT = m.clk;
    n.debtAfter = m.debt;
  }
  n.asleepFrac = asleepS > 0 ? asleepSleepExpr / asleepS : 0; (void)allowPokes; return n;
}

static void weekTest(uint32_t seed) {
  printf("\n=== semilla %u ===\n", seed);
  Run R; runWeek(seed, R, true);
  printf("  rasgos: sleepy=%.2f energy=%.2f grumpy=%.2f  -> acostarse %s, necesidad %.1f h, despertar %s\n", cr.sleepy, cr.energy, cr.grumpy, hhmm(circ.bedH * 3600), circ.needH, hhmm(circ.wakeH * 3600));
  double bedH = circ.bedH, need = circ.needH;
  printf("  muestras %zu, cambios de fase %d, microsiestas %d, botones %zu\n", R.s.size(), R.phaseFlips, R.microEvents, R.pokes.size());
  // noche 0 y noches normales 3..6
  int normals[] = {0, 3, 4, 5, 6};
  for (int k : normals) {
    // la duracion real de la noche k = need + 0.5*min(deuda al acostarse, 4) (tope 10.5); leer deuda al acostarse de las muestras
    float debtBed = 0; for (auto& m : R.s) if (m.clk >= k * 86400.0 + bedH * 3600.0 - 60) { debtBed = m.debt; break; }
    double dur = fmin(10.5, need + .5 * fmin(debtBed, 4.0));
    Night n = analyze(R, k, bedH, dur, false);
    printf("  noche %d: cansancio al acostarse %.2f | se durmio %s (+%.0f s) | desperto %s (esperado %s) | cansancio al despertar %.2f | deuda al acostarse %.2f -> despues %.2f | cambios de fase %d | pantalla off toggles %d | expr dormida %.0f%%\n",
      k, n.tBed, n.asleepAt > 0 ? hhmm(n.asleepAt) : "NUNCA", n.asleepAt - n.bed, n.wakeAt > 0 ? hhmm(n.wakeAt) : "NUNCA", hhmm(n.bed + dur * 3600), n.tWake, debtBed, n.debtAfter, n.flips, n.offToggles, n.asleepFrac * 100);
    if (k == 0 || k >= 3) {
      if (k == 0) check(true, "noche 0 (arranque a las 12:00): sin comprobar tiempo de acostarse (el cansancio inicial es estimado)");
      check(n.asleepAt > 0 && n.asleepAt - n.bed < 300 && n.asleepAt - n.bed >= -5, "noche %d: se duerme dentro de 5 min de su hora (%.0f s)", k, n.asleepAt - n.bed);
      check(n.wakeAt > 0 && fabs(n.wakeAt - (n.bed + dur * 3600)) < 150, "noche %d: despierta a su hora +-2.5 min (dif %.0f s)", k, n.wakeAt - (n.bed + dur * 3600));
      check(n.tWake < .12f, "noche %d: cansancio al despertar %.3f < 0.12", k, n.tWake);
      check(n.tBed > .55f && n.tBed <= 1.0f, "noche %d: cansancio al acostarse %.2f en 0.55..1.0 (alto solo si hay deuda)", k, n.tBed);
      if (k == 0 || k >= 4) check(n.tBed < .97f, "noche %d: sin deuda importante el cansancio al acostarse %.2f < 0.97", k, n.tBed);
      check(n.flips <= 6, "noche %d: sin oscilaciones de fase (%d cambios)", k, n.flips);
      check(n.offToggles <= 2, "noche %d: pantalla off cambia a lo mas 2 veces (%d)", k, n.offToggles);
      check(n.asleepFrac > .93, "noche %d: la expresion de sueno cubre %.0f%% del tiempo dormido", k, n.asleepFrac * 100);
    }
  }
  // noche 1: despertares por boton
  {
    Night n = analyze(R, 1, bedH, need, true);
    printf("  noche 1 (botones): cambios de fase %d\n", n.flips);
    int reSleep = 0; double lastPokeEnd = 0;
    for (double pt : R.pokes) {
      int day = (int)(pt / 86400.0); double sod = fmod(pt, 86400.0); if (day != 2 || sod > 6 * 3600.0) continue;
      // buscar cuando vuelve a ASLEEP
      double back = -1; float gbMax = 0; int angry = 0;
      for (auto& m : R.s) if (m.clk >= pt && m.clk < pt + 600) { if (m.gb > gbMax) gbMax = m.gb; if (m.x == X_ANGRY) angry++; if (back < 0 && m.ph == CP_ASLEEP && m.clk > pt + 5) back = m.clk; }
      printf("    boton %s: gruñon max %.2f, vuelve a dormir tras %s, muestras 'enojado' %d\n", hhmm(pt), gbMax, back > 0 ? (std::to_string((int)(back - pt)) + " s").c_str() : "NUNCA", angry);
      check(back > 0 && back - pt < 200, "boton %s: vuelve a dormir en %.0f s (<200)", hhmm(pt), back - pt);
      check(gbMax > .4f, "boton %s: despierta gruñon (%.2f > 0.4)", hhmm(pt), gbMax);
      reSleep++; lastPokeEnd = pt;
    }
    check(reSleep == 3, "se registraron 3 botones nocturnos (%d)", reSleep); (void)lastPokeEnd;
    // despues sigue dormido hasta la manana
    double wakeExp = 1 * 86400.0 + (bedH + need) * 3600.0; bool awakeLate = false; for (auto& m : R.s) if (m.clk > lastPokeEnd + 400 && m.clk < wakeExp - 3600 && m.ph != CP_ASLEEP) awakeLate = true;
    check(!awakeLate, "tras los botones vuelve a dormir y no se despierta antes de tiempo");
    // deuda tras esa noche: debe subir un poco (durmio menos)
    float d0 = 0, d2 = 0; for (auto& m : R.s) { if (m.clk >= 1 * 86400.0 + bedH * 3600.0 - 60 && d0 == 0) d0 = m.debt + 1e-6f; if (m.clk >= 2 * 86400.0 + 11 * 3600.0) { d2 = m.debt; break; } }
    printf("    deuda antes %.2f despues %.2f\n", d0, d2);
  }
  // noche 2: sin dormir
  {
    double bed2 = 2 * 86400.0 + bedH * 3600.0; float tMax = 0, gbSum = 0; int gbN = 0; bool everAsleep = false; int micro = 0; float debtBefore = 0, debtAfter = 0; int ang = 0, sad = 0, yaw = 0, awakeLate = 0;
    uint8_t px = 255; double wakeNominal = bed2 + fmin(10.5, need + .5 * 0) * 3600;
    for (auto& m : R.s) {
      if (m.clk >= bed2 - 60 && debtBefore == 0) debtBefore = m.debt + 1e-6f;
      if (m.clk >= bed2 + 600 && m.clk < wakeNominal) { if (m.ph == CP_ASLEEP) everAsleep = true; if (m.tired > tMax) tMax = m.tired; }
      if (m.clk >= bed2 + 3 * 3600 && m.clk < wakeNominal) { gbSum += m.gb; gbN++; }
      if (m.clk >= bed2 && m.clk < wakeNominal) { if (m.micro) micro++; if (m.x != px) { if (m.x == X_ANGRY) ang++; if (m.x == X_SAD) sad++; if (m.x == X_YAWN) yaw++; } px = m.x; }
      if (m.clk >= wakeNominal + 3 * 3600 && m.clk < wakeNominal + 5 * 3600 && m.ph != CP_ASLEEP) awakeLate++;
      if (m.clk >= 3 * 86400.0 + 11 * 3600.0 && debtAfter == 0) debtAfter = m.debt + 1e-6f;
    }
    printf("  noche 2 (SIN dormir): max cansancio %.2f, mal humor medio tras 3 h %.2f, microsiestas (muestras) %d, expr nuevas: enojado %d, triste %d, bostezo %d, deuda %.2f -> %.2f\n", tMax, gbN ? gbSum / gbN : 0, micro, ang, sad, yaw, debtBefore, debtAfter);
    check(!everAsleep, "noche 2: nunca se durmio mientras lo tocaban cada 40 s");
    check(tMax > .97f, "noche 2: cansancio llega a %.2f (>0.97)", tMax);
    check(gbN > 0 && gbSum / gbN > .35f, "noche 2: mal humor medio %.2f > 0.35", gbN ? gbSum / gbN : 0);
    check(ang + sad >= 3, "noche 2: emociones de mal humor espontaneas %d (>=3)", ang + sad);
    check(yaw >= 8, "noche 2: bostezos %d (>=8)", yaw);
    check(debtAfter > 2.0f, "dia 3: deuda de sueno arrastrada %.2f (>2)", debtAfter);
  }
  // dia 3: siestas; noche 3 mas larga
  {
    int napSamples = 0; for (auto& m : R.s) if (m.clk >= 3 * 86400.0 && m.clk < 3 * 86400.0 + 20 * 3600 && m.ph == CP_NAP) napSamples++;
    printf("  dia 3 (deuda): tiempo en siesta %.0f min\n", napSamples * 10 / 60.0);
    check(napSamples > 30, "dia 3: tomo siesta (%.0f min)", napSamples * 10 / 60.0);
    float debtBed3 = 0; for (auto& m : R.s) if (m.clk >= 3 * 86400.0 + bedH * 3600.0 - 60) { debtBed3 = m.debt; break; }
    double dur3 = fmin(10.5, need + .5 * fmin(debtBed3, 4.0));
    check(dur3 > need + .3, "noche 3: noche extendida %.1f h > necesidad %.1f h (deuda %.2f)", dur3, need, debtBed3);
    float dEnd = R.s.back().debt; printf("  deuda al final de la semana: %.2f\n", dEnd);
    check(dEnd < debtBed3 * .5f + .2f, "deuda se recupera (de %.2f a %.2f)", debtBed3, dEnd);
  }
  // nada de oscilaciones raras: en 7 dias numero total de cambios de fase acotado
  { int fl = 0; uint8_t pp = 255; double a0 = 2 * 86400.0 + (bedH - 1) * 3600.0, a1 = 3 * 86400.0 + (circ.wakeH + 3) * 3600.0; for (auto& m : R.s) { if (m.clk >= a0 && m.clk <= a1) { pp = m.ph; continue; } if (pp != 255 && m.ph != pp) fl++; pp = m.ph; }
    check(fl < 60, "cambios de fase en 7 dias fuera de la noche en vela: %d (<60; ~4 por dia normal)", fl); }
  { int mn = 0, ms = 0; for (double t : R.micros) { int d = (int)(t / 86400.0); double sod = fmod(t, 86400.0); bool sl = (d == 2 && sod > (bedH - 1) * 3600.0) || (d == 3 && sod < (circ.wakeH + 4) * 3600.0) || d == 3; if (sl) ms++; else mn++; }
    printf("  microsiestas: %d en la noche en vela/dia siguiente, %d en el resto\n", ms, mn);
    check(mn == 0, "sin microsiestas en dias/noches normales (%d)", mn); check(ms > 0, "hay microsiestas al faltarle sueno (%d)", ms); }
  // sin NaN
  bool nan = false; for (auto& m : R.s) if (m.tired != m.tired || m.debt != m.debt) nan = true; check(!nan, "sin NaN en cansancio/deuda");
}

// ------------------------------------------------------------------ pruebas de modelo puro
static void sweepSchedules() {
  printf("\n=== barrido de horarios (2000 criaturas) ===\n");
  Circ c; float bmin = 99, bmax = 0, nmin = 99, nmax = 0, wmin = 99, wmax = 0; uint32_t st = 1;
  for (int i = 0; i < 2000; i++) { st = st * 1664525u + 1013904223u; float sl = ((st >> 8) & 0xFFFF) / 65535.0f; st = st * 1664525u + 1013904223u; float en = .5f + ((st >> 8) & 0xFFFF) / 65535.0f; st = st * 1664525u + 1013904223u; float gr = ((st >> 8) & 0xFFFF) / 65535.0f;
    c.configure(sl, en, gr, (uint32_t)i * 7919u + 13u); bmin = fminf(bmin, c.bedH); bmax = fmaxf(bmax, c.bedH); nmin = fminf(nmin, c.needH); nmax = fmaxf(nmax, c.needH); wmin = fminf(wmin, c.wakeH); wmax = fmaxf(wmax, c.wakeH); }
  printf("  acostarse %.2f..%.2f h, necesidad %.2f..%.2f h, despertar %.2f..%.2f h\n", bmin, bmax, nmin, nmax, wmin, wmax);
  check(bmin >= 21 && bmax <= 24, "acostarse en 21..24 (%.2f..%.2f)", bmin, bmax);
  check(nmin >= 7 && nmax <= 9, "necesidad 7..9 h (%.2f..%.2f)", nmin, nmax);
  check(wmin >= 5.95f && wmax <= 9.01f, "despertar en 06..09 h (%.2f..%.2f)", wmin, wmax);
}
static void pureModel() {
  printf("\n=== modelo puro 30 dias sin interaccion, 5 horarios, paso 1 s ===\n");
  for (int q = 0; q < 5; q++) {
    Circ c; float sl = q / 4.0f; c.configure(sl, 1, .5f, 1000u + q); c.resetState(); double clk = 12 * 3600.0; float dmax = 0, tmax = 0;
    for (long i = 0; i < 30L * 86400; i++) { clk += 1; c.step(1, (float)fmod(clk, 86400.0), true); if (c.debt > dmax) dmax = (float)c.debt; if (c.tired > tmax) tmax = (float)c.tired; }
    printf("  sleepy %.2f: acostarse %s despertar %s | deuda max %.2f final %.2f | cansancio max %.2f | noches %d\n", sl, hhmm(c.bedH * 3600), hhmm(c.wakeH * 3600), dmax, c.debt, tmax, c.nights);
    check(dmax < .5f, "sleepy %.2f: deuda se mantiene baja sin molestarlo (max %.2f)", sl, dmax);
    check(c.nights >= 29, "sleepy %.2f: cierra una noche por dia (%d)", sl, c.nights);
  }
}
static void catchUp() {
  printf("\n=== equivalencia de saltos largos (reloj corre con el motor parado) ===\n");
  Circ a, b; a.configure(.6f, 1, .5f, 77); b = a; a.resetState(); b.resetState(); double clk = 15 * 3600.0;
  a.step(0.1f, (float)clk, true); b.step(0.1f, (float)clk, true);
  for (int i = 0; i < 12 * 3600; i++) { clk += 1; a.step(1, (float)fmod(clk, 86400.0), true); }
  b.step(12 * 3600.0f, (float)fmod(clk, 86400.0), true);
  printf("  paso 1 s: cansancio %.3f deuda %.3f fase %s | un salto de 12 h: cansancio %.3f deuda %.3f fase %s\n", a.tired, a.debt, CIRC_PHASE_NAME[a.phase], b.tired, b.debt, CIRC_PHASE_NAME[b.phase]);
  check(fabs(a.tired - b.tired) < .08 && fabs(a.debt - b.debt) < .3, "salto de 12 h coincide con paso a paso (dif cansancio %.3f)", fabs(a.tired - b.tired));
}
// ------------------------------------------------------------------ motor: hora no confiable, saltos de reloj, parpadeos
static void untrusted() {
  printf("\n=== hora NO confiable: comportamiento antiguo ===\n");
  static uint16_t dummy[4]; fb = dummy; birthSkip = true; coreInit(0, 98765u); circ.resetState(); const float dt = .04f; DT = dt; double clk = 22 * 3600.0; uint32_t now = 0;
  double asleepS = 0, activeFrames = 0; bool ever = false; int yaw = 0; int lastX = -1;
  for (long i = 0; i < 25 * 3600 * 4; i++) {            // 25 h sin tocar y sin hora confiable
    clk += dt; now += 40; circSetTime((uint32_t)fmod(clk, 86400.0), false); stepEngine(dt);
    if (curX == X_SLEEP || curX == X_DIMSLEEP) asleepS += dt; if (circ.active) activeFrames++; if (circDisplayOff()) ever = true; if (curX == X_YAWN && lastX != X_YAWN) yaw++; lastX = curX;
  }
  printf("  dormido %.0f min de 25 h, circ activo %.0f cuadros, bostezos %d\n", asleepS / 60, activeFrames, yaw);
  check(activeFrames == 0, "circ.active nunca true sin hora confiable");
  check(!ever, "pantalla nunca se pide apagar sin hora confiable");
  check(asleepS > 600, "el comportamiento antiguo duerme por inactividad (%.0f min)", asleepS / 60);
  check(circ.yawnMul == 1 && circ.blinkMul == 1 && circ.lid == 0 && circ.grumpBias == 0 && !circ.wantSleep, "efectos neutros");
}
static void clockJumps() {
  printf("\n=== confianza intermitente y saltos del reloj ===\n");
  static uint16_t dummy[4]; fb = dummy; birthSkip = true; coreInit(0, 4242u); circ.resetState(); const float dt = .04f; DT = dt; double clk = 14 * 3600.0; uint32_t now = 0; bool bad = false; int resyncs = 0; bool lastSync = false;
  for (long i = 0; i < 40 * 3600 * 4; i++) {
    clk += dt; now += 40; double h = fmod(clk, 86400.0) / 3600.0; bool trust = !(i > 3 * 3600 * 4 && i < 4 * 3600 * 4);    // pierde la hora 1 h
    if (i == 20 * 3600 * 4) clk += 5 * 3600.0;                                                                           // alguien corrige el reloj +5 h
    if (i == 30 * 3600 * 4) clk -= 8 * 3600.0;                                                                           // y -8 h
    circSetTime((uint32_t)fmod(clk, 86400.0), trust); stepEngine(dt);
    if (circ.tired != circ.tired || circ.debt != circ.debt || circ.tired < 0 || circ.tired > 1.0001 || circ.debt < 0 || circ.debt > 6.0001) bad = true;
    resyncs = circ.syncs; (void)lastSync; (void)h;
  }
  printf("  sincronizaciones %d, estado final: fase %s cansancio %.2f deuda %.2f\n", resyncs, CIRC_PHASE_NAME[circ.phase], circ.tired, circ.debt);
  check(!bad, "cansancio y deuda siempre en rango y sin NaN");
  check(resyncs >= 4, "re-sincroniza tras perder hora y tras saltos de reloj (%d)", resyncs);
}

int main(int argc, char** argv) {
  printf("soak_circadian: 7 dias simulados con el motor real (stepEngine) + pruebas del modelo\n");
  sweepSchedules(); pureModel(); catchUp(); untrusted(); clockJumps();
  if (argc > 1) for (int i = 1; i < argc; i++) weekTest((uint32_t)atoi(argv[i]));
  else { weekTest(98765u); weekTest(4242u); weekTest(31337u); }
  printf("\nRESULTADO: %d comprobaciones, %d fallas\n", gChecks, gFail);
  return gFail ? 1 : 0;
}
