"""Mide la continuidad del reloj POWMAN/millis de Kiro durante pruebas de reposo, contra time.time() de la PC.
Uso:  python sueno_medir.py COMANDO [espera_max_s] [puerto]
  COMANDO ejemplo: L60  (se envia tras ver '[B] LISTO'). Reabre el puerto tras cada desconexion y
  registra: hora PC de cada linea, tiempo de reaparicion del puerto COM y primera linea tras reabrir.
"""
import sys, time, serial, re
from serial.tools import list_ports

cmd = sys.argv[1] if len(sys.argv) > 1 else "L60"
maxw = float(sys.argv[2]) if len(sys.argv) > 2 else 260
port = sys.argv[3] if len(sys.argv) > 3 else "COM6"

def present():
    return any(p.device == port for p in list_ports.comports())

def log(t0, s):
    print("%8.2f  %s" % (time.time() - t0, s), flush=True)

t0 = time.time()
ser = None
sent = False
lost_at = None
first_line_after = False
start_pc = None
pm_start = None
buf = b""
while time.time() - t0 < maxw:
    if ser is None:
        if present():
            try:
                ser = serial.Serial(port, 115200, timeout=0.2)
                ser.dtr = True
                if lost_at is not None:
                    log(t0, "PUERTO REAPARECIO (tardo %.2f s desde que desaparecio); abierto" % (time.time() - lost_at))
                    first_line_after = True
                else:
                    log(t0, "puerto abierto")
                buf = b""
            except Exception as e:
                ser = None
                time.sleep(0.05)
        else:
            time.sleep(0.05)
        continue
    try:
        data = ser.read(256)
    except Exception as e:
        log(t0, "ERROR de lectura (%s): puerto perdido" % type(e).__name__)
        try: ser.close()
        except Exception: pass
        ser = None
        lost_at = time.time()
        continue
    if not data:
        if not present():
            log(t0, "puerto desaparecio de la lista COM")
            try: ser.close()
            except Exception: pass
            ser = None
            lost_at = time.time()
        continue
    buf += data
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        s = line.decode("utf-8", "replace").strip()
        if not s:
            continue
        if first_line_after:
            log(t0, "PRIMERA LINEA tras reaparecer: " + s)
            first_line_after = False
        else:
            log(t0, s)
        if (s.startswith("[B] LISTO") or s.startswith("[H]")) and not sent:
            time.sleep(0.5)
            ser.write((cmd + "\n").encode())
            sent = True
            log(t0, ">>> enviado " + cmd)
        if s.startswith("[B] LISTO") and sent and lost_at is not None:
            log(t0, "FIN: la placa volvio a LISTO")
            if ser: ser.close()
            sys.exit(0)
if ser:
    ser.close()
log(t0, "TIMEOUT")
