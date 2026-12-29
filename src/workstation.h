// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "storage.h"
#include "synth.h"

namespace bulky {

class Workstation : public MidiSink {
public:
    Workstation(Files& files, SidBackend& backend) : synth(backend), banks(files), files_(files) {}
    Synth synth;
    Banks banks;
    MidiSink* reply = nullptr;
    MidiSink* thru = nullptr;
    unsigned selected = 0;

    bool load(unsigned part, unsigned bank, unsigned program);
    bool save(unsigned part, unsigned program);
    bool sendPatch(unsigned part, unsigned bank, unsigned program, bool buffer);
    bool exportPatch(unsigned part, unsigned bank, unsigned program);
    void midi(const uint8_t* message, unsigned count) override;

private:
    void sysex(const uint8_t* message, unsigned count);
    bool patchMessage(unsigned part, unsigned bank, unsigned program, bool buffer, uint8_t* bytes);
    Files& files_;
    uint8_t bankSelect_[16]{};
    bool hasBankSelect_[16]{};
};

} // namespace bulky
