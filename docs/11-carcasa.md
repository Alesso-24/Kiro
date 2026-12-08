# 11. Carcasa

> **Estado: diseñada.** Archivos en [`hardware/carcasa/`](../hardware/carcasa/): `kiro-carcasa-tapa.stl` y `kiro-carcasa-base.stl`, con sus fuentes de SolidWorks 2026 (`.SLDPRT`).

## Medidas del diseño (leídas de los STL)

| Dato | Valor |
|---|---|
| Tapa | 75.9 × 74.2 × 9.4 mm, ventana de ~36 mm, dos postes de 4.5 mm |
| Base | 75.9 × 74.3 × 25.6 mm |
| Hueco de la placa | forma de la PCB (40 mm), apoyo a 12.6 mm del fondo |
| Batería | 20.4 × 37.8 mm, ~12 mm de fondo |
| USB-C | ranura abajo de 9.4 × 3.8 mm, centro a 17.6 mm del fondo. La XIAO debe quedar ~1.4 mm sobre la PCB. La pared tiene ~4.9 mm: comprobar que la clavija entre hasta el fondo |
| Botones | táctiles 12×12 mm con tapa, arriba a los lados (azul izquierda, verde derecha) |

## Requisitos del diseño
- Alojar la **PCB circular** (40 mm de diámetro, con una pestaña rectangular hacia el header del display; ver [capítulo 4](04-pcb.md)).
- Dejar ver el **display GC9A01** redondo (1.28").
- Dar acceso al **USB-C** del XIAO (carga y programación).
- Alojar la **batería LiPo** (Unit 60-20-35, 400 mAh; por el código probablemente 6.0 × 20 × 35 mm — medir la real).
- Exponer los **dos botones** (azul y verde, táctiles de 12×12 mm, conectados por cables a J3/J4).
- Sujetar la placa con los **3 agujeros M2** (taladros NPTH de 2.2 mm, numerados 7, 8 y 9 en la captura de Altium).
- Material previsto: **PLA** impreso en 3D (las notas lo mencionan al hablar de la calibración de temperatura).

## Datos mecánicos conocidos

| Dato | Valor | Fuente |
|---|---|---|
| Cuerpo de la PCB | círculo de radio 20 mm (Ø 40 mm) + pestaña; 40.0 × 45.5 mm en total | `PCB1.PcbDoc`, Gerbers |
| Espesor de la PCB | 1.0 mm | notas / [fabricación](05-fabricacion.md) |
| Agujeros de montaje | 3 × Ø 2.2 mm (M2), NPTH | `PCB1.DRR` |
| Huella del XIAO | 17.78 × 20.96 mm (X 51.11–68.89, Y 42.52–63.48 mm), centro (60, 53.06) | DRC / Pick & Place |
| Header del display J1 | 1×7, 2.54 mm, centro (60, 86.57) mm | Pick & Place |
| Conectores J2, J3, J4 | JST PH 2.0 mm, 2 pines, en Top | esquemático |
| Componentes en Top | J1–J4, U2, XIAO, Q1, R4, C3, C5 | Pick & Place |
| Componentes en Bottom | R1, R2, R3, R5, C1, C2, C4 | Pick & Place |

Coordenadas en mm, origen del proyecto de Altium (centro aproximado de la placa en (60, 60)).

## Cómo obtener el modelo 3D de la PCB
En Altium: *File → Export → STEP 3D* (en el editor de PCB). Ese STEP sirve de referencia para modelar la carcasa alrededor de los componentes reales.
