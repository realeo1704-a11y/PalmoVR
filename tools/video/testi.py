#!/usr/bin/env python3
"""Dalla scaletta: descrizione per YouTube con i capitoli, e sottotitoli .srt."""
import json, os, re, sys
d, out = sys.argv[1], sys.argv[2]
plan = json.load(open(os.path.join(d, "plan.json"), encoding="utf-8"))["plan"]
say = {q[0]: q[5] for q in json.load(open(os.path.join(d, "say.json"), encoding="utf-8"))}
dur = json.load(open(os.path.join(d, "durate.json"), encoding="utf-8"))
NOMI = {"v1": "La 0.1.4 in breve", "c1": "Acqua (1-10)", "c2": "Bosco (11-25)", "c3": "Cielo (26-29)", "c4": "Galassia (30-37)", "c5": "Costellazioni (38-41)", "c6": "A modo tuo (42-50)", "fine": "Tutte e 50"}
mm = lambda t: "%d:%02d" % (t // 60, t % 60)
r = ["PALMO 0.1.5: 50 cose nuove, una per una", "", "PALMO è un gioco VR gratuito per Meta Quest: tieni un pianeta tra le mani, lo riporti in vita e costruisci la tua galassia. In questo video ci sono tutte e 50 le novità della 0.1.5, più le tre correzioni della 0.1.4.", "", "Girato nel simulatore su PC, con mani simulate. Musica composta per il video, voce sintetica.", "", "CAPITOLI", "0:00 Sigla"]
r += [f"{mm(p['at'])} {NOMI[p['id']]}" for p in plan if p["id"] in NOMI]
r += ["", "TUTTE LE NOVITÀ"] + [f"{mm(p['at'])} {p['id'][1:]}. {p['title'].capitalize()}" for p in plan if re.fullmatch(r"s\d+", p["id"])]
r += ["", "Il gioco: PalmoVR su GitHub.", "", "#VR #MetaQuest #indiegame #PALMO"]
open(os.path.join(out, "descrizione-youtube.txt"), "w", encoding="utf-8").write("\n".join(r) + "\n")
st = lambda t: "%02d:%02d:%02d,%03d" % (t // 3600, t // 60 % 60, t % 60, round(t % 1 * 1000) % 1000)
n, S = 0, []
for p in plan:
    if not p.get("voice"): continue
    t, T = p["at"] + p["wait"], dur[p["voice"]]; frasi = [x for x in re.split(r"(?<=[.!?:])\s+(?=[A-ZÈÀ0-9a-z])", say[p["voice"]]) if x]
    pezzi = []
    for f in frasi:
        if pezzi and len(pezzi[-1]) + len(f) < 74: pezzi[-1] += " " + f
        else: pezzi.append(f)
    tot = sum(map(len, pezzi))
    for f in pezzi:
        d1 = T * len(f) / tot; n += 1; S.append(f"{n}\n{st(t)} --> {st(t + d1 - .04)}\n{f}\n"); t += d1
open(os.path.join(out, "PALMO-0.1.5.it.srt"), "w", encoding="utf-8").write("\n".join(S))
print("ok", n, "sottotitoli")
