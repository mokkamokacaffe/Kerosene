#!/usr/bin/env bash
# Run this example through the real addon loader in the Linux simulator.
set -euo pipefail
cd "$(dirname "$0")/../../tests/sim"
db=${1:-"${VICEHOOK:-../../../vicehook}/data/natives-1794606036.json"}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
python3 gen_native_db.py "$db"
g++ -std=c++17 -O0 -w -DKEROSENE_SIM_EXAMPLE='"vehicle_windows.inc"' -Ishim -I../../sdk/vicehook/inc -I../../include -I../../src \
    sim.cpp *_test.cpp ../../src/*.cpp ../../examples/vehicle-windows/vehicle_windows.cpp -o "$tmp/sim"
unset KEROSENE_SIM_LAYER
for scenario in normal missing larp; do
    if [[ $scenario == larp ]]; then export KEROSENE_SIM_LAYER=larp; fi
    root="$tmp/$scenario"
    mkdir -p "$root/mods/Kerosene"
    cp -r ../../data/. "$root/mods/Kerosene/"
    echo "Vehicle Windows ($scenario)"
    KEROSENE_SIM_ROOT="$root/" KEROSENE_SIM_EXAMPLE_CASE="$scenario" "$tmp/sim"
done
