#!/usr/bin/env python3
"""Mette insieme il video: scene H.264 (*.vid), suono AAC (audio.aac), scaletta (plan.json) -> MP4 con i capitoli. Solo libreria standard."""
import json, os, struct, sys

FPS, TS, SR = 30, 30000, 48000
ch = sys.argv[1] if len(sys.argv) > 1 else "build/video"
out = sys.argv[2] if len(sys.argv) > 2 else "dist/PALMO-0.1.5.mp4"
lite = len(sys.argv) > 3 and sys.argv[3] == "leggero"  # la copia piccola, da telefono


def load(p):
    b = open(p, "rb").read()
    n = struct.unpack("<I", b[:4])[0]
    h = json.loads(b[4:4 + n].decode("utf-8"))
    o, parts = 4 + n, []
    for s in h["s"]:
        parts.append(b[o:o + s]); o += s
    assert o == len(b), p
    return h, parts


plan = json.load(open(os.path.join(ch, "plan.json"), encoding="utf-8"))
V, keys, cfg, t = [], [], None, 0
for p in [{"id": "leggero", "at": 0, "T": plan["total"]}] if lite else plan["plan"]:
    h, parts = load(os.path.join(ch, p["id"] + ".vid"))
    assert abs(len(parts) - round(p["T"] * FPS)) < 1, (p["id"], len(parts), p["T"])
    assert abs(p["at"] * FPS - len(V)) < .51, ("fuori tempo", p["id"], p["at"], len(V) / FPS)
    assert h["k"][0] == 1, p["id"]
    c = bytes(h["cfg"])
    assert cfg in (None, c), ("il codificatore ha cambiato impostazioni", p["id"])
    cfg = c
    keys += [len(V) + i + 1 for i, k in enumerate(h["k"]) if k]
    V += parts
ah, A = load(os.path.join(ch, "leggero.aac" if lite else "audio.aac"))


def box(k, *b): d = b"".join(b); return struct.pack(">I4s", 8 + len(d), k) + d
def full(k, v, f, *b): return box(k, struct.pack(">I", v << 24 | f), *b)
def u32(*x): return struct.pack(">%dI" % len(x), *x)
def desc(tag, d): return bytes([tag, 0x80, 0x80, 0x80, len(d)]) + d


MAT = u32(0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000)
W, H = (960, 540) if lite else (1920, 1080)
vd, ad = len(V) * 1000, len(A) * 1024
dur = round(len(V) * 1000 / FPS)

avc1 = box(b"avc1", b"\0" * 6 + struct.pack(">H", 1) + b"\0" * 16 + struct.pack(">HHIIIH", W, H, 0x480000, 0x480000, 0, 1) + b"\0" * 32 + struct.pack(">Hh", 24, -1),
           box(b"avcC", cfg), box(b"colr", b"nclx" + struct.pack(">HHHB", 1, 1, 1, 0)), box(b"pasp", u32(1, 1)))
asc = bytes(ah["cfg"]) or bytes([0x11, 0x90])
esds = full(b"esds", 0, 0, desc(3, struct.pack(">HB", 0, 0) + desc(4, bytes([0x40, 0x15]) + b"\0\0\0" + u32(*[96000 if lite else 192000] * 2) + desc(5, asc)) + desc(6, b"\2")))
mp4a = box(b"mp4a", b"\0" * 6 + struct.pack(">H", 1) + b"\0" * 8 + struct.pack(">HHHHI", 2, 16, 0, 0, SR << 16), esds)

# un secondo di immagini, un secondo di suono, e cosi' via: il video parte subito anche mentre si scarica
order, vc, ac, a0 = [], [], [], 0
for i in range(0, len(V), FPS):
    v = V[i:i + FPS]; a1 = min(len(A), round((i + FPS) / FPS * SR / 1024)) if i + FPS < len(V) else len(A)
    vc.append((len(order), len(v))); order.append(b"".join(v))
    if a1 > a0: ac.append((len(order), a1 - a0)); order.append(b"".join(A[a0:a1])); a0 = a1


def stsc(c):
    r = []
    for i, (_, n) in enumerate(c):
        if not r or r[-1][1] != n: r.append((i + 1, n, 1))
    return full(b"stsc", 0, 0, u32(len(r)), b"".join(u32(*x) for x in r))


def moov(base):
    at, o = [], base
    for b in order: at.append(o); o += len(b)
    def trak(tid, d, vol, w, h, hd, name, mh, ts, md, sd, samples, delta, chunks, sync):
        stbl = box(b"stbl", full(b"stsd", 0, 0, u32(1), sd), full(b"stts", 0, 0, u32(1, len(samples), delta)), *( [full(b"stss", 0, 0, u32(len(sync), *sync))] if sync else []),
                   stsc(chunks), full(b"stsz", 0, 0, u32(0, len(samples), *[len(s) for s in samples])), full(b"stco", 0, 0, u32(len(chunks), *[at[i] for i, _ in chunks])))
        return box(b"trak", full(b"tkhd", 0, 3, u32(0, 0, tid, 0, d, 0, 0), struct.pack(">HHHH", 0, 0, vol, 0), MAT, u32(w << 16, h << 16)),
                   box(b"mdia", full(b"mdhd", 0, 0, u32(0, 0, ts, md), struct.pack(">HH", 0x264E, 0)), full(b"hdlr", 0, 0, u32(0), hd, u32(0, 0, 0), name + b"\0"),
                       box(b"minf", mh, box(b"dinf", full(b"dref", 0, 0, u32(1), full(b"url ", 0, 1))), stbl)))
    chap = [(0, "Sigla")]
    names = {"v1": "La 0.1.4 in breve", "c1": "Acqua (1-10)", "c2": "Bosco (11-25)", "c3": "Cielo (26-29)", "c4": "Galassia (30-37)", "c5": "Costellazioni (38-41)", "c6": "A modo tuo (42-50)", "fine": "Finale"}
    chap += [(p["at"], names[p["id"]]) for p in plan["plan"] if p["id"] in names]
    chpl = full(b"chpl", 1, 0, u32(0), bytes([len(chap)]), *[struct.pack(">QB", int(t * 1e7), len(n.encode())) + n.encode() for t, n in chap])
    title = "PALMO 0.1.5 - 50 cose nuove".encode()
    ilst = box(b"ilst", box(b"\xa9nam", box(b"data", u32(1, 0), title)))
    meta = full(b"meta", 0, 0, full(b"hdlr", 0, 0, u32(0), b"mdir", b"appl", u32(0, 0), b"\0"), ilst)
    return box(b"moov", full(b"mvhd", 0, 0, u32(0, 0, 1000, dur, 0x10000), struct.pack(">HH", 0x100, 0) + b"\0" * 8, MAT, b"\0" * 24, u32(3)),
               trak(1, dur, 0, W, H, b"vide", b"Video", full(b"vmhd", 0, 1, b"\0" * 8), TS, vd, avc1, V, 1000, vc, keys),
               trak(2, min(dur, round(ad * 1000 / SR)), 0x100, 0, 0, b"soun", b"Audio", full(b"smhd", 0, 0, b"\0" * 4), SR, ad, mp4a, A, 1024, ac, None),
               box(b"udta", chpl, meta))


ftyp = box(b"ftyp", b"isom", u32(0x200), b"isomiso2avc1mp41")
base = len(ftyp) + len(moov(0)) + 8
with open(out, "wb") as f:
    f.write(ftyp); f.write(moov(base)); f.write(struct.pack(">I4s", 8 + sum(map(len, order)), b"mdat"))
    for b in order: f.write(b)
print(f"ok {out}: {len(V)} immagini, {len(V) / FPS:.1f} s, suono {ad / SR:.1f} s, {os.path.getsize(out) / 1e6:.1f} MB")
for p in plan["plan"]:
    if p["id"] in ("h1", "v1", "c1", "c2", "c3", "c4", "c5", "c6", "fine"): print("  %d:%02d %s" % (p["at"] // 60, p["at"] % 60, p["id"]))
