// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "asid.h"
#include "sid.h"

namespace bulky {
class ReSidBackend final : public SidBackend {
public:
    ReSidBackend();
    void reset(unsigned chip, bool mos8580) override;
    void setModel(unsigned chip, bool mos8580) override;
    void write(unsigned chip, unsigned address, uint8_t value) override;
    void advance(unsigned chip, unsigned cycles) override;
    unsigned render(unsigned chip, int16_t* output, unsigned frames) override;
private:
    SID chips_[FirstAsidChip + AsidChipCount];
};
}
