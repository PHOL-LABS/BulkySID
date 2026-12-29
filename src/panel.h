// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "workstation.h"

namespace bulky {
enum class Control { Previous, Next, Select, Back };

class Panel {
public:
    explicit Panel(Workstation& station) : station_(station) {}
    void turn(int detents);
    void press(Control button);
    void view(char (&top)[21], char (&bottom)[21]) const;

private:
    enum Page { Live, Menu, Patch, Osc, Envelope, Filter, LfoPage, Arp,
                Mixer, Sequencer, Global, MidiBox, PageCount };
    enum Action { None, Load, Save, CopySide, Run, SaveSetup, Import, ExportBank, ExportPatch,
                  Send, Panic, TryNote };
    struct Field {
        const char* label;
        int value = 0, low = 0, high = 0, step = 1;
        uint8_t* byte = nullptr;
        int8_t* signedByte = nullptr;
        uint16_t* word = nullptr;
        const char* const* names = nullptr;
        Action action = None;
    };

    Field field() const;
    unsigned rows() const;
    void edit(const Field& field, int delta);
    void run(Action action);
    void navigate(int delta);

    Workstation& station_;
    Page page_ = Live;
    unsigned row_ = 0, menuRow_ = 0;
    bool editing_ = false, audition_ = false;
    uint8_t side_ = 0, oscillator_ = 0, lfo_ = 0, seqStep_ = 0;
    uint8_t bank_ = 0, program_ = 0, save_ = 0;
    uint8_t mbBank_ = 0, mbProgram_ = 0;
    char status_[21]{};
};
}
