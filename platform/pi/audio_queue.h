// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "synth.h"

namespace bulky {

template<typename AudioDevice>
void fillAudioQueue(AudioDevice& audio, Synth& synth) {
    // Circle reports queued frames. The DMA consumer can only free more space.
    unsigned freeFrames = audio.GetQueueSizeFrames() - audio.GetQueueFramesAvail();
    while (freeFrames >= BlockSize) {
        int16_t block[2 * BlockSize];
        synth.render(block, BlockSize);
        if (audio.Write(block, sizeof block) != static_cast<int>(sizeof block)) return;
        freeFrames -= BlockSize;
    }
}

} // namespace bulky
