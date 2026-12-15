"""Spectrolite Delay - the pluck phrase of Hardstyle Forge (phrases/pluck.txt, 16th-note arpeggio, Am F C G at
150 BPM) played by PLUCK 01 Saw at -18 LUFS, as its outils/banque.py does (Vital and its tools needed).

    python3 tools/phrase_pluck.py out.wav

Copyright (C) 2026 Spectrolite authors - SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "vital_hardstyle_presets")
sys.path.insert(0, os.path.join(ROOT, "outils"))
sys.path.insert(0, os.path.join(ROOT, "presets"))
import plucks  # noqa: E402
from ecoute import fit_loudness, render  # noqa: E402
import sonie  # noqa: E402

out = sys.argv[1]
phrase = os.path.join(ROOT, "phrases", "pluck.txt")
p = plucks.banque()[0]
print(p.data["preset_name"])
print("\n".join(fit_loudness(p, phrase, out, render_fn=lambda q, w: render(q, phrase, w))))
extra = out[:-4] + ".pluck.wav"
if os.path.exists(extra):
    os.remove(extra)
print(sonie.measure(out))
