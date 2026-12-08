# 6. Ensamble

Todo se solda **a mano**: cautín (610 °F con estaño 60/40) y aire caliente a **300 °C** para el acelerómetro.
La regla: **una pieza, limpiar, secar y medir** antes de la siguiente.

![Kiro funcionando](img/kiro_vivo_1.webp)

## Antes de empezar
- Piezas contadas contra la [lista](02-hardware.md).
- Placa vacía: sin corto entre 3V3 y GND.
- XIAO probada suelta por USB.

## Orden de soldado

| # | Paso | Cómo | Cómo comprobar |
|---|---|---|---|
| 1 | R2, R1 (4.7 kΩ) | Cautín | 3V3 a D5 y a D4: 4.6 kΩ |
| 2 | R5, R3 (100 kΩ) | Cautín | 3V3 a D3 y BAT+ a D0: ~98 kΩ |
| 3 | C2, C4, C1 | Cautín | Sin corto entre 3V3 y GND |
| 4 | R4 (100 kΩ) | Cautín | BAT+ a GND: ~198 kΩ |
| 5 | C3 | Cautín | 3V3 a GND: ~10.6 µF |
| 6 | Q1 (BSS84) | Cautín | Modo diodo, rojo en J1 pin 7 y negro en 3V3: ~0.59 V |
| 7 | C5 | Cautín | 3V3 a GND sin corto |
| 8 | **U2 LIS3DHTR** | Aire caliente 300 °C, pads preestañados, aluminio alrededor | D4, D5 y D7 en modo diodo: ~0.71 V |
| 9 | XIAO | Cautín; también sus pads BAT+ y BAT− de abajo, **sin unirlos entre sí** | USB reconoce la placa |
| 10 | J2, J3, J4 | Cautín | Verificar polaridad de la batería |
| 11 | J1 y pantalla | Cautín. Orden: RST, CS, DC, SDA, SCL, GND, VCC | Sin puentes entre pines vecinos |

## Pruebas después de soldar
1. Solo USB: 3.3 V en el pad `3V3`.
2. Escaneo I2C: aparece **0x18** (`firmware/Kiro_LIS3DH_Test`).
3. Cargar [Kiro_Eyes](07-firmware.md).
4. Conectar la batería y probar los botones.

## Si algo no responde
| Síntoma | Qué revisar |
|---|---|
| USB no detecta la XIAO | Cable de datos; mantener BOOT al conectar; residuo bajo la XIAO |
| Pantalla negra | 3.3 V en J1 VCC; puentes entre CS, DC, SDA y SCL |
| Acelerómetro no aparece | Flux bajo el chip; medir SDA y SCL a GND; recalentar |
| Lecturas que cambian solas | Flux o alcohol sin secar |
