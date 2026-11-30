# 01. Investigación POWMAN / bajo consumo del RP2350 (agente A)

Fecha: 2026-11-29. Autor: agente A (investigador de bajo consumo). Solo investigación y análisis: no se tocó COM6, no se flasheó, no se editó `firmware/`.

Convención: **[HECHO]** = verificado con fuente citada (datasheet RP2350 `RP-008373-DS-4` descargado y leído en local, o código fuente del SDK incluido en Arduino-Pico 6.3.0). **[HIPÓTESIS]** = razonamiento probable que hay que confirmar en la placa.

Archivos que acompañan este informe (todos compilan con `arduino-cli`, FQBN `rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2`; **ninguno probado en placa**):

- `snippets/kiro_pstate_sleep.h` (receta A, reposo profundo P1.x con alarma y botón)
- `snippets/kiro_light_sleep.h` (receta B, reposo ligero con WFI, niveles L1 y L2)
- `snippets/test_powman_sleep/test_powman_sleep.ino` (banco de pruebas serie para el agente B; sobrescribe Kiro_Eyes si se sube)

---

## 0. Resumen en 10 líneas

1. **Por qué se detuvo (causa más probable)**: en DORMANT con `xosc_dormant()` se para el XOSC y todo `clk_ref`. El temporizador POWMAN solo sobrevive a DORMANT si su tick sale del **LPOSC** (el datasheet lo exige) y, según el propio SDK, además `clk_ref` debe pasarse al LPOSC para que el timer siga contando. Tu `goToSleep()` deja `clk_ref` en XOSC y no pone el timer en LPOSC. Además, el delta medido de 3,2 s coincide casi exacto con la pulsación larga de 3 s del botón azul, así que es posible que el timer no avanzara nada durante el sueño (ver sección 1).
2. **ROSC apagado no es la causa**: el LPOSC es independiente del ROSC (arranca solo con el dominio AON).
3. **Mejor estrategia para toda la noche y para batería baja**: **P1.7 de POWMAN** (núcleo apagado, alarma + botón como despertadores). El temporizador AON sigue contando con LPOSC. Consumo medido por Seeed en la propia XIAO RP2350: **53 µA** en la pila. Ocho horas cuestan unos 0,4 mAh.
4. El despertar de P1 es un **arranque completo** (setup() otra vez), no una continuación. Las variables en SRAM se pierden; sobreviven el timer y 8 registros `SCRATCH` de 32 bits.
5. **Segunda mejor**: reposo ligero con WFI y puertas de reloj (receta B). Mantiene todo (CPU, SRAM, pines, sin reinicio) a costa de mA en vez de µA (unos 2 a 7 mA).
6. **DORMANT en RP2350 no es "microamperios"**: el SDK mide 3,3 a 3,7 mA en Pico 2 con el modo LPOSC. El comentario de `goToSleep()` ("~microamperios") es falso para este chip y debe corregirse tras medir.
7. La deriva del LPOSC es el límite de precisión: ±1,5 % recortado de fábrica, pero ±14 % con temperatura y ±20 % con tensión de alimentación (tabla del datasheet). Se corrige bastante con autocalibración contra XOSC antes de dormir (sección 6.4).
8. Errata que importan: **E9** (fuga en pines con entrada habilitada a tensión intermedia, afecta al consumo dormido) y, con menos peso, E5 (abort DMA), E12 (USB), E30 (reboot con delay 0). No hay ninguna errata publicada sobre POWMAN, DORMANT o wake por GPIO.
9. No usar el API `pico_low_power` del SDK tal cual con Arduino-Pico: su objeto exige símbolos `__persistent_data_start__/end__` que el linker de Arduino-Pico no define. Las recetas replican su lógica llamando directo a `hardware_powman`, que sí está enlazado.
10. Lo primero que debe hacer el agente B: matriz de 4 pruebas cronometradas de DORMANT (sección 7.1) para confirmar la causa antes de cambiar nada.

---

## 1. Por qué el POWMAN se detuvo en DORMANT

### 1.1 Hechos verificados

| # | Hecho | Fuente |
|---|---|---|
| H1 | El temporizador AON tiene tres fuentes de tick de 1 kHz: LPOSC (por defecto tras reset), XOSC (vía `clk_ref`) y GPIO. | Datasheet 12.10.5, Tabla 1363 |
| H2 | "If relying on the AON Timer to wake from the DORMANT state, the AON Timer must run from the LPOSC or an external clock source." | Datasheet 6.5.3 |
| H3 | La fuente XOSC "is provided via the reference clock (clk_ref)". Con XOSC detenido, ese tick desaparece. Al apagar el núcleo (P1) el secuenciador revierte solo a LPOSC antes de que pare el XOSC, pero **eso no ocurre en DORMANT**, porque el núcleo sigue alimentado. | Datasheet 12.10.5.3 |
| H4 | "When the switched-core power domain is powered down or the device is in DORMANT mode, the on-chip 32 kHz LPOSC provides a clock to the power manager and a tick to the AON Timer." | Datasheet 8.1 (Clocks, Overview) |
| H5 | El LPOSC "starts automatically when the always-on domain is powered" y su salida se usa para secuenciar arranque y estados de bajo consumo. No depende de ROSC ni XOSC. | Datasheet 8.1.2.1 y 8.4 |
| H6 | `POWMAN.SEQ_CFG.USE_FAST_POWCK` = 1 por defecto: con el núcleo encendido, el reloj del power manager es `clk_ref` (no el LPOSC). Solo cuando el núcleo se apaga cambia al LPOSC "porque el reloj rápido deja de funcionar". | Datasheet 6.4, registro SEQ_CFG; texto de STATE.USING_FAST_POWCK |
| H7 | El SDK, para DORMANT con alarma en RP2350, **obliga** `DORMANT_CLOCK_SOURCE_LPOSC`: pone el timer en LPOSC (`powman_timer_set_1khz_tick_source_lposc()`), pone `clk_ref` en `LPOSC_CLKSRC` (32 kHz), `clk_sys` en ROSC (auxsrc), apaga XOSC y deja el ROSC en dormant; además deja habilitado `CLK_DEST_REF_POWMAN` en SLEEP_EN. Comentario literal del SDK: "clk_ref will be run from the LPOSC so that it continues running for the timer". | `pico-sdk/.../pico_low_power/low_power.c` (`low_power_setup_clocks_for_dormant`, `low_power_dormant_until_aon_timer`) y `low_power.h` |
| H8 | El SDK documenta que el DORMANT de RP2350 consume MÁS que el de RP2040 "porque RP2350 sigue corriendo clk_ref desde el LPOSC para el timer". | `low_power.h`, nota bajo la tabla de consumos |
| H9 | `aon_timer_start()` del SDK deja el timer en **XOSC**, no en LPOSC. Si el código de prueba arrancó el timer con ese camino (o con `powman_timer_set_1khz_tick_source_xosc`), la fuente era XOSC al dormir. | `pico_aon_timer/aon_timer.c` |
| H10 | `goToSleep()` actual (Kiro_Eyes.ino L152 a L176): `clk_ref`=XOSC, `clk_sys`=clk_ref, para adc/usb/peri, `pll_deinit`, `rosc` deshabilitado, `xosc_dormant()`. No toca la fuente del timer ni `SLEEP_EN`. | Lectura del código |

### 1.2 Hipótesis ordenadas por probabilidad

- **[HIPÓTESIS A, alta]** El timer estaba en **XOSC** al entrar en dormant (tras `powman_timer_set_1khz_tick_source_xosc` o por el estado heredado de pruebas anteriores). XOSC dormant lo detiene (H3, H2). Si en cambio estaba en LPOSC, ver B.
- **[HIPÓTESIS B, media]** Aunque el timer estuviera en LPOSC, el reloj del power manager es `clk_ref` mientras el núcleo está encendido (H6), y `clk_ref` se paró con el XOSC. El SDK trata `clk_ref=LPOSC` como obligatorio para que el timer continúe (H7). El datasheet no dice explícitamente qué parte del contador depende de `clk_pow`, así que esto es inferencia del código del SDK.
- **[HIPÓTESIS C, a descartar primero]** **Artefacto de medición**: el delta de 3,2 s es casi igual a la pulsación larga de 3 s (más 100 ms de `delay(100)` y 20 ms del `delay(20)` en `goToSleep()`). Si las lecturas "antes" y "después" se tomaron respecto al inicio de la pulsación, el timer pudo avanzar solo ese tiempo y no contar nada mientras dormía. Dato a pedir al agente B: ¿en qué instante exacto se leyó el "antes"?
- **[DESCARTADA]** "Dormant apaga el LPOSC": contradice H4 y H5. "ROSC apagado detiene el timer": el ROSC no alimenta al AON (H5).

### 1.3 Cómo arreglar DORMANT si se quisiera conservar (fragmento, no probado)

Replicar `low_power_setup_clocks_for_dormant(DORMANT_CLOCK_SOURCE_LPOSC)`:

```cpp
powman_timer_set_1khz_tick_source_lposc();                 // o _with_hz(medido)
clock_configure_undivided(clk_ref, CLOCKS_CLK_REF_CTRL_SRC_VALUE_LPOSC_CLKSRC, 0, 32 * KHZ);
uint32_t rosc_hz = rosc_measure_freq_khz() * KHZ;           // medir ANTES de cambiar clk_ref
clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
                          CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_ROSC_CLKSRC, rosc_hz);
clock_stop(clk_adc); clock_stop(clk_usb); clock_stop(clk_peri);
pll_deinit(pll_sys); pll_deinit(pll_usb);
xosc_disable();                                             // seguro: el sistema ya no lo usa
clock_dest_bitset_t keep = clock_dest_bitset_none();
clock_dest_bitset_add(&keep, CLK_DEST_REF_POWMAN);
clock_gate_sleep_en(&keep);
scb_hw->scr |= M33_SCR_SLEEPDEEP_BITS;
rosc_set_dormant();                                         // despierta por GPIO (dormant_wake) o alarma AON
// al despertar: rosc_restart(); restaurar compuertas y relojes (runtime_init_clocks + set_sys_clock_khz)
```

Nota: aun así consumiría mA (H8), por lo que **no es la mejor opción** (sección 5).

---

## 2. Estados de energía de POWMAN

### 2.1 Dominios [HECHO, datasheet 6.2]

| Dominio | Contenido | ¿Se puede apagar? |
|---|---|---|
| AON | Lógica siempre encendida: temporizador AON, secuenciador, `SCRATCH0..7`, `BOOT0..3`, wake por GPIO/alarma, LPOSC | No (mientras haya DVDD) |
| SWCORE | CPUs, bus, periféricos, USB, PLLs/clocks, XOSC, pads logic | Sí (estados P1.x) |
| XIP | Caché XIP 2x16 KB + Boot RAM 1 KB | Solo si SWCORE está apagado |
| SRAM0 | Bancos 0 a 3 (256 KB inferiores) | Sí |
| SRAM1 | Bancos 4 a 9 (resto + scratch X/Y) | Sí |

### 2.2 Estados `Pc.m` [HECHO, Tabla 507]

`c` = 0 núcleo encendido (P0.x, operación normal), 1 núcleo apagado (P1.x). `m` = bits XIP, SRAM0, SRAM1 (1 = apagado en el nombre del estado).

| Estado | Núcleo | XIP | SRAM0 | SRAM1 | Consumo típico del chip (Tabla 1692, 3,3 V, ambiente) |
|---|---|---|---|---|---|
| P0.0 | on | on | on | on | operación normal |
| P1.0 | off | on | on | on | VREG_VIN 128 µA, total 548 µW |
| P1.1 | off | on | off | on | 77 µA, 380 µW |
| P1.2 | off | on | on | off | 79 µA, 380 µW |
| P1.3 | off | on | off | off | 26 µA, 204 µW |
| P1.4 | off | off | on | on | 120 µA, 520 µW |
| P1.5 | off | off | off | on | 67 µA, 345 µW |
| P1.6 | off | off | on | off | 68 µA, 350 µW |
| **P1.7** | off | off | off | off | **19 µA, 188 µW** |

(Nota: la extracción del PDF perdió el símbolo de unidad en la tabla; las unidades µA y µW son deducidas y consistentes: 19+0,5+11+22+1+3,5 = 57 µA a 3,3 V = 188 µW. El total incluye IOVDD 11 µA, flash QSPI W25Q16 22 µA, USB_OTP 3,5 µA. Con todos los GPIO en pull-down interno y sin cargas externas.)

Transiciones válidas: P0.x a P1.y (salvo que una SRAM apagada se encendiera), P1.y a P0.x (salvo que una SRAM encendida se apagara). **P1 a P1 no existe.** Al apagar el núcleo hay que hacer `__wfi()` en ambos procesadores; STATE.WAITING sigue activo hasta entonces.

### 2.3 Qué persiste en P1.x [HECHO]

| Elemento | ¿Persiste? | Fuente |
|---|---|---|
| Temporizador AON (64 bit ms) y alarma | Sí, en LPOSC | Datasheet 12.10 |
| `POWMAN.SCRATCH0..7` (8 x 32 bit) | Sí. El SDK usa solo 6 y 7 en su API de Pstate; **0 a 5 libres**. No sobreviven a POR (apagado total/brownout de DVDD) | `low_power.c`; datasheet 6.4 |
| SRAM encendida | Retiene contenido (modo de bajo consumo automático) | Datasheet 6.2.3.1 |
| Pads: nivel de salida, pull-up/pull-down, IE | **Aislados y enganchados (latched)** al apagar el núcleo, y el aislamiento **no se libera solo** al despertar: lo libera el firmware al limpiar `GPIOx.ISO` (el SDK lo hace en `gpio_set_function`/`gpio_init`) | Datasheet 6.2.3.5; `hardware_gpio/gpio.c` L49 a L51 |
| Registros de CPU, periféricos, USB, relojes, PLLs, XOSC | No: se reinician; el despertar es un **arranque completo** vía bootrom | Datasheet 6.2.3, SDK `low_power_go_pstate` |
| Flash externa | Sigue alimentada (en la tabla, QSPI IOVDD 22 µA) y el bootrom reinicializa XIP | Tabla 1692 |

Con SRAM encendida se podría retener estado, pero el linker de Arduino-Pico no define zona `persistent` y crt0 borra `.bss/.data` en cada arranque. Para Kiro basta con los 32 bytes de SCRATCH + flash/EEPROM. **Se recomienda P1.7 (todo apagado)** porque es el más bajo y no se necesita retención.

### 2.4 Despertar [HECHO, datasheet 6.2.3.2 y `powman.c`]

- Hasta 4 wakes GPIO (`PWRUP0..3`): nivel alto/bajo o flanco, cualquier GPIO 0 a 47. `powman_enable_gpio_wakeup(num, gpio, edge, high)`. No se habilitan hasta que termina la secuencia de apagado.
- 1 wake por alarma: `powman_enable_alarm_wakeup_at_ms(ms_absolutos)`, resolución 1 ms. Si la alarma salta durante el apagado, el encendido arranca al terminar el apagado.
- Si hay un wake pendiente al pedir el estado, `powman_set_power_state()` devuelve `PICO_ERROR_PRECONDITION_NOT_MET` (STATE.REQ_IGNORED): p. ej. botón azul todavía pulsado con wake por nivel bajo. Hay que esperar a soltar (el test lo hace).
- Motivo del despertar: `POWMAN.LAST_SWCORE_PWRUP` (1 a 4 = GPIO, 6 = alarma, 0 = reset de chip) y `CHIP_RESET.HAD_SWCORE_PD`.
- `powman_configure_wakeup_state(sleep, wake)`: valida que se apaga el núcleo (P1) y se despierta en P0, y programa `SEQ_CFG` para las SRAM.
- `powman_set_debug_power_request_ignored(true)`: sin esto un depurador conectado impide dormir (no es el caso en Kiro, pero cuesta una línea).
- El SDK desbloquea el regulador con `VREG_CTRL.UNLOCK` para que pase a modo de bajo consumo (`prepare_for_pstate_change`); las recetas lo copian.

### 2.5 ¿Funciona con Arduino-Pico 6.3.0 sin romper USB ni flash?

- **[HECHO]** `libpico.a` de RP2350 incluye `hardware_powman`, `pico_aon_timer` y `pico_low_power` (verificado con `nm`). Los headers están en el include path (`core_inc.txt`).
- **[HECHO]** `memmap_default.ld` de Arduino-Pico **no** define `__persistent_data_start__/end__`. `low_power.c` los referencia, así que llamar a `low_power_*` (pull del objeto completo) probablemente falle al enlazar. Por eso las recetas no lo usan.
- **[HECHO]** Las recetas A y B compilan (`arduino-cli`, 57 KB flash) con el core 6.3.0.
- **[HECHO, fuente Seeed]** La wiki de la XIAO RP2350 publica un firmware de prueba (`powman_timer`, de pico-examples) con consumo medio de **53 µA** en el conector BAT. Fuente: https://wiki.seeedstudio.com/xiao_rp2350_arduino/ (la propia wiki dice que es una medición dependiente del instrumento, y que el IDE de Arduino "tiene problemas" con pico-extras).
- **[HIPÓTESIS]** USB: al apagar el núcleo el puerto USB desaparece; al despertar, Arduino-Pico re-enumera igual que tras un reinicio. Con cable conectado, el PC verá desconexión y reconexión (el mismo efecto que tu `rp2040.restart()`). Verificar.
- **[HIPÓTESIS]** Core 1: Arduino-Pico no lo usa salvo `setup1/loop1`. Si no se lanza, queda en el wait-for-launch del bootrom y debería contar como dormido. Si POWMAN se queda en `STATE.WAITING` sin pasar a CHANGING, es el primer sospechoso.
- **[RIESGO CONOCIDO]** Al despertar, el pin Q1 (GPIO5, DISP_PWR) estará aislado y enganchado en HIGH (pantalla apagada), pero `displayPower(true)` en `setup()` lo enciende. En un despertar "silencioso" (solo mirar la hora y volver a dormir) hay que evitar tocar `displayPower()` ni inicializar la pantalla. Detectar con `kiroWokeFromPstate()` al inicio de `setup()`.

---

## 3. Opciones de reposo ligero (el timer sigue y no hay reinicio)

### 3.1 Modos del SDK y qué reloj queda vivo [HECHO]

- **SLEEP** (`low_power_sleep_until_*`): `WFI` con `SLEEPDEEP`; las puertas de reloj se enmascaran con `SLEEP_ENx` solo mientras ambos procesadores duermen y el DMA está parado. Despierta con cualquier IRQ cuyo reloj siga habilitado. Para que la alarma AON despierte basta mantener `CLK_DEST_REF_POWMAN` (datasheet 6.5.6.1 `sleep_goto_sleep_until`). Todo el contexto se conserva.
- **DORMANT**: XOSC y ROSC parados (ver sección 1).
- **Pstate (P1)**: ver sección 2.

### 3.2 Corrientes de referencia

| Modo | Valor | Origen y condiciones |
|---|---|---|
| Pico 2, "Sleep" (clock gating, PLLs sin tocar) | 5,9 mA (VSYS 5,2 V) / 6,9 mA (3V3) | SDK `low_power.h`, test `low_power_test_simple` |
| Pico 2, "Dormant" (modo LPOSC) | 3,3 mA (VSYS) / 3,7 mA (3V3) | idem |
| Pico 2, Pstate, SRAM0 on | 0,25 mA (VSYS) / 0,14 mA (3V3) | idem |
| Pico 2, Pstate, XIP SRAM on | 0,22 / 0,10 mA | idem |
| Pico 2, Pstate, todas las SRAM off | 0,18 mA (VSYS) / **0,08 mA (3V3)** | idem |
| Pico 2, MicroPython `lightsleep()` 50 ms | 1,92 mA (1,56 mA directo a 3V3) | https://cs.stanford.edu/people/nick/low-power-pico (medición de tercero, otro firmware) |
| XIAO RP2350, P1 con alarma (pico-examples) | **53 µA en BAT** | wiki Seeed, citada arriba |
| Chip en P1.7, solo el chip | 57 µA a 3,3 V (188 µW) | Datasheet Tabla 1692 (deducción de unidades arriba) |

Las cifras Pico 2 incluyen los reguladores y la flash de esa placa, no de la XIAO. La XIAO añade el cargador/regulador de pila y el divisor GPIO19/GPIO29 (apagado en tu código).

### 3.3 Nuestro caso: reposo ligero con timer corriendo

El tick del `millis()` de Arduino-Pico sale de TIMER0 (alimentado desde `clk_ref`, no de los PLLs), así que bajando solo la CPU y los PLLs el `millis()` seguiría contando. Pero si se usan puertas de reloj SLEEP_EN que paren TIMER0, `millis()` se detiene durante el sueño; **no importa si el reloj maestro de Kiro es POWMAN** (diseño recomendado, informe 03).

| Nivel | Qué hace | Estimación | Riesgo |
|---|---|---|---|
| L0 | `__wfi()` simple sin tocar nada, CPU a 250 MHz | decenas de mA (MicroPython: 21,9 mA con `sleep_ms`) [HIPÓTESIS para Arduino-Pico: del mismo orden] | Ninguno |
| **L1** (`kiroLightSleep`) | `SLEEP_EN` solo `CLK_REF_POWMAN` + IRQ de alarma/GPIO, PLLs intactos | **5 a 7 mA** [HECHO como medición SDK en Pico 2, HIPÓTESIS que aplica a XIAO] | Bajo: nada que restaurar |
| **L2** (`kiroLightSleepSlow`) | L1 + `clk_sys/ref` a XOSC 12 MHz + PLL sys/usb apagados durante el sueño, restaurados con `runtime_init_clocks()` + `set_sys_clock_khz()` | **1,5 a 2,5 mA** [HIPÓTESIS, extrapolada de MicroPython lightsleep 1,6 a 1,9 mA] | Medio: cae el USB serie, hay que reconfigurar SPI/peri y reabrir Serial |
| Dormant LPOSC (sección 1.3) | ver arriba | 3,3 a 3,7 mA [HECHO SDK/Pico 2] | Medio-alto: peor que L2 y sin ventaja |

Importante: al ser más caro que P1 en dos o tres órdenes de magnitud, el reposo ligero solo se justifica si algo exige **no reiniciar** (por ejemplo mantener la animación de ojos cerrados en pantalla). Para la noche con pantalla apagada, es mejor P1.

Efecto lateral conocido de RP2350 [HECHO de tercero, MicroPython issues]: en lightsleep el reloj del perro guardián (`CLOCKS_SLEEP_EN1_CLK_SYS_WATCHDOG`) se apaga y el watchdog no cuenta mientras se duerme. Kiro_Eyes no usa watchdog; si se activara, ojo con ello.

---

## 4. Erratas del RP2350 relevantes (Apéndice D del datasheet RP2350 `RP-008373-DS-4`)

[HECHO] La lista completa del apéndice se revisó (E1 a E31). **Ninguna errata publicada describe fallos en POWMAN, en el AON timer, en DORMANT, en SLEEP ni en el wake por GPIO.** Las relevantes de forma indirecta:

| Errata | Resumen | Afecta a | Relevancia para Kiro |
|---|---|---|---|
| **RP2350-E9** | Fuga elevada (hasta ~120 µA por pad, mantiene el pad en ~2,2 V) en GPIO 0 a 47 con **entrada habilitada** y tensión en la región indefinida. El pull-down interno NO basta; el pull-up sí. Apagar IE quita la fuga. Corregida en A3 (silicio) | A2 (A3 y A4 corregidas) | **ALTA para consumo dormido.** Los pines con entrada habilitada y tensión intermedia (divisor VBAT de GPIO26 con 100k/100k que lee ~1,9 V; botones sin pull-up; líneas flotantes) pueden sumar 100 µA cada uno, más que todo el chip en P1.7. Mitigación: antes de dormir `gpio_set_input_enabled(pin,false)` en pines sin uso o analógicos; botones con pull-up (OK por la errata). Leer la revisión del chip (`SYSINFO.CHIP_ID.REVISION`) para saber si aplica. Ya la viviste con las pruebas de pull-down del 28-nov |
| RP2350-E3 | En QFN-60 `GPIO_NSMASK` controla registros PADS equivocados | A2, solo QFN-60 (la XIAO RP2350 es RP2350A QFN-60) | Baja: solo si hubiera código no seguro (Non-secure). Arduino-Pico corre en Secure |
| RP2350-E5 | CHAIN_TO y CHAN_ABORT interactúan mal en DMA activos | todas | Media: para dormir hace falta DMA idle. `pushWait()` ya espera con tiempo límite; no abortar canales justo antes de dormir |
| RP2350-E12 | Sincronización insuficiente de señales de estado USB (mitigada en A3) | A2, A3, A4 (mitigada A3) | Baja-media: re-enumeración USB tras despertar de P1 |
| RP2350-E30 | `reboot()` del bootrom falla con `delay_ms == 0` (usar 1) | A2, A3, A4 | Baja: solo si se usa `rom_reboot` directo. `rp2040.restart()` funciona (probado) |
| RP2350-E4 | SBA del debug queda bloqueado con core 1 en sueño | **solo RISC-V** (Hazard3) | Ninguna en ARM |
| RP2350-E2, E8, E11, E16 a E29 | Spinlocks, DMA chain, XIP cache, OTP, seguridad de boot, etc. | varios | Ninguna para estas rutas |

[HECHO, no es errata] El SDK 2.x incluye `runtime_init_rp2350_sleep_fix` (en `low_power.c`) que hace un WFI "ficticio" tras arranque por watchdog; no tiene número de errata en este datasheet. No se enlaza si no se usa `low_power.c`.

---

## 5. Ranking de estrategias

Criterios: probabilidad de que funcione a la primera, consumo, riesgo de romper la criatura/USB/pines, esfuerzo.

### 5.1 Mantener el tiempo durante una noche de unas 8 h

| # | Estrategia | Consumo (8 h) | Viabilidad | Riesgo | Veredicto |
|---|---|---|---|---|---|
| **1** | **A: P1.7 + alarma de amanecer + botón** (timer en LPOSC, despertar = arranque con `kiroWokeFromPstate()`) | ~0,05 mA, ~0,4 mAh | Alta: patrón oficial del SDK y ejemplo de Seeed (53 µA) | Medio-bajo: reinicio completo, hay que reinterpretar el arranque; E9; USB cae | **Recomendada** |
| **2** | **B-L2: reposo ligero** XOSC 12 MHz sin PLLs, despertar por alarma/botón, sin reinicio | ~2 mA, ~16 mAh (estimado) | Alta | Medio: relojes, SPI, USB | Alternativa si hay que conservar RAM/pantalla |
| 3 | B-L1: solo clock gating | ~6 mA, ~48 mAh (hecho SDK) | Muy alta | Bajo | Útil como paso intermedio de pruebas |
| 4 | DORMANT con receta LPOSC del SDK (sección 1.3) | ~3,5 mA, ~28 mAh (hecho SDK) | Media | Medio-alto | Peor que 2, no vale la pena |
| 5 | DORMANT actual con XOSC (tu `goToSleep()`) | n/a | **Descartada**: el timer no cuenta (sección 1) | | Solo "apagado manual", sin reloj |
| 6 | Ajuste manual con botones | 0 | Siempre | Molesta a Alessandro | Última opción, como pidió |

### 5.2 Apagado por batería baja (deep sleep con el reloj corriendo)

| # | Estrategia | Notas |
|---|---|---|
| **1** | **A: P1.7, wake solo por botón azul** (sin alarma, o alarma lejana para guardar hora en flash) + guardar `epoch_de_entrada` en flash antes de dormir | 53 µA a 8 h = 0,4 mAh; a 30 días = unos 38 mAh. Cabe en cualquier LiPo de 100 mAh o más (capacidad real de la pila: no la conozco; el agente D debe cuadrarlo) |
| 2 | Variante: despertar por alarma cada 6 a 12 h solo para tomar la tensión de pila (ADC) y volver a dormir | Solo si el agente D quiere decisión adaptativa. Cada despertar cuesta un arranque (decenas de ms a 250 MHz; mejor bajar a 12 MHz XOSC al inicio) |
| 3 | B-L2 | No: mA, agota la pila en días. No usar para batería baja |

**Límite físico del reloj en P1**: el regulador interno necesita VREG_VIN mínimo de 2,7 V según datasheet; si la pila cae por debajo (o salta un brownout) se pierde TODO el dominio AON y el timer vuelve a 0 [HECHO: SCRATCH no sobrevive a POR]. Por eso el apagado por batería baja debe ocurrir con margen (el agente D define el umbral) y debe haber un plan B: si en el arranque `powman_timer_is_running()` es falso y no es primer arranque, se usa el `epoch_de_entrada` de flash y se marca "tiempo desconocido durante el apagón" (Kiro puede mostrarse desorientado, en carácter).

---

## 6. Recetas de código

Ambas reutilizan el mismo reloj base (POWMAN). Las funciones están completas en los archivos `snippets/`.

### 6.1 Receta A: P1.7 con alarma y botón (`snippets/kiro_pstate_sleep.h`)

Uso en `Kiro_Eyes.ino` (sin ejecutarlo todavía; el agente C/lead lo integra):

```cpp
#include "kiro_pstate_sleep.h"

void setup() {
  bool fromP1 = kiroWokeFromPstate();      // PRIMERA línea útil: antes de tocar pantalla/pines
  kiroTimerBegin(/*startMs si es primer arranque*/ 0);
  if (fromP1) {
    kiroAfterPstateWake();                  // limpia wakes y vuelve el timer a XOSC (preciso despierto)
    uint8_t src = kiroLastPwrupSource();    // 1..4 botón/GPIO, 6 alarma
    if (src == 6 /*alarma*/ && !esHoraDeDespertar()) { prepararPinesYDormirOtraVez(); }
  }
  // ... resto del setup() como hoy; displayPower(true) solo si hay que mostrar algo
}

void goToSleepNight(uint64_t wakeAtMs /*ms POWMAN absolutos*/) {
  // Pantalla: SLPIN + Q1 off + lineas SPI a LOW + GPIO19 LOW (como tu goToSleep actual)
  gpio_set_input_enabled(26, false);        // VBAT_DIV (E9): sin entrada con tension intermedia
  gpio_set_input_enabled(29, false);        // ADC bateria XIAO
  pinMode(BTN_BLUE, INPUT_PULLUP);          // pull-up conservada por el aislamiento de pads
  while (digitalRead(BTN_BLUE) == LOW) delay(10);
  int rc = kiroPstateSleep(wakeAtMs, BTN_BLUE, /*activeLow=*/true, /*lposcHz=*/lposcCalibHz());
  // Si vuelve, NO durmio: rc = PICO_ERROR_*. Reintentar o seguir despierto.
}
```

Pasos internos (en el archivo): `powman_disable_all_wakeups` → timer a LPOSC (calibrado) → `powman_set_debug_power_request_ignored(true)` → `powman_configure_wakeup_state(NONE=P1.7, P0.0)` → `BOOT0..3 = 0` → desbloquear VREG → `powman_enable_alarm_wakeup_at_ms` y `powman_enable_gpio_wakeup(0, gpio, nivel, activo)` → `powman_set_power_state(P1.7)` → `__wfi()` en bucle.

Puntos delicados:
- **No usar SCRATCH6 y 7** si algún día se enlaza `low_power.c`; hoy libres. Layout sugerido (para el agente C): SCRATCH0 magic+versión, 1 y 2 epoch_de_entrada (lo, hi), 3 ms POWMAN de entrada, 4 factor de calibración (ppm con signo), 5 banderas (motivo del sueño: noche, batería baja).
- La **hora del timer ya es la verdad al despertar**: no hay que sumar nada. Solo hay que compensar deriva con el factor de la sección 6.4.

### 6.2 Receta B: reposo ligero (`snippets/kiro_light_sleep.h`)

```cpp
#include "kiro_light_sleep.h"
// L1: seguro (mantiene PLLs), útil para primeras pruebas y para "microsiestas" mientras Kiro duerme con la pantalla apagada
bool byBtn = kiroLightSleep(kiroNowMs() + 10000, BTN_BLUE);   // 10 s o botón
// L2: baja a XOSC 12 MHz sin PLLs y restaura. Requiere pushWait() antes y reabrir Serial después
pushWait();
byBtn = kiroLightSleepSlow(kiroNowMs() + 60000, BTN_BLUE);
```

El despertar continúa en la línea siguiente, sin reinicio. Tras L2 hay que verificar: frecuencia de CPU (`clock_get_hz(clk_sys)`), `clk_peri` (el firmware lo reasigna en `setup()`), SPI de pantalla (si hay pantalla encendida: no usar L2) y `Serial.begin(115200)` (el USB cae).

### 6.3 Reloj base POWMAN compartido por A y B

```cpp
kiroTimerBegin(startMs);   // arranca si no corre; despierto = XOSC; antes de dormir se pasa a LPOSC
uint64_t ms = kiroNowMs(); // powman_timer_get_ms()
```

El SDK cambia la fuente con sincronización y descuenta como máximo 2 periodos del reloj nuevo (167 ns a XOSC, 62 µs a LPOSC). Despreciable.

### 6.4 Autocalibración del LPOSC (para reducir la deriva)

Datos [HECHO]: LPOSC inicial ±20 % (26,2 a 39,3 kHz), recortable a ±1,5 % con el campo TRIM; **deriva con temperatura ±14 % y con tensión ±20 %** (datasheet 8.4.1). El `powman_timer_get_lposc_calib_freq()` del SDK usa el valor medido en fábrica a tensión y temperatura de calibración (tu +1 % observado es compatible con esto).

Propuesta [HIPÓTESIS, el agente B debe validarla]: justo antes de dormir (Kiro "bosteza" 20 a 30 s), correr el timer en LPOSC y compararlo con `time_us_64()` (XOSC):

```cpp
// en la prueba 'c <s>' de test_powman_sleep.ino
uint64_t p0 = kiroNowMs(), u0 = time_us_64();
delay(30000);
double ratio = (double)(kiroNowMs() - p0) * 1000.0 / (double)(time_us_64() - u0);   // >1: LPOSC va rápido
// guardar ratio en SCRATCH4 (ppm); al despertar: dormidoReal_ms = dormidoPowman_ms / ratio
```

Resolución con 30 s: 1 ms / 30 s = 0,003 %. Corrección en software, no hace falta reescribir registros de frecuencia. No corrige el cambio de temperatura durante la noche (la pila se descarga y el chip se enfría): por eso el error residual esperable es del orden del 1 % (unos 5 min en 8 h) y es lo que Alessandro aceptó ("noción del tiempo").

---

## 7. Pasos de prueba para el agente B (en la placa)

### 7.1 Confirmar la causa del paro en DORMANT (30 min, usa tu `goToSleep()` actual con un contador)

Matriz mínima. Para cada caso: cronometrar con el PC, leer `powman_timer_get_ms()` antes y justo después de despertar, y la bandera `USING_LPOSC/USING_XOSC` del registro `TIMER`. Despertar con el botón a tiempos conocidos (60 s y 180 s). **Anotar en qué instante se toma la lectura "antes" (no la pulsación).**

| Caso | Fuente del timer | `clk_ref` al entrar | Resultado esperado si H-A | si H-B |
|---|---|---|---|---|
| 1 | XOSC | XOSC (`goToSleep` actual) | delta ≈ lo que estuvo despierto | igual |
| 2 | **LPOSC** | XOSC | **cuenta** | **no cuenta** |
| 3 | LPOSC | LPOSC (receta 1.3) | cuenta | cuenta |
| 4 | XOSC | LPOSC | no cuenta | no cuenta |

El caso 2 distingue A de B. Si en el 2 cuenta, basta con `powman_timer_set_1khz_tick_source_lposc()` antes de `xosc_dormant()`. Si el delta del caso 1 vuelve a ser ~3,2 s con espera de 60 s, A o B confirmadas y C descartada.

### 7.2 Receta A (P1.7)

1. Subir `test_powman_sleep.ino` con la pantalla desconectada (o Q1 off). Anotar `chip_reset` y la revisión del chip (`SYSINFO.CHIP_ID`) para saber si aplica E9.
2. `z` (timer a 0). `a 600`: debe dormir 10 min y despertar por alarma (`src=6`, `fromP1=1`). Comparar delta powman con el reloj del PC; esperar entre -1,5 % y +3 %.
3. `a 3600` y botón azul a los 15 min: `src=1`, el timer debe marcar 900 s ± 2 %.
4. Pulsar el botón azul **antes** de llamar (wake pendiente): debe devolver `rc=PICO_ERROR_PRECONDITION_NOT_MET` y NO dormir.
5. Verificar con USB conectado: el puerto debe reaparecer solo tras despertar.
6. Medir corriente en BAT (multímetro en serie, pila sola, con el cargador desconectado): esperar ~50 µA. Si da más de ~300 µA, buscar pines flotantes (E9), el divisor GPIO19/GPIO29 o el LED de carga.
7. Confirmar que el pin 5 (Q1) NO parpadea (osciloscopio/LED) en un despertar sin pantalla.
8. Repetir 10 ciclos seguidos para ver que el core 1 y el regulador no se atascan (`STATE.WAITING`).

### 7.3 Receta B (L1 y L2)

1. `l 10` (L1): el delta de powman debe ser 10 s; el delta de `millis()` puede ser 0 (gated, normal); botón debe despertar en menos de 1 ms.
2. Medir corriente: esperar 5 a 7 mA. `L 10` (L2): esperar 1,5 a 2,5 mA, `clock_get_hz(clk_sys)` = 250 MHz después, el USB serie puede requerir reabrir el puerto.
3. En L2 verificar que SPI de pantalla funcione después (reinit de pantalla) y que `micros()` siga monótono.

### 7.4 Autocalibración y deriva

1. `c 30` repetido 5 veces con la placa fría y caliente: variación de `ratio`.
2. Noche real con A: entrar con calibración, despertar a 8 h por alarma y comparar con el PC. Registrar temperatura ambiente y tensión de pila.

### 7.5 Criterios de aceptación sugeridos

- Error del reloj tras 8 h dormido: menos de ±2 % (unos 10 min). Menos de ±5 % se acepta como "noción del tiempo".
- Corriente dormido con pila: menor a 0,3 mA (objetivo ~0,05 mA).
- La criatura guardada se conserva y no renace en ningún despertar.
- El botón azul despierta siempre en menos de 1 s.

---

## 8. Preguntas abiertas / no verificado

1. **[NO VERIFICADO]** Qué fuente tenía el timer al dormir en la prueba que dio 3,2 s (sección 1.2). Hay que repetir con la matriz 7.1.
2. **[NO VERIFICADO]** Revisión del silicio de la XIAO RP2350 (A2 vs A3/A4). Determina si E9 aplica en pines flotantes.
3. **[NO VERIFICADO]** Si el aislamiento de pads conserva el pull-up del botón en P1.7 en esta placa (el datasheet dice que el control de pads queda enganchado; falta confirmarlo con un wake real por botón).
4. **[NO VERIFICADO]** Capacidad de la pila y consumo de la XIAO fuera del chip (cargador, regulador): lo cuadra el agente D.
5. **[NO VERIFICADO]** Cuánto tarda el arranque tras un despertar P1 en Arduino-Pico (bootrom + `init()` + `setup()`), relevante si se quiere despertar muchas veces por noche.
6. Corrección de documentación: el comentario de `goToSleep()` en `Kiro_Eyes.ino` L148 a L150 dice que DORMANT consume "microamperios". En RP2350 con SWCORE encendido es del orden de mA. (No se editó el firmware; es una nota para integrar.)

## 9. Fuentes

- Datasheet RP2350 `RP-008373-DS-4`: https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008373-DS-4-rp2350-datasheet.pdf (secciones 6.2, 6.4, 6.5, 8.1, 8.4, 12.10, 14.9.7.2, Apéndice D).
- SDK en Arduino-Pico 6.3.0: `pico-sdk/src/rp2_common/pico_low_power/low_power.c` y `include/pico/low_power.h`, `hardware_powman/powman.c` y `powman.h`, `pico_aon_timer/aon_timer.c`, `hardware_xosc/xosc.c`, `hardware_rosc/rosc.c`.
- Seeed XIAO RP2350 wiki (53 µA con `powman_timer`): https://wiki.seeedstudio.com/xiao_rp2350_arduino/
- Medición de terceros, MicroPython `lightsleep()` en Pico 2: https://cs.stanford.edu/people/nick/low-power-pico
- Issue de Arduino-Pico sobre deep sleep RP2350 (abierto, relacionado con PR #2620): https://github.com/earlephilhower/arduino-pico/issues/2528
- Notas de erratum E9 y revisión A4: https://hackaday.com/2025/07/31/raspberry-pi-rp2350-a4-stepping-addresses-e9-current-leakage-bug
