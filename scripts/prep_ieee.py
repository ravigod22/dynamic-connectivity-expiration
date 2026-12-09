#!/usr/bin/env python3
"""Convierte IEEE-CIS Fraud Detection (Kaggle) en una carga de eventos.

El dataset NO se redistribuye: se lee desde una ruta externa al repositorio
(por defecto ~/datasets/ieee) y la carga generada se escribe fuera del
repositorio o en data/raw/ (ignorado por git).

Modelo (todas las decisiones son explícitas porque el dataset no trae un
identificador de cliente ni vencimientos):
  - Cuenta aproximada (uid): card1 + addr1 + D1n, con D1n = día - D1
    (día de alta de la tarjeta). Es el identificador habitual de la
    comunidad de la competencia; es una aproximación, no una identidad.
  - Atributos (vértices) y TTL impuesto por tipo:
      tarjeta     card1..card6                                  180 días
      dispositivo DeviceInfo, id_19, id_20, id_31, id_33          90 días
      email       P_emaildomain (solo con --hubs; gmail.com etc.) 30 días
    addr1/addr2 no se usan como atributo: son regiones postales.
  - Por transacción, en orden de TransactionDT: avance del reloj, una
    inserción por atributo presente, RIESGO(cuenta) y CONECTADOS(cuenta,
    otra cuenta vista antes al azar). Si isFraud = 1 se marca la cuenta.
  Variante --fino: solo dispositivo (DeviceInfo + id_19 + id_20, todos
  presentes) y sin tarjeta: componentes pequeñas.
Uso: prep_ieee.py <dir_ieee> <salida.txt> [--hubs | --fino] [--ttl-scale X] [--seed S]
"""
import csv
import random
import sys

args = sys.argv[1:]
src, out = args[0], args[1]
hubs = "--hubs" in args
fino = "--fino" in args  # solo dispositivo con DeviceInfo, id_19 e id_20 presentes; sin tarjeta
scale = float(args[args.index("--ttl-scale") + 1]) if "--ttl-scale" in args else 1.0
seed = int(args[args.index("--seed") + 1]) if "--seed" in args else 1
DAY = 86400
TTL = {"tarjeta": 180, "dispositivo": 90, "email": 30}
csv.field_size_limit(10**7)


def present(x):
    return x not in ("", "NaN", "nan")


# Identidad (dispositivo) por TransactionID.
dev = {}
with open(f"{src}/train_identity.csv", newline="") as f:
    rd = csv.DictReader(f)
    for r in rd:
        if fino:
            parts = [r.get(k, "") for k in ("DeviceInfo", "id_19", "id_20")]
            if all(present(p) for p in parts):
                dev[r["TransactionID"]] = "|".join(parts)
        else:
            parts = [r.get(k, "") for k in ("DeviceInfo", "id_19", "id_20", "id_31", "id_33")]
            if sum(present(p) for p in parts) >= 3:  # huella con al menos 3 campos
                dev[r["TransactionID"]] = "|".join(parts)

vid = {}           # clave -> vértice
is_acc = []


def vertex(key, account):
    v = vid.get(key)
    if v is None:
        v = vid[key] = len(is_acc)
        is_acc.append(account)
    return v


rows = []
with open(f"{src}/train_transaction.csv", newline="") as f:
    rd = csv.DictReader(f)
    for r in rd:
        t = int(r["TransactionDT"])
        day = t // DAY
        d1 = r["D1"]
        if not (present(r["card1"]) and present(r["addr1"]) and present(d1)):
            continue  # sin cuenta aproximable
        uid = f"u:{r['card1']}|{r['addr1']}|{day - int(float(d1))}"
        attrs = []
        card = [r[f"card{i}"] for i in range(1, 7)]
        if not fino and all(present(c) for c in card[:2]):
            attrs.append(("tarjeta", "c:" + "|".join(card)))
        if r["TransactionID"] in dev:
            attrs.append(("dispositivo", "d:" + dev[r["TransactionID"]]))
        if hubs and present(r["P_emaildomain"]):
            attrs.append(("email", "e:" + r["P_emaildomain"]))
        rows.append((t, uid, attrs, r["isFraud"] == "1"))

rows.sort(key=lambda x: x[0])
rnd = random.Random(seed)
seen = []
seen_set = set()
events = []
last_t = None
fraud = 0
for t, uid, attrs, fr in rows:
    u = vertex(uid, True)
    if t != last_t:
        events.append(f"A {t}")
        last_t = t
    for typ, key in attrs:
        a = vertex(key, False)
        events.append(f"I {u} {a} {t + int(TTL[typ] * scale * DAY)}")
    if fr:
        events.append(f"M {u}")
        fraud += 1
    events.append(f"R {u}")
    if seen:
        events.append(f"C {u} {seen[rnd.randrange(len(seen))]}")
    if u not in seen_set:
        seen_set.add(u)
        seen.append(u)

with open(out, "w") as f:
    f.write(f"V {len(is_acc)} " + "".join("1" if b else "0" for b in is_acc) + "\n")
    f.write("\n".join(events) + "\n")
n_acc = sum(is_acc)
print(f"transacciones={len(rows)} cuentas={n_acc} atributos={len(is_acc) - n_acc} "
      f"eventos={len(events)} fraudes={fraud} dias={(rows[-1][0] - rows[0][0]) / DAY:.0f} "
      f"hubs={hubs} fino={fino} ttl_scale={scale}", file=sys.stderr)
