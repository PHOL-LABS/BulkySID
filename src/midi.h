// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bulky {

class MidiSink {
public:
    virtual void midi(const uint8_t* message, unsigned count) = 0;
protected:
    ~MidiSink() = default;
};

class MidiParser {
public:
    void feed(const uint8_t* bytes, unsigned count, MidiSink& sink);
    static constexpr unsigned MaxSysEx = 1040;

private:
    void push(uint8_t byte, MidiSink& sink);
    uint8_t message_[MaxSysEx]{};
    unsigned count_ = 0, wanted_ = 0;
    uint8_t running_ = 0;
    bool sysex_ = false, discard_ = false;
};

} // namespace bulky
