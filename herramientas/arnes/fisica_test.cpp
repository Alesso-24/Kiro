// Prueba en PC de firmware/Kiro_Eyes/Fisica.h
// g++ -O2 -Wall herramientas/arnes/fisica_test.cpp -o herramientas/arnes/fisica_test.exe
#include <cstdio>
#include <cstdlib>
#include "../../firmware/Kiro_Eyes/Fisica.h"

static int fallos = 0;
static float peorFuera = 0, peorSep = 1e9f;
#define CHECK(c, ...) do { if (!(c)) { fallos++; if (fallos < 20) { printf("FALLO: " __VA_ARGS__); printf("\n"); } } } while (0)

static float frnd(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

static void revisa(const Fisica& F) {
  for (int i = 0; i < 2; i++) {
    const FisOjo& o = F.o[i];
    CHECK(isfinite(o.dx) && isfinite(o.dy) && isfinite(o.px) && isfinite(o.py) && isfinite(o.m00) && isfinite(o.m01) && isfinite(o.m11), "no finito");
    float x = o.bx + o.dx - FIS_CX, y = o.by + o.dy - FIS_CY, d = sqrtf(x * x + y * y), lim = fisDmax(o, x / (d + 1e-6f), y / (d + 1e-6f));
    if (d - lim > peorFuera) peorFuera = d - lim;
    CHECK(d <= lim + 1.5f, "ojo %d fuera: %.1f > %.1f", i, d, lim);
    float ex = o.px / (o.rx * .40f), ey = o.py / (o.ry * .28f);
    CHECK(ex * ex + ey * ey <= 1.01f, "pupila %d fuera (%.1f, %.1f)", i, o.px, o.py);
    CHECK(o.m00 > .55f && o.m00 < 1.5f && o.m11 > .55f && o.m11 < 1.5f, "deformacion %d: %.2f %.2f", i, o.m00, o.m11);
  }
  float hueco = (F.o[1].bx + F.o[1].dx) - (F.o[0].bx + F.o[0].dx) - fisAncho(F.o[0]) - fisAncho(F.o[1]);
  if (hueco < peorSep) peorSep = hueco;
  CHECK(hueco >= FIS_MARGEN - .6f, "ojos encimados, hueco %.2f", hueco);
}

static void corre(Fisica& F, float ax, float ay, float seg, float dt = .02f) {
  for (float t = 0; t < seg; t += dt) { fisPaso(F, ax, ay, dt); revisa(F); }
}
static void muestra(const char* n, const Fisica& F) {
  printf("%-22s izq(%6.1f,%6.1f) der(%6.1f,%6.1f)  pup(%5.1f,%5.1f)\n", n, F.o[0].dx, F.o[0].dy, F.o[1].dx, F.o[1].dy, F.o[0].px, F.o[0].py);
}

int main() {
  Fisica F; fisInit(F);
  corre(F, 0, 1, 3); muestra("parado", F);
  CHECK(fabsf(F.o[0].dx) < 1 && F.o[0].dy > 2 && F.o[0].dy < 8, "reposo no centrado");
  CHECK(fisGolpe(F) == 0, "golpes en reposo");
  corre(F, 0, 0, 3); muestra("acostado", F);
  CHECK(fabsf(F.o[0].dy) < 1, "acostado no centrado");
  corre(F, .17f, .98f, 3); muestra("10 grados derecha", F);
  CHECK(F.o[0].dx > 6, "10 grados no se nota");
  corre(F, .707f, .707f, 3); muestra("45 grados derecha", F);
  CHECK(F.o[0].dx > 22 && F.o[0].dy > 25 && F.o[1].dy > 15, "45 grados poco desplazado");
  corre(F, -.707f, .707f, 3); muestra("45 grados izquierda", F);
  CHECK(F.o[1].dx < -22 && F.o[1].dy > 25 && F.o[0].dy > 15, "45 izq poco desplazado");
  corre(F, 1, 0, 3); muestra("90 derecha", F); CHECK(F.o[0].dx > 30 && F.o[1].dx > 15, "90 grados");
  corre(F, 0, -1, 3); muestra("de cabeza", F); CHECK(F.o[0].dy < -35, "de cabeza no sube");
  corre(F, 0, 1, 3); muestra("vuelve a parado", F);

  // tirones: 80 ms de aceleracion y 80 ms de frenado, en 4 direcciones
  const float dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  const char* nom[4] = {"tiron der", "tiron izq", "tiron abajo", "tiron arriba"};
  for (float fuerza = .8f; fuerza <= 2.5f; fuerza += 1.7f)
    for (int d = 0; d < 4; d++) {
      fisInit(F); corre(F, 0, 1, 2); fisGolpe(F);
      float maxA[2] = {0, 0}, golpe = 0, maxQ = 0, maxP = 0;
      for (int s = 0; s < 75; s++) {
        float m = s < 4 ? fuerza : (s < 8 ? -fuerza : 0);
        fisPaso(F, dir[d][0] * m, 1 + dir[d][1] * m, .02f); revisa(F);
        for (int i = 0; i < 2; i++) {
          float a = F.o[i].dx * dir[d][0] + (F.o[i].dy - 5) * dir[d][1]; if (a > maxA[i]) maxA[i] = a;
          if (F.o[i].q > maxQ) maxQ = F.o[i].q;
          float p = sqrtf(F.o[i].px * F.o[i].px + F.o[i].py * F.o[i].py); if (p > maxP) maxP = p;
        }
        float g = fisGolpe(F); if (g > golpe) golpe = g;
      }
      printf("%-13s %.1fg: recorrido izq %5.1f der %5.1f | golpe %.2f aplastado %.2f pupila %.1f | tras 1.5s dx %.1f dy %.1f\n", nom[d], fuerza, maxA[0], maxA[1], golpe, maxQ, maxP, F.o[0].dx, F.o[0].dy);
      CHECK(maxA[0] > 18 || maxA[1] > 18, "tiron sin recorrido");
      CHECK(golpe > .05f, "tiron sin choque");
      CHECK(fabsf(F.o[0].dx) < 5 && fabsf(F.o[0].dy - 5) < 5, "no regresa");
    }

  // agitar 4 s a 4 Hz
  fisInit(F); int golpes = 0; float mn = 0, mx = 0;
  for (int s = 0; s < 200; s++) { fisPaso(F, 1.6f * sinf(s * .02f * 6.2832f * 4), 1, .02f); revisa(F); if (fisGolpe(F) > .2f) golpes++; if (F.o[1].dx > mx) mx = F.o[1].dx; if (F.o[0].dx < mn) mn = F.o[0].dx; }
  printf("agitar 4 Hz: izq llega a %.1f, der a %.1f, golpes %d\n", mn, mx, golpes);
  CHECK(mn < -20 && mx > 20 && golpes > 8, "agitar debil");

  // temblor de mano: se mueve un poco, sin golpes
  fisInit(F); corre(F, 0, 1, 1); fisGolpe(F); float amp = 0; golpes = 0;
  for (int s = 0; s < 500; s++) { fisPaso(F, frnd(-.04f, .04f), 1 + frnd(-.04f, .04f), .022f); revisa(F); if (fabsf(F.o[0].dx) > amp) amp = fabsf(F.o[0].dx); if (fisGolpe(F) > 0) golpes++; }
  printf("temblor de mano: amplitud max %.1f px, golpes %d\n", amp, golpes);
  CHECK(amp > .3f && amp < 8 && golpes == 0, "temblor");

  // caos: dt hasta 0.1 (y mayor), entradas extremas, NaN, tamanos de criatura variados, activar/desactivar
  srand(7); fisInit(F); float ax = 0, ay = 1; bool act = true;
  for (int s = 0; s < 400000; s++) {
    if (s % 500 == 0) { float g = frnd(.98f, 1.08f), e0 = frnd(.9f, 1.1f), e1 = frnd(.9f, 1.1f); fisForma(F, frnd(56, 61), 40 * g * e0, 46 * g * e0, 40 * g * e1, 46 * g * e1); fisPaso(F, ax, ay, .02f, act); }
    if (rand() % 12 == 0) { ax = frnd(-4, 4); ay = frnd(-4, 4); }
    if (rand() % 300 == 0) { ax = frnd(-1, 1); ay = frnd(-1, 1); }
    if (rand() % 2000 == 0) act = !act;
    float dt = rand() % 10 == 0 ? frnd(.05f, .25f) : frnd(.001f, .04f);
    fisPaso(F, rand() % 997 == 0 ? NAN : ax, ay, dt, act); revisa(F);
  }
  for (int s = 0; s < 100; s++) { fisPaso(F, 0, 1, .1f); revisa(F); }
  muestra("tras caos, dt=0.1", F);
  CHECK(fabsf(F.o[0].dx) < 3 && fabsf(F.o[1].dx) < 3, "no se estabiliza con dt=0.1");
  printf("peor salida del limite: %.2f px | hueco minimo entre ojos: %.2f px\n", peorFuera, peorSep);
  printf(fallos ? "%d FALLOS\n" : "TODO OK (%d fallos)\n", fallos);
  return fallos ? 1 : 0;
}
