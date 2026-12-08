#!/usr/bin/env python3
"""Carga adversa para D-Tree: camino largo de cuentas encadenadas por atributos.

Vértices 0..L-1 (pares = cuentas, impares = atributos); aristas (i, i+1).
Cada arista se renueva cada `period` días con TTL aleatorio en {30, 90, 180}:
las de TTL 30 vencen justo al renovarse, así cada día se cortan y se vuelven
a unir L/period aristas en posiciones aleatorias del camino (borrados de
aristas del árbol sin reemplazo, con lados grandes). Cada día también hay
L/period consultas RIESGO y CONECTADOS sobre vértices aleatorios, y algunas marcas.
Uso: gen_adversarial.py L dias salida [semilla] [period]
"""
import random
import sys

L, days, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
period = int(sys.argv[5]) if len(sys.argv) > 5 else 30
rnd = random.Random(seed)
DAY = 86400
edges = list(range(L - 1))          # arista e = (e, e+1)
rnd.shuffle(edges)                  # orden de renovación: posiciones aleatorias
per_day = max(1, (L - 1) // period)
with open(out, "w") as f:
    f.write(f"V {L} " + "".join("1" if v % 2 == 0 else "0" for v in range(L)) + "\n")
    ptr = 0
    for d in range(days):
        t = d * DAY
        f.write(f"A {t}\n")
        batch = (L - 1) if d == 0 else per_day   # día 0: se construye el camino
        for _ in range(batch):
            e = edges[ptr % (L - 1)]
            ptr += 1
            f.write(f"I {e} {e + 1} {t + rnd.choice((30, 90, 180)) * DAY}\n")
        for _ in range(per_day):
            u = rnd.randrange(0, L, 2)
            f.write(f"R {u}\n")
            f.write(f"C {u} {rnd.randrange(L)}\n")
        for _ in range(max(1, per_day // 100)):
            f.write(f"M {rnd.randrange(0, L, 2)}\n")
