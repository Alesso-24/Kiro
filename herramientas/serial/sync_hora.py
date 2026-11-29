#!/usr/bin/env python
"""Sincroniza la hora de Kiro por USB serial (115200).

Protocolo (texto ASCII, una linea por orden, terminada en \\n):
  PC -> Kiro   T<epoca_local>\\n     epoca LOCAL en segundos = UTC + zona horaria (con horario de verano). Ej: T1796072400
  PC -> Kiro   T?\\n                 consulta: Kiro responde con la linea [CLK]
  Kiro -> PC   [SYNC] OK epoch=<n> err=<s> conf=<0|1|2> drift=<ppm>
                 err = segundos que Kiro estaba equivocado (verdad - Kiro) antes de corregir
                 conf: 0 DESCONOCIDA, 1 ESTIMADA, 2 SINCRONIZADA
  Kiro -> PC   [SYNC] ERR <motivo>   (rango invalido, etc.)
  Kiro -> PC   [CLK] epoch=<n> sod=<segundo del dia> day=<n> conf=<c> drift=<ppm> boot=<0..3> writes=<n>

El script espera al limite del segundo para enviar el valor del SIGUIENTE segundo (error tipico < 50 ms).
Uso:  python sync_hora.py            (autodetecta el puerto, VID 2886)
      python sync_hora.py --port COM6 --query
      python sync_hora.py --list
"""
import argparse, sys, time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("Falta pyserial: pip install pyserial")

VID_SEEED = 0x2886


def find_port():
    c = [p for p in list_ports.comports() if p.vid == VID_SEEED]
    return c[0].device if c else None


def local_epoch(t=None):
    """Epoca local: UTC + desfase local vigente (incluye horario de verano)."""
    t = time.time() if t is None else t
    return int(t) + time.localtime(t).tm_gmtoff


def read_until(ser, prefixes, timeout):
    end = time.time() + timeout
    while time.time() < end:
        line = ser.readline().decode(errors="ignore").strip()
        if any(line.startswith(p) for p in prefixes):
            return line
    return None


def main():
    ap = argparse.ArgumentParser(description="Sincroniza la hora de Kiro por USB")
    ap.add_argument("--port", help="puerto (por defecto, autodetecta VID 2886)")
    ap.add_argument("--list", action="store_true", help="lista los puertos y sale")
    ap.add_argument("--query", action="store_true", help="solo consulta la hora de Kiro (T?)")
    ap.add_argument("--retries", type=int, default=3)
    ap.add_argument("--offset-hours", type=float, default=None,
                    help="fuerza la zona horaria (horas respecto a UTC) en vez de la del sistema")
    a = ap.parse_args()

    if a.list:
        for p in list_ports.comports():
            print(f"{p.device}  vid={p.vid and hex(p.vid)}  pid={p.pid and hex(p.pid)}  {p.description}")
        return 0
    port = a.port or find_port()
    if not port:
        print("No se encontro un XIAO (VID 0x2886). Conectalo o usa --port.")
        return 2
    print(f"Puerto: {port}")
    ser = serial.Serial(port, 115200, timeout=0.3)
    time.sleep(0.3)
    ser.reset_input_buffer()

    if a.query:
        ser.write(b"T?\n")
        line = read_until(ser, ("[CLK]",), 2.0)
        print(line or "Sin respuesta (el firmware no tiene el parche de reloj?)")
        return 0 if line else 1

    for intento in range(1, a.retries + 1):
        # esperar el siguiente cambio de segundo y enviar el valor de ese segundo
        now = time.time()
        wait = (1.0 - (now % 1.0)) - 0.005
        if wait < 0.02:
            wait += 1.0
        time.sleep(wait)
        t_send = time.time()
        nxt = int(t_send) + 1
        epoch = nxt + (int(a.offset_hours * 3600) if a.offset_hours is not None else time.localtime(nxt).tm_gmtoff)
        ser.write(f"T{epoch}\n".encode())
        line = read_until(ser, ("[SYNC]",), 2.0)
        if line and line.startswith("[SYNC] OK"):
            print(f"{line}\nHora enviada: {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(nxt))} (intento {intento})")
            return 0
        print(f"Intento {intento}: {line or 'sin respuesta'}")
    print("No se pudo sincronizar. Verifica que Kiro tenga el parche de serial 'T' y que ningun monitor serie este abierto.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
