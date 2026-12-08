#!/usr/bin/env bash
# E6b: error de BIC vs dispersión del TTL (H5). TTL_j = 90 + s(TTL_j - 90).
# Rango = TTL mínimo, 90 (medio) y TTL máximo de cada dispersión.
set -u
D=${1:-results/exp}; CORE=${2:-7}
F="$D/e6b_dispersion.csv"
echo "spread,politica,$(./build/bic_error range_days=1 accounts=10 --header | head -1)" > "$F"
for sp in 0 0.25 0.5 0.75 1; do
  mn=$(python3 -c "print(round(90-60*$sp))"); mx=$(python3 -c "print(round(90+90*$sp))")
  for seed in 1 2; do
    for pol in min:$mn med:90 max:$mx; do
      out=$(taskset -c "$CORE" ./build/bic_error range_days=${pol#*:} accounts=25000 apps_per_day=750 rings=50 zipf_scale=0.5 ttl_spread=$sp seed=$seed)
      echo "$sp,${pol%%:*},$out" >> "$F"
    done
  done
done
echo LISTO
