// Clock.h : reloj "virtual" de Kiro, SIN hardware (compila en PC con g++ y en Arduino-Pico).
// Da nocion del tiempo (no precision): epoca local virtual, segundo del dia, dia, confianza, deriva aprendida,
// persistencia con desgaste controlado y calculo de "dormir hasta HH:MM".
//
// Las fuentes se INYECTAN con punteros a funcion (struct Hal):
//   rawMs()   : contador monotonico en ms (en la placa: powman_timer_get_ms(); sobrevive a rp2040.restart()).
//   markGet/markSet (opcional): palabra de 32 bits en el dominio always-on (en la placa: registro scratch/BOOT de POWMAN,
//               SUPUESTO sin verificar) para saber si el contador corrio sin interrupcion. Si no hay, se usa la heuristica
//               rawMs() >= rawMs guardado.
//   read/write/commit : almacenamiento (en la placa: EEPROM emulada). NUNCA toca offsets 0..15 (magic+semilla de la criatura).
//
// Modelo: epochMs(raw) = anchorEpochMs + (raw - anchorRaw) * driftPpm / 1e6. Solo un sync o un hueco cambian el ancla.
// Todo es aritmetica entera (sin double): el M33 del RP2350 solo tiene FPU de precision simple.
//
// NOTA DE DESGASTE (importante): en arduino-pico EEPROM.commit() borra y reescribe el SECTOR COMPLETO (4 KB). El anillo de
// 4 ranuras NO reduce los borrados del sector; sirve para tolerar una ranura corrupta y conservar la anterior. La palanca
// real contra el desgaste es escribir poco (ver Params y docs/ingenieria/03-arquitectura-reloj.md).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace kclock {

enum Conf : uint8_t { DESCONOCIDA = 0, ESTIMADA = 1, SINCRONIZADA = 2 };
enum BootKind : uint8_t {
  BOOT_NUEVO = 0,          // sin registro valido: hora por defecto, confianza DESCONOCIDA
  BOOT_CONTINUO = 1,       // el contador siguio corriendo: hora exacta segun ancla + deriva
  BOOT_HUECO_SUENO = 2,    // el contador estaba detenido durante el reposo: hora guardada + sueno esperado
  BOOT_HUECO_ENERGIA = 3   // perdida de energia (contador a cero): hora guardada + estimacion del hueco
};

struct Hal {
  uint64_t (*rawMs)() = nullptr;
  uint32_t (*markGet)() = nullptr;
  void (*markSet)(uint32_t) = nullptr;
  bool (*read)(size_t off, uint8_t* buf, size_t n) = nullptr;
  bool (*write)(size_t off, const uint8_t* buf, size_t n) = nullptr;   // sin commit
  bool (*commit)() = nullptr;
};

struct Params {
  uint32_t initialDriftPpm = 989300;            // 0.9893: POWMAN/LPOSC va ~1 % rapida (medido 2026-11-29)
  uint64_t defaultEpochS = 8UL * 3600UL;        // sin registro ni sync: dia 0, 08:00 (por la manana)
  uint32_t checkpointMin = 60;                  // checkpoint periodico despierta (acota el error tras perdida de energia)
  uint32_t minSaveGapMin = 5;                   // separacion minima entre escrituras no forzadas
  uint32_t maxWritesPerDay = 48;                // tope no forzado por dia virtual (en RAM)
  uint32_t maxForcedWritesPerDay = 96;          // tope total incl. forzadas (sueno, bateria baja)
  uint32_t gapGuessS = 0;                       // hueco supuesto tras perdida de energia (no se puede conocer)
  uint32_t staleSyncS = 7UL * 86400UL;          // sin sync tanto tiempo: SINCRONIZADA baja a ESTIMADA
  uint32_t learnMinS = 6UL * 3600UL;            // intervalo minimo entre syncs para aprender deriva
  uint32_t driftMinPpm = 950000, driftMaxPpm = 1050000;   // rango plausible
  uint64_t syncMinEpochS = 1700000000ULL;       // 2023-11 : rechaza hora absurda
  uint64_t syncMaxEpochS = 4102444800ULL;       // 2100-01-01
  uint64_t maxContinuousGapMs = 60ULL * 86400000ULL;
};

struct SyncResult { bool ok; int64_t errorS; bool driftUpdated; uint32_t driftPpm; };

class Clock {
 public:
  // ---- arranque ----
  BootKind begin(const Hal& h, const Params& p = Params()) {
    hal = h; prm = p; nWrites = 0; nFailed = 0; slotCursor = 0; seq = 0;
    uint64_t raw = hal.rawMs();
    Rec r; bool have = loadNewest(r);
    uint32_t mark = hal.markGet ? hal.markGet() : 0;
    driftPpm_ = prm.initialDriftPpm;
    refValid = false; haveSync = false; lastSyncEpoch = 0; conf_ = DESCONOCIDA; stops = false; expectSleepS_ = 0;
    lastSaveRaw = raw; dirty = false; budgetDay = ~0u; wDay = 0; wForcedDay = 0; lastMono = 0;
    if (!have) {
      anchor(raw, prm.defaultEpochS * 1000ULL);
      boot_ = BOOT_NUEVO; dirty = true;                 // se guarda de forma perezosa (tick), no en cada arranque
    } else {
      seq = r.seq; driftPpm_ = clampDrift(r.driftPpm);
      refValid = r.flags & F_REF; haveSync = r.flags & F_SYNC; stops = false;
      refRaw = r.refRaw; refEpochS = r.refEpoch; lastSyncEpoch = r.lastSyncEpoch;
      conf_ = (Conf)((r.flags >> 3) & 3);
      bool counterOk = raw >= r.ckptRaw && (raw - r.ckptRaw) < prm.maxContinuousGapMs;
      if (hal.markGet) counterOk = counterOk && (mark == MARK);
      if (counterOk && !(r.flags & F_STOPS)) {
        anchorRaw = r.anchorRaw; anchorEpochMs = (uint64_t)r.anchorEpoch * 1000ULL;
        boot_ = BOOT_CONTINUO;
      } else if (counterOk) {                           // contador detenido durante el reposo
        uint64_t sleepS = r.expectSleepS ? r.expectSleepS : prm.gapGuessS;
        uint64_t e = (uint64_t)r.ckptEpoch * 1000ULL + sleepS * 1000ULL + virt(raw - r.ckptRaw);
        anchor(raw, e); gapHappened(); boot_ = BOOT_HUECO_SUENO;
      } else {                                          // perdida de energia: el contador volvio a 0
        uint64_t e = (uint64_t)r.ckptEpoch * 1000ULL + (uint64_t)prm.gapGuessS * 1000ULL + virt(raw);
        anchor(raw, e); gapHappened(); boot_ = BOOT_HUECO_ENERGIA;
      }
    }
    if (hal.markSet) hal.markSet(MARK);
    return boot_;
  }

  // ---- lectura del tiempo ----
  uint64_t epochMs() { return epochMsAt(hal.rawMs()); }
  uint32_t epoch() { uint64_t s = epochMs() / 1000ULL; return s > 0xFFFFFFFFULL ? 0xFFFFFFFFu : (uint32_t)s; }
  // Monotono: nunca retrocede (si un sync atrasa la hora, se queda quieto hasta que la hora real lo alcance; tope 3 dias).
  uint32_t mono() {
    uint32_t e = epoch();
    if (lastMono > e && lastMono - e > 3UL * 86400UL) lastMono = e;
    if (e > lastMono) lastMono = e;
    return lastMono;
  }
  uint32_t secondOfDay() { return (uint32_t)((epochMs() / 1000ULL) % 86400ULL); }
  uint32_t day() { return (uint32_t)((epochMs() / 1000ULL) / 86400ULL); }
  Conf confidence() {
    if (conf_ == SINCRONIZADA && haveSync) {
      uint64_t e = epochMs() / 1000ULL;
      if (e > lastSyncEpoch && e - lastSyncEpoch > prm.staleSyncS) return ESTIMADA;
    }
    return conf_;
  }
  uint32_t driftPpm() const { return driftPpm_; }
  BootKind bootKind() const { return boot_; }
  uint32_t writes() const { return nWrites; }
  uint32_t failedWrites() const { return nFailed; }
  uint32_t lastSyncEpochS() const { return lastSyncEpoch; }

  // ---- sincronizacion USB (epoca LOCAL en segundos: UTC + zona horaria) ----
  SyncResult sync(uint64_t localEpochS) {
    SyncResult out = {false, 0, false, driftPpm_};
    if (localEpochS < prm.syncMinEpochS || localEpochS > prm.syncMaxEpochS) return out;
    uint64_t raw = hal.rawMs();
    int64_t err = (int64_t)localEpochS - (int64_t)(epochMsAt(raw) / 1000ULL);
    if (refValid && raw > refRaw && localEpochS > refEpochS) {
      uint64_t dRaw = raw - refRaw, dTrueMs = (localEpochS - refEpochS) * 1000ULL;
      if (dRaw >= (uint64_t)prm.learnMinS * 1000ULL) {
        uint64_t measured = ratioPpm(dTrueMs, dRaw);
        if (measured >= prm.driftMinPpm && measured <= prm.driftMaxPpm) {
          // peso: 25 % a 6 h, 100 % a 24 h o mas
          uint64_t w = dRaw >= 86400000ULL ? 1000ULL : (dRaw * 1000ULL) / 86400000ULL;
          int64_t nd = (int64_t)driftPpm_ + ((int64_t)measured - (int64_t)driftPpm_) * (int64_t)w / 1000;
          driftPpm_ = clampDrift((uint32_t)nd); out.driftUpdated = true;
        }
      }
    }
    bool first = !(conf_ == SINCRONIZADA);
    anchor(raw, localEpochS * 1000ULL);
    refValid = true; refRaw = raw; refEpochS = localEpochS;
    haveSync = true; lastSyncEpoch = (uint32_t)localEpochS; conf_ = SINCRONIZADA;
    dirty = true;
    if (first) maybeSave(false, true);               // la primera sync se guarda ya; el resto espera al tick
    out.ok = true; out.errorS = err; out.driftPpm = driftPpm_;
    return out;
  }

  // ---- ajuste manual (ultima opcion): fija el segundo del dia, conserva el dia; confianza ESTIMADA ----
  bool setManual(uint32_t sod) {
    if (sod >= 86400) return false;
    uint64_t raw = hal.rawMs();
    uint64_t es = epochMsAt(raw) / 1000ULL;
    anchor(raw, ((es / 86400ULL) * 86400ULL + sod) * 1000ULL);
    refValid = false; conf_ = ESTIMADA; dirty = true;
    maybeSave(false, true);
    return true;
  }

  // ---- dormir hasta HH:MM ----
  // Milisegundos virtuales hasta la proxima HH:MM:SS (siempre > 0; si es ahora mismo, 24 h).
  uint64_t msUntil(uint32_t hh, uint32_t mm, uint32_t ss = 0) {
    uint64_t target = ((uint64_t)(hh % 24) * 3600ULL + (uint64_t)(mm % 60) * 60ULL + (ss % 60)) * 1000ULL;
    uint64_t nowMs = epochMs() % 86400000ULL;
    uint64_t d = (target + 86400000ULL - nowMs) % 86400000ULL;
    return d == 0 ? 86400000ULL : d;
  }
  uint32_t secondsUntil(uint32_t hh, uint32_t mm) { return (uint32_t)((msUntil(hh, mm) + 999ULL) / 1000ULL); }
  // Milisegundos del CONTADOR crudo (para programar la alarma de POWMAN): corrige la deriva.
  uint64_t rawMsUntil(uint32_t hh, uint32_t mm) { return rawFromVirt(msUntil(hh, mm)); }

  // ---- persistencia ----
  void tick() {                                        // llamar en loop(); es barato
    uint64_t raw = hal.rawMs();
    uint64_t sinceMs = raw - lastSaveRaw;
    if (sinceMs >= (uint64_t)prm.checkpointMin * 60000ULL) maybeSave(false, false);
    else if (dirty && sinceMs >= (uint64_t)prm.minSaveGapMin * 60000ULL) maybeSave(false, false);
  }
  bool saveNow() { return maybeSave(true, true); }     // bateria baja
  // Antes de dormir. counterKeepsRunning=true si el modo de reposo conserva el contador (POWMAN corriendo).
  bool prepareSleep(bool counterKeepsRunning, uint32_t expectSleepSec = 0) {
    stops = !counterKeepsRunning; expectSleepS_ = expectSleepSec;
    bool ok = maybeSave(true, true);
    return ok;
  }
  void wokeUp() { stops = false; }                     // si se despierta sin reiniciar (WFI): el contador no se detuvo de verdad

 private:
  static const uint32_t MARK = 0xC10C0001u;
  static const uint16_t TAG = 0xC10C;
  static const size_t BASE = 16, SLOT = 64, NSLOT = 4;   // offsets 0..15 reservados (magic + semilla)
  enum { F_SYNC = 1, F_STOPS = 2, F_REF = 4 };
  struct Rec {
    uint8_t flags; uint32_t seq; uint64_t anchorRaw; uint32_t anchorEpoch; uint64_t ckptRaw; uint32_t ckptEpoch;
    uint64_t refRaw; uint32_t refEpoch; uint32_t lastSyncEpoch; uint32_t driftPpm; uint32_t expectSleepS;
  };
  Hal hal; Params prm;
  uint64_t anchorRaw = 0, anchorEpochMs = 0, refRaw = 0, lastSaveRaw = 0;
  uint64_t refEpochS = 0;
  uint32_t driftPpm_ = 989300, seq = 0, nWrites = 0, nFailed = 0, lastSyncEpoch = 0, lastMono = 0;
  uint32_t budgetDay = 0, wDay = 0, wForcedDay = 0, expectSleepS_ = 0;
  size_t slotCursor = 0;
  Conf conf_ = DESCONOCIDA; BootKind boot_ = BOOT_NUEVO;
  bool refValid = false, haveSync = false, stops = false, dirty = false;

  void anchor(uint64_t raw, uint64_t epochMsV) { anchorRaw = raw; anchorEpochMs = epochMsV; }
  void gapHappened() {                                 // tras un hueco no se aprende deriva a traves de el
    refValid = false;
    if (conf_ == SINCRONIZADA) conf_ = ESTIMADA;
    dirty = true;
  }
  static uint32_t clampDrift2(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
  uint32_t clampDrift(uint32_t v) const { return clampDrift2(v, prm.driftMinPpm, prm.driftMaxPpm); }
  // d (ms crudos) -> ms virtuales
  uint64_t virt(uint64_t d) const { return (d / 1000000ULL) * driftPpm_ + ((d % 1000000ULL) * driftPpm_) / 1000000ULL; }
  uint64_t rawFromVirt(uint64_t v) const { return (v / driftPpm_) * 1000000ULL + ((v % driftPpm_) * 1000000ULL) / driftPpm_; }
  static uint64_t ratioPpm(uint64_t num, uint64_t den) { return (num / den) * 1000000ULL + ((num % den) * 1000000ULL) / den; }
  uint64_t epochMsAt(uint64_t raw) const { return raw <= anchorRaw ? anchorEpochMs : anchorEpochMs + virt(raw - anchorRaw); }

  // ---- registro ----
  static void p32(uint8_t* b, uint32_t v) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> (8 * i)); }
  static void p64(uint8_t* b, uint64_t v) { for (int i = 0; i < 8; i++) b[i] = (uint8_t)(v >> (8 * i)); }
  static uint32_t g32(const uint8_t* b) { uint32_t v = 0; for (int i = 3; i >= 0; i--) v = (v << 8) | b[i]; return v; }
  static uint64_t g64(const uint8_t* b) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | b[i]; return v; }
  static uint32_t crc32(const uint8_t* d, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
  }
  // Layout (60 bytes + 4 de CRC cabe en 64): 0 tag16 | 2 ver8 | 3 flags8 | 4 seq32 | 8 anchorRaw64 | 16 anchorEpoch32 |
  // 20 ckptRaw64 | 28 ckptEpoch32 | 32 refRaw64 | 40 refEpoch32 | 44 lastSync32 | 48 driftPpm32 | 52 expectSleep32 | 56 crc32(0..55) | 60..63 libres
  static void encode(const Rec& r, uint8_t* b) {
    memset(b, 0, SLOT);
    b[0] = TAG & 0xFF; b[1] = TAG >> 8; b[2] = 1; b[3] = r.flags;
    p32(b + 4, r.seq); p64(b + 8, r.anchorRaw); p32(b + 16, r.anchorEpoch); p64(b + 20, r.ckptRaw); p32(b + 28, r.ckptEpoch);
    p64(b + 32, r.refRaw); p32(b + 40, r.refEpoch); p32(b + 44, r.lastSyncEpoch); p32(b + 48, r.driftPpm); p32(b + 52, r.expectSleepS);
    p32(b + 56, crc32(b, 56));
  }
  static bool decode(const uint8_t* b, Rec& r) {
    if (b[0] != (TAG & 0xFF) || b[1] != (TAG >> 8) || b[2] != 1) return false;
    if (g32(b + 56) != crc32(b, 56)) return false;
    r.flags = b[3]; r.seq = g32(b + 4); r.anchorRaw = g64(b + 8); r.anchorEpoch = g32(b + 16); r.ckptRaw = g64(b + 20);
    r.ckptEpoch = g32(b + 28); r.refRaw = g64(b + 32); r.refEpoch = g32(b + 40); r.lastSyncEpoch = g32(b + 44);
    r.driftPpm = g32(b + 48); r.expectSleepS = g32(b + 52);
    return true;
  }
  bool loadNewest(Rec& best) {
    bool found = false; uint8_t b[SLOT];
    for (size_t i = 0; i < NSLOT; i++) {
      if (!hal.read(BASE + i * SLOT, b, SLOT)) continue;
      Rec r;
      if (!decode(b, r)) continue;
      if (!found || (int32_t)(r.seq - best.seq) > 0) { best = r; found = true; slotCursor = i + 1; }
    }
    if (slotCursor >= NSLOT) slotCursor = 0;
    return found;
  }
  bool maybeSave(bool forced, bool immediate) {
    uint64_t raw = hal.rawMs();
    uint32_t d = (uint32_t)(epochMsAt(raw) / 86400000ULL);
    if (d != budgetDay) { budgetDay = d; wDay = 0; wForcedDay = 0; }
    if (!forced) {
      if (wDay >= prm.maxWritesPerDay || wForcedDay >= prm.maxForcedWritesPerDay) return false;
      if (!immediate && raw - lastSaveRaw < (uint64_t)prm.minSaveGapMin * 60000ULL) return false;
    } else if (wForcedDay >= prm.maxForcedWritesPerDay) return false;
    Rec r;
    r.flags = (uint8_t)((haveSync ? F_SYNC : 0) | (stops ? F_STOPS : 0) | (refValid ? F_REF : 0) | ((uint8_t)conf_ << 3));
    r.seq = ++seq; r.anchorRaw = anchorRaw; r.anchorEpoch = (uint32_t)(anchorEpochMs / 1000ULL);
    r.ckptRaw = raw; r.ckptEpoch = (uint32_t)(epochMsAt(raw) / 1000ULL);
    r.refRaw = refRaw; r.refEpoch = (uint32_t)refEpochS; r.lastSyncEpoch = lastSyncEpoch;
    r.driftPpm = driftPpm_; r.expectSleepS = stops ? expectSleepS_ : 0;
    uint8_t b[SLOT]; encode(r, b);
    bool ok = hal.write(BASE + slotCursor * SLOT, b, SLOT) && hal.commit();
    if (!ok) { nFailed++; seq--; return false; }
    slotCursor = (slotCursor + 1) % NSLOT;
    nWrites++; wDay++; wForcedDay++;
    lastSaveRaw = raw; dirty = false;
    return true;
  }
};

}  // namespace kclock
