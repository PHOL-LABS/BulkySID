// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

namespace bulky {
constexpr double SidClockHz = 985248.0;

class SidBackend {
public:
    virtual void reset(unsigned chip, bool mos8580) = 0;
    virtual void setModel(unsigned chip, bool mos8580) = 0;
    virtual void write(unsigned chip, unsigned address, uint8_t value) = 0;
    virtual void advance(unsigned chip, unsigned cycles) = 0;
    virtual unsigned render(unsigned chip, int16_t* output, unsigned frames) = 0;
protected:
    ~SidBackend() = default;
};
}
