"""Ojos de Kiro en la PC que reaccionan al movimiento de la placa.
Lee "A x y z" del sketch firmware/Kiro_Acel_Stream, sirve la carpeta estudio/ y reenvia los datos a la pagina.
Uso: python herramientas/serial/ojos_movimiento.py   (opcion --sin-navegador)"""
import functools, http.server, json, os, pathlib, re, subprocess, sys, threading, time, webbrowser
import serial
from serial.tools import list_ports

PUERTO_WEB = 8765
ESTUDIO = pathlib.Path(__file__).resolve().parents[2] / 'estudio'
AJUSTES = ESTUDIO / 'mov_ajustes.json'   # umbrales, animaciones y gestos grabados
ultimo = {'n': 0, 'linea': 'E buscando la placa'}
cond = threading.Condition()

GRABS = ESTUDIO / 'grabaciones'
BITACORA = ESTUDIO / 'bitacora_movimiento.md'

def anotar(texto):
    with BITACORA.open('a', encoding='utf-8') as f:
        print(f"- {time.strftime('%H:%M')} {' '.join(texto.split())}", file=f)

ALERTAS = ESTUDIO / 'alertas.log'
_ultima = {}

def alerta(texto):
    with ALERTAS.open('a', encoding='utf-8') as f:
        print(time.strftime('%Y-%m-%d %H:%M:%S'), texto, file=f)
    print()
    print('***', texto, '***', flush=True)
    clave = texto[:30]
    if time.time() - _ultima.get(clave, 0) < 60:
        return
    _ultima[clave] = time.time()
    def ventana():
        try:
            import ctypes, winsound
            for _ in range(3):
                winsound.Beep(1200, 250)
            ctypes.windll.user32.MessageBoxW(0, texto, 'ALERTA Kiro', 0x30 | 0x40000)
        except Exception:
            pass
    threading.Thread(target=ventana, daemon=True).start()

def publicar(linea):
    with cond:
        ultimo['n'] += 1
        ultimo['linea'] = linea
        cond.notify_all()

def lector():
    hubo = False
    while True:
        puertos = [p.device for p in list_ports.comports() if p.vid in (0x2886, 0x2E8A)]
        if not puertos:
            if hubo:
                alerta('Se perdio la placa por USB'); hubo = False
            publicar('E no encuentro la placa por USB'); time.sleep(1); continue
        try:
            with serial.Serial(puertos[0], 115200, timeout=1, write_timeout=1) as s:
                s.dtr = True
                hubo = True
                visto = time.time()
                while True:
                    l = s.readline().decode(errors='ignore').strip()
                    if l:
                        visto = time.time()
                    elif time.time() - visto > 8:
                        alerta('La placa dejo de enviar datos (colgada o desconectada)'); visto = time.time() + 52
                    if l.startswith('ALERTA'):
                        alerta(l)
                    elif l.startswith(('SALUD', '[BOOT]', '[SLEEP]')):
                        print(time.strftime('%H:%M:%S'), l, flush=True)
                    if l.startswith(('A ', 'E ')):
                        publicar(l)
                    elif not l:
                        if puertos[0] not in [p.device for p in list_ports.comports()]:
                            break
                        publicar('E la placa no envia datos (cargar Kiro_Acel_Stream)')
        except (serial.SerialException, OSError):
            publicar('E puerto ocupado o desconectado: cierra monitores serie'); time.sleep(1)

class Web(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0))
        # solo la propia pagina puede escribir los ajustes
        origen = self.headers.get('Origin', '')
        if self.path not in ('/config', '/grab', '/nota') or not 0 < n < 2_000_000 or origen != f'http://127.0.0.1:{PUERTO_WEB}':
            self.send_error(403); return
        try:
            datos = json.loads(self.rfile.read(n))
        except ValueError:
            self.send_error(400); return
        if self.path == '/config':
            AJUSTES.write_text(json.dumps(datos, ensure_ascii=False), encoding='utf-8')
        elif self.path == '/grab':
            ident = str(datos.get('id', ''))
            if not re.fullmatch(r'[a-z]{2,20}', ident):
                self.send_error(400); return
            GRABS.mkdir(exist_ok=True)
            f = GRABS / f'{ident}.json'
            lista = json.loads(f.read_text(encoding='utf-8')) if f.exists() else []
            lista.append({'cuando': time.strftime('%Y-%m-%d %H:%M:%S'), 's': datos.get('s', [])})
            f.write_text(json.dumps(lista), encoding='utf-8')
            anotar(f"grabado «{datos.get('titulo', ident)}»: {datos.get('resumen', '')}")
        else:
            anotar('nota: ' + str(datos.get('texto', ''))[:500])
        self.send_response(204)
        self.end_headers()

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()

    def do_GET(self):
        if self.path == '/grab':
            todo = {f.stem: json.loads(f.read_text(encoding='utf-8')) for f in GRABS.glob('*.json')} if GRABS.exists() else {}
            cuerpo = json.dumps(todo).encode()
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(cuerpo)))
            self.end_headers()
            self.wfile.write(cuerpo); return
        if self.path == '/config':
            if not AJUSTES.exists():
                self.send_error(404); return
            cuerpo = AJUSTES.read_bytes()
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(cuerpo)))
            self.end_headers()
            self.wfile.write(cuerpo); return
        if self.path != '/imu':
            return super().do_GET()
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.end_headers()
        visto = -1
        try:
            while True:
                with cond:
                    cond.wait_for(lambda: ultimo['n'] != visto, timeout=2)
                    visto, linea = ultimo['n'], ultimo['linea']
                self.wfile.write(f'data: {linea}\n\n'.encode())
                self.wfile.flush()
        except OSError:
            pass

def abrir(url):
    for base in (os.environ.get('PROGRAMFILES'), os.environ.get('PROGRAMFILES(X86)'), os.environ.get('LOCALAPPDATA')):
        exe = pathlib.Path(base or '') / 'Google/Chrome/Application/chrome.exe'
        if exe.exists():
            subprocess.Popen([str(exe), '--new-window', url]); return
    webbrowser.open(url)

if __name__ == '__main__':
    http.server.ThreadingHTTPServer.daemon_threads = True
    srv = http.server.ThreadingHTTPServer(('127.0.0.1', PUERTO_WEB), functools.partial(Web, directory=str(ESTUDIO)))
    threading.Thread(target=lector, daemon=True).start()
    url = f'http://127.0.0.1:{PUERTO_WEB}/kiro_movimiento.html'
    print('Ojos en', url, '\nCierra esta ventana (o Ctrl+C) para salir.')
    if '--sin-navegador' not in sys.argv:
        abrir(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
