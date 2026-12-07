"""Resume results/exp/*.csv en tablas (.tex) y series (.csv) para la tesis.
Uso: python3 -I scripts/prep_results.py <results/exp> <Data/>"""
import csv, statistics as st, sys
from collections import defaultdict

R, D = sys.argv[1], sys.argv[2]
COLS = ["estructura", "carga", "vertices", "eventos", "ops", "seg", "mops_s", "ins_p50", "ins_p95", "ins_p99",
        "con_p50", "con_p95", "con_p99", "risk_p50", "risk_p95", "risk_p99", "comp_p50", "comp_p99", "comp_max",
        "rss_mb", "checksum", "gen_seg"]


def load(name):
    import os
    out = []
    if not os.path.exists(f"{R}/{name}"):
        return out
    with open(f"{R}/{name}") as f:
        rd = csv.reader(f)
        next(rd)
        for row in rd:
            e, p, s, m = row[:4]
            rec = {"exp": e, "param": p, "seed": int(s), "modo": m, "estructura": row[4]}
            if len(row) >= 4 + len(COLS):
                rec.update(dict(zip(COLS, row[4:])))
                rec["ok"] = True
            else:
                rec["ok"] = False
                rec["estado"] = row[5] if len(row) > 5 else "?"
            out.append(rec)
    return out


def num(x):
    return float(x)


def fmt_ns(v):
    v = float(v)
    if v >= 1e6: return f"{v/1e6:.1f}\\,ms"
    if v >= 1e3: return f"{v/1e3:.1f}\\,µs"
    return f"{v:.0f}\\,ns"


def thr_stats(rows, param, est):
    rs = [r for r in rows if r["param"] == param and r["estructura"] == est and r["modo"] == "thr"]
    ok = [num(r["mops_s"]) for r in rs if r["ok"]]
    if not ok:
        return None
    sd = st.stdev(ok) if len(ok) > 1 else 0.0
    return st.mean(ok), sd, len(ok)


def lat(rows, param, est):
    for r in rows:
        if r["param"] == param and r["estructura"] == est and r["modo"] == "lat":
            return r if r["ok"] else None
    return None


def timed_out(rows, param, est):
    return any(not r["ok"] for r in rows if r["param"] == param and r["estructura"] == est)


def cell_thr(rows, p, est):
    s = thr_stats(rows, p, est)
    if s is None:
        return "timeout" if timed_out(rows, p, est) else "--"
    m, sd, n = s
    return f"{m:.2f} $\\pm$ {sd:.2f}"


def write(name, text):
    with open(f"{D}/{name}", "w") as f:
        f.write(text.rstrip("\n") + "%")


def checks(rows):
    """Pares (param, seed) con checksums distintos entre estructuras exactas."""
    by = defaultdict(dict)
    for r in rows:
        if r["ok"] and r["estructura"] != "none":
            by[(r["param"], r["seed"], r["modo"])][r["estructura"]] = r["checksum"]
    total = sum(1 for v in by.values() if len(v) >= 2)
    bad = [k for k, v in by.items() if len(set(v.values())) > 1]
    return total, bad


summary = []

# ---- E1 ----
e1 = load("e1_exactitud.csv")
t = []
for z in ["0", "0.25", "0.5", "1"]:
    p = f"z={z}"
    for s in (1, 2, 3):
        rr = {r["estructura"]: r for r in e1 if r["param"] == p and r["seed"] == s and r["ok"]}
        if not rr: continue
        cs = {k: v["checksum"] for k, v in rr.items()}
        same = "Sí" if len(set(cs.values())) == 1 and len(cs) == 3 else ("No" if len(cs) == 3 else "incompleto")
        seg = lambda k: f"{num(rr[k]['seg']):.2f}" if k in rr else "--"
        comp = rr.get("lct", rr.get("poec"))
        t.append(f"{z} & {s} & {comp['ops'] if comp else '--'} & {seg('lct')} & {seg('poec')} & {seg('oracle')} & {same}\\\\\n\\hline")
write("e1.tex", "\n".join(t))
tot, bad = checks(e1)
summary.append(f"E1: {tot} grupos comparables, discrepancias: {bad}")

# ---- E2 ----
e2 = load("e2_escala.csv")
# Memoria de la estructura: RSS actual al final menos RSS antes de construirla
# (results/exp/e2m_memoria.csv). El pico de RSS no sirve: lo fija el generador.
mem = {}
with open(f"{R}/e2m_memoria.csv") as f:
    for r in csv.DictReader(f):
        mem[(int(r["n"]), r["estructura"])] = float(r["est_mb"])
ns = [12500, 25000, 50000, 100000, 200000, 400000]
t, ser = [], ["n,lct,lct_sd,poec,poec_sd,lct_risk99,poec_risk99,lct_ins99,poec_ins99,lct_mem,poec_mem"]
for n in ns:
    p = f"n={n}"
    base = [r for r in e2 if r["param"] == p and r["estructura"] == "none" and r["ok"]]
    if not base: continue
    b = num(base[0]["rss_mb"])
    vals = {}
    for est in ("lct", "poec"):
        s = thr_stats(e2, p, est)
        L = lat(e2, p, est)
        vals[est] = (s, L, mem.get((n, est)))
    orc = [r for r in e2 if r["param"] == p and r["estructura"] == "oracle"]
    orc_s = ("--" if not orc else (f"{num(orc[0]['seg']):.0f}\\,s" if orc[0]["ok"] else "$>$300\\,s"))
    def g(est, i):
        return vals[est][i]
    t.append(f"{n//1000 if n % 1000 == 0 else n/1000:g}k & {base[0]['vertices']} & {cell_thr(e2, p, 'lct')} & {cell_thr(e2, p, 'poec')} & "
             f"{(g('lct',2) or 0):.0f} & {(g('poec',2) or 0):.0f} & {orc_s}\\\\\n\\hline")
    if g("lct", 0) and g("poec", 0):
        Ll, Lp = g("lct", 1), g("poec", 1)
        ser.append(f"{n},{g('lct',0)[0]:.3f},{g('lct',0)[1]:.3f},{g('poec',0)[0]:.3f},{g('poec',0)[1]:.3f},"
                   f"{Ll['risk_p99'] if Ll else ''},{Lp['risk_p99'] if Lp else ''},{Ll['ins_p99'] if Ll else ''},{Lp['ins_p99'] if Lp else ''},"
                   f"{g('lct',2):.1f},{g('poec',2):.1f}")
write("e2.tex", "\n".join(t))
open(f"{D}/e2.csv", "w").write("\n".join(ser) + "\n")
tot, bad = checks(e2)
summary.append(f"E2: {tot} grupos comparables, discrepancias: {bad}")
cvs = []
for exp_rows in (e2,):
    for p in {r["param"] for r in exp_rows}:
        for est in ("lct", "poec"):
            s = thr_stats(exp_rows, p, est)
            if s and s[2] > 1: cvs.append(s[1] / s[0] * 100)
summary.append(f"E2 CV throughput: max {max(cvs):.1f}% media {st.mean(cvs):.1f}%" if cvs else "E2 CV: --")


def lat_table(rows, params, labels, name):
    t = []
    for p, lab in zip(params, labels):
        for est, en in (("lct", "LCT"), ("poec", "POEC")):
            L = lat(rows, p, est)
            thr = cell_thr(rows, p, est)
            if L:
                t.append(f"{lab} & {en} & {thr} & {fmt_ns(L['ins_p50'])} / {fmt_ns(L['ins_p99'])} & "
                         f"{fmt_ns(L['con_p50'])} / {fmt_ns(L['con_p99'])} & {fmt_ns(L['risk_p50'])} / {fmt_ns(L['risk_p99'])} & {L['comp_p99']}\\\\\n\\hline")
            else:
                t.append(f"{lab} & {en} & {thr} & \\multicolumn{{4}}{{c|}}{{timeout ($>$300\\,s)}}\\\\\n\\hline")
    write(name, "\n".join(t))


# ---- E3 ----
e3 = load("e3_ttl.csv")
P3 = ["ttl=het", "ttl=30", "ttl=90", "ttl=180"]
lat_table(e3, P3, ["Heterogéneo", "Unif. 30", "Unif. 90", "Unif. 180"], "e3.tex")
tot, bad = checks(e3)
summary.append(f"E3: {tot} grupos comparables, discrepancias: {bad}")

# ---- E4 ----
e4 = load("e4_hubs.csv")
zs = ["0", "0.25", "0.4", "0.5", "0.75", "1"]
lat_table(e4, [f"z={z}" for z in zs], zs, "e4.tex")
ser = ["z,lct,poec,lct_risk99,poec_risk99,lct_con99,poec_con99,comp99"]
for z in zs:
    p = f"z={z}"
    sl, sp = thr_stats(e4, p, "lct"), thr_stats(e4, p, "poec")
    Ll, Lp = lat(e4, p, "lct"), lat(e4, p, "poec")
    if not sl and not sp: continue
    ser.append(f"{z},{sl[0] if sl else 'nan'},{sp[0] if sp else 'nan'},{Ll['risk_p99'] if Ll else 'nan'},"
               f"{Lp['risk_p99'] if Lp else 'nan'},{Ll['con_p99'] if Ll else 'nan'},{Lp['con_p99'] if Lp else 'nan'},{Ll['comp_p99'] if Ll else 'nan'}")
open(f"{D}/e4.csv", "w").write("\n".join(ser) + "\n")
tot, bad = checks(e4)
summary.append(f"E4: {tot} grupos comparables, discrepancias: {bad}")

# ---- E5 ----
e5 = load("e5_mezcla.csv")
qs = ["0", "0.001", "0.01", "0.1", "1"]
for z in ["0.25", "0.5"]:
    ser = ["q,lct,lct_sd,poec,poec_sd"]
    for q in qs:
        p = f"z={z};q={q}"
        sl, sp = thr_stats(e5, p, "lct"), thr_stats(e5, p, "poec")
        qq = q if q != "0" else "0.0001"  # eje logarítmico: q=0 se dibuja en 1e-4
        ser.append(f"{qq},{sl[0] if sl else 'nan'},{sl[1] if sl else 'nan'},{sp[0] if sp else 'nan'},{sp[1] if sp else 'nan'}")
    open(f"{D}/e5_z{z.replace('.', '')}.csv", "w").write("\n".join(ser) + "\n")
t = []
for q in qs:
    cells = []
    for z in ["0.25", "0.5"]:
        p = f"z={z};q={q}"
        cells += [cell_thr(e5, p, "lct"), cell_thr(e5, p, "poec")]
    t.append(f"{q} & " + " & ".join(cells) + "\\\\\n\\hline")
write("e5.tex", "\n".join(t))
tot, bad = checks(e5)
summary.append(f"E5: {tot} grupos comparables, discrepancias: {bad}")

print("\n".join(summary))
