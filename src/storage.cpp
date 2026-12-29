// SPDX-License-Identifier: GPL-3.0-or-later
#include "storage.h"
#include <stdio.h>
#include <string.h>

namespace bulky {
namespace {

// Explicit little-endian fields keep the SD format independent of CPU and ABI.
struct WriteFields {
    uint8_t* position;
    template<typename T> void unsignedRange(T& value, unsigned, unsigned) {
        *position++ = uint8_t(value);
        if (sizeof(T) > 1) *position++ = uint16_t(value) >> 8;
    }
    void signedRange(int8_t& value, int lo, int) { *position++ = value - lo; }
};

struct ReadFields {
    const uint8_t* position;
    template<typename T> void unsignedRange(T& value, unsigned lo, unsigned hi) {
        unsigned word = *position++;
        if (sizeof(T) > 1) word |= unsigned(*position++) << 8;
        value = clamp(word, lo, hi);
    }
    void signedRange(int8_t& value, int lo, int hi) {
        value = clamp(int(*position++) + lo, lo, hi);
    }
};

template<typename Fields> void patchFields(Patch& patch, Fields& f) {
    f.unsignedRange(patch.model, 0, 1);
    f.unsignedRange(patch.sample, 0, 8);
    f.unsignedRange(patch.volume, 0, 15);
    f.unsignedRange(patch.bend, 0, 24);
    f.unsignedRange(patch.arp, 0, 4);
    f.unsignedRange(patch.octaves, 1, 8);
    f.unsignedRange(patch.gate, 1, 100);
    f.unsignedRange(patch.division, 1, 64);
    for (auto& side : patch.side) {
        f.unsignedRange(side.mode, 0, 7);
        f.unsignedRange(side.route, 0, 7);
        f.unsignedRange(side.resonance, 0, 15);
        f.unsignedRange(side.cutoff, 0, 2047);
        for (auto& osc : side.osc) {
            f.unsignedRange(osc.wave, 0, 15);
            f.unsignedRange(osc.attack, 0, 15);
            f.unsignedRange(osc.decay, 0, 15);
            f.unsignedRange(osc.sustain, 0, 15);
            f.unsignedRange(osc.release, 0, 15);
            f.unsignedRange(osc.ring, 0, 1);
            f.unsignedRange(osc.sync, 0, 1);
            f.unsignedRange(osc.pulse, 0, 4095);
            f.signedRange(osc.transpose, -64, 63);
            f.signedRange(osc.fine, -128, 127);
        }
    }
    for (auto& lfo : patch.lfo) {
        f.unsignedRange(lfo.target, 0, 3);
        f.unsignedRange(lfo.wave, 0, 4);
        f.unsignedRange(lfo.rate, 1, 200);
        f.signedRange(lfo.depth, -100, 100);
    }
}

template<typename Fields> void setupFields(Setup& setup, Part* parts, Fields& f) {
    f.unsignedRange(setup.voices, 1, 8);
    f.unsignedRange(setup.level, 0, 100);
    f.unsignedRange(setup.macro, 0, 3);
    f.unsignedRange(setup.thru, 0, 1);
    f.unsignedRange(setup.generatedOut, 0, 1);
    f.unsignedRange(setup.externalClock, 0, 1);
    f.unsignedRange(setup.device, 0, 127);
    f.unsignedRange(setup.tempo, 30, 300);
    f.unsignedRange(setup.seqPart, 0, 7);
    f.unsignedRange(setup.length, 1, 16);
    f.unsignedRange(setup.division, 1, 64);
    for (auto& step : setup.steps) {
        f.unsignedRange(step.note, 0, 127);
        f.unsignedRange(step.velocity, 0, 127);
    }
    for (unsigned i = 0; i < PartCount; ++i) {
        auto& part = parts[i];
        f.unsignedRange(part.bank, 0, 10);
        f.unsignedRange(part.program, 0, 127);
        f.unsignedRange(part.channel, 0, 17);
        f.unsignedRange(part.level, 0, 127);
        f.signedRange(part.pan, -64, 63);
    }
}

constexpr unsigned NativePatchSize = 4 + 16 + 8 + 2 * (5 + 3 * 11) + 2 * 4;
constexpr unsigned SetupSize = 4 + 12 + 32 + 5 * PartCount;

void nativePath(char (&path)[24], unsigned program) {
    snprintf(path, sizeof path, "USER/%03u.BSP", program);
}
void rawPath(char (&path)[24], unsigned bank, unsigned program) {
    snprintf(path, sizeof path, "MB/%u-%03u.SYX", bank, program);
}
}

bool Banks::load(unsigned bank, unsigned program, Patch& patch) {
    if (program >= bankPrograms(bank)) return false;
    if (bank < 2) return factoryPatch(bank, program, patch);
    if (bank == 10) {
        char path[24];
        nativePath(path, program);
        uint8_t bytes[NativePatchSize];
        if (files_.read(path, bytes, sizeof bytes) != int(sizeof bytes) ||
            memcmp(bytes, "BSP1", 4)) return false;
        memcpy(patch.name, bytes + 4, 16);
        patch.name[16] = '\0';
        ReadFields fields{bytes + 20};
        patchFields(patch, fields);
        return true;
    }
    midibox::Dump dump;
    return raw(bank - 2, program, dump) && midibox::toPatch(dump, patch);
}

bool Banks::save(unsigned program, const Patch& patch) {
    if (program > 127) return false;
    char path[24];
    nativePath(path, program);
    uint8_t bytes[NativePatchSize]{};
    memcpy(bytes, "BSP1", 4);
    memcpy(bytes + 4, patch.name, 16);
    Patch copy = patch;
    WriteFields fields{bytes + 20};
    patchFields(copy, fields);
    return files_.replace(path, bytes, sizeof bytes);
}

bool Banks::raw(unsigned bank, unsigned program, midibox::Dump& output) {
    if (bank > 7 || program > 127) return false;
    char path[24];
    rawPath(path, bank, program);
    uint8_t bytes[midibox::DumpSize];
    return files_.read(path, bytes, sizeof bytes) == int(sizeof bytes) &&
           midibox::decode(bytes, sizeof bytes, output);
}

bool Banks::store(const midibox::Dump& patch) {
    if (patch.type != 0 || patch.bank > 7 || patch.program > 127) return false;
    char path[24];
    rawPath(path, patch.bank, patch.program);
    uint8_t bytes[midibox::DumpSize];
    midibox::encode(patch, bytes);
    return files_.replace(path, bytes, sizeof bytes);
}

unsigned Banks::importFile(const char* path, unsigned& rejected) {
    uint8_t bytes[midibox::DumpSize];
    unsigned size = 0, imported = 0, offset = 0;
    bool receiving = false, overflow = false;
    rejected = 0;
    for (;;) {
        uint8_t block[1024];
        const int count = files_.read(path, block, sizeof block, offset);
        if (count < 0 && !offset) { ++rejected; break; }
        if (count <= 0) break;
        offset += count;
        for (int i = 0; i < count; ++i) {
            const auto value = block[i];
            if (value == 0xf0) { receiving = true; overflow = false; size = 0; }
            if (!receiving) continue;
            if (size < sizeof bytes) bytes[size++] = value;
            else overflow = true;
            if (value == 0xf7) {
                midibox::Dump dump;
                if (!overflow && midibox::decode(bytes, size, dump) && store(dump)) ++imported;
                else ++rejected;
                receiving = false;
                files_.pump();
            }
        }
        files_.pump();
    }
    if (receiving) ++rejected;
    return imported;
}

int Banks::exportFile(const char* path, unsigned bank, unsigned device) {
    if (!files_.replace(path, nullptr, 0)) return -1;
    int count = 0;
    for (unsigned program = 0; program < bankPrograms(bank); ++program) {
        midibox::Dump dump;
        if (bank >= 2 && bank < 10) {
            if (!raw(bank - 2, program, dump)) continue;
        } else {
            Patch patch;
            if (!load(bank, program, patch) || !midibox::fromPatch(patch, dump)) continue;
            dump.program = program;
        }
        dump.device = device;
        uint8_t bytes[midibox::DumpSize];
        midibox::encode(dump, bytes);
        if (!files_.append(path, bytes, sizeof bytes)) return -1;
        ++count;
        files_.pump();
    }
    return count;
}

bool Banks::saveSettings(const Setup& setup, const Part* parts) {
    uint8_t bytes[SetupSize]{};
    memcpy(bytes, "BSS1", 4);
    auto copy = setup;
    Part partCopy[PartCount];
    memcpy(partCopy, parts, sizeof partCopy);
    WriteFields fields{bytes + 4};
    setupFields(copy, partCopy, fields);
    return files_.replace("SETUP.BSS", bytes, sizeof bytes);
}

bool Banks::loadSettings(Setup& setup, Part* parts) {
    uint8_t bytes[SetupSize];
    if (files_.read("SETUP.BSS", bytes, sizeof bytes) != int(sizeof bytes) ||
        memcmp(bytes, "BSS1", 4)) return false;
    ReadFields fields{bytes + 4};
    setupFields(setup, parts, fields);
    for (unsigned i = 0; i < PartCount; ++i) {
        auto& part = parts[i];
        if (!load(part.bank, part.program, part.patch)) {
            part.bank = 0;
            part.program = i;
            factoryPatch(0, i, part.patch);
        }
    }
    return true;
}

} // namespace bulky
