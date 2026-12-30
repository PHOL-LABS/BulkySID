// SPDX-License-Identifier: GPL-3.0-or-later
#include "synth.h"
#include "samples.h"
#include <math.h>
#include <string.h>

namespace bulky {
namespace {
constexpr unsigned ReleaseMs[] = {6, 24, 48, 72, 114, 168, 204, 240,
                                  300, 750, 1500, 2400, 3000, 9000, 15000, 24000};
constexpr float Pi2 = 6.28318530718f;
float frequency(float note) { return exp2f((note - 69) / 12) * 440; }
unsigned midiChannel(const Part& part) { return part.channel >= 1 && part.channel <= 16 ? part.channel - 1 : 0; }
}

Synth::Synth(SidBackend& backend) : asid(backend), backend_(backend) {
    for (unsigned i = 0; i < PartCount; ++i) {
        factoryPatch(0, i, parts[i].patch);
        parts[i].program = i;
        parts[i].channel = i + 1;
    }
    constexpr uint8_t notes[] = {48, 55, 60, 55, 51, 58, 63, 58};
    for (unsigned i = 0; i < 8; ++i) setup.steps[i] = {notes[i], 95};
}

bool Synth::receives(unsigned part, unsigned ch) const {
    return parts[part].channel == 17 || parts[part].channel == ch + 1;
}

void Synth::write(Voice& voice, unsigned side, unsigned reg, uint8_t value) {
    if (voice.registers[side][reg] == value) return;
    voice.registers[side][reg] = value;
    backend_.write(chip(voice, side), reg, value);
}

void Synth::start(unsigned part, unsigned note, unsigned velocity, Origin source, unsigned ch) {
    Voice* slot = nullptr;
    const unsigned limit = clamp<unsigned>(setup.voices, 1, PairCount);
    for (unsigned i = 0; i < limit; ++i) {
        auto& voice = voices_[i];
        if (voice.active && voice.part == part && voice.source == source &&
            voice.note == note && voice.channel == ch) {
            slot = &voice;
            break;
        }
        if (!voice.active) {
            if (!slot || slot->active) slot = &voice;
        } else if (!slot || (slot->active && ((slot->gate && !voice.gate) ||
                   (slot->gate == voice.gate && voice.stamp < slot->stamp)))) slot = &voice;
    }
    auto& voice = *slot;
    const auto& patch = parts[part].patch;
    if (voice.active) {
        voice.fade = 24;
    } else {
        voice.transition[0] = voice.transition[1] = 0;
        voice.fade = 0;
    }
    voice.part = part;
    voice.note = note;
    voice.velocity = velocity;
    voice.channel = ch;
    voice.source = source;
    voice.stamp = ++nextStamp_;
    voice.sample = patch.sample;
    voice.active = voice.gate = true;
    voice.sustained = false;
    voice.tail = 0;
    voice.auditionFrames = 0;
    voice.samplePosition = voice.envelope = 0;
    for (unsigned side = 0; side < 2; ++side) {
        if (!voice.sample) backend_.reset(chip(voice, side), patch.model);
        memset(voice.registers[side], 0, sizeof voice.registers[side]);
    }
}

void Synth::release(Voice& voice) {
    if (!voice.gate) return;
    voice.gate = false;
    voice.sustained = false;
    unsigned longest = 35;
    for (const auto& side : parts[voice.part].patch.side) {
        for (const auto& osc : side.osc) {
            const auto time = ReleaseMs[osc.release];
            if (osc.wave && time > longest) longest = time;
        }
    }
    voice.tail = (longest + 30) * (SampleRate / 1000);
}

void Synth::end(unsigned part, unsigned note, Origin source, unsigned ch) {
    for (auto& voice : voices_) {
        if (!voice.active || voice.part != part || voice.source != source ||
            voice.note != note || voice.channel != ch) continue;
        if (source == Live && pedal_[ch]) voice.sustained = true;
        else release(voice);
    }
}

void Synth::generated(unsigned part, unsigned note, unsigned velocity, Origin source, unsigned ch) {
    if (velocity) start(part, note, velocity, source, ch);
    else end(part, note, source, ch);
    if (setup.generatedOut && output) {
        const uint8_t message[] = {uint8_t((velocity ? 0x90 : 0x80) | ch),
                                   uint8_t(note), uint8_t(velocity)};
        output->midi(message, 3);
    }
}

void Synth::stopArp(unsigned part) {
    auto& arp = arp_[part];
    if (arp.sounding) generated(part, arp.runningNote, 0, Arp, arp.channel);
    arp.sounding = false;
    arp.ticks = arp.position = arp.gate = 0;
}

void Synth::releasePart(unsigned part) {
    stopArp(part);
    arp_[part] = Arpeggio{};
    if (seqSounding_ && seqPart_ == part) {
        generated(seqPart_, seqNote_, 0, Sequence, seqChannel_);
        seqSounding_ = false;
    }
    for (auto& voice : voices_) if (voice.active && voice.part == part) release(voice);
}

void Synth::updatePart(unsigned part) {
    if (!parts[part].patch.arp) stopArp(part);
}

void Synth::panic() {
    asid.stop();
    for (unsigned i = 0; i < PartCount; ++i) releasePart(i);
    for (auto& value : pedal_) value = false;
    for (auto& voice : voices_) voice.active = false;
    playing_ = false;
}

void Synth::audition(unsigned part, bool on, unsigned durationFrames) {
    if (on) {
        start(part, 60, 100, Audition, midiChannel(parts[part]));
        for (auto& voice : voices_)
            if (voice.active && voice.stamp == nextStamp_) voice.auditionFrames = durationFrames;
    }
    else end(part, 60, Audition, midiChannel(parts[part]));
}

void Synth::channelMessage(const uint8_t* message) {
    const unsigned ch = message[0] & 15, type = message[0] & 0xf0;
    const auto key = message[1];
    if (type == 0xe0) bend_[ch] = (key | (message[2] << 7)) - 8192;
    if (type == 0xb0) {
        const auto value = message[2];
        if (key == 1) wheel_[ch] = value;
        if (key == 64 || key == 121) {
            pedal_[ch] = key == 64 && value >= 64;
            if (!pedal_[ch]) {
                for (auto& voice : voices_)
                    if (voice.active && voice.channel == ch && voice.sustained) release(voice);
            }
        }
        if (key == 121) { bend_[ch] = 0; wheel_[ch] = 0; }
        for (unsigned part = 0; part < PartCount; ++part) {
            if (!receives(part, ch)) continue;
            auto& target = parts[part];
            if (key == 7) target.level = value;
            if (key == 10) target.pan = value - 64;
            if (key == 71 || key == 74) {
                for (auto& side : target.patch.side) {
                    if (key == 71) side.resonance = value >> 3;
                    else side.cutoff = value * 2047u / 127;
                }
            }
            if (key == 120 || key == 123) {
                const auto bit = uint16_t(1u << ch);
                for (auto& held : arp_[part].held) held &= ~bit;
                if (arp_[part].channel == ch) stopArp(part);
                for (auto& voice : voices_) {
                    if (!voice.active || voice.part != part || voice.channel != ch) continue;
                    if (key == 120) voice.active = false;
                    else release(voice);
                }
            }
        }
    }
    if (type != 0x80 && type != 0x90) return;
    const unsigned velocity = type == 0x90 ? message[2] : 0;
    const auto bit = uint16_t(1u << ch);
    for (unsigned part = 0; part < PartCount; ++part) {
        if (!receives(part, ch)) continue;
        auto& arp = arp_[part];
        if (velocity) {
            arp.held[key] |= bit;
            arp.velocity[key] = velocity;
            if (!parts[part].patch.arp) start(part, key, velocity, Live, ch);
        } else {
            arp.held[key] &= ~bit;
            end(part, key, Live, ch);
            if (arp.sounding) {
                bool any = false;
                for (auto held : arp.held) any |= held != 0;
                if (!any) stopArp(part);
            }
        }
    }
}

void Synth::sequence(bool running, bool restart) {
    if (seqSounding_) generated(seqPart_, seqNote_, 0, Sequence, seqChannel_);
    seqSounding_ = false;
    playing_ = running;
    if (restart) step_ = seqTicks_ = 0;
}

void Synth::realtime(uint8_t status) {
    if (status == 0xff) { panic(); return; }
    if (!setup.externalClock) return;
    if (status == 0xf8) tick();
    if (status == 0xfa) sequence(true);
    if (status == 0xfb) sequence(true, false);
    if (status == 0xfc) {
        sequence(false, false);
        for (unsigned part = 0; part < PartCount; ++part) stopArp(part);
    }
}

void Synth::tick() {
    for (unsigned part = 0; part < PartCount; ++part) {
        const auto& patch = parts[part].patch;
        if (!patch.arp) continue;
        auto& arp = arp_[part];
        if (arp.sounding && arp.gate && --arp.gate == 0) {
            generated(part, arp.runningNote, 0, Arp, arp.channel);
            arp.sounding = false;
        }
        if (arp.ticks && --arp.ticks) continue;
        uint8_t notes[128];
        unsigned count = 0;
        for (unsigned n = 0; n < 128; ++n) if (arp.held[n]) notes[count++] = n;
        if (!count) continue;
        const unsigned total = count * patch.octaves;
        unsigned index = arp.position++;
        if (patch.arp == 2) index = total - 1 - index % total;
        else if (patch.arp == 3 && total > 1) {
            index %= 2 * total - 2;
            if (index >= total) index = 2 * total - 2 - index;
        } else if (patch.arp == 4) {
            random_ = random_ * 1664525u + 1013904223u;
            index = (random_ >> 8) % total;
        } else index %= total;
        const unsigned key = notes[index % count];
        unsigned ch = 0;
        while (!(arp.held[key] & (1u << ch))) ++ch;
        arp.runningNote = clamp<unsigned>(key + 12 * (index / count), 0, 127);
        arp.channel = ch;
        arp.ticks = patch.division;
        arp.gate = clamp<unsigned>(patch.division * patch.gate / 100, 1, patch.division);
        arp.sounding = true;
        generated(part, arp.runningNote, arp.velocity[key], Arp, ch);
    }

    if (!playing_) return;
    if (seqSounding_ && seqGate_ && --seqGate_ == 0) {
        generated(seqPart_, seqNote_, 0, Sequence, seqChannel_);
        seqSounding_ = false;
    }
    if (seqTicks_ && --seqTicks_) return;
    step_ %= setup.length;
    const auto next = setup.steps[step_];
    step_ = (step_ + 1) % setup.length;
    seqTicks_ = setup.division;
    if (!next.velocity) return;
    seqPart_ = setup.seqPart;
    seqChannel_ = midiChannel(parts[seqPart_]);
    seqNote_ = next.note;
    seqGate_ = clamp<unsigned>(setup.division * 3 / 4, 1, setup.division);
    seqSounding_ = true;
    generated(seqPart_, seqNote_, next.velocity, Sequence, seqChannel_);
}

void Synth::renderVoice(Voice& voice, float* stereo, unsigned frames) {
    const auto& part = parts[voice.part];
    const auto& patch = part.patch;
    const float gain = (part.level / 127.0f) * (voice.velocity / 127.0f);
    const float left = gain * (part.pan > 0 ? 1 - part.pan / 63.0f : 1);
    const float right = gain * (part.pan < 0 ? 1 + part.pan / 64.0f : 1);
    float pitch = voice.note + patch.bend * bend_[voice.channel] / 8192.0f;
    pitch += wheel_[voice.channel] / 127.0f * sinf(phase_[voice.part][0] * Pi2) * 0.5f;
    float cutoff = 0, pulse = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const auto& lfo = patch.lfo[i];
        const float amount = lfoValue_[voice.part][i] * lfo.depth;
        if (lfo.target == 1) pitch += amount / 16;
        if (lfo.target == 2) cutoff += amount * 12;
        if (lfo.target == 3) pulse += amount * 20;
    }

    if (voice.sample) {
        const auto& sample = instruments[voice.sample - 1];
        const float increment = (float(InstrumentRate) / SampleRate) * exp2f((pitch - sample.root) / 12);
        const float volume = patch.volume / 15.0f;
        for (unsigned frame = 0; frame < frames; ++frame) {
            unsigned index = unsigned(voice.samplePosition);
            if (index + 1 >= sample.size && !sample.loopEnd) { voice.active = false; break; }
            unsigned next = index + 1;
            if (sample.loopEnd && next >= sample.loopEnd) next = sample.loopStart;
            const float a = sample.data[index];
            const float value = a + (sample.data[next] - a) * (voice.samplePosition - index);
            if (voice.gate) voice.envelope = clamp(voice.envelope + 0.01f, 0.0f, 1.0f);
            else voice.envelope *= 0.99945f;
            if (!voice.gate && voice.envelope < 0.002f) { voice.active = false; break; }
            const auto out = value * volume * voice.envelope;
            stereo[2 * frame] += out * left;
            stereo[2 * frame + 1] += out * right;
            voice.transition[0] = voice.transition[1] = int16_t(out);
            voice.samplePosition += increment;
            while (sample.loopEnd && voice.samplePosition >= sample.loopEnd)
                voice.samplePosition -= sample.loopEnd - sample.loopStart;
        }
        return;
    }

    const auto fade = voice.fade;
    for (unsigned side = 0; side < 2; ++side) {
        const auto& params = patch.side[side];
        for (unsigned osc = 0; osc < 3; ++osc) {
            const auto& configuration = params.osc[osc];
            const unsigned reg = 7 * osc;
            const auto hz = frequency(pitch + configuration.transpose + configuration.fine / 100.0f);
            const unsigned f = unsigned(clamp(hz * float(16777216.0 / SidClockHz), 0.0f, 65535.0f));
            const unsigned pw = unsigned(clamp(configuration.pulse + pulse, 0.0f, 4095.0f));
            write(voice, side, reg, f & 255);
            write(voice, side, reg + 1, f >> 8);
            write(voice, side, reg + 2, pw & 255);
            write(voice, side, reg + 3, pw >> 8);
            write(voice, side, reg + 5, (configuration.attack << 4) | configuration.decay);
            write(voice, side, reg + 6, (configuration.sustain << 4) | configuration.release);
            write(voice, side, reg + 4, (configuration.wave << 4) | (configuration.ring << 2) |
                  (configuration.sync << 1) | unsigned(voice.gate && configuration.wave));
        }
        const unsigned fc = unsigned(clamp(params.cutoff + cutoff, 0.0f, 2047.0f));
        write(voice, side, 21, fc & 7);
        write(voice, side, 22, fc >> 3);
        write(voice, side, 23, (params.resonance << 4) | params.route);
        write(voice, side, 24, (params.mode << 4) | patch.volume);
        int16_t samples[BlockSize];
        const unsigned written = backend_.render(chip(voice, side), samples, frames);
        const float weight = side ? right : left;
        const auto previous = voice.transition[side];
        for (unsigned i = 0; i < written; ++i) {
            const float blend = i < fade ? (fade - i) / 24.0f : 0.0f;
            stereo[2 * i + side] += weight * (samples[i] * (1 - blend) + previous * blend);
        }
        if (written) voice.transition[side] = samples[written - 1];
    }
    voice.fade = fade > frames ? fade - frames : 0;
    if (!voice.gate && voice.tail <= frames) voice.active = false;
    else if (!voice.gate) voice.tail -= frames;
}

void Synth::render(int16_t* stereo, unsigned frames) {
    while (frames) {
        if (!setup.externalClock && clockPending_) { tick(); clockPending_ = false; }
        unsigned count = clamp<unsigned>(frames, 1, BlockSize);
        const unsigned speed = setup.tempo * 24;
        constexpr unsigned threshold = SampleRate * 60;
        if (!setup.externalClock) count = clamp<unsigned>((threshold - clock_ + speed - 1) / speed, 1, count);
        for (unsigned part = 0; part < PartCount; ++part) {
            for (unsigned i = 0; i < 2; ++i) {
                const auto& lfo = parts[part].patch.lfo[i];
                auto& phase = phase_[part][i];
                phase += count * lfo.rate / (SampleRate * 10.0f);
                if (phase >= 1) {
                    phase -= 1;
                    random_ = random_ * 1664525u + 1013904223u;
                    randomLfo_[part][i] = (random_ >> 16) / 32767.5f - 1;
                }
                switch (lfo.wave) {
                case 1: lfoValue_[part][i] = 1 - 4 * fabsf(phase - .5f); break;
                case 2: lfoValue_[part][i] = 2 * phase - 1; break;
                case 3: lfoValue_[part][i] = phase < .5f ? 1 : -1; break;
                case 4: lfoValue_[part][i] = randomLfo_[part][i]; break;
                default: lfoValue_[part][i] = sinf(phase * Pi2); break;
                }
            }
        }
        float mixed[2 * BlockSize]{};
        for (auto& voice : voices_) {
            if (!voice.active) continue;
            renderVoice(voice, mixed, count);
            if (voice.auditionFrames) {
                if (voice.auditionFrames <= count) { voice.auditionFrames = 0; release(voice); }
                else voice.auditionFrames -= count;
            }
        }
        asid.mix(mixed, count);
        const float master = setup.level / (100.0f * 32768);
        for (unsigned i = 0; i < 2 * count; ++i) {
            const float x = mixed[i] * master;
            stereo[i] = int16_t(x / (1 + fabsf(x)) * 32767);
        }
        if (!setup.externalClock) {
            clock_ += count * speed;
            if (clock_ >= threshold) { clock_ -= threshold; clockPending_ = true; }
        }
        stereo += 2 * count;
        frames -= count;
    }
}

} // namespace bulky
