#!/usr/bin/env bash
# Barrido de intensidad de hubs (zipf_scale): LCT vs POEC-exp.
# Uso: scripts/sweep_hubs.sh [salida.csv] [timeout_seg]
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-results/sweep_hubs.csv}
TO=${2:-600}
Q="accounts=100000 days=365 apps_per_day=3000"
make -s build/bench
mkdir -p "$(dirname "$OUT")"
./build/bench lct synth $Q zipf_scale=0 --latency --header | head -1 > "$OUT"
for z in 0 0.1 0.2 0.25 0.3 0.4 0.5 1; do
  for s in lct poec; do
    timeout "$TO" ./build/bench "$s" synth $Q zipf_scale=$z --latency >> "$OUT" || echo "$s z=$z: timeout (${TO}s)" >&2
  done
done
echo "escrito $OUT"
