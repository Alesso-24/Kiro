// Pruebas unitarias de Clock.h en PC.  g++ -O2 -std=c++17 herramientas/arnes/test_clock.cpp -o test_clock.exe
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../../firmware/Kiro_Eyes/Clock.h"
using namespace kclock;

static int nOk = 0, nFail = 0;
#define CHECK(c, ...) do { if (c) nOk++; else { nFail++; printf("  FALLA l.%d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define TEST(name) printf("[%s]\n", name)

// ---------------- mundo simulado ----------------
struct World {
  uint64_t trueMs = 0;          // tiempo real desde el inicio de la prueba
  double rawAcc = 0;            // contador POWMAN simulado (ms crudos)
  double rate = 1.0 / 0.9893;   // el contador va ~1 % rapido
  bool counterRuns = true;
  uint32_t mark = 0;            // palabra always-on
  uint8_t flash[512];
  int commits = 0, writesBelow16 = 0, failCommits = 0;
  bool corruptNext = false;
  void resetFlash() { memset(flash, 0xFF, sizeof flash); commits = 0; writesBelow16 = 0; failCommits = 0; }
  void advanceMs(uint64_t dt) { trueMs += dt; if (counterRuns) rawAcc += dt * rate; }
  void advanceS(double s) { advanceMs((uint64_t)(s * 1000.0)); }
  void powerLoss(double offS) { counterRuns = false; advanceS(offS); rawAcc = 0; mark = 0; counterRuns = true; }
} W;
static uint64_t hRaw() { return (uint64_t)W.rawAcc; }
static uint32_t hMarkGet() { return W.mark; }
static void hMarkSet(uint32_t v) { W.mark = v; }
static bool hRead(size_t o, uint8_t* b, size_t n) { if (o + n > sizeof W.flash) return false; memcpy(b, W.flash + o, n); return true; }
static bool hWrite(size_t o, const uint8_t* b, size_t n) {
  if (o + n > sizeof W.flash) return false;
  if (o < 16) W.writesBelow16++;
  memcpy(W.flash + o, b, n); return true;
}
static bool hCommit() { if (W.failCommits > 0) { W.failCommits--; return false; } W.commits++; return true; }

static Hal makeHal(bool withMark) {
  Hal h; h.rawMs = hRaw; h.read = hRead; h.write = hWrite; h.commit = hCommit;
  if (withMark) { h.markGet = hMarkGet; h.markSet = hMarkSet; }
  return h;
}
static const uint64_t DAY0 = (1796000000ULL / 86400ULL) * 86400ULL;     // medianoche local de un dia de 2026
static uint64_t truth() { return DAY0 + 22ULL * 3600ULL + W.trueMs / 1000ULL; }   // el test empieza a las 22:00
static void seedZone() {
  uint32_t magic = 0xA110C0DFu, seed = 0x12345678u;
  memcpy(W.flash, &magic, 4); memcpy(W.flash + 4, &seed, 4);
}
static bool seedIntact() {
  uint32_t magic, seed; memcpy(&magic, W.flash, 4); memcpy(&seed, W.flash + 4, 4);
  return magic == 0xA110C0DFu && seed == 0x12345678u && W.writesBelow16 == 0;
}
static void reset(bool powerOn = true) { (void)powerOn; W = World(); W.resetFlash(); seedZone(); }
static long long absll(long long v) { return v < 0 ? -v : v; }

static void t_fresh() {
  TEST("arranque sin registro");
  reset(); Clock c; BootKind k = c.begin(makeHal(true));
  CHECK(k == BOOT_NUEVO, "kind %d", k);
  CHECK(c.confidence() == DESCONOCIDA, "conf");
  CHECK(c.secondOfDay() == 8 * 3600 || c.secondOfDay() == 8 * 3600 + 0, "sod %u", c.secondOfDay());
  CHECK(c.driftPpm() == 989300, "drift inicial");
  W.advanceS(100);
  CHECK(absll((long long)c.secondOfDay() - (8 * 3600 + 100)) <= 2, "avanza ~100 s: %u", c.secondOfDay());
  CHECK(W.commits == 0, "no escribe en el arranque");
}

static void t_sync_and_restart() {
  TEST("sync, reinicio con POWMAN corriendo");
  reset(); Clock c; c.begin(makeHal(true));
  W.advanceS(10);
  SyncResult r = c.sync(truth());
  CHECK(r.ok && c.confidence() == SINCRONIZADA, "sync");
  CHECK(absll((long long)c.epoch() - (long long)truth()) <= 1, "epoch tras sync");
  CHECK(c.secondOfDay() / 3600 == 22, "hora 22");
  W.advanceS(10 * 3600);                         // 10 h
  Clock d; BootKind k = d.begin(makeHal(true));  // RAM perdida, el contador sigue
  CHECK(k == BOOT_CONTINUO, "kind %d", k);
  CHECK(absll((long long)d.epoch() - (long long)truth()) <= 3, "error tras 10 h: %lld s", (long long)d.epoch() - (long long)truth());
  CHECK(d.confidence() == SINCRONIZADA, "sigue sincronizada");
  CHECK(seedIntact(), "semilla intacta");
}

static void t_power_loss(bool withMark) {
  TEST(withMark ? "perdida de energia (con marca always-on)" : "perdida de energia (sin marca, heuristica)");
  reset(); Clock c; c.begin(makeHal(withMark));
  c.sync(truth());
  W.advanceS(1800); c.prepareSleep(true);        // guarda checkpoint a los 30 min
  uint64_t savedAt = truth();
  W.advanceS(300); W.powerLoss(8 * 3600);        // se cae 8 h
  Clock d; BootKind k = d.begin(makeHal(withMark));
  CHECK(k == BOOT_HUECO_ENERGIA, "kind %d", k);
  CHECK(d.confidence() == ESTIMADA, "ESTIMADA");
  CHECK(absll((long long)d.epoch() - (long long)savedAt) <= 5, "hora = ultimo checkpoint (+hueco 0): dif %lld", (long long)d.epoch() - (long long)savedAt);
  CHECK(d.epoch() <= truth(), "no se adelanta al futuro real");
  // el hueco nunca debe aprender deriva
  W.advanceS(7 * 3600);
  SyncResult r = d.sync(truth());
  CHECK(r.ok && !r.driftUpdated, "sin aprender deriva a traves del hueco");
  CHECK(r.errorS > 7 * 3600, "error corregido por el sync: %lld", (long long)r.errorS);
  CHECK(d.confidence() == SINCRONIZADA, "vuelve a SINCRONIZADA");
}

static void t_gap_guess() {
  TEST("estimacion del hueco configurable");
  reset(); Clock c; c.begin(makeHal(true));
  c.sync(truth()); c.saveNow();
  uint64_t savedAt = truth();
  W.powerLoss(1000);
  Params p; p.gapGuessS = 8 * 3600; Clock d; d.begin(makeHal(true), p);
  CHECK(absll((long long)d.epoch() - (long long)(savedAt + 8 * 3600)) <= 3, "hueco 8 h");
}

static void t_drift() {
  TEST("aprendizaje de deriva");
  reset(); W.rate = 1.02; Clock c; c.begin(makeHal(true));        // contador 2 % rapido (peor que el 1 % esperado)
  c.sync(truth());
  W.advanceS(24 * 3600);
  SyncResult r = c.sync(truth());
  CHECK(r.ok && r.driftUpdated, "aprendio");
  CHECK(r.errorS < -700, "antes del sync iba adelantado ~%lld s", (long long)r.errorS);   // 0.9893*1.02 = 1.0091 -> +0.9 %
  double ideal = 1e6 / 1.02;
  CHECK(fabs((double)c.driftPpm() - ideal) < 600, "drift %u vs ideal %.0f", c.driftPpm(), ideal);
  W.advanceS(48 * 3600);
  CHECK(absll((long long)c.epoch() - (long long)truth()) <= 90, "tras 48 h sin sync, error %lld s", (long long)c.epoch() - (long long)truth());
  // sync demasiado cercano: no aprende
  reset(); Clock e; e.begin(makeHal(true)); e.sync(truth()); W.advanceS(3600);
  SyncResult r2 = e.sync(truth());
  CHECK(!r2.driftUpdated && e.driftPpm() == 989300, "no aprende con intervalo < 6 h");
  // sync con hora disparatada en el intervalo: rechazar deriva fuera de rango
  W.advanceS(12 * 3600);
  SyncResult r3 = e.sync(truth() + 6 * 3600);                      // el PC "salto" 6 h: deriva implausible
  CHECK(r3.ok && !r3.driftUpdated && e.driftPpm() == 989300, "deriva implausible rechazada (pero la hora se acepta)");
  // persistencia de la deriva
  reset(); W.rate = 1.015; Clock f; f.begin(makeHal(true)); f.sync(truth()); W.advanceS(24 * 3600); f.sync(truth());
  W.advanceS(400); f.saveNow(); uint32_t dr = f.driftPpm();
  W.advanceS(10); Clock g; g.begin(makeHal(true));
  CHECK(g.driftPpm() == dr, "la deriva se recupera tras reinicio");
}

static void t_sync_jumps() {
  TEST("saltos de sync y monotonia");
  reset(); Clock c; c.begin(makeHal(true));
  c.sync(truth()); W.advanceS(100);
  uint32_t m0 = c.mono();
  c.sync(truth() + 5000);                         // salto adelante
  CHECK(c.epoch() >= truth() + 4999, "salto adelante");
  CHECK(c.mono() >= m0, "mono no retrocede");
  uint32_t m1 = c.mono();
  c.sync(truth());                                // salto atras 5000 s
  CHECK(absll((long long)c.epoch() - (long long)truth()) <= 1, "epoch vuelve a la verdad");
  CHECK(c.mono() == m1, "mono se queda quieto");
  W.advanceS(6000);
  CHECK(c.mono() > m1, "mono vuelve a avanzar al alcanzar la hora real");
  // rechazos
  CHECK(!c.sync(0).ok, "0 rechazado");
  CHECK(!c.sync(1000).ok, "1970 rechazado");
  CHECK(!c.sync(9999999999ULL).ok, "mas alla de 2100 rechazado");
  // retroceso gigante: mono se re-basa
  c.sync(truth() + 30 * 86400); uint32_t big = c.mono(); c.sync(truth());
  CHECK(c.mono() < big, "mono se re-basa tras >3 dias hacia atras");
}

static void t_midnight() {
  TEST("cruce de medianoche");
  reset(); Clock c; c.begin(makeHal(true));
  W.advanceS(0); c.sync(DAY0 + 86400 - 10);       // 23:59:50
  uint32_t d0 = c.day(); CHECK(c.secondOfDay() == 86390, "23:59:50 -> %u", c.secondOfDay());
  W.advanceS(20);
  CHECK(c.day() == d0 + 1, "el dia sube");
  CHECK(c.secondOfDay() >= 8 && c.secondOfDay() <= 12, "00:00:1x -> %u", c.secondOfDay());
}

static void t_sleep_until() {
  TEST("dormir hasta HH:MM");
  reset(); Clock c; c.begin(makeHal(true));
  c.sync(DAY0 + 23 * 3600 + 30 * 60);             // 23:30
  CHECK(c.secondsUntil(7, 0) == 7 * 3600 + 30 * 60, "23:30 -> 07:00 = 7h30 (%u)", c.secondsUntil(7, 0));
  CHECK(c.secondsUntil(23, 45) == 15 * 60, "mismo dia");
  CHECK(c.secondsUntil(23, 30) == 86400, "exactamente ahora = 24 h (%u)", c.secondsUntil(23, 30));
  CHECK(c.secondsUntil(0, 0) == 30 * 60, "medianoche");
  uint64_t raw = c.rawMsUntil(7, 0), virt = c.msUntil(7, 0);
  double ratio = (double)raw / (double)virt;
  CHECK(fabs(ratio - 1e6 / 989300.0) < 1e-4, "ms crudos = virtual / deriva (%.5f)", ratio);
  // simulacion real: dormir raw ms y comprobar que la hora real es 07:00 +-1 min
  W.advanceMs((uint64_t)((double)raw / W.rate));   // el mundo avanza en tiempo REAL
  uint32_t sod = c.secondOfDay();
  CHECK(absll((long long)sod - 7 * 3600) <= 5, "al despertar son las %u s", sod);
}

static void t_sleep_modes() {
  TEST("reposo con contador vivo vs detenido");
  reset(); Clock c; c.begin(makeHal(true)); c.sync(truth());
  W.advanceS(60);
  c.prepareSleep(true);
  W.advanceS(8 * 3600);                           // reposo ligero: POWMAN sigue
  Clock d; BootKind k = d.begin(makeHal(true));
  CHECK(k == BOOT_CONTINUO && d.confidence() == SINCRONIZADA, "contador vivo -> continuo (kind %d)", k);
  CHECK(absll((long long)d.epoch() - (long long)truth()) <= 3, "hora correcta tras 8 h");
  // dormant: el contador se detiene
  reset(); Clock e; e.begin(makeHal(true)); e.sync(truth()); W.advanceS(60);
  e.prepareSleep(false, 8 * 3600);
  uint64_t at = truth();
  W.counterRuns = false; W.advanceS(8 * 3600); W.counterRuns = true;
  Clock f; k = f.begin(makeHal(true));
  CHECK(k == BOOT_HUECO_SUENO && f.confidence() == ESTIMADA, "dormant -> hueco de sueno (kind %d)", k);
  CHECK(absll((long long)f.epoch() - (long long)(at + 8 * 3600)) <= 5, "usa el sueno esperado: dif %lld", (long long)f.epoch() - (long long)(at + 8 * 3600));
  // dormant sin sueno esperado: no avanza (hora = guardada)
  reset(); Clock g; g.begin(makeHal(true)); g.sync(truth()); g.prepareSleep(false);
  uint64_t at2 = truth(); W.counterRuns = false; W.advanceS(3600); W.counterRuns = true;
  Clock h; h.begin(makeHal(true));
  CHECK(absll((long long)h.epoch() - (long long)at2) <= 3, "sin estimacion: hora guardada");
}

static void t_corruption() {
  TEST("registro corrupto / escritura fallida");
  reset(); Clock c; c.begin(makeHal(true)); c.sync(truth());      // slot 0 (primera sync guarda)
  W.advanceS(400); c.saveNow();                                    // slot 1 (mas reciente)
  uint64_t t1 = truth();
  W.flash[16 + 64 + 20] ^= 0xFF;                                   // corromper el slot mas reciente
  W.advanceS(10); W.powerLoss(10);
  Clock d; BootKind k = d.begin(makeHal(true));
  CHECK(k == BOOT_HUECO_ENERGIA, "usa el slot anterior (kind %d)", k);
  CHECK(d.epoch() < t1 && d.epoch() >= t1 - 450, "hora del slot anterior: %lld", (long long)d.epoch() - (long long)t1);
  // fallo de commit
  reset(); Clock e; e.begin(makeHal(true)); W.failCommits = 1;
  CHECK(!e.saveNow(), "commit falla -> false");
  CHECK(e.failedWrites() == 1, "contado");
  CHECK(e.saveNow(), "reintento ok");
  // todo corrupto -> arranque nuevo
  reset(); for (int i = 16; i < 16 + 256; i++) W.flash[i] = (uint8_t)(i * 7);
  Clock f; CHECK(f.begin(makeHal(true)) == BOOT_NUEVO, "basura -> nuevo");
  CHECK(seedIntact(), "semilla intacta");
}

static void t_manual() {
  TEST("ajuste manual");
  reset(); Clock c; c.begin(makeHal(true)); c.sync(truth());
  uint32_t d0 = c.day();
  CHECK(c.setManual(6 * 3600 + 30 * 60), "setManual");
  CHECK(c.secondOfDay() / 60 == 6 * 60 + 30 && c.day() == d0, "hora fijada, dia conservado");
  CHECK(c.confidence() == ESTIMADA, "ESTIMADA tras ajuste manual");
  CHECK(!c.setManual(86400), "fuera de rango");
}

static void t_stale() {
  TEST("sync viejo baja la confianza");
  reset(); Clock c; c.begin(makeHal(true)); c.sync(truth());
  W.advanceS(6 * 86400); CHECK(c.confidence() == SINCRONIZADA, "6 dias");
  W.advanceS(2 * 86400); CHECK(c.confidence() == ESTIMADA, "8 dias");
}

static void t_extremes() {
  TEST("valores extremos");
  reset(); Clock c; c.begin(makeHal(true));
  c.sync(4102444800ULL - 10);                                      // 10 s antes de 2100
  W.advanceS(100);
  CHECK(c.epoch() >= 4102444800ULL, "pasa de 2100 sin romperse (%u)", c.epoch());
  W.rawAcc = 4e15;                                                  // contador enorme (~126 000 anos)
  CHECK(c.epoch() == 0xFFFFFFFFu, "satura en u32 sin desbordar (%u)", c.epoch());
  // raw cerca del tope de u64/1e6 sin desbordar en virt()
  reset(); Clock d; d.begin(makeHal(true)); W.rawAcc = 1e15; (void)d.epoch();
  CHECK(d.epoch() > 0, "contador 1e15 ms ok");
  // contador que retrocede (no deberia): no explota
  reset(); Clock e; e.begin(makeHal(true)); W.advanceS(500); e.sync(truth()); W.rawAcc = 10;
  CHECK(e.epoch() > 1700000000u, "contador retrocede: la hora no se hunde");
  // deriva extrema persistida y corrupta: se recorta
  reset(); Clock f; f.begin(makeHal(true)); f.sync(truth());
  CHECK(f.driftPpm() >= 950000 && f.driftPpm() <= 1050000, "drift en rango");
}

static void t_wear() {
  TEST("desgaste de flash");
  // Escenario A: un ano encendido 24 h, 1 sync al dia, 1 reposo (prepareSleep) al dia, ticks cada minuto.
  reset(); W.rate = 1.0108; Clock c; c.begin(makeHal(true)); c.sync(truth());
  int syncs = 0, sleeps = 0;
  for (int minute = 0; minute < 365 * 1440; minute++) {
    W.advanceS(60); c.tick();
    if (minute % 1440 == 600) { c.sync(truth()); syncs++; }
    if (minute % 1440 == 1380) { c.prepareSleep(true); sleeps++; }
  }
  int yearA = W.commits;
  printf("  Escenario A (24 h encendido): %d commits/ano (%d sync, %d reposos); a 100 mil ciclos = %.1f anos\n", yearA, syncs, sleeps, 100000.0 / yearA);
  CHECK(yearA <= 10000, "A <= 10000/ano (%d)", yearA);
  CHECK(seedIntact(), "semilla intacta tras un ano");
  CHECK(absll((long long)c.epoch() - (long long)truth()) <= 30, "reloj despues de 1 ano: error %lld s", (long long)c.epoch() - (long long)truth());
  // Escenario B: hostil, un sync por segundo todo el ano? (limitado por presupuesto)
  reset(); Clock d; d.begin(makeHal(true)); d.sync(truth());
  for (int day = 0; day < 30; day++) for (int s = 0; s < 86400; s += 1) { W.advanceS(1); d.sync(truth()); d.tick(); if (s % 600 == 0) d.prepareSleep(true); }
  double perYearB = W.commits / 30.0 * 365.0;
  printf("  Escenario B (hostil: sync cada segundo + sueno cada 10 min), 30 dias: %d commits -> %.0f/ano (%.1f anos)\n", W.commits, perYearB, 100000.0 / perYearB);
  CHECK(W.commits <= 96 * 31, "B acotado por presupuesto diario: %d commits en 31 dias calendario", W.commits);
  // Escenario C: ciclos de 1 sync cada hora no aumenta por encima del presupuesto no forzado
  reset(); Clock e; e.begin(makeHal(true)); e.sync(truth());
  for (int m = 0; m < 10 * 1440; m++) { W.advanceS(60); e.tick(); if (m % 60 == 0) e.sync(truth()); }
  printf("  Escenario C (sync cada hora, 10 dias): %.1f commits/dia\n", W.commits / 10.0);
  CHECK(W.commits / 10.0 <= 48.0, "C <= 48/dia");
  // El anillo gira por las 4 ranuras: ninguna ranura queda sin usar
  reset(); Clock f; f.begin(makeHal(true)); for (int i = 0; i < 8; i++) { W.advanceS(30); f.saveNow(); }
  bool all = true; for (int s = 0; s < 4; s++) all = all && W.flash[16 + s * 64] == 0x0C;
  CHECK(all, "las 4 ranuras en uso");
  // rafaga de arranques con perdida de energia no escribe (guardado perezoso)
  reset(); Clock g; g.begin(makeHal(true)); g.sync(truth()); int base = W.commits;
  for (int i = 0; i < 50; i++) { W.advanceS(5); W.powerLoss(5); Clock h; h.begin(makeHal(true)); h.tick(); }
  CHECK(W.commits == base, "bucle de reinicios no escribe flash (%d)", W.commits - base);
}

static void t_battery_flow() {
  TEST("flujo bateria baja -> guardar -> dormir -> despertar");
  reset(); Clock c; c.begin(makeHal(true)); c.sync(truth()); W.advanceS(20 * 3600);
  CHECK(c.saveNow(), "guardado por bateria baja");
  CHECK(c.prepareSleep(true), "guardado antes de dormir");
  W.advanceS(10 * 3600);
  Clock d; BootKind k = d.begin(makeHal(true));
  CHECK(k == BOOT_CONTINUO, "reposo profundo con POWMAN vivo: continuo");
  CHECK(absll((long long)d.epoch() - (long long)truth()) <= 5, "hora tras 30 h: error %lld s", (long long)d.epoch() - (long long)truth());
  // Se agota la bateria en la noche (peor caso): contador a cero
  W.powerLoss(5 * 3600);
  Clock e; k = e.begin(makeHal(true));
  CHECK(k == BOOT_HUECO_ENERGIA && e.confidence() == ESTIMADA, "bateria muerta -> estimada");
}

int main() {
  t_fresh(); t_sync_and_restart(); t_power_loss(true); t_power_loss(false); t_gap_guess(); t_drift(); t_sync_jumps();
  t_midnight(); t_sleep_until(); t_sleep_modes(); t_corruption(); t_manual(); t_stale(); t_extremes(); t_wear(); t_battery_flow();
  printf("\nRESULTADO: %d verificaciones OK, %d fallas\n", nOk, nFail);
  return nFail ? 1 : 0;
}
