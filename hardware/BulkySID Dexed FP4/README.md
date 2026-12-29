# BulkySID four-button faceplate

Open `LoopABM FP4.kicad_pro` in KiCad 9 or open the board directly. The front
silkscreen carries the centered BulkySID wordmark. The OLED window, button
cutouts, mounting holes, and 100 × 35 mm outline follow the supplied faceplate.

![BulkySID FP4 front panel](LoopABM%20FP4-front.png)

| Legend | GPIO | BulkySID function |
|---|---:|---|
| SELECT | 17 | Enter, edit or confirm |
| PLAY/STOP | 27 | Back |
| PREV | 22 | Previous |
| NEXT | 23 | Next |

`LoopABM FP4-gerbers.zip` contains the refreshed fabrication outputs. The
front SVG shows the updated silkscreen and board outline. The existing project
filenames are retained so the original project and libraries stay associated.

The original mechanical design is tebl’s BulkyMIDI-32 Dexed FP4. This board
retains the supplied LoopABM adaptation with a BulkySID wordmark and is
distributed under [CC BY-SA 4.0](LICENSE-CC-BY-SA-4.0.txt).
[Upstream design](https://github.com/tebl/BulkyMIDI-32/tree/main/faceplates/BulkyMIDI-32%20Dexed%20FP4)
