// SPDX-License-Identifier: GPL-3.0-or-later
#include "sysex.h"
#include <string.h>

namespace bulky::midibox {
namespace {
constexpr uint8_t prefix[] = {0xf0, 0x00, 0x00, 0x7e, 0x4b};
unsigned word12(const uint8_t* bytes) { return bytes[0] | ((bytes[1] & 15u) << 8); }
void putWord12(uint8_t* bytes, unsigned value) {
    bytes[0] = value & 255;
    bytes[1] = (bytes[1] & 240) | (value >> 8);
}
}

bool header(const uint8_t* message, unsigned size) {
    return size >= 8 && message[size - 1] == 0xf7 && !memcmp(message, prefix, sizeof prefix);
}

bool decode(const uint8_t* message, unsigned size, Dump& output) {
    if (size != DumpSize || !header(message, size) || message[6] != 2 ||
        (message[7] != 0 && message[7] != 8) || message[5] > 127 ||
        message[8] > 7 || message[9] > 127 || message[size - 2] > 127) return false;
    unsigned sum = message[size - 2];
    for (unsigned i = 10; i < size - 2; ++i) {
        if (message[i] > 15) return false;
        sum += message[i];
    }
    if (sum & 127) return false;
    output.device = message[5];
    output.type = message[7];
    output.bank = message[8];
    output.program = message[9];
    for (unsigned i = 0; i < PatchBytes; ++i)
        output.data[i] = message[10 + 2 * i] | (message[11 + 2 * i] << 4);
    return true;
}

void encode(const Dump& patch, uint8_t* message) {
    memcpy(message, prefix, sizeof prefix);
    message[5] = patch.device;
    message[6] = 2;
    message[7] = patch.type;
    message[8] = patch.bank;
    message[9] = patch.program;
    unsigned sum = 0;
    for (unsigned i = 0; i < PatchBytes; ++i) {
        const unsigned low = patch.data[i] & 15, high = patch.data[i] >> 4;
        message[10 + 2 * i] = low;
        message[11 + 2 * i] = high;
        sum += low + high;
    }
    message[DumpSize - 2] = (0u - sum) & 127;
    message[DumpSize - 1] = 0xf7;
}

bool toPatch(const Dump& dump, Patch& patch) {
    const uint8_t* data = dump.data;
    // Lead uses three independently programmed oscillators per side.
    if ((data[0x10] & 3) != 0) return false;
    Patch result;
    unsigned length = 16;
    while (length && (data[length - 1] == ' ' || data[length - 1] == 0)) --length;
    if (length) {
        memset(result.name, 0, sizeof result.name);
        for (unsigned i = 0; i < length; ++i)
            result.name[i] = data[i] >= 32 && data[i] < 127 ? data[i] : '?';
    }
    result.model = (data[0x11] & 3) != 1;
    result.volume = (data[0x52] & 127) >> 3;
    result.bend = clamp<unsigned>(data[0x6a] & 127, 0, 24);
    for (unsigned s = 0; s < 2; ++s) {
        auto& side = result.side[s];
        const uint8_t* filter = data + 0x54 + 6 * s;
        side.mode = (filter[0] >> 4) & 7;
        side.route = filter[0] & 7;
        side.cutoff = word12(filter + 1) >> 1;
        side.resonance = filter[3] >> 4;
        for (unsigned v = 0; v < 3; ++v) {
            const uint8_t* voice = data + 0x60 + 0x10 * (3 * s + v);
            auto& oscillator = side.osc[v];
            oscillator.wave = voice[1] & 0x10 ? 0 : voice[1] & 15;
            oscillator.ring = (voice[1] >> 6) & 1;
            oscillator.sync = (voice[1] >> 5) & 1;
            oscillator.attack = voice[2] >> 4;
            oscillator.decay = voice[2] & 15;
            oscillator.sustain = voice[3] >> 4;
            oscillator.release = voice[3] & 15;
            oscillator.pulse = word12(voice + 4);
            oscillator.transpose = int(voice[8] & 127) - 64;
            oscillator.fine = int(voice[9]) - 128;
        }
    }
    constexpr uint8_t directions[] = {1, 2, 3, 3, 3, 3, 4, 1};
    if (data[0x6c] & 1) result.arp = directions[(data[0x6c] >> 1) & 7];
    result.division = (data[0x6d] & 63) + 1;
    result.octaves = (data[0x6e] >> 5) + 1;
    result.gate = ((data[0x6e] & 31) + 1) * 100 / 32;
    for (unsigned i = 0; i < 2; ++i) {
        const auto* lfo = data + 0xc0 + 5 * i;
        if (!(lfo[0] & 1)) continue;
        for (unsigned route = 0; route < 8; ++route) {
            const auto* mod = data + 0x100 + route * 8;
            if (mod[0] != 3 + i || (mod[2] & 15) != 1) continue;
            const unsigned flags = mod[4] | mod[5];
            auto& target = result.lfo[i];
            target.target = flags & 64 ? 2 : flags & 56 ? 3 : flags & 7 ? 1 : 0;
            if (!target.target) continue;
            target.wave = clamp<unsigned>(lfo[0] >> 4, 0, 4);
            target.rate = clamp<unsigned>(lfo[2], 1, 200);
            target.depth = clamp((int(lfo[1]) - 128) * (int(mod[3]) - 128) / 127, -100, 100);
            break;
        }
    }
    patch = result;
    return true;
}

bool fromPatch(const Patch& patch, Dump& dump, const Dump* original) {
    if (patch.sample) return false;
    Patch baseline;
    const bool preserve = original && toPatch(*original, baseline);
    if (original && !preserve) return false;
    if (preserve) memcpy(dump.data, original->data, PatchBytes);
    auto* data = dump.data;
    if (!preserve) {
        memset(data, 0, PatchBytes);
        data[0x140] = data[0x143] = 0x3f;
    }
    if (!preserve || strcmp(patch.name, baseline.name)) {
        memset(data, ' ', 16);
        for (unsigned i = 0; i < 16 && patch.name[i]; ++i) data[i] = patch.name[i];
    }
    if (!preserve || patch.model != baseline.model)
        data[0x11] = (data[0x11] & 252) | (patch.model ? 2 : 1);
    if (!preserve || patch.volume != baseline.volume)
        data[0x52] = (data[0x52] & 128) | (patch.volume << 3);
    for (unsigned s = 0; s < 2; ++s) {
        const auto& side = patch.side[s];
        const auto& originalSide = baseline.side[s];
        auto* filter = data + 0x54 + 6 * s;
        if (!preserve || side.mode != originalSide.mode || side.route != originalSide.route)
            filter[0] = (filter[0] & 136) | (side.mode << 4) | side.route;
        if (!preserve || side.cutoff != originalSide.cutoff) putWord12(filter + 1, side.cutoff << 1);
        if (!preserve || side.resonance != originalSide.resonance)
            filter[3] = (filter[3] & 15) | (side.resonance << 4);
        for (unsigned v = 0; v < 3; ++v) {
            auto* voice = data + 0x60 + 0x10 * (3 * s + v);
            const auto& osc = side.osc[v];
            const auto& old = originalSide.osc[v];
            if (!preserve || osc.wave != old.wave || osc.sync != old.sync || osc.ring != old.ring)
                voice[1] = (voice[1] & 128) | osc.wave | (osc.wave ? 0 : 16) |
                           (osc.sync << 5) | (osc.ring << 6);
            voice[2] = (osc.attack << 4) | osc.decay;
            voice[3] = (osc.sustain << 4) | osc.release;
            putWord12(voice + 4, osc.pulse);
            voice[8] = (voice[8] & 128) | (osc.transpose + 64);
            voice[9] = osc.fine + 128;
            if (!preserve || patch.bend != baseline.bend) voice[10] = patch.bend;
            if (!preserve || patch.arp != baseline.arp) {
                constexpr uint8_t mode[] = {0, 17, 19, 21, 29};
                voice[12] = mode[patch.arp];
            }
            if (!preserve || patch.division != baseline.division)
                voice[13] = (voice[13] & 192) | (patch.division - 1);
            if (!preserve || patch.octaves != baseline.octaves || patch.gate != baseline.gate)
                voice[14] = ((patch.octaves - 1) << 5) | clamp<int>((patch.gate * 32 + 50) / 100 - 1, 0, 31);
        }
    }
    if (!preserve) {
        for (unsigned i = 0; i < 2; ++i) {
            const auto& lfo = patch.lfo[i];
            if (!lfo.target) continue;
            auto* settings = data + 0xc0 + 5 * i;
            settings[0] = (lfo.wave << 4) | 1;
            settings[1] = lfo.depth + 128;
            settings[2] = lfo.rate;
            auto* route = data + 0x100 + 8 * i;
            route[0] = 3 + i;
            route[2] = 1;
            route[3] = 255;
            constexpr uint8_t destinations[] = {0, 7, 64, 56};
            route[4] = route[5] = destinations[lfo.target];
        }
    }
    return true;
}

} // namespace bulky::midibox
