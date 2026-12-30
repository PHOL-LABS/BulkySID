# BulkySID distribution notices

- **reSID** by Dag Lem, GPL-2.0-or-later. Source is under `external/resid/`,
  from Debian’s `sidplay-libs_2.1.1.orig.tar.gz`. The SHA-256 of that upstream
  archive is `e9a24ada48215a46d2c232a70c5601bc9505e997f120e8f2ba3713e09e28d1f9`.
  The combined BulkySID firmware is distributed under GPL-3.0-or-later.
  [Upstream archive](https://deb.debian.org/debian/pool/main/s/sidplay-libs/sidplay-libs_2.1.1.orig.tar.gz)
- **Circle**, Circle-Stdlib and Circle-Newlib are built from the upstream
  Circle-Stdlib commit `3d081d2888f48f1d416917363b13baaacf35062e`, using its
  pinned Circle `c009c525ba6bf0b46c9f5931fd1779d20e3e3df6` and Circle-Newlib
  `abbc9da973ba43628eddecf525a75df9a1173a27` submodules. Their source and
  individual license notices accompany the firmware source archive.
  [Circle-Stdlib](https://github.com/smuehlst/circle-stdlib)
- **SH1106 driver** from the supplied MiniDexed-PHL reference at
  `6c6847ed72409ed5f5d20c8b2c14c40aedfb140a`. Its files retain their GPL and
  upstream notices, including R. Stange and Dale Whinham.
  [MiniDexed](https://github.com/probonopd/MiniDexed)
- **Raspberry Pi boot firmware** is redistributed in its original binary form
  under `LICENCE.broadcom` on the test image. Its separate license limits
  use to Raspberry Pi and authorized derivative devices. The synth code,
  host build and porting interfaces are licensed separately under the GPL.
  The pinned boot-file revision is
  `4bb9d889a9d48c7335ebe53c0b8be83285ea54b1`. Its device trees use the
  separate `COPYING.linux` notice on the test image. Their source is Raspberry
  Pi Linux commit `dd2394360860d15146c96635796a75b05bb32b61`, recorded in the
  boot firmware release metadata.
  [Raspberry Pi boot files](https://github.com/raspberrypi/firmware/tree/4bb9d889a9d48c7335ebe53c0b8be83285ea54b1/boot)
  [Matching device tree source](https://github.com/raspberrypi/linux/archive/dd2394360860d15146c96635796a75b05bb32b61.tar.gz)
- **MIDIbox SID V2 interoperability** follows the published SysEx
  specification. This distribution includes an independent codec. MIOS8
  source, firmware, factory presets and assets are excluded.
  [MIDIbox SID V2 SysEx specification](https://github.com/midibox/mios8/blob/master/apps/synthesizers/midibox_sid_v2/doc/mbsidv2_sysex_implementation.txt)
- **ASID interoperability** uses an independent receiver based on the
  documented ASID wire format and checked against the DeepSID sender.
  [ASID protocol specification](https://github.com/thomasj/asid-protocol/blob/main/protocol.md)
  [DeepSID sender source](https://github.com/Chordian/deepsid/blob/master/js/handlers/jsSID-modified.js)
- **Front panels** are based on tebl’s BulkyMIDI-32 designs. The FP4 design also
  includes the supplied LoopABM adaptation. The designs and artwork edits are
  under CC BY-SA 4.0 with their original attribution retained.
- **BulkySID Instruments** is original PCM data generated from
  `scripts/make-instruments.py`. The generator is GPL-3.0-or-later. The
  instrument samples are made available under CC0 1.0.
  [CC0](https://creativecommons.org/publicdomain/zero/1.0/)
