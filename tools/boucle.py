"""Spectrolite Delay - a synthetic loop to listen to the delay: 8 plucked notes at 140 BPM,
noise snare on 2 and 4; mono, 16 bits, 48 kHz.

    python3 tools/boucle.py out.wav

Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later
"""
import sys
import wave

import numpy as np

FS = 48000


def main(path):
    rng = np.random.default_rng(1)
    beat = 60 / 140
    y = np.zeros(int(FS * beat * 8 + FS))
    for i, note in enumerate([57, 64, 60, 67, 62, 69, 64, 72]):
        t = np.arange(int(FS * 0.35)) / FS
        f0 = 440 * 2 ** ((note - 69) / 12)
        p = sum(np.sin(2 * np.pi * f0 * k * t) / k for k in range(1, 12)) * np.exp(-t * 9) * 0.25
        a = int(i * beat * FS)
        y[a:a + len(p)] += p
    for i in (1, 3, 5, 7):
        t = np.arange(int(FS * 0.15)) / FS
        s = rng.standard_normal(len(t)) * np.exp(-t * 30) * 0.3 + np.sin(2 * np.pi * 190 * t) * np.exp(-t * 25) * 0.3
        a = int(i * beat * FS)
        y[a:a + len(s)] += s
    d = (np.clip(y, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(FS)
        f.writeframes(d.tobytes())


if __name__ == '__main__':
    main(sys.argv[1])
