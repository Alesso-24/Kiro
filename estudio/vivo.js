// Modo vivo: cadenas de animaciones, cambios de humor por insistencia, vida propia en reposo, rebotes y parpadeos.
// Respeta la animacion que se eligio para cada reaccion (es el primer paso de la cadena).
let cola = [], recientes = {}, proxEsp = 0, mirX = 0, mirY = 0, proxMir = 0, ultPar = 0, ultReb = 0;
const azar = a => a[Math.random() * a.length | 0], entre = (a, b) => a + Math.random() * (b - a);
function vivoCfg() { cfg.vivo = Object.assign({ on: true, cadenas: true, humor: true, espontaneo: true, cada: 9, miradas: true, rebote: .6 }, cfg.vivo); return cfg.vivo; }
const motorOjos = js => { try { k.contentWindow.eval(js); } catch (e) {} };
const empuja = d => motorOjos(`S.popv=Math.max(-12,Math.min(12,S.popv+(${d.toFixed(1)})))`);
function rebote(f) { const V = vivoCfg(); if (!V.rebote) return; empuja(-5 * f * V.rebote); setTimeout(() => empuja(7 * f * V.rebote), 90); }
function parpadeo() { if (performance.now() - ultPar < 700) return; ultPar = performance.now(); motorOjos('blink()'); }
function cuantas(id, seg) { const t = performance.now(); recientes[id] = (recientes[id] || []).filter(q => t - q < seg * 1000); recientes[id].push(t); return recientes[id].length; }
function cadena(id, anim, ms) {
  const V = vivoCfg(), p = [[anim, ms]];
  if (!V.cadenas) return p;
  const n = V.humor ? cuantas(id, 18) : 1;
  switch (id) {
    case 'golpe': if (n >= 4) return [['enojado', 2200], ['orgulloso', 1200]]; if (n === 3) return [['ansioso', 1500], ['curioso', 1100]];
      return [[anim, Math.min(ms, 1100)], [azar(['curioso', 'curioso', 'guino', 'feliz']), 1100]];
    case 'agitar': if (n >= 4) return [['enojado', 2600], ['triste', 2200]];
      return [[anim, ms], [azar(['ansioso', 'triste', 'curioso']), 1300]];
    case 'fuerte': return [[anim, ms], ['triste', 1900], ['curioso', 1000]];
    case 'mecer': return n >= 3 ? [['amor', 3000], ['dormido-tenue', 2500]] : [[anim, ms], ['amor', 1800]];
    case 'caida': return [['sorprendido', 500], [anim, ms], ['mareado', 1500], ['triste', 1200]];
    case 'cabeza': return [['sorprendido', 600], [anim, Math.max(ms, 1800)], ['ansioso', 1200]];
    case 'despertar': return [['bostezo', 2200], ['sorprendido', 700], ['feliz', 1500]];
    case 'tomada': return [['sorprendido', 650], [anim, ms], ['curioso', 1400]];
    case 'dejada': return [[anim, ms], [azar(['guino', 'curioso', 'orgulloso']), 1200]];
    default: return [[anim, ms], [azar(['curioso', 'despierto']), 900]];
  }
}
function paso() { const [anim, ms] = cola.shift(); shown = ''; show(anim); untilUI = performance.now() + ms; rebote(.5); }
// una reaccion detectada (e: id, anim, ms, prio)
function vivoEvento(e) {
  const V = vivoCfg();
  if (!V.on) { cola = []; shown = ''; show(e.anim); untilUI = performance.now() + e.ms; return; }
  cola = cadena(e.id, e.anim, e.ms); paso();
  rebote(e.id === 'golpe' || e.id === 'fuerte' ? 1.6 : 1); parpadeo();
  proxEsp = performance.now() + e.ms + entre(5000, 9000);
}
// cada muestra: avanza cadenas, miradas y vida propia. Devuelve true si el modo vivo ocupa la animacion.
function vivoTick(r, ahora) {
  const V = vivoCfg(); if (!V.on) { mirX = mirY = 0; return false; }
  if (ahora > untilUI && cola.length) paso();
  const quieta = r.quieta || 0, dormida = quieta > cfg.general.bostezoS;
  if (V.miradas && quieta > 1.2 && !dormida) { if (ahora > proxMir) { const centro = Math.random() < .35; mirX = centro ? 0 : entre(-.75, .75); mirY = centro ? 0 : entre(-.45, .45); proxMir = ahora + entre(700, 3200); if (Math.random() < .3) parpadeo(); } }
  else { mirX *= .9; mirY *= .9; }
  // moverla hace que los ojos "se sacudan" y a veces parpadeen
  if (r.m.pico > .16 && ahora - ultReb > 260) { ultReb = ahora; rebote(Math.min(1.2, r.m.pico * 1.6)); if (r.m.pico > .45) parpadeo(); }
  if (V.espontaneo && !dormida && quieta > 3 && ahora > untilUI && !cola.length) {
    if (!proxEsp) proxEsp = ahora + V.cada * 1000;
    if (ahora > proxEsp) {
      cola = azar([[['curioso', 2200]], [['feliz', 1600]], [['guino', 1400]], [['orgulloso', 1700]], [['curioso', 1300], ['feliz', 1200]], [['bostezo', 2600]], [['sorprendido', 700], ['curioso', 1500]], [['amor', 1600]]]).map(x => x.slice());
      paso(); proxEsp = ahora + V.cada * 1000 * entre(.6, 1.6);
    }
  }
  return ahora <= untilUI;
}
function buildVivo() {
  const V = vivoCfg(), s = $('vida');
  s.prepend(el('div', { className: 'card' }, el('h3', {}, check(V, 'on', ''), 'Modo vivo'),
    el('div', { className: 'row' }, check(V, 'cadenas', 'Reacciones encadenadas'), check(V, 'humor', 'Cambia de humor si insistes'), check(V, 'espontaneo', 'Hace cosas sola'), check(V, 'miradas', 'Mira alrededor')),
    slider('Cada cuánto hace algo sola (s)', V, 'cada', 3, 40, 1), slider('Rebote de los ojos', V, 'rebote', 0, 2.5, .1)));
}
