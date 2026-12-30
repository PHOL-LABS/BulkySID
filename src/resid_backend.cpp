// SPDX-License-Identifier: GPL-3.0-or-later
#include "resid_backend.h"

namespace bulky {
ReSidBackend::ReSidBackend() {
    for (auto& chip : chips_) chip.set_sampling_parameters(SidClockHz, SAMPLE_FAST, SampleRate);
}
void ReSidBackend::reset(unsigned chip, bool mos8580) {
    chips_[chip].reset();
    setModel(chip, mos8580);
}
void ReSidBackend::setModel(unsigned chip, bool mos8580) {
    chips_[chip].set_chip_model(mos8580 ? MOS8580 : MOS6581);
}
void ReSidBackend::write(unsigned chip, unsigned address, uint8_t value) {
    chips_[chip].write(address, value);
}
void ReSidBackend::advance(unsigned chip, unsigned cycles) {
    chips_[chip].clock(cycle_count(cycles));
}
unsigned ReSidBackend::render(unsigned chip, int16_t* output, unsigned frames) {
    cycle_count cycles = cycle_count(frames * (SidClockHz / SampleRate)) + 32;
    return chips_[chip].clock(cycles, output, frames);
}
}
