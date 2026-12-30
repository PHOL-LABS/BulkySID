// SPDX-License-Identifier: GPL-3.0-or-later
#include "panel.h"
#include "resid_backend.h"
#include "sh1106device.h"
#include <SDCard/emmc.h>
#include <fatfs/ff.h>
#include <circle/actled.h>
#include <circle/cputhrottle.h>
#include <circle/devicenameservice.h>
#include <circle/exceptionhandler.h>
#include <circle/gpiopin.h>
#include <circle/koptions.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>
#include <circle/nulldevice.h>
#include <circle/serial.h>
#include <circle/sound/i2ssoundbasedevice.h>
#include <circle/spinlock.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbmidi.h>
#include <circle/writebuffer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
using namespace bulky;
constexpr unsigned AudioChunk = 256; // stereo words per DMA interrupt

class PiFiles : public Files {
public:
    void (*service)(void*) = nullptr;
    void* context = nullptr;

    int read(const char* path, void* data, unsigned size, unsigned offset) override {
        char name[48], backup[48];
        paths(path, name, backup, "BAK");
        FIL file;
        if (f_open(&file, name, FA_READ) != FR_OK && f_open(&file, backup, FA_READ) != FR_OK)
            return -1;
        UINT read = 0;
        const auto result = offset <= f_size(&file) && f_lseek(&file, offset) == FR_OK
                          ? f_read(&file, data, size, &read) : FR_OK;
        f_close(&file);
        return result == FR_OK ? int(read) : -1;
    }

    bool replace(const char* path, const void* data, unsigned size) override {
        char name[48], temporary[48], backup[48];
        paths(path, name, temporary, "TMP");
        paths(path, name, backup, "BAK");
        if (!write(temporary, data, size, FA_CREATE_ALWAYS)) {
            f_unlink(temporary);
            return false;
        }
        FILINFO info;
        if (f_stat(name, &info) == FR_OK) {
            f_unlink(backup);
            if (f_rename(name, backup) != FR_OK) return false;
        }
        if (f_rename(temporary, name) != FR_OK) {
            f_rename(backup, name);
            return false;
        }
        f_unlink(backup);
        return true;
    }

    bool append(const char* path, const void* data, unsigned size) override {
        char name[48], unused[48];
        paths(path, name, unused, "BAK");
        return write(name, data, size, FA_OPEN_APPEND);
    }

    void pump() override { if (service) service(context); }

private:
    static void paths(const char* path, char (&name)[48], char (&other)[48], const char* extension) {
        snprintf(name, sizeof name, "SD:%s", path);
        snprintf(other, sizeof other, "%s", name);
        auto* dot = strrchr(other, '.');
        if (dot) memcpy(dot + 1, extension, 4);
    }

    bool write(const char* path, const void* data, unsigned size, BYTE mode) {
        FIL file;
        if (f_open(&file, path, FA_WRITE | mode) != FR_OK) return false;
        UINT written = 0;
        const bool ok = !size || f_write(&file, data, size, &written) == FR_OK;
        const auto closed = f_close(&file);
        return ok && closed == FR_OK && size == written;
    }
};

struct BoardConfig {
    // FP4 from the supplied MiniDexed hardware profile.
    unsigned prev = 22, next = 23, back = 27, select = 17, a = 9, b = 10, encoderButton = 0;
    unsigned address = 0x3c, rotation = 0, mirror = 0, reverse = 0, edges = 4;

    void read(PiFiles& files) {
        char config[1024];
        int size = files.read("PANEL.INI", config, sizeof config - 1, 0);
        if (size <= 0) return;
        config[size] = 0;
        for (auto line = strtok(config, "\r\n"); line; line = strtok(nullptr, "\r\n")) {
            const auto eq = strchr(line, '=');
            if (!eq || line[0] == '#') continue;
            *eq = 0;
            if (!strcmp(line, "panel")) {
                if (!strcmp(eq + 1, "fp2")) {
                    prev = next = 0;
                    back = 27; select = 17;
                    a = 22; b = 23;
                    encoderButton = 4;
                }
                continue;
            }
            auto* start = eq + 1;
            char* end = nullptr;
            const auto value = strtoul(start, &end, 0);
            if (end == start) continue;
            if (!strcmp(line, "oled_address") && value >= 3 && value < 120) address = value;
            if (!strcmp(line, "oled_rotation") && value <= 270 && value % 90 == 0) rotation = value;
            if (!strcmp(line, "oled_mirror")) mirror = value != 0;
            if (!strcmp(line, "encoder_reverse")) reverse = value != 0;
            if (!strcmp(line, "encoder_edges") && (value == 1 || value == 2 || value == 4)) edges = value;
            if (value > 27 || value == 1 || value == 2 || value == 3 || value == 14 ||
                value == 15 || (value >= 18 && value <= 21)) continue;
            if (!strcmp(line, "previous")) prev = value;
            if (!strcmp(line, "next")) next = value;
            if (!strcmp(line, "back")) back = value;
            if (!strcmp(line, "select")) select = value;
            if (!strcmp(line, "encoder_a")) a = value;
            if (!strcmp(line, "encoder_b")) b = value;
            if (!strcmp(line, "encoder_button")) encoderButton = value;
        }
    }
};

struct Button {
    CGPIOPin pin;
    unsigned changed = 0;
    bool enabled = false, stable = true, read = true;
    void init(unsigned gpio) {
        if (!gpio) return;
        enabled = true;
        pin.AssignPin(gpio);
        pin.SetMode(GPIOModeInputPullUp);
        stable = read = pin.Read();
    }
    bool pressed(unsigned now) {
        if (!enabled) return false;
        const bool raw = pin.Read();
        if (raw != read) { read = raw; changed = now; }
        if (raw == stable || now - changed < 12000) return false;
        stable = raw;
        return !stable;
    }
};

class Kernel {
public:
    Kernel() : timer_(&interrupt_), logger_(options_.GetLogLevel(), &timer_),
        sd_(&interrupt_, &timer_, &led_), uart_(&interrupt_, TRUE, 0), dinTx_(&uart_, 8192),
        usb_(&interrupt_, &timer_, TRUE), i2c_(CMachineInfo::Get()->GetDevice(DeviceI2CMaster), TRUE),
        audio_(&interrupt_, SampleRate, AudioChunk, false, &i2c_, 0,
               CI2SSoundBaseDevice::DeviceModeTXOnly, 2),
        station_(files_, reSid_), panel_(station_), both_(*this, 3), response_(*this, 0), forward_(*this, 0) {
        station_.synth.output = &both_;
        station_.reply = &response_;
        station_.thru = &forward_;
        files_.context = this;
        files_.service = [](void* context) { static_cast<Kernel*>(context)->serviceIO(); };
    }

    bool initialize() {
        if (!interrupt_.Initialize() || !timer_.Initialize() || !logger_.Initialize(&null_)) return false;
        if (sd_.Initialize() && f_mount(&fat_, "SD:", 1) == FR_OK) {
            f_mkdir("SD:USER");
            f_mkdir("SD:MB");
            config_.read(files_);
            station_.banks.loadSettings(station_.synth.setup, station_.synth.parts);
        }
        if (i2c_.Initialize()) {
            display_ = new CSH1106Device(128, 64, &i2c_, config_.address, config_.rotation, config_.mirror);
            if (!display_->Initialize()) { delete display_; display_ = nullptr; }
        }
        display("      BulkySID", "    Stereo SID");
        readyAt_ = CTimer::GetClockTicks() + 850000;
        uartReady_ = uart_.Initialize(31250);
        uart_.SetOptions(uart_.GetOptions() & ~SERIAL_OPTION_ONLCR);
        usbReady_ = usb_.Initialize();
        buttons_[0].init(config_.prev);
        buttons_[1].init(config_.next);
        buttons_[2].init(config_.select);
        buttons_[3].init(config_.back);
        encoderButton_.init(config_.encoderButton);
        if (config_.a && config_.b && config_.a != config_.b) {
            a_.AssignPin(config_.a);
            b_.AssignPin(config_.b);
            a_.SetMode(GPIOModeInputPullUp);
            b_.SetMode(GPIOModeInputPullUp);
            encoder_ = (a_.Read() << 1) | b_.Read();
            encoderReady_ = true;
        }
        if (!audio_.AllocateQueueFrames(1152)) return false;
        audio_.SetWriteFormat(SoundFormatSigned16, 2);
        audioReady_ = true;
        fillAudio();
        return audio_.Start();
    }

    void run() {
        for (;;) {
            fillAudio();
            pollMidi();
            fillAudio();
            pollPanel();
            fillAudio();
            if (uartReady_) dinTx_.Update(32);
            if (usbMidi_ && outRead_ != outWrite_) {
                const auto& item = usbOut_[outRead_];
                usbMidi_->SendPlainMIDI(0, item.data, item.size, 64);
                outRead_ = (outRead_ + 1) % UsbQueueSize;
            }
            throttle_.Update();
        }
    }

private:
    class Output : public MidiSink {
    public:
        Output(Kernel& root, unsigned port) : root_(root), port_(port) {}
        void select(unsigned port) { port_ = port; }
        void midi(const uint8_t* message, unsigned count) override { root_.send(port_, message, count); }
    private:
        Kernel& root_;
        unsigned port_;
    };

    void fillAudio() {
        if (!audioReady_) return;
        unsigned space = audio_.GetQueueFramesAvail();
        while (space >= 2 * BlockSize) {
            int16_t block[2 * BlockSize];
            station_.synth.render(block, BlockSize);
            if (audio_.Write(block, sizeof block) != sizeof block) break;
            space -= BlockSize;
        }
    }

    void serviceIO() {
        fillAudio();
        pollMidi();
        if (uartReady_) dinTx_.Update(32);
    }

    void send(unsigned port, const uint8_t* data, unsigned count) {
        if ((port & 1) && uartReady_) dinTx_.Write(data, count);
        if (!(port & 2) || !usbMidi_ || count > MidiParser::MaxSysEx) return;
        const unsigned next = (outWrite_ + 1) % UsbQueueSize;
        if (next == outRead_) return;
        auto& item = usbOut_[outWrite_];
        memcpy(item.data, data, count);
        item.size = count;
        outWrite_ = next;
    }

    void pollMidi() {
        if (usbReady_) {
            const bool changed = usb_.UpdatePlugAndPlay();
            if ((changed || firstUsb_) && !usbMidi_) {
                firstUsb_ = false;
                for (unsigned index = 1; index <= 8 && !usbMidi_; ++index)
                    usbMidi_ = static_cast<CUSBMIDIDevice*>(names_.GetDevice("umidi", index, FALSE));
                if (usbMidi_) {
                    usbMidi_->RegisterRemovedHandler(removed, this);
                    usbMidi_->RegisterPacketHandler(received, this);
                }
            }
        }
        uint8_t input[128];
        const int din = uartReady_ ? uart_.Read(input, sizeof input) : 0;
        if (din > 0) {
            response_.select(1); forward_.select(3);
            dinParser_.feed(input, din, station_);
        }
        unsigned length = 0;
        usbLock_.Acquire();
        while (length < sizeof input && usbRead_ != usbWrite_) {
            input[length++] = usbIn_[usbRead_];
            usbRead_ = (usbRead_ + 1) & UsbInMask;
        }
        usbLock_.Release();
        if (length) {
            response_.select(2); forward_.select(1);
            usbParser_.feed(input, length, station_);
        }
        response_.select(3);
    }

    static void received(unsigned cable, u8* packet, unsigned length, unsigned, void* context) {
        auto& root = *static_cast<Kernel*>(context);
        if (cable != 0) return;
        root.usbLock_.Acquire();
        for (unsigned i = 0; i < length; ++i) {
            const unsigned next = (root.usbWrite_ + 1) & UsbInMask;
            if (next == root.usbRead_) break;
            root.usbIn_[root.usbWrite_] = packet[i];
            root.usbWrite_ = next;
        }
        root.usbLock_.Release();
    }

    static void removed(CDevice*, void* context) {
        auto& root = *static_cast<Kernel*>(context);
        root.usbMidi_ = nullptr;
        root.outRead_ = root.outWrite_ = 0;
        root.usbLock_.Acquire();
        root.usbRead_ = root.usbWrite_ = 0;
        root.usbLock_.Release();
        root.usbParser_ = MidiParser{};
        root.station_.synth.panic();
    }

    void display(const char* top, const char* bottom) {
        if (!display_ || (!strcmp(top, previousTop_) && !strcmp(bottom, previousBottom_))) return;
        snprintf(previousTop_, sizeof previousTop_, "%s", top);
        snprintf(previousBottom_, sizeof previousBottom_, "%s", bottom);
        char text[64];
        const int length = snprintf(text, sizeof text, "\x1b" "d+\x1b[H%-20.20s%-20.20s", top, bottom);
        display_->Write(text, length);
    }

    void pollPanel() {
        const unsigned now = CTimer::GetClockTicks();
        if (splash_) {
            if (int32_t(now - readyAt_) < 0) return;
            splash_ = false;
        }
        if (encoderReady_) {
            constexpr int8_t quadrature[] = {0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};
            const unsigned state = (a_.Read() << 1) | b_.Read();
            if ((state ^ encoder_) == 3) transitions_ = 0;
            else transitions_ += quadrature[encoder_ * 4 + state];
            encoder_ = state;
            const int edges = config_.edges;
            if (transitions_ >= edges || transitions_ <= -edges) {
                panel_.turn((transitions_ / edges) * (config_.reverse ? -1 : 1));
                transitions_ = 0;
            }
        }
        for (unsigned i = 0; i < 4; ++i)
            if (buttons_[i].pressed(now)) panel_.press(Control(i));
        if (encoderButton_.pressed(now)) panel_.press(Control::Select);
        if (now - lastDisplay_ < 35000) return;
        lastDisplay_ = now;
        char top[21], bottom[21];
        panel_.view(top, bottom);
        display(top, bottom);
    }

    CActLED led_;
    CKernelOptions options_;
    CDeviceNameService names_;
    CExceptionHandler exception_;
    CInterruptSystem interrupt_;
    CTimer timer_;
    CNullDevice null_;
    CLogger logger_;
    CCPUThrottle throttle_{CPUSpeedMaximum};
    CEMMCDevice sd_;
    FATFS fat_;
    CSerialDevice uart_;
    CWriteBufferDevice dinTx_;
    CUSBHCIDevice usb_;
    CI2CMaster i2c_;
    CI2SSoundBaseDevice audio_;
    PiFiles files_;
    ReSidBackend reSid_;
    Workstation station_;
    Panel panel_;
    Output both_, response_, forward_;
    BoardConfig config_;
    CSH1106Device* display_ = nullptr;
    Button buttons_[4];
    Button encoderButton_;
    CGPIOPin a_, b_;
    unsigned encoder_ = 0, readyAt_ = 0, lastDisplay_ = 0;
    int transitions_ = 0;
    bool encoderReady_ = false, audioReady_ = false, uartReady_ = false, usbReady_ = false;
    bool firstUsb_ = true, splash_ = true;
    char previousTop_[21]{}, previousBottom_[21]{};
    CUSBMIDIDevice* usbMidi_ = nullptr;
    MidiParser dinParser_, usbParser_;
    CSpinLock usbLock_{IRQ_LEVEL};
    static constexpr unsigned UsbInMask = 4095, UsbQueueSize = 32;
    uint8_t usbIn_[UsbInMask + 1]{};
    unsigned usbRead_ = 0, usbWrite_ = 0, outRead_ = 0, outWrite_ = 0;
    struct UsbMessage { unsigned size; uint8_t data[MidiParser::MaxSysEx]; };
    UsbMessage usbOut_[UsbQueueSize];
};
}

int main() {
    auto* kernel = new Kernel;
    if (!kernel->initialize()) return 0;
    kernel->run();
    return 0;
}
