// Stub minimo de Wire1 y Serial para compilar firmware/Kiro_Eyes/Accel.h en PC (movimiento_sim.cpp).
// Emula del LIS3DH lo que usa el firmware: escritura de registros, FIFO de 32 niveles en modo stream a 100 Hz
// (FIFO_SRC 0x2F + rafaga desde OUT_X_L 0x28) y, si la FIFO no esta activada, la ultima muestra.
#pragma once
#include <stdint.h>
#include <stdarg.h>
#include <math.h>

void simAccel(float t, float* v);   // lo define el simulador: aceleracion en g en el instante t (s)
double simAhora();                  // tiempo simulado actual (s)

struct SimWire {
  uint8_t regs[128] = {0}, buf[256]; int n = 0, rd = 0, tx = 0, reg = 0; long lecturas = 0, muestras = 0, perdidas = 0;
  long sig = 0;   // indice (a 100 Hz) de la muestra mas antigua sin leer
  void setSDA(int) {} void setSCL(int) {} void begin() {} void end() {} void setClock(uint32_t) {}
  void setTimeout(int, bool = false) {}
  void beginTransmission(int) { tx = 0; }
  size_t write(uint8_t b) {
    if (tx++ == 0) reg = b & 0x7F;
    else { regs[reg] = b; if (reg == 0x2E && (b & 0xC0)) sig = (long)(simAhora() * 100) + 1; }
    return 1;
  }
  int endTransmission(bool = true) { return 0; }
  bool fifo() const { return (regs[0x24] & 0x40) && (regs[0x2E] & 0xC0); }
  int pendientes() {
    long k = (long)(simAhora() * 100) + 1 - sig;
    if (k > 32) { perdidas += k - 32; sig += k - 32; k = 32; }
    return k < 0 ? 0 : (int)k;
  }
  void pon(int i, float t) {
    float v[3]; simAccel(t, v); muestras++;
    for (int k = 0; k < 3; k++) {
      long q = lroundf(v[k] / 0.00195f); if (q > 2047) q = 2047; if (q < -2048) q = -2048;
      uint16_t raw = (uint16_t)(int16_t)(q * 16); buf[i + 2 * k] = raw & 0xFF; buf[i + 2 * k + 1] = raw >> 8;
    }
  }
  int requestFrom(int, int len) {
    if (len > (int)sizeof buf) len = sizeof buf;
    lecturas++; n = len; rd = 0;
    if (reg == 0x2F) { int p = pendientes(); buf[0] = p >= 32 ? 0x40 : (p ? p : 0x20); }
    else if (reg == 0x28) { for (int i = 0; i + 6 <= len; i += 6) { if (fifo()) { pon(i, sig * .01f); sig++; } else pon(i, (float)simAhora()); } }
    else for (int i = 0; i < len; i++) buf[i] = regs[(reg + i) & 127];
    return len;
  }
  int read() { return rd < n ? buf[rd++] : -1; }
  int available() { return n - rd; }
};
static SimWire Wire1, Wire;

struct SimSerial {
  explicit operator bool() const { return false; }   // sin visor: no se imprime la linea "A x y z"
  int availableForWrite() { return 0; }
  int printf(const char*, ...) { return 0; }
  void println(const char* = "") {} void print(const char*) {} void flush() {}
};
static SimSerial Serial;
