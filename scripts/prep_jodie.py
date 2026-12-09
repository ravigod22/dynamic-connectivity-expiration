#!/usr/bin/env python3
"""Convierte un dataset JODIE (Kumar et al., KDD 2019: reddit.csv o
wikipedia.csv, snap.stanford.edu/jodie) en una carga de eventos.

El dataset NO se redistribuye: se lee desde una ruta externa al repositorio
y la carga se escribe en data/raw/ (ignorado por git).

Modelo (decisiones propias; el dataset no trae vencimientos):
  - Cuenta = usuario; atributo = ítem (subreddit o página).
  - Cada interacción inserta la arista usuario–ítem con un TTL impuesto que
    depende de la popularidad del ítem (usuarios distintos en todo el
    dataset), para que la expiración sea heterogénea:
      ítems del 1 % más popular (hubs)   1 día
      siguiente 9 %                       3 días
      resto                               7 días
    Con --ttl-unico D todos los ítems usan D días.
  - state_label = 1 (usuario baneado tras la interacción) marca la cuenta.
  - Por interacción: avance del reloj, inserción, RIESGO(usuario) y
    CONECTADOS(usuario, otro usuario visto antes al azar).
Uso: prep_jodie.py <archivo.csv> <salida.txt> [--ttl-unico D] [--seed S]
"""
import collections
import random
import sys

args = sys.argv[1:]
src, out = args[0], args[1]
unico = float(args[args.index("--ttl-unico") + 1]) if "--ttl-unico" in args else None
seed = int(args[args.index("--seed") + 1]) if "--seed" in args else 1
DAY = 86400

rows = []
with open(src) as f:
    next(f)
    for line in f:
        u, i, t, lab = line.split(",", 4)[:4]
        rows.append((int(float(t)), int(u), int(i), lab.strip() == "1"))
rows.sort(key=lambda x: x[0])

users_of = collections.defaultdict(set)
for _, u, i, _ in rows:
    users_of[i].add(u)
rank = sorted(users_of, key=lambda i: -len(users_of[i]))
ttl = {}
for k, i in enumerate(rank):
    q = k / len(rank)
    ttl[i] = unico if unico is not None else (1 if q < 0.01 else 3 if q < 0.10 else 7)

uid, iid, is_acc = {}, {}, []
def vert(d, key, acc):
    if key not in d:
        d[key] = len(is_acc)
        is_acc.append(acc)
    return d[key]

rnd = random.Random(seed)
seen, seen_set, ev = [], set(), []
last, marks = None, 0
for t, u0, i0, lab in rows:
    u, a = vert(uid, u0, True), vert(iid, i0, False)
    if t != last:
        ev.append(f"A {t}")
        last = t
    ev.append(f"I {u} {a} {t + int(ttl[i0] * DAY)}")
    if lab:
        ev.append(f"M {u}")
        marks += 1
    ev.append(f"R {u}")
    if seen:
        ev.append(f"C {u} {seen[rnd.randrange(len(seen))]}")
    if u not in seen_set:
        seen_set.add(u)
        seen.append(u)

with open(out, "w") as f:
    f.write(f"V {len(is_acc)} " + "".join("1" if b else "0" for b in is_acc) + "\n")
    f.write("\n".join(ev) + "\n")
big = max(len(s) for s in users_of.values())
print(f"interacciones={len(rows)} usuarios={len(uid)} items={len(iid)} eventos={len(ev)} "
      f"marcas={marks} dias={(rows[-1][0] - rows[0][0]) / DAY:.1f} item_max_usuarios={big} "
      f"ttl_unico={unico}", file=sys.stderr)
