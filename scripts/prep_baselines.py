#!/usr/bin/env python3
"""Tablas de baselines para el capítulo de resultados.

E6: error de BIC (precisión y recall de CONECTADOS) vs rango, con TTL heterogéneo.
E7: throughput con TTL uniforme y tiempo en días (modelo exacto de BIC).
E8: LCT, POEC, D-Tree y HDT en los regímenes de E2-E4 (throughput y P99 de RIESGO).
Uso: prep_baselines.py <dir_resultados> <dir_Data_latex>
"""
import collections
import csv
import os
import statistics as st
import sys

R, OUT = sys.argv[1], sys.argv[2]


def load(path):
    """(exp, param, estructura, modo) -> lista de filas (None si timeout)."""
    out = collections.defaultdict(list)
    if not os.path.exists(path):
        return out
    rd = csv.reader(open(path))
    h = next(rd)
    for r in rd:
        out[(r[0], r[1], r[4], r[3])].append(dict(zip(h, r)) if len(r) >= len(h) - 1 else None)
    return out


def fmt(x, nd=2):
    return f"{x:.{nd}f}"


def write(name, lines):
    with open(os.path.join(OUT, name), "w") as f:
        f.write("\n".join(lines) + "\n")


# ---------------- E8 ----------------
LABEL = {"n=12500": "12.5k", "n=50000": "50k", "n=100000": "100k", "n=400000": "400k",
         "ttl=30": "TTL 30", "ttl=90": "TTL 90", "ttl=180": "TTL 180", "ttl=het": "TTL het.",
         "z=0": "$z=0$", "z=0.5": "$z=0.5$", "z=1": "$z=1$"}
ROWS = [("E2", "n=12500"), ("E2", "n=100000"), ("E2", "n=400000"), ("E3", "ttl=30"), ("E3", "ttl=180"),
        ("E4", "z=0"), ("E4", "z=0.5"), ("E4", "z=1")]
FILES = {"E2": "e2_escala", "E3": "e3_ttl", "E4": "e4_hubs"}
lines, csvrows = [], []
for e, p in ROWS:
    d = {}
    for sub in ("exp", "exp_dtree", "exp_hdt"):
        d.update({k: v for k, v in load(f"{R}/{sub}/{FILES[e]}.csv").items() if k[0] == e and k[1] == p})
    cells, best = [], {}
    for s in ("lct", "poec", "dtree", "hdt"):
        v = d.get((e, p, s, "thr"), [])
        ok = [x for x in v if x]
        best[s] = st.median(float(x["mops_s"]) for x in ok) if ok else None
        cells.append(fmt(best[s]) if ok else ("TO" if v else "--"))
    top = max((x for x in best.values() if x), default=None)
    cells = [f"\\textbf{{{c}}}" if best[s] == top else c for c, s in zip(cells, ("lct", "poec", "dtree", "hdt"))]
    lat = []
    for s in ("lct", "dtree", "hdt"):
        v = [x for x in d.get((e, p, s, "lat"), []) if x]
        lat.append(str(round(float(v[0]["risk_p99"]))) if v else "--")
    lines.append(f"{LABEL[p]} & " + " & ".join(cells) + " & " + " & ".join(lat) + r" \\ \hline")
    csvrows.append([e, p] + [best[s] for s in ("lct", "poec", "dtree", "hdt")])
write("e8.tex", lines)

# ---------------- E6 ----------------
p6 = f"{R}/exp/e6_bic_error.csv"
if os.path.exists(p6):
    g = collections.defaultdict(list)
    for r in csv.DictReader(open(p6)):
        z = r["carga"].split("zipf=")[1].split()[0].split("/")[-1]
        g[(int(r["rango"]), z)].append(r)
    zs = sorted({z for _, z in g}, key=float)
    lines = []
    for rg in sorted({k for k, _ in g}):
        cells = []
        for z in zs:
            v = g.get((rg, z), [])
            if not v:
                cells += ["--", "--"]
                continue
            cells += [fmt(st.median(float(x["precision"]) for x in v)), fmt(st.median(float(x["recall"]) for x in v))]
        lines.append(f"{rg} & " + " & ".join(cells) + r" \\ \hline")
    write("e6.tex", lines)
    with open(os.path.join(OUT, "e6.dat"), "w") as f:  # para la figura
        f.write("rango " + " ".join(f"p{z} r{z}" for z in zs) + "\n")
        for rg in sorted({k for k, _ in g}):
            vals = []
            for z in zs:
                v = g.get((rg, z), [])
                vals += ([st.median(float(x["precision"]) for x in v), st.median(float(x["recall"]) for x in v)]
                         if v else [float("nan")] * 2)
            f.write(f"{rg} " + " ".join(f"{x:.4f}" for x in vals) + "\n")

# ---------------- E7 ----------------
p7 = f"{R}/exp/e7_uniforme.csv"
if os.path.exists(p7):
    g = collections.defaultdict(list)
    for r in csv.reader(open(p7)):
        if r[0] == "rango" or len(r) < 10:
            continue
        n = r[2].split("acc=")[1].split()[0]
        g[(int(n), r[1])].append(float(r[7]))
    lines = []
    for n in sorted({k for k, _ in g}):
        vals = {s: (st.median(g[(n, s)]) if g.get((n, s)) else None) for s in ("lct", "poec", "dtree", "bic")}
        top = max(x for x in vals.values() if x)
        cells = [("\\textbf{%s}" % fmt(v) if v == top else fmt(v)) if v else "TO" for v in vals.values()]
        lines.append(f"{n // 1000}k & " + " & ".join(cells) + r" \\ \hline")
    write("e7.tex", lines)
print("ok")

# ---------------- E6b: error vs dispersión del TTL ----------------
p6b = f"{R}/exp/e6b_dispersion.csv"
if os.path.exists(p6b):
    g = collections.defaultdict(list)
    for r in csv.DictReader(open(p6b)):
        g[(float(r["spread"]), r["politica"])].append(r)
    lines = []
    for sp in sorted({k for k, _ in g}):
        ttl = f"{round(90 - 60 * sp)}/90/{round(90 + 90 * sp)}" if sp else "90/90/90"
        cells = []
        for pol in ("min", "med", "max"):
            v = g.get((sp, pol), [])
            if not v:
                cells += ["--", "--"]
                continue
            cells += [fmt(st.median(float(x["precision"]) for x in v)), fmt(st.median(float(x["recall"]) for x in v))]
        lines.append(f"{fmt(sp)} & {ttl} & " + " & ".join(cells) + r" \\ \hline")
    write("e6b.tex", lines)
    print("e6b ok")

# ---------------- E9: carga adversa ----------------
p9 = f"{R}/exp/e9_adversa.csv"
if os.path.exists(p9):
    rd = csv.reader(open(p9))
    h = next(rd)
    g, miss = collections.defaultdict(list), {}
    for r in rd:
        if len(r) < 10:
            miss[(int(r[0]), r[2])] = "TO" if "TIMEOUT" in r[3] else "omit."
            continue
        d = dict(zip(h, r))
        g[(int(d["L"]), d["estructura"])].append(d)
    lines = []
    for L in sorted({k for k, _ in list(g) + list(miss)}):
        def med(s, c):
            v = g.get((L, s))
            return st.median(float(x[c]) for x in v) if v else None
        cells = []
        for s in ("lct", "dtree", "hdt", "poec"):
            x = med(s, "mops_s")
            cells.append(fmt(x, 3) if x is not None else miss.get((L, s), "--"))
        for s in ("lct", "dtree", "hdt"):
            x, y = med(s, "risk_p99"), med(s, "risk_p999")
            cells.append(f"{x / 1000:.1f} / {y / 1000:.1f}" if x is not None else miss.get((L, s), "--"))
        for s in ("lct", "dtree", "hdt"):
            x = med(s, "adv_p99")
            cells.append(f"{x / 1e6:.1f}" if x is not None else miss.get((L, s), "--"))
        lines.append(f"{L // 1000}k & " + " & ".join(cells) + r" \\ \hline")
    write("e9.tex", lines)
    print("e9 ok")

# ---------------- E10: repetición secuencial ----------------
p10 = f"{R}/exp/e10_secuencial.csv"
if os.path.exists(p10):
    rd = csv.reader(open(p10))
    h = next(rd)
    g = collections.defaultdict(list)
    cases = []
    for r in rd:
        if r[0] not in cases:
            cases.append(r[0])
        if len(r) >= 10:
            g[(r[0], r[2])].append(dict(zip(h, r)))
    NAME = {"n=25000": "25k", "n=100000": "100k", "n=400000": "400k", "z=0.5": "$z=0.5$", "z=1": "$z=1$",
            "ttl=180": "TTL 180"}
    lines = []
    for c in cases:
        def med(s, col):
            v = g.get((c, s))
            return st.median(float(x[col]) for x in v) if v else None
        m = {s: med(s, "mops_s") for s in ("lct", "dtree", "hdt")}
        top = max(x for x in m.values() if x)
        cells = [("\\textbf{%s}" % fmt(m[s]) if m[s] == top else fmt(m[s])) if m[s] else "TO" for s in m]
        cells.append(fmt(m["dtree"] / m["lct"]) if m["dtree"] and m["lct"] else "--")
        for s in ("lct", "dtree", "hdt"):
            x, y = med(s, "risk_p99"), med(s, "risk_p999")
            cells.append(f"{x / 1000:.2f} / {y / 1000:.1f}" if x is not None else "--")
        for s in ("lct", "dtree", "hdt"):
            x = med(s, "adv_p99")
            cells.append(f"{x / 1e3:.1f}" if x is not None else "--")
        lines.append(f"{NAME.get(c, c)} & " + " & ".join(cells) + r" \\ \hline")
    write("e10.tex", lines)
    print("e10 ok")

# ---------------- E11: IEEE-CIS ----------------
p11 = f"{R}/exp/e11_ieee.csv"
if os.path.exists(p11):
    rd = csv.reader(open(p11))
    h = next(rd)
    g, miss = collections.defaultdict(list), {}
    for r in rd:
        if len(r) < 10:
            miss[(r[0], r[2])] = "TO"
            continue
        d = dict(zip(h, r))
        g[(d["variante"], d["estructura"])].append(d)
    NAME = {"fino": "Fina", "estricto": "Estricta", "hubs": "Con hubs"}
    lines = []
    for v in ("fino", "estricto", "hubs"):
        def med(s, c):
            x = g.get((v, s))
            return st.median(float(y[c]) for y in x) if x else None
        k = lambda x: f"{x / 1000:.1f}k" if x >= 1000 else f"{x:.0f}"
        comp = f"{k(med('lct', 'comp_p50'))} / {k(med('lct', 'comp_p99'))}"
        m = {s: med(s, "mops_s") for s in ("lct", "dtree", "hdt", "poec")}
        top = max(x for x in m.values() if x)
        cells = [("\\textbf{%s}" % fmt(m[s]) if m[s] == top else fmt(m[s])) if m[s] is not None else miss.get((v, s), "--")
                 for s in m]
        for s in ("lct", "dtree", "hdt"):
            cells.append(f"{med(s, 'risk_p99') / 1000:.2f} / {med(s, 'risk_p999') / 1000:.2f}")
        lines.append(f"{NAME[v]} & {comp} & " + " & ".join(cells) + r" \\ \hline")
    write("e11.tex", lines)
    print("e11 ok")

# ---------------- E12: JODIE ----------------
p12 = f"{R}/exp/e12_jodie.csv"
if os.path.exists(p12):
    rd = csv.reader(open(p12))
    h = next(rd)
    g, miss = collections.defaultdict(list), {}
    for r in rd:
        if len(r) < 10:
            miss[(r[0], r[2])] = "TO"
            continue
        d = dict(zip(h, r))
        g[(d["dataset"], d["estructura"])].append(d)
    lines = []
    for v, name in (("wikipedia", "Wikipedia"), ("reddit", "Reddit")):
        if (v, "lct") not in g:
            continue
        def med(s, c):
            x = g.get((v, s))
            return st.median(float(y[c]) for y in x) if x else None
        k = lambda x: f"{x / 1000:.1f}k" if x >= 1000 else f"{x:.0f}"
        comp = f"{k(med('lct', 'comp_p50'))} / {k(med('lct', 'comp_p99'))}"
        m = {s: med(s, "mops_s") for s in ("lct", "dtree", "hdt", "poec")}
        top = max(x for x in m.values() if x)
        cells = [("\\textbf{%s}" % fmt(m[s]) if m[s] == top else fmt(m[s])) if m[s] is not None else miss.get((v, s), "--")
                 for s in m]
        for s in ("lct", "dtree", "hdt"):
            cells.append(f"{med(s, 'risk_p99') / 1000:.2f} / {med(s, 'risk_p999') / 1000:.2f}")
        lines.append(f"{name} & {comp} & " + " & ".join(cells) + r" \\ \hline")
    write("e12.tex", lines)
    print("e12 ok")
