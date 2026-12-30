// SPDX-License-Identifier: GPL-3.0-or-later
#include "workstation.h"

namespace bulky {

bool Workstation::load(unsigned part, unsigned bank, unsigned program) {
    Patch patch;
    if (!banks.load(bank, program, patch)) return false;
    auto& target = synth.parts[part];
    synth.releasePart(part);
    target.bank = bank;
    target.program = program;
    target.patch = patch;
    return true;
}

bool Workstation::save(unsigned part, unsigned program) {
    auto& target = synth.parts[part];
    if (!banks.save(program, target.patch)) return false;
    target.bank = 10;
    target.program = program;
    return true;
}

bool Workstation::sendPatch(unsigned part, unsigned bank, unsigned program, bool buffer) {
    uint8_t bytes[midibox::DumpSize];
    if (!reply || !patchMessage(part, bank, program, buffer, bytes)) return false;
    reply->midi(bytes, sizeof bytes);
    return true;
}

bool Workstation::exportPatch(unsigned part, unsigned bank, unsigned program) {
    uint8_t bytes[midibox::DumpSize];
    return patchMessage(part, bank, program, false, bytes) &&
           files_.replace("PATCH.SYX", bytes, sizeof bytes);
}

bool Workstation::patchMessage(unsigned part, unsigned bank, unsigned program, bool buffer,
                              uint8_t* bytes) {
    if (bank > 7 || program > 127) return false;
    const auto& active = synth.parts[part];
    midibox::Dump dump, original;
    const bool preserve = active.bank >= 2 && active.bank < 10 &&
                          banks.raw(active.bank - 2, active.program, original);
    if (!midibox::fromPatch(active.patch, dump, preserve ? &original : nullptr)) return false;
    dump.device = synth.setup.device;
    dump.bank = buffer ? 0 : bank;
    dump.program = buffer ? 0 : program;
    dump.type = buffer ? 8 : 0;
    midibox::encode(dump, bytes);
    return true;
}

void Workstation::sysex(const uint8_t* message, unsigned count) {
    if (count >= 2 && message[1] == 0x2d) {
        synth.asid.receive(message, count);
        return;
    }
    if (!midibox::header(message, count) || message[5] != synth.setup.device) return;
    const auto command = message[6];
    bool acknowledge = false;
    if (command == 1 && count == 11) {
        if (message[7] == 8) sendPatch(selected, 0, 0, true);
        else if (message[7] == 0 && reply) {
            midibox::Dump dump;
            if (!banks.raw(message[8], message[9], dump)) return;
            dump.device = synth.setup.device;
            uint8_t bytes[midibox::DumpSize];
            midibox::encode(dump, bytes);
            reply->midi(bytes, sizeof bytes);
        }
    } else if (command == 2) {
        midibox::Dump dump;
        if (!midibox::decode(message, count, dump)) return;
        if (dump.type == 0) acknowledge = banks.store(dump);
        else {
            Patch patch;
            if (midibox::toPatch(dump, patch)) {
                synth.releasePart(selected);
                synth.parts[selected].patch = patch;
                acknowledge = true;
            }
        }
    } else if (command == 0x0c && count >= 9) {
        if (message[7] == 8) synth.panic();
        if (message[7] == 9) synth.audition(selected, true, SampleRate / 2);
    } else if (command == 0x0f && count == 8) acknowledge = true;
    if (acknowledge && reply) {
        const uint8_t response[] = {0xf0, 0, 0, 0x7e, 0x4b, synth.setup.device, 0x0f, 1, 0xf7};
        reply->midi(response, sizeof response);
    }
}

void Workstation::midi(const uint8_t* message, unsigned count) {
    if (!count) return;
    if (synth.setup.thru && thru) thru->midi(message, count);
    const auto status = message[0];
    if (status >= 0xf8) { synth.realtime(status); return; }
    if (status == 0xf0) { sysex(message, count); return; }
    if (status < 0x80 || status >= 0xf0) return;
    const unsigned channel = status & 15, type = status >> 4;
    if (count != (type == 12 || type == 13 ? 2u : 3u)) return;
    if (type == 0xb && (message[1] == 0 || message[1] == 32)) {
        bankSelect_[channel] = message[2];
        hasBankSelect_[channel] = true;
    } else if (type == 0xc) {
        for (unsigned part = 0; part < PartCount; ++part) {
            const auto partChannel = synth.parts[part].channel;
            const unsigned bank = hasBankSelect_[channel] ? bankSelect_[channel] : synth.parts[part].bank;
            if (partChannel == 17 || partChannel == channel + 1) load(part, bank, message[1]);
        }
    } else synth.channelMessage(message);
}

} // namespace bulky
