#!/usr/bin/env bash
# Experimentos E1-E5 del capítulo de resultados. Un núcleo fijo (taskset),
# ejecución secuencial, timeout por corrida. Cada fila: exp,param,seed,modo,<fila de bench>.
# Uso: scripts/experiments.sh [dir_salida] [nucleo] [timeout_seg] ["E1 E2 ..."]
set -uo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-results/exp}
CORE=${2:-2}
TO=${3:-300}
EXPS=${4:-"E1 E2 E3 E4 E5"}  # subconjunto de experimentos a correr
STS=${STS:-"lct poec"}   # estructuras a medir (p. ej. STS=dtree para añadir solo D-Tree)
BASE=${BASE:-1}           # 0: omite oráculo y "none" (ya medidos)
want() { [[ " $EXPS " == *" $1 "* ]]; }
make -s build/bench
mkdir -p "$OUT"
HDR="exp,param,seed,modo,$(./build/bench none synth accounts=100 days=1 --header | head -1)"

run() {  # run <archivo> <exp> <param> <seed> <modo:thr|lat> <estructura> <args...>
  local f=$1 e=$2 p=$3 s=$4 m=$5 st=$6; shift 6
  local flag=""; [ "$m" = lat ] && flag=--latency
  local key="$f|$e|$p|$st" row
  if [[ " ${SKIP:-} " == *" $key "* ]]; then echo "$e,$p,$s,$m,$st,OMITIDO(timeout previo)" >> "$f"; return; fi
  if row=$(timeout "$TO" taskset -c "$CORE" ./build/bench "$st" synth "$@" seed="$s" $flag); then
    echo "$e,$p,$s,$m,$row" >> "$f"
  else
    echo "$e,$p,$s,$m,$st,TIMEOUT>${TO}s" >> "$f"
    SKIP="${SKIP:-} $key"
  fi
}

# E1: exactitud. Las tres estructuras deben dar el mismo checksum.
if want E1; then
F=$OUT/e1_exactitud.csv; echo "$HDR" > "$F"
for z in 0 0.25 0.5 1; do for s in 1 2 3; do for st in $STS $([ "$BASE" = 1 ] && echo oracle); do
  run "$F" E1 "z=$z" $s thr $st accounts=5000 apps_per_day=150 zipf_scale=$z rings=20
done; done; done

fi
# E2: escala (TTL heterogéneo, hubs moderados). Solicitudes/día = 3% de las cuentas.
if want E2; then
F=$OUT/e2_escala.csv; echo "$HDR" > "$F"
for n in 12500 25000 50000 100000 200000 400000; do
  apd=$((n * 3 / 100)); rings=$((n / 500))
  [ "$BASE" = 1 ] && run "$F" E2 "n=$n" 1 thr none accounts=$n apps_per_day=$apd zipf_scale=0.25 rings=$rings
  for s in 1 2 3; do for st in $STS; do
    run "$F" E2 "n=$n" $s thr $st accounts=$n apps_per_day=$apd zipf_scale=0.25 rings=$rings
  done; done
  for st in $STS; do run "$F" E2 "n=$n" 1 lat $st accounts=$n apps_per_day=$apd zipf_scale=0.25 rings=$rings; done
  if [ "$BASE" = 1 ] && [ "$n" -le 25000 ]; then run "$F" E2 "n=$n" 1 thr oracle accounts=$n apps_per_day=$apd zipf_scale=0.25 rings=$rings; fi
done

fi
# E3: heterogeneidad de TTL (100k cuentas, hubs moderados).
if want E3; then
F=$OUT/e3_ttl.csv; echo "$HDR" > "$F"
for ttl in het 30 90 180; do
  extra=""; [ "$ttl" != het ] && extra="uniform_ttl_days=$ttl"
  for s in 1 2 3; do for st in $STS; do run "$F" E3 "ttl=$ttl" $s thr $st zipf_scale=0.25 $extra; done; done
  for st in $STS; do run "$F" E3 "ttl=$ttl" 1 lat $st zipf_scale=0.25 $extra; done
done

fi
# E4: intensidad de hubs (tamaño de la componente gigante).
if want E4; then
F=$OUT/e4_hubs.csv; echo "$HDR" > "$F"
for z in 0 0.25 0.4 0.5 0.75 1; do
  for s in 1 2 3; do for st in $STS; do run "$F" E4 "z=$z" $s thr $st zipf_scale=$z; done; done
  for st in $STS; do run "$F" E4 "z=$z" 1 lat $st zipf_scale=$z; done
done

fi
# E5: mezcla de operaciones (fracción de solicitudes que consultan RIESGO).
if want E5; then
F=$OUT/e5_mezcla.csv; echo "$HDR" > "$F"
for z in 0.25 0.5; do for q in 0 0.001 0.01 0.1 1; do
  for s in 1 2 3; do for st in $STS; do run "$F" E5 "z=$z;q=$q" $s thr $st zipf_scale=$z q_risk=$q; done; done
done; done
fi
echo "listo: $OUT"
