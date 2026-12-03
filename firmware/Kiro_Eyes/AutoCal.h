// AutoCal.h : autocalibracion del acelerometro de Kiro durante el uso normal. SIN hardware ni Arduino (compila en PC).
// El usuario no calibra nada. A partir de (X,Y,Z en g, dt) estima:
//   1) que eje del chip es la normal de la pantalla (por defecto lo fija el hardware; el cambio automatico es opcional)
//   2) que direccion del plano es "abajo" de la pantalla (hipotesis inicial + aprendizaje de posturas verticales estables)
//   3) ruido de reposo -> bandera enMano con umbral adaptativo
//   4) offsets y ganancias (ajuste regularizado sobre posturas estables distintas)
// Prueba en PC: herramientas/arnes/autocal_test.cpp
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace kauto {

// Eje con signo: eje = a/2 (0=X,1=Y,2=Z), signo = a impar ? -1 : +1
enum Eje : uint8_t { MAS_X = 0, MENOS_X, MAS_Y, MENOS_Y, MAS_Z, MENOS_Z };

struct Config {
  // Hipotesis de montaje (la deduccion del hardware va aqui). Ambos en ejes del CHIP.
  Eje abajo = MENOS_Y;              // direccion del chip que apunta al borde inferior de la pantalla
  Eje normal = MENOS_Z;             // direccion del chip que sale de la pantalla hacia quien la mira
  bool aprenderAbajo = true;
  bool permitirCambiarNormal = false;  // la normal la fija la PCB; ver ejeNormalSugerido()
  bool calibrar = true;             // offsets y ganancias
  // aprendizaje de "abajo" (segundos de postura vertical estable)
  float pesoHipotesis = 10;         // ventaja de la orientacion vigente; bajarlo si la hipotesis es dudosa
  float seg90 = 18;                 // evidencia minima para girar 90 grados
  float seg180 = 35;                // evidencia minima para voltear 180 grados
  int epi90 = 3, epi180 = 4;        // episodios minimos separados
  // enMano
  float ruidoIni = .005f, ruidoMin = .002f, ruidoMax = .0075f;   // g rms (vector) en mesa
  float manoEntra = 2.2f, manoSale = 1.65f;                       // multiplos del piso de ruido
  float manoEntraMin = .0115f, manoSaleMin = .0090f;              // pisos absolutos (g rms)
};

struct Salida {
  // Ejes de pantalla: x derecha, y abajo, z hacia DENTRO de la pantalla.
  float gx, gy, gz;     // gravedad: vector hacia el SUELO, en g (|g| ~ 1). De pie y derecho: (0, 1, 0)
  float ax, ay, az;     // aceleracion lineal del aparato (sin gravedad), en g. La inercia de los ojos va en sentido contrario
  bool enMano;          // temblor/movimiento por encima del ruido de mesa
  bool estable;         // postura quieta desde hace >= 1 s
  bool vertical;        // pantalla mas o menos de pie (dentro de ~48 grados de la vertical)
  float confianza;      // 0..1: cuanta evidencia propia respalda "abajo" (0 = solo hipotesis)
};

static const int ESTADO_BYTES = 64;
static const uint32_t ESTADO_MAGIC = 0x4C43414Bu;   // 'KACL'

class AutoCal {
 public:
  Config cfg;
  Salida s;

  AutoCal() { begin(Config()); }
  explicit AutoCal(const Config& c) { begin(c); }

  void begin(const Config& c) {
    cfg = c;
    nrm = cfg.normal; dwn = cfg.abajo;
    if (dwn / 2 == nrm / 2) dwn = (uint8_t)(((nrm / 2 + 2) % 3) * 2 + 1);   // configuracion invalida: elegir otro eje
    for (int i = 0; i < 6; i++) { vSeg[i] = 0; vEpi[i] = 0; tSeg[i] = 0; tEpi[i] = 0; }
    for (int k = 0; k < 3; k++) { off[k] = priorOff[k] = 0; gan[k] = priorGan[k] = 1; }
    ruido = cfg.ruidoIni; inclin = 0; nPos = 0; sucio = false; cambios = 0;
    reiniciaFiltros();
    s = Salida(); s.gy = 1;
  }

  // Una muestra cruda en g. dt = segundos desde la anterior.
  const Salida& update(float x, float y, float z, float dt) {
    if (!(x == x && y == y && z == z) || fabsf(x) > 20 || fabsf(y) > 20 || fabsf(z) > 20) return s;
    if (!(dt > 0)) return s;
    if (dt > .5f) reiniciaFiltros();       // hueco (sueno, error de bus): no mezclar
    if (dt > .1f) dt = .1f;
    const float raw[3] = {x, y, z};
    float v[3]; for (int k = 0; k < 3; k++) v[k] = (raw[k] - off[k]) * gan[k];
    if (!listo) {
      for (int k = 0; k < 3; k++) { up[k] = media[k] = ref[k] = v[k]; }
      listo = true; var = ruido * ruido;
    }
    const float mag = norma(v);

    // --- residuo de alta frecuencia (temblor / movimiento) ---
    float km = alfa(dt, .12f), d2 = 0;
    for (int k = 0; k < 3; k++) { media[k] += (v[k] - media[k]) * km; float d = v[k] - media[k]; d2 += d * d; }
    float d2c = d2 > .25f ? .25f : d2;
    var += (d2c - var) * alfa(dt, d2c > var ? .30f : .20f);
    tVivo += dt;
    const float rms = sqrtf(var);

    // --- gravedad: rapida si |a| ~ 1 g, lenta si hay aceleracion fuerte ---
    float dev = fabsf(mag - 1);
    float tau = .12f + 2.5f * (dev > .05f ? dev - .05f : 0);
    if (tau > 1.0f) tau = 1.0f;
    float kg = alfa(dt, tau);
    for (int k = 0; k < 3; k++) up[k] += (v[k] - up[k]) * kg;

    actualizaMano(rms, dt);
    actualizaPostura(raw, mag, rms, dt);
    proyecta(v);
    return s;
  }

  // ---- consultas ----
  Eje ejeNormal() const { return (Eje)nrm; }
  Eje ejeAbajo() const { return (Eje)dwn; }
  Eje ejeDerecha() const { float n[3], d[3], r[3]; vec(nrm, n); vec(dwn, d); cruz(n, d, r); return codigo(r); }
  // eje (con signo = cara hacia arriba) donde mas ha descansado plana en la mesa; devuelve la normal vigente si no hay datos
  Eje ejeNormalSugerido() const {
    int best = nrm; float b = tSeg[nrm] + tSeg[nrm ^ 1];
    for (int e = 0; e < 3; e++) { float t = tSeg[2 * e] + tSeg[2 * e + 1]; if (e != nrm / 2 && t > b * 1.5f + 30) { b = t; best = tSeg[2 * e] >= tSeg[2 * e + 1] ? 2 * e : 2 * e + 1; } }
    return (Eje)best;
  }
  float ruidoMesa() const { return ruido; }
  float rmsActual() const { return sqrtf(var); }
  void offsets(float o[3], float g[3]) const { for (int k = 0; k < 3; k++) { o[k] = off[k]; g[k] = gan[k]; } }
  int posturasCalib() const { return nPos; }
  int cambiosOrientacion() const { return cambios; }

  // ---- persistencia (opcional) ----
  bool necesitaGuardar() const { return sucio; }    // cambio de orientacion o de calibracion apreciable
  void marcaGuardado() { sucio = false; }
  void serializa(uint8_t b[ESTADO_BYTES]) const {
    memset(b, 0, ESTADO_BYTES);
    p32(b, ESTADO_MAGIC); b[4] = 1; b[5] = nrm; b[6] = dwn; b[7] = (uint8_t)(int8_t)lrintf(limita(inclin, -1, 1) * 127);
    for (int i = 0; i < 6; i++) {
      p16(b + 8 + 2 * i, (uint16_t)lrintf(limita(vSeg[i], 0, 6000) * 10)); b[20 + i] = vEpi[i];
      p16(b + 26 + 2 * i, (uint16_t)lrintf(limita(tSeg[i], 0, 6000) * 10)); b[38 + i] = tEpi[i];
    }
    for (int k = 0; k < 3; k++) { p16(b + 44 + 2 * k, (uint16_t)(int16_t)lrintf(off[k] * 10000)); p16(b + 50 + 2 * k, (uint16_t)(int16_t)lrintf((gan[k] - 1) * 10000)); }
    p16(b + 56, (uint16_t)lrintf(ruido * 100000));
    b[58] = cfg.normal; b[59] = cfg.abajo;             // hipotesis con la que se aprendio
    p32(b + 60, crc32(b, 60));
  }
  // false = estado ausente, corrupto o aprendido con otra hipotesis (no cambia nada)
  bool restaura(const uint8_t b[ESTADO_BYTES]) {
    if (g32(b) != ESTADO_MAGIC || b[4] != 1 || g32(b + 60) != crc32(b, 60)) return false;
    if (b[5] > 5 || b[6] > 5 || b[5] / 2 == b[6] / 2 || b[58] != cfg.normal || b[59] != cfg.abajo) return false;
    float o[3], g[3];
    for (int k = 0; k < 3; k++) {
      o[k] = (int16_t)g16(b + 44 + 2 * k) / 10000.0f; g[k] = 1 + (int16_t)g16(b + 50 + 2 * k) / 10000.0f;
      if (fabsf(o[k]) > .15f || fabsf(g[k] - 1) > .12f) return false;
    }
    nrm = b[5]; dwn = b[6]; inclin = (int8_t)b[7] / 127.0f;
    for (int i = 0; i < 6; i++) { vSeg[i] = g16(b + 8 + 2 * i) / 10.0f; vEpi[i] = b[20 + i]; tSeg[i] = g16(b + 26 + 2 * i) / 10.0f; tEpi[i] = b[38 + i]; }
    for (int k = 0; k < 3; k++) { off[k] = priorOff[k] = o[k]; gan[k] = priorGan[k] = g[k]; }
    ruido = limita(g16(b + 56) / 100000.0f, cfg.ruidoMin, cfg.ruidoMax);
    nPos = 0; sucio = false; reiniciaFiltros();
    return true;
  }

 private:
  static const int NPOS = 12;
  uint8_t nrm, dwn, vEpi[6], tEpi[6];
  float vSeg[6], tSeg[6];            // evidencia: vertical por direccion "abajo"; plana en mesa por cara arriba
  float off[3], gan[3], priorOff[3], priorGan[3], pos[NPOS][3];
  int nPos, cambios;
  float up[3], media[3], ref[3], suma[3];
  float var, ruido, inclin;          // inclin: tendencia de las posturas en mano a mirar hacia arriba (+) o abajo (-)
  float tVivo, tMano, tCalma, tPost, tUltEpi, reloj, sigEpi;
  int nSuma;
  bool listo, mano, sucio, epiContado, posGuardada;

  void reiniciaFiltros() {
    listo = false; mano = false; tVivo = tMano = tCalma = tPost = reloj = 0; tUltEpi = -100; var = 0;
    nuevaPostura();
  }
  void nuevaPostura() { tPost = 0; nSuma = 0; suma[0] = suma[1] = suma[2] = 0; epiContado = posGuardada = false; sigEpi = 1.5f; }

  void actualizaMano(float rms, float dt) {
    if (tVivo < .4f) return;
    float entra = ruido * cfg.manoEntra, sale = ruido * cfg.manoSale;
    if (entra < cfg.manoEntraMin) entra = cfg.manoEntraMin;
    if (sale < cfg.manoSaleMin) sale = cfg.manoSaleMin;
    if (!mano) {
      tMano = rms > entra ? tMano + dt : 0;
      if (tMano > .35f) { mano = true; tCalma = 0; }
    } else {
      tCalma = rms < sale ? tCalma + dt : 0;
      if (tCalma > 1.2f) { mano = false; tMano = 0; }
    }
    // piso de ruido: baja pronto, sube muy despacio y solo con senales de nivel "mesa"
    if (rms < ruido) ruido += (rms - ruido) * alfa(dt, 6.0f);
    else if (!mano && rms < sale) ruido += (rms - ruido) * alfa(dt, 40.0f);
    ruido = limita(ruido, cfg.ruidoMin, cfg.ruidoMax);
  }

  void actualizaPostura(const float* raw, float mag, float rms, float dt) {
    reloj += dt;
    float m = norma(up);
    bool quieta = fabsf(mag - 1) < .14f && rms < .06f && m > .85f && m < 1.15f;
    if (!quieta || coseno(up, ref) < .978f /* 12 grados */) { nuevaPostura(); for (int k = 0; k < 3; k++) ref[k] = up[k]; return; }
    tPost += dt;
    if (tPost < .5f) return;                           // dejar asentar
    if (nSuma < 4000) { for (int k = 0; k < 3; k++) suma[k] += raw[k]; nSuma++; }
    if (tPost < 1.0f) return;

    float u[3] = {up[0] / m, up[1] / m, up[2] / m};
    float n[3]; vec(nrm, n);
    float un = punto(u, n);

    if (cfg.calibrar && !posGuardada && tPost >= 1.8f && nSuma > 20) { posGuardada = true; guardaPostura(); }

    // mesa, plana: alimenta la estimacion de la normal
    if (!mano && tPost < 60) {
      for (int c = 0; c < 6; c++) {
        float e[3]; vec(c, e);
        if (punto(u, e) > .90f) {
          tSeg[c] += dt; if (tPost >= 3 && tPost - dt < 3 && tEpi[c] < 250) tEpi[c]++;
          recorta(tSeg, tEpi, 600);
        }
      }
      revisaNormal();
    }

    // vertical: alimenta "abajo"
    if (!cfg.aprenderAbajo || fabsf(un) > .75f) return;
    float plano = sqrtf(1 - un * un);
    int cand = -1;
    for (int c = 0; c < 6; c++) {
      if (c / 2 == nrm / 2) continue;
      float e[3]; vec(c, e);
      if (-punto(u, e) / plano > .82f /* 35 grados */) cand = c;    // abajo = opuesto a lo que lee el acelerometro
    }
    if (cand < 0) return;                              // diagonal: ambigua, no cuenta
    float peso;
    if (mano) { peso = 1; inclin += ((un > 0 ? 1.0f : -1.0f) - inclin) * alfa(dt, 60); }
    else peso = tPost < 4 ? .5f : 0;                   // apoyada de pie: cuenta poco y una sola vez
    if (peso <= 0) return;
    vSeg[cand] += peso * dt;
    if (tPost >= sigEpi) {                             // episodio nuevo (o cada 12 s sostenidos en la mano)
      sigEpi = tPost + (mano ? 12.0f : 1e9f);
      if (reloj - tUltEpi >= 5) { tUltEpi = reloj; if (vEpi[cand] < 250) vEpi[cand]++; }
    }
    recorta(vSeg, vEpi, 300);
    revisaAbajo();
  }

  void revisaAbajo() {
    int best = -1;
    for (int c = 0; c < 6; c++) if (c / 2 != nrm / 2 && c != dwn && (best < 0 || vSeg[c] > vSeg[best])) best = c;
    if (best < 0) return;
    bool opuesto = best == (dwn ^ 1);
    if (vSeg[best] >= (opuesto ? cfg.seg180 : cfg.seg90) && vEpi[best] >= (opuesto ? cfg.epi180 : cfg.epi90) &&
        vSeg[best] > 2 * vSeg[dwn] + cfg.pesoHipotesis) {
      dwn = (uint8_t)best; cambios++; sucio = true;
    }
    // primera confirmacion de la orientacion vigente: vale la pena guardarla
    else if (vSeg[dwn] > 30 && vSeg[dwn] - .1f <= 30) sucio = true;
  }

  void revisaNormal() {
    if (!cfg.permitirCambiarNormal) return;
    int e0 = nrm / 2; float actual = tSeg[2 * e0] + tSeg[2 * e0 + 1];
    for (int c = 0; c < 6; c++) {
      if (c / 2 == e0) continue;
      if (tSeg[c] >= 180 && tEpi[c] >= 4 && actual < .1f * tSeg[c]) {
        nrm = (uint8_t)c;
        if (dwn / 2 == nrm / 2) dwn = (uint8_t)(e0 * 2 + 1);
        for (int i = 0; i < 6; i++) { vSeg[i] = 0; vEpi[i] = 0; }
        cambios++; sucio = true; return;
      }
    }
    // signo de la normal: dos pruebas independientes (descansa "boca abajo" y en la mano mira hacia el suelo)
    int op = nrm ^ 1;
    if (tSeg[op] >= 180 && tEpi[op] >= 4 && tSeg[nrm] < .1f * tSeg[op] && inclin < -.5f) { nrm = (uint8_t)op; inclin = -inclin; cambios++; sucio = true; }
  }

  // ---- offsets / ganancias ----
  void guardaPostura() {
    float p[3] = {suma[0] / nSuma, suma[1] / nSuma, suma[2] / nSuma};
    float m = norma(p); if (m < .85f || m > 1.15f) return;
    int cerca = -1; float cmax = -2;
    for (int i = 0; i < nPos; i++) { float c = coseno(p, pos[i]); if (c > cmax) { cmax = c; cerca = i; } }
    int i;
    if (cerca >= 0 && cmax > .906f /* 25 grados */) i = cerca;       // misma orientacion: se refresca
    else if (nPos < NPOS) i = nPos++;
    else i = cerca;
    for (int k = 0; k < 3; k++) pos[i][k] = p[k];
    if (nPos >= 4) ajusta();
  }

  // Gauss-Newton sobre |G(a - o)| = 1 con regularizacion: lo que las posturas no determinan se queda en el valor previo.
  void ajusta() {
    const float sm = .008f, so = .04f, sg = .02f;
    float o[3], g[3]; for (int k = 0; k < 3; k++) { o[k] = priorOff[k]; g[k] = priorGan[k]; }
    for (int it = 0; it < 6; it++) {
      float A[6][7]; memset(A, 0, sizeof A);
      for (int i = 0; i < nPos; i++) {
        float w[3]; for (int k = 0; k < 3; k++) w[k] = (pos[i][k] - o[k]) * g[k];
        float m = norma(w); if (m < .1f) continue;
        float J[6]; for (int k = 0; k < 3; k++) { J[k] = -w[k] * g[k] / m / sm; J[3 + k] = w[k] * (pos[i][k] - o[k]) / m / sm; }
        float r = (m - 1) / sm;
        for (int a = 0; a < 6; a++) { for (int b = 0; b < 6; b++) A[a][b] += J[a] * J[b]; A[a][6] -= J[a] * r; }
      }
      for (int k = 0; k < 3; k++) {
        A[k][k] += 1 / (so * so); A[k][6] -= (o[k] - priorOff[k]) / (so * so);
        A[3 + k][3 + k] += 1 / (sg * sg); A[3 + k][6] -= (g[k] - priorGan[k]) / (sg * sg);
      }
      if (!resuelve(A)) return;
      for (int k = 0; k < 3; k++) { o[k] += A[k][6]; g[k] += A[3 + k][6]; }
    }
    float e2 = 0;
    for (int i = 0; i < nPos; i++) { float w[3]; for (int k = 0; k < 3; k++) w[k] = (pos[i][k] - o[k]) * g[k]; float r = norma(w) - 1; e2 += r * r; }
    if (!(sqrtf(e2 / nPos) < .018f)) return;           // posturas incoherentes (vehiculo, golpe): descartar
    for (int k = 0; k < 3; k++) if (!(fabsf(o[k]) < .15f) || !(fabsf(g[k] - 1) < .12f)) return;
    for (int k = 0; k < 3; k++) { if (fabsf(o[k] - off[k]) > .012f || fabsf(g[k] - gan[k]) > .012f) sucio = true; off[k] = o[k]; gan[k] = g[k]; }
  }
  static bool resuelve(float A[6][7]) {
    for (int c = 0; c < 6; c++) {
      int p = c; for (int f = c + 1; f < 6; f++) if (fabsf(A[f][c]) > fabsf(A[p][c])) p = f;
      if (fabsf(A[p][c]) < 1e-6f) return false;
      if (p != c) for (int j = 0; j < 7; j++) { float t = A[c][j]; A[c][j] = A[p][j]; A[p][j] = t; }
      for (int f = 0; f < 6; f++) { if (f == c) continue; float q = A[f][c] / A[c][c]; for (int j = c; j < 7; j++) A[f][j] -= q * A[c][j]; }
    }
    for (int c = 0; c < 6; c++) A[c][6] /= A[c][c];
    return true;
  }

  void proyecta(const float* v) {
    float n[3], d[3], r[3]; vec(nrm, n); vec(dwn, d); cruz(n, d, r);
    float g[3] = {-up[0], -up[1], -up[2]};
    float a[3] = {v[0] - up[0], v[1] - up[1], v[2] - up[2]};
    s.gx = punto(g, r); s.gy = punto(g, d); s.gz = -punto(g, n);
    s.ax = punto(a, r); s.ay = punto(a, d); s.az = -punto(a, n);
    float m = norma(up);
    s.vertical = m > .5f && fabsf(punto(up, n)) / m < .75f;
    s.enMano = mano; s.estable = tPost >= 1.0f;
    float otros = 0; for (int c = 0; c < 6; c++) if (c != dwn && c / 2 != nrm / 2) otros += vSeg[c];
    s.confianza = (vSeg[dwn] / (vSeg[dwn] + otros + 1e-3f)) * limita(vSeg[dwn] / 30, 0, 1);
  }

  // si la suma pasa del tope se escala todo: la evidencia vieja pesa cada vez menos y siempre se puede reaprender
  static void recorta(float* seg, uint8_t* epi, float tope) {
    float t = 0; for (int i = 0; i < 6; i++) t += seg[i];
    if (t <= tope) return;
    for (int i = 0; i < 6; i++) { seg[i] *= .75f; epi[i] = (uint8_t)((epi[i] * 3 + 2) / 4); }
  }
  static float alfa(float dt, float tau) { return dt / (tau + dt); }
  static float limita(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
  static float punto(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
  static float norma(const float* a) { return sqrtf(punto(a, a)); }
  static float coseno(const float* a, const float* b) { float n = norma(a) * norma(b); return n > 1e-6f ? punto(a, b) / n : 1; }
  static void vec(int c, float* v) { v[0] = v[1] = v[2] = 0; v[c / 2] = (c & 1) ? -1.0f : 1.0f; }
  static void cruz(const float* a, const float* b, float* r) { r[0] = a[1] * b[2] - a[2] * b[1]; r[1] = a[2] * b[0] - a[0] * b[2]; r[2] = a[0] * b[1] - a[1] * b[0]; }
  static Eje codigo(const float* v) { for (int k = 0; k < 3; k++) if (fabsf(v[k]) > .5f) return (Eje)(2 * k + (v[k] < 0)); return MAS_X; }
  static void p16(uint8_t* b, uint16_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
  static void p32(uint8_t* b, uint32_t v) { p16(b, (uint16_t)v); p16(b + 2, (uint16_t)(v >> 16)); }
  static uint16_t g16(const uint8_t* b) { return (uint16_t)(b[0] | (b[1] << 8)); }
  static uint32_t g32(const uint8_t* b) { return (uint32_t)g16(b) | ((uint32_t)g16(b + 2) << 16); }
  static uint32_t crc32(const uint8_t* d, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
  }
};

}  // namespace kauto
