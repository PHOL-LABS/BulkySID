// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "sysex.h"

namespace bulky {

class Files {
public:
    virtual int read(const char* path, void* data, unsigned size, unsigned offset = 0) = 0;
    virtual bool replace(const char* path, const void* data, unsigned size) = 0;
    virtual bool append(const char* path, const void* data, unsigned size) = 0;
    virtual void pump() {}
protected:
    ~Files() = default;
};

class Banks {
public:
    explicit Banks(Files& files) : files_(files) {}
    bool load(unsigned bank, unsigned program, Patch& patch);
    bool save(unsigned program, const Patch& patch);
    bool raw(unsigned bank, unsigned program, midibox::Dump& output);
    bool store(const midibox::Dump& patch);
    unsigned importFile(const char* path, unsigned& rejected);
    int exportFile(const char* path, unsigned bank, unsigned device);
    bool saveSettings(const Setup& setup, const Part* parts);
    bool loadSettings(Setup& setup, Part* parts);

private:
    Files& files_;
};

} // namespace bulky
