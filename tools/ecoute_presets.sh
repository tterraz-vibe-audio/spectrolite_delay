#!/bin/sh
# Spectrolite Delay - every factory preset on one sound, through the CLAP plugin (build/clap_render).
#   tools/ecoute_presets.sh SOURCE.wav DIR     (after ./build.sh; run from the root of the repository)
# DIR/00_sec.wav: the source; DIR/NN_<preset>.wav: preset NN - 1.  CPUS=0: on these processors.
# Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later
set -e
SRC=$1; DIR=$2
[ -n "$SRC" ] && [ -n "$DIR" ] || { echo "usage: tools/ecoute_presets.sh SOURCE.wav DIR"; exit 1; }
RUN=${CPUS:+taskset -c $CPUS}
[ -x build/clap_render ] && [ build/clap_render -nt tools/clap_render.cpp ] ||
    $RUN g++ -O2 -std=gnu++17 -Wall -Wextra -Iplugin tools/clap_render.cpp -o build/clap_render -ldl -lpthread
mkdir -p "$DIR"
cp "$SRC" "$DIR/00_sec.wav"
build/clap_render -l | while read -r k name; do
    file=$(printf "%02d_%s.wav" $((k + 1)) "$(echo "$name" | tr 'A-Z' 'a-z' | sed 's/[^a-z0-9]\{1,\}/_/g; s/_$//')")
    $RUN build/clap_render bin/linux/spectrolite_delay.clap "$k" "$SRC" "$DIR/$file"
done
