// Prueba en PC de firmware/Kiro_Eyes/AutoCal.h con senales sinteticas (LIS3DH +-4 g, 50 Hz, paso 7.8 mg).
//   g++ -O2 -std=c++17 -Wall -Wextra herramientas/arnes/autocal_test.cpp -o autocal_test.exe
#include <stdio.h>
#include <stdlib.h>
#include <random>
#include "../../firmware/Kiro_Eyes/AutoCal.h"
using namespace kauto;

static int fallos = 0, total = 0;
#define OK(c, ...) do { total++; bool _c = (c); if (!_c) fallos++; printf("%s ", _c ? "  ok " : "FALLA"); printf(__VA_ARGS__); printf("\n"); } while (0)

static std::mt19937 rng(12345);
static float gauss(float s) { std::normal_distribution<float> d(0, s); return d(rng); }

struct V { float x, y, z; };
static V eje(int c) { V v = {0, 0, 0}; float s = (c & 1) ? -1.f : 1.f; if (c / 2 == 0) v.x = s; else if (c / 2 == 1) v.y = s; else v.z = s; return v; }
static V mez(V a, float ka, V b, float kb) { return {a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb}; }
static V uni(V a) { float m = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); return {a.x / m, a.y / m, a.z / m}; }
static V neg(V a) { return {-a.x, -a.y, -a.z}; }
// lectura (= vector "arriba") sosteniendola de pie: abajo = eje 'ab', inclinada atras 'tilt' grados, ladeada 'roll'
static V dePie(int ab, int nr, float tilt = 25, float roll = 0) {
  V d = eje(ab), n = eje(nr), r = {n.y * d.z - n.z * d.y, n.z * d.x - n.x * d.z, n.x * d.y - n.y * d.x};
  float t = tilt * 3.14159265f / 180, q = roll * 3.14159265f / 180;
  V u = mez(neg(d), cosf(q), r, sinf(q));
  return uni(mez(u, cosf(t), n, sinf(t)));
}

struct Sim {
  AutoCal& a; V off = {0, 0, 0}, gan = {1, 1, 1}; float t = 0; double manoOn = 0, n = 0;
  explicit Sim(AutoCal& ac) : a(ac) {}
  // temblor: amplitud (g) de una oscilacion de ~9 Hz; 0 = mesa
  void correr(V up, float seg, float temblor, float ruido = .002f) {
    manoOn = n = 0;
    int N = (int)(seg * 50 + .5f);
    for (int i = 0; i < N; i++) {
      t += .02f;
      float w = temblor > 0 ? .02f * sinf(t * 2.1f) : 0;     // vaiven lento de la mano (~1 grado)
      V p = uni({up.x + w, up.y + w * .5f, up.z - w});
      float v[3] = {p.x, p.y, p.z}, o[3] = {off.x, off.y, off.z}, g[3] = {gan.x, gan.y, gan.z};
      for (int k = 0; k < 3; k++) {
        v[k] = v[k] / g[k] + o[k] + gauss(ruido) + temblor * sinf(6.2831853f * (8.3f + k * .9f) * t + k * 2) + (temblor > 0 ? gauss(temblor * .4f) : 0);
        v[k] = roundf(v[k] / .0078f) * .0078f;
      }
      const Salida& s = a.update(v[0], v[1], v[2], .02f);
      if (i > 100) { n++; manoOn += s.enMano; }
    }
  }
  void mover(float seg = 1.0f) {        // transicion brusca entre posturas
    for (int i = 0; i < (int)(seg * 50); i++) { t += .02f; a.update(gauss(.4f), gauss(.4f), .3f + gauss(.4f), .02f); }
  }
  float fracMano() const { return n > 0 ? (float)(manoOn / n) : 0; }
};
static const char* NOM[6] = {"+X", "-X", "+Y", "-Y", "+Z", "-Z"};

int main() {
  printf("== 1. primer cuadro con la hipotesis\n");
  {
    AutoCal a; V u = dePie(MENOS_Y, MENOS_Z, 0);
    const Salida& s = a.update(u.x, u.y, u.z, .02f);
    OK(fabsf(s.gy - 1) < .01f && fabsf(s.gx) < .01f, "de pie: g=(%.2f %.2f %.2f) en la primera muestra", s.gx, s.gy, s.gz);
    OK(a.ejeDerecha() == MENOS_X, "derecha derivada = %s (coincide con EJE_X=EJE_Y=1 de Accel.h)", NOM[a.ejeDerecha()]);
    AutoCal b; V u2 = dePie(MENOS_Y, MENOS_Z, 0, 30);   // arriba ladeado hacia la derecha de pantalla
    const Salida& s2 = b.update(u2.x, u2.y, u2.z, .02f);
    OK(s2.gx < -.45f && s2.gy > .8f, "ladeada: el suelo cae hacia la izquierda g=(%.2f %.2f)", s2.gx, s2.gy);
    AutoCal c; const Salida& s3 = c.update(0, 0, -1, .02f);
    OK(s3.gz > .99f && !s3.vertical, "plana boca arriba: g entra en la pantalla gz=%.2f", s3.gz);
  }
  printf("== 2. aprende 'abajo' con distintas orientaciones y normales\n");
  const int NR[3] = {MENOS_Z, MAS_Z, MAS_X};
  for (int in = 0; in < 3; in++)
    for (int real = 0; real < 6; real++) {
      int nr = NR[in]; if (real / 2 == nr / 2) continue;
      Config c; c.normal = (Eje)nr; c.abajo = (Eje)(nr / 2 == 1 ? MENOS_X : MENOS_Y);
      AutoCal a(c); Sim m(a); float usado = 0, convergio = -1;
      for (int k = 0; k < 12; k++) {      // usos de 8 s de pie en la mano, con inclinacion y ladeo variables
        m.mover(); m.correr(dePie(real, nr, 15 + (k % 4) * 8, (k % 5 - 2) * 8), 8, .014f); usado += 8;
        if (convergio < 0 && a.ejeAbajo() == real) convergio = usado;
      }
      OK(a.ejeAbajo() == real && convergio >= 0 && convergio <= (real == (c.abajo ^ 1) ? 56 : 40),
         "normal %s, hipotesis %s, real %s -> %s a los %.0f s de uso (conf %.2f)", NOM[nr], NOM[c.abajo], NOM[real], NOM[a.ejeAbajo()], convergio, a.s.confianza);
    }
  printf("== 3. conservador: uso breve de cabeza\n");
  {
    AutoCal a; Sim m(a);
    m.mover(); m.correr(dePie(MAS_Y, MENOS_Z), 20, .014f);
    OK(a.ejeAbajo() == MENOS_Y, "recien nacido, 20 s de cabeza -> sigue %s", NOM[a.ejeAbajo()]);
    AutoCal b; Sim q(b);
    for (int k = 0; k < 6; k++) { q.mover(); q.correr(dePie(MENOS_Y, MENOS_Z), 10, .014f); }
    for (int k = 0; k < 5; k++) { q.mover(); q.correr(dePie(MAS_Y, MENOS_Z), 8, .014f); }
    OK(b.ejeAbajo() == MENOS_Y, "tras 60 s normales, 40 s de cabeza a ratos -> sigue %s", NOM[b.ejeAbajo()]);
    AutoCal d; Sim r(d);
    r.correr(dePie(MAS_Y, MENOS_Z), 3600, 0);
    OK(d.ejeAbajo() == MENOS_Y, "apoyada de cabeza en la mesa 1 h (una sola postura) -> sigue %s", NOM[d.ejeAbajo()]);
    AutoCal e; Sim w(e);
    for (int k = 0; k < 200; k++) { w.mover(2); }
    OK(e.ejeAbajo() == MENOS_Y && e.cambiosOrientacion() == 0, "400 s de sacudidas -> sin cambios");
  }
  printf("== 4. mano vs mesa\n");
  {
    AutoCal a; Sim m(a); V plano = eje(MENOS_Z);
    m.correr(plano, 20, 0); float f = m.fracMano();
    OK(f < .02f, "mesa: enMano %.0f %% (piso %.1f mg, rms %.1f mg)", f * 100, a.ruidoMesa() * 1000, a.rmsActual() * 1000);
    m.correr(plano, 20, 0, .0035f); OK(m.fracMano() < .05f, "mesa ruidosa 3.5 mg/eje: enMano %.0f %%", m.fracMano() * 100);
    const float T[4] = {.025f, .014f, .010f, .007f};
    for (int i = 0; i < 4; i++) {
      m.correr(dePie(MENOS_Y, MENOS_Z), 20, T[i]); f = m.fracMano();
      if (i < 3) OK(f > .95f, "mano, temblor %.0f mg: enMano %.0f %% (rms %.1f mg)", T[i] * 1000, f * 100, a.rmsActual() * 1000);
      else printf("  info mano muy firme, temblor %.0f mg: enMano %.0f %% (rms %.1f mg)\n", T[i] * 1000, f * 100, a.rmsActual() * 1000);
    }
    m.correr(plano, 3, 0); m.correr(plano, 10, 0); OK(m.fracMano() < .02f, "al dejarla vuelve a mesa");
    AutoCal b; Sim q(b); q.correr(dePie(MENOS_Y, MENOS_Z), 60, .014f);
    OK(q.fracMano() > .95f, "60 s en mano desde el arranque (sin haber visto mesa): enMano %.0f %%", q.fracMano() * 100);
  }
  printf("== 5. offsets y ganancias\n");
  {
    AutoCal a; Sim m(a); m.off = {.045f, -.030f, .060f}; m.gan = {1.02f, .98f, 1.015f};
    V P[10] = {eje(0), eje(1), eje(2), eje(3), eje(4), eje(5), uni({1, 1, 1}), uni({-1, 1, -1}), uni({1, -1, -1}), uni({-1, -1, 1})};
    for (int i = 0; i < 10; i++) { m.mover(); m.correr(P[i], 5, 0); }
    float o[3], g[3]; a.offsets(o, g);
    float eo = fmaxf(fabsf(o[0] - m.off.x), fmaxf(fabsf(o[1] - m.off.y), fabsf(o[2] - m.off.z)));
    float eg = fmaxf(fabsf(g[0] - m.gan.x), fmaxf(fabsf(g[1] - m.gan.y), fabsf(g[2] - m.gan.z)));
    OK(eo < .012f && eg < .015f, "10 posturas: off=(%.3f %.3f %.3f) gan=(%.3f %.3f %.3f), error max %.0f mg / %.1f %%", o[0], o[1], o[2], g[0], g[1], g[2], eo * 1000, eg * 100);
    AutoCal b; Sim q(b); q.off = {.045f, -.030f, .060f}; q.correr(eje(MENOS_Z), 120, 0);
    b.offsets(o, g); OK(o[0] == 0 && o[2] == 0 && g[2] == 1, "una sola postura: no inventa calibracion");
    AutoCal c; Sim r(c);
    for (int i = 0; i < 30; i++) { r.mover(); r.correr(dePie(MENOS_Y, MENOS_Z, 5 + i % 6 * 9, (i % 7 - 3) * 10), 4, .012f); }
    c.offsets(o, g); float mx = fmaxf(fabsf(o[0]), fmaxf(fabsf(o[1]), fabsf(o[2])));
    OK(mx < .025f, "sensor perfecto, solo posturas parecidas en mano: offset espurio max %.0f mg", mx * 1000);
  }
  printf("== 6. normal (opcional)\n");
  {
    AutoCal a; Sim m(a); for (int i = 0; i < 6; i++) { m.mover(); m.correr(eje(MAS_X), 70, 0); }
    OK(a.ejeNormal() == MENOS_Z && a.ejeNormalSugerido() == MAS_X, "por defecto no cambia; sugiere %s", NOM[a.ejeNormalSugerido()]);
    Config c; c.permitirCambiarNormal = true; AutoCal b(c); Sim q(b); for (int i = 0; i < 6; i++) { q.mover(); q.correr(eje(MAS_X), 70, 0); }
    OK(b.ejeNormal() == MAS_X && b.ejeAbajo() / 2 != 0, "con permiso cambia a %s (abajo %s)", NOM[b.ejeNormal()], NOM[b.ejeAbajo()]);
    AutoCal d(c); Sim r(d); for (int i = 0; i < 4; i++) { r.mover(); r.correr(eje(MENOS_Z), 70, 0); r.mover(); r.correr(eje(MAS_X), 70, 0); }
    OK(d.ejeNormal() == MENOS_Z, "con permiso, mezcla de plana y de canto -> se queda en %s", NOM[d.ejeNormal()]);
  }
  printf("== 7. estado serializado\n");
  {
    AutoCal a; Sim m(a); for (int k = 0; k < 8; k++) { m.mover(); m.correr(dePie(MAS_X, MENOS_Z), 8, .014f); }
    OK(a.necesitaGuardar(), "pide guardar tras aprender");
    uint8_t b[ESTADO_BYTES]; a.serializa(b);
    AutoCal c; OK(c.restaura(b) && c.ejeAbajo() == MAS_X, "restaura (%d bytes): abajo %s", ESTADO_BYTES, NOM[c.ejeAbajo()]);
    b[20] ^= 1; AutoCal d; OK(!d.restaura(b) && d.ejeAbajo() == MENOS_Y, "un bit corrupto: rechazado");
    b[20] ^= 1; Config k; k.abajo = MAS_Y; AutoCal e(k); OK(!e.restaura(b), "otra hipotesis de hardware: se descarta lo aprendido");
    uint8_t ff[ESTADO_BYTES]; memset(ff, 0xFF, sizeof ff); OK(!d.restaura(ff), "EEPROM virgen: rechazado");
  }
  printf("== 8. entradas raras\n");
  {
    AutoCal a; a.update(0, 0, -1, .02f); a.update(NAN, 0, 0, .02f); a.update(0, 0, 0, 0); a.update(0, 0, 0, .02f); a.update(4, -4, 4, 5.0f);
    for (int i = 0; i < 200; i++) a.update(0, 0, 0, .02f);
    OK(a.s.gx == a.s.gx && a.s.gy == a.s.gy && a.s.ax == a.s.ax, "NaN, ceros, saturacion y huecos no rompen la salida");
  }
  printf("\n%d pruebas, %d fallos. sizeof(AutoCal) = %u bytes\n", total, fallos, (unsigned)sizeof(AutoCal));
  return fallos ? 1 : 0;
}
