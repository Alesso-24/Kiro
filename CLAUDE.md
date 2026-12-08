# Kiro — documento general del proyecto (único md vigente)

> **Nombre**: el proyecto se llama **Kiro** desde 2026-11-17 (antes "Alloy"). Los archivos de `alternativa_genoma_clips/` conservan el nombre Alloy (historia). El magic de la EEPROM sigue siendo `0xA110C0DF` a propósito: cambiarlo borraría la criatura guardada en la placa.

Tamagotchi estilo "Lil Guy / Starboy" de Alessandro: **dos ojos planos de color sobre fondo negro** en pantalla redonda, con 2 botones. Versión **madura (V38, 2026-11-17: V37 + intro KIRO)**: el diseño definitivo es el **Estudio v4** y es lo que se sigue puliendo. Lo anterior (sistema genoma + clips) está intacto en `alternativa_genoma_clips/` (no se usa; ver su `LEEME.md`).

## DONDE NOS QUEDAMOS (2026-12-08, VIGENTE)

Proyecto presentado como terminado. README e índice reorganizados (guía y registro de ingeniería). Por indicación de Alessandro, el portafolio no muestra pendientes y da la falla de J1 como resuelta; no hay medición de esa reparación en este repo. La carcasa impresa no está probada. No volver a agregar pendientes a la página.

## DONDE NOS QUEDAMOS (2026-12-07, cierre) — LEER ESTO PRIMERO
- **Publicado en el portafolio**: una sola página de Kiro (documentación de Producción Electrónica; `/project/kiro` redirige) con visores 3D (placa, armado, piezas), descargas, carcasa e instrucciones; y la guía «Teoría de soldadura».
- **Carcasa diseñada**: `hardware/carcasa/` (STL y SLDPRT). Pestaña de pantalla arriba, botones arriba a los lados, USB-C abajo.
- **PCB real: 40.0 × 45.5 mm** (no 55). Aire caliente 300 °C.
- **Revisar con la carcasa impresa**: (1) la XIAO debe quedar ~1.4 mm sobre la PCB para que el USB-C entre en la ranura (9.4 × 3.8 mm); la pared tiene ~4.9 mm, comprobar que la clavija haga clic; (2) batería de máx. 20.4 × 37.8 mm (la 503048 NO cabe); (3) que el cuerpo 12 × 12 de los botones quepa.
- **Siguiente**: imprimir y probar ajuste; reparar J1 de la segunda placa; exportar STEP y librerías desde Altium; fotos de `docs/14-fotos-pendientes.md`.

## Cierre anterior (2026-12-04)
- **Entrega hecha** con `Descargas\Kiro_Portatil.zip` (`herramientas/make_portatil.py`): `Abrir Kiro.bat` detecta la XIAO solo (PowerShell `herramientas/portatil/Kiro.ps1`), Web Serial como alternativa, demo con raton, botones virtuales, tamano de ojos, modo solo ojos. Sin probar en otra PC ni Mac.
- **Placa nueva**: todo soldado y medido; LIS3DH funciona. **Pantalla inestable** (J1: SCL p5 se hunde; hubo puente p2-p3). Firmware cargado: modo suave (150 MHz, SPI 12.5 MHz, 4 mA), `Salud.h` apaga la pantalla si una linea muere y nunca la reenciende sola (serial `P`). Paso a paso completo: `docs/13-segunda-placa.md`.
- **Fotos**: 45 originales clasificadas en `fotos/2026-12-03-soldadura/` (Alessandro debe confirmar 01, 02 y 09). Faltantes: `docs/14-fotos-pendientes.md`.
- **Portafolio**: seccion `#placa2` en rama `docs/kiro-segunda-placa` (PR abierto, **sin desplegar** hasta que diga «subelo»).
- **Siguiente**: revisar la pagina y desplegar; reparar J1 (probar 7 cables cortos directo a la XIAO); validar a la vista reacciones/ojos con gravedad; botones; carcasa; probar el portatil en otra PC.
- **Lecciones**: no subir velocidad SPI sin necesidad; no hurgar pines mientras la pantalla dibuja (parpadea); limpiar poco, absorber y secar; medir antes de cargar programas que empujen lineas.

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
| 8 pulsaciones azules rápidas (<4 s) | Renacer: criatura nueva, nacimiento, se guarda (EEPROM, magic `0xA110C0DF` + seed). El botón verde está DESACTIVADO (falsos) |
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
**Estado histórico (2026-11-28, primera placa; lo vigente está en «DONDE NOS QUEDAMOS»)**: la PCB Kiro v1 está ensamblada y corriendo `Kiro_Eyes` (V38 + pinout de PCB, apagado por azul 3 s, medidor de batería real, protecciones de arranque, botones activos, `ALLOW_REBIRTH 1`, `hotplug` apagado). Pantalla soldada a J1 y funcionando a ~60 fps; batería baja y **cargando**; **el LIS3DH NO funciona** (fugas a GND en SDA/SCL/INT2/D3; hipótesis: flux o puente bajo el LGA; limpiar con alcohol el lunes y remedir). Todas las mediciones del día están en `docs/12-bringup-mediciones.md`. Se perdió la criatura guardada anterior (renacer accidental por D9 a GND sin botón); hoy hay una criatura nueva.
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

## Placa anterior: estado (2026-12-02). Lo vigente esta en «Placa nueva desde cero», mas abajo
**Firmware (en `main`, PRs #1 y #2 mergeados)**: `Kiro_Eyes` cargado en la placa, 60 fps, criatura **162** guardada. Prioridad = bateria, la hora no importa. Azul 3 s / noche sin USB / **20 min sin actividad y sin USB** = apagado **DORMANT** (`dormantUntilBlue()`, despierta con azul, criatura conservada). Reposo profundo POWMAN **desactivado** (`KIRO_PSTATE_SLEEP 0`: colgo la placa en N20/N30; log `docs/ingenieria/06-prueba-nocturna.log.txt`). Boton verde **desactivado** (falsos). Renacer = **8 pulsaciones azules rapidas (<4 s)**; serial `R` tambien. Reloj/circadiano siguen en el codigo (sync `T<epoca>`, `Q`). Portafolio: seccion "Sueno y bateria" desplegada (PR #103, tag `restore/sitio-kiro-sueno-2026-11-29`).
**Acelerometro (hardware, 2026-11-30 a 12-02)**:
- Se **desoldo el LIS3DH original** y la fuga de SDA/SCL/D3 desaparecio (SDA/SCL 8-9 MOhm, D7 1.18 MOhm a GND): el chip viejo (o el flux bajo el) era el culpable. Se soldo un chip nuevo de AliExpress **3 veces** (marcaje: punto, `2411`, `C3H`, `DG2C7`; no es el "33" esperado, posible falso): **ninguno responde por I2C** (bus vacio 0x08-0x77), D7 lee 0 (hipotesis: el chip fuerza INT2 a bajo, o fuga). Pinout LIS3DH LGA-16 (vista inferior): 1 Vdd_IO, 4 SCL, 5 GND, 6 SDA, 7 SDO(GND), 8 CS(3V3), 9 INT2, 10 RES(GND), 12 GND, 14 Vdd; en la placa CS/SDO/RES/Vdd_IO ya van a su destino.
- **C5** (100 nF, 3V3-GND junto al chip) salio volando y **no esta puesto**; sus pads sirven de 3V3/GND para cablear.
- **Plan actual: MPU6050 (GY-521) por cables**: VCC->3V3, GND, SDA->D4 (GPIO6), SCL->D5 (GPIO7), AD0 GND (0x68), INT sin conectar. Sketch de prueba `firmware/Kiro_MPU_Test/` (escaneo, WHO_AM_I, acc/gyro/temp). **Resultado: MPU NO detectado y SCL (D5) lee 0 (pegada a GND)** con SDA en 1. Alternativa pensada: I2C por software con SCL en D7 (GPIO1) y SDA en D0 (GPIO26), requiere el LIS3DH fuera de la placa; D6/D9 son botones (D9 con fuga).
- **Pantalla en blanco** tras desoldarla/resoldarla (el firmware renderiza 60 fps por serial). Medido: J1 pin1 = 3.3 V, pin7 = 3.3 V, pin6 = 0 V (energia OK, Q1 OK). **Siguiente**: continuidad sin USB J1 pin2->D1 (CS), 3->D2 (DC), 4->D10 (MOSI), 5->D8 (SCK); mirar puentes en J1; si todo pita, pantalla danada por calor.
- Mediciones pendientes que Alessandro debe dar: D5 y D4 contra GND (sin USB), resistencia final 3V3-GND en ohms (el pitido corto es de capacitores, normal), si el LIS3DH ya esta fuera de la placa.
- Altium: se abrio `C:/Users/Public/Documents/Altium/PCB_TAMAGOCHI_FINAL/PCB_TAMAGOCHI_FINAL.PrjPcb` (Altium quedo en la ventana de License Management); zip del proyecto en `Descargas/Kiro_Altium_PCB_TAMAGOCHI_FINAL.zip`.
- Otros pendientes: probar a mano apagado/despertar con azul y el auto-apagado de 20 min (sin USB); medir consumo en DORMANT; mAh de la pila; investigar por que el power-state sleep cuelga; animaciones nuevas (docs/ingenieria/05); seccion web del MPU/acelerometro cuando funcione.
- Regla permanente: documentar cada sesion aqui y en el portafolio.

## Placa nueva desde cero (2026-12-02), bitacora de la sesion
Alessandro suelda otra PCB Kiro v1: XIAO nueva y pantalla nueva. Se suelda **pieza por pieza**: limpiar con alcohol y cepillo, absorber, secar y medir con su multímetro **Hioki** antes de seguir. Trabaja con cautín (probó aire caliente: "mucho rollo"); temperaturas en °F.
**Decision (2026-12-02): el LIS3DH SI se va a probar en esta placa** antes de descartarlo (reemplaza la idea previa de "no soldar U2, solo MPU"). El MPU6050 por cables queda como plan B. Consecuencia: **C5 ahora si se suelda** (bypass del LIS3DH).

**2026-12-02 (tarde): EL LIS3DH FUNCIONA en la placa nueva.** Q1, U2 (aire caliente 300 C, estaño 60/40) y C5 soldados. Antes de U2: D4/D5/D7 en modo diodo (rojo GND) = OL; despues 0.71-0.72 V, sin cortos; 3V3-GND 10.3 uF. Prueba con la XIAO suelta cableada (3V3, GND, D4, D5, D7) y `firmware/Kiro_LIS3DH_Test`: SDA/SCL=1, solo 0x18, WHO_AM_I 0x33, 0 errores en 4000 op. a 100 y 400 kHz, INT2->D7 OK, self-test X 72-99 / Y 87-105 / Z 87-100 (rango 17-360), gravedad 0.96-0.99 g, ejes cambian al mover; 3 ciclos con 0 fallos. MPU6050 ya no hace falta. **Sigue: soldar la XIAO a la placa** -> recargar `Kiro_Eyes` -> pantalla J1 -> botones -> bateria. Pendiente: integrar el acelerometro en `Kiro_Eyes` (aun no lo usa).

**2026-12-02/03 (noche): visor de movimiento y caida del USB.** Nuevos: `firmware/Kiro_Acel_Stream` + `herramientas/serial/ojos_movimiento.py` + `estudio/kiro_movimiento.html` + `Ojos con movimiento.bat` (ojos del estudio reaccionando al LIS3DH por USB; llegaron datos, **reacciones sin validar por Alessandro**). Con la XIAO soldada a la placa el USB se cayo ("error de solicitud de descriptor"; tampoco con BOOT, otro cable ni otro puerto; 5V y 3V3 correctos). **Desoldada, la XIAO funciona** (COM5, QA D0-D10 0 fallos): la falla esta en el montaje (causa no confirmada: sospecha estaño/residuo bajo la XIAO o en agujeros interiores). Pendiente: revisar placa y cara inferior de la XIAO antes de volver a soldar.

**2026-12-03, DONDE QUEDAMOS (USB sin resolver).** XIAO nueva vuelta a soldar: aparecio normal por ratos y se cayo (una vez justo al pedirle reinicio; BOOT no ayudo con ella montada). QA montada sin puentes en D0-D10 (D4/D5 pull-up y D7 retenida por INT2 son esperados). Sin USB: 3V3-GND y 5V-GND cambiaban (2-3 kOhm / <200 Ohm) y tras 20 min en MOhm -> **hipotesis: alcohol/flux atrapado bajo la XIAO** (no confirmada; se volvio a mojar con alcohol despues). Al final Windows no detecta nada. Siguiente: secar toda la noche -> medir 3V3/5V estables -> reiniciar laptop -> probar con BOOT; si falla, desoldar y probar sola (suelta funciono 11/11); probar tambien la XIAO/otra PC para separar laptop vs placa. Ojo: puede que haya quedado cargado el sketch QA (fuerza D7 contra INT2): reemplazarlo en cuanto haya comunicacion. LIS3DH ya validado con XIAO suelta y cables.

**XIAO nueva** (RP2350, 2 MB; de fabrica se identificaba `2E8A:000A`): D0-D10 OK suelta (salida, pull-up/down, sin cortos). Cargado `Kiro_Eyes` de `main` (COM5): 60 fps; nacio y guardo criatura 677 (sin pantalla). Le iba a soldar headers hembra (venia sin pines): **sin confirmar si ya lo hizo**; con headers, BAT+/BAT- necesitan cablecitos. Repetir QA despues.

**Soldado y medido** (sin USB ni bateria):
| Paso | Resultado |
|---|---|
| Placa desnuda | 3V3 8 MOhm, D3 ~20, D4 >40, D5 >50 MOhm a GND |
| R2, R1 4k7 | 3V3-D5 y 3V3-D4 4.6-4.7k; D4-D5 9.35-9.4k |
| R5 100k | 3V3-D3 97-98.8k (bajaba a 70-87k con flux/humedad; sube al secar) |
| R3 100k | 98.8k (BAT+-D0) |
| C2 100n | 0.1 uF |
| C4 10u | suelto 8 uF; 3V3-GND 8-11 uF segun lectura |
| C1 100n | suelto 86 nF; J1p7-GND capacitancia inestable 0.15-0.24 uF, ohms deja de subir rapido ~4.6 MOhm (aceptado; **volver a medir tras Q1**; revisar si <1 MOhm) |
| R4 100k | 99.1k; D0-GND 98.6k; BAT+-GND 198k |
| C3 100n | 3V3-GND 10.6 uF, sube a ~30 MOhm; D4/D5/D7 sin cortos |

**Pendiente, en orden**: Q1 (BSS84; probar modo diodo rojo J1p7/negro 3V3 0.5-0.8 V, D3-3V3 98k) -> C5 -> **U2 LIS3DH** -> XIAO (USB, escaneo I2C 0x18, WHO_AM_I 0x33) -> pantalla en J1 (verificar orden RST,CS,DC,SDA,SCL,GND,VCC) -> botones J3/J4 -> J2 + pila (verificar polaridad) -> MPU solo si el LIS3DH falla.

**Para descartar el LIS3DH con certeza**: anotar origen/marcaje del chip (LCSC C15134 vs AliExpress `C3H`/`DG2C7`, que fallo 3 veces y puede ser falso); soldar con aire caliente si es posible; medir D4, D5, D7, D3 y 3V3 a GND antes y despues de U2 (valores base arriba); no unir pines 11/INT1 ni NC a GND. La placa anterior tambien: fuga de SDA/SCL/D3 desaparecio al quitar el chip original.

## Bitácora breve
- 2026-12-07: documentación. Capítulos 13 y 14 en el sitio y el README; fotos nuevas (aire caliente, aluminio, pasta, esponja). En el portafolio (rama `docs/soldadura-y-kiro-correcciones`, SIN desplegar): textos del acelerómetro corregidos, diseño en Altium paso a paso y borrador de «Teoría de soldadura».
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
