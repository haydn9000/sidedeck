# aacdec

AAC and HE-AAC for radio stations. Use only `aac.h`: it checks each frame's header before the decoder sees it.

The decoder is PacketVideo's, from Android 4.1.1 (`frameworks/av`, tag `android-4.1.1_r1`,
`media/libstagefright/codecs/aacdec`). Apache-2.0, text in `NOTICE`. `aac.h` and `aac.cpp` are our own.

- Left out: files nothing here uses, and parametric stereo. Stations below about 48 kbit/s play in mono; the device has one speaker.
- Repaired: damaged frames made it read and write outside its memory. Each change is marked `Sidedeck`.
- AAC is patented in some countries. The licence of the code does not cover that: see `THIRD_PARTY.md`.
