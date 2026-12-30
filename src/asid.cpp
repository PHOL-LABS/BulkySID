// SPDX-License-Identifier: GPL-3.0-or-later
#include "asid.h"

namespace bulky {
namespace {
// ASID's final six positions allow two writes to each oscillator's control register.
constexpr uint8_t RegisterOrder[] = {
    0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x13, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x04, 0x0b, 0x12, 0x04, 0x0b, 0x12
};
constexpr unsigned MaskBytes = 4;
constexpr unsigned ValuesOffset = 3 + 2 * MaskBytes;
}

void AsidPlayer::receive(const uint8_t* message, unsigned count) {
    if (count < 4 || message[0] != 0xf0 || message[1] != 0x2d || message[count - 1] != 0xf7)
        return;
    for (unsigned i = 2; i + 1 < count; ++i) if (message[i] & 0x80) return;

    switch (message[2]) {
    case 0x4c:
    case 0x4d:
        if (count == 4) stop();
        break;
    case 0x4e:
    case 0x50:
    case 0x51:
        frame(message[2] == 0x4e ? 0 : message[2] - 0x4f, message, count);
        break;
    case 0x32:
        if (count == 6 && message[3] < AsidChipCount) {
            const auto chip = message[3];
            chips_[chip].mos8580 = message[4] & 1;
            if (chips_[chip].seen) backend_.setModel(FirstAsidChip + chip, chips_[chip].mos8580);
        }
        break;
    }
}

void AsidPlayer::frame(unsigned chip, const uint8_t* message, unsigned count) {
    if (count <= ValuesOffset || count > ValuesOffset + sizeof RegisterOrder + 1) return;
    const uint8_t* present = message + 3;
    const uint8_t* highBits = present + MaskBytes;
    unsigned values = 0;
    for (unsigned mask = 0; mask < MaskBytes; ++mask) {
        for (unsigned bit = 0; bit < 7; ++bit) values += (present[mask] >> bit) & 1;
    }
    if (ValuesOffset + values + 1 != count || !values) return;

    auto& state = chips_[chip];
    const unsigned engine = FirstAsidChip + chip;
    if (!state.seen) {
        backend_.reset(engine, state.mos8580);
        state.seen = true;
    }
    unsigned value = ValuesOffset;
    for (unsigned i = 0; i < sizeof RegisterOrder; ++i) {
        const auto mask = i / 7;
        const auto bit = 1u << (i % 7);
        if (!(present[mask] & bit)) continue;
        const auto data = message[value++] | ((highBits[mask] & bit) ? 128 : 0);
        const auto address = RegisterOrder[i];
        backend_.write(engine, address, data);
        backend_.advance(engine, 1);
        if (address == 0x18) state.volume = data & 15;
    }
}

void AsidPlayer::stop() {
    for (auto& chip : chips_) {
        chip.seen = false;
        chip.volume = 0;
    }
}

unsigned AsidPlayer::soundingChips() const {
    unsigned count = 0;
    for (const auto& chip : chips_) count += chip.volume != 0;
    return count;
}

void AsidPlayer::mix(float* stereo, unsigned frames) {
    const auto sounding = soundingChips();
    if (!sounding) return;
    // Keep a single SID centered. Spread SID 1/2 left/right and place SID 3 in the center.
    for (unsigned chip = 0; chip < AsidChipCount; ++chip) {
        if (!chips_[chip].volume) continue;
        const float left = sounding == 1 || chip == 2 ? .7071f : chip == 0 ? 1.0f : 0.0f;
        const float right = sounding == 1 || chip == 2 ? .7071f : chip == 1 ? 1.0f : 0.0f;
        int16_t pcm[BlockSize];
        const auto rendered = backend_.render(FirstAsidChip + chip, pcm, frames);
        for (unsigned i = 0; i < rendered; ++i) {
            stereo[2 * i] += pcm[i] * left;
            stereo[2 * i + 1] += pcm[i] * right;
        }
    }
}

} // namespace bulky
