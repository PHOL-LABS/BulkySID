// SPDX-License-Identifier: GPL-3.0-or-later
#include "midi.h"

namespace bulky {

void MidiParser::feed(const uint8_t* bytes, unsigned count, MidiSink& sink) {
    for (unsigned i = 0; i < count; ++i) push(bytes[i], sink);
}

void MidiParser::push(uint8_t byte, MidiSink& sink) {
    if (byte >= 0xf8) {
        sink.midi(&byte, 1);
        return;
    }

    if (sysex_) {
        if (byte == 0xf7) {
            if (!discard_ && count_ < MaxSysEx) {
                message_[count_++] = byte;
                sink.midi(message_, count_);
            }
            count_ = 0;
            sysex_ = false;
            return;
        }
        if (byte < 0x80) {
            if (count_ < MaxSysEx) message_[count_++] = byte;
            else discard_ = true;
            return;
        }
        sysex_ = false;
    }

    if (byte & 0x80) {
        running_ = byte < 0xf0 ? byte : 0;
        count_ = 0;
        if (byte == 0xf0) {
            message_[count_++] = byte;
            sysex_ = true;
            discard_ = false;
            return;
        }
        const uint8_t type = byte >> 4;
        if (running_) wanted_ = type == 0xc || type == 0xd ? 2 : 3;
        else wanted_ = byte == 0xf2 ? 3 : (byte == 0xf1 || byte == 0xf3) ? 2 : 1;
        message_[count_++] = byte;
    } else {
        if (!count_) {
            if (!running_) return;
            message_[count_++] = running_;
        }
        message_[count_++] = byte;
    }

    if (count_ == wanted_) {
        sink.midi(message_, count_);
        count_ = 0;
    }
}

} // namespace bulky
