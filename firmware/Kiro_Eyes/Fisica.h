// Fisica.h - ojos como dos cuerpos sueltos dentro de la pantalla redonda (240x240).
// Autocontenido: solo <math.h>, sin Arduino. Probado en PC con herramientas/arnes/fisica_test.cpp
//
// ENTRADA (ax, ay) en g, en ejes de PANTALLA (x = derecha, y = abajo): "gravedad aparente",
// es decir hacia donde caeria una canica suelta dentro de la pantalla = gravedad - aceleracion del aparato.
//   = el negativo de lo que lee el acelerometro, ya girado a ejes de pantalla.
//   parado y quieto: (0, +1)   acostado boca arriba: (0, 0)   lado derecho abajo: (+1, 0)
//   de cabeza: (0, -1)         tiron brusco del aparato a la derecha: ax negativo
//
// SALIDA por ojo (0 = izquierdo, 1 = derecho), en pixeles de pantalla:
//   dx, dy       desplazamiento del centro del ojo respecto a su sitio normal
//   px, py       desplazamiento extra de la pupila dentro del ojo
//   m00,m01,m11  matriz simetrica de deformacion (aplastado al chocar + estirado por velocidad)
// y golpe (0..1): choque mas fuerte desde la ultima vez que se leyo (usar fisGolpe()).
#pragma once
#include <math.h>

// ---------------- ajustes ----------------
const float FIS_CX = 120, FIS_CY = 120, FIS_R = 120;   // pantalla redonda
const float FIS_OJOS_Y = 134;      // altura de reposo de los ojos (igual que renderStudio)
const float FIS_FUERA = .22f;      // fraccion del radio del ojo que puede salirse del circulo (se recorta)
const float FIS_CAIDA = 56;        // px de deslizamiento por 1 g inclinado
const float FIS_APENAS = 5;        // px que cuelgan parado normal
const float FIS_ANG_PLENO = .70f;  // rad (40 grados) de giro a partir de los cuales la caida vertical es completa
const float FIS_W = 12.0f;         // rad/s del resorte de cada ojo (mas = mas nervioso)
const float FIS_Z = .34f;          // amortiguacion (menos = mas rebote)
const float FIS_TEMBLOR = 3200;    // px/s2 por g de aceleracion rapida (vida en la mano)
const float FIS_UMBRAL = .45f;     // g de golpe de aceleracion que DISPARA los ojos
const float FIS_DISPARO0 = 780, FIS_DISPARO1 = 520;    // px/s: minimo + extra segun fuerza
const float FIS_SUBIDA = .75f;     // extra de velocidad al salir hacia arriba (el borde de arriba queda mas lejos)
const float FIS_ESPERA = .14f;     // s entre disparos
const float FIS_VMAX = 1600;       // px/s
const float FIS_REBOTE = .58f;     // restitucion contra el borde
const float FIS_MARGEN = 12;        // px minimos de negro entre los dos ojos
const float FIS_H = 1.0f / 240;    // subpaso de integracion

struct FisOjo {
  float dx, dy, px, py, m00, m01, m11;
  float vx, vy;                 // velocidad del ojo (px/s)
  float pvx, pvy;               // velocidad de la pupila
  float q, qv, nx, ny;          // aplastado y su normal
  float rx, ry, bx, by, masa;   // semiejes visibles, sitio de reposo, masa
};

struct Fisica {
  FisOjo o[2];
  float gx, gy;                 // gravedad filtrada
  float ux, uy;                 // ultima entrada valida
  float espera, golpe;
  bool lista, primera;
};

static inline float fisClamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

// forma actual de los ojos. mitadGap = cr.gap/2; rx, ry = semiejes en pantalla de cada ojo (ojo abierto)
static inline void fisForma(Fisica& F, float mitadGap, float rx0, float ry0, float rx1, float ry1) {
  mitadGap = fisClamp(mitadGap, 40, 75);
  for (int i = 0; i < 2; i++) {
    FisOjo& o = F.o[i];
    o.rx = fisClamp(i ? rx1 : rx0, 12, 62); o.ry = fisClamp(i ? ry1 : ry0, 12, 66);
    o.bx = FIS_CX + (i ? mitadGap : -mitadGap); o.by = FIS_OJOS_Y;
  }
}

static inline void fisInit(Fisica& F) {
  for (int i = 0; i < 2; i++) {
    FisOjo& o = F.o[i];
    o.dx = o.dy = o.px = o.py = o.vx = o.vy = o.pvx = o.pvy = o.q = o.qv = 0; o.nx = 0; o.ny = 1;
    o.m00 = o.m11 = 1; o.m01 = 0; o.masa = i ? 1.22f : 1.0f;
  }
  F.gx = 0; F.gy = 1; F.ux = 0; F.uy = 1; F.espera = F.golpe = 0; F.lista = true; F.primera = true;
  fisForma(F, 58, 43, 49, 43, 49);
}

// distancia maxima del centro del ojo al centro de la pantalla en la direccion (nx, ny)
static inline float fisDmax(const FisOjo& o, float nx, float ny) {
  float re = 1.0f / sqrtf(nx * nx / (o.rx * o.rx) + ny * ny / (o.ry * o.ry) + 1e-12f);
  return FIS_R - re * (1.0f - FIS_FUERA);
}

static inline float fisAncho(const FisOjo& o) {   // semiancho ya deformado
  float a = o.m00 * o.rx, b = o.m01 * o.ry; return sqrtf(a * a + b * b);
}
// separacion horizontal minima entre centros (nunca se enciman ni se cruzan)
static inline float fisSepMin(const Fisica& F) { return fisAncho(F.o[0]) + fisAncho(F.o[1]) + FIS_MARGEN; }

static inline void fisImpacto(Fisica& F, FisOjo& o, float v, float nx, float ny) {
  if (v < 70) return;
  o.nx = nx; o.ny = ny; o.qv += fisClamp(v * .0135f, 0, 10.0f);
  float g = fisClamp((v - 120) / 600.0f, 0, 1); if (g > F.golpe) F.golpe = g;
}

static inline void fisMatriz(FisOjo& o) {
  float cn = 1.0f - o.q, ct = 1.0f + .55f * o.q;                       // normal comprimida, tangente ensanchada
  float tx = -o.ny, ty = o.nx;
  float m00 = cn * o.nx * o.nx + ct * tx * tx, m01 = cn * o.nx * o.ny + ct * tx * ty, m11 = cn * o.ny * o.ny + ct * ty * ty;
  float sp = sqrtf(o.vx * o.vx + o.vy * o.vy);
  if (sp > 90) {                                                       // estirado en la direccion del vuelo
    float s = fisClamp((sp - 90) * .00022f, 0, .16f) * fisClamp(1.0f - fabsf(o.q) * 5.0f, 0, 1), ex = o.vx / sp, ey = o.vy / sp, a = s, b = -s * .55f;
    m00 += a * ex * ex + b * ey * ey; m01 += (a - b) * ex * ey; m11 += a * ey * ey + b * ex * ex;
  }
  o.m00 = m00; o.m01 = m01; o.m11 = m11;
}

// bordes: circulo para cada ojo y separacion horizontal entre ellos. impactos = false solo recoloca
static inline void fisChoques(Fisica& F, bool impactos) {
  float need = fisSepMin(F);
  for (int i = 0; i < 2; i++) {
    FisOjo& o = F.o[i];
    float x = o.bx + o.dx - FIS_CX, y = o.by + o.dy - FIS_CY;
    // tope vertical: a esa altura siempre queda cuerda suficiente para los dos ojos lado a lado
    float dm = fisDmax(o, 0, 1), half = need * .5f + 1, ycap = dm > half ? sqrtf(dm * dm - half * half) : 0;
    ycap = fisClamp(ycap, fabsf(o.by - FIS_CY), FIS_R);
    if (fabsf(y) > ycap) {
      float s = y > 0 ? 1.0f : -1.0f; y = s * ycap;
      if (o.vy * s > 0) { if (impactos) fisImpacto(F, o, o.vy * s, 0, 1); o.vy = o.vy * s > 70 ? -o.vy * FIS_REBOTE : 0; }
    }
    float d = sqrtf(x * x + y * y);
    if (d > 1e-3f) {
      float nx = x / d, ny = y / d, lim = fisDmax(o, nx, ny);
      if (d > lim) {
        x = nx * lim; y = ny * lim;
        float vn = o.vx * nx + o.vy * ny;
        if (vn > 0) {
          if (impactos) fisImpacto(F, o, vn, nx, ny);
          float k = vn > 70 ? 1.0f + FIS_REBOTE : 1.0f;
          o.vx -= k * vn * nx; o.vy -= k * vn * ny;
        }
      }
    }
    o.dx = x + FIS_CX - o.bx; o.dy = y + FIS_CY - o.by;
  }
  FisOjo &a = F.o[0], &b = F.o[1];
  float x0 = a.bx + a.dx - FIS_CX, x1 = b.bx + b.dx - FIS_CX, y0 = a.by + a.dy - FIS_CY, y1 = b.by + b.dy - FIS_CY;
  if (x1 - x0 >= need) return;
  float falta = need - (x1 - x0), wa = b.masa / (a.masa + b.masa);
  x0 -= falta * wa; x1 += falta * (1 - wa);
  float d0 = fisDmax(a, 1, 0), d1 = fisDmax(b, 1, 0);
  for (int k = 0; k < 2; k++) {   // semicuerda disponible a la altura de cada ojo
    float& d = k ? d1 : d0; const FisOjo& o = F.o[k]; float y = k ? y1 : y0;
    for (int it = 0; it < 3; it++) { float x = sqrtf(fmaxf(0.0f, d * d - y * y)), n = sqrtf(x * x + y * y) + 1e-6f; d = fisDmax(o, x / n, y / n); }
    d = sqrtf(fmaxf(0.0f, d * d - y * y));
  }
  if (x0 < -d0) { x0 = -d0; if (x1 < x0 + need) x1 = x0 + need; }
  if (x1 > d1) { x1 = d1; if (x0 > x1 - need) x0 = x1 - need; }
  a.dx = x0 + FIS_CX - a.bx; b.dx = x1 + FIS_CX - b.bx;
  float rel = a.vx - b.vx;       // > 0: se estan acercando
  if (rel > 0) {
    float j = (rel > 70 ? 1.0f + .5f : 1.0f) * rel;
    a.vx -= j * wa; b.vx += j * (1 - wa);
    if (impactos) { fisImpacto(F, a, rel * .7f, 1, 0); fisImpacto(F, b, rel * .7f, 1, 0); }
  }
}

// avanza la simulacion. ax, ay: gravedad aparente en g (ver cabecera). dt en s (se limita a 0.1).
// activa = false: los ojos regresan a su sitio (dormida, nacimiento, sin sensor).
static inline void fisPaso(Fisica& F, float ax, float ay, float dt, bool activa = true) {
  if (!F.lista) fisInit(F);
  if (!(dt > 0)) return;
  if (dt > .1f) dt = .1f;
  if (!activa) { ax = 0; ay = 0; F.primera = true; F.gx = F.gy = 0; }
  if (!isfinite(ax) || !isfinite(ay)) { ax = F.ux; ay = F.uy; }
  ax = fisClamp(ax, -4, 4); ay = fisClamp(ay, -4, 4); F.ux = ax; F.uy = ay;
  if (F.primera && activa) { F.gx = ax; F.gy = ay; F.primera = false; }

  // separa gravedad (lenta) de sacudida (rapida)
  float hx = ax - F.gx, hy = ay - F.gy, hm = sqrtf(hx * hx + hy * hy);
  float k = 1.0f - expf(-dt / (hm > .5f ? .35f : .10f));
  F.gx += hx * k; F.gy += hy * k;
  if (!activa) hx = hy = hm = 0;

  // objetivo por inclinacion
  float gx = F.gx, gy = F.gy, gm = sqrtf(gx * gx + gy * gy);
  if (gm > 1.1f) { gx *= 1.1f / gm; gy *= 1.1f / gm; gm = 1.1f; }
  float w = gm > .02f ? fisClamp(fabsf(atan2f(gx, gy)) / FIS_ANG_PLENO, 0, 1) : 0; w = w * w * (3 - 2 * w);
  float tx = gx * FIS_CAIDA, ty = gy * (FIS_APENAS + (FIS_CAIDA - FIS_APENAS) * w);

  // disparo por golpe de aceleracion
  F.espera -= dt;
  if (hm > FIS_UMBRAL && F.espera <= 0) {
    float v = FIS_DISPARO0 + FIS_DISPARO1 * fisClamp((hm - FIS_UMBRAL) / 1.0f, 0, 1), ex = hx / hm, ey = hy / hm;
    v *= 1.0f + FIS_SUBIDA * fisClamp(-ey, 0, 1);
    for (int i = 0; i < 2; i++) {
      FisOjo& o = F.o[i]; float s = v / sqrtf(o.masa), giro = (i ? .10f : -.10f);   // cada ojo sale con un angulo algo distinto
      o.vx = o.vx * .25f + (ex - ey * giro) * s; o.vy = o.vy * .25f + (ey + ex * giro) * s;
    }
    F.espera = FIS_ESPERA;
  }

  int n = (int)ceilf(dt / FIS_H); if (n < 1) n = 1; float h = dt / n;
  for (int s = 0; s < n; s++) {
    float v0x[2], v0y[2];
    for (int i = 0; i < 2; i++) {
      FisOjo& o = F.o[i]; v0x[i] = o.vx; v0y[i] = o.vy;
      float wn = FIS_W / sqrtf(o.masa), c = 2 * FIS_Z * wn;
      float fx = hx * FIS_TEMBLOR, fy = hy * FIS_TEMBLOR;
      if (F.espera > 0) { if (fx * o.vx < 0) fx = 0; if (fy * o.vy < 0) fy = 0; }   // recien disparado: el frenazo no lo cancela
      o.vx += ((tx - o.dx) * wn * wn - o.vx * c + fx / o.masa) * h;
      o.vy += ((ty - o.dy) * wn * wn - o.vy * c + fy / o.masa) * h;
      float sp = sqrtf(o.vx * o.vx + o.vy * o.vy); if (sp > FIS_VMAX) { o.vx *= FIS_VMAX / sp; o.vy *= FIS_VMAX / sp; }
      o.dx += o.vx * h; o.dy += o.vy * h;
    }
    for (int i = 0; i < 2; i++) fisMatriz(F.o[i]);
    fisChoques(F, true);
    for (int i = 0; i < 2; i++) {
      FisOjo& o = F.o[i];
      // aplastado: resorte rapido y rebotón
      o.qv += (-o.q * 30.0f * 30.0f - o.qv * 2 * .24f * 30.0f) * h; o.q += o.qv * h;
      if (o.q > .30f) { o.q = .30f; if (o.qv > 0) o.qv = 0; }
      if (o.q < -.14f) { o.q = -.14f; if (o.qv < 0) o.qv = 0; }
      // pupila: masa suelta; siente la gravedad y los frenazos del ojo, choca contra el borde interior
      float lx = o.rx * .40f, ly = o.ry * .28f;
      float ptx = gx * lx * 1.15f, pty = gy * ly * (.18f + .82f * w) * 1.15f;
      float wp = i ? 14.0f : 16.0f, cp = 2 * .24f * wp;
      o.pvx += -(o.vx - v0x[i]) * .55f + ((ptx - o.px) * wp * wp - o.pvx * cp) * h;
      o.pvy += -(o.vy - v0y[i]) * .55f + ((pty - o.py) * wp * wp - o.pvy * cp) * h;
      float sp = sqrtf(o.pvx * o.pvx + o.pvy * o.pvy); if (sp > 700) { o.pvx *= 700 / sp; o.pvy *= 700 / sp; }
      o.px += o.pvx * h; o.py += o.pvy * h;
      float ex = o.px / lx, ey = o.py / ly, e = sqrtf(ex * ex + ey * ey);
      if (e > 1) {
        o.px /= e; o.py /= e;
        float nx = o.px / (lx * lx), ny = o.py / (ly * ly), nn = sqrtf(nx * nx + ny * ny) + 1e-9f; nx /= nn; ny /= nn;
        float vn = o.pvx * nx + o.pvy * ny;
        if (vn > 0) { float r = vn > 40 ? 1.55f : 1.0f; o.pvx -= r * vn * nx; o.pvy -= r * vn * ny; }
      }
    }
  }
  for (int i = 0; i < 2; i++) fisMatriz(F.o[i]);
  fisChoques(F, false);   // deja la salida final dentro de limites
}

// devuelve y borra el golpe acumulado (0..1): usar para el rebote de escala (popv)
static inline float fisGolpe(Fisica& F) { float g = F.golpe; F.golpe = 0; return g; }
