#!/bin/sh
# Desktop checks, in parallel: core tests, tempo accuracy, streaming, scripted UI
# screenshots and random input. Usage: tools/host/run.sh <output folder>
set -e
cd "$(dirname "$0")/../.."
SRC=$PWD; mkdir -p "$1"; OUT=$(cd "$1" && pwd)
FLAGS="-std=c++20 -Wall -Wextra -O2 -g -fsanitize=address,undefined"
build() { out=$1; shift; clang++ $FLAGS "$@" -o "$OUT/$out"; }
build test_core tools/host/test_core.cpp source/core/*.cpp & A=$!
build shots_bin -DCHIPWAVE_ROOT='"sd"' -DFIXTURES="\"$SRC/tools/host/fixtures\"" tools/host/shots.cpp source/core/*.cpp source/ui/*.cpp source/platform/storage.cpp -lz & B=$!
build test_audio -Itools/host/fake3ds tools/host/test_audio.cpp source/platform/audio.cpp source/core/*.cpp & C=$!
build test_updater -Itools/host/fakenet tools/host/test_updater.cpp source/platform/updater.cpp source/platform/storage.cpp source/core/*.cpp -lcurl & D=$!
wait $A; wait $B; wait $C; wait $D
rm -rf "$OUT"/run-ui "$OUT"/run-ui2 "$OUT"/run-ui3 "$OUT"/run-ui4 "$OUT"/run-[1-4] "$OUT"/run-up1 "$OUT"/run-up2 "$OUT"/*.log "$OUT"/shots/*.png # simulated SD cards from a previous run
mkdir -p "$OUT/run-ui" "$OUT/run-ui2" "$OUT/run-ui3" "$OUT/run-ui4" "$OUT/shots"
PIDS=""
"$OUT/test_core" "$OUT" > "$OUT/1-core.log" 2>&1 & PIDS="$PIDS $!"
"$OUT/test_core" "$OUT" --sharing > "$OUT/1-sharing.log" 2>&1 & PIDS="$PIDS $!"
"$OUT/test_core" "$OUT" --generators > "$OUT/1-generators.log" 2>&1 & PIDS="$PIDS $!"
for t in 60 97 120 133 180; do
	"$OUT/test_core" "$OUT" --tempo $t > "$OUT/2-tempo$t.log" 2>&1 & PIDS="$PIDS $!"
done
"$OUT/test_core" "$OUT" --tempo 113 7 > "$OUT/2-tempo-swing.log" 2>&1 & PIDS="$PIDS $!"
mkdir -p "$OUT/run-up1" "$OUT/run-up2"
(cd "$OUT/run-up1" && ../test_updater > ../4-update3dsx.log 2>&1) & PIDS="$PIDS $!"
(cd "$OUT/run-up2" && ../test_updater cia > ../4-updatecia.log 2>&1) & PIDS="$PIDS $!"
(cd "$OUT/run-ui" && ../shots_bin ../shots > ../4-ui.log 2>&1) & PIDS="$PIDS $!"
(cd "$OUT/run-ui2" && ../shots_bin ../shots --part2 > ../4-ui2.log 2>&1) & PIDS="$PIDS $!"
(cd "$OUT/run-ui3" && ../shots_bin ../shots --part3 > ../4-ui3.log 2>&1) & PIDS="$PIDS $!"
(cd "$OUT/run-ui4" && ../shots_bin ../shots --part4 > ../4-ui4.log 2>&1) & PIDS="$PIDS $!"
rm -rf "$OUT/run-ui5"; mkdir -p "$OUT/run-ui5"
(cd "$OUT/run-ui5" && ../shots_bin ../shots --lesson > ../4-ui5.log 2>&1) & PIDS="$PIDS $!"
rm -rf "$OUT/run-ui6"; mkdir -p "$OUT/run-ui6"
(cd "$OUT/run-ui6" && ../shots_bin ../shots --projects > ../4-ui6.log 2>&1) & PIDS="$PIDS $!"
rm -rf "$OUT/run-ui7"; mkdir -p "$OUT/run-ui7"
(cd "$OUT/run-ui7" && ../shots_bin ../shots --songcraft > ../4-ui7.log 2>&1) & PIDS="$PIDS $!"
rm -rf "$OUT/run-ui8"; mkdir -p "$OUT/run-ui8"
(cd "$OUT/run-ui8" && ../shots_bin ../shots --moves > ../4-ui8.log 2>&1) & PIDS="$PIDS $!"
rm -rf "$OUT/run-ui9"; mkdir -p "$OUT/run-ui9"
(cd "$OUT/run-ui9" && ../shots_bin ../shots --help > ../4-ui9.log 2>&1) & PIDS="$PIDS $!"
rm -rf "$OUT/run-ui10"; mkdir -p "$OUT/run-ui10"
(cd "$OUT/run-ui10" && ../shots_bin ../shots --select > ../4-ui10.log 2>&1) & PIDS="$PIDS $!"
for b in 90 120 150 175; do # a player with uneven timing, recorded in JAM
	rm -rf "$OUT/run-p$b"; mkdir -p "$OUT/run-p$b"
	(cd "$OUT/run-p$b" && ../shots_bin . --player $b > ../6-player$b.log 2>&1) & PIDS="$PIDS $!"
done
for s in 1 2 3 4; do
	mkdir -p "$OUT/run-$s"
	(cd "$OUT/run-$s" && ../shots_bin --monkey $s 15000 > ../5-monkey$s.log 2>&1) & PIDS="$PIDS $!"
done
FAIL=0
for p in $PIDS; do wait $p || FAIL=1; done
"$OUT/test_audio" > "$OUT/3-audio.log" 2>&1 || FAIL=1 # plays in real time, so it gets the computer to itself
cat "$OUT"/[1-6]-*.log
[ $FAIL = 0 ] && echo "ALL GOOD" || { echo "FAILURES"; exit 1; }
