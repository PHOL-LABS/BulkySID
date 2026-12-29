// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "patch.h"

namespace bulky {

namespace midibox {
constexpr unsigned DumpSize = 1036;
constexpr unsigned PatchBytes = 512;
struct Dump {
    uint8_t device = 0, type = 0, bank = 0, program = 0;
    uint8_t data[PatchBytes]{};
};

bool header(const uint8_t* message, unsigned size);
bool decode(const uint8_t* message, unsigned size, Dump& patch);
void encode(const Dump& patch, uint8_t* message);
bool toPatch(const Dump& dump, Patch& patch);
bool fromPatch(const Patch& patch, Dump& dump, const Dump* original = nullptr);
} // namespace midibox

} // namespace bulky
