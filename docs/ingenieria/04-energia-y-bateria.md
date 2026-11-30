# 04. Energía y batería de Kiro

Autor: ingeniero de energía y batería (equipo de 5). Fecha: 2026-11-29. Solo análisis de gabinete: no se tocó COM6, no se flasheó y no se editó `firmware\`. **No hay ninguna medición de corriente propia**: toda cifra lleva su etiqueta.

- **DATASHEET**: viene de un datasheet o de un registro del SDK instalado (`pico-sdk 6.3.0`, arduino-pico).
- **FUENTE WEB**: la dice una página citada al final, con su nivel de confianza.
- **ESTIMACION**: la calculo yo a partir de rangos típicos de la clase de dispositivo. Hay que validarla con el multímetro (sección 7).

## 0. Lo que más importa (resumen)

1. **Con pantalla encendida Kiro dura horas, no días**: ~65 mA típicos (ESTIMACION; rango 45 a 90). Con una pila de 250 mAh son ~3 h de pantalla. La pantalla GC9A01 de 7 pines no tiene pin de luz de fondo: la luz está siempre encendida y es el mayor consumidor después del RP2350 a 250 MHz.
2. **Una noche de 8 h con pantalla apagada y reposo ligero cuesta ~22 mAh típicos** (rango 8 a 44 mAh, ESTIMACION). Cabe con holgura en cualquiera de las cuatro capacidades, siempre que se empiece la noche con más de ~30 % de carga.
3. **Riesgo no medido, de primer orden: la fuga de la red D3 (gate de Q1) a GND de ~3 a 5 kΩ.** Para apagar el display el firmware manda D3 a ALTO (3.3 V). Si esa fuga es resistiva a 3.3 V, gastaría 0.7 a 1.1 mA, **tanto de noche como en deep sleep** (los GPIO conservan su nivel en DORMANT). Eso multiplicaría por 5 o más la corriente de reposo profundo. Las lecturas del multímetro fueron a menos de 0.5 V y la fuga parece no lineal (el gate flota a ~1.1 V, no a 0.1 V como saldría de un divisor 100 kΩ / 4 kΩ), así que hoy es **desconocido**. Es la medición M5 de la sección 7 y la más urgente.
4. **La capacidad de la pila no se conoce.** `docs/02-hardware.md` la lista como "Unit 60-20-35, 400 mAh", pero la designación 602035 suele corresponder a celdas de ~250 mAh (ESTIMACION por convención de dimensiones: 6.0 x 20 x 35 mm). **Pregunta para Alessandro: ¿qué dice la etiqueta de la pila (mAh, Wh, marca)? Si no dice nada, la medición M10 la determina con una descarga.**
5. **La lectura de batería se infla cerca de 3.4 V** (sección 4.2). Los umbrales de esta guía son sobre lectura, no sobre voltaje real, y hay que calibrarlos (M8).
6. **Umbrales recomendados** (lectura filtrada y compensada): aviso 3.50 V (sale a 3.56), guardar hora y dormir 3.40 V (sale a 3.47), no despertar sin cargar 3.33 V, piso absoluto 3.20 V.

## 1. Presupuesto de corriente por estado

Convenciones: corriente **tomada de la pila** (≈ corriente de carga a 3.3 V, porque el LDO de 3.3 V es lineal; ver 1.4). "mín/típ/máx" son rangos de incertidumbre, no de dispersión de producción.

### 1.1 RP2350

| Estado | mín | típ | máx | Etiqueta y fuente |
|---|---|---|---|---|
| Activo 250 MHz (2 núcleos disponibles, uno trabajando, SPI 41.7 MHz + DMA, vreg al valor del core) | 30 mA | 40 mA | 55 mA | ESTIMACION. El datasheet del RP2350 no publica una tabla de corriente por frecuencia que yo haya podido citar; la clase Cortex-M33 de esta familia ronda decenas de mA a 150 a 250 MHz. Pico 2 medida por terceros: 20 a 30 mA a 150 MHz (referencia vaga, no verificada). Overclock a 250 MHz sube además el vreg. |
| 12 MHz del XOSC con WFI (PLLs y ROSC apagados, relojes de periféricos parados salvo el timer) | 0.6 mA | 1.5 mA | 3 mA | ESTIMACION. No hay cifra citable del fabricante. Referencia indirecta: Pimoroni midió **1.4 a 1.8 mA a nivel de placa en "dormant"** en Pico 2 (FUENTE WEB, un usuario), lo que sugiere que la placa completa, no solo el chip, impone un piso de ~1 mA en esas placas. |
| DORMANT (`xosc_dormant()`, todo parado) | 10 µA | 50 µA | 100 µA | FUENTE WEB poco fiable: un autor cita que el datasheet previo al lanzamiento decía ~10 µA y que ingenieros de Raspberry Pi dicen "menos de 100 µA" en la realidad. El datasheet publicado ya no la contiene. Hay erratas de fuga (E9) en pines; no se pudo comprobar. |
| DORMANT con temporizador POWMAN en LPOSC | +1 µA | +3 µA | +10 µA | ESTIMACION sobre la línea de arriba. El LPOSC es un oscilador de baja potencia usado justo para despertar el RP2350 de dormant (FUENTE WEB, hilo de Pimoroni, que también dice que su precisión varía mucho: de +1 % a +25 % de sueño de más según la unidad). |

**Registros del SDK (DATASHEET, `hardware/regs/powman.h` del core 6.3.0):** `POWMAN_BOD` reinicia con `BOD_EN = 1` y `BOD_VSEL = 0x0b`; `POWMAN_BOD_LP_ENTRY` reinicia con `EN = 0` (el BOD **no** está activo en el estado de bajo consumo del secuenciador POWMAN) y `LP_EXIT` con `EN = 1`; `POWMAN_VREG_VSEL` reinicia en `0x0b`. La conversión del código 0x0b a voltaje no la verifiqué contra el datasheet del chip.

### 1.2 Pantalla GC9A01 (módulo de 7 pines, sin pin de luz de fondo)

| Estado | mín | típ | máx | Etiqueta y fuente |
|---|---|---|---|---|
| Módulo encendido por Q1, imagen en movimiento | 8 mA | 15 mA | 22 mA | `docs/02-hardware.md` dice "un display encendido consume ~20 mA" (documentación del propio proyecto, sin fuente primaria: tratarlo como ESTIMACION). La luz de fondo de un módulo redondo de 1.28" suele ser ~10 a 15 mA (ESTIMACION). |
| Módulo con `DISPOFF` + `SLPIN`, Q1 encendido | 0.2 mA | 0.5 mA | 1 mA | ESTIMACION. Con la luz de fondo fija a VCC, **`DISPOFF` no la apaga**: solo Q1 la corta. Por eso el reposo nocturno debe cortar Q1 siempre. |
| Q1 apagado (D3 alto) | ~0 | 0 µA | `docs`: ~0 | `docs/02-hardware.md` ("~0 µA durante el sueño"). **Más la fuga de D3 (ver 1.4)**, que no está medida. |

Caída de Q1 (BSS84, Rds(on) típico de unas decenas de ohmios a Vgs de -3.3 V, ESTIMACION de la clase de dispositivo): con 15 mA son ~0.3 a 0.7 V si la Rds(on) es 20 a 45 Ω; es la causa sospechada del parpadeo previo. Es la medición M6; no afecta a la política de energía, pero reduce el voltaje que ve la pantalla. Con el gate manejado a LOW y Vsg ≈ 3.3 V, Q1 está bien saturado.

### 1.3 Pérdidas de la placa y de la XIAO

| Elemento | mín | típ | máx | Etiqueta y fuente |
|---|---|---|---|---|
| Divisor de la PCB R3/R4 (100 kΩ + 100 kΩ a GND permanente) | 14 µA | 17 µA | 21 µA | 4.2 V / 200 kΩ = 21 µA (cálculo exacto; `docs/02-hardware.md`); a 3.4 V son 17 µA. **Hoy no sirve para medir, pero sí consume.** Es el único consumo permanente garantizado de la PCB. Rama de la PCB: el pin D0 flota o se lee, y el firmware ya no lo usa. |
| Divisor interno de la XIAO (GPIO19 alto) | 0 | 0 | ~20 µA | ESTIMACION. Solo encendido durante la lectura; GPIO19 ya se baja en `goToSleep()`. Hay que apagarlo también en reposo ligero entre lecturas. |
| LDO 3.3 V de la XIAO, corriente de reposo | 1 µA | 5 µA | 50 µA | ESTIMACION. La XIAO RP2350 no publica el chip; el wiki de Seeed no lo dice (FUENTE WEB, página consultada). |
| Cargador de la XIAO sin USB | 0.5 µA | 2 µA | 10 µA | ESTIMACION. `docs/02-hardware.md` menciona un MCP73831, **no verificado** contra el esquemático de Seeed. |
| LED de carga (CHG), sin USB | 0 | 0 | 0 | Apagado sin VBUS. Con USB y carga en curso, mide la corriente del LED aparte (no es batería). |
| Consumo total de placa XIAO en reposo | | **50 µA** | | FUENTE WEB: Seeed afirma "ultra-low power consumption of 50 µA" sin decir bajo qué estado; probablemente deep sleep sin periféricos. No lo uses como garantía. |
| Autodescarga de la pila | 3 µA | 8 µA | 15 µA | ESTIMACION: LiPo ~2 a 3 % al mes y pila de 150 a 600 mAh. |

### 1.4 Fuga de D3 hacia GND (no medida a 3.3 V)

`docs/12-bringup-mediciones.md` registra D3 con unos 3 a 5 kΩ a GND con el óhmetro y dice que "la fuga solo gasta ≈ 0.3 mA" con Q1 manejado a LOW. Para el apagado, D3 va a ALTO. Entonces:

- Si la fuga fuera una resistencia de 4 kΩ a GND: 3.3 V / 4 kΩ = **0.8 mA**, cuesta lo mismo de noche y en deep sleep (ESTIMACION, hipótesis pesimista).
- Si la fuga es un diodo o semiconductor (probable, porque el gate flota a 1.1 V con R5 100 kΩ a 3.3 V): la corriente a 3.3 V puede ser mucho menor, de ~0.03 a 0.5 mA.
- Mitigación solo de software: ninguna segura. Dejar D3 flotante en vez de alto vuelve a encender medio Q1 (el gate cae a ~1.1 V). La corrección real es limpiar el LGA del LIS3DH (pendiente del lunes); si la fuga venía de ahí, desaparece.

Para el presupuesto uso **0.5 mA (rango 0.03 a 1.0 mA)** en reposo con Q1 apagado.

### 1.5 Presupuesto resumido por estado

| Estado | mín | típ | máx | Composición del típico |
|---|---|---|---|---|
| **A. Día: pantalla encendida, 250 MHz** | 45 mA | **65 mA** | 90 mA | RP2350 40 + pantalla 15 + Q1/LDO/varios 1 + fuga D3 (en LOW) 0.3 + divisores 0.04, sobrante 8 |
| **B. Noche: pantalla apagada (Q1 off), 12 MHz con WFI** | 1.0 mA | **2.7 mA** | 5.5 mA | RP2350 1.5 + fuga D3 0.5 + placa 0.15 (ESTIMACION) + divisor R3/R4 0.017 + ADC 1 lectura/min (despreciable) + sobrante 0.5 |
| **C. Reposo profundo: DORMANT + LPOSC** | 0.07 mA | **0.15 mA** | 0.4 mA (1.4 mA con fuga D3 de 1 mA) | RP2350 0.05 + placa 0.03 + divisor R3/R4 0.017 + autodescarga 0.008, más D3 por aparte: 0.5 mA típico |

Nota importante sobre C: el valor "típico 0.15 mA" **no incluye la fuga de D3**. Con D3 típica (0.5 mA) el reposo profundo sería ~0.65 mA y la ventaja sobre B se reduce de 18x a 4x. Con el hardware actual, **el reposo profundo no es tan profundo hasta medir D3**.

## 2. Autonomía por estado y por capacidad

Supuestos: capacidad **utilizable = 0.8 x nominal** desde 100 % hasta el umbral de dormir (3.40 V de lectura, ~5 a 8 % restante), por envejecimiento, temperatura y error de la curva (ESTIMACION). La capacidad real es desconocida: tablas para 150, 250, 400 y 600 mAh. **Alessandro debe decir la capacidad, o medirla con M10.**

### 2.1 Día con pantalla encendida (estado A)

Horas = 0.8 x C / I.

| Capacidad | Optimista 45 mA | Típico 65 mA | Pesimista 90 mA |
|---|---|---|---|
| 150 mAh | 2.7 h | **1.8 h** | 1.3 h |
| 250 mAh | 4.4 h | **3.1 h** | 2.2 h |
| 400 mAh | 7.1 h | **4.9 h** | 3.6 h |
| 600 mAh | 10.7 h | **7.4 h** | 5.3 h |

Conclusión: sin apagar la pantalla, ninguna capacidad plausible cubre un día completo, y menos con pila vacía de partida. El apagado de pantalla por inactividad (propuesta para el equipo de comportamiento) es la mayor palanca de autonomía.

### 2.2 Noche de 8 h con pantalla apagada (estado B)

Consumo de la noche = I x 8 h; "% de C" es la fracción de la capacidad nominal que se gasta.

| Capacidad | Optimista 1.0 mA (8 mAh) | Típico 2.7 mA (22 mAh) | Pesimista 5.5 mA (44 mAh) |
|---|---|---|---|
| 150 mAh | 5 % de C; autonomía 120 h | **14 % de C; 44 h** | 29 % de C; 22 h |
| 250 mAh | 3 % ; 200 h | **9 % ; 74 h** | 18 % ; 36 h |
| 400 mAh | 2 % ; 320 h | **5 % ; 119 h** | 11 % ; 58 h |
| 600 mAh | 1 % ; 480 h | **4 % ; 178 h** | 7 % ; 87 h |

Lectura: en el peor caso con 150 mAh, una noche gasta 29 % de la pila: hay que **acostarse con más de ~35 % (de lectura >3.65 V)** para llegar al amanecer sin dormir en profundo. El resto de la noche se decide con la política de la sección 3.

### 2.3 Reposo profundo prolongado (estado C)

Dos horizontes: desde 100 % utilizable (0.8 C) y solo con la reserva entre 3.40 V y 3.20 V (~5 % de C, ESTIMACION de la zona plana final de la curva).

| Capacidad | Típico 0.15 mA, desde 100 % | Típico 0.15 mA, solo reserva (5 % C) | Con fuga D3 0.5 mA (0.65 mA), desde 100 % | Con fuga D3 0.5 mA, solo reserva |
|---|---|---|---|---|
| 150 mAh | 33 d | 50 h | 7.7 d | 11.5 h |
| 250 mAh | 55 d | 83 h | 12.8 d | 19 h |
| 400 mAh | 89 d | 133 h | 20.5 d | 31 h |
| 600 mAh | 133 d | 200 h | 31 d | 46 h |

Los 55 días de la columna 1 son un máximo teórico irreal para una pila que además se autodescarga; sirven para ver el orden de magnitud. **La fila que importa es "solo reserva con fuga D3": una pila de 250 mAh dormida al umbral de 3.40 V tiene unas 19 h con el hardware actual, no días.** Por eso el umbral para guardar hora y dormir no debería ser tan bajo que no deje nada que gastar, ni tan alto que desperdicie la pila: la cuenta anterior justifica 3.40 V.

## 3. Política de batería baja

### 3.1 Qué voltaje es seguro para una LiPo

- Carga completa 4.2 V; descarga nominal hasta 3.0 V; **por debajo de ~3.0 V la celda se daña** (ESTIMACION de hoja de datos típica de LiPo de consumo; la hoja de datos de esta celda no existe aquí).
- Evitar el reposo prolongado por debajo de ~3.3 V en reposo real: una pila prismática pequeña sin carga cae a 3.0 V en pocos días si queda con fuga (sección 2.3).
- La curva del firmware (`battPctFromV`: 3.30 V = 0 %, 3.50 V = 8 %, 3.70 V = 35 %) es una curva genérica de descarga lenta; es razonable. Nótese que **3.45 V = 7 %** coincide con lo medido el 28-nov (batería "casi vacía").
- Circuito de protección de la celda (PCM): **DESCONOCIDO.** Una celda de dos cables con conector JST casi siempre trae PCM, normalmente con corte por sobredescarga entre 2.4 y 3.0 V y corte por sobrecorriente de 2 a 3 A, pero no hay manera de confirmar la marca ni los umbrales sin etiqueta o rayos X (ESTIMACION de la clase). **No se debe depender de él**: al cortar, Kiro perdería la hora y se apagaría sin aviso. Los umbrales de abajo se quedan 0.4 V por encima de cualquier corte plausible.

### 3.2 Niveles con histéresis (sobre lectura filtrada y compensada)

| Nivel | Entra (lectura menor que) | Sale (lectura mayor que) | Acción |
|---|---|---|---|
| Ok | | | Operación normal |
| **Aviso** | **3.50 V** | **3.56 V** (60 mV de histéresis) | Expresión "batería baja" (ya existe), una vez cada ~10 min como máximo; sin dramatismo |
| **Guardar hora y dormir** | **3.40 V** durante 30 lecturas seguidas (día) o 3 min (noche) | **3.47 V** (solo ocurre tras cargar) | Guardar hora en flash (una escritura), apagar Q1, pasar a DORMANT con el reloj POWMAN contando |
| **No despertar hasta cargar** | **3.33 V** al despertar por botón | cuando haya USB o la lectura suba por encima de 3.47 V | Parpadeo rojo de 1.5 s y vuelta a dormir; sin animaciones |
| Piso absoluto | 3.20 V | | No encender pantalla; solo dormir |

Razón de los números (ESTIMACION): 3.50 V deja ~8 % (sección 2), 3.40 V ~5 %, y 3.33 V ~2 %. La histéresis de 60 a 70 mV es mayor que el ruido de lectura esperado tras mediana (~10 a 15 mV, ESTIMACION) y que el rebote por carga (~20 a 40 mV, 4.2).

### 3.3 Brownout del RP2350 (BOD)

- DATASHEET (registros del SDK 6.3.0): el BOD de POWMAN arranca **habilitado** (`BOD_EN` = 1, `BOD_VSEL` = 0x0b) y en el estado de bajo consumo del secuenciador (`BOD_LP_ENTRY_EN` = 0) está **deshabilitado**.
- El BOD vigila el core regulado por VREG, que se alimenta de los 3.3 V de la XIAO. **Con la batería cayendo, lo primero que cede es el LDO de 3.3 V de la XIAO** (su caída de tensión, ESTIMACION 100 a 300 mV a decenas de mA), bastante antes de que el core esté en riesgo. Entonces la causa de un reinicio no es el BOD, sino la caída del carril de 3V3 que sacude a la pantalla, a la flash o al propio LDO.
- Recomendaciones: (1) **no deshabilitar el BOD ni cambiar `BOD_VSEL`**; (2) **no bajar `VREG_VSEL`** para ahorrar energía a 250 MHz (arriesga fallos de temporización); (3) la defensa real es el umbral de 3.40 V, que corta antes de que el carril de 3V3 se hunda con pantalla encendida (la pantalla con 15 a 20 mA de pico por DMA es la carga más pesada).
- Solo si se mide un reinicio espontáneo por debajo de 3.5 V con pantalla encendida: subir el umbral de "guardar hora y dormir" o apagar la pantalla antes.

### 3.4 Qué pasa al enchufar USB

- Con VBUS conectado el cargador de la XIAO toma el control: la **lectura sube** de forma artificial (en medición real: pila 3.29 a 3.62 V "cargando", donde parte de la subida es corriente de carga y no voltaje de reposo; +0.1 a +0.2 V es ESTIMACION).
- Política: **mientras haya USB (montado o con tendencia de subida) no se decide nada** (el `update()` del encabezado devuelve `Ok` y reinicia el contador). Al quitar el cable, se descartan las lecturas y se esperan 60 s (`PP_AFTER_UNPLUG_MS`) para que el voltaje se relaje antes de volver a decidir; sin esta espera, un "falso 3.7 V" retrasaría el aviso.
- En DORMANT **conectar USB no despierta** a Kiro (el pin VBUS no llega a un GPIO conocido; DESCONOCIDO). La carga sí continúa (cargador independiente, probado el 28-nov). El usuario despierta con el botón azul y entonces Kiro ve el USB y vuelve a la operación normal.
- Corriente de carga de la XIAO: **DESCONOCIDA** (la wiki de Seeed consultada no la da). 0.5C a 1C es seguro para una LiPo de consumo; si la carga fuera de 100 mA, con 150 mAh es 0.67C: aceptable.

### 3.5 Filtro y compensación de la lectura

- **Lectura base**: promedio de 16 muestras ADC (ya existe) sin cambios; resolución 1 LSB ≈ 0.8 mV x 2 = 1.6 mV, el ruido real tras 16 muestras será ~5 a 10 mV (ESTIMACION; no medido).
- **Filtro**: mediana de las últimas 5 lecturas promediadas (rechaza picos de DMA). Es mejor que la media exponencial actual (0.8/0.2) cerca de los umbrales porque no arrastra un pico durante 10 s.
- **Compensación por carga**: V_pila ≈ V_lectura + R_int x I. Con R_int ≈ 0.3 Ω (ESTIMACION: celda pequeña + cable + JST + pista) y 65 mA: **+20 mV**; con pantalla apagada 3 mA: +1 mV. La compensación es pequeña frente a la histéresis. La diferencia real se medirá con M9 (cambio de voltaje al encender y apagar Q1).
- **Mejor opción sin calibrar**: de noche la carga es constante y mínima, así que **las decisiones de "guardar hora y dormir" se toman con lecturas de pantalla apagada** (cada minuto), y de día solo se usan como aviso suave. Evita medir justo durante un envío DMA (esperar a `pushWait()`).
- **Sesgo de la referencia ADC (importante)**: el ADC usa 3V3 como referencia. Cuando el LDO de la XIAO se acerca a su caída (batería < ~3.5 V con pantalla encendida), 3V3 baja y el cálculo `x 3.3` **sobreestima** el voltaje: ejemplo con Vbat = 3.40 V y 3V3 = 3.20 V, la lectura sale 3.51 V (cálculo, con caída supuesta de 0.2 V, ESTIMACION). Es decir, **la lectura más fiable es la de pantalla apagada, donde la caída del LDO es mínima**. El RP2350 no tiene una referencia interna accesible para corregirlo en software. Verificar con M8 (lectura serie `V` frente al multímetro en J2).

### 3.6 Dónde puede ahorrarse (opciones de software, todas ESTIMACION)

1. **Apagar la pantalla (Q1) tras inactividad** (la mayor palanca: -15 mA, -25 %).
2. **Bajar a 150 MHz** en animaciones normales (el render actual es 6 a 8 ms de 16.7 ms a 250 MHz; a 150 MHz serían 10 a 13 ms, cabe; el nacimiento, de 12 a 14 ms, no cabría). Ahorro ~10 a 20 mA del RP2350.
3. **Cuadros más lentos en "dormido"** (30 fps o menos); WFI entre cuadros.
4. **En la noche**: Q1 apagado, relojes al XOSC de 12 MHz, `__wfi()` con el tick de POWMAN como único despertador, y lectura de batería 1 vez por minuto (GPIO19 solo alto durante la lectura).
5. **Nota de arquitectura (hallazgo del 29-nov en CLAUDE.md)**: `xosc_dormant()` apagó el cristal y el contador no siguió. Hipótesis (no verificada): el temporizador POWMAN no tenía su fuente en LPOSC al entrar. Lo resuelve el informe A; para energía, el estado C de la tabla 1.5 asume que el reloj sigue corriendo con LPOSC (+1 a 10 µA).

## 4. Constantes y código

Ver `docs/ingenieria/snippets/power_policy.h` (compila con `g++ -std=c++17 -fsyntax-only`; C++ puro, listo para el arnés de PC). Resumen de constantes:

| Constante | Valor |
|---|---|
| `PP_V_WARN_ENTER` / `EXIT` | 3.50 V / 3.56 V |
| `PP_V_SLEEP_ENTER` / `EXIT` | 3.40 V / 3.47 V |
| `PP_V_LOCKOUT` | 3.33 V |
| `PP_V_ABSOLUTE_MIN` | 3.20 V |
| `PP_V_OFFSET` | 0.00 V (calibrar con M8) |
| `PP_R_INT_OHM` | 0.30 Ω (calibrar con M9) |
| `PP_SAMPLE_MS_DAY` / `NIGHT` | 1000 ms / 60000 ms |
| `PP_MEDIAN_N` | 5 |
| `PP_CONFIRM_DAY` / `NIGHT` | 30 lecturas / 3 lecturas |
| `PP_AFTER_UNPLUG_MS` | 60000 ms |
| `PP_SAVE_PERIOD_MIN` | 60 min (desgaste de flash: a 1 escritura por hora serían ~8760 al año; con emulación de EEPROM por sectores rotativos está muy por debajo de los 100 000 ciclos, ESTIMACION) |

### Esquema de integración (pseudo-código)

```
setup():  battTime.load();                 // hora guardada, si POWMAN no la conserva
loop():
  cada PP_SAMPLE_MS (dia o noche):
     vRaw = lecturaProm16(); screenOn = displayPowered
     nivel = policy.update(vRaw, screenOn, usbPresente, esNoche, now)
     si nivel == Warn   -> evBatteryLow() cada 10 min como maximo
     si nivel == SleepNow -> Clock.save(); displayPower(false); goToSleepConRelojContando()
despertar por boton:
  vApagada = lecturaProm16() con pantalla apagada
  si Policy::lockoutOnWake(vApagada, usb) -> parpadeo rojo 1.5 s y dormir otra vez
```

## 5. Qué NO se pudo comprobar

- Ninguna corriente real (sin medidor): todo es ESTIMACION o FUENTE WEB hasta hacer la sección 7.
- Capacidad y protección (PCM) de la pila; chip de carga y corriente de carga de la XIAO; LDO (marca, caída, Iq).
- Fuga de D3 a 3.3 V, caída real de Q1, comportamiento del reloj en DORMANT.
- El valor numérico del umbral del BOD en el chip (solo se verificaron los valores de reinicio de los registros).

## 6. Resumen de fuentes

- DATASHEET: `pico-sdk 6.3.0 / src/rp2350 / hardware_regs / powman.h` (instalado en este equipo): `POWMAN_BOD*`, `POWMAN_VREG_VSEL`.
- FUENTE WEB: [Seeed Studio, Getting Started with XIAO RP2350](https://wiki.seeedstudio.com/getting-started-xiao-rp2350/): 50 µA de consumo declarado sin estado; batería leída por GPIO29, divisor /2, GPIO19 alto para habilitar; no da cargador, LDO ni corriente de carga.
- FUENTE WEB: [Pimoroni forum, RP2350 low power modes](https://forums.pimoroni.com/t/rp2350-low-power-modes/27235): 1.4 mA (Pico-Plus2) y 1.8 mA (Pico 2) medidos en dormant a nivel de placa, LPOSC para despertar con precisión variable (+1 % a +25 %).
- FUENTE WEB poco fiable: [Jeff Geerling sobre RP2350 / Pico 2](https://www.jeffgeerling.com/blog/2024/raspberry-pi-pico-2-rp2350-adds-more-pio-risc-v-cores) y el resumen de búsqueda sobre "dormant < 100 µA" (cifra de segunda mano).
- FUENTE WEB (indirecta): foros de Seeed sobre XIAO nRF52840 y ESP32-C3: en esas placas el cargador y el regulador imponen un piso de decenas a cientos de µA en reposo; no son RP2350 y solo indican que hay que medir en los pads BAT.
- Documentos del proyecto: `docs/02-hardware.md` (21 µA del divisor, 20 mA de pantalla, 400 mAh), `docs/12-bringup-mediciones.md` (fugas de D3, 3.29 a 3.62 V cargando), `Kiro_Eyes.ino` (`pollBattery`, `goToSleep`).

## 7. Mediciones que Alessandro debe hacer con el multímetro

**Reglas de seguridad comunes (leer antes de empezar):**
1. El multímetro **en serie** mide la corriente que pasa por él: siempre en serie con el **cable rojo (positivo) de la pila**, nunca en paralelo con la pila ni con una fuente: en rango mA o µA es casi un cortocircuito y funde el fusible del medidor (o la pila si es la A del medidor y no tiene fusible).
2. Nunca conectar USB mientras el medidor está en serie con la pila para medir consumo (con USB el cargador da la corriente y la lectura sin sentido). La excepción es M12, deliberada.
3. Probar primero el **rango más alto** (400 mA o 10 A del jack mA) y bajar solo cuando se sepa que la corriente es pequeña. Para el rango de µA, **poner un cable puente en paralelo con el medidor mientras se enciende o cambia de estado**, y quitarlo solo cuando Kiro esté estable (el voltaje de carga del medidor, ~0.1 a 0.3 V, hundiría el 3V3 en el arranque a 65 mA y Kiro reiniciaría).
4. Una pila LiPo no se perfora, no se dobla y no se deja en cortocircuito: las puntas del medidor no deben tocarse entre sí ni tocar el cable negro. Si la pila se calienta, se infla o huele raro, se desconecta y se aparta.
5. Montaje: cortar no. Usa una **extensión JST** o dos pinzas de cocodrilo: pila (rojo) -> punta roja del medidor, punta negra del medidor -> pin BAT de J2 (rojo). El cable negro va directo de pila a J2. Verifica la polaridad del JST antes de enchufar.
6. Anotar el valor tras ~10 s de estabilidad, no el primer destello. Medir con la pila a un voltaje conocido (anotar el voltaje con el medidor en voltios antes de cada serie).

| # | Medición | Pasos | Qué valida |
|---|---|---|---|
| **M1** | Voltaje en reposo de la pila | Sin USB, sin carga de Kiro: medir entre cable rojo y negro de la pila (voltios). Repetir al encender, a los 10 min, y tras 1 h. | Voltaje real vs. lectura serie (`V`) y curva de descarga |
| **M2** | Corriente del día (estado A) | USB desconectado, medidor en serie con rojo, rango 400 mA, **con puente** hasta que Kiro esté animando; anotar tras 10 s en "despierto" y durante una expresión con movimiento. Repetir con Kiro en "dormido" (arcos). | 65 mA típicos; cuánto aporta el RP2350 vs. la pantalla |
| **M3** | Corriente con pantalla apagada y 250 MHz | Serial `z` no sirve (entra a dormant). Con un sketch de prueba o añadiendo una orden serie: Q1 apagado, resto activo. | Parte de RP2350 sin pantalla (40 mA típico) |
| **M4** | Corriente en reposo ligero (estado B) | Con el sketch del equipo B: Q1 apagado, XOSC 12 MHz, `__wfi()`. Rango mA, puente puesto; quitar el puente solo si Kiro sigue corriendo estable. | 2.7 mA típicos y piso de la placa |
| **M5** | **Fuga de D3 con Q1 apagado** | En el estado de M4 (D3 alto), medir con el multímetro en voltios el nivel de D3 y la **corriente** con rango mA en serie, con y sin una resistencia de ~4.7 kΩ desconectada. Alternativa sin firmware: con Kiro apagado (sin pila) medir resistencia D3 a GND con 20k y con 200k, anotar si cambia con la polaridad de la punta (diodo = distinto). | 0.03 a 1 mA, el mayor riesgo del presupuesto |
| **M6** | Caída de Q1 con pantalla blanca | Voltios en J1 pin 7 y en 3V3 con pantalla encendida (ya pendiente en `docs/12`). | Rds(on) de Q1 y causa del parpadeo |
| **M7** | Corriente de deep sleep (estado C) | Tras `z`, rango **µA** del medidor (jack distinto), puente puesto al conectar, sacar el puente solo con Kiro dormido. Esperar 60 s a que el medidor se estabilice (las corrientes de µA oscilan). Medir también con GPIO19 apagado. | 0.07 a 0.4 mA (o 1.4 mA si D3 filtra) |
| **M8** | **Calibración del medidor interno** | Serial `V` imprime `[BAT]`; en el mismo instante medir en voltios entre pines de J2 (pantalla encendida y pantalla apagada). Anotar 5 pares entre 3.3 y 4.2 V. Calcular `PP_V_OFFSET` y comprobar el sesgo del 3.3 V de referencia cerca de 3.4 V. | Que 3.40 V de lectura sea 3.40 V real |
| **M9** | Resistencia interna aproximada | Anotar voltaje de la pila sin carga (Kiro dormido, medidor de voltios) y con Kiro en estado A (misma pila, medidor de voltios, 10 s después de arrancar). R_int ≈ (V_reposo - V_con_carga) / I_medida en M2. | `PP_R_INT_OHM` (0.3 Ω supuesto) |
| **M10** | **Capacidad real de la pila (descarga)** | Pila al 100 % (cargar hasta que el LED CHG apague). Desenchufar, medir corriente M2 (estable) y dejar corriendo en estado A con el monitor serie (`herramientas/serial/monitor_bateria.py`) o con el multímetro anotando cada 15 min hasta que la lectura llegue a 3.40 V. **mAh ≈ I(mA) x horas / 0.92.** Si hay duda, parar en 3.50 V y extrapolar. | La capacidad desconocida; escoge la fila correcta de las tablas |
| **M11** | Autodescarga | Pila a ~3.8 V, desconectada de todo, medir voltaje a 0 h, 24 h, 72 h. | Estado de la pila (caída de >30 mV/día sugiere fuga o celda mala) |
| **M12** | Corriente de carga | Con USB conectado, medidor en serie en el cable rojo de la pila: la corriente fluye hacia la pila (el multímetro mostrará el valor con signo negativo si va al revés). Rango mA, Kiro en estado B. Es la única medición con USB. | Corriente de carga de la XIAO (desconocida); si es mucho mayor que 1C, cuidado con la pila |

Orden recomendado: M1, M8 (sin riesgos), M10 (corre sola mientras haces otras cosas), M5/M7 (los hallazgos más valiosos para la arquitectura), el resto.
