#!/usr/bin/env bash
# E12: JODIE (Wikipedia y, si está descargado, Reddit) con TTL impuesto por
# popularidad del ítem. Requiere data/raw/jodie_<ds>.txt generado con
# scripts/prep_jodie.py. Tres repeticiones, una corrida a la vez.
set -u
D=${1:-results/exp}; CORE=${2:-2}; TO=${3:-600}
F="$D/e12_jodie.csv"
echo "dataset,rep,$(./build/bench none synth accounts=10 --header | head -1)" > "$F"
for ds in wikipedia reddit; do
  W=data/raw/jodie_$ds.txt; [ -f "$W" ] || continue
  for rep in 1 2 3; do for s in lct dtree hdt poec; do
    if out=$(timeout "$TO" taskset -c "$CORE" ./build/bench $s file "$W" --latency); then echo "$ds,$rep,$out" >> "$F"
    else echo "$ds,$rep,$s,TIMEOUT>${TO}s" >> "$F"; [ $s = poec ] && SKIP_POEC=1; fi
  done; done
done
echo LISTO
