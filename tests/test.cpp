// SPDX-License-Identifier: GPL-3.0-or-later
#include "panel.h"
#include "resid_backend.h"
#include "audio_queue.h"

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

void testAudioQueue() {
    struct DacQueue {
        unsigned queued = 0, writes = 0;
        int peak = 0;
        unsigned GetQueueSizeFrames() const { return 1152; }
        unsigned GetQueueFramesAvail() const { return queued; }
        int Write(const int16_t* samples, size_t bytes) {
            const auto frames = bytes / (2 * sizeof(*samples));
            check(queued + frames <= GetQueueSizeFrames(), "Audio refill fits the remaining queue space");
            queued += frames;
            ++writes;
            for (unsigned i = 0; i < 2 * frames; ++i) peak = std::max(peak, std::abs(int(samples[i])));
            return bytes;
        }
    } dac;
    ReSidBackend backend;
    Synth synth(backend);
    fillAudioQueue(dac, synth);
    check(dac.queued == dac.GetQueueSizeFrames() && dac.writes != 0, "Startup primes an empty DAC queue");
    const auto writes = dac.writes;
    fillAudioQueue(dac, synth);
    check(dac.writes == writes, "Full DAC queue does not request more audio");

    synth.audition(0, true);
    for (unsigned i = 0; i < 8; ++i) {
        dac.queued -= 2 * BlockSize; // One 128-frame stereo DMA transfer.
        fillAudioQueue(dac, synth);
        check(dac.queued == dac.GetQueueSizeFrames(), "Refill follows DMA consumption");
    }
    check(dac.peak > 100, "Audible SID samples are written to the DAC queue");
}

void testAsid() {
    class RegisterLog : public SidBackend {
    public:
        std::vector<std::array<unsigned, 3>> writes;
        std::vector<std::array<unsigned, 2>> models;
        unsigned resets = 0, cycles = 0;
        void reset(unsigned chip, bool model) override { ++resets; setModel(chip, model); }
        void setModel(unsigned chip, bool model) override { models.push_back({chip, model}); }
        void write(unsigned chip, unsigned address, uint8_t value) override {
            writes.push_back({chip, address, value});
        }
        void advance(unsigned, unsigned count) override { cycles += count; }
        unsigned render(unsigned, int16_t*, unsigned) override { return 0; }
    } log;

    AsidPlayer decoder(log);
    // Positions 0, 7, 18, 21, 22 and 25 span the four mask groups.
    // ASID slots 22 and 25 both write oscillator 1's control register.
    const uint8_t packed[] = {0xf0, 0x2d, 0x51, 1, 1, 16, 19, 1, 0, 16, 16,
                              0x12, 0x34, 3, 0x0f, 0x20, 1, 0xf7};
    decoder.receive(packed, sizeof packed - 1);
    check(log.writes.empty(), "Reject incomplete ASID message atomically");
    Bytes invalid(std::begin(packed), std::end(packed));
    invalid.erase(invalid.end() - 2);
    decoder.receive(invalid.data(), invalid.size());
    check(log.writes.empty(), "Reject ASID mask/data mismatch atomically");
    invalid.assign(std::begin(packed), std::end(packed));
    invalid[8] = 0x80;
    decoder.receive(invalid.data(), invalid.size());
    check(log.writes.empty(), "Reject non-MIDI data bytes in ASID frame");

    const uint8_t model[] = {0xf0, 0x2d, 0x32, 2, 0, 0xf7};
    decoder.receive(model, sizeof model);
    decoder.receive(packed, sizeof packed);
    constexpr unsigned chip = FirstAsidChip + 2;
    const std::vector<std::array<unsigned, 3>> expected = {
        {chip, 0, 0x92}, {chip, 8, 0x34}, {chip, 0x15, 0x83}, {chip, 0x18, 0x0f},
        {chip, 4, 0x20}, {chip, 4, 0x81}
    };
    check(log.writes == expected && log.resets == 1 && log.cycles == expected.size(),
          "Restore ASID high bits, preserve duplicate register writes, and select SID 3");
    check(log.models == std::vector<std::array<unsigned, 2>>{{chip, 0}}, "Apply ASID SID model");

    MemorySD sd;
    ReSidBackend backend;
    Workstation station(sd, backend);
    MidiParser midi;
    Panel panel(station);
    char top[21], bottom[21];
    int16_t pcm[2 * BlockSize];
    const uint8_t tone[] = {0xf0, 0x2d, 0x4e, 0x33, 0, 0, 3, 0, 0, 0, 0,
                            0x34, 0x12, 0, 0x70, 0x0f, 0x21, 0xf7};
    const uint8_t realtime = 0xf8;
    midi.feed(tone, 6, station);
    midi.feed(&realtime, 1, station);
    midi.feed(tone + 6, sizeof tone - 6, station);
    check(station.synth.asid.soundingChips() == 1, "Start on first DeepSID register frame");
    panel.view(top, bottom);
    check(!std::strcmp(top, "ASID MIDI"), "Panel indicates active ASID");
    panel.turn(2);
    check(station.synth.setup.level == 84, "Live encoder adjusts ASID master level");
    for (unsigned i = 0; i < 80; ++i) station.synth.render(pcm, BlockSize);
    for (unsigned i = 0; i < BlockSize; ++i)
        check(pcm[2 * i] == pcm[2 * i + 1], "Single ASID SID is centered");
    check(std::any_of(std::begin(pcm), std::end(pcm), [](short v) { return std::abs(int(v)) > 100; }),
          "ASID plays real reSID audio through the workstation mixer");

    uint8_t volume[] = {0xf0, 0x2d, 0x4e, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0xf7};
    midi.feed(volume, sizeof volume, station);
    station.synth.render(pcm, BlockSize);
    check(!station.synth.asid.soundingChips() &&
          std::all_of(std::begin(pcm), std::end(pcm), [](short v) { return v == 0; }),
          "DeepSID volume-only pause silences the ASID chip");
    volume[11] = 15;
    midi.feed(volume, sizeof volume, station);
    station.synth.render(pcm, BlockSize);
    check(std::any_of(std::begin(pcm), std::end(pcm), [](short v) { return std::abs(int(v)) > 100; }),
          "DeepSID volume-only resume retains oscillator registers");

    Bytes second(std::begin(tone), std::end(tone));
    second[2] = 0x50;
    second[11] = 0x52;
    midi.feed(second.data(), second.size(), station);
    for (unsigned i = 0; i < 8; ++i) station.synth.render(pcm, BlockSize);
    check(station.synth.asid.soundingChips() == 2, "DeepSID second chip");
    bool stereo = false;
    for (unsigned i = 0; i < BlockSize; ++i) stereo |= pcm[2 * i] != pcm[2 * i + 1];
    check(stereo, "Multi-SID ASID uses stereo routing");

    const uint8_t key[] = {0x90, 60, 110};
    midi.feed(key, sizeof key, station);
    const uint8_t stop[] = {0xf0, 0x2d, 0x4d, 0xf7};
    midi.feed(stop, sizeof stop, station);
    for (unsigned i = 0; i < 10; ++i) station.synth.render(pcm, BlockSize);
    check(!station.synth.asid.soundingChips() &&
          std::any_of(std::begin(pcm), std::end(pcm), [](short v) { return std::abs(int(v)) > 100; }),
          "Stopping ASID leaves live MIDI synthesis active");
    const uint8_t start[] = {0xf0, 0x2d, 0x4c, 0xf7};
    midi.feed(start, sizeof start, station);
    midi.feed(tone, sizeof tone, station);
    check(station.synth.asid.soundingChips() == 1, "Explicit ASID start accepts a new stream");
    station.synth.panic();
    check(!station.synth.asid.soundingChips(), "Panic silences ASID");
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
    testAudioQueue();
    testAsid();
    testBanks();
    testSoundAndControls();
    std::cout << "BulkySID checks passed\n";
}
