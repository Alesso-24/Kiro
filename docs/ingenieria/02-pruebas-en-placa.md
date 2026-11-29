# 02. Pruebas en placa: continuidad del reloj durante el reposo

Fecha: 2026-11-29. Placa Kiro v1 (XIAO RP2350, COM6), core Arduino-Pico 6.3.0, pantalla SIN energía durante las pruebas (DISP_PWR en HIGH), solo USB. Sin medidor de corriente: **no se midió consumo** (nada de mA o uA aquí es medido).

## Método (medido)
- Sketch de pruebas: `firmware/Pruebas_Sueno/sueno/sueno.ino` (comandos por serial, p. ej. `P60`). Script: `herramientas/serial/sueno_medir.py` (reabre COM6 tras cada desconexión, marca la hora de la PC en cada línea).
- Antes de dormir se guardan en los scratch del POWMAN (`scratch[0..4]`) el tipo de prueba, `pm` inicial, `millis` inicial, duración y `pm` final. Tras el despertar la línea `[B] boot` los imprime.
- Referencia de tiempo: `time.time()` de la PC. El jitter de la PC en las marcas es de unos 0.3 s, así que la deriva es fiable a ~0.3 % en pruebas de 60 s y ~0.2 % en 180 s.
- Integridad de flash: CRC32 de los últimos 4 KB (zona de la EEPROM/semilla) leído por XIP, solo lectura. **Idéntico (8da151af) en todos los arranques.** No se escribió ni borró nada.

## Hallazgo clave: el POWMAN adelanta 1.1 %, con cualquier estrategia
Medido contra la PC y contra `millis()` (que coincide con la PC a ~0.3 %): en marcha normal +0.9 % (5044 ms por 5000), en reposo ligero con latidos de 10 s +1.12 % (pm 50000 vs PC 49.3 s), en el resto +0.8 a +1.1 %. Es un error **constante y de signo fijo** (el reloj va rápido), de modo que se puede corregir por software con un factor ~0.989 (no se midió su dependencia de temperatura: **supuesto**, el LPOSC deriva con la temperatura). Extrapolación (supuesto, lineal): 8 h con 1.1 % = ~5.3 min de error; con el factor corregido quedaría el residuo por temperatura.

## Tabla de estrategias

| # | Estrategia (cmd) | ¿Mantiene el reloj? | Duración / deriva medida | Cómo despierta | Riesgos / notas |
|---|---|---|---|---|---|
| 1a | Reposo ligero: clk_sys 12 MHz (XOSC), PLL sys apagada, ROSC apagado, WFI, **USB encendido** (`L60`) | Sí (pm y millis siguen) | 60 s, pm +1.1 % vs PC | Timer repetido de 1 s; USB sigue vivo (llegan los latidos durante el sueño) | Con USB activo el WFI se despierta cada ms por SOF: el ahorro real es solo el reloj bajo. Útil solo con USB conectado |
| 1b | Igual, **sin USB** (clk_usb y PLL USB apagados) (`U120`) | Sí | 120 s, pm +1.1 % vs PC | Timer de 1 s | Reloj siempre vivo; CPU despierta 1 vez por s. Corriente: no medida |
| 2a | **Power-state sleep** POWMAN: SWCORE y XIP off, **SRAM encendida**, alarma POWMAN (`P60`) | **Sí** | 60 s, alarma a +60000 ms exactos en pm; +1 % vs PC | Alarma POWMAN (más respaldo botón azul GPIO0, no probado) | Arranque en frío del bootrom (el sketch arranca de cero; `chip_reset=02000000`). Scratch intactos |
| 2b | Power-state sleep, **todo apagado** (SRAM0/1 off) (`Q180`) | **Sí** | 180 s, +0.8 % vs PC | Alarma POWMAN | Igual que 2a; SRAM se pierde (no importa, el firmware arranca de cero). Es la opción de menor consumo esperable (supuesto) |
| 3a | **Dormant ROSC** con clk_ref=LPOSC, clk_sys=ROSC aux, PLL y XOSC apagados, solo CLK_REF_POWMAN con clock gating (`D60`) | **Sí** | 60 s; despertó en el pm pedido (fin marcado a +60004 ms) | Alarma POWMAN (respaldo botón azul dormant IRQ, no probado) | Hay que reiniciar al despertar (`rp2040.restart()`): el reloj queda en 32 kHz hasta entonces |
| 3b | Igual, sin clock gating (`X60`) | Sí | 60 s, despertó en el pm pedido | Alarma POWMAN | Igual que 3a |
| 3c | Deep sleep (SLEEPDEEP + WFI) con clk_ref=LPOSC, gating a solo POWMAN, sin dormant de oscilador (`K60`) | Sí | 60 s, +1.1 % vs PC | Alarma POWMAN (IRQ) | Igual que 3a |
| 4 | `goToSleep()` actual: clk_ref a XOSC y `xosc_dormant()` | **No** (medido antes: delta 3.2 s tras minutos) | n/a | Solo GPIO0 (botón) | **No repetido** hoy: sin usuario para apretar el botón y xosc_dormant no despierta por alarma (supuesto). Ver causa probable abajo |

## Causa probable de que el dormant actual perdiera el reloj (hipótesis, no probada)
En las pruebas 3a/3b/3c el reloj de referencia `clk_ref` se pasó a **LPOSC (32 kHz)** y se mantuvo el reloj del POWMAN (`CLK_REF_POWMAN`). En `goToSleep()` actual `clk_ref` queda en XOSC y XOSC se detiene en dormant, es decir, el reloj que alimenta al POWMAN desaparece. Lo medido es que con clk_ref en LPOSC el temporizador sigue (3 variantes); que sea la causa del fallo anterior es una **inferencia**, no se aisló. Probarlo exige el botón (xosc_dormant solo despierta por GPIO).

## Pregunta 3: ¿el botón es la única vía de despertar?
No. Medido: la alarma POWMAN despierta desde power-state sleep (SWCORE off), desde dormant ROSC con clk_ref=LPOSC y desde deep sleep con gating. El despertar por GPIO0 (botón) queda como segunda vía por configuración (`powman_enable_gpio_wakeup` en P/Q y `gpio_set_dormant_irq_enabled` en D/X) pero **no se probó** pulsándolo. Para el apagado manual por botón basta con usar la variante P/Q con alarma lejana (p. ej. 12 h) y GPIO de respaldo; falta verificar el despertar por GPIO en el power-state (supuesto, requiere a Alessandro).

## Pregunta 4: enumeración USB y primera línea serial (medido)
- Tras un despertar con reinicio, la PC ve reaparecer COM6 en **0.35 a 0.49 s** desde que Windows nota la caída (en 5 pruebas: 0.35, 0.36, 0.41, 0.43, 0.43, 0.49 s).
- Windows tarda en notar la ausencia de la placa dormida: en 2a/2b/3x/1b el puerto "desaparece" de la lista justo al despertar (no al entrar a dormir), así que la PC no necesita lógica especial: se reabre el puerto al reaparecer.
- La primera línea que lee el script (abriendo con DTR) llegó 0.2 s después de reabrir. En el sketch el arranque espera `Serial` (DTR) y la línea `[B] boot` ya sale con `millis` ~380 a 460 ms. **La línea `[B] serial_listo_a` se perdió siempre** (se imprime justo al abrir el puerto): para sincronizar con el PC, el firmware debe imprimir el estado de reloj en la primera línea tras DTR y repetirla ~0.5 s después.
- Tras power-state sleep el arranque es en frío (bootrom, `millis` vuelve a 0): hay que reconstruir la hora desde el POWMAN, nunca desde `millis`.

## Pregunta 2: persistencia tras power-state sleep (medido)
- Timer POWMAN: corre, sin pérdida (`tick_run=1` en todos los arranques; sin reinicializar).
- Scratch registers `scratch[0..4]`: persisten (en P y Q; en Q también con SRAM apagada). No se tocaron `scratch[6..7]` (los usa el SDK low-power).
- Flash/EEPROM: CRC de los 4 KB finales idéntico antes y después de todas las pruebas.
- USB/serial vuelve solo (ver arriba), sin intervención.
- Estado de energía al volver: `0xf` (todo encendido).

## Recomendación
1. **Para dormir de noche con reloj**: power-state sleep POWMAN (variante 2b, SRAM apagada, o 2a si se quiere conservar RAM) con alarma de despertar periódica (cada 5 a 15 min, para recalibrar y decidir) y GPIO0 como respaldo. Es la que menos energía debería usar (supuesto, falta medirla) y es la que más cómodamente conserva scratch + timer. En el despertar se reconstruye todo desde scratch y flash.
2. **Antes de agotar la batería**: misma estrategia con alarma larga; guardar en scratch el pm de entrada para saber cuánto se durmió.
3. **Corrección de deriva**: multiplicar los ms del POWMAN por ~0.989 (medido +0.8 a +1.1 %). Anotar la sincronización con USB cuando haya PC.
4. Descartar el `xosc_dormant` actual para dormir con reloj. Conservarlo solo si se acepta perder el tiempo (o corregirlo con clk_ref=LPOSC y alarma, ver 3a).
5. Pendiente (no hecho aquí): medir corriente real de cada estrategia con multímetro en serie (batería sola), medir deriva con temperatura distinta, y probar el despertar por botón en el power-state.

## Estado de la placa
Se dejó con el firmware de producción `Kiro_Eyes` (freq=250, Optimize2). Verificado por serial 5 s: líneas `[PERF] 60 fps`, sin 'renacer'. No se tocaron la EEPROM ni los botones.

## Archivos
- `firmware/Pruebas_Sueno/sueno/sueno.ino` (banco de pruebas)
- `herramientas/serial/sueno_medir.py` (medición contra la PC)
