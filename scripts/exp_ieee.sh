#!/usr/bin/env bash
# E11: IEEE-CIS (Kaggle) con TTL impuesto. Requiere las cargas generadas por
# scripts/prep_ieee.py en data/raw/ (no versionadas: el dataset no se redistribuye).
# Tres variantes: fino (solo dispositivo), estricto (tarjeta + dispositivo),
# hubs (+ dominio de email). Tres repeticiones, una corrida a la vez.
set -u
D=${1:-results/exp}; CORE=${2:-2}; TO=${3:-600}
F="$D/e11_ieee.csv"
echo "variante,rep,$(./build/bench none synth accounts=10 --header | head -1)" > "$F"
for v in fino estricto hubs; do
  W=data/raw/ieee_$v.txt
  for rep in 1 2 3; do for s in lct dtree hdt poec; do
    if [ "$s" = poec ] && [ "$v" != fino ]; then
      [ "$rep" = 1 ] && echo "$v,$rep,poec,OMITIDO(timeout >600s en la corrida exploratoria)" >> "$F"; continue; fi
    if out=$(timeout "$TO" taskset -c "$CORE" ./build/bench $s file "$W" --latency); then echo "$v,$rep,$out" >> "$F"
    else echo "$v,$rep,$s,TIMEOUT>${TO}s" >> "$F"; fi
  done; done
done
echo LISTO
