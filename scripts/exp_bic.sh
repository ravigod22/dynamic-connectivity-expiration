#!/usr/bin/env bash
# E6: error de BIC con TTL heterogéneo (precisión/recall vs rango).
# E7: rendimiento con TTL uniforme y tiempo en días (modelo exacto de BIC):
#     LCT, POEC, D-Tree y BIC, solo CONECTADOS (q_risk=0).
set -u
D=${1:-results/exp}; CORE=${2:-2}; TO=${3:-600}
mkdir -p "$D"
E6="$D/e6_bic_error.csv"; E7="$D/e7_uniforme.csv"
./build/bic_error range_days=1 accounts=10 --header | head -1 > "$E6"
for z in 0 0.25 0.5; do for seed in 1 2 3; do for r in 30 60 90 120 150 180; do
  taskset -c "$CORE" ./build/bic_error range_days=$r accounts=50000 apps_per_day=1500 rings=100 zipf_scale=$z seed=$seed >> "$E6"
done; done; done
./build/bench none synth accounts=10 --header | head -1 | sed 's/^/rango,/' > "$E7"
for n in 25000 50000 100000 200000 400000; do apd=$((n*3/100)); for seed in 1 2 3; do
  for s in lct poec dtree bic; do
    out=$(timeout "$TO" taskset -c "$CORE" ./build/bench $s synth accounts=$n apps_per_day=$apd rings=$((n/500)) zipf_scale=0.25 uniform_ttl_days=90 time_quantum=86400 q_risk=0 seed=$seed range_days=90 --latency) && echo "90,$out" >> "$E7" || echo "90,$s,TIMEOUT n=$n seed=$seed" >> "$E7"
  done
done; done
echo LISTO
