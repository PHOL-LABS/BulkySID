// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

namespace bulky {
struct Sample {
    const int16_t* data;
    unsigned size, loopStart, loopEnd;
    uint8_t root;
};
extern const Sample instruments[8];
constexpr unsigned InstrumentRate = 24000;
}
