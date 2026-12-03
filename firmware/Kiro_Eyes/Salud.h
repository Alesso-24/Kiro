// Vigilante de la placa: revisa las lineas de la pantalla cada 2 s (con el envio DMA detenido), el acelerometro y la bateria.
// Alerta por serial ("ALERTA ...", la recoge herramientas/serial/ojos_movimiento.py) y con un punto rojo en pantalla.
// Si una linea falla baja la velocidad a 12.5 MHz y, al recuperarse, reinicia la pantalla.
// Limite: la pantalla no devuelve datos; una imagen corrupta o negra sin linea hundida NO se puede detectar (por eso se reinicia cada 5 min).
// Incluir despues de displayReinit().
#pragma once

extern float battV;
static char saludFalla[96] = "";
static uint32_t saludPunto = 0, saludTotal = 0;

static bool lineaOk(uint p) {                       // la salida mas debil (2 mA) debe poder subirla y bajarla
  gpio_function_t f = gpio_get_function(p);
  gpio_set_function(p, GPIO_FUNC_SIO); gpio_set_dir(p, GPIO_OUT); gpio_set_drive_strength(p, GPIO_DRIVE_STRENGTH_2MA);
  gpio_put(p, 1); busy_wait_us(30); bool a = gpio_get(p);
  gpio_put(p, 0); busy_wait_us(30); bool b = !gpio_get(p);
  gpio_put(p, 1); gpio_set_drive_strength(p, GPIO_DRIVE_STRENGTH_12MA); gpio_set_function(p, f);
  return a && b;
}
static bool puente(uint bajo, uint otro) {          // con 'bajo' en LOW, 'otro' (solo con pull-up) tambien cae
  gpio_set_function(bajo, GPIO_FUNC_SIO); gpio_set_function(otro, GPIO_FUNC_SIO);
  gpio_set_dir(otro, GPIO_IN); gpio_pull_up(otro); gpio_set_dir(bajo, GPIO_OUT); gpio_put(bajo, 0); busy_wait_us(60);
  bool cae = !gpio_get(otro);
  gpio_disable_pulls(otro); gpio_put(bajo, 1); gpio_set_dir(otro, GPIO_OUT); gpio_put(otro, 1);
  return cae;
}
static void revisaPines(char* out, size_t n) {
  out[0] = 0;
  const uint P[4] = {(uint)PIN_CS, (uint)PIN_DC, (uint)PIN_MOSI, (uint)PIN_SCK};
  const char* N[4] = {"CS(J1p2)", "DC(J1p3)", "SDA(J1p4)", "SCL(J1p5)"};
  gpio_function_t fm = gpio_get_function(PIN_MOSI);
  for (int i = 0; i < 4; i++) if (!lineaOk(P[i])) snprintf(out + strlen(out), n - strlen(out), "%s hundida; ", N[i]);
  // puentes solo entre CS, DC y SDA (SCL tiene el pull-up interno inutil en esta placa)
  const int par[3][2] = {{0, 1}, {1, 2}, {0, 2}};
  for (auto& q : par) if (puente(P[q[0]], P[q[1]])) snprintf(out + strlen(out), n - strlen(out), "puente %s-%s; ", N[q[0]], N[q[1]]);
  gpio_set_function(PIN_MOSI, fm); gpio_set_function(PIN_SCK, fm);
}

// llamar justo despues de pushWait() (DMA parado, CS arriba)
void saludTick(uint32_t now) {
  static uint32_t tRev = 0, tInf = 0, tImu = 0, tRe = 0, spiAntes = 0; static int seguidas = 0, buenas = 0; static bool enFalla = false, imuAvisado = false;
  if (!tRe) tRe = now;
  if (now - tRev >= 2000) {
    tRev = now; char f[96]; revisaPines(f, sizeof f); forceFull = true;
    if (f[0]) {
      buenas = 0;
      if (++seguidas == 2 || (enFalla && strcmp(f, saludFalla))) {
        if (!enFalla) { saludTotal++; spiAntes = spiHz; spiHz = 12500000UL; }
        enFalla = true; strncpy(saludFalla, f, sizeof saludFalla - 1); Serial.printf("ALERTA PANTALLA: %s\n", saludFalla);
      }
    } else {
      seguidas = 0;
      if (enFalla && ++buenas >= 2) { enFalla = false; saludFalla[0] = 0; saludPunto = now + 15000; if (spiAntes) spiHz = spiAntes; displayReinit(true); Serial.println("ALERTA RECUPERADA: lineas de pantalla bien, pantalla reiniciada"); }
    }
    if (enFalla) saludPunto = now + 3000;
  }
  if (imuOk) { tImu = now; if (imuAvisado) { imuAvisado = false; Serial.println("ALERTA RECUPERADA: acelerometro responde"); } }
  else if (now - tImu > 6000 && !imuAvisado) { imuAvisado = true; saludTotal++; Serial.println("ALERTA ACELEROMETRO: no responde por I2C (D4/D5)"); }
  if (now - tRe > 300000UL) { tRe = now; if (!enFalla) displayReinit(false); }
  if (now - tInf >= 10000) { tInf = now; Serial.printf("SALUD %s spi=%lu acel=%d bat=%.2fV up=%lus alertas=%lu\n", enFalla ? "FALLA" : "ok", (unsigned long)spiHz, (int)imuOk, battV, (unsigned long)(now / 1000), (unsigned long)saludTotal); }
}
// punto rojo abajo mientras haya (o acabe de haber) una falla
void saludDibuja(uint32_t now) { if (saludPunto && now < saludPunto) discAA(120, 226, 6, c565(C3{255, 40, 40})); }
