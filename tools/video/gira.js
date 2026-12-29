// Ciak: fa girare una scena, ci mette sopra grafica e titoli, e manda al server immagini di prova oppure video e suono.
const GLC = document.querySelector('canvas'), OUT = new OffscreenCanvas(W, H), G = OUT.getContext('2d', { alpha: false });
const fontB = (w, s) => `${w} ${s}px "Segoe UI Black","Segoe UI",sans-serif`, fontS = s => `600 ${s}px "Segoe UI Semibold","Segoe UI",sans-serif`;
const TOTAL = 50; let snd = 0;
const rr = (x, y, w, h, r) => { G.beginPath(); G.roundRect(x, y, w, h, r); };
const shadow = (c, b, y = 0) => { G.shadowColor = c; G.shadowBlur = b; G.shadowOffsetY = y; }, noShadow = () => shadow('transparent', 0);
const back = k => { k = cl(k); const s = 1.70158; k -= 1; return k * k * ((s + 1) * k + s) + 1; };   // entra e rimbalza
function room() {   // una stanza qualsiasi, per far vedere la modalita' "stellata"
  const g = G.createLinearGradient(0, 0, 0, H); g.addColorStop(0, '#6d6258'); g.addColorStop(.62, '#8b7d6f'); g.addColorStop(.63, '#5a4636'); g.addColorStop(1, '#3d2f25'); G.fillStyle = g; G.fillRect(0, 0, W, H);
  G.fillStyle = '#d8e6ee'; rr(1210, 150, 420, 380, 10); G.fill(); G.fillStyle = '#9fc4d8'; rr(1228, 168, 184, 344, 4); G.fill(); rr(1428, 168, 184, 344, 4); G.fill(); G.fillStyle = '#c9b48f'; G.fillRect(1160, 120, 60, 460); G.fillRect(1620, 120, 60, 460);
  G.fillStyle = '#4b5f58'; rr(180, 600, 760, 210, 46); G.fill(); G.fillStyle = '#5a7269'; rr(150, 690, 820, 170, 40); G.fill(); rr(210, 560, 340, 170, 34); G.fill(); rr(570, 560, 340, 170, 34); G.fill(); G.fillStyle = '#c98b5a'; rr(250, 610, 130, 110, 22); G.fill();
  G.fillStyle = '#2d2a28'; G.fillRect(1045, 300, 10, 470); G.fillStyle = '#f3d9a4'; G.beginPath(); G.moveTo(985, 310); G.lineTo(1115, 310); G.lineTo(1085, 215); G.lineTo(1015, 215); G.fill(); const l = G.createRadialGradient(1050, 300, 20, 1050, 300, 330); l.addColorStop(0, 'rgba(255,220,150,.38)'); l.addColorStop(1, 'rgba(255,220,150,0)'); G.fillStyle = l; G.fillRect(700, 0, 700, 660);
  G.fillStyle = '#6b4a34'; rr(1330, 760, 420, 26, 8); G.fill(); G.fillRect(1360, 780, 18, 150); G.fillRect(1700, 780, 18, 150); G.fillStyle = '#7a8f55'; for (let i = 0; i < 9; i++) { G.save(); G.translate(1540, 760); G.rotate(-1.2 + i * .3); G.beginPath(); G.ellipse(0, -80, 16, 74, 0, 0, 7); G.fill(); G.restore(); } G.fillStyle = '#b5643f'; rr(1505, 715, 70, 52, 8); G.fill();
}
function overlay(s, t, T) {
  const [chN, col] = CH[s.ch], n = +s.id.slice(1), num = s.id[0] === 's'; const k = back((t - .10) / .45), o = 1 - ramp(t, T - .28, T);
  G.save(); G.globalAlpha = o;
  let g = G.createLinearGradient(0, H - 330, 0, H); g.addColorStop(0, 'rgba(4,6,18,0)'); g.addColorStop(1, 'rgba(4,6,18,.80)'); G.fillStyle = g; G.fillRect(0, H - 330, W, 330);
  // numero
  G.save(); G.translate(70 - 420 * (1 - k), 62); shadow('rgba(0,0,0,.55)', 26, 6); G.fillStyle = col; rr(0, 0, num ? 236 : 262, 128, 26); G.fill(); noShadow(); G.fillStyle = '#0a0d1e'; G.textBaseline = 'middle'; if (num) { G.font = fontB(900, 92); const a = String(n); G.fillText(a, 26, 66); const w = G.measureText(a).width; G.font = fontB(900, 34); G.globalAlpha = o * .62; G.fillText('/' + TOTAL, 34 + w, 88); } else { G.font = fontB(900, 72); G.fillText('0.1.4', 26, 66); } G.restore();
  G.save(); G.globalAlpha = o * ramp(t, .25, .6); G.font = fontS(30); G.fillStyle = col; shadow('rgba(0,0,0,.8)', 10); if (num) G.fillText(chN, 74, 236); G.restore();
  // titolo e istruzioni
  const k2 = ease((t - .22) / .4), k3 = ease((t - .55) / .45); G.save(); G.globalAlpha = o * k2; G.translate(0, 40 * (1 - k2)); let fs = 84; G.font = fontB(900, fs); while (G.measureText(s.title).width > 1500) G.font = fontB(900, --fs); G.textBaseline = 'alphabetic'; G.lineJoin = 'round'; shadow('rgba(0,0,0,.7)', 22, 5); G.strokeStyle = 'rgba(8,10,26,.92)'; G.lineWidth = 14; G.strokeText(s.title, 70, H - 128); noShadow(); G.fillStyle = '#fff'; G.fillText(s.title, 70, H - 128); G.restore();
  G.save(); G.globalAlpha = o * k3; G.font = fontS(38); const how = s.how, w = G.measureText(how).width; G.translate(-30 * (1 - k3), 0); G.fillStyle = 'rgba(10,14,34,.86)'; rr(70, H - 104, w + 104, 62, 31); G.fill(); G.fillStyle = col; G.beginPath(); G.arc(103, H - 73, 14, 0, 7); G.fill(); G.fillStyle = '#eef3ff'; G.textBaseline = 'middle'; G.fillText(how, 134, H - 71); G.restore();
  const b = s.badge && s.badge(t); if (b) { G.font = fontB(900, 40); const w2 = G.measureText(b[0]).width; G.fillStyle = b[1]; rr(W - w2 - 130, 176, w2 + 60, 72, 18); G.fill(); G.fillStyle = '#fff'; G.textBaseline = 'middle'; G.fillText(b[0], W - w2 - 100, 213); }
  if (s.clock) { const m = Math.floor(st.clock / 60), ss = Math.floor(st.clock % 60), txt = `${String(m).padStart(2, '0')}:${String(ss).padStart(2, '0')}`, life = Math.round(JSON.parse(S(M._dbg_state())).life * 100); G.textBaseline = 'middle'; G.fillStyle = 'rgba(10,14,34,.86)'; rr(W - 470, 180, 400, 190, 26); G.fill(); G.fillStyle = '#fff'; G.font = fontB(900, 84); G.fillText(txt, W - 440, 238); G.font = fontB(900, 40); G.fillStyle = '#5BE37A'; G.fillText(`VITA ${life}%`, W - 438, 322); }
  if (s.lapse && t > s.lapse[0] && t < s.lapse[1]) { G.font = fontB(900, 40); G.textBaseline = 'middle'; G.fillStyle = 'rgba(10,14,34,.86)'; rr(W - 390, 180, 320, 74, 20); G.fill(); G.fillStyle = '#FFD166'; G.fillText('▶▶ VELOCE', W - 362, 218); }
  if (s.pad) { G.save(); G.globalAlpha = o * ramp(t, .4, .9); G.translate(W - 420, H - 330); G.rotate(-.28); G.fillStyle = '#e9edf5'; rr(0, 0, 210, 82, 40); G.fill(); G.fillStyle = '#c4cbd9'; G.beginPath(); G.arc(46, 41, 26, 0, 7); G.fill(); G.fillStyle = '#8b93a7'; G.beginPath(); G.arc(46, 41, 12, 0, 7); G.fill(); G.lineWidth = 9; G.strokeStyle = '#d8deea'; G.beginPath(); G.arc(46, 34, 58, 3.4, 6.0); G.stroke(); G.restore(); G.font = fontB(900, 30); G.fillStyle = '#fff'; shadow('rgba(0,0,0,.8)', 10); G.fillText('APPOGGIATO: IGNORATO', W - 470, H - 170); noShadow(); }
  G.restore();
}
function frameOnce(s, t, T, bar) {   // una immagine finita: gioco + grafica
  const w = (s.lens ? s.lens(t) : 27); lens(w, s.room ? 1 : 0); M._dbg_draw(W, H); G.globalAlpha = 1; if (s.room) room(); else { G.fillStyle = '#000'; G.fillRect(0, 0, W, H); }
  const z = 1 + .045 * ease(t / T) + .10 * Math.pow(1 - cl(t / .32), 3); G.save(); G.translate(W / 2, H / 2); if (!s.room) G.scale(z, z); G.drawImage(GLC, -W / 2, -H / 2, W, H); G.restore();
  if (s.paint) s.paint(t, T); else overlay(s, t, T);
  if (bar !== undefined) { G.fillStyle = 'rgba(255,255,255,.16)'; G.fillRect(0, H - 8, W, 8); G.fillStyle = CH[s.ch] ? CH[s.ch][1] : '#fff'; G.fillRect(0, H - 8, W * bar, 8); }
  const f = s.id === "h1" ? 0 : Math.max(0, 1 - t / .13); if (f > 0) { G.fillStyle = `rgba(255,255,255,${.55 * f})`; G.fillRect(0, 0, W, H); }
}
// Prova: tre fotografie per scena, senza registrare.
async function prova(id, times) {
  const s = sc.find(x => x.id === id); st = {}; axisCells = null; c0 = 0; s.setup(); const T = s.T || s.dur, ts = times || [.32, .62, .90].map(k => k * T); let i = 0, t = 0; const shots = [];
  for (const goal of ts) { while (t < goal) { s.frame(t, T); tick(); t += 1 / 60; } frameOnce(s, t, T); const c = new OffscreenCanvas(640, 360); c.getContext('2d').drawImage(OUT, 0, 0, 640, 360); shots.push(c); }
  return shots;
}
async function foglio(name, list) {   // un foglio di provini: una riga per scena
  const c = new OffscreenCanvas(640 * 3, 360 * list.length), g = c.getContext('2d'); const err = []; for (let r = 0; r < list.length; r++) { try { const p = await prova(list[r]); p.forEach((q, i) => g.drawImage(q, i * 640, r * 360)); } catch (e) { err.push(list[r] + ': ' + (e.stack || e).toString().slice(0, 200)); } }
  const b = await c.convertToBlob({ type: 'image/jpeg', quality: .84 }); await fetch('/' + name + '.jpg', { method: 'POST', body: b }); return err;
}
// Ciak vero: video H.264 e suono del gioco, in pezzi sul disco.
async function ciak(id, T, bar0, bar1) {
  const s = sc.find(x => x.id === id); st = {}; axisCells = null; c0 = 0; s.setup(); s.T = T; const n = Math.round(T * FPS), chunks = []; let cfg = null, size = 0, bad = null;
  const enc = new VideoEncoder({ output: (c, m) => { if (m && m.decoderConfig && m.decoderConfig.description) cfg = new Uint8Array(m.decoderConfig.description.slice ? m.decoderConfig.description.slice(0) : m.decoderConfig.description); const b = new Uint8Array(c.byteLength); c.copyTo(b); chunks.push([c.type === 'key' ? 1 : 0, b]); size += b.length; }, error: e => bad = e });
  enc.configure({ codec: 'avc1.640028', width: W, height: H, bitrate: 3_200_000, bitrateMode: 'variable', framerate: FPS, latencyMode: 'quality', avc: { format: 'avc' } });
  const per = SR / FPS, buf = M._malloc(per * 8), pcm = new Int16Array(n * per * 2);
  if (!snd) { M._web_audio_init(SR); snd = 1; } for (let i = 0; i < 45; i++) M._web_audio(buf, per);   // lascia spegnere i suoni della preparazione
  for (let i = 0; i < n; i++) {
    const t = i / FPS; for (let k = 0; k < TICKS; k++) { s.frame(t + k / 60, T); tick(); } frameOnce(s, t, T, bar0 + (bar1 - bar0) * i / n);
    if (i === (n * .62 | 0) && /^s\d/.test(id)) { const c = new OffscreenCanvas(336, 189); c.getContext('2d').drawImage(GLC, 0, 0, 336, 189); await fetch(`/mini_${id}.jpg`, { method: 'POST', body: await c.convertToBlob({ type: 'image/jpeg', quality: .85 }) }); }
    const f = new VideoFrame(OUT, { timestamp: Math.round(i * 1e6 / FPS), duration: Math.round(1e6 / FPS) }); enc.encode(f, { keyFrame: i % 60 === 0 }); f.close();
    M._web_audio(buf, per); const a = new Float32Array(M.HEAPF32.buffer, buf, per * 2); for (let k = 0; k < per * 2; k++) pcm[i * per * 2 + k] = Math.max(-1, Math.min(1, a[k])) * 32767;
    if (enc.encodeQueueSize > 6) await new Promise(r => setTimeout(r, 4)); if (bad) throw bad;
  }
  await enc.flush(); enc.close(); M._free(buf);
  const head = new TextEncoder().encode(JSON.stringify({ n: chunks.length, cfg: Array.from(cfg), k: chunks.map(c => c[0]), s: chunks.map(c => c[1].length) })), out = new Uint8Array(4 + head.length + size); new DataView(out.buffer).setUint32(0, head.length, true); out.set(head, 4); let o = 4 + head.length; for (const [, b] of chunks) { out.set(b, o); o += b.length; }
  await fetch(`/${id}.vid`, { method: 'POST', body: out }); await fetch(`/${id}.pcm`, { method: 'POST', body: pcm.buffer }); return { id, frames: n, mb: +(size / 1e6).toFixed(1) };
}
async function foto(name, id, t0, w = 1280) { await prova(id, [t0]); const c = new OffscreenCanvas(w, w * 9 / 16); c.getContext('2d').drawImage(OUT, 0, 0, w, w * 9 / 16); await fetch('/' + name + '.jpg', { method: 'POST', body: await c.convertToBlob({ type: 'image/jpeg', quality: .9 }) }); }
