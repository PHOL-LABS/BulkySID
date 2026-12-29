// SPDX-License-Identifier: GPL-3.0-or-later
#include "panel.h"
#include "resid_backend.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {
using namespace bulky;
using Bytes = std::vector<uint8_t>;

void check(bool valid, const char* text) {
    if (valid) return;
    std::cerr << "FAIL: " << text << '\n';
    std::exit(1);
}

class MemorySD : public Files {
public:
    std::map<std::string, Bytes> files;
    int read(const char* path, void* data, unsigned size, unsigned offset) override {
        const auto pos = files.find(path);
        if (pos == files.end()) return -1;
        const auto& file = pos->second;
        if (offset >= file.size()) return 0;
        size = std::min<size_t>(size, file.size() - offset);
        std::memcpy(data, file.data() + offset, size);
        return size;
    }
    bool replace(const char* path, const void* data, unsigned size) override {
        files[path].clear();
        return append(path, data, size);
    }
    bool append(const char* path, const void* data, unsigned size) override {
        if (size) {
            const auto* bytes = static_cast<const uint8_t*>(data);
            files[path].insert(files[path].end(), bytes, bytes + size);
        }
        return true;
    }
};

struct Capture : MidiSink {
    std::vector<Bytes> events;
    void midi(const uint8_t* message, unsigned count) override {
        events.emplace_back(message, message + count);
    }
};

void testMidiParser() {
    MidiParser midi;
    Capture capture;
    const uint8_t input[] = {0x90, 60, 0xf8, 100, 64, 0, 0xf2, 0x10, 0x11,
                             70, 0, 0xf0, 1, 0xf8, 2, 0xf7, 0xc3, 5, 6};
    midi.feed(input, 6, capture);
    midi.feed(input + 6, sizeof input - 6, capture);
    const std::vector<Bytes> expected = {{0xf8}, {0x90, 60, 100}, {0x90, 64, 0},
        {0xf2, 0x10, 0x11}, {0xf8}, {0xf0, 1, 2, 0xf7}, {0xc3, 5}, {0xc3, 6}};
    check(capture.events == expected, "MIDI framing, running status and interleaved clock");
    Bytes overflow(4190, 1);
    overflow.front() = 0xf0;
    overflow.back() = 0xf7;
    midi.feed(overflow.data(), overflow.size(), capture);
    check(capture.events == expected, "Oversized SysEx is consumed as a single invalid message");
}

void testBanks() {
    MemorySD sd;
    ReSidBackend backend;
    Workstation station(sd, backend);
    Capture capture;
    station.reply = &capture;
    auto& bank = station.banks;
    auto& synth = station.synth;
    auto patch = synth.parts[4].patch;
    patch.side[0].osc[0].transpose = -64;
    patch.side[0].osc[0].fine = -128;
    patch.side[1].osc[2].fine = 127;
    patch.side[0].cutoff = 2047;
    patch.lfo[1] = {3, 4, 200, -100};
    check(bank.save(127, patch), "Save native patch");
    Patch loaded;
    check(bank.load(10, 127, loaded), "Reload native patch");
    check(loaded.side[0].cutoff == 2047 && loaded.side[0].osc[0].fine == -128 &&
          loaded.side[1].osc[2].fine == 127 && loaded.lfo[1].depth == -100, "Native fields round trip");
    midibox::Dump source;
    source.bank = 1;
    source.program = 62;
    check(midibox::fromPatch(loaded, source), "Native SID can be exported");
    source.data[0x1ff] = 0xa5;
    std::array<uint8_t, midibox::DumpSize> wire{};
    midibox::encode(source, wire.data());
    check(wire[10 + 2 * 511] == 5 && wire[11 + 2 * 511] == 10, "SysEx low nibble first");
    midibox::Dump roundtrip;
    check(midibox::decode(wire.data(), wire.size(), roundtrip), "Decode reference-format MIDIbox packet");
    check(std::equal(std::begin(source.data), std::end(source.data), roundtrip.data),
          "MIDIbox payload round trips including unsupported data");
    wire[15] ^= 1;
    check(!midibox::decode(wire.data(), wire.size(), roundtrip), "Checksum validation");
    sd.append("IMPORT.SYX", wire.data(), wire.size());
    midibox::encode(source, wire.data());
    sd.append("IMPORT.SYX", wire.data(), wire.size());
    unsigned errors = 0;
    check(bank.importFile("IMPORT.SYX", errors) == 1 && errors == 1, "Import mixed valid and invalid bank");
    check(station.load(0, 3, 62), "Select MIDIbox bank program");
    check(station.exportPatch(0, 5, 42), "Export patch to SD");
    auto& exported = sd.files["PATCH.SYX"];
    check(midibox::decode(exported.data(), exported.size(), roundtrip) &&
          roundtrip.bank == 5 && roundtrip.program == 42 &&
          roundtrip.data[511] == 0xa5, "Patch export preserves non-rendered original bytes");
    check(bank.exportFile("EXPORT.SYX", 3, 12) == 1, "Export raw MIDIbox bank");
    const uint8_t request[] = {0xf0, 0, 0, 0x7e, 0x4b, 0, 1, 0, 1, 62, 0xf7};
    station.midi(request, sizeof request);
    check(capture.events.size() == 1 && capture.events[0][9] == 62, "MIDIbox live dump request");
    synth.setup.tempo = 271;
    synth.setup.steps[15] = {91, 63};
    synth.parts[7].pan = -64;
    check(bank.saveSettings(synth.setup, synth.parts), "Save setup");
    Workstation reboot(sd, backend);
    check(reboot.banks.loadSettings(reboot.synth.setup, reboot.synth.parts) &&
          reboot.synth.parts[0].bank == 3 && reboot.synth.parts[7].pan == -64 &&
          reboot.synth.setup.tempo == 271 && reboot.synth.setup.steps[15].note == 91,
          "Reload setup, pattern and referenced patch");
}

void testSoundAndControls() {
    MemorySD sd;
    ReSidBackend backend;
    Workstation station(sd, backend);
    auto& synth = station.synth;
    int16_t block[2 * BlockSize];
    const uint8_t key[] = {0x90, 60, 110};
    const uint8_t stop[] = {0x80, 60, 0};
    synth.parts[0].pan = -64;
    station.midi(key, sizeof key);
    int peak = 0;
    for (unsigned i = 0; i < 80; ++i) {
        synth.render(block, BlockSize);
        for (unsigned frame = 0; frame < BlockSize; ++frame) {
            peak = std::max(peak, std::abs(int(block[2 * frame])));
            check(block[2 * frame + 1] == 0, "Hard panning");
        }
    }
    check(peak > 100, "Audible reSID synthesis");
    station.midi(stop, sizeof stop);
    for (unsigned i = 0; i < 200; ++i) synth.render(block, BlockSize);
    check(std::all_of(std::begin(block), std::end(block), [](short v) { return !v; }),
          "Release completes");

    Panel panel(station);
    char top[21], bottom[21];
    panel.turn(2);
    check(synth.parts[0].patch.side[0].cutoff == 1332, "Live encoder cutoff assignment");
    panel.press(Control::Select);
    panel.view(top, bottom);
    check(!std::strcmp(bottom, "> Patch"), "Enter menu");
    panel.press(Control::Select);
    panel.press(Control::Select); panel.turn(1); panel.press(Control::Select);
    panel.turn(2); panel.press(Control::Select);
    check(synth.parts[0].patch.sample == 1, "Load sample bank from panel");
    station.midi(key, sizeof key);
    synth.render(block, BlockSize);
    check(std::any_of(std::begin(block), std::end(block), [](short v) { return v != 0; }),
          "Audible original PCM sample");

    Capture output;
    synth.output = &output;
    synth.panic();
    synth.setup.externalClock = 1;
    synth.parts[0].patch.arp = 1;
    station.midi(key, sizeof key);
    synth.realtime(0xfa);
    for (int i = 0; i < 32; ++i) synth.realtime(0xf8);
    synth.realtime(0xfc);
    check(!synth.sequenceRunning() && output.events.size() >= 16, "Clocked arp and sequence emit notes");
    for (const auto& event : output.events) check(event.size() == 3, "Generated MIDI framing");
    check(output.events.back()[0] == 0x80, "Clock stop sends final gate off");

    synth.panic();
    for (unsigned part = 0; part < 8; ++part) {
        check(station.load(part, 0, 2), "Select all stereo SID pairs");
        const uint8_t note[] = {uint8_t(0x90 + part), uint8_t(48 + part), 120};
        station.midi(note, sizeof note);
    }
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < SampleRate / BlockSize; ++i) synth.render(block, BlockSize);
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start);
    std::cout << "16-SID host render: " << elapsed.count() << " s for 1 s of audio\n";
}
}

int main() {
    testMidiParser();
    testBanks();
    testSoundAndControls();
    std::cout << "BulkySID checks passed\n";
}
