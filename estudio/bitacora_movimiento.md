# Bitácora del movimiento de Kiro

## 2026-12-03 · Placa nueva armada
- Placa Kiro v1 nueva: R1-R5, C1-C5, Q1 y LIS3DH soldados y medidos pieza por pieza.
- LIS3DH validado: 0x18, WHO_AM_I 0x33, self-test en los tres ejes, INT2 en D7.
- La primera XIAO falló por USB una vez montada (causa no confirmada). Con otra XIAO funciona, también con batería.
- La pantalla se quedó negra una vez y volvió: revisar soldaduras de J1 y cable plano.
- Firmware `Kiro_Eyes` ya lee el acelerómetro (moverla despierta, agitarla marea, sacudida fuerte enoja).

## Estudio de movimiento (navegador)
- Reacciones con umbral, animación, duración y prioridad ajustables; gestos propios grabados.
- Nuevo: grabación guiada, posturas, «la tomaron / la dejaron», ojos con inercia hasta el borde.
- Estos ajustes todavía NO están en la pantalla de la placa.
- Botones: pendientes de revisar.

## Grabaciones y observaciones
- Modo vivo agregado (cadenas de animaciones, humor por insistencia, vida propia, miradas, rebotes). Al hacerlo no había grabaciones guiadas guardadas.
- 2026-12-03 (tarde): pantalla negra/trabada. SCL (J1 p5) llego a hundirse a 0.7 V con la pantalla soldada (dos pantallas). Sin pantalla, banco de 5 rondas OK (3.294 V, cuadrada 1.640-1.646 V, Q1 corta). Kiro_Eyes: SPI 12.5 MHz, lineas a 12 mA, redibujo cada 1 s. Sigue: soldar pantalla.
- 2026-12-03: pantalla nueva funcionando. Modo vivo portado a Kiro_Eyes (Accel.h): inercia al borde, cadenas, humor, tomar/dejar, posturas, vida propia; SPI 25 MHz, redibujo cada 4 s. Basado en umbrales ajustados (fuerte 1.2 en placa); sin grabaciones guiadas. Estable 75 s por serial; falta validacion visual.
- 2026-12-03: 5 agentes (orientacion, fisica de ojos, reacciones, autocalibracion, revision en PC). Integrado y compilado en Kiro_Eyes (Fisica.h, AutoCal.h, Accel.h, Salud.h vigilante de pines + alertas en PC). AUN SIN CARGAR: J1 con puente p2-p3 y SCL hundida.
- 2026-12-04: entrega. Kiro_Eyes en modo suave (150 MHz, SPI 12.5 MHz, lineas 4 mA); Salud.h: pantalla solo si funciona (se duerme y apaga si una linea queda muerta; si la placa se cae no reintenta sola; serial P reintenta). Con pantalla apagada: estable >90 s, 50 lecturas/s. Con pantalla: SCL (J1 p5) se hunde. Programa portatil: herramientas/make_portatil.py -> Descargas/Kiro_Portatil.zip (HTML con Web Serial + modo demo; Web Serial con la placa real SIN probar). Pendientes: reparar J1, fotos de soldaduras, portafolio, botones.
- 2026-12-04: programa portatil final en Descargas/Kiro_Portatil.zip: Kiro.ps1 detecta la XIAO solo (Windows), alternativa Web Serial, modo demo, botones virtuales, tamano de ojos y modo «solo ojos» (tecla O).
