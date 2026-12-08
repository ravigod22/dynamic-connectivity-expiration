#!/usr/bin/env bash
# E9: carga adversa (camino largo) para D-Tree; LCT, D-Tree, HDT y POEC.
set -u
D=${1:-results/exp}; CORE=${2:-6}; TO=${3:-600}; TMP=${4:-/tmp}
F="$D/e9_adversa.csv"
echo "L,seed,$(./build/bench none synth accounts=10 --header | head -1)" > "$F"
for L in 20000 100000 400000; do for seed in 1 2 3; do
  W="$TMP/adv_${L}_${seed}.txt"; python3 scripts/gen_adversarial.py $L 120 "$W" $seed
  for s in lct dtree hdt poec; do
    if out=$(timeout "$TO" taskset -c "$CORE" ./build/bench $s file "$W" --latency); then echo "$L,$seed,$out" >> "$F"
    else echo "$L,$seed,$s,TIMEOUT>${TO}s" >> "$F"; fi
  done
  rm -f "$W"
done; done
echo LISTO
