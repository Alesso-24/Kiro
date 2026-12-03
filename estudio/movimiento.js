// Motor de deteccion de movimiento de Kiro (sin DOM: lo usan la pagina y las pruebas con node).
// Entrada: muestras [x,y,z] en g a 50 Hz. Salida: eventos {id, anim, ms, prio, nombre} y medidas en vivo.
(function (root) {
  const HZ = 50;
  const BASE = [
    { id: 'golpe', nombre: 'Golpecito', medida: 'pico', min: .15, max: 2, umbral: .45, extraN: 'quietud previa (menor = más estricto)', extra: .1, emin: .03, emax: .4, anim: 'sorprendido', seg: 1.8, prio: 2 },
    { id: 'agitar', nombre: 'Agitar', medida: 'energia', min: .08, max: 1.5, umbral: .32, anim: 'mareado', seg: 2.8, prio: 3 },
    { id: 'fuerte', nombre: 'Sacudida fuerte', medida: 'energia', min: .3, max: 2.5, umbral: .85, anim: 'enojado', seg: 3.5, prio: 4 },
    { id: 'mecer', nombre: 'Mecer de lado a lado', medida: 'incl', min: .08, max: .9, umbral: .22, extraN: 'vaivenes en 3.5 s', extra: 4, emin: 2, emax: 10, estep: 1, anim: 'feliz', seg: 2.5, prio: 2 },
    { id: 'cabeza', nombre: 'De cabeza', medida: 'giro', min: 40, max: 175, umbral: 125, extraN: 'segundos sostenida', extra: .7, emin: .1, emax: 3, anim: 'triste', seg: 1, prio: 3 },
    { id: 'caida', nombre: 'Caída libre', medida: 'ligereza', min: .2, max: .95, umbral: .65, anim: 'ansioso', seg: 2.5, prio: 5 },
    { id: 'izq', nombre: 'Inclinar a la izquierda', medida: 'ladoI', min: .15, max: .95, umbral: .5, extraN: 'segundos sostenida', extra: .8, emin: .1, emax: 3, anim: 'curioso', seg: 1, prio: 1, off: true },
    { id: 'der', nombre: 'Inclinar a la derecha', medida: 'ladoD', min: .15, max: .95, umbral: .5, extraN: 'segundos sostenida', extra: .8, emin: .1, emax: 3, anim: 'guino', seg: 1, prio: 1, off: true },
    { id: 'frente', nombre: 'Inclinar hacia delante', medida: 'ladoF', min: .15, max: .95, umbral: .5, extraN: 'segundos sostenida', extra: .8, emin: .1, emax: 3, anim: 'orgulloso', seg: 1, prio: 1, off: true },
    { id: 'atras', nombre: 'Inclinar hacia atrás', medida: 'ladoA', min: .15, max: .95, umbral: .5, extraN: 'segundos sostenida', extra: .8, emin: .1, emax: 3, anim: 'amor', seg: 1, prio: 1, off: true },
  ];
  function defaults() {
    const g = {};
    for (const b of BASE) g[b.id] = { on: !b.off, umbral: b.umbral, extra: b.extra, anim: b.anim, seg: b.seg, prio: b.prio, espera: .5 };
    return {
      gestos: g, propios: [],
      general: { mirada: 1.8, ix: 1, iy: 1, sw: false, suavizado: .12, mover: .06, reposo: 'despierto', bostezoS: 30, dormirS: 34, animBostezo: 'bostezo', animDormir: 'dormido', animDespertar: 'sorprendido', tolerancia: .55 },
      base: null,
    };
  }
  const len = v => Math.hypot(v[0], v[1], v[2]);
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  // remuestrea una secuencia de vectores a n puntos
  function resample(s, n = 32) {
    const o = [];
    for (let i = 0; i < n; i++) { const p = i * (s.length - 1) / (n - 1), a = Math.floor(p), b = Math.min(s.length - 1, a + 1), f = p - a; o.push(s[a].map((v, k) => v + (s[b][k] - v) * f)); }
    return o;
  }
  // distancia entre dos gestos: DTW normalizada por la amplitud + diferencia de duracion. 0 = identicos.
  function distancia(a, b) {
    const x = resample(a.s), y = resample(b.s), n = x.length, W = 8;
    const D = Array.from({ length: n + 1 }, () => new Array(n + 1).fill(Infinity)); D[0][0] = 0;
    for (let i = 1; i <= n; i++) for (let j = Math.max(1, i - W); j <= Math.min(n, i + W); j++)
      D[i][j] = len(sub(x[i - 1], y[j - 1])) + Math.min(D[i - 1][j], D[i][j - 1], D[i - 1][j - 1]);
    const rms = s => Math.sqrt(s.reduce((t, v) => t + len(v) ** 2, 0) / s.length);
    return D[n][n] / n / ((rms(x) + rms(y)) / 2 + .12) + .35 * Math.abs(Math.log(a.s.length / b.s.length));
  }
  function crear(cfg) {
    let hecho = {}, t = 0, lp = null, energy = 0, hold = {}, spike = null, swings = [], side = 0, still = 0, asleep = '', until = 0, prio = 0, last = {}, fall = 0;
    let seg = null, pre = [], quiet = 0, cal = null;
    const out = { ev: [], segmentos: [] };
    function emit(id, nombre, anim, seg_, p, espera) {
      if (t < until && p < prio) return false;
      if (last[id] !== undefined && t - last[id] < espera) return false;
      const repeat = t < until && p === prio && out.actual === id;
      until = t + seg_; prio = p; last[id] = t + seg_; out.actual = id;
      if (!repeat) out.ev.push({ id, nombre, anim, ms: seg_ * 1000, prio: p, t });
      return true;
    }
    function muestra(a) {
      t += 1 / HZ; out.ev = []; out.segmentos = [];
      const G = cfg.general;
      if (cal) { cal.push(a); if (cal.length >= HZ) { cfg.base = [0, 1, 2].map(i => cal.reduce((s, v) => s + v[i], 0) / cal.length); cal = null; lp = null; energy = 0; still = 0; out.calibrado = true; } return { calibrando: true, ev: [] }; }
      if (!cfg.base) { cal = [a]; return { calibrando: true, ev: [] }; }
      if (!lp) lp = a.slice();
      const d = len(sub(a, lp));
      lp = lp.map((v, i) => v + (a[i] - v) * G.suavizado);
      energy = energy * .92 + d * .08;
      let x = lp[0] - cfg.base[0], y = lp[1] - cfg.base[1]; if (G.sw) [x, y] = [y, x];
      x *= G.ix; y *= G.iy;
      const dot = (lp[0] * cfg.base[0] + lp[1] * cfg.base[1] + lp[2] * cfg.base[2]) / (len(lp) * len(cfg.base) || 1);
      const mag = len(a);
      const m = { pico: d, energia: energy, incl: Math.abs(x), giro: Math.acos(Math.max(-1, Math.min(1, dot))) * 180 / Math.PI, ligereza: Math.max(0, 1 - mag), ladoI: Math.max(0, -x), ladoD: Math.max(0, x), ladoF: Math.max(0, y), ladoA: Math.max(0, -y) };
      const g = cfg.gestos;
      const fire = id => { const c = g[id]; return c.on && emit(id, BASE.find(b => b.id === id).nombre, c.anim, c.seg, c.prio, c.espera); };
      // movimiento / sueno
      if (d > G.mover) { still = 0; if (asleep) { asleep = ''; until = 0; emit('despertar', 'Despertar', G.animDespertar, 1.5, 1, 0); } } else still += 1 / HZ;
      // golpecito: pico corto que parte de quietud
      if (!spike && d > g.golpe.umbral && energy - d * .08 < g.golpe.extra) spike = { t, n: 0 };
      if (spike) { if (d > g.golpe.umbral * .75) spike.n++; if (t - spike.t > .3) { if (spike.n <= 6 && energy < g.golpe.umbral * .6) fire('golpe'); spike = null; } }
      if (energy > g.fuerte.umbral) fire('fuerte'); else if (energy > g.agitar.umbral && !spike) fire('agitar');
      fall = m.ligereza > g.caida.umbral ? fall + 1 : 0; if (fall >= 5) fire('caida');
      const s = x > g.mecer.umbral ? 1 : x < -g.mecer.umbral ? -1 : 0; if (s && s !== side) { side = s; swings.push(t); }
      swings = swings.filter(q => t - q < 3.5);
      if (swings.length >= g.mecer.extra && energy < g.agitar.umbral) { if (fire('mecer')) swings = []; }
      for (const [id, med] of [['cabeza', 'giro'], ['izq', 'ladoI'], ['der', 'ladoD'], ['frente', 'ladoF'], ['atras', 'ladoA']]) {
        hold[id] = m[med] > g[id].umbral && energy < .25 ? (hold[id] || 0) + 1 / HZ : 0;
        // una postura sostenida reacciona una sola vez, hasta que se salga de ella
        if (!hold[id]) hecho[id] = false; else if (hold[id] > g[id].extra && !hecho[id] && fire(id)) hecho[id] = true;
      }
      // segmentos de movimiento (para grabar y reconocer gestos propios)
      if (!seg) { pre.push(a); if (pre.length > 6) pre.shift(); if (d > .1) { const ref = pre[0]; seg = { ref, s: pre.map(v => sub(v, ref)), pico: d, eMax: energy }; quiet = 0; } }
      else {
        seg.s.push(sub(a, seg.ref)); seg.pico = Math.max(seg.pico, d); seg.eMax = Math.max(seg.eMax, energy);
        quiet = d < .07 ? quiet + 1 : 0;
        if (quiet >= 18 || seg.s.length >= HZ * 4) {
          const s_ = seg.s.slice(0, seg.s.length - Math.max(0, quiet - 4)); seg = null; pre = [];
          if (s_.length >= 10) {
            const sg = { s: s_.map(v => v.map(n => Math.round(n * 1000) / 1000)), dur: s_.length / HZ, pico: 0, eMax: 0 };
            sg.pico = Math.max(...s_.map(len)); out.segmentos.push(sg);
            let best = null;
            sg.dist = cfg.propios.map(p => { const dd = p.muestras.length ? Math.min(...p.muestras.map(q => distancia(sg, q))) : Infinity; if (p.on && dd <= p.tol && (!best || dd / p.tol < best.r)) best = { p, r: dd / p.tol }; return { nombre: p.nombre, d: dd, tol: p.tol }; });
            if (best && !out.grabando) emit(best.p.id, best.p.nombre, best.p.anim, best.p.seg, best.p.prio, 0);
          }
        }
      }
      // reposo
      if (t > until) {
        out.actual = '';
        const st = still > G.dormirS ? 'dormir' : still > G.bostezoS ? 'bostezo' : '';
        if (st) asleep = st;
        m.reposo = st === 'dormir' ? G.animDormir : st === 'bostezo' ? G.animBostezo : G.reposo;
      }
      return { m, x, y, ev: out.ev, segmentos: out.segmentos, quieta: still, activo: out.actual || '' };
    }
    return { muestra, calibrar() { cfg.base = null; cal = null; }, grabando(v) { out.grabando = v; } };
  }
  const api = { BASE, defaults, crear, distancia };
  if (typeof module !== 'undefined') module.exports = api; else root.Mov = api;
})(this);
