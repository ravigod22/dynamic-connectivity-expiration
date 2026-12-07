"""Convierte results/dataset_* en archivos para pgfplots (Data/ de la tesis).
Uso: python3 -I scripts/prep_dataset.py <results_dir> <data_dir>"""
import sys, csv, numpy as np
R, D = sys.argv[1], sys.argv[2]
def rows(p):
    with open(p) as f: return list(csv.DictReader(f))
# Evolución temporal: base y variantes de TTL.
for n in ["z025", "z025_u30", "z025_u90", "z025_u180"]:
    with open(f"{D}/cortes_{n}.csv", "w") as o:
        o.write("dia,vig,cmax,gig\n")
        for r in rows(f"{R}/dataset_{n}/cortes.csv"):
            o.write(f"{r['dia']},{int(r['aristas_vigentes'])/1000:.1f},{r['comp_max']},{float(r['frac_gigante'])*100:.2f}\n")
# Distribución de componentes y grados (copia directa).
import shutil
shutil.copy(f"{R}/dataset_z025/componentes_dia180.csv", f"{D}/componentes.csv")
for t in ["telefono", "dispositivo", "direccion"]:
    shutil.copy(f"{R}/dataset_z025/grados_{t}.csv", f"{D}/grados_{t}.csv")
# Estadística descriptiva y matriz de correlación de Pearson.
d = np.genfromtxt(f"{R}/dataset_z025/cuentas_dia180.csv", delimiter=",", names=True)
cols = d.dtype.names
X = np.vstack([d[c] for c in cols]).T
C = np.corrcoef(X.T)
with open(f"{D}/correlacion.dat", "w") as o:
    for i in range(len(cols)):
        for j in range(len(cols)):
            o.write(f"{j} {i} {C[i, j]:.2f}\n")
        o.write("\n")
with open(f"{D}/descriptiva.tex", "w") as o:
    for c in cols:
        v = d[c]
        o.write(f"{c.replace('_', ' ')} & {v.min():.0f} & {v.max():.0f} & {v.mean():.2f} & {v.std():.2f} & {np.median(v):.0f} & {np.percentile(v, 99):.0f}\\\\\n\\hline\n")
# Resumen de regímenes (promedio en régimen estacionario, día >= 195).
with open(f"{D}/regimenes.tex", "w") as o:
    for n, lab in [("z0", "Heterogéneo, sin hubs"), ("z025", "Heterogéneo, hubs moderados"),
                   ("z05", "Heterogéneo, hubs fuertes"), ("z025_u30", "Uniforme 30 días"),
                   ("z025_u90", "Uniforme 90 días"), ("z025_u180", "Uniforme 180 días")]:
        rr = [r for r in rows(f"{R}/dataset_{n}/cortes.csv") if int(r["dia"]) >= 195]
        vig = np.mean([int(r["aristas_vigentes"]) for r in rr]); cm = np.mean([int(r["comp_max"]) for r in rr])
        g = np.mean([float(r["frac_gigante"]) for r in rr]) * 100; p99 = np.mean([int(r["comp_p99"]) for r in rr])
        cms = f"{cm:,.0f}".replace(",", "\\,")
        o.write(f"{lab} & {vig/1000:.0f} mil & {p99:.0f} & {cms} & {g:.1f}\\,\\%\\\\\n\\hline\n")
# Sin salto de línea final: evita una fila vacía al hacer \\input dentro de tabular.
for f in ["descriptiva.tex", "regimenes.tex"]:
    t = open(f"{D}/{f}").read().rstrip("\n") + "%"
    open(f"{D}/{f}", "w").write(t)
print("ok")
