# 03. Arquitectura del reloj y la persistencia (agente C)

Estado: `firmware/Kiro_Eyes/Clock.h` y `herramientas/arnes/test_clock.cpp` listos; **88 verificaciones pasan, 0 fallan** (PC, g++ 17). Nada de esto se ha probado en la placa. Los informes 01 (investigación POWMAN) y 02 (pruebas en placa) no existían cuando se escribió esto; la sección "Pendiente de contrastar" lista lo que hay que ajustar cuando salgan.

## 1. Idea central

`epochMs(raw) = anclaEpoch + (raw - anclaRaw) * deriva`, con `raw` = contador POWMAN en ms y `deriva` en ppm (valor inicial 989300 = 0.9893, porque el contador va ~1 % rápido, medido 2026-11-29). Aritmética entera de 64 bits (el M33 del RP2350 no tiene FPU de doble precisión). El ancla solo cambia con una sync USB, un ajuste manual o un hueco (pérdida de energía / reposo con contador detenido). Por eso, **si el contador sigue corriendo no hace falta escribir nada en flash para recuperar la hora tras un reinicio**: el ancla guardada sigue valiendo.

## 2. Fuentes inyectadas (`kclock::Hal`)

| Campo | En la placa (propuesto) | En PC (prueba) |
|---|---|---|
| `rawMs()` | `powman_timer_get_ms()` (hardware/powman.h) | contador simulado |
| `markGet/markSet` (opcional) | registro scratch/BOOT de POWMAN. **SUPUESTO sin verificar** que existe y sobrevive a `restart()` y no a pérdida de energía | variable |
| `read/write/commit` | `EEPROM.get/put` sobre bytes + `EEPROM.commit()` | arreglo de 512 bytes |

Si no hay marca, la continuidad se infiere con `raw >= raw_guardado` (falla solo si tras una pérdida de energía el contador llegara a superar al anterior, imposible en la práctica por el límite de 60 días `maxContinuousGapMs`).

## 3. API de `Clock.h`

- `BootKind begin(Hal, Params)`: `BOOT_NUEVO`, `BOOT_CONTINUO`, `BOOT_HUECO_SUENO`, `BOOT_HUECO_ENERGIA`.
- Lectura: `epochMs()`, `epoch()` (s, satura en u32), `mono()` (nunca retrocede; si un sync atrasa la hora se queda quieto, tope 3 días y se re-basa), `secondOfDay()`, `day()`, `confidence()`, `driftPpm()`.
- `SyncResult sync(localEpochS)`: reancla, aprende deriva, sube a SINCRONIZADA. Rechaza épocas fuera de 2023-11..2100.
- `setManual(segundoDelDia)`: conserva el día, baja a ESTIMADA, no aprende deriva.
- `msUntil(h,m,s)`, `secondsUntil(h,m)` (siempre > 0; "ahora mismo" = 24 h), `rawMsUntil(h,m)` (ms del contador crudo, corregidos por deriva, para programar la alarma POWMAN).
- Persistencia: `tick()` (llamar en `loop()`), `saveNow()` (batería baja), `prepareSleep(contadorSigueVivo, sueñoEsperadoS)`, `wokeUp()`.

### Confianza
- **SINCRONIZADA**: hubo sync USB y el contador no se interrumpió desde entonces; baja sola a ESTIMADA tras 7 días sin sync (`staleSyncS`).
- **ESTIMADA**: hora = último checkpoint + hueco supuesto (pérdida de energía o contador detenido), o ajuste manual.
- **DESCONOCIDA**: nunca hubo sync ni ajuste; hora por defecto 08:00 del día 0 más el contador.

### Prioridad de fuentes
sync USB > hora guardada + tiempo transcurrido (contador vivo: exacto; hueco: estimación) > solo contador (desde la hora por defecto).

## 4. Deriva
Entre dos syncs consecutivos **sin hueco** y separados ≥ 6 h: `medido = tiempo_real / tiempo_crudo`. Se acepta solo en 0.95..1.05; se mezcla con peso 25 % a 6 h hasta 100 % a ≥ 24 h. Un hueco invalida la referencia (no se aprende a través de él). Prueba: contador 2 % rápido, tras 24 h aprende con error < 600 ppm y a las 48 h siguientes sin sync el error es < 90 s. Un sync con el reloj del PC "saltado" 6 h se acepta como hora pero no corrompe la deriva.

## 5. Persistencia y desgaste

Registro de 64 bytes (tag 0xC10C, versión, flags, seq, ancla, checkpoint, referencia de deriva, última sync, deriva, sueño esperado, CRC32). Anillo de **4 ranuras en offsets 16..271**; `EEPROM.begin(512)`. **Offsets 0..15 (magic 0xA110C0DF y semilla) nunca se escriben** (la prueba cuenta escrituras por debajo de 16: 0). Al arrancar se elige la ranura válida (CRC) de `seq` mayor; una ranura corrupta cae a la anterior.

**Hallazgo sobre desgaste**: arduino-pico `EEPROM.commit()` borra y reescribe el sector completo de 4 KB (suposición basada en cómo funciona la emulación; no medido aquí). Entonces el anillo **no reduce** los borrados por sector, solo da tolerancia a una ranura mala. La palanca real es escribir poco. Política:

- Checkpoint cada 60 min despierto (acota el error tras una pérdida de energía inesperada).
- Escritura al sincronizar solo la primera vez (o al ajuste manual); las demás esperan al tick (mín. 5 min entre escrituras no forzadas).
- Forzadas: `saveNow()` (batería baja) y `prepareSleep()`.
- Presupuesto: 48 escrituras/día no forzadas, 96 totales. Arranques tras pérdida de energía no escriben al instante (un bucle de reinicios no desgasta; probado con 50 ciclos: 0 escrituras).

Medido en simulación: 
| Escenario | Commits/año | Vida a 100 mil ciclos |
|---|---|---|
| A: 24 h encendido, 1 sync/día, 1 reposo/día | 9125 | 11.0 años |
| B: hostil (sync cada segundo + reposo cada 10 min) | ~35 500 (tope por presupuesto) | 2.8 años |
| C: sync cada hora | 24 por día | n/a |

Si se quisiera más vida: `checkpointMin=120` (~4800/año, 20 años), o usar un sector aparte con la API de flash directa (no implementado).

## 6. Recuperación tras reinicio

| Situación | Resultado |
|---|---|
| `restart()` o reposo con POWMAN vivo | `BOOT_CONTINUO`: exacto (error < 3 s tras 10 h en la prueba), conserva confianza |
| Reposo con contador detenido (el dormant actual) | `BOOT_HUECO_SUENO`: guardado + `sueñoEsperadoS` (si no se da, `gapGuessS`=0, o sea la hora se queda en la guardada); ESTIMADA |
| Pérdida de energía | `BOOT_HUECO_ENERGIA`: checkpoint + `gapGuessS` + tiempo desde el encendido; ESTIMADA. **El hueco real es incognoscible**: con `gapGuessS=0` la hora se atrasa lo que duró el apagón. Decisión de producto abierta |

## 7. Protocolo USB (`herramientas/serial/sync_hora.py`)

PC a Kiro: `T<epocaLocal>\n` (UTC + zona horaria, con verano) a 115200; `T?\n` consulta. Kiro responde `[SYNC] OK epoch=<n> err=<s> conf=<c> drift=<ppm>` o `[SYNC] ERR <motivo>`; la consulta responde `[CLK] epoch= sod= day= conf= drift= boot= writes=`. El script autodetecta el puerto por VID 0x2886 (verificado: encuentra COM6 hoy), espera al límite del segundo y envía el valor del siguiente (error típico < 50 ms), reintenta 3 veces. Solo se verificó que compila y lista puertos; **no se ha probado contra el firmware** (no existe aún el parche).

## 8. Parche sugerido para `Kiro_Eyes.ino` (NO aplicado)

```cpp
#include "Clock.h"
#include "hardware/powman.h"
static uint64_t clkRaw() { return powman_timer_get_ms(); }            // SUPUESTO: nombre exacto del SDK 2.x
static bool clkRead(size_t o, uint8_t* b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = EEPROM.read(o + i); return true; }
static bool clkWrite(size_t o, const uint8_t* b, size_t n) { for (size_t i = 0; i < n; i++) EEPROM.write(o + i, b[i]); return true; }
static bool clkCommit() { return EEPROM.commit(); }
kclock::Clock gClock;
// setup(): EEPROM.begin(512) en lugar de 16 (loadSeed y Clock lo comparten; llamar UNA vez antes de loadSeed).
//   kclock::Hal h; h.rawMs = clkRaw; h.read = clkRead; h.write = clkWrite; h.commit = clkCommit;  // marca opcional
//   gClock.begin(h);
// loop(): gClock.tick();
// goToSleep(): gClock.prepareSleep(/*contadorSigueVivo=*/false /*dormant actual*/, 0); antes de apagar relojes.
// bateria baja (umbral del agente D): gClock.saveNow(); luego goToSleep().
```
`loadSeed` ya hace `EEPROM.begin(16)`; cambiar a `begin(512)` (misma flash, no cambia offsets 0..7). `saveSeed` seguirá haciendo `commit()` del sector entero, lo que también persiste el reloj sin dañarlo.

Serial: `pollSerial` procesa un carácter por vez y los dígitos `1..9` son expresiones, así que la línea `T<digitos>\n` hay que capturarla antes:

```cpp
static char lineBuf[24]; static uint8_t lineLen = 0; static bool inT = false;
// dentro del while (Serial.available()):  int c = Serial.read();
if (inT) {
  if (c == '\n' || c == '\r') {
    lineBuf[lineLen] = 0; inT = false;
    if (lineLen == 1 && lineBuf[0] == '?') Serial.printf("[CLK] epoch=%lu sod=%lu day=%lu conf=%d drift=%lu boot=%d writes=%lu\n", (unsigned long)gClock.epoch(), (unsigned long)gClock.secondOfDay(), (unsigned long)gClock.day(), (int)gClock.confidence(), (unsigned long)gClock.driftPpm(), (int)gClock.bootKind(), (unsigned long)gClock.writes());
    else { auto r = gClock.sync(strtoull(lineBuf, nullptr, 10)); if (r.ok) Serial.printf("[SYNC] OK epoch=%lu err=%ld conf=%d drift=%lu\n", (unsigned long)gClock.epoch(), (long)r.errorS, (int)gClock.confidence(), (unsigned long)r.driftPpm); else Serial.println("[SYNC] ERR rango"); }
  } else if (lineLen < sizeof lineBuf - 1) lineBuf[lineLen++] = (char)c;
  continue;
}
if (c == 'T') { inT = true; lineLen = 0; continue; }
```
Conflicto: `t` minúscula ya es "otro color"; la `T` mayúscula está libre (verificar en el .ino). Si se pierde un `\n`, el modo `inT` queda abierto: añadir un tiempo límite de ~2 s.

## 9. Ajuste manual con 2 botones (ESPECIFICACIÓN, sin implementar)

Última opción: solo si `confidence() != SINCRONIZADA` y el usuario lo pide. Entrada: azul (+) y verde (cambiar de campo / confirmar). Combinación para entrar: mantener AMBOS 3 s (hoy ese combo no hace nada; verificar `comboDone` en el .ino).
1. Pantalla de "hora": ojos como medidor, sin texto. Hora = ojo izquierdo (0..11 como 12 marcas, el punto brillante da la hora), minutos = ojo derecho (pasos de 5 min). Alternativa de 2 pasos más simple: solo elegir **franja del día** (mañana 08:00, tarde 15:00, noche 21:00) con azul, verde confirma. Para el objetivo "noción del tiempo" la franja basta.
2. Azul corto = +1 paso; azul mantenido = repetición rápida; verde corto = siguiente campo; verde 2 s = guardar y salir; sin tocar 30 s = cancelar.
3. Efecto: `setManual(segundoDelDia)`; confianza ESTIMADA; escribe a flash una vez. Un aviso visual de confirmación (parpadeo lento) y nada de texto.
4. Seguridad: no puede disparar renacer ni apagado; mientras se ajusta, los comportamientos espontáneos se pausan.

## 10. Pendiente de contrastar (cuando existan 01 y 02)

- Si POWMAN conserva la cuenta en algún reposo (ligero/WFI, o dormant con otra fuente de despertar), usar `prepareSleep(true)` y se obtiene `BOOT_CONTINUO` y confianza intacta. Si ningún reposo la conserva, la noche cae siempre en `BOOT_HUECO_SUENO` y conviene pasar `sueñoEsperadoS` (calculado con `secondsUntil`).
- Nombre real de la API de POWMAN y existencia de registro scratch para la marca.
- Si el despertar por alarma POWMAN es posible: `rawMsUntil(h,m)` da los ms a programar.
- Revisar si `EEPROM.commit()` realmente reescribe sector completo (afecta la tabla de desgaste solo a favor o en contra por un factor constante, no al diseño).
