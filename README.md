# Kiro

> Tamagotchi minimalista: dos ojos planos de color que sienten, se mueven y reaccionan, en una placa circular propia.
> **Producción Electrónica · IBERO Puebla** · Autores: **Alexa y Alessandro**

[![Estudio de animaciones](docs/img/web_estudio_amor.png)](https://alesso-24.github.io/Kiro/estudio/kiro_v4.html)

## ¿Funciona? Sí

| | |
|---|---|
| ![](docs/img/kiro_vivo_1.webp) | ![](docs/img/kiro_vivo_2.webp) |
| ![](docs/img/kiro_vivo_3.webp) | ![](docs/img/kiro_vivo_4.webp) |

Pantalla, animaciones, botones, batería y apagado funcionan en la placa propia; el acelerómetro quedó validado en la segunda placa y los ojos reaccionan a él en el programa portátil.

## Cómo armarlo y usarlo

Documentación completa, vista 3D y descargas: https://alesso-24.github.io/portfolio/docs/produccion-electronica/practicas/proyecto-kiro/

1. [Lista de piezas](docs/02-hardware.md)
2. [Ensamble paso a paso](docs/06-ensamble.md)
3. [Cargar el firmware y controles](docs/07-firmware.md)

## Demo en vivo (GitHub Pages)

**https://alesso-24.github.io/Kiro/**

| | |
|---|---|
| [Estudio de animaciones](https://alesso-24.github.io/Kiro/estudio/kiro_v4.html) | Las 23 expresiones, el nacimiento y un tour completo, interactivo |
| [Intros del logo KIRO](https://alesso-24.github.io/Kiro/estudio/intro_kiro_10.html) | 12 propuestas animadas; la elegida es la 12 |
| [Intro + nacimiento completo](https://alesso-24.github.io/Kiro/estudio/intro_completa.html) | Render exacto del firmware, ~46 s |
| [Documentación web](https://alesso-24.github.io/Kiro/capitulos/01-concepto.html) | Todos los capítulos, con navegación |

También vive en el portafolio de Alessandro: [página del proyecto](https://alesso-24.github.io/portfolio/project/kiro/) (con Kiro en vivo y el estudio incrustado) y [documentación de la materia](https://alesso-24.github.io/portfolio/docs/produccion-electronica/practicas/proyecto-kiro/). Para incrustar la criatura en otra página se usa `estudio/kiro_embed.html` (solo la criatura, controlada con `postMessage`: `{t:'expr',id}`, `{t:'auto'}`, `{t:'mouse',x,y}`), que se genera con `python herramientas/make_embed.py` a partir de `kiro_v4.html`.

## Animaciones

Cada Kiro es **único**: al nacer se sortea una semilla de 32 bits (colores, forma de los ojos, pupila, espejo, escala, separación y personalidad) que se guarda en la memoria flash, así que al apagar y encender es la **misma criatura**. Las animaciones se diseñan y aprueban primero en el navegador y se portan 1:1 al firmware.

### Las 23 expresiones
Render del firmware real:

![Expresiones](docs/img/expresiones.png)

| Curioso | Amor | Enojado |
|---|---|---|
| ![](docs/img/web_estudio_curioso.png) | ![](docs/img/web_estudio_amor.png) | ![](docs/img/web_estudio_enojado.png) |

### Intro del logo y nacimiento
Al nacer, primero se ve el nombre **KIRO** (6.9 s): hilos blancos lo escriben en puntos, las letras mutan a saltos de color y forma, y se deshacen en partículas que se atraen a un punto; después los hilos del nacimiento salen de los bordes de la pantalla y empieza el nacimiento (~38 s).

![Fotogramas de la intro](docs/img/intro_kiro_fotogramas.png)

![Transición intro → nacimiento](docs/img/transicion_intro_nacimiento.png)

Las 12 propuestas de intro exploradas:

![Intros](docs/img/web_intros_10.png)

Detalle de cada expresión, estilo visual y reacciones previstas: [capítulo 8 · Animaciones](docs/08-animaciones.md).

## Firmware

Arduino (core Earle Philhower) sobre la XIAO RP2350 a 250 MHz. Doble framebuffer RGB565, DMA por SPI0 y envío solo de las filas que cambian: **50–60 fps**. `EyesCore.h` es el motor completo, sin dependencias de hardware, y se compila igual en el PC (arnés de pruebas).

| Control | Resultado |
|---|---|
| Azul corto | Siguiente emoción (curioso, feliz, amor, sorprendido, orgulloso, hype, cara llena, pantalla de color, enojado, triste, ansioso, frío, mareado, bostezo, batería baja, guiño, eléctrico) |
| Azul largo (0.8 s) | Ver batería |
| Azul 3 s | Apagar (se despierta con el azul; la criatura se conserva) |
| 8 pulsaciones azules rápidas | Renacer: criatura nueva + intro + nacimiento, se guarda |

El botón verde está desactivado en la placa actual porque su pin daba pulsaciones falsas.

```
cd firmware
arduino-cli compile --fqbn rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2 Kiro_Eyes
arduino-cli upload  -p COM6 --fqbn rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2 Kiro_Eyes
```

Pinout de producción vs protoboard, serial de pruebas y rendimiento: [capítulo 7 · Firmware](docs/07-firmware.md).

## Hardware y PCB

> **Nomenclatura.** El proyecto se llama **Kiro**. La primera PCB (estado actual) es **Kiro v1**. Se mandó a fabricar con el nombre anterior, así que la serigrafía dice «Alux V1» y los archivos de fabricación se llaman `Gerbers_Alux.zip` / `BOM_ALUX.csv`. Aunque es la segunda iteración del proyecto, se conserva como **v1**.

![Kiro en Altium, vista 3D](docs/img/pcb_3d_firma_alexa_alessandro.webp)

| | |
|---|---|
| MCU | Seeed XIAO RP2350 (Cortex-M33, sin WiFi/BT) |
| Pantalla | GC9A01 1.28" redonda, 240×240, SPI |
| Sensor | LIS3DHTR (acelerómetro 3 ejes, I2C, LGA-16) |
| Energía | LiPo 400 mAh · cargador integrado del XIAO · Q1 (P-MOSFET) apaga el display |
| PCB | 2 capas, ENIG, 1.0 mm, hecha en Altium Designer 26, fabricada en JLCPCB |

La placa enviada a fabricar: **Kiro v1** (`PCB1`; la serigrafía dice «Alux V1», su nombre anterior):

![PCB1 en Altium](docs/img/pcb1_altium_top_enviada.png)

Esquemático y renders de los Gerbers:

![Esquemático](docs/img/esquematico_altium.webp)

| Gerber top | Gerber bottom |
|---|---|
| ![](docs/img/gerber_top.png) | ![](docs/img/gerber_bottom.png) |

Los archivos reales de Altium (copia del proyecto), Gerbers y BOM están en [`hardware/`](hardware/).

## Documentación por capítulos

| # | Capítulo | Qué contiene |
|---|---|---|
| 1 | [Concepto](docs/01-concepto.md) | Qué es Kiro, objetivos, requisitos |
| 2 | [Hardware y BOM](docs/02-hardware.md) | Componentes, números LCSC, arquitectura de energía |
| 3 | [Esquemático](docs/03-esquematico.md) | Redes, mapa de pines verificado, por qué existe cada componente |
| 4 | [PCB](docs/04-pcb.md) | Forma, capas, taladros, DRC, renders de los Gerbers |
| 5 | [Fabricación](docs/05-fabricacion.md) | Paquete de Gerbers, parámetros de JLCPCB/LCSC, pedidos |
| 6 | [Ensamble](docs/06-ensamble.md) | Orden de soldado, verificaciones |
| 7 | [Firmware](docs/07-firmware.md) | Arquitectura, pinout de producción vs protoboard, compilar/subir |
| 8 | [Animaciones](docs/08-animaciones.md) | Las 23 expresiones, intro KIRO, nacimiento |
| 9 | [**Inconsistencias**](docs/09-inconsistencias.md) | Lo que no cuadra entre notas, archivos de Altium y firmware |
| 10 | [Pendientes y bitácora](docs/10-pendientes.md) | Qué falta y qué se hizo cuándo |
| 11 | [Carcasa](docs/11-carcasa.md) | Diseño de la carcasa (**pendiente**): datos mecánicos y requisitos |
| 12 | [Bring-up y mediciones](docs/12-bringup-mediciones.md) | Primer encendido de la PCB Kiro v1: todas las mediciones del 2026-11-28 y qué falló (LIS3DH) |
| 13 | [Segunda placa](docs/13-segunda-placa.md) | Soldadura y mediciones pieza por pieza; el LIS3DH funciona, la pantalla quedó inestable |
| 14 | [Fotos pendientes](docs/14-fotos-pendientes.md) | Lista de fotos y videos que faltan |

## Estructura del repositorio

```
Kiro/
├─ README.md                  este documento
├─ CLAUDE.md                  contexto técnico vivo (para trabajar con Claude Code)
├─ docs/                      documentación por capítulos, imágenes (docs/img) y sitio de GitHub Pages
├─ hardware/
│  ├─ pcb_altium/             COPIA del proyecto Altium PCB_TAMAGOCHI_FINAL (ver hardware/README.md)
│  └─ fabricacion/            Gerbers_Alux.zip (Oct 31), BOM de JLCPCB/LCSC
├─ firmware/
│  ├─ Kiro_Eyes/              sketch Arduino: Kiro_Eyes.ino + EyesCore.h (motor sin hardware)
│  └─ XIAO_GC9A01_Test/       prueba original pantalla + botones
├─ estudio/                   estudio web de animaciones (kiro_v4.html), intros, calificador
├─ herramientas/              arnés en PC, pruebas por serial y generador del sitio (build_site.py)
├─ respaldos/                 puntos de restauración del firmware (v37, v38)
└─ alternativa_genoma_clips/  sistema de animación anterior, documentado y NO usado
```

## Estado (2026-12-07)

- Animaciones y firmware probados en la XIAO + pantalla real (protoboard).
- **Kiro v1** (la PCB): diseñada, ruteada (46/46 conexiones) y enviada a fabricar; componentes SMD pedidos a LCSC (según las notas del equipo).
- **Falta el diseño de la carcasa** ([capítulo 11](docs/11-carcasa.md)).
- **2026-11-28:** PCB ensamblada y encendida: XIAO, pantalla, botones, deep sleep y medidor de batería funcionan; **el acelerómetro LIS3DH no** (fugas a GND en SDA/SCL/INT2, ver [capítulo 12](docs/12-bringup-mediciones.md)).
- **2026-12-04:** segunda placa: **el acelerómetro funciona**; la unión de la pantalla (J1) quedó inestable ([capítulo 13](docs/13-segunda-placa.md)).
- Siguiente: reparar J1, validar en la pantalla las reacciones al movimiento y diseñar la carcasa. Ver [pendientes](docs/10-pendientes.md) y las [inconsistencias detectadas](docs/09-inconsistencias.md) antes de ensamblar.

## Créditos e inspiración

Proyecto de Producción Electrónica, Universidad Iberoamericana Puebla. Diseño de hardware: Alexa y Alessandro. Firmware y animaciones: Alessandro, con asistencia de Claude Code.

Kiro está inspirado en [@lilguynet](https://www.instagram.com/lilguynet/) (Lil Guy / Starboy).
