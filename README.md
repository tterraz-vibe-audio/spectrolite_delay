<p align="center"><img src="doc/logo/logo_256.png" width="128" alt="Spectrolite Delay logo"></p>

# Spectrolite Delay

A **spectral delay** for VST3, CLAP and LV2: the **time**, the **feedback**, the **level**, the
**diffusion** and the **pan** of the echoes are five curves drawn over the frequency. The highs can
come back before the lows (a "rain"), the lows before the highs (a "rise"), each band on its own
subdivision of the tempo; only the lows can repeat, or only the highs last; the lows can keep clean
echoes while the highs dissolve into a reverb. With short times the delay no longer echoes but
**disperses** the sound: the "zap" of a kick, a laser shot.

![Spectrolite Delay, Schiller theme, Rain down preset](doc/captures/schiller_rain.png)

**Download**: [latest release](https://github.com/tterraz-vibe-audio/spectrolite_delay/releases/latest)
(Windows installer, Windows and Linux archives, manuals).

> **Status**: version 1.2.1 (a new factory preset, Underwater; 1.2.0: patterns of the echoes, first echo
> at 0, blur that clears, ping-pong sweeps, a wider window). Not yet tried systematically in the various hosts;
> factory presets set from test renders, not yet tuned by ear on music. Reports are welcome.

## Features

- **Five curves** over 20 Hz - 20 kHz (log scale), up to 32 points each with a tension per segment:
  **DELAY** (first echo of each frequency), **FEEDBACK** (0-95 %), **LEVEL** (-60 to +6 dB, or silent),
  **DIFFUSION** (0-100 %), **PAN** (L 100 - R 100).
  Echo *n* of frequency *f* comes at (*n* + 1) τ(*f*), at the level *a*(*f*) *g*(*f*)ⁿ.
- **Pattern** of the echoes, each band at its own delay: **first echo at 0** (the whole series one
  step earlier: the note lands on the beat, coloured by the level curve), **swing** (50-75 %, every
  other echo late), **bounce** (each interval shorter than the last, a bouncing ball, or longer),
  **series** that fall or **rise** (the echoes grow from -60 dB to the loudest, then nothing), and
  **blur** that grows (the default) or clears (the first echoes in a haze, the next ones clearer).
- **Diffusion**: echo *n* keeps the part (1 − *d*)ⁿ⁺¹ of its energy clean, the rest turns into a
  wash of noise that follows it, decorrelated between left and right, energy kept: from clean echoes
  that dissolve to a full spectral reverb whose colour and length follow the curves.
- **Pan** (with **Pan curve** on): a constant-power balance set frequency by frequency (minimum
  phase, no pre-echo); with ping-pong, mirrored from one echo to the next, so the curve sets the
  width of the ping-pong over the frequency (lows in the centre, a ping-pong in the highs).
- **Exact**: the delay is computed as one impulse response (closed-form sum of the echoes,
  minimum-phase level, no wrap-around) and played by partitioned convolution: what you draw is
  what you hear, without filter banks or sweeping artefacts. Sloping curves make chirps.
- **Time**: **Range** (10 ms - 4 s) or, with **Sync**, **Beats** of the host's tempo rounded to a
  **Grid** (1/32 to 1/4, triplets); **Smooth** over the frequency (0-1 octave); **Pre-delay** (up to
  1 s or 4 beats). With a host tempo, the Tempo knob shows it and is locked.
- **Tone & stereo** of the delay: low cut, high cut, width, **ping-pong** (even echoes left, odd
  echoes right) and its **steps** (2 to 16: the echoes sweep from one side to the other and back).
- **Ducking** (as in Tinplate): the delay goes down while the dry signal plays over a threshold and
  comes back in the gaps (depth up to 30 dB, threshold, attack, release, a meter of the cut).
- **Mix**: **Dry**, **Delay** and **Output** faders; Dry and Delay linked as one equal-power mix
  (the automated parameter) or set separately.
- **Interface**: curve editor with the curve heard (dashed) and the values at the frequency under
  the mouse, a **map of the echoes** (time against frequency, the diffuse part as a haze), length of
  the response, meters;
  factory and user presets (curves included), **A/B** comparison, **RANDOM**, dark (Schiller) and
  light (Frost) themes, tooltips everywhere, keyboard entry of values, resizable window.

![Frost theme, Tempo bands preset, level curve](doc/captures/frost_bands.png)

![Ping-pong highs preset with a pattern: triplet swing, bounce, ping-pong in 4 steps](doc/captures/schiller_pattern.png)

![Clean bass, washed highs preset: diffusion curve, clean echoes in the lows, a haze in the highs](doc/captures/schiller_washed.png)

## Formats

| Platform | Formats |
|---|---|
| Windows 64-bit | VST3, CLAP (installer included) |
| Linux x86-64 | VST3, CLAP, LV2 |

Latency: 256 samples + 5 ms, reported to the host.

## Installation

**Windows**: run `Spectrolite-Delay-<version>-setup.exe` from the release (VST3, optional CLAP and user manuals;
uninstaller in Windows settings). Manually: copy the `spectrolite_delay.vst3` folder to
`C:\Program Files\Common Files\VST3\` and `spectrolite_delay.clap` to
`C:\Program Files\Common Files\CLAP\`.

**Linux**: unpack the `…-linux-x86_64.tar.gz` of the release and copy `spectrolite_delay.vst3` to `~/.vst3/`, `spectrolite_delay.clap` to `~/.clap/` or
`spectrolite_delay.lv2` to `~/.lv2/`.

## Documentation

- **User manual**: [`doc/manual.pdf`](doc/manual.pdf) (English), [`doc/manuel.pdf`](doc/manuel.pdf)
  (French): every setting, the presets, tips, and a description of the algorithm, with figures
  computed by the engine itself (`doc/figures.py`, through `tools/render.cpp`).
- Developer notes (French): [`LISEZMOI.md`](LISEZMOI.md).

## Building

From Linux with MinGW-w64 (`-posix`), git, and optionally NSIS: `./build.sh` clones DPF at the tested
commit, applies `patches/`, runs the tests, and builds the Windows and Linux binaries and the installer
into `bin/` (the installer takes the compiled manuals: compile them first)
(`BENCH=1 ./build.sh` also prints the time to build a few responses). `build/render` plays a WAV
file through the delay, or writes the response alone (options at the top of `tools/render.cpp`).
The manuals need `python3-numpy`, `python3-matplotlib` and `pdflatex`:

```sh
./build.sh tests && cd doc && python3 figures.py
for m in manual manuel; do pdflatex $m.tex && pdflatex $m.tex && pdflatex $m.tex; done
```

## Tests

`tests/test_ir.cpp` (375 checks), built twice (strict, and with the plugin's `-O3 -ffast-math`):
pure delay, echoes *a gⁿ*, group delay measured against the curve, Sync, minimum phase of the
level, cut at 30 s without wrap-around, pre-delay, ping-pong, look-ahead, diffusion (energy of
each octave kept, left and right unrelated, the same every time), pan (balance law, no pre-echo,
mirrored ping-pong), first echo at 0, blur that clears, patterns (swing, rise, ping-pong steps
against an echo-by-echo sum), convolver. Also
`tests/test_prefs.cpp` and `tests/test_user_presets.cpp`; an end-to-end check plays the CLAP plugin
in a minimal host and compares its output to the computed response (`tools/clap_check.cpp`, 24
cases). Steinberg's VST3 validator passes 47/47 on the Linux and Windows builds.

## Licence

GPL-3.0-or-later (`COPYING`). The binaries also contain pffft (BSD-like), DPF (ISC), NanoVG (zlib),
pugl (ISC), the CLAP (MIT) and LV2 (ISC) headers, the DejaVu Sans font and stb (public domain):
their notices are in `THIRD_PARTY_LICENSES.txt`.
