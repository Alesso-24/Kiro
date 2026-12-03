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
