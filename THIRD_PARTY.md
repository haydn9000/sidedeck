# Third-party code, assets and services

What this project uses that isn't its own work, and what each licence asks for. If you use, change or pass on this
project, these terms apply to you too. This is an overview, not legal advice: the licence texts themselves count.

"Keep notice" means: pass on the copyright and licence text, also when you only share a compiled binary.

| What | Version | Licence | What it asks for |
|---|---|---|---|
| Helix MP3 decoder, bundled with the Arduino core | in core 3.2.0 | RPSL-1.0 or a RealNetworks licence | Under the RPSL, a binary needs its notice, the licence text and access to the source |
| PacketVideo AAC decoder, `lib/aacdec`, from [Android](https://android.googlesource.com/platform/frameworks/av/+/refs/tags/android-4.1.1_r1/media/libstagefright/codecs/aacdec) | 4.1.1_r1, changed | Apache-2.0. Some files also carry the ISO notice: free for products that follow the MPEG-4 Audio standard | Keep `lib/aacdec/NOTICE`. The licence doesn't cover patents on the AAC format, see below |
| [Open-Meteo](https://open-meteo.com) weather service | - | Data: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Free service: [non-commercial use only](https://open-meteo.com/en/terms) | Credit the data where it is shown |
| Arduino core for ESP32 | 3.2.0 | LGPL-2.1 | Keep notice, offer the library source, and let people relink with a changed version |
| ESP-IDF (inside the core) | 5.4 | Apache-2.0, some parts differ | Keep notices |
| [LVGL](https://github.com/lvgl/lvgl) | 8.4.0 | MIT | Keep notice |
| [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki, bundled with LVGL | in LVGL 8.4.0 | MIT | Keep notice |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | 7.4.2 | MIT | Keep notice |
| Display and touch drivers, `lib/board` | - | Apache-2.0, `esp_bsp.c` CC0-1.0 | Keep notice and mark changed files |
| Fonts `lib/fonts/src/neon_head_*`, from [Orbitron](https://github.com/google/fonts/tree/main/ofl/orbitron) | - | OFL-1.1 | Keep `lib/fonts/OFL-Orbitron.txt`. "Orbitron" is a reserved name. Not to be sold on their own |
| Fonts `lib/fonts/src/neon_text_*`, from [Rajdhani](https://github.com/google/fonts/tree/main/ofl/rajdhani) SemiBold | - | OFL-1.1 | Keep `lib/fonts/OFL-Rajdhani.txt`. Not to be sold on their own |
| Fonts `lib/fonts/src/neon_sign_*`: 14 symbols from [Font Awesome 5 Free](https://github.com/FortAwesome/Font-Awesome/tree/5.x), taken from the fonts in LVGL | - | OFL-1.1 (the font) | Keep `lib/fonts/OFL-FontAwesome.txt`. "Font Awesome" is a reserved name. Not to be sold on their own |
| Recordings of rain, waves, wind and fire in `art/scape.bin`, by Joseph Sardin, [BigSoundBank](https://bigsoundbank.com/licenses.html) numbers 1019, 0266, 0147, 1452, 2857 and 2856 | fetched 2026-12-26 | CC0-1.0 | Nothing |

**AAC.** The format is patented in some countries. If you distribute devices or binaries, check whether that concerns you.
Without `lib/aacdec` the radio still plays MP3.

**Radio stations** are chosen by the user, and each has its own terms.

## Used to make or test it, not part of the firmware

| What | Version | Licence |
|---|---|---|
| Z-Image Turbo, with Qwen3-4B and an autoencoder named like the one of FLUX.1-schnell (file not compared): new pictures | - | Apache-2.0, each |
| Qwen-Image-Edit-2509, with Qwen2.5-VL-7B and the Qwen-Image-Lightning LoRA: changes to our own pictures | - | Apache-2.0, each |
| [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M), voice `af_heart`: spoke the lines in `art/voice.bin` | 1.0 | Apache-2.0 |
| kokoro-onnx, and espeak-ng inside it, run by `tools/sound/voice.py` | 0.7.0 | MIT, and GPL-3.0 |
| [Fritzing](https://fritzing.org), for the diagrams in `docs/wiring`. The parts in them are our own drawings | 1.0.1 | GPL-3.0 (the program) |
| Unity, for the tests | 2.6.1 | MIT |

## Our own work

The pictures in `art/` were made for this project with AI, as [tools/art](tools/art/README.md) explains. The spoken voice
is made by AI too. The icons, playing-card figures, coin and trains are our own drawings. The start-up sound is computed
by our own code, and the tuner follows the published YIN method (de Cheveigné and Kawahara, 2002), written from scratch.
