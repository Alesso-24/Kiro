// LIS3DH (I2C1: SDA=D4/GPIO6, SCL=D5/GPIO7, 0x18), 50 Hz, +-4 g, y "modo vivo" en la pantalla:
// ojos con inercia hasta el borde, reacciones encadenadas, cambio de humor si se insiste, tomar/dejar, posturas y vida propia.
// Umbrales: los ajustados por Alessandro en el estudio de movimiento (estudio/mov_ajustes.json).
// Tambien envia "A x y z" por serial para el visor. Incluir despues de EyesCore.h.
#pragma once
#include <Wire.h>

// ---- umbrales ----
const float TH_GOLPE = .55f, TH_QUIETO = .10f, TH_AGITAR = .34f, TH_FUERTE = 1.2f, TH_MECER = .11f, TH_CABEZA_COS = -.57f /* 125 grados */, TH_CAIDA = .35f;
const float TH_MANO = .014f, TH_MOVER = .06f;
// ---- ojos con inercia (mismos ejes que la mirada del estudio) ----
const float EJE_X = 1, EJE_Y = 1, PESO = 30, FUERZA = 55, REGRESO = 55, TOPE = 42;

static bool imuOk = false;
static bool imuWr(uint8_t r, uint8_t v) { Wire1.beginTransmission(0x18); Wire1.write(r); Wire1.write(v); return Wire1.endTransmission() == 0; }
void imuOff() { if (imuOk) imuWr(0x20, 0x00); imuOk = false; }   // apagado del sensor antes de dormir

// ---- cadenas de animaciones ----
struct Paso { uint8_t x; float s; };
static Paso cola[5]; static int colaN = 0, colaI = 0; static int esperada = -1; static float finPaso = 0; static int prioAct = 0;
static float ultimo[12]; static uint8_t veces[12]; static float ojoX = 0, ojoY = 0, ojoVx = 0, ojoVy = 0;
enum { R_GOLPE, R_AGITAR, R_FUERTE, R_MECER, R_CABEZA, R_CAIDA, R_DESPERTAR, R_TOMADA, R_DEJADA, R_POSTURA };

static void ponPaso() {
  Paso p = cola[colaI++]; setExpr(p.x); E.ex = St - XDUR[p.x] + p.s + .15f; esperada = p.x; finPaso = St + p.s; popv += 2.2f;
}
static void cadena(int prio, const Paso* p, int n) {
  if (busy() || curX == X_BATCHECK) return;
  if (colaN && St < finPaso && prio < prioAct) return;
  prioAct = prio; colaN = n; colaI = 0; for (int i = 0; i < n; i++) cola[i] = p[i];
  touched(); ponPaso(); popv += 2.5f; blink();
}
static int insiste(int r) { if (St - ultimo[r] > 18) veces[r] = 0; ultimo[r] = St; if (veces[r] < 250) veces[r]++; return veces[r]; }
#define CAD(prio, ...) do { const Paso _p[] = {__VA_ARGS__}; cadena(prio, _p, sizeof(_p) / sizeof(Paso)); } while (0)

static void reacciona(int r) {
  if (colaN && St < finPaso && esperada >= 0) { static int ult = -1; if (ult == r && St - ultimo[r] < 1.2f) { ultimo[r] = St; return; } ult = r; }   // no reiniciar lo mismo sin parar
  int n = insiste(r);
  switch (r) {
    case R_GOLPE: if (n >= 4) CAD(3, {X_ANGRY, 2.2f}, {X_SMUG, 1.2f}); else if (n == 3) CAD(2, {X_ANXIOUS, 1.5f}, {X_CURIOUS, 1.1f});
      else CAD(2, {X_SURPRISE, 1.0f}, {(uint8_t)(frand01() < .5f ? X_CURIOUS : X_WINK), 1.2f}); break;
    case R_AGITAR: if (n >= 4) CAD(4, {X_ANGRY, 2.6f}, {X_SAD, 2.2f}); else CAD(3, {X_DIZZY, 3.2f}, {(uint8_t)(frand01() < .5f ? X_ANXIOUS : X_CURIOUS), 1.3f}); break;
    case R_FUERTE: CAD(4, {X_ANGRY, 3.0f}, {X_SAD, 1.9f}, {X_CURIOUS, 1.0f}); break;
    case R_MECER: if (n >= 3) CAD(2, {X_LOVE, 3.0f}, {X_DIMSLEEP, 2.5f}); else CAD(2, {X_HAPPY, 2.2f}, {X_LOVE, 1.8f}); break;
    case R_CABEZA: CAD(3, {X_SURPRISE, .6f}, {X_SAD, 2.0f}, {X_ANXIOUS, 1.2f}); break;
    case R_CAIDA: CAD(5, {X_SURPRISE, .5f}, {X_ANXIOUS, 1.8f}, {X_DIZZY, 1.5f}, {X_SAD, 1.2f}); break;
    case R_DESPERTAR: CAD(2, {X_YAWN, 2.4f}, {X_SURPRISE, .7f}, {X_HAPPY, 1.5f}); break;
    case R_TOMADA: CAD(1, {X_SURPRISE, .65f}, {X_HAPPY, 1.9f}, {X_CURIOUS, 1.4f}); break;
    case R_DEJADA: CAD(1, {X_CURIOUS, 1.6f}, {(uint8_t)(frand01() < .5f ? X_WINK : X_SMUG), 1.2f}); break;
    case R_POSTURA: CAD(1, {X_CURIOUS, 1.8f}, {X_WINK, 1.1f}); break;
  }
}

static float ang_cos(const float* a, const float* b) { float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2], n = sqrtf((a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) * (b[0] * b[0] + b[1] * b[1] + b[2] * b[2])); return n > 0 ? d / n : 1; }

static void analiza(const float* v) {
  const float dt = .02f;
  static float lp[3], base[3], ref[3], post[3]; static int nCal = 0;
  static float energia = 0, nivel = 0, quieta = 0, movT = 0, golpeT = -1, cabezaT = 0, postT = 0, ultVaiven[8]; static int golpeN = 0, caida = 0, lado = 0, iv = 0;
  static bool enMano = false, cabezaHecha = false;
  if (nCal == 0) for (int k = 0; k < 3; k++) lp[k] = v[k];
  float d = sqrtf((v[0] - lp[0]) * (v[0] - lp[0]) + (v[1] - lp[1]) * (v[1] - lp[1]) + (v[2] - lp[2]) * (v[2] - lp[2]));
  for (int k = 0; k < 3; k++) lp[k] += (v[k] - lp[k]) * .12f;
  energia = energia * .92f + d * .08f; nivel = nivel * .9f + d * .1f;
  if (nCal < 40) { if (++nCal == 40) for (int k = 0; k < 3; k++) base[k] = ref[k] = post[k] = lp[k]; return; }
  float mag = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  // ojos con inercia: pesan hacia donde se inclina y se quedan atras al moverla
  float gx = EJE_X * (lp[0] - base[0]), gy = EJE_Y * (lp[1] - base[1]), ax = EJE_X * (v[0] - lp[0]), ay = EJE_Y * (v[1] - lp[1]);
  ojoVx += ((gx * PESO - ojoX) * REGRESO - ojoVx * 9 - ax * FUERZA * 22) * dt; ojoVy += ((gy * PESO - ojoY) * REGRESO - ojoVy * 9 - ay * FUERZA * 22) * dt;
  ojoX += ojoVx * dt; ojoY += ojoVy * dt;
  if (fabsf(ojoX) > TOPE) { ojoX = ojoX > 0 ? TOPE : -TOPE; ojoVx *= -.35f; }
  if (fabsf(ojoY) > TOPE) { ojoY = ojoY > 0 ? TOPE : -TOPE; ojoVy *= -.35f; }
  if (d > .16f) { static float tr = 0; if (St - tr > .26f) { tr = St; popv += clampf(d * 4.0f, 0, 3.5f); } }
  // movimiento, sueno, tomar y dejar
  if (d > TH_MOVER) { if (isAsleep() && quieta > 1) reacciona(R_DESPERTAR); quieta = 0; touched(); } else quieta += dt;
  static float sinTocar = 0;
  if (nivel > TH_MANO) { movT += dt; if (movT > .35f) { if (!enMano && sinTocar > 2.5f) reacciona(R_TOMADA); enMano = true; sinTocar = 0; } }
  else { movT = 0; sinTocar += dt; if (enMano && sinTocar > 2.0f) { enMano = false; reacciona(R_DEJADA); } }
  // la posicion en la que se queda quieta pasa a ser el centro de la mirada
  if (quieta > 4) for (int k = 0; k < 3; k++) base[k] += (lp[k] - base[k]) * .01f;
  // golpecito
  if (golpeT < 0 && d > TH_GOLPE && energia - d * .08f < TH_QUIETO) { golpeT = St; golpeN = 0; }
  if (golpeT >= 0) { if (d > TH_GOLPE * .75f) golpeN++; if (St - golpeT > .3f) { if (golpeN <= 6 && energia < TH_GOLPE * .6f) reacciona(R_GOLPE); golpeT = -1; } }
  if (energia > TH_FUERTE) reacciona(R_FUERTE); else if (energia > TH_AGITAR && golpeT < 0) reacciona(R_AGITAR);
  caida = mag < TH_CAIDA ? caida + 1 : 0; if (caida == 5) reacciona(R_CAIDA);
  // mecer: 4 vaivenes en 3.5 s
  int s = gx > TH_MECER ? 1 : (gx < -TH_MECER ? -1 : 0);
  if (s && s != lado) { lado = s; ultVaiven[iv++ % 8] = St; int c = 0; for (int i = 0; i < 8; i++) if (ultVaiven[i] > 0 && St - ultVaiven[i] < 3.5f) c++; if (c >= 4 && energia < TH_AGITAR) { reacciona(R_MECER); for (int i = 0; i < 8; i++) ultVaiven[i] = 0; } }
  // de cabeza (respecto a la posicion de encendido): una sola vez hasta salir
  bool cab = ang_cos(lp, ref) < TH_CABEZA_COS && energia < .25f; cabezaT = cab ? cabezaT + dt : 0; if (!cab) cabezaHecha = false; else if (cabezaT > .7f && !cabezaHecha) { cabezaHecha = true; reacciona(R_CABEZA); for (int k = 0; k < 3; k++) post[k] = lp[k]; }
  // cambio de postura (parada <-> acostada, de lado): estable y a mas de 50 grados de la anterior
  bool otra = !cab && energia < .08f && ang_cos(lp, post) < .64f; postT = otra ? postT + dt : 0;
  if (postT > .9f) { for (int k = 0; k < 3; k++) post[k] = lp[k]; postT = 0; reacciona(R_POSTURA); }
  // vida propia: despierta y sin hacer nada, actua cada pocos segundos
  if (curX == X_AWAKE && !busy() && nextSpontG - St > 13) nextSpontG = St + Rr(5, 11);
}

// antes de dibujar cada cuadro: avanza la cadena y coloca los ojos
void vivoFrame() {
  if (busy()) return;
  if (colaN) {
    if (curX != esperada && curX != X_AWAKE) colaN = 0;                 // un boton o el motor cambio la emocion: se respeta
    else if (St >= finPaso) { if (colaI < colaN) ponPaso(); else { colaN = 0; prioAct = 0; } }
  }
  bool dormida = isAsleep();
  E.bx = dormida ? 0 : ojoX; E.by = dormida ? 0 : ojoY;
}

void imuPoll(uint32_t now) {
  static bool started = false; static uint32_t t = 0, tTry = 0;
  if (!started) { Wire1.setSDA(6); Wire1.setSCL(7); Wire1.begin(); Wire1.setClock(400000); Wire1.setTimeout(5, true); started = true; }
  if (!imuOk) {
    ojoX = ojoY = ojoVx = ojoVy = 0;
    if (tTry && now - tTry < 2000) return;
    tTry = now ? now : 1; imuOk = imuWr(0x20, 0x57) && imuWr(0x23, 0x90);
    return;
  }
  if (now - t < 20) return; t = now;
  uint8_t b[6];
  Wire1.beginTransmission(0x18); Wire1.write(0x28 | 0x80);
  if (Wire1.endTransmission(false) || Wire1.requestFrom(0x18, 6) != 6) { imuOk = false; return; }
  for (int i = 0; i < 6; i++) b[i] = Wire1.read();
  float v[3];
  for (int k = 0; k < 3; k++) v[k] = ((int16_t)(b[2 * k] | (b[2 * k + 1] << 8)) / 64) * 0.0078f;
  if (Serial && Serial.availableForWrite() > 40) Serial.printf("A %.3f %.3f %.3f\n", v[0], v[1], v[2]);
  if (!busy()) analiza(v);
}
