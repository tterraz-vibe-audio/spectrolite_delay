#!/bin/sh
# Spectrolite Delay - build everything from Linux.
#   ./build.sh            tests of the response and of the convolution (strict options, then those
#                         of DPF), tools (build/render), plugin for Windows (VST3, CLAP) and Linux
#                         (VST3, CLAP, LV2), end-to-end check of the CLAP plugin (build/clap_check),
#                         Windows installer (installer/spectrolite.nsi, if makensis is there)
#   ./build.sh tests      tests and tools only
#   ./build.sh windows    tests, tools, Windows only
#   BENCH=1 ./build.sh    also the time to build a few responses
#   CPUS=0 ./build.sh     everything on these processors (taskset -c)
#   JOBS=7 ./build.sh     parallel compilation of the plugin (default 1)
# VST3 validator: tools/validate_vst3.sh (SDK of Noise Padifier).
# Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
RUN=${CPUS:+taskset -c $CPUS}
mkdir -p build
WARN="-Wall -Wextra"
FAST="-O3 -ffast-math -mtune=generic -msse -msse2 -mfpmath=sse"   # options DPF gives the plugin
BENCH_ARG=${BENCH:+--bench}

echo "== Response and convolution tests, strict floating point"
$RUN gcc -O2 -c plugin/pffft/pffft.c -o build/pffft.o
$RUN g++ -O2 -std=gnu++17 $WARN -Iplugin tests/test_ir.cpp build/pffft.o -o build/test_ir -lpthread
$RUN ./build/test_ir
echo "== Response and convolution tests, options of the plugin (-O3 -ffast-math, C++11 like DPF)"
$RUN gcc $FAST -c plugin/pffft/pffft.c -o build/pffft_fast.o
$RUN g++ $FAST -std=gnu++11 $WARN -Iplugin tests/test_ir.cpp build/pffft_fast.o -o build/test_ir_fast -lpthread
$RUN ./build/test_ir_fast $BENCH_ARG
echo "== Preferences and user presets tests (in an empty temporary home)"
$RUN g++ -O2 -std=gnu++11 $WARN -Iplugin tests/test_prefs.cpp -o build/test_prefs
$RUN g++ -O2 -std=gnu++11 $WARN -Iplugin tests/test_user_presets.cpp -o build/test_user_presets
PREFS_HOME=$(mktemp -d)
env -u XDG_CONFIG_HOME HOME="$PREFS_HOME" $RUN ./build/test_prefs
env -u XDG_CONFIG_HOME HOME="$PREFS_HOME" $RUN ./build/test_user_presets
rm -r "${PREFS_HOME:?}"

echo "== Tools"
$RUN g++ -O2 -std=gnu++17 $WARN -Iplugin tools/render.cpp build/pffft.o -o build/render -lpthread
ls build/render
[ "$1" = tests ] && exit 0

JOBS=${JOBS:-1}
[ -d dpf/dgl ] || git clone --recursive https://github.com/DISTRHO/DPF.git dpf
# DPF version used and tested (that of the other plugins); local fixes in patches/ (applied once)
git -C dpf checkout -q 4238e1c7f0351bbe488d79f0899c540543ac7583 2>/dev/null || true
for p in patches/*.patch; do
    git -C dpf apply --reverse --check "../$p" 2>/dev/null || git -C dpf apply "../$p"
done

echo "== Windows (MinGW-w64)"
$RUN make -j"$JOBS" -C plugin BUILD_DIR_SUFFIX=-win DPF_TARGET_DIR=../bin/windows \
     CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix AR=x86_64-w64-mingw32-ar

if [ "$1" != windows ]; then
    echo "== Linux"
    $RUN make -j"$JOBS" -C plugin BUILD_DIR_SUFFIX=-linux DPF_TARGET_DIR=../bin/linux
    $RUN make -C dpf utils/lv2_ttl_generator >/dev/null
    $RUN bash dpf/utils/generate-ttl.sh bin/linux   # LV2 description files (.ttl)
    echo "== End-to-end check (CLAP plugin in a minimal host)"
    $RUN g++ -O2 -std=gnu++17 $WARN -Iplugin tools/clap_check.cpp build/pffft.o -o build/clap_check -ldl -lpthread
    $RUN ./build/clap_check bin/linux/spectrolite_delay.clap
fi
if command -v makensis >/dev/null 2>&1; then
    echo "== Windows installer (with doc/manual.pdf and doc/manuel.pdf: compile the manuals first)"
    makensis -V2 installer/spectrolite.nsi
else
    echo "== Windows installer skipped (makensis not found: apt install nsis)"
fi
ls bin/*
