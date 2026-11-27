#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates the alert tones in assets/audio/ (mono, 16-bit, 22050 Hz).

The tones are synthesised here, so they carry the project's own license.
Run: python3 tools/make_tones.py
"""

import math
import struct
import wave
from pathlib import Path

RATE = 22050
OUT = Path(__file__).resolve().parent.parent / "assets" / "audio"


def note(freq, length, decay=6.0, harmonics=((1, 1.0),), attack=0.004):
    samples = []
    count = int(length * RATE)
    for i in range(count):
        t = i / RATE
        env = math.exp(-decay * t) * min(1.0, t / attack)
        value = sum(a * math.sin(2 * math.pi * freq * h * t) for h, a in harmonics)
        samples.append(env * value)
    return samples


def silence(length):
    return [0.0] * int(length * RATE)


def mix_at(base, add, offset):
    start = int(offset * RATE)
    if len(base) < start + len(add):
        base.extend([0.0] * (start + len(add) - len(base)))
    for i, value in enumerate(add):
        base[start + i] += value
    return base


def write(name, samples, peak=0.8):
    top = max(abs(s) for s in samples) or 1.0
    frames = b"".join(struct.pack("<h", int(s / top * peak * 32767)) for s in samples)
    with wave.open(str(OUT / f"{name}.wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(frames)


BELL = ((1, 1.0), (2.76, 0.35), (5.4, 0.12))

# chime: two rising bell notes
chime = []
mix_at(chime, note(880, 0.6, 5.0, BELL), 0.0)
mix_at(chime, note(1318.5, 0.8, 4.5, BELL), 0.14)
write("chime", chime)

# ding: one bright bell
write("ding", note(1568, 0.7, 5.5, BELL))

# pips: three short beeps
pips = []
for i in range(3):
    mix_at(pips, note(1760, 0.07, 2.0, ((1, 1.0), (2, 0.2))), i * 0.14)
pips.extend(silence(0.05))
write("pips", pips)

# alarm: two-tone siren, about one second
alarm = []
for i in range(4):
    freq = 988 if i % 2 == 0 else 740
    mix_at(alarm, note(freq, 0.24, 1.5, ((1, 1.0), (3, 0.3), (5, 0.12))), i * 0.25)
write("alarm", alarm, peak=0.9)
