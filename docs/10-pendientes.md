# 10. Bitácora e ideas para una v2

## Ideas para una v2
- Plano de tierra y capacitor (~100 nF) en `VBAT_DIV`.
- Cortar el divisor de batería con un MOSFET para bajar el consumo en reposo.
- Serigrafía «Kiro» en lugar de «Alux».
- Despertar con movimiento (`LIS_INT2`), temperatura y reacción a la música.
- Micrófono MEMS para detectar ritmo.

## Bitácora

| Fecha | Hito |
|---|---|
| 2026-10-02 | Primeros proyectos en Altium (`PCB_ALTIUM`, práctica de la guía) |
| 2026-10-23 | Carrito de partes de JLCPCB/LCSC exportado |
| 2026-10-31 | `PCB1` ruteada (DRC: 0 errores eléctricos, 26 estéticos), Gerbers `Gerbers_Alux.zip`, Pick & Place, BOM |
| 2026-11-10 | Placa de práctica `PCB_ALTIUM_PRUEBA` (guía del portafolio, 22 violaciones estéticas); firma "designed by Alexa and Alessandro" |
| 2026-11-14 | Cableado en protoboard (XIAO + GC9A01 + 2 botones), bug SPI/DMA resuelto, primera versión aprobada de animaciones |
| 2026-11-14…16 | Sistema genoma + clips, votaciones y nacimiento aprobado (ahora en `alternativa_genoma_clips/`) |
| 2026-11-17 | Estudio v4 definitivo: motor nuevo portado al firmware (23 expresiones), identidad guardada en EEPROM, proyecto renombrado a **Kiro** |
| 2026-11-17 | **V38**: intro KIRO (propuesta 12) + transición de hilos desde los bordes, cargado en la XIAO (50–60 fps) |
| 2026-11-17 | Repositorio y documentación por capítulos; auditoría de inconsistencias |
| 2026-11-17 | Se define la nomenclatura: PCB = **Kiro v1** (ordenada como «Alux V1»); **falta la carcasa** |
| 2026-11-28 | **Bring-up de la PCB Kiro v1**: XIAO, pantalla soldada y botones funcionan; deep sleep (azul 3 s) y medidor de batería; carga confirmada. **LIS3DH sin funcionar** (fugas a GND). Se perdió la criatura guardada por un renacer accidental (D9 a GND sin botón). Mediciones en el [capítulo 12](12-bringup-mediciones.md) |
| (según notas) | Pedidos JLCPCB y LCSC realizados; display, batería y botones en mano |
| 2026-12-02…04 | Segunda placa soldada desde cero: **el LIS3DH funciona** (aire caliente); la unión de la pantalla (J1) dio fallas intermitentes ([capítulo 13](13-segunda-placa.md)) |
| 2026-12-07 | Carcasa (tapa y base) en el repositorio; documentación publicada en el portafolio con vista 3D y descargas |
| 2026-12-08 | Cierre del proyecto |
