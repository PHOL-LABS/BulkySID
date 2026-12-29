# BulkySID

BulkySID is a bare-metal Raspberry Pi instrument using Dag Lem’s reSID. Eight
MIDI parts share up to eight stereo note slots. Each SID note uses one emulated
chip per side, with three oscillators per chip and separate left and right
settings. Set multiple parts to the same MIDI channel to layer instruments.

## Test card

Flash `dist/BulkySID-test.img.gz` with Raspberry Pi Imager’s **Use custom**
option. The image contains 64-bit kernels for Raspberry Pi 3 and Zero 2 W,
Pi 4 and Pi 400, and Pi 5. The four-button FP4 profile is active on first boot.
For FP2, copy the contents of `FP2.INI` over `PANEL.INI` on the boot partition.

| Connection | BCM GPIO | Header pins |
|---|---|---|
| SH1106 SDA and SCL | 2, 3 | 3, 5 |
| PCM5102 BCK, LRCK and DIN | 18, 19, 21 | 12, 35, 40 |
| MIDI UART TX and RX via the BulkyMIDI circuit | 14, 15 | 8, 10 |
| FP4 Select, Back (PLAY/STOP), Previous and Next | 17, 27, 22, 23 | 11, 13, 15, 16 |
| FP4 encoder A and B | 9, 10 | 21, 19 |
| FP2 Select (SYNTH) and Back (ROM) | 17, 27 | 11, 13 |
| FP2 encoder A and B via the original UP/DOWN signals | 22, 23 | 15, 16 |

Use the module’s 3.3 V GPIO interface and the opto-isolated MIDI circuit for DIN.
The default OLED configuration is 128×64 at address `0x3c`. Both OLED orientation
and encoder direction can be set in `PANEL.INI`. The two-button and four-button
profiles follow the original module panel and MiniDexed hardware respectively.
[BulkyMIDI-32 panel wiring](https://github.com/tebl/BulkyMIDI-32/tree/main/BulkyMIDI-32%20Module%20Panel)

The OLED shows **BulkySID** during startup, then opens the live screen. Play
MIDI channel 1 to audition **Triangle Keys**. Channels 2–8 select the other
default parts. The encoder controls cutoff on the live screen by default.
Select opens the menu. Turn to browse, press Select to edit or execute, and
press Back to leave a field or page. On FP4, Previous and Next also browse
patches from the live screen.

## Patch editing and playing

- **Patch** selects a bank and program, loads it, changes the instrument or SID
  model, and saves an edit to one of 128 user slots. Save the user slot before
  choosing **Global → Save setup** to recall the edited sound after reboot.
- **Oscillator**, **ADSR** and **Filter** edit either side. Each oscillator has
  waveform, pulse width, tuning, hard sync, ring modulation and a SID ADSR
  envelope. Ring modulation uses the SID’s triangle waveform and oscillator
  routing. **Filter → Copy to other side** copies the entire SID side.
- **LFO** provides two routable modulators per patch. **Arpeggiator** controls
  direction, octave range, gate length and clock division.
- **Mixer** selects an active part and edits its MIDI channel, level and pan.
  **Global** sets the pair limit, master level, encoder target, clock source
  and MIDI routing. Reducing the pair limit helps evaluate slower Pi models.
- **Sequencer** edits one pattern of up to 16 steps. Velocity 0 is a rest.
  Select a target part, edit steps and choose **Play pattern**. The first boot
  includes an editable eight-step pattern. Use internal tempo or MIDI clock,
  Start, Continue and Stop. Live playing remains available while it runs.
- DIN MIDI and the first USB MIDI 1.0 host device are supported. MIDI input
  handles note gates, sustain, pitch bend, bank/program changes and CC 1, 7,
  10, 71 and 74. MIDI bank numbers 0 and 1 address the two factory banks,
  2–9 address MIDIbox A–H, and 10 addresses the user bank. Program numbers
  start at 0. Gate output uses standard MIDI note messages.

The factory **Instruments** bank contains eight original chromatic PCM
instruments. Sustained instruments have loop points and all eight can be played
from MIDI as sample patches. The separate WAV bank includes their root notes.

## MIDIbox SID V2

Place a raw, concatenated MIDIbox SID V2 program dump at `IMPORT.SYX` in the
root of the boot partition. Choose **MIDIbox → Import IMPORT.SYX**. Slots are
selected by the bank and program in each message. Invalid messages are counted
and skipped. Existing slots are replaced when a valid imported message
addresses the same slot.

- **Export selected bank** writes `EXPORT.SYX`. Imported banks retain their
  original 512-byte patch data, including patches for the other engines.
- **Export current patch** writes the edited SID patch to `PATCH.SYX` for the
  chosen MIDIbox bank and program. **Send current patch** sends it to the
  matching device’s edit buffer. Exported patch files contain standard V2
  dumps with the selected device ID and checksum.
- Lead patches play on BulkySID. Oscillators, ADSR, filter, pitch range and basic
  arp settings are mapped. Simple LFO routes are approximated. Bassline, Drum
  and Multi dumps can be stored and re-exported. MIDIbox wavetable and trigger
  matrices, advanced modulation, ensemble dumps and extended editor dumps
  are outside this build. Sample patches use the native bank format.
- Live SysEx handles standard patch dumps and single-patch requests, edit
  buffer transfers, ping, panic and the MIDIbox audition commands.

Keep the original `.syx` file for a complete backup before editing a patch.
[MIDIbox SID V2 SysEx specification](https://github.com/midibox/mios8/blob/master/apps/synthesizers/midibox_sid_v2/doc/mbsidv2_sysex_implementation.txt)

## Development

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

For the Pi build, put Arm GNU’s `aarch64-none-elf-` toolchain on PATH, then run
`bash scripts/build-pi.sh` under Linux or WSL. The script pins Circle to the
revision supplied with the MiniDexed reference. `BULKYSID_BUILD_DIR` can point
to a Linux filesystem build directory. Run `bash scripts/fetch-pi-boot.sh`
and then `bash scripts/make-sd.sh` with `dosfstools` and `mtools` installed.
The image script’s first argument can point to another
directory of compatible Raspberry Pi firmware files.

The workstation, panel state machine, MIDI stream parser, MIDIbox codec and
patch data are under `src/`. GPIO, OLED, UART, USB, storage and I²S are in
`platform/pi/`. `SidBackend` separates SID register control from reSID, and
`Files` separates patch storage from FatFs. A Linux SBC port can replace the
Pi platform adapter. A PIC18 port would use physical SID register I/O and a
smaller control and storage implementation sized for that MCU.

The synthesizer is GPL-3.0-or-later. See [third-party notices](THIRD_PARTY.md)
for the boot firmware, hardware, dependencies and instrument assets.
