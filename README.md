# Sidedeck

A small cyberpunk city for your desk or the restaurant table, with games, table tools and a look at the radio signals around you. The sky follows your real weather and time of day, and every building does something.

![Sidedeck leaning on its handle on a desk, with the pixel-art city on its screen](docs/device.jpg)

**Build your own:** [print the case](https://www.printables.com/model/1987816-sidedeck-cyberdeck-case-for-es3c35p-35-esp32-s3-to), [install the software](#quick-start), and [add a battery and speaker](docs/wiring/README.md) if you like.

![Three Sidedeck screens: the city at night, the racing game Neon Drive, and the Signals page](docs/showcase.jpg)

**Status:** beta. Everything described here is built, but not all of it has been fully tested on the real board yet. Still to do before 1.0:
- Measure real battery life, and check the battery level against a meter
- Check the tuner against an instrument, and the scanners against a phone

Not planned for 1.0: Bluetooth connections, updates over Wi-Fi, accounts.

Five tabs along the bottom take you everywhere. Tap one, or sweep sideways. A tap on the billboard opens what it shows. What you never use can be hidden: tap **Hide** in Settings, then go through the tabs.

| Tab | What is there |
|---|---|
| Home | The city. Its buildings are shortcuts, and the character opens the settings. It is the courier, or the crab if you pick that there |
| Apps | What you use day to day: clock and alarm, weather, to-dos, voice notes, timers, countdown, focus, radio, city sounds, breathing, workout. At the end the device itself: settings, battery, system, and your lights if you have Home Assistant |
| Games | 23 games, see below |
| Tools | What you need for a moment: tip, discount, calculator, converter, who pays, dice, scores, light, passwords, loudness, tuner, subnets, cron lines |
| Signals | A look at the radio waves around you: Wi-Fi, Bluetooth, trackers, attacks, your own network |

At the top of the screen:
- The **speaker** (on the five tabs) shows how loud the sounds are set, and moves while something plays. It opens brightness, sound and light settings. A switch there dims the screen after sunset, another turns off the voice. Music and the device's own sounds have separate volumes.
- The **arrows** turn the picture: lying down, or standing up either way. Games that need the width stay lying down.
- The **battery** opens its page: charging or not, voltage, use per hour, time left and the last four hours.

It works on its own: no account, no app, no computer. Without Wi-Fi only internet radio, your lights and the network check are missing. On Wi-Fi the weather is updated every 15 minutes, or every 3 hours with the screen off. Without it, the last forecast carries on for seven days.

## Setting the time without internet
- **By hand:** Apps, Clock, **Set time**.
- **With your phone:** Apps, Clock, **Phone**. Scan the code. The phone joins the Sidedeck itself and hands over its time. No internet is used.

The clock runs on while the device sleeps, but slowly drifts. With Wi-Fi it corrects itself.

## Games
| | Game | How |
|---|---|---|
| Solo | Data Drop | Turn and drop the pieces to fill rows |
| Solo | Sudoku | Every row, column and box holds 1 to 9 |
| Solo | Roof Hopper | Tap to jump the gaps. Tap again in the air for a rocket boost. Collect the chips |
| Solo | Neon Drive | Hold a finger where you want to go. Three shields; five green cells mend one |
| Solo | Sky Raid | Shoot down what comes at you |
| Solo | Data Worm | Swipe, or tap where it should go |
| Solo | Ice Breaker | Slide to aim, let go to shoot, catch what falls |
| Solo | Solitaire | Drag a card, or tap it to send it where it fits. Every deal can be won. Undo as often as you like, or ask for a hint |
| Solo | Minefield | Tap to dig, hold to flag. It never needs a guess |
| Solo | Neon Merge | Swipe to join equal numbers |
| Solo | Pixel Code | The numbers tell which cells light up. Find the picture |
| Solo | Power Grid | Turn the wires until everything has power |
| Solo | Echo | Play back a growing tune |
| Solo | Code Breaker | Guess the hidden colors |
| Solo | Blackout | Turn all the lights off |
| One or two | Puck Storm | Air hockey |
| One or two | Neon Rally | Slide your paddle. First to 7 |
| One or two | Light Trails | Swipe (alone) or tap your side (two players) to turn, don't hit a wall. First to 3 |
| Two players | Quick Draw | Touch your half when it turns yellow. First to 5 |
| One or two | Four in a Row | Take turns dropping chips |
| One or two | Checkers | Tap or drag your pieces. A jump must be taken, as the official rules say; the pause menu can change that |
| One or two | Reversi | Trap the other color to turn it over |
| One or two | Dots and Boxes | Close a box to keep it and go again |

The pause key in the top bar has the rules, a new game, and how well the computer plays. A game you leave waits for you. Best scores and times, and how often you beat the computer, show in the list of games and when a game ends.

For two players, lay it flat on the table and sit at opposite ends. The text faces each of you.

## Apps
| Time | |
|---|---|
| Timer | Any length up to a day, with pause. The Clock app has shortcuts |
| Stopwatch | With laps, the fastest in green and the slowest in orange |
| Countdown | Days until a birthday, a holiday, an exam. The sign in the city shows what is less than a month away |
| Focus | Work and breaks in turn, such as 25 and 5 minutes |

| Wellbeing | |
|---|---|
| City sounds | Endless city sounds, such as rain, to relax or sleep, with a timer |
| Breathe | A flower of light to breathe along with |
| Workout | Rounds of training and rest. A voice counts down before each change |

Timer, stopwatch, focus and workout run on while you do something else.

## Tools
| Money and numbers | |
|---|---|
| Tip | Tip and split a bill, with your own percentage and rounding up |
| Discount | Percent off a price, and what you save |
| Calculator | A plain calculator |
| Converter | Units such as length, weight and temperature |

| Around the table | |
|---|---|
| Who pays | Up to five people put a finger down, one is picked |
| Dice | One to six 3D dice, or a coin. The face towards you counts |
| Scores | For two to six players |

| Handy | |
|---|---|
| Light | The screen as a lamp |
| Passwords | Makes strong passwords. They are never saved |
| Loudness | How loud it is around you. The number is an estimate |
| Tuner | For guitar and other instruments |

| Network and servers | |
|---|---|
| Subnet | Type an address, or take the one of your Wi-Fi, and move the border between network and devices. Shows the network, mask, wildcard, first and last address, broadcast and number of devices |
| Cron | Tap a schedule together, or type a line you found. Shows the cron line, what it means in words, and its next five runs. **To phone** shows it as a code to scan. It only writes the line: the Sidedeck runs no jobs. A day of the month together with a weekday follows the rule of the common Linux cron |

## Signals
| Signals | |
|---|---|
| Wi-Fi | Networks nearby, how well they are protected, possible fakes, and the quietest channel |
| Bluetooth | Devices nearby. Tap one and walk around to find it |
| Trackers | AirTags, SmartTags, Tiles and others near you |
| Attacks | Warns when devices are being thrown off Wi-Fi |
| Network | Devices on the Wi-Fi it's connected to, with their names, and which doors they leave open |
| Capture | Records the Wi-Fi traffic on one channel to the SD card, as a `.pcap` for Wireshark |

The first four only listen: they never connect, jam or fake anything, so use them freely. The other two are active, and reach only networks you choose to use them on:

- **Network** scans the Wi-Fi the Sidedeck is connected to (it can't reach a network it isn't on). It calls every device and checks which ports they leave open.
- **Capture** listens on the channel you pick and writes a `.pcap` to the SD card, keeping management and data frames (enough for a WPA handshake, and it counts handshake frames as they go by). **Files** lists the recordings on the card and lets you delete them on the device.

Both touch other people's devices or traffic, so run them only on a network you own or are authorized to test; elsewhere that can be against the law. That responsibility is yours. Trackers can stay quiet for a while or change their address, so an empty list is no proof.

## To-do list and voice notes
Tap **Add** in the to-do list and type on the screen. Tap the text above the keyboard to put the cursor there, or slide along it. Tap a word twice to select it, and slide on to select more; **All** selects everything. Then delete it or type over it. **Undo** brings it back, until you change something else. The pencil changes or deletes an entry, and a tap ticks it off. **Phone** opens a page to type on your phone or computer instead. The list holds 40 things.

Tap a voice note to play it, with pause, ten seconds back or forward, a bar to drag, and its volume.

## The voice
It tells you when a timer or alarm goes off, guides a workout, a focus session and breathing, says "Connected" and "Disconnected" when you plug USB in or out, and warns of a low battery. Turn it off in the settings; tones take over. Its loudness is that of **Taps, games and alerts**.

## The light on the back
It glows like a tired neon sign in the color of the open page, flashes with every sound, follows the music, and turns into a siren on the Attacks page. With the screen off it breathes from red to green while charging, and stays dark on battery. Set its strength in the settings; 0 turns it off.

## Charging
A lightning bolt on the battery means it is charging. The board can't measure that directly. A computer on the USB port is noticed within seconds. A plain charger is worked out from the battery voltage, which can take up to fifteen minutes.

The **Battery** page (from Apps, or a tap on the battery at the top) shows the charge, what the last sleep used, how long it will last, and the last seven days. Set the size of your battery there; it starts at 3000 mAh. The drain and the times left are estimates from the battery voltage. A sleep counts from six hours and 3% on, and not if the battery was charged or the slide switch cut the power. The time with the screen on is known after 20 minutes on battery.

## On and off
BOOT is the power button. Press it for the screen, hold it for 2 seconds to turn off, and press it again to turn on. **Turn off** in the settings does the same. The device finishes saving, shows "Press BOOT to wake" and sleeps. A set alarm still wakes it; a running timer or stopwatch is lost.

On battery it turns itself off after 30 minutes with the screen off; change that on the Battery page. It stays on while something plays, records or counts, also for a stopwatch you forgot. Paused timers don't keep it on, and are lost when it turns off. The board can only be sure of a computer on its USB port, so on a plain charger it turns off as well. It keeps charging. While an alarm rings, BOOT silences it.

Don't hold BOOT while you switch the power on: that starts the chip's flashing mode, and the screen stays black. Nothing is broken. Let go, then turn the slide switch off and on.

"Off" is deep sleep, so it uses a little power. For storage, put a slide switch on the battery's red wire. The battery only charges while that switch is on.

## Hardware
![Sidedeck with its handle up, standing upright, and from the back](docs/device-views.jpg)

- LCDwiki / Hosyond ES3C35P (ESP32-S3, 3.5" touchscreen)
- Speaker, 3.7 V LiPo and a FAT32 microSD card (the card is needed for MP3s and voice notes)
- **Use a LiPo cell with its own protection circuit** (most ready-made packs with a plug have one, under the yellow tape). The board has a charger but no protection against a short circuit or a cell that runs empty. The software turns the device off at 3.4 V, but asleep it still uses a little, so switch it off completely for storage. Check the plug's polarity: the board has no protection against that either.
- A case. The 3D files of the one in the photos are free on [Printables](https://www.printables.com/model/1987816-sidedeck-cyberdeck-case-for-es3c35p-35-esp32-s3-to), with the list of screws and inserts it needs. `assembly.step` shows how the parts fit together. If you design your own, give BOOT a proper button, because it is the power button.

The battery, speaker and switch are optional: it runs from USB-C without any wiring. The [wiring guide](docs/wiring/README.md) shows how to connect them.

## Quick start
1. Install VS Code with the PlatformIO extension.
2. Back up the factory firmware: `pip install esptool`, then `python scripts/flash_backup.py backup PORT`
3. `pio run -t upload`
4. On the device, tap the robot, then **Phone setup**, and scan the code.

Black screen after flashing? Unplug the board for 10 seconds.

## Music
Copy MP3 files into `/music` on the SD card. Folders are fine. Radio stations must be direct MP3 or AAC streams.

For up to 60 stations of your own, put a file `radio.txt` on the SD card, with one station per line:

    Name | what it plays | http://address/of/the/stream

## Lights
The Lights app turns the lights of your own [Home Assistant](https://www.home-assistant.io) on and off. This project is not part of Home Assistant or endorsed by it.

1. In Home Assistant, make a user for the Sidedeck that is not an administrator, and log in as that user.
2. Open its profile, then **Security**, and create a **long-lived access token**. Copy it: it is shown once.
3. On the Sidedeck, open **Settings**, **Phone**, and paste the token under Home Assistant. The usual address, `homeassistant.local:8123`, is already filled in; change it if yours is different.

It shows up to 60 lights. Tap a star to keep a light at the top; the key at the bottom left changes the order of the rest. A lamp on a smart plug shows up once Home Assistant treats that plug as a light.

## Privacy
Your Wi-Fi password, Home Assistant token, to-dos, countdowns and settings stay in the device's flash, and voice notes stay on the SD card. Neither is encrypted. It contacts [Open-Meteo](https://open-meteo.com) with your city's position, internet time servers, the radio stations you play, and your Home Assistant server. The token is only as safe as your network when the address starts with `http://`. The setup page is only open while its code is on the screen.

## Licence
The software is open source under the [MIT licence](LICENSE). Parts made by others keep their own licences, see [Credits](#credits). The case files on Printables have a different licence, [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/): share and remix them with credit and under the same licence, but don't sell the files or prints.

## Credits
Weather data by [Open-Meteo](https://open-meteo.com) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)). Built with [LVGL](https://lvgl.io), the Arduino core for ESP32, and fonts based on Orbitron, Rajdhani and Font Awesome. The pictures and the voice were made with AI. Everything used, with its licence, is in [THIRD_PARTY.md](THIRD_PARTY.md).
