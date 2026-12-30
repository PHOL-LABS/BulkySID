// SPDX-License-Identifier: GPL-3.0-or-later
#include "panel.h"
#include <stdio.h>
#include <string.h>

namespace bulky {
namespace {
const char* const pages[] = {"BulkySID", "Menu", "Patch", "Oscillator", "ADSR",
                            "Filter", "LFO", "Arpeggiator", "Mixer", "Sequencer",
                            "Global", "MIDIbox"};
const char* const switches[] = {"Off", "On"};
const char* const sides[] = {"Left", "Right"};
const char* const models[] = {"6581", "8580 / 6582"};
const char* const sources[] = {"SID", "Soft Piano", "Tine Piano", "Nylon Guitar", "Upright Bass",
                              "Pipe Organ", "Concert Flute", "Muted Trumpet", "Bowed Strings"};
const char* const waves[] = {"Off", "Triangle", "Saw", "Tri+Saw", "Pulse", "Tri+Pulse",
                            "Saw+Pulse", "Tri+Saw+Pulse", "Noise", "Noise+Tri", "Noise+Saw",
                            "Noise+Tri+Saw", "Noise+Pulse", "Noise+Tri+Pulse",
                            "Noise+Saw+Pulse", "All"};
const char* const filters[] = {"No filter mode", "Low pass", "Band pass", "Low+Band", "High pass",
                              "Low+High", "Band+High", "All"};
const char* const routes[] = {"None", "OSC 1", "OSC 2", "OSC 1+2", "OSC 3",
                             "OSC 1+3", "OSC 2+3", "All"};
const char* const destinations[] = {"Off", "Pitch", "Cutoff", "Pulse width"};
const char* const shapes[] = {"Sine", "Triangle", "Saw", "Square", "Sample & Hold"};
const char* const arpModes[] = {"Off", "Up", "Down", "Up / Down", "Random"};
const char* const macros[] = {"Off", "Cutoff", "Resonance", "Volume"};
const char* const clocks[] = {"Internal", "MIDI clock"};
}

unsigned Panel::rows() const {
    constexpr unsigned counts[] = {1, 10, 9, 8, 6, 6, 5, 5, 4, 8, 9, 7};
    return counts[page_];
}

Panel::Field Panel::field() const {
    auto& active = station_.synth.parts[station_.selected];
    auto& patch = active.patch;
    auto& side = patch.side[side_];
    auto& osc = side.osc[oscillator_];
    auto& lfo = patch.lfo[lfo_];
    auto& setup = station_.synth.setup;
    auto& self = const_cast<Panel&>(*this);
    auto byte = [](const char* title, uint8_t& value, int lo, int hi, const char* const* names = nullptr) {
        Field f{title, value, lo, hi}; f.byte = &value; f.names = names; return f;
    };
    auto word = [](const char* title, uint16_t& value, int lo, int hi, int step = 1) {
        Field f{title, value, lo, hi, step}; f.word = &value; return f;
    };
    auto number = [](const char* title, int8_t& value, int lo, int hi) {
        Field f{title, value, lo, hi}; f.signedByte = &value; return f;
    };
    auto action = [](const char* title, Action id) { Field f{title}; f.action = id; return f; };

    switch (page_) {
    case Patch:
        switch (row_) {
        case 0: return byte("Bank", self.bank_, 0, 10);
        case 1: return byte("Program", self.program_, 0, bankPrograms(bank_) - 1);
        case 2: return action("Load patch", Load);
        case 3: return byte("Instrument", patch.sample, 0, 8, sources);
        case 4: return byte("SID model", patch.model, 0, 1, models);
        case 5: return byte("Patch volume", patch.volume, 0, 15);
        case 6: return byte("Pitch bend", patch.bend, 0, 24);
        case 7: return byte("User slot", self.save_, 0, 127);
        default: return action("Save to user slot", Save);
        }
    case Osc:
        switch (row_) {
        case 0: return byte("Side", self.side_, 0, 1, sides);
        case 1: return byte("Oscillator", self.oscillator_, 0, 2);
        case 2: return byte("Waveform", osc.wave, 0, 15, waves);
        case 3: return word("Pulse width", osc.pulse, 0, 4095, 32);
        case 4: return number("Transpose", osc.transpose, -64, 63);
        case 5: return number("Fine tune", osc.fine, -128, 127);
        case 6: return byte("Ring modulation", osc.ring, 0, 1, switches);
        default: return byte("Hard sync", osc.sync, 0, 1, switches);
        }
    case Envelope:
        switch (row_) {
        case 0: return byte("Side", self.side_, 0, 1, sides);
        case 1: return byte("Oscillator", self.oscillator_, 0, 2);
        case 2: return byte("Attack", osc.attack, 0, 15);
        case 3: return byte("Decay", osc.decay, 0, 15);
        case 4: return byte("Sustain", osc.sustain, 0, 15);
        default: return byte("Release", osc.release, 0, 15);
        }
    case Filter:
        switch (row_) {
        case 0: return byte("Side", self.side_, 0, 1, sides);
        case 1: return byte("Mode", side.mode, 0, 7, filters);
        case 2: return byte("Oscillator routing", side.route, 0, 7, routes);
        case 3: return word("Cutoff", side.cutoff, 0, 2047, 16);
        case 4: return byte("Resonance", side.resonance, 0, 15);
        default: return action("Copy to other side", CopySide);
        }
    case LfoPage:
        switch (row_) {
        case 0: return byte("LFO", self.lfo_, 0, 1);
        case 1: return byte("Destination", lfo.target, 0, 3, destinations);
        case 2: return byte("Shape", lfo.wave, 0, 4, shapes);
        case 3: return byte("Rate", lfo.rate, 1, 200);
        default: return number("Depth", lfo.depth, -100, 100);
        }
    case Arp:
        switch (row_) {
        case 0: return byte("Mode", patch.arp, 0, 4, arpModes);
        case 1: return byte("Octaves", patch.octaves, 1, 8);
        case 2: return byte("Gate percent", patch.gate, 1, 100);
        case 3: return byte("MIDI ticks per step", patch.division, 1, 64);
        default: return word("Tempo BPM", setup.tempo, 30, 300);
        }
    case Mixer:
        switch (row_) {
        case 0: return Field{"Part", int(station_.selected), 0, 7};
        case 1: return byte("MIDI channel", active.channel, 0, 17);
        case 2: return byte("Level", active.level, 0, 127);
        default: return number("Pan", active.pan, -64, 63);
        }
    case Sequencer:
        switch (row_) {
        case 0: return action(station_.synth.sequenceRunning() ? "Stop pattern" : "Play pattern", Run);
        case 1: return byte("Target part", setup.seqPart, 0, 7);
        case 2: return word("Tempo BPM", setup.tempo, 30, 300);
        case 3: return byte("Length", setup.length, 1, 16);
        case 4: return byte("MIDI ticks per step", setup.division, 1, 64);
        case 5: return byte("Step", self.seqStep_, 0, 15);
        case 6: return byte("MIDI note", setup.steps[seqStep_].note, 0, 127);
        default: return byte("Velocity", setup.steps[seqStep_].velocity, 0, 127);
        }
    case Global:
        switch (row_) {
        case 0: return byte("Stereo SID pairs", setup.voices, 1, 8);
        case 1: return byte("Master level", setup.level, 0, 100);
        case 2: return byte("Encoder function", setup.macro, 0, 3, macros);
        case 3: return byte("Clock source", setup.externalClock, 0, 1, clocks);
        case 4: return byte("MIDI soft thru", setup.thru, 0, 1, switches);
        case 5: return byte("Arp and seq MIDI out", setup.generatedOut, 0, 1, switches);
        case 6: return action("Save setup", SaveSetup);
        case 7: return action("All sound off", Panic);
        default: return action(audition_ ? "Stop test note" : "Play test note", TryNote);
        }
    case MidiBox:
        switch (row_) {
        case 0: return byte("Device ID", setup.device, 0, 127);
        case 1: return byte("Destination bank", self.mbBank_, 0, 7);
        case 2: return byte("Destination program", self.mbProgram_, 0, 127);
        case 3: return action("Import IMPORT.SYX", Import);
        case 4: return action("Export selected bank", ExportBank);
        case 5: return action("Export current patch", ExportPatch);
        default: return action("Send current patch", Send);
        }
    default: return Field{""};
    }
}

void Panel::edit(const Field& f, int delta) {
    const int value = clamp(f.value + f.step * delta, f.low, f.high);
    if (f.byte) {
        const bool changingChannel = page_ == Mixer && row_ == 1 && value != f.value;
        if (changingChannel) station_.synth.releasePart(station_.selected);
        *f.byte = value;
        if (page_ == Patch && row_ == 0) program_ = clamp<unsigned>(program_, 0, bankPrograms(bank_) - 1);
    } else if (f.word) *f.word = value;
    else if (f.signedByte) *f.signedByte = value;
    else if (page_ == Mixer && row_ == 0) station_.selected = value;
    station_.synth.updatePart(station_.selected);
}

void Panel::run(Action action) {
    auto& synth = station_.synth;
    auto& part = synth.parts[station_.selected];
    switch (action) {
    case Load:
        snprintf(status_, sizeof status_, "%s", station_.load(station_.selected, bank_, program_) ?
                 part.patch.name : "Empty / unsupported");
        break;
    case Save:
        snprintf(status_, sizeof status_, "%s", station_.save(station_.selected, save_) ? "Patch saved" : "SD write failed");
        if (part.bank == 10) { bank_ = 10; program_ = part.program; }
        break;
    case CopySide: part.patch.side[1 - side_] = part.patch.side[side_]; break;
    case Run: synth.sequence(!synth.sequenceRunning()); break;
    case SaveSetup:
        snprintf(status_, sizeof status_, "%s", station_.banks.saveSettings(synth.setup, synth.parts) ?
                 "Setup saved" : "SD write failed");
        break;
    case Import: {
        unsigned rejected;
        const auto count = station_.banks.importFile("IMPORT.SYX", rejected);
        snprintf(status_, sizeof status_, "%u ok / %u error", count % 10000, rejected % 10000);
        break;
    }
    case ExportBank: {
        const auto count = station_.banks.exportFile("EXPORT.SYX", part.bank, synth.setup.device);
        if (count < 0) snprintf(status_, sizeof status_, "SD write failed");
        else snprintf(status_, sizeof status_, "Exported %d", count);
        break;
    }
    case ExportPatch:
        snprintf(status_, sizeof status_, "%s", station_.exportPatch(station_.selected, mbBank_, mbProgram_) ?
                 "PATCH.SYX written" : "Export failed");
        break;
    case Send:
        snprintf(status_, sizeof status_, "%s", station_.sendPatch(station_.selected, mbBank_, mbProgram_, true) ?
                 "Edit buffer sent" : "SID patches only");
        break;
    case Panic: synth.panic(); audition_ = false; break;
    case TryNote: audition_ = !audition_; synth.audition(station_.selected, audition_); break;
    default: break;
    }
}

void Panel::navigate(int delta) {
    const int n = rows();
    row_ = ((int(row_) + delta) % n + n) % n;
}

void Panel::turn(int detents) {
    if (!detents) return;
    status_[0] = 0;
    if (page_ == Live) {
        auto& synth = station_.synth;
        if (synth.asid.soundingChips()) {
            synth.setup.level = clamp<int>(synth.setup.level + detents, 0, 100);
            return;
        }
        auto& patch = synth.parts[station_.selected].patch;
        switch (synth.setup.macro) {
        case 1: for (auto& side : patch.side) side.cutoff = clamp<int>(side.cutoff + detents * 16, 0, 2047); break;
        case 2: for (auto& side : patch.side) side.resonance = clamp<int>(side.resonance + detents, 0, 15); break;
        case 3: patch.volume = clamp<int>(patch.volume + detents, 0, 15); break;
        default: break;
        }
    } else if (editing_) edit(field(), detents);
    else navigate(detents);
}

void Panel::press(Control button) {
    status_[0] = 0;
    auto& part = station_.synth.parts[station_.selected];
    if (button == Control::Back) {
        if (page_ == Live && station_.synth.asid.soundingChips()) station_.synth.asid.stop();
        if (audition_) { station_.synth.audition(station_.selected, false); audition_ = false; }
        if (editing_) editing_ = false;
        else if (page_ > Menu) { page_ = Menu; row_ = menuRow_; }
        else { page_ = Live; row_ = 0; }
        return;
    }
    if (button == Control::Previous || button == Control::Next) {
        const int delta = button == Control::Previous ? -1 : 1;
        if (page_ == Live) {
            const int slots = bankPrograms(part.bank);
            for (int i = 1; i < slots; ++i) {
                const int next = (part.program + delta * i + slots) % slots;
                if (station_.load(station_.selected, part.bank, next)) break;
            }
        } else turn(delta);
        return;
    }
    if (page_ == Live) { page_ = Menu; row_ = menuRow_; }
    else if (page_ == Menu) {
        menuRow_ = row_;
        page_ = Page(row_ + 2);
        row_ = 0;
        bank_ = part.bank;
        program_ = part.program;
    } else {
        const auto selectedField = field();
        if (selectedField.action != None) run(selectedField.action);
        else editing_ = !editing_;
    }
}

void Panel::view(char (&top)[21], char (&bottom)[21]) const {
    const auto& synth = station_.synth;
    const auto& part = synth.parts[station_.selected];
    const auto& patch = part.patch;
    if (page_ == Live) {
        const auto asidChips = synth.asid.soundingChips();
        if (asidChips) {
            snprintf(top, sizeof top, "ASID MIDI");
            snprintf(bottom, sizeof bottom, "%c SID  Level %u", '0' + int(asidChips), synth.setup.level);
            return;
        }
        snprintf(top, sizeof top, "%u %s", station_.selected + 1, patch.name);
        const auto macro = synth.setup.macro;
        if (!macro) snprintf(bottom, sizeof bottom, "Select for menu");
        else {
            const int value = macro == 1 ? patch.side[0].cutoff : macro == 2 ? patch.side[0].resonance : patch.volume;
            snprintf(bottom, sizeof bottom, "%s %d", macros[macro], value);
        }
    } else if (page_ == Menu) {
        snprintf(top, sizeof top, "BulkySID  P%u", station_.selected + 1);
        snprintf(bottom, sizeof bottom, "> %s", pages[row_ + 2]);
    } else {
        const auto f = field();
        snprintf(top, sizeof top, "%s", f.label);
        if (status_[0]) snprintf(bottom, sizeof bottom, "%s", status_);
        else if (f.action != None) {
            if (f.action == Run && synth.sequenceRunning()) snprintf(bottom, sizeof bottom, "Step %u", synth.sequencePosition() + 1);
            else snprintf(bottom, sizeof bottom, "Press Select");
        } else if (f.names) snprintf(bottom, sizeof bottom, "%c %s", editing_ ? '*' : '>', f.names[f.value]);
        else if (page_ == Patch && row_ == 0) snprintf(bottom, sizeof bottom, "%c %s", editing_ ? '*' : '>', bankName(f.value));
        else if (page_ == Mixer && row_ == 1 && (f.value == 0 || f.value == 17))
            snprintf(bottom, sizeof bottom, "%c %s", editing_ ? '*' : '>', f.value ? "Omni" : "Off");
        else if (page_ == LfoPage && row_ == 3)
            snprintf(bottom, sizeof bottom, "%c %d.%d Hz", editing_ ? '*' : '>', f.value / 10, f.value % 10);
        else {
            const bool oneBased = (page_ == Osc && row_ == 1) || (page_ == Envelope && row_ == 1) ||
                                  (page_ == LfoPage && row_ == 0) || (page_ == Mixer && row_ == 0) ||
                                  (page_ == Sequencer && (row_ == 1 || row_ == 5));
            snprintf(bottom, sizeof bottom, "%c %d", editing_ ? '*' : '>', f.value + int(oneBased));
        }
    }
}
}
