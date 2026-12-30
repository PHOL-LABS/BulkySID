// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "patch.h"
#include "sid_backend.h"

namespace bulky {

constexpr unsigned AsidChipCount = 3;
constexpr unsigned FirstAsidChip = 2 * PairCount;

class AsidPlayer {
public:
    explicit AsidPlayer(SidBackend& backend) : backend_(backend) {}

    void receive(const uint8_t* message, unsigned count);
    void stop();
    void mix(float* stereo, unsigned frames);
    unsigned soundingChips() const;

private:
    void frame(unsigned chip, const uint8_t* message, unsigned count);

    SidBackend& backend_;
    struct Chip {
        bool seen = false;
        bool mos8580 = true;
        uint8_t volume = 0;
    } chips_[AsidChipCount];
};

} // namespace bulky
