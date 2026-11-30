#!/usr/bin/env python
"""Recupera y prueba la placa Kiro sin intervencion (pensado para dejarlo corriendo en segundo plano).

1. Espera a que la placa responda por USB (alguien pulso RESET / reconecto) o aparezca en modo BOOTSEL.
2. La reflashea con el firmware de Kiro_Eyes (arduino-cli compile --upload).
3. Comprueba que corre (60 fps) y que la criatura se conserva.
4. Sincroniza la hora por USB (sync_hora.py).
5. Prueba el reposo profundo real (N30) y mide si el reloj sigue contando; si falla, el watchdog debe rescatar la placa
   y el firmware marca el reposo como roto (no se cuelga).
Todo se anota en docs/ingenieria/06-prueba-nocturna.log.txt.
Uso:  python recuperar_y_probar.py [--horas 16]
"""
import argparse, datetime, glob, os, re, shutil, subprocess, sys, time

try:
    import serial
except ImportError:
    sys.exit('Falta pyserial')

ROOT = r'C:\Users\jordi\OneDrive\Escritorio\Kiro'
LOG = ROOT + r'\docs\ingenieria\06-prueba-nocturna.log.txt'
SYNC = ROOT + r'\herramientas\serial\sync_hora.py'
SKETCH = ROOT + r'\firmware\Kiro_Eyes'
UF2 = ROOT + r'\respaldos\v39_ciclos_sueno_wip\Kiro_Eyes.ino.uf2'
FQBN = 'rp2040:rp2040:seeed_xiao_rp2350:freq=250,opt=Optimize2'
PORT = 'COM6'


def log(msg):
    line = '%s  %s' % (datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S'), msg)
    print(line, flush=True)
    with open(LOG, 'a', encoding='utf-8') as f:
        f.write(line + '\n')


def openport(timeout=0.4):
    try:
        return serial.Serial(PORT, 115200, timeout=timeout)
    except Exception:
        return None


def responsive():
    s = openport()
    if not s:
        return False
    try:
        time.sleep(1.2)
        s.reset_input_buffer()
        s.write(b'T?\n')
        t = time.time(); buf = ''
        while time.time() - t < 3:
            buf += s.read(400).decode(errors='replace')
            if '[CLK]' in buf or '[PERF]' in buf:
                return True
        return False
    finally:
        try: s.close()
        except Exception: pass


def bootsel_drive():
    for d in 'DEFGHIJKLMNOPQRSTUVWXYZ':
        p = d + ':\\INFO_UF2.TXT'
        if os.path.exists(p):
            try:
                if 'RP2350' in open(p, errors='replace').read() or 'RP2' in open(p, errors='replace').read():
                    return d + ':\\'
            except Exception:
                pass
    return None


def read_lines(s, secs):
    t = time.time(); buf = ''
    while time.time() - t < secs:
        buf += s.read(800).decode(errors='replace')
    return buf.splitlines()


def local_epoch():
    off = -time.timezone if time.localtime().tm_isdst == 0 else -time.altzone
    return time.time() + off


def ask(s, cmd, prefix, wait=0.7):
    s.reset_input_buffer(); s.write(cmd); time.sleep(wait)
    out = s.read(4000).decode(errors='replace').splitlines()
    got = [l for l in out if l.startswith(prefix)]
    return got[-1] if got else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--horas', type=float, default=16)
    a = ap.parse_args()
    deadline = time.time() + a.horas * 3600
    log('=== recuperar_y_probar: inicio (espera hasta %.0f h) ===' % a.horas)
    # 1) esperar a que la placa responda o aparezca en BOOTSEL
    n = 0
    while time.time() < deadline:
        d = bootsel_drive()
        if d:
            log('placa en modo BOOTSEL (%s): copio el UF2 de respaldo' % d)
            if os.path.exists(UF2):
                shutil.copy(UF2, d + 'Kiro_Eyes.uf2'); time.sleep(8)
            else:
                log('no hay UF2 de respaldo en %s' % UF2)
        if responsive():
            log('la placa RESPONDE por USB')
            break
        n += 1
        if n % 60 == 1:
            log('esperando a que la placa responda (reconectar USB o pulsar RESET)...')
        time.sleep(5)
    else:
        log('TIEMPO AGOTADO: la placa nunca respondio. Hace falta pulsar RESET (o BOOT + reconectar).')
        return 2
    # 2) reflashear
    ok = False
    for intento in range(3):
        log('reflasheando Kiro_Eyes (intento %d)...' % (intento + 1))
        r = subprocess.run(['arduino-cli', 'compile', '--fqbn', FQBN, '--upload', '-p', PORT, SKETCH], capture_output=True, text=True, timeout=600)
        tail = (r.stdout + r.stderr).strip().splitlines()[-2:]
        log('arduino-cli rc=%d  %s' % (r.returncode, ' | '.join(tail)))
        if r.returncode == 0:
            ok = True; break
        time.sleep(10)
    if not ok:
        log('FALLO el reflasheo; abandono (la placa sigue con el firmware anterior)')
        return 3
    # 3) arranque
    time.sleep(6)
    s = None
    for _ in range(40):
        s = openport()
        if s: break
        time.sleep(1)
    if not s:
        log('la placa no volvio a abrir el puerto tras flashear'); return 4
    lines = read_lines(s, 5)
    perf = [l for l in lines if l.startswith('[PERF]')]
    log('arranque: %s' % (perf[-1] if perf else 'SIN [PERF]'))
    sid = ask(s, b'?', '[ID]')
    log('criatura: %s (antes de la caida era 549)' % sid)
    try: s.close()
    except Exception: pass
    # 4) hora
    r = subprocess.run([sys.executable, SYNC], capture_output=True, text=True, timeout=120)
    log('sync_hora: %s' % ' | '.join((r.stdout + r.stderr).strip().splitlines()[-2:]))
    # 5) prueba de reposo real
    for sec in (30, 90):
        s = openport()
        if not s:
            log('no abre el puerto antes de N%d' % sec); return 5
        time.sleep(0.6)
        before_clk = ask(s, b'T?\n', '[CLK]'); before_circ = ask(s, b'Q', '[CIRC]')
        log('antes N%d: %s' % (sec, before_clk)); log('antes N%d: %s' % (sec, before_circ))
        pc0 = local_epoch()
        s.write(('N%d\n' % sec).encode()); time.sleep(1.5)
        try: s.close()
        except Exception: pass
        t_send = time.time(); back = None
        time.sleep(3)
        while time.time() - t_send < sec + 60:
            p = openport()
            if p:
                time.sleep(1.5)
                try:
                    p.write(b'T?\n'); time.sleep(0.6)
                    txt = p.read(3000).decode(errors='replace')
                    if '[CLK]' in txt or '[WAKE]' in txt or '[SLEEP]' in txt:
                        back = (time.time() - t_send, txt, p); break
                except Exception:
                    pass
                try: p.close()
                except Exception: pass
            time.sleep(0.5)
        if not back:
            log('N%d: la placa NO volvio en %d s (hay que pulsar RESET). El reposo profundo sigue fallando.' % (sec, sec + 60))
            return 6
        dt, txt, p = back
        log('N%d: volvio a los %.1f s de la orden' % (sec, dt))
        for l in txt.splitlines():
            if l.startswith('[WAKE]') or l.startswith('[SLEEP]') or l.startswith('[CLK]') or l.startswith('[BOOT]'):
                log('   ' + l)
        more = read_lines(p, 4)
        for l in more:
            if l.startswith('[WAKE]') or l.startswith('[SLEEP]') or l.startswith('[BOOT]'):
                log('   ' + l)
        clk = ask(p, b'T?\n', '[CLK]'); circ = ask(p, b'Q', '[CIRC]'); sid = ask(p, b'?', '[ID]')
        log('despues N%d: %s' % (sec, clk)); log('despues N%d: %s' % (sec, circ)); log('despues N%d: %s' % (sec, sid))
        m = re.search(r'epoch=(\d+)', clk or '')
        if m:
            err = int(m.group(1)) - local_epoch()
            log('N%d: error de hora tras el reposo = %+.1f s respecto a la PC (hora local PC %.0f)' % (sec, err, local_epoch()))
        try: p.close()
        except Exception: pass
        if any('[SLEEP] el reposo profundo FALLO' in l for l in txt.splitlines() + more):
            log('El reposo profundo FALLO pero el watchdog rescato la placa: queda desactivado (no se cuelga).')
            break
        time.sleep(3)
    log('=== recuperar_y_probar: fin ===')
    return 0


if __name__ == '__main__':
    sys.exit(main())
