"""Genera el programa portatil de Kiro: un solo HTML (Chrome/Edge, sin instalar nada) que lee la XIAO por Web Serial
y trae un modo demo con el raton. Salida: carpeta y zip en Descargas."""
import json, pathlib, shutil, zipfile

R = pathlib.Path(__file__).resolve().parents[1]
E = R / 'estudio'
leer = lambda n: (E / n).read_text(encoding='utf-8')
lit = lambda o: json.dumps(o, ensure_ascii=False).replace('</', '<\\/')

aj = json.loads(leer('mov_ajustes.json'))
aj['base'] = None
aj['gestos']['fuerte']['umbral'] = 1.2
aj['gestos']['mecer']['umbral'] = .22
aj.pop('posturas', None)

puente = """<script>
const EMBED=__EMBED__, AJUSTES=__AJ__, BITA=__BITA__;
// --- sustituye al servidor: ajustes, grabaciones y bitacora quedan en este navegador
const guarda=(k,v)=>{try{localStorage.setItem(k,v)}catch(e){}}, saca=k=>{try{return localStorage.getItem(k)}catch(e){return null}};
window.fetch=(u,o)=>{const ok=t=>Promise.resolve(new Response(t,{status:200}));
  if(o&&o.method==='POST'){if(u==='/config')guarda('kp-config',o.body);else if(u==='/grab'){const d=JSON.parse(o.body),g=JSON.parse(saca('kp-grab')||'{}');(g[d.id]=g[d.id]||[]).push({s:d.s});guarda('kp-grab',JSON.stringify(g))}else guarda('kp-bita',(saca('kp-bita')||'')+'\\n- '+JSON.parse(o.body).texto);return ok('')}
  if(u==='/config')return ok(saca('kp-config')||JSON.stringify(AJUSTES));
  if(u==='/grab')return ok(saca('kp-grab')||'{}');
  return ok(BITA+(saca('kp-bita')||''))};
let fuente=null;
window.EventSource=class{set onmessage(f){fuente=f}};
const envia=t=>fuente&&fuente({data:t});
</script>"""

serie = """<div id="xiao"><button id="bCon" class="on">Conectar XIAO</button> <button id="bDemo">Modo demo (ratón)</button> <button id="bPant" hidden>Pantalla de la placa: encender / apagar</button><div id="botones"><button id="vSig">● Azul: siguiente emoción</button> <button id="vBat">Azul largo: batería</button> <button id="vAmor">Verde: amor</button> <button id="vNueva">Criatura nueva</button></div><div id="xEst">sin conectar</div></div>
<style>#xiao{position:fixed;left:10px;top:8px;z-index:9;max-width:41%}#botones{margin-top:6px}#xiao button{padding:4px 8px;font-size:12px}#vSig{border-color:#5b8cff}#xEst{margin-top:6px;font-size:12px;color:#ffe14d;text-shadow:0 0 4px #000}</style>
<script>
k.srcdoc=EMBED;
const x$=id=>document.getElementById(id);let puerto=null,vivo=false,demo=false;
const estado=t=>x$('xEst').textContent=t;
function linea(l){
  if(l.startsWith('A ')){if(demo)return;const p=l.split(' ').slice(1).map(Number);if(p.length===3&&p.every(isFinite))envia(`A ${-p[1]} ${p[0]} ${p[2]}`)}   // ejes de la placa -> ejes de pantalla
  else if(l.startsWith('SALUD')){const on=l.includes('pantalla=1');x$('bPant').hidden=false;estado('XIAO conectada · pantalla de la placa '+(on?'encendida':'apagada (solo navegador)'))}
  else if(l.startsWith('ALERTA')){estado(l);if(window.log)log(l)}
}
async function abrir(p){
  if(vivo)return;vivo=true;
  try{await p.open({baudRate:115200});await p.setSignals({dataTerminalReady:true,requestToSend:true});puerto=p;demo=false;estado('XIAO conectada');
    const rd=p.readable.getReader(),dec=new TextDecoder();let buf='';
    try{for(;;){const{value,done}=await rd.read();if(done)break;buf+=dec.decode(value,{stream:true});const ls=buf.split('\\n');buf=ls.pop();ls.forEach(s=>linea(s.trim()))}}finally{rd.releaseLock()}
  }catch(e){estado('Puerto: '+e.message)}
  try{await p.close()}catch(e){}
  puerto=null;vivo=false;x$('bPant').hidden=true;estado('XIAO desconectada · se reconecta sola al volver');
}
x$('bCon').onclick=async()=>{if(!navigator.serial)return estado('Abre este archivo con Google Chrome o Microsoft Edge');
  try{abrir(await navigator.serial.requestPort({filters:[{usbVendorId:0x2886},{usbVendorId:0x2e8a}]}))}catch(e){estado('No elegiste la XIAO')}};
if(navigator.serial)setInterval(async()=>{if(!vivo){const p=await navigator.serial.getPorts();if(p.length)abrir(p[p.length-1])}},2000);
// --- botones virtuales: mueven los ojos del navegador y mandan lo mismo a la placa
const manda=async c=>{if(!puerto)return;try{const w=puerto.writable.getWriter();await w.write(new TextEncoder().encode(c));w.releaseLock()}catch(e){}};
const haz=(anim,seg,texto)=>{cola=[];shown='';show(anim);untilUI=performance.now()+seg*1000;document.getElementById('est').textContent=texto};
const ORDEN=['curioso','feliz','amor','sorprendido','orgulloso','hype','cara-llena','pantalla','enojado','triste','ansioso','frio','mareado','bostezo','bateria-baja','guino','electrico'];let iSig=0;
x$('vSig').onclick=()=>{const a=ORDEN[iSig++%ORDEN.length];haz(a,3.4,'botón azul → '+a);manda(' ')};
x$('vBat').onclick=()=>{haz('ver-bateria',4,'ver batería');manda('v')};
x$('vAmor').onclick=()=>haz('amor',4,'botón verde → amor');
x$('vNueva').onclick=()=>{say({t:'new'});haz('despierto',2,'criatura nueva');manda('n')};
x$('bPant').onclick=async()=>{if(!puerto)return;const w=puerto.writable.getWriter();await w.write(new TextEncoder().encode('P'));w.releaseLock();estado('Orden enviada a la pantalla de la placa…')};
// --- modo demo: el raton hace de placa
let mx=0,vx=0,ux=0,golpe=0,sac=0;
addEventListener('mousemove',e=>{mx=(e.clientX/innerWidth-.5)*1.7});
addEventListener('keydown',e=>{if(e.key==='g')golpe=1;if(e.key==='s')sac=60});
x$('bDemo').onclick=()=>{demo=!demo;x$('bDemo').classList.toggle('on',demo);estado(demo?'DEMO: mueve el ratón para inclinar · rápido para agitar · G golpe · S sacudida':'demo apagada')};
let tt=0;setInterval(()=>{if(!demo)return;tt+=.02;const t=Math.max(-.95,Math.min(.95,mx)),v=(t-ux)/.02;const a=(v-vx)*.012;vx=v;ux=t;let x=t+Math.max(-1.5,Math.min(1.5,a)),y=Math.sqrt(1-t*t),z=0;
  if(golpe){x+=.9;y+=.4;if(++golpe>3)golpe=0}if(sac){sac--;x+=1.3*Math.sin(tt*26);y+=.6*Math.cos(tt*21)}envia(`A ${x} ${y} ${z}`)},20);
if(location.hash==='#demo')setTimeout(()=>x$('bDemo').click(),800);
</script>"""

h = leer('kiro_movimiento.html')
puente = puente.replace('__EMBED__', lit(leer('kiro_embed.html'))).replace('__AJ__', lit(aj)).replace('__BITA__', lit(leer('bitacora_movimiento.md')))
assert '<iframe id="k" src="kiro_embed.html"></iframe>' in h
h = h.replace('<iframe id="k" src="kiro_embed.html"></iframe>', '<iframe id="k"></iframe>')
primero = '<script src="movimiento.js"></script>'
assert primero in h
h = h.replace(primero, puente + '\n' + primero)
for n in ('movimiento.js', 'guia.js', 'vivo.js'):
    tag = f'<script src="{n}"></script>'
    assert tag in h, n
    h = h.replace(tag, '<script>\n' + leer(n).replace('</script', '<\\/script') + '\n</script>')
h = h.replace('<title>', '<meta name="viewport" content="width=device-width"><title>', 1) + '\n' + serie
h = h.replace('#izq{display:flex;', '#izq{padding-top:112px;display:flex;')

bat = """@echo off
cd /d "%~dp0"
set P=%~dp0Kiro_Portatil.html
if exist "%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe" (start "" "%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe" --new-window "%P%" & exit)
if exist "%ProgramFiles(x86)%\\Google\\Chrome\\Application\\chrome.exe" (start "" "%ProgramFiles(x86)%\\Google\\Chrome\\Application\\chrome.exe" --new-window "%P%" & exit)
start "" msedge --new-window "%P%"
"""
txt = """KIRO PORTATIL
=============
No instala nada. Necesita Google Chrome o Microsoft Edge.

1. Descomprime el ZIP (clic derecho > Extraer todo).
2. Doble clic en "Abrir Kiro.bat"  (en Mac: abre Kiro_Portatil.html con Chrome).
3. Conecta la XIAO por USB y pulsa "Conectar XIAO"; elige el puerto y acepta (solo la primera vez).
4. Deja la placa quieta 1 segundo (toma esa posicion como normal) y muevela.

Arriba a la izquierda estan los botones virtuales (azul, bateria, amor, criatura nueva).

Sin placa: pulsa "Modo demo (raton)". Mueve el raton para inclinar, rapido para agitar, G = golpe, S = sacudida.

La pantalla de la placa esta APAGADA por seguridad (soldadura inestable) y todo funciona en el navegador.
El boton "Pantalla de la placa" la enciende o la apaga. Si se ve mal, apagala. Si la placa se desconecta, vuelve a conectar el USB.
Cierra otros programas que usen el puerto (Arduino, el visor de Python).
"""
desc = pathlib.Path.home() / 'Downloads'
d = desc / 'Kiro_Portatil'
d.mkdir(exist_ok=True)
(d / 'Kiro_Portatil.html').write_text(h, encoding='utf-8')
(d / 'Abrir Kiro.bat').write_text(bat, encoding='ascii', newline='\r\n')
(d / 'LEEME.txt').write_text(txt, encoding='utf-8', newline='\r\n')
with zipfile.ZipFile(desc / 'Kiro_Portatil.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    for f in d.iterdir():
        z.write(f, 'Kiro_Portatil/' + f.name)
print('ok', d, (desc / 'Kiro_Portatil.zip').stat().st_size)
