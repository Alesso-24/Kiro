# 12. Bring-up de la PCB Kiro v1 y mediciones (2026-11-28)

Primer encendido de la **PCB Kiro v1** con la XIAO RP2350 soldada, luego con la pantalla soldada y los botones conectados. Este capítulo reúne **todas las mediciones del día**, lo que significan y lo que queda pendiente. Detalle de la ruta de diagnóstico: cada hallazgo indica con qué se midió (multímetro o firmware).

> **Multímetro usado:** multímetro de bolsillo tipo XL830L. En el rango **20k** el número en pantalla está en **kΩ** aunque no muestre unidad (`0.2` = 200 Ω, `4.85` = 4.85 kΩ). Un `1` solo a la izquierda es sobrerrango = **abierto**. El modo de continuidad (pitido) solo suena por debajo de unos 30–50 Ω, por eso **no detecta fugas de cientos de ohms o kΩ**.
> En los rangos de resistencia aplica menos de ~0.5 V: no polariza diodos de protección, así que las lecturas son de caminos ohmicos reales.

## 1. Estado final del día

| Función | Estado |
|---|---|
| XIAO RP2350 (USB, 3V3, reloj, firmware) | ✅ funciona |
| Pantalla GC9A01 soldada a J1 | ✅ funciona (60 fps); hubo un parpadeo antes de soldarla, causa no confirmada |
| Botón azul (D6) | ✅ pulsaciones limpias, sin rebotes |
| Botón verde (D9) | ✅ pulsaciones limpias una vez conectado el botón |
| Apagado por azul 3 s (deep sleep) | ✅ apaga y despierta (probado por Alessandro, cargando) |
| Medidor de batería de la XIAO (GPIO29) | ✅ coherente; la batería está baja y **carga** |
| Divisor de batería de la PCB (D0 / GPIO26) | ❌ lectura inestable (ver §6) |
| **Acelerómetro LIS3DH** | ❌ **no funciona**: fugas a GND en SDA, SCL e INT2 (ver §3) |
| Energía del display (Q1 / D3) | ⚠️ funciona manejándola desde el firmware; red D3 con fuga de unos kΩ |

## Fotos del día

![La placa ensamblada vista de arriba](img/kiro-placa-frente.webp)
*La placa ensamblada, antes de soldar la pantalla: XIAO RP2350, tres conectores JST (botón 1, botón 2 y batería), Q1 y el acelerómetro a la derecha de la XIAO. El header de 7 pines de arriba espera la pantalla.*

![El reverso de la placa](img/kiro-placa-reverso.webp)
*El reverso, con las soldaduras hechas a mano. Cerca de los pines de la XIAO se ven manchas de residuo, probablemente flux (relevante para las fugas del LIS3DH, sección 3).*

![Pila y botones por atrás](img/kiro-pila-y-botones.webp)
*Por atrás: la pila LiPo pegada a la placa y los botones azul y verde a los lados.*

![Vista de perfil](img/kiro-perfil.webp)
*De perfil: pantalla, PCB y batería forman un sándwich delgado.*

![Kiro con ojos amarillos](img/kiro-ojos-amarillos.webp)
*Kiro funcionando en su placa: una criatura recién nacida.*

![Intro del logo KIRO](img/kiro-intro-colores.webp)
*La intro del logo KIRO en la pantalla real: las letras cambian de color.*

Los videos (intro y nacimiento completos, expresiones, soldadura, sin audio) están en la [página del proyecto en el portafolio](https://alesso-24.github.io/portfolio/docs/produccion-electronica/practicas/proyecto-kiro/#bringup).

## 2. Pruebas de software con USB conectado

- La XIAO enumera como `COM6` (VID `2886`, PID `0058`) → el 5 V, el regulador y el RP2350 están sanos; no hay un corto duro.
- Temperatura del chip RP2350 en reposo: **25.7 °C** (sin calentamiento).
- Botones en reposo (sin conectar): BTN1 (D6) = 1, BTN2 (D9) = 1 sin pull-up; ver §5 para D9 con pull-up.

## 3. LIS3DH (U2): fugas a GND

### 3.1 Qué se vio por software
| Prueba | Resultado |
|---|---|
| Escaneo I2C (`Wire1`: SDA=GPIO6, SCL=GPIO7) | **Falso positivo**: contestan 0x01…0x7E. Con SDA a tierra todo "da ACK". |
| `WHO_AM_I` (reg 0x0F en 0x18 y 0x19) | Sin respuesta válida (esperado 0x33) |
| Recuperación del bus (18 pulsos reales en SCL) | SDA **sigue en 0** → no es un esclavo atorado |
| Lectura con todos los pines en entrada (sin pull) | D3=0, D4=0, D5=0, D7=0 (las líneas con pull-up a 3V3 deberían leer 1) |

Las pruebas con pull-down interno del RP2350 **no son confiables** (errata RP2350-E9: una entrada con pull-down puede leer alto tras estar alta). Lo que sí sirve: medir el tiempo que tarda la línea en subir o bajar al soltarla.

Prueba de soltar la línea (sin pull interno, µs hasta llegar al nivel opuesto; 9999 = nunca):

| Línea | Suelta desde LOW → sube | Suelta desde HIGH → baja | Lectura |
|---|---|---|---|
| D3 DISP_PWR (GPIO5) | nunca | **0 µs** | camino a GND |
| D4 SDA (GPIO6) | nunca | **14 µs** | camino a GND |
| D5 SCL (GPIO7) | nunca | **0 µs** | camino a GND |
| D7 LIS_INT2 (GPIO1) | nunca | **0 µs** | camino a GND |
| D0, D6, D8 | nunca | nunca | flotantes (sin camino) |
| D1, D2, D9, D10 | sube rápido | nunca | lectura no concluyente (flotantes) |

### 3.2 Voltajes con el multímetro (USB conectado, firmware con todo en entrada)
| Punto | Voltaje | Esperado |
|---|---|---|
| Pin 3V3 de la XIAO | 3.3 V | 3.3 V ✅ |
| J1 pin 1 (red 3V3) | 3.26 V | 3.3 V ✅ |
| R1, R2, R5 (pad de 3V3) | 3.26 V | ✅ |
| C5 (pad positivo / pad GND) | 3.3 V / 0 V | ✅ → **el 3V3 sí llega a la zona del chip** |
| Pin D4 / pad de señal de R1 (SDA) | 0.22 V / 0.21 V | 3.3 V ❌ |
| Pin D5 / pad de señal de R2 (SCL) | 0.98 V / 1.02 V | 3.3 V ❌ |
| Pin D3 / pad de señal de R5 (gate de Q1) | 1.10–1.25 V / 0.94 V | 3.3 V ❌ |
| Pin D7 (INT2) | 0.02 V | bajo normal con INT2 sin disparar |

Los pines y sus pads de resistencia coinciden entre sí: las conexiones están bien y hay **una fuga resistiva a GND en cada red**. Resistencia a GND que explica cada voltaje (pull-up de 4.7 kΩ y 3.26 V): SDA ≈ **340 Ω**, SCL ≈ **2 kΩ**.

### 3.3 Resistencia sin alimentar (rango 20k, en kΩ)
| Medición | Punta normal | Punta invertida |
|---|---|---|
| D4 (SDA) a GND | **0.2** | 0.18 |
| D5 (SCL) a GND | 4.85 | 4.02 |
| D3 (DISP_PWR) a GND | 4.45 | 2.91 |
| D7 (INT2) a GND | 3.56 | 3.15 |
| D4 – D5 | 5.38 | 4.39 |
| D3 – D4 | 2.96 | 3.37 |

- Casi no cambia al invertir: **fuga ohmica**, no diodos.
- Los valores entre pines suman los de cada pin a GND (D4–D5 ≈ 0.2 + 4.5): **cada línea va a GND por su cuenta**; no hay puentes entre ellas.
- **Control** (a GND): D6, D8, D9, D10, D1 y D2 → todos `1` (abierto), sin pitido. Es decir, la fuga está **solo** en D3, D4, D5 y D7.

### 3.4 Diagnóstico y pendientes
- **Hipótesis (sin confirmar):** residuo de flux o puente de soldadura a medias bajo el LGA (SDA pin 6, SCL pin 4 e INT2 pin 9 son vecinos de pines a GND). D3 (gate de Q1) es otra red; su fuga puede ser aparte (cerca de Q1/R5).
- **Pendiente (lunes):** limpiar con alcohol isopropílico ≥90 % y cepillo suave el chip U2, los pines de la XIAO y los pads de R1, R2, R5; dejar secar; **repetir** §3.3. Si D4 sigue en ~200 Ω: puente bajo el chip → retrabajo con aire caliente, o módulo LIS3DH externo como contorno.
- Verificar después: escaneo I2C debe mostrar solo 0x18, `WHO_AM_I` = 0x33.

## 4. Pantalla (J1) y energía (Q1)

- **Orden de J1:** 1 RST/3V3 · 2 CS · 3 DC · 4 MOSI · 5 SCK · 6 GND · 7 VCC_DISP.
- **J1 pin 7 contra pin 6 (VCC–GND), sin alimentar:** **7.08 kΩ** → no hay corto (solo C1 y la carga del módulo); seguro conectar la pantalla.
- Sin RST por hardware (RST a 3V3): la reinicialización se hace con **corte de energía por Q1 + `tft.begin()`** (firmware `displayReinit`). Modo de reconexión en caliente (`hotplug`, serial `H`, cada 5 s) pensado para apoyar la pantalla sin soldar; queda **apagado por defecto**.
- La pantalla soldada funciona a ~60 fps. **Parpadeo previo no explicado:** podía ser el contacto sin soldar o los sketches de prueba intercalados. Si reaparece, mida el voltaje en J1 pin 7 con la pantalla en brillo alto: si baja de ~3.0 V, el BSS84 (Q1) cae tensión; prueba rápida: un cable de J1 pin 1 a pin 7.
- Efecto de la fuga de D3: el gate de Q1 queda a ~1.1 V sin manejarlo (Q1 medio encendido). El firmware lo maneja en **LOW** (encendido) y la fuga solo gasta ≈ 0.3 mA.

## 5. Botones

Con pull-up interno (`INPUT_PULLUP`), activos en LOW:

| Momento | BTN1 azul (GPIO0) | BTN2 verde (GPIO4) | INT2 (GPIO1) |
|---|---|---|---|
| Botones sin conectar | 1 | **0** (fuga a GND) | 0 |
| Botones conectados, reposo | 1 | 1 | 0 |

Pulsaciones registradas (5 ms de muestreo, sin rebotes visibles):
- **Azul**: 180, 185, 195 ms; luego 155, 130, 185, 140, 185 ms.
- **Verde**: una pulsación de **4830 ms** (primera prueba, causa no aclarada: pulsación larga o contacto momentáneo); luego 200, 155, 160, 160, 200, 180 ms.

Conclusión: ambos botones funcionan. La fuga de D9 aparecía solo con el botón desconectado.

> **Incidente (criatura perdida):** con D9 a GND el firmware vio "verde apretado 5 s", ejecutó el renacer y guardó una criatura nueva (la anterior no estaba anotada). Después, `criatura=67` pasó a `criatura=302` en otro renacer. Protección añadida: si el verde está a GND al encender no cuenta hasta soltarlo; `ALLOW_REBIRTH` activa/desactiva el renacer por botón (hoy **1**).

## 6. Batería

| Medición | Resultado |
|---|---|
| `V` (medidor de la XIAO, GPIO29 con GPIO19 alto) | 3.286 V (0 %) → luego 3.467 → 3.478 V (7 %) |
| `B`: XIAO GPIO29 (×2, raw 2139 / 2144) | **3.448 / 3.457 V** |
| `B`: PCB GPIO26 / D0 (R3/R4 100k/100k, ×2) | **2.065 → 1.844 V** (cambia solo, no coincide con 3.45 V) |
| ADC D0 con la batería sin conectar | raw 2556 → 2.06 V (flotante) |
| Monitor de 9 min (cada 30 s) | **3.574 V (17 %) → 3.615 V (22 %)**, +47 mV en 520 s |

- El medidor de la XIAO es coherente: 3.45 V es una LiPo **casi vacía**, no un fallo; y la **tensión sube**: **está cargando** (mirar también el LED rojo CHG de la XIAO).
- El `cargando` del firmware solo indica USB conectado o tendencia al alza; no es detección real del chip cargador.
- **Divisor de la PCB (D0):** lee inestable y bajo. Causa probable: 100 kΩ en serie con la impedancia de entrada del ADC del RP2350, sin capacitor en el pin. Corrección para la v2: capacitor (≈100 nF) en `VBAT_DIV` o divisor de menor impedancia. Por ahora se usa el medidor interno de la XIAO.

## 7. Rendimiento y apagado

- Monitor de 9 min: **60 fps de mediana**, mínimo 43, render máximo 25.6 ms (una vez); **0 reinicios, 0 renacimientos**, 0 caídas del USB (el único corte fue una desconexión manual).
- **Deep sleep** (azul 3 s): pantalla off (`DISPOFF`+`SLPIN`), Q1 off, líneas del display a LOW, divisor de batería off (GPIO19), relojes al cristal, PLLs y ROSC apagados, `xosc_dormant()` con despertar por GPIO0 en nivel bajo, y reinicio limpio al despertar (la criatura se conserva). **Probado por Alessandro**: apaga y despierta mientras carga. La carga la hace el cargador de la XIAO, independiente del RP2350.
- **No medido todavía:** corriente real en sueño (se necesita la batería sola y el multímetro en serie).

## 8. Pendiente de medir o documentar

- [ ] Repetir §3.3 después de limpiar con alcohol (lunes) y confirmar I2C 0x18 / `WHO_AM_I` 0x33.
- [ ] Consumo en deep sleep con la batería sola (multímetro en serie en mA/µA).
- [ ] Voltaje de J1 pin 7 con la pantalla en blanco (caída en Q1).
- [ ] Corriente de carga y tiempo de carga completo (LED CHG).
- [ ] Origen del parpadeo de la pantalla antes de soldarla.
- [ ] Capacitor en `VBAT_DIV` (probar con uno externo en D0).
- [x] Fotos reales de la PCB ensamblada y la pantalla soldada (sección «Fotos del día»). Faltan fotos de las pruebas con multímetro.
- [ ] Ventana protectora para la pantalla (el polarizador se raya con facilidad; diseñar en [la carcasa](11-carcasa.md)).

## 9. Herramientas usadas

| Archivo | Para qué |
|---|---|
| `firmware/Kiro_Bringup/` | Diagnóstico completo (líneas, escaneo I2C, WHO_AM_I, ADC, temperatura, stream del acelerómetro) |
| `firmware/Kiro_Diag_Lineas/` | Mide el tiempo de subida/bajada de cada línea al soltarla + recuperación de SDA |
| `firmware/Kiro_Diag_Botones/` | Reporta cada cambio de los botones con su hora |
| `herramientas/serial/monitor_bateria.py` | Monitor de 9 min: batería, fps, reinicios, renacimientos (reconecta si cae el puerto) |
| Serial `B` / `V` del firmware | ADC crudo de ambos divisores y estado de batería |
