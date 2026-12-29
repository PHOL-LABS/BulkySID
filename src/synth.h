// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "midi.h"
#include "patch.h"
#include "sid_backend.h"

namespace bulky {

class Synth {
public:
    explicit Synth(SidBackend& backend);
    Part parts[PartCount];
    Setup setup;
    MidiSink* output = nullptr;

    void channelMessage(const uint8_t* message);
    void realtime(uint8_t status);
    void render(int16_t* stereo, unsigned frames);
    void releasePart(unsigned part);
    void panic();
    void sequence(bool running, bool restart = true);
    bool sequenceRunning() const { return playing_; }
    unsigned sequencePosition() const { return step_; }
    void updatePart(unsigned part);
    void audition(unsigned part, bool on, unsigned durationFrames = 0);

private:
    enum Origin : uint8_t { Live, Arp, Sequence, Audition };
    struct Voice {
        uint8_t registers[2][25]{};
        unsigned part = 0, note = 0, velocity = 0, channel = 0, source = 0;
        uint8_t sample = 0;
        uint64_t stamp = 0;
        unsigned tail = 0, auditionFrames = 0;
        float samplePosition = 0.0f, envelope = 0.0f;
        bool active = false, gate = false, sustained = false;
        int16_t transition[2]{};
        unsigned fade = 0;
    };
    struct Arpeggio {
        uint16_t held[128]{};
        uint8_t velocity[128]{};
        unsigned position = 0, ticks = 0, gate = 0, runningNote = 0, channel = 0;
        bool sounding = false;
    };

    void start(unsigned part, unsigned note, unsigned velocity, Origin source, unsigned channel);
    void end(unsigned part, unsigned note, Origin source, unsigned channel);
    void release(Voice& voice);
    void generated(unsigned part, unsigned note, unsigned velocity, Origin source, unsigned channel);
    void stopArp(unsigned part);
    void tick();
    void write(Voice& voice, unsigned side, unsigned reg, uint8_t value);
    void renderVoice(Voice& voice, float* stereo, unsigned frames);
    bool receives(unsigned part, unsigned channel) const;
    unsigned chip(const Voice& voice, unsigned side) const { return 2 * (&voice - voices_) + side; }

    SidBackend& backend_;
    Voice voices_[PairCount];
    Arpeggio arp_[PartCount];
    int bend_[16]{};
    uint8_t wheel_[16]{};
    bool pedal_[16]{};
    float phase_[PartCount][2]{}, lfoValue_[PartCount][2]{}, randomLfo_[PartCount][2]{};
    uint32_t random_ = 11971;
    uint64_t nextStamp_ = 0;
    unsigned clock_ = 0, step_ = 0, seqTicks_ = 0, seqGate_ = 0;
    unsigned seqNote_ = 0, seqChannel_ = 0, seqPart_ = 0;
    bool playing_ = false, seqSounding_ = false, clockPending_ = true;
};

} // namespace bulky
