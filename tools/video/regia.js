// PALMO - la regia del video: un "set" dentro il gioco vero, con mani simulate che fanno davvero ogni gesto.
// Ogni scena parte da una partita nuova; frame(t) viene chiamata 60 volte al secondo e muove mani e cinepresa.
const M = Module, S = p => UTF8ToString(p), W = 1920, H = 1080, FPS = 30, TICKS = 2, SR = 48000;
const add = (a, b) => a.map((x, i) => x + b[i]), sub = (a, b) => a.map((x, i) => x - b[i]), mul = (a, k) => a.map(x => x * k), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], len = a => Math.hypot(...a), norm = a => mul(a, 1 / (len(a) || 1)), mix = (a, b, k) => a.map((x, i) => x + (b[i] - x) * k);
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], cl = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x)), ease = k => { k = cl(k); return k * k * (3 - 2 * k); }, ramp = (t, a, b) => ease((t - a) / (b - a));
// ---------------------------------------------------------------- dati dal gioco
const cell = i => { const q = JSON.parse(S(M._dbg_cell(i))); return { p: q.slice(0, 3), h: q[3], life: q[4] }; };
const at = (what, i = 0) => { const q = JSON.parse(S(M._dbg_pos(what, i))); return { p: q.slice(0, 3), r: q[3] }; };
const C = () => at(6).p, R = () => at(6).r, up = i => norm(sub(cell(i).p, C()));
const onCell = (i, lift = 0) => add(cell(i).p, mul(up(i), lift));
const spot = (lo, hi, x = 0, y = 0) => M._dbg_spot(lo, hi, x, y), turn = (c, x = 0, y = 0) => M._dbg_turn(c, x, y);
// ---------------------------------------------------------------- cinepresa e mani
let E = [0, 0, 0, 0, 0];
const eye = (x, y, z, pitch = 0, yaw = 0, own = 0) => { E = [x, y, z, pitch, yaw]; M._dbg_eye(x, y, z, pitch, yaw); if (!own) M._dbg_head(0, 0, 0, 0); }, lens = (half = 27, alpha = 0) => M._dbg_lens(half, alpha);
const lookAt = (from, to, own) => { const d = norm(sub(to, from)); eye(...from, Math.asin(d[1]), Math.atan2(-d[0], -d[2]), own); };
// Cinepresa rasoterra: guarda una cella di lato, col cielo dietro. an gira attorno al soggetto.
const tilt = (c, y = 1.05, x = 0) => { M._dbg_head(1, 0, 0, 0); eye(0, 0, 0, -.2, 0, 1); tick(1); M._dbg_head(1, 0, 0, 0); turn(c, x, y); tick(1); };
const side = (c, dist = .15, high = .05, an = 0, aim = .014) => { const P = cell(c).p, n = up(c); let v = sub([0, .02, .05], P); v = norm(sub(v, mul(n, dot(v, n)))); const w = cross(n, v), q = add(mul(v, Math.cos(an)), mul(w, Math.sin(an))), from = add(P, add(mul(q, dist), mul(n, high))); lookAt(from, add(P, mul(n, aim)), 1); const h = add(C(), mul(norm(sub(from, C())), Math.max(R() + .13, len(sub(from, C()))))); M._dbg_head(1, ...h); [[0, -1.5, -.9], [1.3, -1.0, -1], [-1.3, -1.0, -1]].forEach((q, i) => M._dbg_cloud(i, ...q, 0)); };
// Il sole rispetto alla cella: su, di lato, verso la cinepresa.
const sunOn = (c, hi = .9, sx = -.5, front = .8) => { const P = cell(c).p, n = up(c); let v = sub([0, .02, .05], P); v = norm(sub(v, mul(n, dot(v, n)))); const w = cross(n, v), d = norm(add(mul(n, hi), add(mul(w, sx), mul(v, front)))); M._dbg_sunat(...mul(d, 2.62)); };
// Dito che entra da destra dell'inquadratura rasoterra, senza passare davanti alla cinepresa.
const fromRight = (c, an = 0) => { const n = up(c); let v = sub([0, .02, .05], cell(c).p); v = norm(sub(v, mul(n, dot(v, n)))); const w = cross(n, v), rt = add(mul(w, Math.cos(an)), mul(v, -Math.sin(an))); return norm(add(mul(rt, -.86), mul(n, -.50))); };
const bare = (s, p, n, f, o = {}) => M._dbg_bare(s, ...p, ...norm(n), ...norm(f), o.pinch || 0, o.fist || 0, o.tip || 0, o.curl || 0);
const elbow = s => [s ? .24 : -.24, -.36, .02];
const point = (s, p, o = {}) => { const f = o.f || norm(add(norm(sub(p, elbow(s))), o.bend || [0, -.15, -.25])); bare(s, p, o.n || cross(f, [1, 0, 0]), f, { tip: 1, curl: o.curl === undefined ? .95 : o.curl }); };
const pinch = (s, p, k = 1, o = {}) => { const f = o.f || norm(add(norm(sub(p, elbow(s))), [0, -.1, -.2])); bare(s, p, o.n || cross(f, [1, 0, 0]), f, { tip: 2, pinch: k, curl: .35 }); };
const fist = (s, p, k = 1, o = {}) => { const f = o.f || norm(sub(p, elbow(s))); bare(s, p, o.n || cross(f, [1, 0, 0]), f, { tip: 2, fist: k }); };
const flat = (s, p, n, f, o = {}) => bare(s, p, n, f, o);
const hide = s => M._dbg_hidehand(s), away = s => flat(s, [s ? .34 : -.34, -.46, -.12], [0, -1, 0], [0, 0, -1], { curl: .25 });
const press = id => M._dbg_press(id), tick = (n = 1, dt = 1 / 60) => { for (let i = 0; i < n; i++) M._dbg_tick(dt); };
const B = { WORLD: 0, GALAXY: 1, UNIVERSE: 2, ROOM: 3, DRAW: 4, GAS: 5, CENTER: 6, GUIDE: 7, UNDO: 8, CLEAR: 9, DONE: 10, MORE: 11, BACK: 12, PWORLDS: 13, PARADE: 14, COLOR: 15, MIRROR: 16, MUSIC: 17, VOLUME: 18, SKY: 19, HANDS: 20, LEFTY: 21, CALM: 22, SCORE: 23, NAME: 24, TAKEBACK: 25 };
const MESH = { WILLOW: 27, BAOBAB: 28, BAMBOO: 29 }, OPT = { mood: 0, sky: 1, hands: 2, lefty: 3, starry: 4, want: 5, pen: 6, mirror: 7, room: 8, calm: 9 };
// ---------------------------------------------------------------- mondi pronti
const SUN = [-2.05, 1.25, 1.05];
function world(seed = 0, pal = 0, life = .78, warm = 260) {   // un mondo gia' vivo tra le mani
  M._dbg_newgame(seed, pal); M._dbg_giant(0); M._dbg_head(0, 0, 0, 0); M._dbg_opt(OPT.room, 0); M._dbg_opt(OPT.calm, 1); hide(0); hide(1); lens(); eye(0, 0, 0, -.2); tick(4); M._dbg_quiet(1); M._dbg_sunat(...SUN); if (life > 0) { M._dbg_grow(life); tick(warm); M._dbg_grow(life); } M._dbg_quiet(1);
}
const WORLDS = [[.24, 0, .06, .034, 0, 0, 0, .47, .6, 0], [-.36, .02, .12, .040, 2, 0, 0, .12, .75, 0], [.10, .01, -.42, .046, 1, .35, 1, .80, .8, 1], [-.12, 0, .44, .036, 3, -.22, 3, .60, .7, 0], [.58, 0, -.20, .042, 0, .05, 0, .5, .55, 0], [-.66, .02, -.22, .038, 3, 0, 2, .55, .5, 1]];
const L1 = 20267919, L2 = 20386704, L3 = 20402542, L4 = 20434218, L5 = 20450056, L6 = 20355028, S1 = 20275838, S2 = 20378785;   // mondi scelti: tanta terra, o tanto mare
const land = () => M._dbg_open(0), sea = () => M._dbg_open(1);
let ids = [], homeId = 0;
function galaxy(n = 6, warm = 260) { world(0, 0, .7, 120); homeId = M._dbg_id(1) || 0; press(B.GALAXY); tick(200); ids = WORLDS.slice(0, n).map(q => M._dbg_world2(...q)); tick(warm); M._dbg_quiet(1); }
// Fa premere un pulsante del palmo: l'indice arriva, tocca e si ritira. Restituisce dove tenere la mano.
const menuPalm = (s = 0, p = [s ? -.03 : .03, -.165, -.33]) => { const e = [E[0], E[1], E[2]]; flat(s, p, sub(e, p), [s ? .12 : -.12, 1, -.25]); };
function touchBtn(id, t, t0, s = 1) {   // t0 = istante del tocco
  const i = M._dbg_btn(id); const rest = [s ? .20 : -.20, -.20, -.20]; if (i < 0) { point(s, rest); return false; } const b = at(0, i).p, d = norm(sub(b, [E[0], E[1], E[2]])), back = add(b, add(mul(d, -.085), [s ? .035 : -.035, -.02, 0])); const k = t < t0 ? ramp(t, t0 - .55, t0 - .04) : 1 - ramp(t, t0 + .10, t0 + .6); point(s, k > 0 ? mix(t < t0 ? rest : back, mix(back, add(b, mul(d, .004)), ease((k - .35) / .65)), ease(k / .5)) : rest, { f: norm(add(d, [s ? -.25 : .25, .22, 0])) }); return true;
}
