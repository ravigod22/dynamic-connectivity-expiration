#!/usr/bin/env bash
# E10: LCT vs D-Tree vs HDT sin otras cargas en la máquina (una corrida a la
# vez), con latencias de cola (p99.9 y máximo). Responde a la objeción de que
# D-Tree/HDT se midieron en paralelo con otros experimentos.
set -u
D=${1:-results/exp}; CORE=${2:-2}; TO=${3:-600}
F="$D/e10_secuencial.csv"
echo "caso,seed,$(./build/bench none synth accounts=10 --header | head -1)" > "$F"
run() { local caso=$1; shift
  for seed in 1 2 3; do for s in lct dtree hdt; do
    if out=$(timeout "$TO" taskset -c "$CORE" ./build/bench $s synth "$@" seed=$seed --latency); then echo "$caso,$seed,$out" >> "$F"
    else echo "$caso,$seed,$s,TIMEOUT>${TO}s" >> "$F"; fi
  done; done; }
for n in 25000 100000 400000; do run "n=$n" accounts=$n apps_per_day=$((n*3/100)) rings=$((n/500)) zipf_scale=0.25; done
for z in 0.5 1; do run "z=$z" zipf_scale=$z; done
run "ttl=180" zipf_scale=0.25 uniform_ttl_days=180
echo LISTO
