# 13. Segunda placa Kiro v1, soldada y medida paso a paso (2 al 4 de diciembre de 2026)

Se soldó una segunda PCB Kiro v1 desde cero: **una pieza, limpiar, secar, medir** y solo entonces la siguiente.
Multímetro Hioki, cautín (610 °F con estaño 60/40 de Steren) y aire caliente (300 °C) para el acelerómetro.
Fotos originales clasificadas en [`fotos/2026-12-03-soldadura/`](../fotos/2026-12-03-soldadura/LEEME.md).

Pasta (flux) y esponja de latón usadas en el taller:

![Pasta para soldar](img/placa2_pasta_flux.webp)

![Esponja de latón](img/placa2_esponja_laton.webp)

La técnica general (THT, SMD, aire caliente y defectos) está en la página «Teoría de soldadura» del portafolio.

## Resultado final (4-dic)
| Parte | Estado |
|---|---|
| Pasivos R1-R5 y C1-C5, Q1 | Soldados y medidos |
| Acelerómetro LIS3DH | **Funciona** (el de la primera placa no) |
| XIAO RP2350 | Funciona (la primera XIAO usada en esta placa falló por USB estando montada; causa no confirmada) |
| Pantalla GC9A01 en J1 | **Inestable**: se llegó a ver bien y a quedar negra o corrupta; SCL (J1 pin 5) se hunde a GND con la pantalla soldada |
| Demostración | Programa portátil en el navegador con los ojos reaccionando al acelerómetro |

## Paso a paso

### 0. XIAO nueva, suelta
Prueba de los 11 pines D0-D10 (salida, pull-up, pull-down y cortos entre pines): 0 fallos. Se cargó el firmware.

### 1. Placa desnuda
A GND: 3V3 8 MΩ, D3 20 MΩ, D4 > 40 MΩ, D5 > 50 MΩ. Es la referencia: en la primera placa las fugas eran de 0.2 a 5 kΩ.

### 2 a 10. Pasivos y Q1
| Paso | Pieza | Para qué sirve | Medición | Resultado |
|---|---|---|---|---|
| 2 | R2 4.7 kΩ | Pull-up I2C (SCL) | 3V3-D5 | 4.6 kΩ |
| 3 | R1 4.7 kΩ | Pull-up I2C (SDA) | 3V3-D4; D4-D5 | 4.6 kΩ; 9.35 kΩ |
| 4 | R5 100 kΩ | Apaga Q1 mientras arranca | 3V3-D3 | 97.8-98.8 kΩ |
| 5 | R3 100 kΩ | Divisor de batería (arriba) | BAT+-D0 | 98.8 kΩ |
| 6 | C2 100 nF | Desacople de 3V3 | Capacitancia 3V3-GND | 0.1 µF |
| 7 | C4 10 µF | Reserva de 3V3 | suelto 8 µF; 3V3-GND | 8-11 µF |
| 8 | C1 100 nF | Desacople de la pantalla | suelto 86 nF; J1p7-GND | sin corto |
| 9 | R4 100 kΩ | Divisor de batería (abajo) | D0-GND; BAT+-GND | 98.6 kΩ; 198 kΩ |
| 10 | C3 100 nF | Desacople del acelerómetro | 3V3-GND | 10.6 µF, sin fuga |
| 11 | Q1 BSS84 | Interruptor de la pantalla | diodo rojo J1p7, negro 3V3 | 0.592 V |
| 12 | C5 100 nF | Desacople VDD_IO | 3V3-GND | 10.5 µF |

**Lección:** una lectura baja que sube sola (R5 70-87 kΩ, R3 89 kΩ) era flux o alcohol sin secar. Limpiar, **absorber** y secar.

### 13. Acelerómetro LIS3DH (U2), con aire caliente
1. Antes: D4, D5 y D7 en modo diodo (rojo en GND) = abiertos. Sirve para comparar.
2. Pads preestañados finos, flux «no clean», aire a 300 °C con flujo bajo.
3. Después: las tres líneas 0.712-0.719 V (el chip hace contacto), sin cortos.
4. Prueba con la XIAO suelta y cinco cables (`firmware/Kiro_LIS3DH_Test`): solo 0x18, `WHO_AM_I` 0x33, 0 errores en 4000 operaciones a 100 y 400 kHz, INT2 correcto, self-test X 72-99, Y 87-105, Z 87-100 (válido 17-360), gravedad 0.96-0.99 g.

![Papel aluminio dejando libre solo la zona del acelerómetro](img/placa2_escudo_aluminio.webp)

![Calentando con la pistola de aire](img/placa2_aire_caliente.webp)

La placa en esta etapa, con Q1, el acelerómetro, C3 y C5, antes de soldar la XIAO:

![Cara superior](img/placa2_superior.webp)

![La placa sobre la mesa](img/placa2_mesa.webp)

### 14. XIAO montada y falla de USB
La primera XIAO montada aparecía como «dispositivo no reconocido» (tampoco en BOOT). Desoldada volvió a funcionar (11/11). Lecturas de 3V3 y 5V que cambiaban solas y se estabilizaban al secar apuntan a alcohol o flux debajo; **no confirmado**. Con otra XIAO funcionó.

### 15. Pantalla y diagnóstico de J1
- La pantalla funcionó; después empezó a trabarse y quedar negra.
- Se escribieron pruebas que miden las líneas desde el propio microcontrolador (`Kiro_Pantalla_Diag`, `_Pines`, `_Fuerza`, `_Banco`).
- Hallazgos: SCL hundida a 0.7 V; en otra ronda, puente CS-DC (J1 p2-p3). Repasar soldaduras los quitaba por ratos.
- Sin pantalla, banco de 5 rondas correcto: 3.294 V en alto, < 50 mV en bajo, cuadrada 1.640-1.646 V en las cuatro líneas, Q1 corta.
- Conclusión: unión inestable en J1 / pantalla. Con la pantalla, SCL vuelve a hundirse. **Pendiente de reparar** (idea: cablear la pantalla con 7 cables cortos).

### 16. Firmware de la entrega
- `Kiro_Eyes` en modo suave: 150 MHz, SPI 12.5 MHz, líneas a 4 mA.
- `Accel.h`: reacciones al tomar, mover, agitar, golpear, mecer, de cabeza, caída, dejar y despertar. `Fisica.h`: ojos con gravedad, choques y rebotes. `AutoCal.h`: orientación sin calibrar.
- `Salud.h`: la pantalla solo se usa si funciona; si una línea muere, los ojos se duermen y se apaga. Serial `P` la enciende o apaga.

### 17. Programa portátil
`herramientas/make_portatil.py` genera `Kiro_Portatil.zip`: en Windows `Abrir Kiro.bat` detecta la XIAO solo (PowerShell, sin instalar nada); alternativa con Web Serial en Chrome/Edge; modo demo con el ratón; botones virtuales; tamaño de ojos y modo «solo ojos». Reacciones y umbrales ajustables, grabación guiada y gestos propios.

## Qué no está comprobado
Los ojos con gravedad y las reacciones nuevas **no se validaron visualmente en la pantalla física** (solo en simulación). El programa portátil no se probó en otra computadora ni en Mac. Consumo, botones físicos y carcasa siguen pendientes.
