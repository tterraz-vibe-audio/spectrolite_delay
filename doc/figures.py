#!/usr/bin/env python3
"""Spectrolite Delay - figures of the manuals (doc/fig_*.pdf in French, doc/fig_*_en.pdf in English).

The responses are computed by the engine itself, through build/render -i (./build.sh first).
Run from doc/: python3 figures.py.  CPUS=0: render on these processors (taskset -c).

Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import struct
import subprocess
import tempfile

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
RENDER = os.path.join(HERE, "..", "build", "render")
RATE = 48000

RAIN = "delay=0:0.6:0 1:0.1:0|feedback=0:0.5263:0 1:0.5263:0"
BANDS = ("delay=0:0.25:0 0.466:0.25:0 0.476:0.5:0 0.667:0.5:0 0.677:0.75:0 1:0.75:0"
         "|feedback=0:0.58:0 1:0.58:0")
LONG_HIGHS = ("delay=0:0.25:0 1:0.25:0|feedback=0:0.2:0 0.566:0.4:0 1:0.9:0"
              "|level=0:0.818:0 0.566:0.90909:0 1:0.90909:0")

TEXT = {
    "fr": {
        "time": "temps (s)", "freq": "fréquence (Hz)",
        "rain": "Rain down : aigus à 100 ms, graves à 600 ms, retour 50 %",
        "highs": "Long highs : retour 19 % dans le grave, 86 % dans l'aigu",
        "bands0": "Tempo bands, SMOOTH off", "bands1": "Tempo bands, SMOOTH 0,15 octave",
        "map": "niveau (dB)",
    },
    "en": {
        "time": "time (s)", "freq": "frequency (Hz)",
        "rain": "Rain down: highs at 100 ms, lows at 600 ms, feedback 50 %",
        "highs": "Long highs: feedback 19 % in the lows, 86 % in the highs",
        "bands0": "Tempo bands, SMOOTH off", "bands1": "Tempo bands, SMOOTH 0.15 octave",
        "map": "level (dB)",
    },
}


def read_wav(path):
    """Samples of a mono 32-bit float WAV written by render."""
    with open(path, "rb") as f:
        d = f.read()
    pos = 12
    while pos + 8 <= len(d):
        tag, size = d[pos:pos + 4], struct.unpack("<I", d[pos + 4:pos + 8])[0]
        if tag == b"data":
            return np.frombuffer(d[pos + 8:pos + 8 + size], dtype="<f4").astype(float)
        pos += 8 + size + (size & 1)
    raise ValueError(path + ": no data chunk")


def response(*args):
    """Impulse response of the delay for these options of render."""
    cpus = os.environ.get("CPUS")
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "ir.wav")
        cmd = ([ "taskset", "-c", cpus] if cpus else []) + [RENDER, *args, "-R", str(RATE), "-i", out]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        return read_wav(out)


def spectrogram(ax, x, seconds, title, t, nfft=2048, hop=128):
    """Level of x over time and log frequency, -60 dB to 0 dB of its maximum."""
    n = min(len(x), int(seconds * RATE))
    x = np.concatenate([np.zeros(nfft // 2), x[:n], np.zeros(nfft)])
    w = np.hanning(nfft)
    frames = np.arange(0, n, hop)
    s = np.array([np.abs(np.fft.rfft(w * x[i:i + nfft])) for i in frames]).T
    db = 20 * np.log10(s / s.max() + 1e-12)
    f = np.fft.rfftfreq(nfft, 1.0 / RATE)
    keep = (f >= 40) & (f <= 20000)
    im = ax.pcolormesh(frames / RATE, f[keep], db[keep], vmin=-60, vmax=0, cmap="magma", shading="auto",
                       rasterized=True)
    ax.set_yscale("log")
    ax.set_ylim(40, 20000)
    ax.set_xlim(0, seconds)
    ax.set_title(title, fontsize=10)
    ax.set_xlabel(t["time"])
    ax.set_ylabel(t["freq"])
    return im


def save(fig, name, lang):
    fig.savefig(os.path.join(HERE, name + ("" if lang == "fr" else "_en") + ".pdf"), bbox_inches="tight", dpi=150)
    plt.close(fig)


def main():
    rain = response("-c", RAIN)
    highs = response("-c", LONG_HIGHS, "-s", "0.3")
    bands0 = response("-c", BANDS, "-b", "120", "-B", "1")
    bands1 = response("-c", BANDS, "-b", "120", "-B", "1", "-s", "0.15")

    for lang, t in TEXT.items():
        fig, axs = plt.subplots(1, 2, figsize=(10, 3.4), constrained_layout=True)
        spectrogram(axs[0], rain, 3.0, t["rain"], t)
        im = spectrogram(axs[1], highs, 3.0, t["highs"], t)
        fig.colorbar(im, ax=axs, label=t["map"], shrink=0.9)
        save(fig, "fig_reponse", lang)

        fig, axs = plt.subplots(1, 2, figsize=(10, 3.4), constrained_layout=True)
        spectrogram(axs[0], bands0, 2.5, t["bands0"], t)
        im = spectrogram(axs[1], bands1, 2.5, t["bands1"], t)
        fig.colorbar(im, ax=axs, label=t["map"], shrink=0.9)
        save(fig, "fig_smooth", lang)


if __name__ == "__main__":
    main()
