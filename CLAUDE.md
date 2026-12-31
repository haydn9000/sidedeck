# Sidedeck

A standalone desk gadget on the LCDwiki ES3C35P (ESP32-S3, 480x320 touch): a pixel-art city where each
building is a feature (clock, weather, radio, voice notes, to-dos, games). The look is cyberpunk. Bluetooth only listens.

## Commands
- Build: `pio run`
- Flash: `pio run -t upload` (ask first: it needs the board plugged in)
- Logic tests on the PC: `pio test -e native`
- Test on the board: `pio run -e dev -t upload`, then `python tools/deck.py PORT stat "tap 240 160" "shot board.png"`
- Jump to a screen (dev build): `play N`, `tool N` and `app N` open a game, tool or page, `auto 1` lets Ice Breaker, Roof Hopper, Neon Drive and Solitaire play themselves, `norecords` forgets wins, losses and times, `where` names it, `stacks` shows free stack
- Serial log: `pio device monitor`
- Check before committing: `python scripts/check_repo.py` (secrets, personal data, unpinned versions). Record new dependencies in `THIRD_PARTY.md`.

## Layout
- `src/main.cpp`: startup and wiring only
- `src/ui.*`: all screens but the games, and touch. `src/games.cpp`, `games_table.cpp`, `games_new.cpp`, `games_puzzle.cpp`: arcade menu and games, sharing `src/game_kit.h` and `src/game_art.h` (neon pieces painted once, boards, sparks). `src/tools.*`: table tools, `tools_sound.cpp`, `tools_desk.cpp`, `tools_time.cpp` and `tools_net.cpp`: the others, sharing `tools_kit.h`. `src/signals.*`: scanner screens. `src/stats.*`: battery and system pages. `src/widgets.h`: what they share. `src/scene.*`: shows the city, `src/art.*`: unpacks the pictures. `src/gfx.*`: drawing into one canvas, sent to the panel by the `push` task
- `src/model.*`: the state every screen shows. Hold the display lock to touch it
- `src/audio.cpp`, `src/net.cpp`, `src/power.cpp`, `src/storage.cpp`: services, declared in `src/services.h`
- `src/house.*`: the lights of a Home Assistant server, in the net task. Its key is never logged, shown or sent through a redirect. Send `turn_on` or `turn_off`, never `toggle`. `core/lamps.h` checks all input. With the radio on, reading the full list takes half a minute: don't put a short limit on it, and don't read it often. On a kept connection, delete `Content-Length` before a GET: the library leaves the one of the last POST, and the server answers 400
- `lib/aacdec`: Android's old AAC decoder, repaired against damaged frames. Only use `aac.h`. Changes are marked `Sidedeck`; `HQ_SBR` stays off, or a frame takes 28 ms of the 46 it has
- `lib/core/src/names.*`: what devices on the network call themselves (DNS, mDNS, NetBIOS). Hostile input, tested
- `src/radar.*`: the scanners. Runs in the net task, which owns the radio
- `src/dev.*`: USB test link, only in the `dev` build. Never ship that build
- `lib/fonts`: made by `tools/make_fonts.py` and `tools/make_symbols.py`, don't edit by hand. `lib/core`: alarm and game rules, the stored `forecast`, calculator, timers and dates (`timing`), subnets (`subnet`), cron lines (`cron`: explains them, runs nothing), the synth (`synth`), the voice (`speech`), the light on the back (`glow`), charging (`charge`, `battery`). No Arduino or LVGL includes, so it tests on a PC
- `lib/city`: draws the city, characters, coin, dice (`die`), cards, the ice blocks (`ice`), and the pictures of Neon Drive and Sky Raid (`neon`). No Arduino, so `tools/art/preview.cpp` shows it on a PC. `art/`: the packed pictures, explained in `tools/art/README.md`
- `docs/wiring`: battery, switch and speaker, with the Fritzing file. Keep it true when the hardware changes
- `lib/board`: vendor display and touch drivers. Don't refactor. Our changes are marked `Sidedeck`

## Rules
- The project is open source (MIT). The case is on Printables under CC BY-NC-SA 4.0 (link in the README): don't commit its files here, the licences differ. Read `THIRD_PARTY.md` before distributing a binary. Keep the documentation neutral: what is true and how things work.
- Work on one feature at a time, on a branch, with small Conventional Commits (`feat:`, `fix:`, `docs:`).
- A feature is done when it builds, tests pass, and the user has confirmed it on the real board. Never claim hardware behaviour you haven't seen.

- Screens must work lying down and standing up: use `width()` and `height()`, never `W` and `H`. Only games that need the width are exempt (`games::turns()`). Use `ui::scroll` or `ui::list` for anything that may not fit.
- What can be pressed is a `gfx::plate()`: flat, dark, thin neon lines, no bevels or shadows. Icons come from `tools/art/icons.py`; put lines on whole dots, and never store them as JPEG.
- `ui::page()` keeps keys and text of a still page in the background. Never draw a box over a key there.
- Every character, vehicle and icon must be original: no likeness to a known character, brand or logo.
- The city moves by parts of a dot: `city::compose()` blends in 1/32 dots. Upright pictures are 480x480 and are slid by `Backdrop.shift` in the display transfer, not redrawn.
- Stations from `/radio.txt` (`core::readStation`) are `Track::card` and never saved: settings are one blob in a 20 KB `nvs`, which must fit twice.
- Games: `games::start()` goes on with a game that was left, `begin()` starts anew. `games.cpp` pauses, counts down and shows the menu for all of them; a game must stand `dt` 0. `HOW` has the rules, `rushes()` the ones that don't wait, `rivals()` those the computer can play (`core/rivals.h`, always side 1, only when `solo()`).
- `core::Patience` solves solitaire: only winnable deals, and hints. `test_play` lets bots play the games: run it after changing a rule, speed or level.
- A default is set once, in `Tastes` (`model.h`). `storage.cpp` falls back on it, and Reset on the System page returns to it. What a person likes goes there; what they made or own (scores, Wi-Fi, to-dos) goes in `Model`.
- Anything about day and night asks `sun()` or `skyHour()` in `ui.cpp` (`core/sun.h`), not the hour of the clock.
- What stays still in a game goes through `gfx::baked(key, ...)` or `ui::page(key, ...)`: it is drawn once per key, not in every frame. Pieces with soft edges go through `games::painted()`, which paints once and stamps.
- The speaker's amplifier sleeps and needs 0.2 s to wake. Only the player task in `audio.cpp` switches it; a sound waits there until it is ready.
- City sounds: `art/scape.bin`, packed by `tools/sound/nature.py` from CC0 recordings. Played by `core::Scape` in stretches that overlap.
- What it says is in `art/voice.bin`, made by `tools/sound/voice.py`; the order there is `core::Line`. `audio::say()` returns false when the voice is off: play a tone then. `dev` has `say N` and `startup`.
- Where things go: Apps is for day-to-day use and the device itself, Tools for one quick job, Signals for radio waves. A `Tile` with a `section` starts a new heading; keep sections at four where possible, so the rows fill up.
- A page of tiles goes through `ui::tiles()`, which also lets people hide them. `Model::hidden` and `Model::pins` hold `core::markOf()` of a name: renaming a tile shows it again. Settings can't be hidden.
- Typing: `ui::type()` puts a keyboard over the open page. What it does to the text is in `core/editor.h`, tested. `ui::repeats()` after a `button()` lets it repeat while held.
- A timer that must go on behind other pages lives in `Model`, is stepped in `think()` (`ui.cpp`) with real milliseconds, and belongs in `busy` (`power.cpp`), or the device falls asleep.
- A sound is a line in `lib/core/src/synth.cpp`, and its flash a case in `glow.cpp`. The light must never flash more than three times a second; `test_senses` checks it.

## Safety
- Signal tools may actively scan, probe, enumerate, audit and capture: host and port scans, Wi-Fi and BLE surveys, service discovery, packet capture and WPA-handshake capture, aimed at networks and devices the user owns or is authorized to test.
- Names and packets heard over the air are hostile: parse them in `lib/core/src/airwaves.cpp`, with a test.

## Hardware facts
- LVGL 8.4 (not 9) and Arduino core 3.2.0 match the vendor drivers: upgrade them only as separate work. LVGL runs in its own task: call `ui::` or `lv_*` only between `bsp_display_lock(0)` and `bsp_display_unlock()`. Never do so from a BLE callback; pass data through a queue.
- The display task draws as fast as it can and leaves about 3% of core 1. Long work there (certificates: 2 s alone, minutes beside it) must set `net::busy()`, which slows the screen down. The main loop (priority 2) must stay above `net` (1).
- Tasks on core 0 that need the display lock must have priority above 5 (gfx's `push`), or they wait forever and block everyone else.
- gfx's `push` task and the display's SPI interrupt must both stay on core 0. On different cores the driver loses a wake-up and the display stops for good. Only `push` may talk to the panel while it runs.
- `LV_COLOR_16_SWAP` must stay 1.
- Fast internal memory is the tightest limit: about 30 KB free, 19 KB while Bluetooth listens. Wi-Fi is off during that. The Bluetooth controller hangs, and restarts the device, if less than 43.6 KB is free when it starts: keep `BLUETOOTH_NEEDS` in `radar.cpp`, and test Bluetooth after anything that uses fast memory.
- The system's `ipc` tasks claim interrupts on a 1 KB stack, which overflowed when Bluetooth started. `src/ipc.cpp` gives them 512 bytes more; don't remove the `--wrap` flag. `stacks` must show at least 200 free for `ipc0` after using Bluetooth. Big buffers go in PSRAM.
- LVGL sees one finger. Games read up to five through `ui::fingers()`; test with `deck.py PORT "fingers X Y X Y"`, then `fingers`.
- Flash: 16 MB, laid out in `partitions.csv`: 6 MB for the program, 6 MB for updates and 3.9 MB for files. The last two are unused. Never move or resize `nvs`: settings and scores live there. The System page shows both sizes.
- LVGL is cut down in `include/lv_conf.h` to its canvas: no other widgets, layouts, themes or fonts. After using a new `LV_SYMBOL_`, run `tools/make_symbols.py`, or it shows as an empty box.
- Writing a full frame to PSRAM takes about 13 ms, sending it about 16 ms. Avoid painting the screen twice. Memory speed is the limit, not sums: a moving background goes through `gfx::scroll()` (free), and pictures for an upright panel are kept by column.
- The touch part of the ST77922 sometimes feels fingers that aren't there (size 1 or 2, on fixed dots) until it is restarted: register 0x02, which `lv_port.c` writes when the chip asks (Sitronix "TDDI Interface Protocol" 1.11; its registers match). Don't filter touches by strength: tried, and the owner had it removed after the device seemed to freeze on battery. Never skip the reset pin at start: the display then fails. In the dev build `touch` prints for five seconds what the glass feels, `touchchip` the registers, `touchreset` restarts it.
- The touch pin stays low until its report is read, and shares the I2C bus with the sound chip. `bsp_touch_sync_cb` also reads when the pin is low without a new edge, or one failed read ends all touch. In the dev build `box` counts such late and failed reads, and `journal` notes a finger that rests in one place.
- If it froze or ignored taps: `box` (dev build) counts pauses of the picture, taps by size, on battery and on USB, and survives a power cut. `box -` starts over.
- Some things only happen on battery, where USB can't watch. Unplug, try, plug in again, then `python tools/deck.py PORT journal` (dev build) tells what the button, screen and charging did.
- After an unexpected restart: `python tools/deck.py PORT boots` (dev build) tells why. A crash record is in flash at 0xFF0000; decode it with the exact `firmware.elf` that was flashed.
- A USB reset does not reset the panel. If the screen is black after flashing, unplug for 10 seconds before debugging.
- Holding BOOT while power comes on (slider, USB plug, RESET) starts the chip's flashing mode: a black screen, and not a fault. Let go, then turn the slider off and on.
- `power.cpp` reads the battery just before deep sleep and first thing on waking, with everything off both times. The first reading lives in RTC memory, so a power cut drops that sleep by itself. While charging none is taken, so test on battery, or over USB with `off N`.
- Asleep, the pins in `QUIET` (`power.cpp`) are held in their off state. Set the level before releasing a hold, or the pin floats for a moment.
- From the maker's schematic: the battery goes straight to the TP4054 charger and, through a transistor, to two regulators that can't be turned off. No protection chip, and no wire tells whether USB has power. Only a computer is certain (`usb_serial_jtag_is_connected`), so automatic sleep trusts nothing else.
- Touch can't wake it: with the panel asleep its touch chip still answers but feels no finger (tried on the board). With the panel awake a touch does wake it from light sleep, on GPIO47. USB does not survive light sleep: the port hangs until the board is reset by hand.
- Nothing on the board says whether it is charging. `core::Charge` guesses it from the voltage when no computer is attached.
- Two `pio` runs at once need separate `PLATFORMIO_BUILD_DIR`s, or they delete each other's files.
- Pins in use: LCD 9-14, 41 (backlight), 42 (TE). I2C 38/39. Touch 47/48. SD 2-7. RGB LED 40. Amp enable 1 (active low). Battery sense 8.
- Only GPIO45 and 46 are free, and both are strapping pins.
