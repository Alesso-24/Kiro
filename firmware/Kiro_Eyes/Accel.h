// LIS3DH (I2C1: SDA=D4/GPIO6, SCL=D5/GPIO7, 0x18) y "modo vivo": reacciones al sostenerlo, moverlo, agitarlo,
// golpearlo, mecerlo, voltearlo, soltarlo y dejarlo; cambios de humor si se insiste y vida propia.
// El sensor muestrea a 100 Hz FIJOS en su FIFO (12 bits, +-4 g); imuPoll() la vacia una vez por cuadro, asi no se
// pierde ningun golpecito aunque el cuadro tarde. Sin calibracion del usuario: las reacciones usan magnitudes y
// angulos ENTRE lecturas de gravedad, nunca ejes concretos. Umbrales de referencia: estudio/mov_ajustes.json.
// Tambien envia "A x y z" (en g, ~50 Hz) por serial para el visor. Incluir despues de EyesCore.h.
#pragma once
#include <Wire.h>

const float IMU_DT = .01f;   // periodo de muestra (100 Hz)
// ---- umbrales (g) ----
const float TH_GOLPE = .30f;        // pico minimo de un golpecito (ademas debe sobresalir 4x del fondo)
const float TH_AGITAR = .34f, TH_AGITAR_FIN = .18f, TH_FUERTE = 1.15f;   // energia media de la sacudida
const float TH_INVERSION = .25f;    // una sacudida son ida y vuelta: inversiones de este tamano
const float TH_CAIDA = .30f;        // magnitud total en caida libre
const float TH_MECER = .09f;        // vaiven lento
const float TH_DESPERTAR = .07f;
const float COS_CABEZA = -.57f /* 125 grados */, COS_ENDEREZA = .17f /* 80 grados */, COS_GIRO = .79f /* 38 grados */, COS_ALZADA = .9925f /* 7 grados */;

static bool imuOk = false;
static bool imuWr(uint8_t r, uint8_t v) { Wire1.beginTransmission(0x18); Wire1.write(r); Wire1.write(v); return Wire1.endTransmission() == 0; }
static bool imuRd(uint8_t r, uint8_t* b, int n) {
  Wire1.beginTransmission(0x18); Wire1.write(n > 1 ? (r | 0x80) : r);
  if (Wire1.endTransmission(false) || (int)Wire1.requestFrom(0x18, n) != n) return false;
  for (int i = 0; i < n; i++) b[i] = Wire1.read();
  return true;
}
void imuOff() { if (imuOk) imuWr(0x20, 0x00); imuOk = false; }   // apagado del sensor antes de dormir

static float norma(const float* a) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
static float punto(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float ang_cos(const float* a, const float* b) { float n = norma(a) * norma(b); return n > 0 ? punto(a, b) / n : 1; }
static float dist3(const float* a, const float* b) { float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; return norma(d); }
static void copia(float* o, const float* a) { for (int k = 0; k < 3; k++) o[k] = a[k]; }
static void acerca(float* o, const float* a, float k) { for (int i = 0; i < 3; i++) o[i] += (a[i] - o[i]) * k; }

// ==================================================================================================
//  >>> BLOQUE INERCIA DE OJOS: fisica (Fisica.h) alimentada por la autocalibracion (AutoCal.h).
//  Montaje deducido del hardware (2026-12-03): de pie lee X=+1 (abajo fisico = -X del chip), derecha = +Y, normal = -Z. AutoCal lo confirma con el uso.
#include "AutoCal.h"
static kauto::AutoCal gCal; static bool gCalListo = false;
static void inerciaReset() { fisInit(fis); fisOn = false; }
static void inercia(const float* v, float quieta) {
  (void)quieta;
  if (!gCalListo) { kauto::Config cfg; cfg.abajo = kauto::MENOS_X; cfg.normal = kauto::MENOS_Z; gCal.begin(cfg); gCalListo = true; }
  const kauto::Salida& s = gCal.update(v[0], v[1], v[2], IMU_DT);
  fisOn = true; fisAx = s.gx - s.ax; fisAy = s.gy - s.ay;      // "hacia donde cae una canica"
  fisPaso(fis, fisAx, fisAy, IMU_DT, !isAsleep());
}
static void inerciaAplica() { E.bx = E.by = 0; }
//  <<< FIN BLOQUE INERCIA DE OJOS
// ==================================================================================================

// ---- cadenas de animaciones ----
struct Paso { uint8_t x; float s; };
static Paso cola[5]; static int colaN = 0, colaI = 0, esperada = -1, prioAct = 0, reacAct = -1;
static float finPaso = 0, iniCadena = -9, externoS = -9;
enum { R_GOLPE, R_DOBLE, R_TOMADA, R_DEJADA, R_UY, R_MOVER, R_GIRO, R_PASEO, R_SACUDE, R_MAREA, R_FUERTE, R_FIN_JUEGO, R_FIN_MAREO, R_FIN_ENOJO,
       R_MECER, R_CABEZA, R_ENDEREZA, R_CAIDA, R_DESPERTAR, R_ACOMODA, R_CARINO, NREAC };
static float ultimo[NREAC]; static uint16_t veces[NREAC];

static void ponPaso() {
  Paso p = cola[colaI++]; setExpr(p.x); E.ex = St - XDUR[p.x] + p.s + .15f; esperada = p.x; finPaso = St + p.s; popv += 2.2f;
}
static bool cadena(int r, int prio, const Paso* p, int n) {
  if (busy() || curX == X_BATCHECK) return false;
  if (colaN) {
    int protege = colaI <= 1 ? prioAct : (colaI == 2 && prioAct >= 4 ? 3 : 1);   // el primer paso defiende su prioridad (caida y enojo, dos); la cola se puede pisar
    if (prio < protege) return false;
    if (prio == protege && St - iniCadena < .8f) return false;   // sin parpadear entre dos reacciones iguales
  }
  if (prio <= 2 && St - externoS < 1.2f) return false;           // un boton o el cargador acaba de poner una emocion: se respeta
  prioAct = prio; reacAct = r; colaN = n; colaI = 0; for (int i = 0; i < n; i++) cola[i] = p[i];
  iniCadena = St; E.wasSleepy = false; touched(); ponPaso(); popv += 2.0f; blink();
  return true;
}
// mantiene viva la expresion actual de una cadena mientras dura el gesto (agitando, meciendo, de cabeza)
static void sostiene(int r) {
  if (!colaN || reacAct != r || colaI != colaN || curX != esperada) return;
  if (finPaso < St + .5f) { finPaso = St + .5f; E.ex = St - XDUR[curX] + .65f; }
}
static int insiste(int r, float ventana) { if (veces[r] && St - ultimo[r] > ventana) veces[r] = 0; ultimo[r] = St; if (veces[r] < 60000) veces[r]++; return veces[r]; }
static uint8_t alguno(uint8_t a, uint8_t b) { return frand01() < .5f ? a : b; }
#define CAD(prio, ...) do { const Paso _p[] = {__VA_ARGS__}; return cadena(r, prio, _p, sizeof(_p) / sizeof(Paso)); } while (0)

static bool reacciona(int r, float extra = 0) {
  if (isAsleep() && r != R_CAIDA && r != R_SACUDE && r != R_FUERTE && r != R_MAREA) r = R_DESPERTAR;
  switch (r) {
    case R_GOLPE: { int n = insiste(r, 12); if (n >= 5) CAD(3, {X_ANGRY, 2.2f}, {X_SMUG, 1.2f}); if (n == 4) CAD(2, {X_ANXIOUS, 1.4f}, {X_CURIOUS, 1.0f});
      CAD(2, {X_SURPRISE, .9f}, {alguno(X_CURIOUS, X_WINK), 1.1f}); }
    case R_DOBLE: CAD(3, {X_FULL, .9f}, {X_HAPPY, 1.4f});                       // toc toc: acerca la cara
    case R_TOMADA: CAD(2, {X_SURPRISE, .6f}, {alguno(X_HAPPY, X_HYPE), 1.6f}, {X_CURIOUS, 1.2f});
    case R_DEJADA: if (extra > 20) CAD(1, {X_SAD, 1.4f}, {X_CURIOUS, 1.3f});    // estuvo un buen rato en la mano: la extrana
      CAD(1, {X_CURIOUS, 1.4f}, {alguno(X_WINK, X_SMUG), 1.1f});
    case R_UY: CAD(2, {X_SURPRISE, .8f}, {alguno(X_CURIOUS, X_HAPPY), .9f});
    case R_MOVER: { static int i = 0; i = (i + 1 + (frand01() < .4f)) % 4;
      if (i == 0) CAD(1, {X_CURIOUS, 1.6f}); if (i == 1) CAD(1, {X_HAPPY, 1.5f}); if (i == 2) CAD(1, {X_SURPRISE, .6f}, {X_CURIOUS, 1.0f}); CAD(1, {X_SMUG, 1.4f}); }
    case R_GIRO: CAD(1, {X_CURIOUS, 1.5f}, {alguno(X_WINK, X_SURPRISE), .9f});
    case R_PASEO: if (insiste(r, 30) >= 3) CAD(2, {X_HAPPY, 1.8f}, {X_LOVE, 1.8f}); CAD(2, {X_HYPE, 2.2f}, {X_HAPPY, 1.4f});
    case R_SACUDE: CAD(3, {X_ANXIOUS, .9f});
    case R_MAREA: CAD(3, {X_DIZZY, .8f});
    case R_FUERTE: CAD(4, {X_ANGRY, .9f});
    case R_FIN_JUEGO: if (veces[R_SACUDE] >= 4) CAD(3, {X_ANGRY, 2.2f}, {X_SAD, 1.8f}); CAD(3, {X_HYPE, 1.4f}, {X_HAPPY, 1.2f});
    case R_FIN_MAREO: if (veces[R_SACUDE] >= 4) CAD(3, {X_DIZZY, 1.4f}, {X_ANGRY, 2.4f}, {X_SAD, 2.0f});
      CAD(3, {X_DIZZY, 2.4f + .5f * clampf(extra - 1, 0, 4)}, {alguno(X_ANXIOUS, X_SAD), 1.3f}, {X_CURIOUS, 1.0f});
    case R_FIN_ENOJO: CAD(4, {X_ANGRY, 2.0f}, {X_DIZZY, 1.4f}, {X_SAD, 1.9f}, {X_CURIOUS, 1.0f});
    case R_MECER: if (insiste(r, 18) >= 3) CAD(2, {X_LOVE, 3.0f}, {X_DIMSLEEP, 2.5f}); CAD(2, {X_HAPPY, 2.2f}, {X_LOVE, 1.8f});
    case R_CABEZA: CAD(3, {X_SURPRISE, .6f}, {X_SAD, 2.0f}, {X_ANXIOUS, 1.2f});
    case R_ENDEREZA: CAD(3, {X_SURPRISE, .4f}, {X_HAPPY, 1.5f});
    case R_CAIDA: CAD(5, {X_SURPRISE, .6f}, {X_ANXIOUS, 1.8f}, {X_DIZZY, 1.5f}, {X_SAD, 1.2f});
    case R_DESPERTAR: CAD(3, {X_SURPRISE, .5f}, {X_YAWN, 2.0f}, {X_HAPPY, 1.4f});
    case R_ACOMODA: CAD(1, {X_HAPPY, 1.8f}, {X_WINK, 1.0f});
    case R_CARINO: CAD(1, {X_LOVE, 3.0f}, {X_HAPPY, 1.2f});
  }
  return false;
}

// una muestra cada IMU_DT
static void analiza(const float* v) {
  static double T = 0;
  static bool listo = false, enMano = false, sacudiendo = false, mareada = false, enojada = false, cabezaHecha = false, hayRef = false, acomodada = false, carino = false;
  static float lp[3], lento[3], mesa[3], ancla[3], ref[3], dirS[3], dirM[3];
  static float energia = 0, nivel = 0, fondo = 0, ruido = .006f, quieta = 0, calma = 0, movT = 0, quietoMano = 0, suaveT = 0, paseoT = 0, cabezaT = 0, giroT = 0, ordinT = 0, fuerteT = 0, finT = 0, refT = 0, d6 = 0;
  static float golpePico = 0, golpeFondo = 0; static int golpeN = 0, golpePicos = 0, golpeBajo = 0, caida = 0, vaivenes = 0, despierta = 0, iRev = 0;
  static double golpeT = -1, golpePrevio = -9, caidaT = -9, tReb = -9, tPar = -9, revT[6] = {-9, -9, -9, -9, -9, -9}, vaivenT = -9, sacIni = 0, manoIni = 0, dejadaT = -9, movPend = -1, tMover = -9, tVivo = 0;
  T += IMU_DT;
  if (!listo) { copia(lp, v); copia(lento, v); copia(mesa, v); copia(ancla, v); copia(ref, v); listo = true; tVivo = T; }

  // una emocion puesta desde fuera (boton, serial, cargador). Las espontaneas del motor no cuentan: esas reprograman nextSpontG
  static int prevX = X_AWAKE; static float prevSpont = 1e9f;
  bool propia = nextSpontG > prevSpont + 9; prevSpont = nextSpontG;
  if (curX != prevX) { if (!propia && curX != esperada && curX != X_AWAKE && curX != X_SLEEP && curX != X_DIMSLEEP) externoS = St; prevX = curX; }

  float h[3] = {v[0] - lp[0], v[1] - lp[1], v[2] - lp[2]};
  float d = norma(h), mag = norma(v);
  acerca(lp, v, .06f); acerca(lento, lp, .01f);
  energia += (d - energia) * .04f; nivel += (d - nivel) * .05f; d6 += (d - d6) * .15f;
  quieta = d > .06f ? 0 : quieta + IMU_DT;
  inercia(v, quieta);
  if (T - tVivo < .5) { fondo = d; prevSpont = nextSpontG; return; }   // medio segundo para asentar los filtros (no es una calibracion)

  // respuesta instantanea a cualquier meneo, antes de decidir que gesto es
  if (d > .09f && T - tReb > .22) { tReb = T; popv += clampf(d * 5.0f, .5f, 3.5f); if (d > .3f && T - tPar > .9) { tPar = T; blink(); } }
  if (d > .05f) lastActivityS = St;

  // despertar con cualquier meneo claro (salvo que la esten arrullando)
  despierta = d > TH_DESPERTAR ? despierta + 1 : 0;
  if (isAsleep() && despierta >= 3 && !(colaN && reacAct == R_MECER && d < .25f)) reacciona(R_DESPERTAR);

  // inversiones de la aceleracion (ida y vuelta de una sacudida)
  for (int k = 0; k < 3; k++) dirS[k] *= .97f;   // direccion del ultimo empujon fuerte (se olvida sola)
  if (d > TH_INVERSION) { if (punto(h, dirS) < -.3f * d * norma(dirS)) { revT[iRev++ % 6] = T; copia(dirS, h); } else if (d > norma(dirS)) copia(dirS, h); }
  int rev = 0; for (int i = 0; i < 6; i++) if (T - revT[i] < 1.0) rev++;

  // caida libre
  caida = (mag < TH_CAIDA && rev < 2 && !sacudiendo) ? caida + 1 : 0;
  if (caida == 12) { reacciona(R_CAIDA); caidaT = T; golpeT = -1; }
  bool cayendo = T - caidaT < 1.0;

  // sacudida: empieza, se sostiene (asustada -> mareada -> enojada) y al parar deja secuelas
  if (!sacudiendo && !cayendo && energia > TH_AGITAR && rev >= 3) {
    sacudiendo = true; mareada = enojada = false; sacIni = T; fuerteT = finT = 0; golpeT = -1; movPend = -1; vaivenes = 0;
    if (!enMano) { enMano = true; manoIni = T; }
    insiste(R_SACUDE, 25); reacciona(R_SACUDE);
  }
  if (sacudiendo) {
    fuerteT = energia > TH_FUERTE ? fuerteT + IMU_DT : 0;
    if (!enojada && fuerteT > .2f) { enojada = reacciona(R_FUERTE); }
    else if (!enojada && !mareada && T - sacIni > .85 && energia > .3f && finT == 0) mareada = reacciona(R_MAREA);
    sostiene(enojada ? R_FUERTE : mareada ? R_MAREA : R_SACUDE);
    finT = (energia < TH_AGITAR_FIN || rev == 0) ? finT + IMU_DT : 0;
    if (finT > .25f) { sacudiendo = false; paseoT = -2; suaveT = 0; iniCadena = -9; reacciona(enojada ? R_FIN_ENOJO : mareada ? R_FIN_MAREO : R_FIN_JUEGO, (float)(T - sacIni)); }
  }

  // golpecitos: pico corto que sobresale del fondo (vale en la mesa y en la mano)
  if (golpeT < 0 && !sacudiendo && !cayendo && d > TH_GOLPE && d > fondo * 4 && fondo < .12f) { golpeT = T; golpeN = 0; golpePicos = 1; golpeBajo = 0; golpePico = d; golpeFondo = fondo; }
  if (golpeT >= 0) {
    golpePico = fmaxf(golpePico, d);
    if (d > fmaxf(.2f, golpePico * .4f)) golpeN++;
    if (d < .12f) golpeBajo++; else { if (golpeBajo >= 7 && d > TH_GOLPE) { golpePicos++; golpeT = T - .08; golpeN = 0; } golpeBajo = 0; }
    if (T - golpeT > .30) {
      bool corto = golpeN <= 10 && d6 < fmaxf(.15f, golpeFondo * 2.5f);
      if (corto) { if (golpePicos >= 2 || T - golpePrevio < .8) { reacciona(R_DOBLE); golpePrevio = -9; } else { reacciona(R_GOLPE); golpePrevio = T; } suaveT = 0; }
      else if (enMano && golpePico > .35f && rev < 3) reacciona(R_UY);   // tiron brusco
      golpeT = -1;
    }
  }
  fondo += (fminf(d, .3f) - fondo) * .033f;

  // mecer: vaivenes lentos alrededor de la posicion media, en cualquier direccion
  float m[3] = {lp[0] - lento[0], lp[1] - lento[1], lp[2] - lento[2]}; float mm = norma(m);
  if (sacudiendo || energia > .3f) vaivenes = 0;
  else if (mm > TH_MECER) {
    float c = punto(m, dirM);
    if (c < -.5f * mm * norma(dirM)) { double dtv = T - vaivenT; vaivenes = (dtv > .35 && dtv < 1.4) ? vaivenes + 1 : 1; vaivenT = T; copia(dirM, m); }
    else if (mm > norma(dirM) || T - vaivenT > 1.6) { copia(dirM, m); if (T - vaivenT > 1.6) { vaivenes = 0; vaivenT = T; } }
  }
  if (T - vaivenT > 1.6) vaivenes = 0;
  bool meciendo = vaivenes >= 2;
  if (vaivenes >= 4) { if (!(colaN && reacAct == R_MECER)) { if (!reacciona(R_MECER)) vaivenes = 3; else vaivenes = 2; } else vaivenes = 2; }
  if (meciendo) sostiene(R_MECER);

  // ruido propio del sensor en esta mesa (se aprende solo)
  ruido = fminf(ruido + .0001f * IMU_DT, fmaxf(nivel, .003f));
  float thQ = clampf(ruido * 1.8f, .011f, .016f), thM = fmaxf(.022f, thQ * 1.6f);

  // la tomaron / la dejaron
  bool enReposo = nivel < thQ && dist3(lp, lento) < .016f;
  calma = enReposo ? calma + IMU_DT : 0;
  if (!enMano) {
    if (calma > .3f) acerca(mesa, lp, .02f);
    bool mueve = golpeT < 0 && !cayendo && (nivel > thM || ang_cos(lp, mesa) < COS_ALZADA);
    movT = mueve ? movT + IMU_DT : fmaxf(0, movT - 2 * IMU_DT);
    if (movT > .35f) {
      enMano = true; manoIni = T; movT = 0; quietoMano = suaveT = paseoT = 0; acomodada = carino = false; copia(ancla, lp); tMover = T;
      if (!sacudiendo && T - dejadaT > 1.0) reacciona(R_TOMADA);
    }
  } else {
    quietoMano = (enReposo && !sacudiendo) ? quietoMano + IMU_DT : fmaxf(0, quietoMano - 3 * IMU_DT);
    if (quietoMano > 1.6f) {
      enMano = false; dejadaT = T; quietoMano = 0; movPend = -1; copia(mesa, lp);
      if (T - manoIni > 3.0 && !cabezaHecha && !(colaN && (reacAct == R_FIN_JUEGO || reacAct == R_FIN_MAREO || reacAct == R_FIN_ENOJO))) reacciona(R_DEJADA, (float)(T - manoIni));
    }
  }

  if (enMano && !sacudiendo && !cayendo) {
    static float tTocar = 0; if (St - tTocar > 20) { tTocar = St; circ.touch(); }
    // empieza a moverse despues de un momento tranquilo
    static float antes = 0;
    if (nivel < .045f) antes += IMU_DT;
    else if (nivel > .065f) { if (antes > .7f && movPend < 0) movPend = T; antes = 0; }
    if (movPend >= 0 && T - movPend > .3) { if (nivel > .05f && golpeT < 0 && !meciendo && !cabezaHecha && T - tMover > 2.5 && reacciona(R_MOVER)) tMover = T; movPend = -1; }
    // la pasean un rato seguido
    paseoT = (nivel > .06f && !meciendo) ? paseoT + IMU_DT : fmaxf(paseoT < 0 ? paseoT : 0, paseoT - .7f * IMU_DT);
    if (paseoT > 2.2f) { if (reacciona(R_PASEO)) { paseoT = -3.5f; tMover = T; } else paseoT = 1.8f; }
    else if (nivel > .06f && !colaN && !meciendo && !cabezaHecha && golpeT < 0 && T - tMover > 3.5 && reacciona(R_MOVER)) tMover = T;
    // la giran o inclinan bastante
    bool gira = energia < .3f && !meciendo && !cabezaHecha && ang_cos(lp, ancla) < COS_GIRO;
    giroT = gira ? giroT + IMU_DT : 0;
    if (giroT > .2f) { if (T - tMover > 1.2 && reacciona(R_GIRO)) tMover = T; copia(ancla, lp); giroT = 0; }
    acerca(ancla, lp, .0035f);
    // quietecita en la mano: se acomoda y luego se enternece
    if (nivel < .05f) suaveT += IMU_DT; else if (nivel > .09f) { suaveT = 0; acomodada = carino = false; }
    if (!acomodada && suaveT > 3.5f && quietoMano < .5f && !colaN) { acomodada = true; reacciona(R_ACOMODA); }
    if (!carino && suaveT > 10.0f && !colaN) { carino = true; reacciona(R_CARINO); }
  }

  // de cabeza respecto a su posicion habitual (que aprende sola, sea cual sea la orientacion de la placa)
  if (!hayRef) { if (nivel < .06f) { refT += IMU_DT; if (refT > .4f) { copia(ref, lp); hayRef = true; refT = 0; } } else refT = 0; }
  else {
    float c = ang_cos(lp, ref);
    bool cab = c < COS_CABEZA && energia < .3f && !sacudiendo && !cayendo;
    cabezaT = cab ? cabezaT + IMU_DT : 0;
    if (cabezaT > .5f && !cabezaHecha) cabezaHecha = reacciona(R_CABEZA);
    if (cabezaHecha) {
      if (c < COS_CABEZA) { if (T - dejadaT > 8 || enMano) sostiene(R_CABEZA); }
      ordinT = c > COS_ENDEREZA ? ordinT + IMU_DT : 0;
      if (ordinT > .3f) { cabezaHecha = false; ordinT = 0; reacciona(R_ENDEREZA); copia(ancla, lp); }
    }
    if (c > .5f && nivel < .05f) acerca(ref, lp, enMano ? .0003f : .002f);
    refT = (!enMano && calma > 1 && c <= .5f) ? refT + IMU_DT : 0;
    if (refT > 120) { copia(ref, lp); cabezaHecha = false; refT = 0; }   // dos minutos apoyada asi: es su nueva posicion normal
  }

  // vida propia: en la mano hace cosas mas seguido; mientras la mueven no se le cruzan
  if (nivel > .05f) { if (nextSpontG - St < 3) nextSpontG = St + 3; }
  else if (curX == X_AWAKE && !busy()) { float tope = enMano ? 7.0f : 13.0f; if (nextSpontG - St > tope) nextSpontG = St + (enMano ? Rr(3.5f, 7) : Rr(5, 11)); }
  prevSpont = nextSpontG;
}

// antes de dibujar cada cuadro: avanza la cadena y coloca los ojos
void vivoFrame() {
  if (busy()) return;
  if (colaN) {
    if (curX != esperada && curX != X_AWAKE) colaN = 0;                 // un boton o el motor cambio la emocion: se respeta
    else if (St >= finPaso) { if (colaI < colaN) ponPaso(); else { colaN = 0; prioAct = 0; } }
  }
  inerciaAplica();
}

void imuPoll(uint32_t now) {
  static bool started = false; static uint32_t tTry = 0, tDato = 0;
  if (!started) { Wire1.setSDA(6); Wire1.setSCL(7); Wire1.begin(); Wire1.setClock(400000); Wire1.setTimeout(5, true); started = true; }
  if (!imuOk) {
    inerciaReset();
    if (tTry && now - tTry < 2000) return;
    tTry = now ? now : 1;
    // 100 Hz XYZ; BDU, +-4 g, alta resolucion; FIFO en modo stream (se vacia antes para reiniciarla)
    imuOk = imuWr(0x20, 0x57) && imuWr(0x23, 0x98) && imuWr(0x24, 0x40) && imuWr(0x2E, 0x00) && imuWr(0x2E, 0x80);
    tDato = now;
    return;
  }
  uint8_t src;
  if (!imuRd(0x2F, &src, 1)) { imuOk = false; return; }
  int n = (src & 0x40) ? 32 : (src & 0x1F);          // 0x40 = FIFO llena
  if (!n) { if (now - tDato > 500) imuOk = false; return; }   // sin datos: reconfigurar
  tDato = now;
  uint8_t b[32 * 6];
  if (!imuRd(0x28, b, n * 6)) { imuOk = false; return; }
  for (int i = 0; i < n; i++) {
    float v[3];
    for (int k = 0; k < 3; k++) v[k] = ((int16_t)(b[6 * i + 2 * k] | (b[6 * i + 2 * k + 1] << 8)) / 16) * 0.00195f;
    static bool par = false; par = !par;                // visor: una de cada dos muestras = 50 Hz
    if (par && Serial && Serial.availableForWrite() > 40) Serial.printf("A %.3f %.3f %.3f\n", v[0], v[1], v[2]);
    if (!busy()) analiza(v);
  }
}
