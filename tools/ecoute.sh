#!/bin/sh
# Spectrolite Delay - listening renders in build/ecoute/ (after ./build.sh).
# Sources: the Kick preset of Thumpsten (../thumpsten_vst3/build/render, if there) and a synthetic
# loop at 140 BPM (tools/boucle.py).  CPUS=0: on these processors (taskset -c).
# Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
RUN=${CPUS:+taskset -c $CPUS}
mkdir -p build/ecoute
cd build/ecoute
R="$RUN ../render"
[ -f src_boucle.wav ] || $RUN python3 ../../tools/boucle.py src_boucle.wav
if [ ! -f src_kick.wav ] && [ -x ../../../thumpsten_vst3/build/render ]; then
    $RUN ../../../thumpsten_vst3/build/render src_kick.wav
fi
if [ -f src_kick.wav ]; then
    echo "-- 1 kick, zap (lows late, 0-40 ms)"
    $R -r 50 -c "delay=0:0.8:0 0.6667:0:0 1:0:0|feedback=0:0:0 1:0:0" -m 1 src_kick.wav 1_kick_zap.wav
    echo "-- 2 kick, highs late (0-40 ms)"
    $R -r 50 -c "delay=0:0:0 0.4:0:0 1:0.8:0|feedback=0:0:0 1:0:0" -m 1 src_kick.wav 2_kick_aigus_retard.wav
fi
echo "-- 3 loop, rain (highs first: 100 ms highs, 600 ms lows), feedback 0.5"
$R -c "delay=0:0.6:0 1:0.1:0|feedback=0:0.5263:0 1:0.5263:0" -m 0.45 src_boucle.wav 3_boucle_pluie.wav
echo "-- 4 loop, rise (lows first)"
$R -c "delay=0:0.1:0 1:0.6:0|feedback=0:0.5263:0 1:0.5263:0" -m 0.45 src_boucle.wav 4_boucle_montee.wav
echo "-- 5 loop, bands on the tempo (lows 1/4, mids 1/2, highs 3/4 beat), smooth 0.15 octave"
$R -b 140 -B 1 -c "delay=0:0.25:0 0.466:0.25:0 0.476:0.5:0 0.667:0.5:0 0.677:0.75:0 1:0.75:0|feedback=0:0.58:0 1:0.58:0" \
   -s 0.15 -m 0.45 src_boucle.wav 5_boucle_bandes_tempo.wav
echo "-- 6 impulse response of a chirp 0.4-0.05 s, feedback 0.6"
$R -c "delay=0:0.4:0 1:0.05:0|feedback=0:0.63:0 1:0.63:0" -i 6_reponse_chirp.wav

# phrases of Hardstyle Forge (150 BPM), dry (00) then through the delay: series DIR SOURCE
series()
{
    mkdir -p "$1"
    cp "$2" "$1/00_sec.wav" 2>/dev/null || true
    (
    cd "$1"
    S=00_sec.wav
    R="$RUN ../../render"
    RAIN="delay=0:0.6:0 1:0.1:0|feedback=0:0.5263:0 1:0.5263:0"
    BANDS="delay=0:0.25:0 0.466:0.25:0 0.476:0.5:0 0.667:0.5:0 0.677:0.75:0 1:0.75:0|feedback=0:0.58:0 1:0.58:0"
    $R -c "" -m 0.4 $S 01_default.wav
    $R -c "$RAIN" -m 0.45 $S 02_rain_down.wav
    $R -c "delay=0:0.1:0 1:0.6:0|feedback=0:0.5263:0 1:0.5263:0" -m 0.45 $S 03_rise_up.wav
    $R -b 150 -B 1 -s 0.15 -c "$BANDS" -m 0.45 $S 04_tempo_bands_150.wav
    $R -b 150 -B 2 -g 0.25 -s 0.1 -c "$RAIN" -m 0.45 $S 05_rain_down_tempo.wav
    $R -s 0.3 -c "delay=0:0.25:0 1:0.25:0|feedback=0:0.2:0 0.566:0.4:0 1:0.9:0|level=0:0.818:0 0.566:0.90909:0 1:0.90909:0" \
       -m 0.4 $S 06_long_highs.wav
    $R -r 200 -c "delay=0:1:0.6 0.8:0:0 1:0:0|feedback=0:0.3:0 1:0.3:0" -m 0.6 $S 07_laser.wav
    )
}
# lead: lead.txt, NEON LEAD, PLUCK 0 (a render of the bank's listening); pluck: pluck.txt, PLUCK 01 Saw
FORGE=../../../vital_hardstyle_presets
if [ -f "$FORGE/ecoute/tour25/neon/01_PLUCK_0_lead.wav" ]; then
    echo "-- lead phrase"
    series lead "$FORGE/ecoute/tour25/neon/01_PLUCK_0_lead.wav"
fi
if [ -d "$FORGE/presets" ]; then
    echo "-- pluck phrase"
    mkdir -p pluck
    [ -f pluck/00_sec.wav ] || $RUN python3 ../../tools/phrase_pluck.py pluck/00_sec.wav
    series pluck pluck/00_sec.wav
fi
