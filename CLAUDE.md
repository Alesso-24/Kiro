# Kiro — documento general del proyecto (único md vigente)

> **Nombre**: el proyecto se llama **Kiro** desde 2026-11-17 (antes "Alloy"). Los archivos de `alternativa_genoma_clips/` conservan el nombre Alloy (historia). El magic de la EEPROM sigue siendo `0xA110C0DF` a propósito: cambiarlo borraría la criatura guardada en la placa.

Tamagotchi estilo "Lil Guy / Starboy" de Alessandro: **dos ojos planos de color sobre fondo negro** en pantalla redonda, con 2 botones. Versión **madura (V38, 2026-11-17: V37 + intro KIRO)**: el diseño definitivo es el **Estudio v4** y es lo que se sigue puliendo. Lo anterior (sistema genoma + clips) está intacto en `alternativa_genoma_clips/` (no se usa; ver su `LEEME.md`).

## Estructura
```
Kiro/
  README.md + docs/            <- DOCUMENTACION DEL REPO por capitulos (concepto, hardware, esquematico, PCB, fabricacion, ensamble, firmware, animaciones, inconsistencias, pendientes) con imagenes en docs/img/
  hardware/                    <- COPIA del proyecto Altium PCB_TAMAGOCHI_FINAL (original en C:\Users\Public\Documents\Altium\, NO moverlo: es proyecto Altium 365) + fabricacion/
  CLAUDE.md                    <- contexto tecnico vivo para Claude Code (este documento)
  Abrir estudio.bat            <- abre el estudio en Chrome
  estudio/kiro_v4.html        <- FUENTE DE VERDAD del diseño (todas las animaciones, en el navegador)
  estudio/kiro_embed.html      <- GENERADO por herramientas/make_embed.py desde kiro_v4.html (solo la criatura, postMessage); lo usa el portafolio. Si cambias kiro_v4, regenerar y copiar a Página_web/public/kiro/lab/ y a docs/estudio/
  estudio/intro_kiro_10.html   <- propuestas de la intro del logo KIRO (la 12 es la elegida y esta en la placa)
  estudio/intro_completa.html  <- render EXACTO del firmware (GIF) de intro + nacimiento completo
  respaldos/v38_intro_kiro/    <- firmware final cargado (EyesCore.h, .ino)
  estudio/calificar_50.html    <- hoja para calificar 50 criaturas base (guarda JSON en Descargas)
  firmware/Kiro_Eyes/         <- EyesCore.h (motor, sin hardware) + Kiro_Eyes.ino (pantalla, botones, serial, EEPROM)
  firmware/XIAO_GC9A01_Test/   <- prueba original pantalla+botones
  firmware/Kiro_Bringup/       <- diagnostico de la PCB (lineas, I2C, WHO_AM_I, ADC, acelerometro); Kiro_Diag_Lineas/ (subida/bajada de cada linea), Kiro_Diag_Botones/ (cambios de botones), PCB_Test/ (prueba previa del 20-nov)
  herramientas/arnes/          <- harness.cpp / ident.cpp / soak.cpp: compilan el MISMO EyesCore.h en PC
  herramientas/serial/         <- stress_serial.py, id_serial.py, birth_perf_serial.py, monitor_bateria.py (pruebas en la placa)
  respaldos/v37_madura/        <- punto de restauración (EyesCore.h, .ino, kiro_v4.html)
  alternativa_genoma_clips/    <- sistema anterior documentado, NO usado
```
Flujo: se afina la animación en `estudio/kiro_v4.html` (en SU navegador, Chrome) -> se porta 1:1 a `EyesCore.h` -> se verifica con el arnés PC -> se compila y sube -> se mide -> se guarda respaldo en `respaldos/`.

## Hardware y cableado (verificado 2026-11-14)
> **Desde 2026-11-28 el firmware usa el pinout de la PCB Kiro v1** (`#define KIRO_PCB 1` en `Kiro_Eyes.ino`: DC=GPIO28, sin RST, DISP_PWR=GPIO5, botón verde=GPIO4, energía del display por Q1). La tabla de abajo es la de la protoboard original (`KIRO_PCB 0`). Pinout de la PCB y mediciones: `docs/12-bringup-mediciones.md`.

Seeed XIAO RP2350 + GC9A01 redonda 240x240 (7 pines, sin BL ni TE) + 2 botones a GND (INPUT_PULLUP). `setRotation(2)`. Sin MPU/micrófono/sensor de batería aún.
| Pantalla | XIAO | GPIO | | Botón | XIAO | GPIO |
|---|---|---|---|---|---|---|
| SCL | D8 | 2 | | azul | D6 | 0 |
| SDA | D10 | 3 | | verde | D7 | 1 |
| DC | D0 | 26 | | | | |
| CS | D1 | 27 | | | | |
| RST | D2 | 28 | | | | |
VCC = 3V3.

## Compilar, subir, probar
```
cd firmware
arduino-cli compile --fqbn rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2 Kiro_Eyes
arduino-cli upload -p COM6 --fqbn rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2 Kiro_Eyes
```
Puerto COM6 (a veces COM5); cerrar monitores serie antes de subir. Compila: ~116 KB flash (5 %), ~249 KB RAM (47 %).
- Arnés PC: `g++ -O2 herramientas/arnes/harness.cpp -o harness.exe`; `harness.exe seed e:ID:seg ... | b` vuelca .raw RGB565. `ident.cpp` verifica que arranque y renacer den la misma criatura; `soak.cpp` simula 30 min buscando ojos aplastados.
- Placa: `python herramientas/serial/stress_serial.py` (120 s, usa `n` que NO guarda), `id_serial.py` (imprime `[ID]`), `birth_perf_serial.py`. Resultado de referencia: ~57-60 fps, render 6-8 ms.
- Estudio web: abrir con `chrome.exe --new-window file:///.../estudio/kiro_v4.html#expr=ID&auto=0`. Chrome sin ventana al frente corre la animación MUY lenta (capturas con transiciones a medias).

## Diseño (Estudio v4)
- **Estilo**: siluetas de boceto (huevo de base plana + picos/cresta inclinada, borde que respira), **2 colores planos** (ojo + pupila oscura del mismo tono), sin brillos/estrellas/degradados, pupilas con resorte propio, ojos asimétricos, ojo cerrado = **trazo de pincel** con extremos redondos (curvatura/inclinación por animación). **Sin desvanecidos**: todo cambia de golpe o deformando la forma, nunca mezclando transparencias.
- **Base** de la criatura = óvalo suave (forma de reposo "huevo") + pupila alta. Las formas muy irregulares/exóticas son SOLO momentáneas (50 % de las florituras; se acomodan solas).
- **Expresiones (23)**: despierto, curioso, feliz (mejillas), triste, enojado (V hacia el centro, picos hacia afuera), amor (ojos de corazón + corazones por los lados), sorprendido, orgulloso, ansioso (rebote), hype, mareado, frío, bostezo (curva caída ‿ con arrugas; NO ^ porque parece sonrisa), guiño, nacimiento, pantalla de color (11 combos), cara llena, eléctrico, cargando, ver batería (rampa rojo>naranja>amarillo>lima>esmeralda, nunca verde pantano), batería baja, dormido, dormido tenue.
- **Intro KIRO** (V38, 6.9 s, ANTES del nacimiento; solo cuando nace/renace): hilos blancos entran girando y escriben KIRO en puntos (se sostiene ~0.7 s) -> las letras mutan a saltos de color/grosor/inclinacion (2.6-5.2 s) -> quedan blancas con golpe -> se deshacen en particulas que se atraen al punto blanco; luego los hilos del nacimiento salen de los bordes (3.4 s, gruesos y calmados al principio) y empieza el nacimiento. Propuesta 12 de `estudio/intro_kiro_10.html`; codigo en `EyesCore.h` (`introInit/introDraw`, `introT`, `INTRO_DUR`). Con criatura guardada al encender NO se ve (no nace).
- **Nacimiento** (~33 s): 16 hilos blancos definidos -> partícula-nube alimentada (9.5 s, sin aro ni destellos) -> explosión -> dos manchas viscosas que nacen de un punto -> ojos de nube -> ruleta con manchas giratorias (~6 s) -> siluetas -> cierre por deformación (el contorno se vuelve el trazo de pincel, color cambia con el ojo cerrado, abre a los ~4 s). Botones/eventos ignorados mientras nace.
- **Identidad**: `creatureFromSeed()` = única fuente (colores, forma, pupila, espejo, escala, separación, personalidad y genes de ojos salen SOLO de la semilla). 38,400 bases discretas (100 colores x 64 reposos x 2 espejos x 3 pupilas) + valores continuos.

## Controles
| Acción | Resultado |
|---|---|
| Azul corto | Siguiente emoción (~3.4 s): curioso, feliz, amor, sorprendido, orgulloso, hype, cara llena, pantalla de color, enojado, triste, ansioso, frío, mareado, bostezo, batería baja, guiño, eléctrico (17) |
| Azul largo (0.8 s) | Ver batería (ojos-medidor) |
| Azul 3 s | **Apagar** (deep sleep DORMANT: pantalla y Q1 off; despierta con el azul; la criatura se conserva) |
| Verde (mantener) | Amor |
| Verde 5 s | Renacer: criatura nueva, nacimiento, se guarda (EEPROM, magic `0xA110C0DF` + seed). PROVISIONAL |
Al encender: sin criatura guardada -> nace y guarda; con guardada -> NO nace, abre los ojos contenta.
**Autonomía**: emoción espontánea cada ~25-45 s; 35 s sin tocar = bostezo; 100 s = bostezo y duerme (arcos; la pantalla no se apaga); cualquier botón despierta. Eléctrico y batería baja NO salen solos. Batería SIMULADA (100->3 % en 3 min, 1 min vacía, ciclo).
**Serial 115200**: `1..9` expresión, espacio siguiente, `t` otro color (sin guardar), `n` criatura nueva sin guardar, `R` renacer y guardar, `?` imprime `[ID]`, `w` guiño, `v` batería, `j` ruido, `k`/`K` sacudida, `x` desprecio, `b` batería simulada on/off, `f` velocidad SPI (25/31/42/62 MHz), `d` línea de rendimiento, `z` apagar (deep sleep), `B` ADC crudo de los dos divisores de batería, `H` reconexión en caliente de la pantalla on/off, `I` reinicializar la pantalla. **Evitar `u` (USB) e `i` (frío)**: dejan banderas activas hasta reiniciar.

## Pantalla y rendimiento (lecciones que no se deben perder)
- Doble buffer RGB565 + DMA por SPI0 a 16 bits; solo se envían las filas que cambiaron (fb vs shown; `forceFull` si el DMA falla).
- **BUG clásico**: tras la DMA el SPI queda en 16 bits y el core Philhower no restaura el formato -> pantalla congelada/negra. Arreglo: `spi_set_format(spi0, 8, ...)` en `pushWait()` antes de `endWrite()`.
- El core deja `clk_peri` a 48 MHz (SPI máx ~24 MHz): se pasa a `clk_sys` en `setup()`. CPU 250 MHz; SPI 41.7 MHz por defecto. Espera de DMA con tiempo límite.
- **Tearing/rasgado** (PENDIENTE principal): el GC9A01 de 7 pines no tiene TE, en movimientos laterales rápidos la parte alta y baja del ojo se desfasan. Mitigado con diff de filas, SPI rápido y límites de velocidad lateral. Idea: `f` -> 62.5 MHz (sin confirmar por Alessandro), pantalla con TE, reducir desplazamiento por cuadro.

## Cómo trabajar con Alessandro (reglas acumuladas)
- Se llama Alessandro (usuario del sistema "jordi"); español, pide ajustes muy concretos por imagen. **Quiere VER todo en SU navegador** (Chrome predeterminado; abrir con chrome.exe directo) antes de dar por buena una animación. No quiere "adaptación de lo viejo": exactamente lo del navegador.
- Gustos: colores planos sobre negro; ojos de un solo color con pupila simple; sin estrellitas/destellos de 4 puntas; **nada recargado** (sin efectos encima de los ojos); corazones solo rojos; sin colores lavados; le molesta lo abrupto y lo desvanecido; animaciones con emoción y algo exageradas; no borrar propuestas (se archivan).
- El asistente NO puede ver la pantalla real: decir siempre qué no se pudo comprobar. Dejar la placa sin banderas de prueba. Registrar todo aquí.
- Trampas de herramienta: comandos Bash largos/heredocs grandes fallan -> escribir script con Write y ejecutarlo; Python en Windows no entiende `/tmp`; `ffmpeg` del PC es de 2013 (usar OpenCV); bajo Windows ojo con CRLF.

## Estado y pendientes
**Estado (2026-11-28)**: la PCB Kiro v1 está ensamblada y corriendo `Kiro_Eyes` (V38 + pinout de PCB, apagado por azul 3 s, medidor de batería real, protecciones de arranque, botones activos, `ALLOW_REBIRTH 1`, `hotplug` apagado). Pantalla soldada a J1 y funcionando a ~60 fps; batería baja y **cargando**; **el LIS3DH NO funciona** (fugas a GND en SDA/SCL/INT2/D3; hipótesis: flux o puente bajo el LGA; limpiar con alcohol el lunes y remedir). Todas las mediciones del día están en `docs/12-bringup-mediciones.md`. Se perdió la criatura guardada anterior (renacer accidental por D9 a GND sin botón); hoy hay una criatura nueva.
1. **Calificar las 50 criaturas base** (`estudio/calificar_50.html`) para afinar el generador.
2. Confirmar en la pantalla real: nacimiento V36, SPI 41.7 MHz sin basura, botón verde 5 s físico.
3. Tearing (ver arriba).
3b. Confirmar en pantalla real la intro KIRO (puntos legibles, transicion, caida puntual a 43 fps).
4. Seguir puliendo animaciones en el navegador y portarlas a la placa una a una.
5. Decidir si "eléctrico" queda fijo en la rotación azul (no quitarlo del código).
5b. **LIS3DH**: limpiar con alcohol isopropílico + cepillo, remedir D3/D4/D5/D7 a GND (fugas de ~0.2-5 kΩ), escanear I2C (0x18) y leer `WHO_AM_I` (0x33); si no mejora, retrabajo con calor o módulo externo. Luego usar `LIS_INT2` (D7) para despertar.
5c. Medir el consumo real en deep sleep (batería sola), la caída de Q1 con la pantalla brillante, y revisar el origen del parpadeo previo; capacitor en `VBAT_DIV` (D0); ventana protectora para la pantalla en la carcasa (el polarizador se raya con facilidad, límite ~lápiz HB).
6. Futuro: guardar stats en flash, MPU6050/micrófono/temperatura/USB/batería reales (la lógica de `Motion.h` está en la alternativa), "swap eyes" entre dispositivos.

## Electronica (resumen; detalle en docs/)
- PCB enviada = **Kiro v1** = `PCB1.PcbDoc` (31-oct, Gerbers_Alux.zip, serigrafia dice "Alux V1" por su nombre anterior; se conserva como v1 aunque es la 2a iteracion). **Falta el diseno de la carcasa** (docs/11-carcasa.md); `PCB_ALTIUM_PRUEBA.PcbDoc` es la placa de practica. Esquematico: `Sheet1.SchDoc` (XIAO + LIS3DHTR + BSS84 + divisor VBAT + 2 botones + header display 1x7).
- **Pinout PCB (D -> GPIO del core RP2350)**: D0=26 VBAT_DIV (ADC), D1=27 CS, D2=28 DC, **D3=5** DISP_PWR (LOW=ON; NO es GPIO29), D4=6 SDA, D5=7 SCL, D6=0 BTN1, **D7=1 LIS_INT2**, D8=2 SCK, **D9=4 BTN2**, D10=3 MOSI. Display RST a 3V3 (RST=-1 en firmware).
- **Antes de subir firmware a la PCB**: DC->D2, sin RST, DISP_PWR=D3, boton verde->D9 (hoy D7 choca con INT2), VBAT_ADC=D0. Ver docs/07 y docs/09.
- docs/09-inconsistencias.md lista 14 hallazgos (criticos: D3 != GPIO29, boton verde vs INT2, pines del LIS3DH en las notas, contorno con pestana, BOM/JST).

## DONDE NOS QUEDAMOS (2026-11-29, ~02:00)
**Objetivo en curso: ciclos de sueño con noción del tiempo** (día/noche por personalidad, cansancio, más expresiones e interacciones). Sin acelerómetro (LIS3DH roto, ver docs/12) y sin RTC. Ajuste manual con botones = última opción (solo especificado).
- **Equipo de 5 agentes (terminó)**: informes en `docs/ingenieria/01..05`. El POWMAN corre en reposo profundo si se usa el *power-state sleep* con alarma (medido por B en 7 estrategias; deriva +0.8 a +1.1 %, se corrige con 0.989); `xosc_dormant` descartado; presupuesto de energía y umbrales de batería (aviso 3.50 V, dormir 3.40 V, no despertar 3.33 V, piso 3.20 V); modelo circadiano con 203 comprobaciones en PC.
- **Integración hecha (rama `feat/ciclos-sueno`)**: `Kiro_Eyes.ino` con reloj (`Clock.h` sobre POWMAN + EEPROM 512 B), sync USB (`T<epoca>`, `T?`; `herramientas/serial/sync_hora.py`), ciclo circadiano (`Circadian.h` + ganchos en `EyesCore.h`), `PowerPolicy.h`, apagado manual y modo noche por reposo profundo con alarma y arranque en frío que reconstruye todo desde `powman scratch[0..5]`. Serial nuevo: `T`, `T?`, `Q`, `N<seg>`, `W1/W0/W2`.
- **PROBLEMA (2026-11-29 ~01:40)**: la prueba `N20` dejó la placa sin responder (Windows la lista, `Serial` no abre). **Causa probable encontrada**: el core de Arduino-Pico sube VREG a 1.15 V si F_CPU > 133 MHz (nuestro build es 250 MHz) y el SDK (`pico_low_power`, `prepare_for_pstate_change`) desbloquea VREG antes de cambiar de estado de energía; yo no lo hacía y el agente B probó a reloj por defecto. Sin el desbloqueo el núcleo no se apaga y la placa gira con las interrupciones apagadas. **Arreglo aplicado (compila, 156 KB; NO probado en placa)**: tick por LPOSC calibrada + `hw_set_bits(&powman_hw->vreg_ctrl, PASSWORD | VREG_CTRL_UNLOCK)` antes de `powman_set_power_state`, y **red de seguridad**: `watchdog_enable(4000)` justo antes de dormir (si el núcleo no se apaga, reinicia en 4 s; si se apaga no molesta). Al arrancar, `chip_reset` con `HAD_WATCHDOG_RESET_SWCORE` y sin `HAD_SWCORE_PD` + marca de reposo = el reposo falló: se guarda `scratch[6] = 0xB0A0DEAD` y no se vuelve a intentar dormir hasta quitar la pila (`W2` borra la marca).
- **La placa sigue colgada hasta que alguien pulse RESET** (botón junto al USB-C; si no responde, mantener BOOT y reconectar). Tras eso corre el proceso automático **`herramientas/serial/recuperar_y_probar.py`** (lanzado en segundo plano): espera a que responda, reflashea `Kiro_Eyes` (copia de respaldo del UF2 en `respaldos/v39_ciclos_sueno_wip/`), comprueba 60 fps y que la criatura siga (549), sincroniza la hora, prueba el reposo real (N30 y N90) y mide el error de hora; todo queda en `docs/ingenieria/06-prueba-nocturna.log.txt`.
- **Siguiente paso exacto**: leer ese log; si N30/N90 pasan: probar `W1` + ciclo nocturno completo, medir fuga de D3 y consumo en reposo, animaciones nuevas (lista en `docs/ingenieria/05`, diseñar primero en el navegador); si el reposo falla de nuevo: queda desactivado por la red de seguridad, usar el reposo ligero de `docs/ingenieria/snippets/kiro_light_sleep.h` (B lo validó sin USB) y/o bajar relojes antes de dormir.
- Datos pendientes de Alessandro: capacidad de la pila (mAh), corriente de carga de la XIAO, qué hacer tras un apagón total (hueco de hora desconocido).
- Regla permanente: documentar cada sesión aquí y en el portafolio (memoria `feedback-document-every-session`).

## Bitácora breve
- 2026-11-28: **Primer bring-up en la PCB Kiro v1** (XIAO soldada, pantalla soldada después). Firmware `Kiro_Eyes.ino` ahora con `KIRO_PCB 1` (DC=GPIO28, CS=27, sin RST, DISP_PWR=GPIO5 LOW=ON, SCK=2, MOSI=3, botones GPIO0 azul y GPIO4 verde), `KIRO_NO_BTN 0`, `ALLOW_REBIRTH 0` (verde 5 s ya NO renace; serial `R` sí), reconexión en caliente `hotplug=false` (serial `H` activa: corta/da energía con Q1 y reinicializa cada 5 s; `I` reinicia ya). Pantalla se ve bien a 60 fps (Alessandro: "parece funcionar bien"); tuvo un parpadeo antes de soldarla, causa NO confirmada (sospechas: contacto sin soldar, o caída de tensión en Q1 BSS84 si vuelve: probar puente J1 pin1↔pin7).
  - **LIS3DH NO funciona**: SDA(D4) ~0.2 kΩ a GND, SCL(D5), INT2(D7) y gate de Q1 (D3) con fugas de ~3-5 kΩ a GND (medido con 20k, sin unidad en pantalla = kΩ). 3V3 sí llega (3.26 V en J1 p1, R1/R2/R5, C5). Control D1/D2/D6/D8/D9/D10 = abierto. Hipótesis: flux/puente bajo el LGA (sin pistola de calor). **Pendiente lunes**: limpiar con alcohol isopropílico + cepillo y remedir; si persiste, retrabajo con calor o módulo LIS3DH externo. Sketches de diagnóstico: `firmware/Kiro_Bringup/`.
  - **Se perdió la criatura guardada**: D9 leía GND y el firmware hizo "renacer" (guardó semilla nueva). Ahora hay protección en el arranque y el renacer por botón está desactivado. La fuga de D9 era con el botón sin conectar; con el botón verde conectado se comporta normal (6 pulsaciones cortas de 155-200 ms, sin pegarse, medido 2026-11-28). El renacer solo ocurre si se mantiene el verde ≥5 s.
  - **Botones/apagado/batería (2026-11-28 noche)**: botones conectados y funcionan (azul y verde limpios, sin rebotes). `ALLOW_REBIRTH 1` por pedido de Alessandro (verde 5 s renace). **Azul 3 s = deep sleep** (`goToSleep()`: pantalla off + Q1 off + relojes a XOSC + `xosc_dormant()` con wake por GPIO0 nivel bajo, luego `rp2040.restart()`; serial `z`); probado por Alessandro: apaga y despierta cargando. Batería: el medidor de la XIAO (GPIO29 + GPIO19 alto) es el bueno; el divisor de la PCB (D0/GPIO26, 100k/100k) lee inestable (2.07→1.84 V con batería real a 3.45 V): falta capacitor en el ADC, corregir en la próxima PCB. Batería baja de verdad (3.45 V = 7 %), carga confirmada: +47 mV en 520 s (3.574→3.615 V, 17→22 %). `cargando` del firmware solo indica USB conectado, no es detección real. Serial `B` imprime ADC crudo de ambos divisores. Monitor de 9 min: 60 fps mediana (mín 43), sin reinicios ni renacimientos.
  - Trampa RP2350: pruebas de pull-down en entrada no son confiables (errata E9); medir tiempos de subida/bajada al soltar la línea. Cuidado al subir sketches de diagnóstico a la placa: sobrescriben V38 (respaldo en `respaldos/v38_intro_kiro/`).
- 2026-11-18: **Sesión tearing (sin resolver)**. Investigación: no hay cura de software documentada para panel SPI sin TE ni MISO (`45h` scanline necesita MISO; `E8h` es solo inversión, no frame rate). Hipótesis (sin confirmar): el panel refresca por su cuenta y hay seam cuando el barrido está dentro de las filas que reescribimos; el desfase de relojes hace que aparezca "de a ratos"; a 41.7 MHz el envío es más lento que el barrido, a 62.5 MHz más rápido. Se añadieron pruebas por serial (en el firmware subido a la placa, V38 + esto): `L` = bucle de la ruleta acelerada del nacimiento (x .48-.93, `birthLoop` en EyesCore.h), `F` = mandar siempre 240 filas (`fullAlways`), `f` = SPI 25/31/42/62 MHz. Estado: SPI 62.5 MHz probado en la placa, **Alessandro aún no reportó si se ve menos rasgado**. Siguiente: comparar A (62.5 MHz diff) / B (62.5 + `F`) / C (41.7); si no basta: modo de prueba para sincronizar el periodo de cuadro con el barrido, frenar velocidad lateral en la ruleta, o pantalla con TE (cambio de hardware). Render de la ruleta 12-14 ms de 16.7 (justo).
- 2026-11-17: Kiro en el portafolio (alesso-24.github.io/portfolio/project/kiro/: banner Próximamente en portada, ojos en vivo con el motor real, estudio incrustado) + `estudio/kiro_embed.html`.
- 2026-11-17: repo + documentacion por capitulos (README, docs/01-10, hardware/) y auditoria de inconsistencias entre notas, Altium y firmware.
- 2026-11-17: **V38 (cargada en la XIAO, aprobada por Alessandro "asi se queda")**: intro KIRO 6.9 s (colores cambiantes ~3 s, final en partículas al punto) + transición suave: los hilos del nacimiento salen de los bordes (3.4 s, más gruesos y calmados al inicio; `gi`/`cf` en `drawBirth`). 52-60 fps (caída puntual 43). Respaldo `respaldos/v38_intro_kiro/`. La placa quedó con una criatura de prueba (`n`, no guardada): al reiniciar vuelve la guardada.
- 2026-11-14: cableado, pantalla, bug SPI/DMA, simulador, 1.ª versión aprobada.
- 2026-11-14..16: estudio de agentes, sistema genoma/clips, votaciones, nacimiento aprobado (todo en `alternativa_genoma_clips/`).
- 2026-11-17: V33 criatura guardada; V34-V36 port del Estudio v4 (motor nuevo), V36b bug de identidad (semilla guardada != criatura), V36c sin ojos aplastados, V36d eléctrico en azul.
- 2026-11-17: proyecto renombrado a **Kiro** (carpeta, sketch `Kiro_Eyes`, `kiro_v4.html`, textos).
- 2026-11-17: **V37 versión madura**: se elige `estudio/kiro_v4.html`; proyecto reestructurado, un solo md, lo anterior archivado y documentado.
