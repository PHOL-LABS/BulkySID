#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate original, mono, pitched instrument samples for the BulkySID bank."""
import argparse
import math
import wave
from array import array
from pathlib import Path

RATE = 24000
INSTRUMENTS = [
    # name, root, attack time, decay of harmonic groups, harmonic amplitudes, sustain
    ("soft-piano", 60, .004, .65, [1, .53, .28, .15, .12, .09, .04], False),
    ("tine-piano", 60, .003, .88, [1, .03, .17, .01, .28, .02, .13], False),
    ("nylon-guitar", 57, .006, .45, [1, .6, .31, .06, .12, .08, .02], False),
    ("upright-bass", 45, .012, .54, [1, .44, .25, .17, .09, .07, .05], False),
    ("pipe-organ", 60, .038, .45, [1, .47, .24, .12, .08, .02, .06], True),
    ("concert-flute", 69, .11, .33, [1, .16, .08, .03, .01], True),
    ("muted-trumpet", 60, .075, .38, [1, .88, .62, .43, .23, .14, .09, .06], True),
    ("bowed-strings", 57, .24, .8, [1, .66, .35, .29, .21, .19, .13, .11], True),
]


def build(index, spec):
    _, root, attack, decay, harmonics, sustain = spec
    nominal = 440 * 2 ** ((root - 69) / 12)
    cycles = 48
    loop_length = round(cycles * RATE / nominal)
    frequency = cycles * RATE / loop_length if sustain else nominal
    loop_start = round(attack * 4 * RATE)
    count = loop_start + loop_length if sustain else int(RATE * 1.65)
    result = []
    for frame in range(count):
        time = frame / RATE
        phase = math.tau * frequency * time
        envelope = min(1.0, time / attack)
        if not sustain:
            envelope *= math.exp(-time / decay) * min(1, (count - frame) / 1300)
        value = 0.0
        for harmonic, amplitude in enumerate(harmonics, 1):
            brightness = 1 if sustain else math.exp(-time * (harmonic - 1) / (decay * 2))
            offset = 0.07 * harmonic * harmonic * (index + 1)
            stretch = 1 + .0004 * harmonic * harmonic if index == 0 else 1
            value += amplitude * brightness * math.sin(phase * harmonic * stretch + offset)
        result.append(envelope * value)
    scale = 27500 / max(abs(value) for value in result)
    return [round(value * scale) for value in result], loop_start if sustain else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cpp", type=Path)
    parser.add_argument("--wav-dir", type=Path)
    args = parser.parse_args()
    args.cpp.parent.mkdir(parents=True, exist_ok=True)
    if args.wav_dir:
        args.wav_dir.mkdir(parents=True, exist_ok=True)
    entries = []
    with args.cpp.open("w", encoding="ascii") as cpp:
        cpp.write('#include "samples.h"\nnamespace bulky {\n')
        for index, spec in enumerate(INSTRUMENTS):
            samples, loop = build(index, spec)
            end = len(samples) if loop else 0
            cpp.write(f"static const int16_t pcm{index}[] = {{\n")
            for start in range(0, len(samples), 16):
                cpp.write("    " + ", ".join(map(str, samples[start:start + 16])) + ",\n")
            cpp.write("};\n")
            entries.append(f"    {{pcm{index}, {len(samples)}, {loop}, {end}, {spec[1]}}},\n")
            if args.wav_dir:
                pcm = array("h", samples)
                import sys
                if sys.byteorder != "little":
                    pcm.byteswap()
                with wave.open(str(args.wav_dir / f"{spec[0]}.wav"), "wb") as file:
                    file.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
                    file.writeframes(pcm.tobytes())
        cpp.write("const Sample instruments[8] = {\n" + "".join(entries) + "};\n}\n")


if __name__ == "__main__":
    main()
