// Pantalla solo si funciona; el acelerometro sigue enviando datos pase lo que pase.
// - Cada 10 s revisa que ninguna linea este muerta (no prueba puentes: hurgar los pines hacia parpadear la pantalla); tres seguidas = apaga la pantalla (Q1) y suelta sus pines (no empuja corriente contra un puente).
// - Si la placa murio antes de vivir 25 s con la pantalla encendida, el siguiente arranque ya no la enciende ni reintenta sola (EEPROM byte 400).
// - La pantalla NUNCA se enciende sola despues de apagarse. Serial 'P' (boton de la pagina) la enciende o la apaga.
// Limite: la pantalla no devuelve datos; una imagen mala sin linea hundida no se puede detectar.
// Incluir despues de displayReinit().
#pragma once

extern float battV;
bool pantallaOn = true;
static bool pideReintento = false;
static char saludFalla[96] = "";
const int EE_PANT = 400;                 // 0x5A = ultima vez fue bien; 0xB1 = probando; 0xB2 = desactivada

static bool lineaOk(uint p) {
  gpio_function_t f = gpio_get_function(p);
  gpio_set_function(p, GPIO_FUNC_SIO); gpio_set_dir(p, GPIO_OUT); gpio_set_drive_strength(p, GPIO_DRIVE_STRENGTH_2MA);
  gpio_put(p, 1); busy_wait_us(30); bool a = gpio_get(p);
  gpio_put(p, 0); busy_wait_us(30); bool b = !gpio_get(p);
  gpio_put(p, 1); gpio_set_drive_strength(p, GPIO_DRIVE_STRENGTH_4MA); gpio_set_function(p, f);
  return a && b;
}
static void revisaPines(char* out, size_t n) {
  out[0] = 0;
  const uint P[4] = {(uint)PIN_CS, (uint)PIN_DC, (uint)PIN_MOSI, (uint)PIN_SCK};
  const char* N[4] = {"CS(J1p2)", "DC(J1p3)", "SDA(J1p4)", "SCL(J1p5)"};
  for (int i = 0; i < 4; i++) if (!lineaOk(P[i])) snprintf(out + strlen(out), n - strlen(out), "%s hundida; ", N[i]);
}
static void marcaPantalla(uint8_t v) { if (EEPROM.read(EE_PANT) != v) { EEPROM.write(EE_PANT, v); EEPROM.commit(); } }
static void apagaPantalla(const char* motivo) {
  pantallaOn = false;
  displayPower(false);
  for (int p : {PIN_CS, PIN_DC, PIN_MOSI, PIN_SCK}) { gpio_set_function(p, GPIO_FUNC_SIO); gpio_set_dir(p, GPIO_IN); gpio_disable_pulls(p); }
  marcaPantalla(0xB2);
  Serial.printf("ALERTA PANTALLA APAGADA: %s\n", motivo);
}
static void enciendePantalla() {
  for (int p : {PIN_CS, PIN_DC}) { gpio_set_dir(p, GPIO_OUT); gpio_put(p, 1); }
  gpio_set_function(PIN_SCK, GPIO_FUNC_SPI); gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);
  pantallaOn = true; saludFalla[0] = 0; marcaPantalla(0xB1); displayReinit(true);
  Serial.println("ALERTA RECUPERADA: despertando la pantalla");
}
void saludReintenta() { pideReintento = true; }

// Apagar y encender "como si se durmiera y despertara": bosteza, cierra los ojos y se apaga; al volver abre poco a poco.
static void gesto(uint8_t x) { if (curX != x) setExpr(x); E.ex = St; }
const uint32_t DESCANSO_MS = 25000;     // apagada: cuanto descansa antes de volver a intentar

// llamar justo despues de pushWait() (DMA parado)
void saludTick(uint32_t now) {
  enum { PRENDIDA, DURMIENDOSE, APAGADA, DESPERTANDO };
  static int est = PRENDIDA; static bool primero = true, autoRe = false; static uint32_t t0 = 0, tRev = 0, tInf = 0, tOn = 0; static int seguidas = 0;
  auto despierta = [&](uint32_t t) { enciendePantalla(); setExpr(X_SLEEP); est = DESPERTANDO; t0 = tOn = tRev = t; seguidas = 0; };
  if (primero) {
    primero = false; tOn = tRev = now; uint8_t e = EEPROM.read(EE_PANT);
    if (e == 0xB1 || e == 0xB2) { apagaPantalla("la vez anterior fallo o la placa se cayo con la pantalla encendida"); est = APAGADA; t0 = now; autoRe = false; } else marcaPantalla(0xB1);
  }
  if (pideReintento) {   // serial P: enciende si esta apagada; si esta encendida, la manda a dormir
    pideReintento = false;
    if (est == APAGADA) despierta(now);
    else if (est != DURMIENDOSE) { strncpy(saludFalla, "apagada desde la pagina", sizeof saludFalla - 1); est = DURMIENDOSE; t0 = now; setExpr(X_YAWN); }
  }
  uint32_t d = now - t0;
  switch (est) {
    case PRENDIDA:
      if (now - tRev >= 10000) {
        tRev = now; char f[96]; revisaPines(f, sizeof f);
        if (f[0]) { if (++seguidas >= 2) { strncpy(saludFalla, f, sizeof saludFalla - 1); est = DURMIENDOSE; t0 = now; setExpr(X_YAWN); Serial.printf("ALERTA PANTALLA: se va a dormir (%s)\n", saludFalla); } else tRev = now - 7000; }
        else { seguidas = 0; if (now - tOn > 25000) marcaPantalla(0x5A); }
      }
      break;
    case DURMIENDOSE:
      if (d < 3200) gesto(X_YAWN); else if (d < 6200) gesto(X_SLEEP); else if (d < 7200) gesto(X_DIMSLEEP);
      else { apagaPantalla(saludFalla); est = APAGADA; t0 = now; autoRe = false; }
      break;
    case APAGADA:
      if (autoRe && d > DESCANSO_MS) { autoRe = false; despierta(now); }   // un solo reintento, y solo si la placa nunca se cayo
      break;
    case DESPERTANDO:
      if (d < 1500) gesto(X_SLEEP); else if (d < 3600) gesto(X_YAWN); else if (d < 4400) gesto(X_SURPRISE); else if (d < 6000) gesto(X_HAPPY);
      else { setExpr(X_AWAKE); est = PRENDIDA; tRev = now - 7000; }
      break;
  }
  if (now - tInf >= 3000) { tInf = now; Serial.printf("SALUD pantalla=%d acel=%d bat=%.2fV up=%lus %s\n", (int)pantallaOn, (int)imuOk, battV, (unsigned long)(now / 1000), saludFalla); }
}
void saludDibuja(uint32_t) {}
