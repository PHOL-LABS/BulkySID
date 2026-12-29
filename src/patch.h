// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

namespace bulky {

constexpr unsigned PartCount = 8;
constexpr unsigned PairCount = 8;
constexpr unsigned SampleRate = 48000;
constexpr unsigned BlockSize = 64;

struct Oscillator {
    uint8_t wave = 0;    // Triangle, saw, pulse and noise are bits 0–3.
    uint8_t attack = 1, decay = 4, sustain = 11, release = 5;
    uint8_t ring = 0, sync = 0;
    uint16_t pulse = 2048;
    int8_t transpose = 0, fine = 0;
};

struct Side {
    Oscillator osc[3];
    uint8_t mode = 1;    // Low, band and high pass are bits 0–2.
    uint8_t route = 0, resonance = 3;
    uint16_t cutoff = 1300;
};

struct Lfo {
    uint8_t target = 0;  // Off, pitch, cutoff, pulse
    uint8_t wave = 0;    // Sine, triangle, saw, square, sample & hold
    uint8_t rate = 25;   // Tenths of a Hz
    int8_t depth = 0;
};

struct Patch {
    char name[17] = "Init";
    Side side[2];
    Lfo lfo[2];
    uint8_t model = 1;   // 6581 or 8580
    uint8_t sample = 0;  // 0 selects reSID
    uint8_t volume = 12;
    uint8_t bend = 2;
    uint8_t arp = 0;     // Off, up, down, up/down, random
    uint8_t octaves = 1, gate = 60, division = 6;
};

struct Part {
    Patch patch;
    uint8_t bank = 0, program = 0;
    uint8_t channel = 0; // 0 = off, 1–16 = channel, 17 = omni
    uint8_t level = 100;
    int8_t pan = 0;
};

struct Setup {
    uint8_t voices = 8, level = 82;
    uint8_t macro = 1;  // Off, cutoff, resonance, patch volume
    uint8_t thru = 0, generatedOut = 1, externalClock = 0;
    uint8_t device = 0;
    uint16_t tempo = 120;
    uint8_t seqPart = 0, length = 8, division = 6;
    struct Step { uint8_t note = 60, velocity = 0; } steps[16];
};

template<typename T>
constexpr T clamp(T value, T minimum, T maximum) {
    return value < minimum ? minimum : value > maximum ? maximum : value;
}

void namePatch(Patch& patch, const char* name);
const char* bankName(unsigned bank);
unsigned bankPrograms(unsigned bank);
bool factoryPatch(unsigned bank, unsigned program, Patch& patch);

} // namespace bulky
