// Simulador en PC del "modo vivo": compila el MISMO EyesCore.h + Accel.h del firmware y les da
// secuencias de acelerometro sinteticas (ver herramientas/arnes/movimiento_sim.py, que compila, corre y hace los PNG).
// Bucle igual al de Kiro_Eyes.ino: vivoFrame() -> coreFrame() -> imuPoll(), a 60 fps.
// uso: movimiento_sim <escenario> <carpeta_salida> [semilla] [fase_ms]     |     movimiento_sim lista
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../../firmware/Kiro_Eyes/EyesCore.h"
#include "../../firmware/Kiro_Eyes/Accel.h"

static uint16_t buf[240 * 240];

// ---------- movimiento sintetico ----------
// Todo se genera en ejes de PANTALLA (derecha, abajo, hacia quien mira) y se pasa a ejes del chip con el montaje
// de Accel.h/AutoCal: abajo = +X, derecha = -Y, normal = -Z. El acelerometro lee a - g (el eje que apunta arriba lee +1):
// de pie X=-1, pantalla al techo Z=-1.
static double tSim = 0;
static const float T0 = 5.0f;   // inicio del estimulo
static std::string esc;
static uint32_t nz = 99;
static float ruido(float a) { nz = nz * 1664525u + 1013904223u; return (((nz >> 8) & 0xFFFF) / 65535.0f * 2 - 1) * a; }
static float sm(float a, float b, float x) { float k = (x - a) / (b - a); k = k < 0 ? 0 : (k > 1 ? 1 : k); return k * k * (3 - 2 * k); }
static float gAmp = 0, gAncho = 0, fase = 0, TW = T0;

struct Esc { const char* n; float dur; const char* desc; };
static const Esc ESC[] = {
  {"reposo", 30, "de pie quieta"}, {"mesa", 30, "acostada, pantalla al techo (Z=-1)"}, {"mesa_abajo", 18, "de pie y luego pantalla hacia abajo"},
  {"pie_X_mas", 14, "lectura X=+1 quieta (lo que seria 'de pie' con el signo contrario)"},
  {"tomar", 20, "tomarla y sostenerla"}, {"dejar", 24, "en la mano 7 s y dejarla"},
  {"der45", 18, "ladear a la derecha 45"}, {"izq45", 18, "izquierda 45"}, {"der90", 18, "derecha 90"}, {"izq90", 18, "izquierda 90"},
  {"acostar", 18, "de pie -> pantalla al techo y volver"}, {"cabeza", 22, "de cabeza 8 s y volver"},
  {"sacudida_h", 18, "agitar horizontal 2 s 0.9 g"}, {"sacudida_v", 18, "agitar vertical 2 s 0.9 g"}, {"sacudida_brusca", 20, "2.5-3.8 g 2.5 s"},
  {"sacudidas_x4", 40, "cuatro agitadas cada 7 s"}, {"golpecito", 14, "golpecito 1.2 g 40 ms (contra la pantalla)"}, {"golpecitos_x5", 36, "cinco golpecitos 1.4 g 50 ms"},
  {"mecer", 20, "mecer +-18 grados 1 Hz"}, {"caida", 16, "caida libre + impacto"}, {"dormida_tomar", 720, "se duerme y la toman"},
};

static void lectura(float rollDeg, float pitchDeg, float ar, float ad, float an, float* v) {   // pitch>0: la pantalla se va al techo
  float f = rollDeg * .0174533f, th = pitchDeg * .0174533f;
  float gr = sinf(f) * cosf(th), gd = cosf(f) * cosf(th), gn = -sinf(th);
  float rr = ar - gr, rd = ad - gd, rn = an - gn;
  v[0] = rd; v[1] = -rr; v[2] = -rn;
}
static void mano(float t, float k, float* roll, float* pitch, float* ar, float* ad, float* an) {
  *roll += k * (12 * sinf(TAU * .33f * t) + 6 * sinf(TAU * .81f * t)); *pitch += k * (22 + 8 * sinf(TAU * .47f * t + 1));
  float a = .025f * k; *ar += a * sinf(TAU * 8.7f * t) + ruido(a); *ad += a * sinf(TAU * 7.3f * t + 1) + ruido(a); *an += a * sinf(TAU * 9.9f * t + 2) + ruido(a);
}
static void muestra(float t, float* v) {
  float roll = 0, pitch = 0, ar = 0, ad = 0, an = 0; const std::string& e = esc;
  float k = sm(T0, T0 + .8f, t) * (1 - sm(T0 + 8.8f, T0 + 9.6f, t));
  if (e == "mesa") pitch = 90;
  else if (e == "mesa_abajo") pitch = -90 * k;
  else if (e == "tomar") { if (t > T0) { mano(t, sm(T0, T0 + .6f, t), &roll, &pitch, &ar, &ad, &an); if (t < T0 + .5f) ad -= .25f * sinf((t - T0) * TAU * 2); } }
  else if (e == "dejar") { if (t > T0 && t < T0 + 7.8f) mano(t, sm(T0, T0 + .6f, t) * (1 - sm(T0 + 7, T0 + 7.8f, t)), &roll, &pitch, &ar, &ad, &an); if (t > T0 + 7.75f && t < T0 + 7.78f) ad -= .35f; }
  else if (e == "der45") roll = 45 * k; else if (e == "izq45") roll = -45 * k; else if (e == "der90") roll = 90 * k; else if (e == "izq90") roll = -90 * k;
  else if (e == "acostar") pitch = 90 * k;
  else if (e == "cabeza") roll = 180 * sm(T0, T0 + 1.2f, t) * (1 - sm(T0 + 9.2f, T0 + 10.4f, t));
  else if (e == "sacudida_h") { if (t > T0 && t < T0 + 2) ar = .9f * sinf(TAU * 4.3f * t); }
  else if (e == "sacudida_v") { if (t > T0 && t < T0 + 2) ad = .9f * sinf(TAU * 4.3f * t); }
  else if (e == "sacudida_brusca") { if (t > T0 && t < T0 + 2.5f) { ar = 3.8f * sinf(TAU * 5 * t); ad = 2.5f * sinf(TAU * 6.3f * t + 1); an = .8f * sinf(TAU * 4.1f * t); } }
  else if (e == "sacudidas_x4") { for (int i = 0; i < 4; i++) { float a = T0 + 7 * i; if (t > a && t < a + 1.5f) { ar = .9f * sinf(TAU * 4.3f * t); ad = .4f * sinf(TAU * 5 * t); } } }
  else if (e.rfind("golpecito", 0) == 0) {
    int n = e == "golpecitos_x5" ? 5 : 1; float amp = n == 5 ? 1.4f : 1.2f, w = n == 5 ? .05f : .04f;
    if (gAmp > 0) { amp = gAmp; w = gAncho; }
    for (int i = 0; i < n; i++) { float a = T0 + 5 * i + fase; if (t >= a && t < a + w) an -= amp; }
  }
  else if (e == "mecer") { if (t > T0 && t < T0 + 7) roll = 18 * sinf(TAU * 1.0f * (t - T0)); }
  else if (e == "dormida_tomar") { if (t > TW) mano(t, sm(TW, TW + .6f, t), &roll, &pitch, &ar, &ad, &an); }
  lectura(roll, pitch, ar, ad, an, v);
  if (e == "pie_X_mas") { v[0] = 1; v[1] = v[2] = 0; }
  if (e == "caida") { if (t > T0 && t < T0 + .35f) { v[0] = v[1] = v[2] = .03f; } else if (t >= T0 + .35f && t < T0 + .41f) v[0] -= 2.5f; }
  if (e == "estres") {   // 30 min de movimiento caotico: cambia de gesto cada 1.7 s, incluye saturacion, caida libre y ceros
    int s = (int)(t / 1.7f); uint32_t h = (uint32_t)s * 2654435761u; h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    int m = h % 8; float r1 = (h >> 8 & 255) / 255.0f * 360 - 180, r2 = (h >> 16 & 255) / 255.0f * 180 - 90;
    if (m == 0 || m == 1) lectura(r1, r2, 0, 0, 0, v);
    else if (m == 2) lectura(r1, r2, 3 * sinf(TAU * 5 * t), 2 * sinf(TAU * 6.1f * t), sinf(TAU * 4 * t), v);
    else if (m == 3) { v[0] = ruido(8); v[1] = ruido(8); v[2] = ruido(8); }
    else if (m == 4) { v[0] = v[1] = v[2] = 0; }
    else if (m == 5) lectura(18 * sinf(TAU * t), 30, 0, 0, fmodf(t, .6f) < .04f ? 1.5f : 0, v);
    else lectura(0, m == 6 ? 0 : 90, 0, 0, 0, v);
    if (t > 900 && t < 1500) lectura(0, 90, 0, 0, 0, v);   // 10 min quieta en medio: se duerme y la despiertan
  }
  for (int i = 0; i < 3; i++) v[i] += ruido(.006f);
}
void simAccel(float t, float* v) { muestra(t, v); }
double simAhora() { return tSim; }
#ifdef SIM_REAC   // opcional (depende de nombres internos de Accel.h; el .py compila sin esto si cambian)
static const char* const RNOM[] = {"GOLPE", "DOBLE", "TOMADA", "DEJADA", "UY", "MOVER", "GIRO", "PASEO", "SACUDE", "MAREA", "FUERTE", "FIN_JUEGO", "FIN_MAREO", "FIN_ENOJO", "MECER", "CABEZA", "ENDEREZA", "CAIDA", "DESPERTAR", "ACOMODA", "CARINO"};
static_assert(sizeof(RNOM) / sizeof(RNOM[0]) == NREAC, "cambio la lista de reacciones");
#endif

// ---------- medidas sobre el cuadro dibujado ----------
struct Med { int lit, fuera, borde, comp; float cx, cy; int x0, x1, y0, y1; };
static Med mide() {
  Med m = {0, 0, 0, 0, 0, 0, 240, -1, 240, -1}; double sx = 0, sy = 0;
  for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++) if (buf[y * 240 + x]) {
    m.lit++; sx += x; sy += y; if (x < m.x0) m.x0 = x; if (x > m.x1) m.x1 = x; if (y < m.y0) m.y0 = y; if (y > m.y1) m.y1 = y;
    float dx = x + .5f - 120, dy = y + .5f - 120; if (dx * dx + dy * dy > 120.f * 120.f) m.fuera++;
    if (x == 0 || x == 239 || y == 0 || y == 239) m.borde++;
  }
  if (m.lit) { m.cx = (float)(sx / m.lit); m.cy = (float)(sy / m.lit); }
  static uint8_t vis[240 * 240]; static int pila[240 * 240]; memset(vis, 0, sizeof vis);
  for (int i = 0; i < 240 * 240; i++) if (buf[i] && !vis[i]) {   // manchas grandes (2 = ojos separados; 1 = encimados/pegados)
    int sp = 0, a = 0; pila[sp++] = i; vis[i] = 1;
    while (sp) { int p = pila[--sp]; a++; int x = p % 240, y = p / 240; int nb[4] = {x > 0 ? p - 1 : -1, x < 239 ? p + 1 : -1, y > 0 ? p - 240 : -1, y < 239 ? p + 240 : -1}; for (int q : nb) if (q >= 0 && buf[q] && !vis[q]) { vis[q] = 1; pila[sp++] = q; } }
    if (a > 500) m.comp++;
  }
  return m;
}

static std::string out;
static float bxF() { return E.bx + (fis.o[0].dx + fis.o[1].dx) * .5f; }
static float byF() { return E.by + (fis.o[0].dy + fis.o[1].dy) * .5f; }
static void vuelca(const char* tag, float t) {
  char n[512]; snprintf(n, sizeof n, "%s/%s__%s__%07.2f__%s__bx%+03d_by%+03d.raw", out.c_str(), esc.c_str(), tag, t, XNAME[curX], (int)lroundf(bxF()), (int)lroundf(byF()));
  FILE* f = fopen(n, "wb"); if (f) { fwrite(buf, 2, 240 * 240, f); fclose(f); }
}

static bool finito() {
  bool ok = std::isfinite(St) && std::isfinite(popv) && std::isfinite(pop) && std::isfinite(E.bx) && std::isfinite(E.by) && std::isfinite(fisAx) && std::isfinite(fisAy);
  for (int i = 0; i < 2; i++) { const FisOjo& o = fis.o[i]; const float f[] = {o.dx, o.dy, o.px, o.py, o.vx, o.vy, o.m00, o.m01, o.m11, o.q, eyes[i].sz, eyes[i].o}; for (float q : f) ok = ok && std::isfinite(q); }
  return ok;
}
static int estres(uint32_t seed) {
  fb = buf; birthSkip = true; simBatt = false; energy = 80; coreInit(0, seed);
  uint64_t us = 0; long nan = 0, vacios = 0, racha = 0, peor = 0, pocos = 0, rp = 0, peorP = 0, dormidos = 0; float tPeor = 0, tPeorP = 0, tNan = -1;
  while (tSim < 1800) {
    us += 16667; tSim = us * 1e-6; uint32_t now = (uint32_t)(us / 1000);
    vivoFrame(); coreFrame(now, 1.0f / 60);
    long lit = 0; for (int i = 0; i < 240 * 240; i++) { int x = i % 240, y = i / 240; if (buf[i] && (x - 120) * (x - 120) + (y - 120) * (y - 120) <= 14400) lit++; }
    if (!finito()) { nan++; if (tNan < 0) tNan = (float)tSim; }
    if (isAsleep()) dormidos++;
    if (lit == 0) { vacios++; if (++racha > peor) { peor = racha; tPeor = (float)tSim; } } else racha = 0;
    if (lit < 1500 && !isAsleep()) { pocos++; if (++rp > peorP) { peorP = rp; tPeorP = (float)tSim; } } else rp = 0;
    imuPoll(now);
  }
  printf("ESTRES 1800s nan=%ld (primero %.1f) cuadrosNegros %ld peorRacha %ld (t=%.1f) pocosPixeles<1500 %ld peorRacha %ld (t=%.1f) dormidos %ld imuOk=%d perdidas=%ld\n", nan, tNan, vacios, peor, tPeor, pocos, rp > peorP ? rp : peorP, tPeorP, dormidos, (int)imuOk, Wire1.perdidas);
  return 0;
}

int main(int argc, char** argv) {
  if (argc > 1 && !strcmp(argv[1], "lista")) { for (const Esc& s : ESC) printf("%s\t%s\n", s.n, s.desc); return 0; }
  if (argc < 3) { printf("uso: movimiento_sim <escenario> <carpeta> [semilla] [fase_ms]\n"); return 1; }
  esc = argv[1]; out = argv[2]; uint32_t seed = argc > 3 ? (uint32_t)atoi(argv[3]) : 162; fase = argc > 4 ? atoi(argv[4]) / 1000.0f : 0;
  bool soloLog = argc > 4;
  if (argc > 6) { gAmp = (float)atof(argv[5]); gAncho = atoi(argv[6]) / 1000.0f; }
  float dur = 0; for (const Esc& s : ESC) if (esc == s.n) dur = s.dur;
  if (esc == "estres") dur = 1800;
  if (dur == 0) { printf("escenario desconocido\n"); return 1; }
  if (esc == "estres") return estres(seed);
  fb = buf; birthSkip = true; simBatt = false; energy = 80; coreInit(0, seed);
  if (esc == "dormida_tomar") TW = 1e9f;
  int prevX = -1; float tCambio = -1; bool tomaCambio = false; int nCambios = 0;
  float bxMin = 0, bxMax = 0, byMin = 0, byMax = 0, bxIni = 0, popMax = 0; int fueraMax = 0, bordeMax = 0, pegados = 0, cuadros = 0, conFuera = 0; float fracMax = 0, tFrac = 0;
  float mejorBx = 4, mejorBy = 4, mejorFr = .01f, tPeg = -1; (void)bxIni;
  static uint16_t sBx[240 * 240], sBy[240 * 240], sFr[240 * 240], sPg[240 * 240]; char nBx[600] = "", nBy[600] = "", nFr[600] = "", nPg[600] = "";
  auto guarda = [&](uint16_t* dst, char* name, const char* tag, float t) { memcpy(dst, buf, sizeof buf); snprintf(name, 600, "%s/%s__%s__%07.2f__%s__bx%+03d_by%+03d.raw", out.c_str(), esc.c_str(), tag, t, XNAME[curX], (int)lroundf(bxF()), (int)lroundf(byF())); };
  uint64_t us = 0; float dt = 1.0f / 60; bool vistoSueno = false; float tSueno = -1;
  const float muestrasT[] = {T0 - .1f, T0 + .25f, T0 + .5f, T0 + 1.2f, T0 + 3, T0 + 6, T0 + 8.5f, T0 + 11};
  int mi = 0;
  while (tSim < dur) {
    us += 16667; tSim = us * 1e-6; uint32_t now = (uint32_t)(us / 1000); float t = (float)tSim;
    vivoFrame();
    coreFrame(now, dt);   // imuPoll() va al final del bucle, como en el .ino
    cuadros++;
    if (esc == "dormida_tomar") {
      if (isAsleep() && !vistoSueno) { vistoSueno = true; tSueno = t; TW = t + 20; printf("SUENO %.1f\n", t); }
      if (!vistoSueno && t > 690) { printf("NO_DURMIO\n"); break; }
      if (TW < 1e8f && t > TW + 15) break;
    }
    float ref = esc == "dormida_tomar" ? TW : T0;
    if (curX != prevX) {
      printf("EXPR %.2f %s\n", t, XNAME[curX]); prevX = curX; tCambio = t; tomaCambio = true; nCambios++;
    }
    bool post = esc == "dormida_tomar" ? (TW < 1e8f && t > TW - 1) : t > T0 - .5f;
    if (esc != "dormida_tomar" || post) {
      if (bxF() < bxMin) bxMin = bxF(); if (bxF() > bxMax) bxMax = bxF(); if (byF() < byMin) byMin = byF(); if (byF() > byMax) byMax = byF();
      if (fabsf(popv) > popMax && t > ref) popMax = fabsf(popv);
    }
    Med m = post ? mide() : Med{0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
#ifdef SIM_REAC
    { static float prevIni = -9; if (iniCadena != prevIni && iniCadena >= 0) { prevIni = iniCadena; printf("REAC %.2f %s\n", t, RNOM[reacAct]); } }
#endif
    { static int raP = 0; static long nanN = 0; if (!finito()) nanN++; if (post && m.lit < 1500 && !isAsleep()) { if (++raP == 30) printf("POCO %.2f %s lit %d\n", t, XNAME[curX], m.lit); } else raP = 0; if (nanN == 1) { printf("NAN %.2f\n", t); nanN++; } }
    float fr = (!E.fb && m.lit) ? (float)m.fuera / m.lit : 0;
    if (post) {
      if (m.fuera > fueraMax && !E.fb) fueraMax = m.fuera; if (m.borde > bordeMax && !E.fb) bordeMax = m.borde; if (fr > .005f) conFuera++;
      if (fr > fracMax) { fracMax = fr; tFrac = t; } if (fr > mejorFr) { mejorFr = fr; guarda(sFr, nFr, "peorFuera", t); }
      if (fabsf(bxF()) > mejorBx) { mejorBx = fabsf(bxF()); guarda(sBx, nBx, "maxBx", t); }
      if (fabsf(byF()) > mejorBy) { mejorBy = fabsf(byF()); guarda(sBy, nBy, "maxBy", t); }
      bool abierto = m.lit > 6000 && !E.fb && curX != X_LOVE && curX != X_SAD;
      if (abierto && m.comp == 1) { pegados++; if (tPeg < 0) { tPeg = t; guarda(sPg, nPg, "pegados", t); } }
    }
    if (!soloLog) {
      if (tomaCambio && t - tCambio >= .55f && t > ref - .2f && nCambios < 16) { vuelca("expr", t); tomaCambio = false; }
      if (esc != "dormida_tomar" && mi < 8 && t >= muestrasT[mi]) { vuelca("t", t); mi++; }
    }
    if (((cuadros % 15) == 0) && post && esc != "dormida_tomar") printf("S %.2f %s bx %.1f by %.1f cent %.0f %.0f caja %d %d %d %d fuera %d comp %d\n", t, XNAME[curX], bxF(), byF(), m.cx, m.cy, m.x0, m.x1, m.y0, m.y1, m.fuera, m.comp);
    imuPoll(now);   // despues de medir: lo que decide se ve en el cuadro siguiente
  }
  if (!soloLog) {
    auto w = [](const char* n, uint16_t* d) { if (n[0]) { FILE* f = fopen(n, "wb"); if (f) { fwrite(d, 2, 240 * 240, f); fclose(f); } } };
    w(nBx, sBx); w(nBy, sBy); w(nFr, sFr); w(nPg, sPg);
  }
  printf("RESUMEN bx %.1f %.1f by %.1f %.1f popv %.1f fueraMaxPx %d fracFueraMax %.1f%% tFrac %.2f cuadrosFuera %d bordeCuadrado %d cuadrosPegados %d tPegado %.2f muestras %ld hz %.1f\n",
         bxMin, bxMax, byMin, byMax, popMax, fueraMax, fracMax * 100, tFrac, conFuera, bordeMax, pegados, tPeg, Wire1.muestras, Wire1.muestras / tSim);
  (void)tSueno;
  printf("FIFO perdidas %ld\n", Wire1.perdidas);
  return 0;
}
