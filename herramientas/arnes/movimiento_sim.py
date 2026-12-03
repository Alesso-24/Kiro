# Un solo comando (desde la carpeta Kiro):  python herramientas/arnes/movimiento_sim.py [carpeta_salida] [escenario ...]
# Compila movimiento_sim.cpp con el EyesCore.h y Accel.h ACTUALES, corre los escenarios, hace una lamina PNG por
# escenario (circulo gris = fuera de la pantalla redonda) y deja resumen.txt + un .log por escenario.
import os, sys, glob, subprocess, shutil, tempfile
import numpy as np
from PIL import Image, ImageDraw

AQUI = os.path.dirname(os.path.abspath(__file__))
SAL = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(tempfile.gettempdir(), "kiro_sim")
os.makedirs(SAL, exist_ok=True)
EXE = os.path.join(SAL, "movimiento_sim.exe")
CMD = ["g++", "-O2", "-static", "-I", os.path.join(AQUI, "stubs_acel"), os.path.join(AQUI, "movimiento_sim.cpp"), "-o", EXE]
if subprocess.run(CMD + ["-DSIM_REAC"], capture_output=True).returncode:
    print("(sin nombres de reaccion: Accel.h cambio sus internos)")
    subprocess.run(CMD, check=True)
lista = [l.split("\t") for l in subprocess.run([EXE, "lista"], capture_output=True, text=True).stdout.splitlines()]
if len(sys.argv) > 2:
    lista = [l for l in lista if l[0] in sys.argv[2:]]

yy, xx = np.mgrid[0:240, 0:240]
FUERA = (xx + .5 - 120) ** 2 + (yy + .5 - 120) ** 2 > 120 ** 2

def png(raw):
    a = np.fromfile(raw, dtype=np.uint16).reshape(240, 240)
    rgb = np.dstack([((a >> 11) & 31) * 255 // 31, ((a >> 5) & 63) * 255 // 63, (a & 31) * 255 // 31]).astype(np.uint8)
    rgb[FUERA & (a == 0)] = (60, 60, 66)                      # fuera del circulo
    rgb[FUERA & (a != 0)] = (rgb[FUERA & (a != 0)] // 3 + np.array([170, 0, 170])).clip(0, 255)  # recortado = magenta
    return Image.fromarray(rgb)

resumen = []
for nombre, desc in lista:
    tmp = os.path.join(SAL, "raw")
    shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
    r = subprocess.run([EXE, nombre, tmp], capture_output=True, text=True)
    open(os.path.join(SAL, nombre + ".log"), "w").write(r.stdout)
    ex = [l[5:] for l in r.stdout.splitlines() if l.startswith("EXPR")]
    reac = [l[5:] for l in r.stdout.splitlines() if l.startswith("REAC")]
    res = [l for l in r.stdout.splitlines() if l.startswith(("RESUMEN", "SUENO", "NO_DURMIO", "NAN", "POCO"))]
    resumen.append("== %s (%s)\n  reacciones: %s\n  expr: %s\n  %s" % (nombre, desc, " | ".join(reac), " | ".join(ex), "\n  ".join(res) if r.returncode == 0 else "FALLO %d" % r.returncode))
    fr = sorted(glob.glob(os.path.join(tmp, "*.raw")), key=lambda p: float(os.path.basename(p).split("__")[2]))
    if fr:
        cols = 5; filas = (len(fr) + cols - 1) // cols
        hoja = Image.new("RGB", (cols * 244, filas * 262), (255, 255, 255)); d = ImageDraw.Draw(hoja)
        for i, p in enumerate(fr):
            _, tag, t, expr, off = os.path.basename(p)[:-4].split("__")
            x, y = (i % cols) * 244 + 2, (i // cols) * 262
            hoja.paste(png(p), (x, y + 20)); d.text((x + 2, y + 5), "%s t=%.2f %s %s" % (tag, float(t), expr, off), fill=(0, 0, 0))
        hoja.save(os.path.join(SAL, nombre + ".png"))
    shutil.rmtree(tmp, ignore_errors=True)

# deteccion de golpecitos segun el desfase entre el golpe y el muestreo del sensor
for nombre in ("golpecito",):
    if not any(l[0] == nombre for l in lista):
        continue
    ok = 0; N = 20
    tmp = os.path.join(SAL, "raw"); os.makedirs(tmp, exist_ok=True)
    for i in range(N):
        out = subprocess.run([EXE, nombre, tmp, "162", str(i * 5)], capture_output=True, text=True).stdout
        ok += any(l.startswith("REAC") and l.split()[2] in ("GOLPE", "DOBLE") and 5 < float(l.split()[1]) < 6 for l in out.splitlines())
    resumen.append("== deteccion %s: %d/%d desfases detectan el golpe (GOLPE/DOBLE)" % (nombre, ok, N))
    shutil.rmtree(tmp, ignore_errors=True)

if len(sys.argv) <= 2 or "estres" in sys.argv[2:]:
    r = subprocess.run([EXE, "estres", SAL], capture_output=True, text=True, timeout=500)
    resumen.append("== estres: " + (r.stdout.strip() or "FALLO %d" % r.returncode))

open(os.path.join(SAL, "resumen.txt"), "w", encoding="utf-8").write("\n".join(resumen) + "\n")
print("\n".join(resumen))
print("salida:", SAL)
