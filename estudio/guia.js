// Grabacion guiada, posturas (parada/acostada...), "la tomaron / la dejaron", ojos con inercia y bitacora.
// Usa las variables de kiro_movimiento.html (cfg, el, slider, selAnim, check, save, log, show, k, cards).
const PASOS = [
  { id: 'parada', t: 'Parada (tu punto de partida)', d: 'Sostenla o apóyala de pie, pantalla mirando hacia ti, como la usarías. No la muevas.', s: 5, postura: 'Parada', anim: 'despierto' },
  { id: 'acostada', t: 'Acostada, pantalla al techo', d: 'Déjala plana sobre la mesa con la pantalla hacia arriba. No la toques.', s: 5, postura: 'Acostada', anim: 'curioso' },
  { id: 'bocabajo', t: 'Boca abajo, pantalla a la mesa', d: 'Voltéala con cuidado de no rayar la pantalla (pon un paño).', s: 5, postura: 'Boca abajo', anim: 'triste' },
  { id: 'ladoizq', t: 'De lado izquierdo', d: 'Desde «parada», gírala 90 grados como un volante hacia la izquierda.', s: 5, postura: 'De lado izquierdo', anim: 'guino' },
  { id: 'ladoder', t: 'De lado derecho', d: 'Igual, hacia la derecha.', s: 5, postura: 'De lado derecho', anim: 'guino' },
  { id: 'cabeza', t: 'De cabeza', d: 'De pie pero al revés.', s: 5, postura: 'De cabeza', anim: 'mareado' },
  { id: 'mesa', t: 'Quieta en la mesa (ruido)', d: 'Sobre la mesa, sin tocarla ni teclear.', s: 6 },
  { id: 'mano', t: 'En tu mano, intentando no moverla', d: 'Sostenla en la mano, relajada, sin apoyar el brazo.', s: 6 },
  { id: 'tomar', t: 'Tomarla de la mesa', d: 'Empieza sin tocarla; al segundo 1 tómala y levántala. Graba 3 veces.', s: 5 },
  { id: 'dejar', t: 'Dejarla en la mesa', d: 'Empieza con ella en la mano; al segundo 1 déjala y suéltala. Graba 3 veces.', s: 5 },
  { id: 'lados', t: 'Moverla a los lados', d: 'Parada, muévela despacio a la izquierda y derecha; los últimos segundos más rápido.', s: 8 },
  { id: 'vertical', t: 'Moverla arriba y abajo', d: 'Igual, hacia arriba y abajo.', s: 8 },
  { id: 'acercar', t: 'Acercarla y alejarla', d: 'Parada, hacia tu cara y de regreso.', s: 8 },
  { id: 'caminar', t: 'Caminar con ella (opcional)', d: 'Con cable largo o batería: da unos pasos.', s: 8 },
];
let grabaciones = {}, grab = null;

const promedio = s => [0, 1, 2].map(i => s.reduce((t, v) => t + v[i], 0) / s.length);
function ruido(s) { let lp = s[0], t = 0; for (const a of s) { t += Math.hypot(a[0] - lp[0], a[1] - lp[1], a[2] - lp[2]); lp = lp.map((v, i) => v + (a[i] - v) * .12); } return t / s.length; }
const angulo = (a, b) => Math.acos(Math.max(-1, Math.min(1, (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (Math.hypot(...a) * Math.hypot(...b) || 1)))) * 180 / Math.PI;

function nuevos() {
  cfg.posturas = cfg.posturas || [];
  cfg.vida = Object.assign({ posturas: true, angPostura: 32, tiempoPostura: .9, tomar: true, umbralMano: .014, animTomada: 'feliz', segTomada: 2.2, dejar: true, animDejada: 'curioso', segDejada: 1.8,
    inercia: true, fuerza: 55, peso: 28, rebote: 55, tope: 52, bx: 1, by: 1, sw: false }, cfg.vida);
}
// aplica una grabacion a la configuracion
function aprender(id) {
  const p = PASOS.find(q => q.id === id), r = grabaciones[id]; if (!r || !r.length) return '';
  const s = r[r.length - 1].s;
  if (p.postura) {
    const v = promedio(s).map(n => +n.toFixed(3));
    let q = cfg.posturas.find(q => q.id === id);
    if (!q) { q = { id, nombre: p.postura, on: id !== 'parada', anim: p.anim, seg: 2.5 }; cfg.posturas.push(q); }
    q.v = v;
    if (id === 'parada') { cfg.base = v.slice(); }
    const cerca = cfg.posturas.filter(o => o !== q && angulo(o.v, v) < 30).map(o => o.nombre);
    return `vector ${v.join(', ')}` + (cerca.length ? ` · OJO: se parece a ${cerca.join(', ')}` : '');
  }
  if ((id === 'mesa' || id === 'mano') && grabaciones.mesa && grabaciones.mano) {
    const a = ruido(grabaciones.mesa.at(-1).s), b = ruido(grabaciones.mano.at(-1).s);
    if (b > a * 1.25) { cfg.vida.umbralMano = +Math.sqrt(a * b).toFixed(4); return `mesa ${a.toFixed(4)} · mano ${b.toFixed(4)} · umbral «en la mano» = ${cfg.vida.umbralMano}`; }
    return `mesa ${a.toFixed(4)} y mano ${b.toFixed(4)} son casi iguales: repite la de la mano`;
  }
  return `pico ${Math.max(...s.map(v => Math.abs(Math.hypot(...v) - 1))).toFixed(2)} g · movimiento medio ${ruido(s).toFixed(3)}`;
}

let nivel = 0, quietaT = 0, movT = 0, enMano = false, postura = '', cand = '', candT = 0, ojo = { x: 0, y: 0, vx: 0, vy: 0, lp: null };
function vidaMuestra(a, r, ahora) {
  if (grab && ahora >= grab.desde) {
    grab.s.push(a.map(v => +v.toFixed(3)));
    const falta = Math.ceil(grab.p.s - grab.s.length / 50);
    $('grabEst').textContent = `● GRABANDO «${grab.p.t}» · ${Math.max(0, falta)} s`;
    if (grab.s.length >= grab.p.s * 50) terminar();
  } else if (grab) $('grabEst').textContent = `Prepárate: ${grab.p.d}  Empieza en ${Math.ceil((grab.desde - ahora) / 1000)}…`;
  if (!r.m) return;
  const V = cfg.vida, dt = .02;
  // ojos con inercia: se van hacia donde pesa la inclinacion y se quedan atras al mover
  if (!ojo.lp) ojo.lp = a.slice();
  ojo.lp = ojo.lp.map((v, i) => v + (a[i] - v) * .08);
  const base = cfg.base || [0, 0, 1];
  // ejes de pantalla a partir de los mismos que usa la mirada
  let ax = a[0] - ojo.lp[0], ay = a[1] - ojo.lp[1], gx = ojo.lp[0] - base[0], gy = ojo.lp[1] - base[1];
  if (V.sw) { [ax, ay] = [ay, ax]; [gx, gy] = [gy, gx]; }
  const tx = V.bx * gx * V.peso, ty = V.by * gy * V.peso;
  ojo.vx += ((tx - ojo.x) * V.rebote - ojo.vx * 9 - V.bx * ax * V.fuerza * 22) * dt; ojo.vy += ((ty - ojo.y) * V.rebote - ojo.vy * 9 - V.by * ay * V.fuerza * 22) * dt;
  ojo.x += ojo.vx * dt; ojo.y += ojo.vy * dt;
  for (const e of ['x', 'y']) if (Math.abs(ojo[e]) > V.tope) { ojo[e] = Math.sign(ojo[e]) * V.tope; ojo['v' + e] *= -.35; }
  try { k.contentWindow.eval(V.inercia ? `E.bx=${ojo.x.toFixed(2)};E.by=${ojo.y.toFixed(2)}` : 'E.bx=0;E.by=0'); } catch (e) {}
  // la tomaron / la dejaron
  nivel = nivel * .9 + r.m.pico * .1;
  if (nivel > V.umbralMano) { movT += dt; if (movT > .35) { if (!enMano && quietaT > 2.5 && V.tomar) reaccion('La tomaron', V.animTomada, V.segTomada, 'tomada'); enMano = true; quietaT = 0; } }
  else { movT = 0; quietaT += dt; if (enMano && quietaT > 2) { enMano = false; if (V.dejar) reaccion('La dejaron', V.animDejada, V.segDejada, 'dejada'); } }
  // posturas: la mas parecida a las grabadas
  if (V.posturas && cfg.posturas.length && r.m.energia < .12) {
    const lp = ojo.lp;
    let best = null; for (const q of cfg.posturas) { const g = angulo(lp, q.v); if (g < V.angPostura && (!best || g < best.g)) best = { q, g }; }
    const id = best ? best.q.id : '';
    if (id !== cand) { cand = id; candT = 0; } else candT += dt;
    if (candT > V.tiempoPostura && id && id !== postura) { const primera = !postura; postura = id; if (!primera && best.q.on) reaccion('Postura: ' + best.q.nombre, best.q.anim, best.q.seg, 'pos-' + id); }
  }
  const pe = $('posEst'); if (pe) pe.textContent = `Ahora: ${(cfg.posturas.find(q => q.id === postura) || {}).nombre || 'sin postura reconocida'} · ${enMano ? 'en la mano' : 'quieta'} · nivel ${nivel.toFixed(4)}`;
}
function reaccion(texto, anim, seg, id) {
  if (grab || performance.now() < untilUI) return;
  shown = ''; show(anim); untilUI = performance.now() + seg * 1000; $('est').textContent = texto; log(texto);
}
async function terminar() {
  const g = grab; grab = null; motor.grabando(false);
  (grabaciones[g.p.id] = grabaciones[g.p.id] || []).push({ s: g.s, cuando: new Date().toLocaleString() });
  const res = aprender(g.p.id); save();
  const r = await fetch('/grab', { method: 'POST', body: JSON.stringify({ id: g.p.id, titulo: g.p.t, resumen: res, s: g.s }) }).catch(() => null);
  $('grabEst').textContent = `Listo «${g.p.t}». ${res}${r && r.ok ? '' : ' (NO se pudo guardar en disco)'}`;
  buildGuia(); buildVida(); cargarBitacora();
}
function buildGuia() {
  const s = $('guia'), est = $('grabEst') ? $('grabEst').textContent : 'Empieza por el paso 1.'; s.textContent = '';
  s.append(el('div', { className: 'card' }, el('h3', { textContent: 'Grabación guiada: pulsa Grabar, tienes 4 segundos para ponerte en posición' }), el('p', { id: 'grabEst', textContent: est })));
  PASOS.forEach((p, i) => {
    const n = (grabaciones[p.id] || []).length;
    const b = el('button', { textContent: n ? 'Grabar otra vez' : '● Grabar', className: n ? '' : 'on' });
    b.onclick = () => { if (grab) return; grab = { p, s: [], desde: performance.now() + 4000 }; motor.grabando(true); window.scrollTo(0, 0); $('der').scrollTop = 0; };
    s.append(el('div', { className: 'card' }, el('h3', {}, `${i + 1}. ${p.t}`, el('small', { textContent: n ? `✓ ${n} grabación(es)` : `${p.s} s` })), el('p', { textContent: p.d }), el('div', { className: 'row' }, b)));
  });
}
function buildVida() {
  const s = $('vida'), V = cfg.vida; s.textContent = '';
  const caja = (t, ...x) => el('div', { className: 'card' }, el('h3', { textContent: t }), ...x);
  const an = (t, o, key) => el('div', { className: 'row' }, el('label', { textContent: t }), selAnim(o, key));
  s.append(caja('Ojos que se van al borde', check(V, 'inercia', 'Activado'), slider('Fuerza al mover', V, 'fuerza', 0, 200, 1), slider('Peso de la inclinación', V, 'peso', 0, 90, 1), slider('Rapidez de regreso', V, 'rebote', 10, 150, 1), slider('Hasta dónde llegan', V, 'tope', 10, 75, 1),
    el('div', { className: 'row' }, ...[['bx', 'Invertir horizontal'], ['by', 'Invertir vertical']].map(([key, t]) => { const c = el('input', { type: 'checkbox', checked: V[key] < 0 }); c.onchange = () => { V[key] = c.checked ? -1 : 1; save(); }; return el('label', {}, c, ' ' + t); }), check(V, 'sw', 'Intercambiar ejes'))),
    caja('Cuando la toman o la dejan', el('p', { id: 'posEst' }), check(V, 'tomar', 'Reaccionar al tomarla'), an('Animación', V, 'animTomada'), slider('Duración (s)', V, 'segTomada', .5, 8, .1), check(V, 'dejar', 'Reaccionar al dejarla'), an('Animación', V, 'animDejada'), slider('Duración (s)', V, 'segDejada', .5, 8, .1), slider('Nivel que cuenta como «en la mano»', V, 'umbralMano', .003, .08, .001)),
    caja('Posturas', check(V, 'posturas', 'Activado'), slider('Margen de ángulo (grados)', V, 'angPostura', 10, 60, 1), slider('Tiempo para confirmarla (s)', V, 'tiempoPostura', .2, 4, .1), el('p', {}, el('small', { textContent: cfg.posturas.length ? 'Reconocidas a partir de tus grabaciones:' : 'Graba los pasos 1 a 6 en «Grabación guiada» para que aparezcan aquí.' }))),
    ...cfg.posturas.map(q => caja(q.nombre, check(q, 'on', 'Reaccionar al ponerla así'), an('Animación', q, 'anim'), slider('Duración (s)', q, 'seg', .5, 8, .1))));
}
async function cargarBitacora() {
  const t = await fetch('/bitacora_movimiento.md').then(r => r.ok ? r.text() : 'Sin bitácora todavía.').catch(() => 'No se pudo leer.');
  const s = $('bita'); s.textContent = '';
  const nota = el('input', { type: 'text', placeholder: 'escribe una observación (qué salió bien o mal)', style: 'flex:1' });
  const b = el('button', { textContent: 'Anotar' });
  b.onclick = async () => { if (!nota.value.trim()) return; await fetch('/nota', { method: 'POST', body: JSON.stringify({ texto: nota.value }) }); cargarBitacora(); };
  s.append(el('div', { className: 'card' }, el('div', { className: 'row' }, nota, b)), el('div', { className: 'card' }, el('pre', { textContent: t, style: 'white-space:pre-wrap;font:13px system-ui;margin:0' })));
}
async function iniciarGuia() {
  nuevos();
  grabaciones = await fetch('/grab').then(r => r.ok ? r.json() : {}).catch(() => ({}));
  buildGuia(); buildVida(); cargarBitacora();
}
