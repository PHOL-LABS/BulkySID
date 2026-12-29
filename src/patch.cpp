// SPDX-License-Identifier: GPL-3.0-or-later
#include "patch.h"

namespace bulky {

void namePatch(Patch& patch, const char* name) {
    unsigned i = 0;
    for (; i < 16 && name[i]; ++i) patch.name[i] = name[i];
    for (; i < sizeof patch.name; ++i) patch.name[i] = 0;
}

const char* bankName(unsigned bank) {
    static const char* const names[] = {
        "Factory SID", "Instruments", "MIDIbox A", "MIDIbox B", "MIDIbox C",
        "MIDIbox D", "MIDIbox E", "MIDIbox F", "MIDIbox G", "MIDIbox H", "User"
    };
    return names[clamp(bank, 0u, 10u)];
}

unsigned bankPrograms(unsigned bank) { return bank < 2 ? 8 : bank <= 10 ? 128 : 0; }

bool factoryPatch(unsigned bank, unsigned program, Patch& patch) {
    if (bank > 1 || program >= 8) return false;
    patch = Patch{};
    if (bank == 1) {
        static const char* const names[] = {
            "Soft Piano", "Tine Piano", "Nylon Guitar", "Upright Bass",
            "Pipe Organ", "Concert Flute", "Muted Trumpet", "Bowed Strings"
        };
        namePatch(patch, names[program]);
        patch.sample = program + 1;
        return true;
    }

    static const char* const names[] = {
        "Triangle Keys", "Pulse Bass", "Saw Strings", "Reed Organ",
        "Sync Lead", "Ring Bell", "PWM Brass", "Pulse Arp"
    };
    namePatch(patch, names[program]);
    auto& left = patch.side[0];
    auto& main = left.osc[0];
    main.wave = 1;
    switch (program) {
    case 0:
        main.sustain = 7; main.decay = 7;
        left.osc[1] = main; left.osc[1].transpose = 12;
        left.osc[1].sustain = 3; left.osc[1].decay = 3;
        break;
    case 1:
        main.wave = 4; main.pulse = 1430; main.transpose = -12;
        left.route = 1; left.cutoff = 710; left.resonance = 6;
        break;
    case 2:
        main.wave = 2; main.attack = 9; main.release = 9;
        left.osc[1] = main; left.osc[1].fine = -13;
        left.route = 3; left.cutoff = 1120;
        patch.lfo[0] = {1, 0, 40, 4};
        break;
    case 3:
        main.wave = 4; main.sustain = 15; main.pulse = 2100;
        left.osc[1] = main; left.osc[1].wave = 1; left.osc[1].transpose = 12;
        left.osc[2] = left.osc[1]; left.osc[2].transpose = 19; left.osc[2].sustain = 6;
        break;
    case 4:
        main.wave = 2; main.sync = 1; main.transpose = 12;
        left.route = 1; left.cutoff = 1530;
        patch.lfo[0] = {2, 1, 31, 16};
        break;
    case 5:
        main.ring = 1; main.sustain = 0; main.decay = 9; main.release = 8;
        left.osc[2].transpose = 19; left.osc[2].fine = 28;
        break;
    case 6:
        main.wave = 4; main.attack = 6;
        left.route = 1; left.cutoff = 1200;
        patch.lfo[0] = {3, 0, 22, 38};
        break;
    case 7:
        main.wave = 4; main.pulse = 1100; main.release = 3;
        patch.arp = 1; patch.octaves = 2; patch.gate = 46;
        break;
    }
    patch.side[1] = left;
    if (program == 2 || program == 6) patch.side[1].osc[0].fine = 10;
    return true;
}

} // namespace bulky
