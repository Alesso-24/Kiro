# 05. Comportamiento circadiano de Kiro

Autor: agente E (diseñador de comportamiento circadiano). Fecha: 2026-11-29.
Archivos: `firmware/Kiro_Eyes/Circadian.h` (lógica pura), ganchos en `firmware/Kiro_Eyes/EyesCore.h`, prueba `herramientas/arnes/soak_circadian.cpp`.

Convención de este informe: **VERIFICADO** = medido por mí en el PC (arnés g++ o compilación del sketch). **SUPUESTO** = no se pudo comprobar (pantalla real, placa, gusto de Alessandro).

## 1. Qué hace

Cada Kiro tiene su horario nocturno, un medidor de cansancio, deuda de sueño y fases del día. Todo sale de la semilla y de los rasgos de la criatura, así que es estable entre reinicios.

Entrada (la pone el `.ino`):
- `circSetTime(segundoDelDia 0..86399, horaConfiable)` cada segundo o cada cuadro.
- Los botones ya llaman a `ev*()` / `wake()`; todos pasan por `touched()` que avisa al ciclo (no hay que hacer nada más).

Si la hora **no es confiable** (o `circ.enabled = false`): `circ.active = false`, todos los efectos quedan neutros y el motor usa el comportamiento antiguo por inactividad (se duerme tras 4 a 10 min sin tocarlo, despierta solo a los 1 a 3 min). VERIFICADO: con hora no confiable el soak de 30 min de `soak.cpp` da exactamente los mismos números que antes de integrar (frames despierto 62744, mismo histograma de expresiones) e `ident.cpp` imprime lo mismo.

### 1.1 Horario personal (rasgos y semilla)

| Valor | Fórmula | Rango (barrido de 2000 criaturas, VERIFICADO) |
|---|---|---|
| Acostarse | `21 + 2.25*(1-sleepy) + 0.75*u1 + 0.25*(energy-1)`, recortado a 21..24 | 21.00 a 24.00 h |
| Necesidad de sueño | `7 + 2*(0.35*sleepy + 0.65*u2)`, mínimo `30 - acostarse` (para no despertar antes de las 06:00), máximo 9 | 7.0 a 9.0 h |
| Despertar | acostarse + necesidad | 06:00 a 08:17 |

`u1`, `u2` son hashes de la semilla. Los sleepy altos se acuestan 21:00 a 21:45 y duermen 8.3 a 9 h; los bajos se acuestan 23:15 a 24:00 y duermen 7 a 8.1 h. Nota: el rango pedido llegaba a 09:00; con estas fórmulas el máximo real es ~08:17. Si Alessandro lo quiere más tardío basta subir el peso de `u2` o permitir `sleepy` bajo con 9 h.

### 1.2 Cansancio 0..1 y deuda de sueño

- Despierto: sube 0.75 por cada 16 h (0.047/h), por `(1 + 0.08*deuda)`, y por 1.8 si ya pasó su hora de acostarse.
- Dormido: baja `0.85 / necesidad` por hora; en siesta 1.4 veces más rápido.
- Deuda (horas, 0 a 6): al terminar la noche, si durmió menos de `necesidad - 0.25 h` suma `0.8 * déficit`; si durmió de más, paga lo que sobró. La noche siguiente se alarga `0.5 * min(deuda, 4)` h (tope 10.5 h). Las siestas pagan `0.5 h` de deuda por cada hora.
- Se usa `double` para cansancio y deuda: el incremento por tick (1e-5) se pierde en `float` (hallazgo de diseño, no un error medido).

### 1.3 Fases

`DIA`, `SOMNOLIENTO` (45 min antes de acostarse, o cansancio > 0.72), `DESVELADO` (despierto pasada su hora de acostarse), `DORMIDO`, `SIESTA`, `DESPERTANDO` (4 a 10 min tras despertar, según deuda).

- **Se duerme** cuando pasa su hora de acostarse y lleva sin que lo toquen `gracia = 150 - 100*cansancio` s (si lo despertaron esta noche, `x0.7`; mínimo 45 s). Cansado se duerme antes; nunca duerme entre toques separados menos de 45 s.
- **Sueño profundo**: tras 10 min dormido y hasta 15 min antes de despertar. Ahí `wantDisplayOff = true` (solo de noche). Es la bandera para que el `.ino` apague la pantalla.
- **Siesta** (solo de día, entre 30 min tras despertar y 3 h antes de acostarse): si cansancio > `0.80 - 0.06*min(deuda,3)` y lleva 90 s sin toques; dura 20 a 50 min según sleepy (tope 90 min), hasta 3 por día, con 1 h de espera entre siestas.
- **Despertar natural**: a `acostarse + duración de la noche`; entra a DESPERTANDO con más bostezos.

### 1.4 Efectos (todos neutros cuando `!active`)

| Salida | Neutro | Con cansancio alto |
|---|---|---|
| `yawnMul`, `yawnAdd` | 1, 0 | hasta x10 y +1.6 al peso del bostezo espontáneo |
| `blinkMul` | 1 | hasta 2.2 (parpadeo más lento: 0.24 s a ~0.53 s) |
| `lid` | 0 | hasta 0.32 (párpado pesado en AWAKE/CURIOUS) |
| `lazyMul` | 1 | hasta 1.5 (emociones espontáneas más espaciadas) |
| `grumpBias` | 0 | 0..1: añade pesos a ANGRY y SAD en las emociones espontáneas |
| `tf` | 0 | 0..1 (cansancio sobre 0.5): resta peso a HYPE, PANT, HAPPY |
| `microFlag` | no | cansancio > 0.82 y sin toques 12 s: una microsiesta como mucho cada 90 a 180 s |

### 1.5 Interacción

- **Botón con el bicho dormido de noche**: despierta con un gruñido (`X_ANGRY` ~1.8 s, mal humor +0.40 a 0.75 según cuánto le faltaba), pasa a DESVELADO con `grumpBias` alto y bostezos extra, y vuelve a dormirse en 45 a 120 s. El mal humor decae en ~15 min. VERIFICADO: botones a las ~02:00 (85 s para volver a dormir) y ~04:30 dos veces (111 s y 101 s), los tres con gruñido `X_ANGRY` en el cuadro siguiente.
- **Siesta interrumpida**: mal humor +0.30.
- **Dejarlo despierto toda la noche** (toques cada 40 s): no se duerme, cansancio llega a 1.00, `grumpBias` medio 0.37 a 0.66 tras 3 h, decenas de bostezos y emociones ANGRY/SAD espontáneas, microsiestas; al día siguiente deuda 5.7 a 5.8, siestas, y la noche siguiente dura 10.1 a 10.3 h; la deuda baja a la mitad cada noche (0.47 al final de la semana).
- **USB**: si el ciclo manda dormir, el enchufado ya no lo mantiene despierto (antes `E.usb` forzaba `X_ELECTRIC` y el cansancio nunca bajaba cargando de noche).

## 2. Ganchos en EyesCore.h (qué debe llamar `Kiro_Eyes.ino`)

El archivo era LF (0 retornos de carro) y se conservó LF.

| Gancho | Qué hace |
|---|---|
| `#include "Circadian.h"` | arriba; instancia global `circ` |
| `touched()` | reemplaza las 17 apariciones de `lastActivityS = St;` en `ev*()` y `wake()`; además llama `circ.touch()` |
| `creatureFromSeed()` | llama `circ.configure(rasgos, semilla)` (no toca `rng`) |
| `evNewCreature()` | llama `circ.resetState()` (criatura nueva = sin deuda) |
| `blinkEye()` | duración `0.24f * circ.blinkMul` |
| `stepEngine()` | `circ.step(dt, circTod, circTrust)`; reacciones a despertar brusco y microsiesta; salida del sueño por `wantSleep`; sueño profundo = `X_DIMSLEEP`; pesos espontáneos (+ANGRY, +SAD, yawn, menos HYPE/PANT/HAPPY); `lazyMul`; párpado `circ.lid` |
| `setExprImpl()` | `E.microEnd = 0` |
| `struct Fx` | campo nuevo `microEnd` |

**API nueva para el `.ino`** (al final de EyesCore.h):
1. `circSetTime(uint32_t segundoDelDia, bool confiable)`: llamar ~1 vez por segundo con la hora de `Clock.h`.
2. `circCatchUp(float segundosTranscurridos, uint32_t segundoDelDia, bool confiable)`: llamar tras un periodo sin `coreFrame` (pantalla apagada, dormant, reinicio con el reloj POWMAN corriendo). Soporta hasta 24 h en bloques de 30 s. VERIFICADO: un salto de 12 h coincide con 43200 pasos de 1 s (cansancio 0.247 vs 0.245).
3. `bool circDisplayOff()`: `true` = el `.ino` puede apagar la pantalla (DISP_PWR) y seguir corriendo `coreFrame` sin renderizar o llamando `circCatchUp` cada segundo. Se vuelve `false` solo al tocar un botón o a 15 min de despertar; al volver a `false` hay que encender la pantalla y renderizar de nuevo.
4. Persistencia (opcional, para el agente de Clock/EEPROM): `circ.exportState(&cansancio, &deuda)` y `circ.importState(cansancio, deuda)` tras `coreInit`. Sin importar, al arrancar se estima el cansancio desde la hora (despierto desde su hora de despertar) y la deuda empieza en 0; si arranca de noche no cuenta esa noche para la deuda.

Detalles que el `.ino` debe saber:
- La hora debe llegar en **hora local** (el modelo no sabe de zonas horarias).
- `circ.active` indica si el ciclo manda; `circ.phase` (`CIRC_PHASE_NAME[]`) sirve para depurar por serial.
- Un salto del reloj de más de 10 min (corrección manual o por USB) re-sincroniza la fase automáticamente; perder la confianza vuelve al modo antiguo y al recuperarla re-sincroniza.
- El motor dura igual: coste por cuadro despreciable (el modelo hace un tick por segundo).

## 3. Pruebas (VERIFICADO en el PC)

`g++ -O2 herramientas/arnes/soak_circadian.cpp -o soak_circadian.exe` y ejecutar (tres semillas, ~4 min en total). No dibuja: llama a `stepEngine()` del motor real con dt = 0.04 s. Escenario por semilla (7 días, reloj desde las 12:00): noche 0 normal; noche 1 con botón a ~02:00 y dos botones a ~04:30; noche 2 **sin dormir** (toque cada 40 s hasta 1 h después de su hora de despertar); noches 3 a 6 normales; toques diurnos al azar.

**Resultado final: 203 comprobaciones, 0 fallas** (semillas 98765, 4242, 31337; los rasgos y horarios salen en la salida del programa).

Lo medido, resumido:
- Noches normales (0, 3 a 6, las tres semillas): se duerme a 1 a 10 s de pasar su hora de acostarse, despierta a su hora (diferencia máxima 12 s), cansancio al despertar 0.00, al acostarse 0.73 a 0.76 sin deuda (1.00 con deuda), 3 cambios de fase por noche (somnoliento, dormido, despertando), la pantalla se pide apagar y encender exactamente una vez cada una (2 cambios), la expresión de sueño cubre 100 % del tiempo dormido.
- Botones nocturnos: vuelve a dormir en 85, 101 a 121 s; despierta gruñón (mal humor 0.45 a 0.57) con `X_ANGRY` en el siguiente cuadro (3 de 3); no se despierta antes de tiempo después.
- Noche en vela: nunca se duerme con toques cada 40 s, cansancio 1.00, deuda 5.65 a 5.84 al día siguiente, siestas el día 3 (19 a 42 min en total, cortadas por toques diurnos), noche 3 extendida a 10.1 a 10.3 h.
- Recuperación: la deuda se divide a la mitad cada noche (5.8, 3.8, 1.9, 0.9, 0.5) y el cansancio vuelve a ~0.75 al acostarse.
- Sin oscilaciones: solo 42 cambios de fase en 7 días con ~1300 botones simulados (criterio: menos de 60 fuera de la noche en vela). Un primer intento con gracia mínima de 20 s sí oscilaba (dormido/desvelado ~1100 veces en la noche en vela); se corrigió subiendo el mínimo a 45 s.
- Microsiestas: 0 en días y noches normales; unas 275 a 282 en la noche en vela y el día siguiente (una cada ~4 min mientras está agotado).
- Modelo puro 30 días sin molestarlo (5 horarios, paso de 1 s): deuda siempre 0.00, una noche cerrada por día.
- Hora no confiable (25 h sin tocarlo): `circ.active` nunca verdadero, pantalla nunca se pide apagar, el comportamiento antiguo lo duerme 69 min por inactividad.
- Pérdida de hora 1 h, salto del reloj +5 h y -8 h: cansancio y deuda siempre en rango, sin NaN, 4 sincronizaciones.

También se comprobó (VERIFICADO): `harness.cpp`, `ident.cpp` y `soak.cpp` compilan con g++ -O2; `ident.exe` imprime la misma criatura al arrancar y al renacer; `arduino-cli compile` del sketch `Kiro_Eyes` (sin subir nada, no se tocó COM6) da 142464 bytes de flash (6 %) y 253688 bytes de RAM (48 %), antes 116 KB y 249 KB según CLAUDE.md.

### Lo que NO se pudo comprobar (SUPUESTO)
- Cómo se ve en la pantalla real: párpado pesado (`K_LID` hasta 0.32 sobre ojos abiertos), parpadeo lento (0.53 s), `X_ANGRY` de 1.8 s al despertar, `X_SURPRISE` corto tras la microsiesta, `X_DIMSLEEP` en sueño profundo. Todo reutiliza expresiones existentes; no se creó ningún visual nuevo. Hay que verlo en la placa y que Alessandro lo apruebe.
- Que el gruñido rojo (`X_ANGRY`) sea el mejor gesto al despertarlo (podría preferir uno más suave; ver 4.2).
- Consumo real con la pantalla apagada y el reloj corriendo (lo medirán otros agentes).
- Los umbrales numéricos (tiempos de gracia, 0.72, 0.82, 10 min de sueño profundo) son criterio de diseño, no medidos con una persona real; son constantes fáciles de ajustar en `Circadian.h`.
- Con el reloj POWMAN adelantándose ~1 %, la hora se desvía ~14 min por día sin corrección: el horario de dormir se correrá. Es un problema de Clock.h, no del modelo.

### Limitaciones conocidas
- Hay ~7 s de bostezo entre que el ciclo decide dormir y el motor lo muestra dormido; un toque en ese intervalo cuenta como "lo despertaron".
- Si el cargador USB está conectado no hay lógica especial de "dormir cargando" más allá de dejarlo dormir.
- Los toques que no son del usuario (`evPlug`, `evUsb`) cuentan como toques (despiertan).
- Solo hay un tipo de noche (sin fines de semana, sin adaptación al ritmo real de uso). Una mejora futura es que el horario se desplace lentamente hacia las horas en que Alessandro lo toca.

## 4. Propuestas priorizadas de expresiones e interacciones nuevas (sin implementar)

Regla de Alessandro: primero se muestran en su navegador (`estudio/kiro_v4.html`, Chrome) y solo después se portan a `EyesCore.h`. Gustos que aplican a todas: colores planos, nada recargado, sin estrellas ni destellos, sin desvanecidos (todo deforma la forma o cambia de golpe), animaciones con emoción y algo exageradas, corazones solo rojos.

| # | Propuesta | Para qué sirve | Notas de diseño |
|---|---|---|---|
| 1 | **Ojos pesados / cansado** | Cansancio entre 0.5 y 1: hoy solo es un párpado fijo (`lid`) | Párpado plano que baja y se recupera a tirones con un pequeño sobresalto ("me estoy durmiendo"); pupila baja y un poco más chica; el parpadeo tarda y se queda un instante de más cerrado. Sin lágrimas ni Zzz |
| 2 | **Despertar de golpe / refunfuño** | Reemplaza el `X_ANGRY` rojo cuando lo despiertan de noche | Un ojo abre antes que el otro, cejas (picos) un poco hacia adentro pero colores apagados (no rojo fuerte); temblor corto; luego suspiro (ojos achicados y bajan). Es el cambio que más impacto tiene |
| 3 | **Estirón matutino** | Al despertar de forma natural (`DESPERTANDO`) | Ojos se estiran verticales (torre) con un bostezo corto y vuelven a la forma de reposo con rebote; la criatura "tiembla" al terminar. Mucha exageración, poca superficie |
| 4 | **Respiración al dormir (ronquido visual)** | Hoy `K_BREATH` ya respira; hacerla más lenta y con un subir/bajar del arco y la cresta | Sin sonido ni letras. Un ronquido se puede mostrar como un "pop" pequeño y lento del tamaño cada ~4 s, alternando entre ojos |
| 5 | **Sueño inquieto** | Cuando lo despertaron esta noche o tiene deuda | Un ojo se abre una rendija y se vuelve a cerrar, un tic, la forma se desplaza de lado. Poca frecuencia |
| 6 | **Cabeceo (microsiesta)** | Hoy es `X_SLEEP` y luego `X_SURPRISE` | Los ojos caen lentos y a media bajada pegan un salto de vuelta arriba con rebote y pupila grande; es más gracioso y legible que el cambio de expresión completo |
| 7 | **Bostezo contagioso** | Si el usuario aprieta un botón y Kiro estaba por bostezar, o si se detecta que hay un bostezo | Bostezo + mirada hacia el lado; sin sensores, puede dispararse al tocarlo cuando `tf > 0.6`. Sin cambios de color |
| 8 | **Buenas noches** | Al acostarse con hora confiable | Los ojos se achican a un trazo (el que ya existe), dan una vuelta lenta de mirada y se cierran; ya hay un bostezo previo. Evitar estrellas/lunas (gusto de Alessandro) |
| 9 | **Sueño con emoción** | Cada tanto dormido, sin tocarlo | El trazo de cerrado se curva a feliz o triste unos segundos (sin corazones; si hay corazón solo rojo y pequeño) |
| 10 | **Reacción al reloj** | Cuando se conecta por USB y la hora se sincroniza | "Mirada al reloj": ojos hacia arriba, pupilas de lado, un guiño. Útil para confirmar que la hora quedó bien |

Prioridad sugerida: 2, 1, 3 (cambian lo que más se ve), luego 6, 4, 5, y el resto como detalle. Para 1 y 2, mostrar primero en el navegador variantes lado a lado (3 niveles de cansancio; 3 gestos de refunfuño).
