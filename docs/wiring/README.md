# Wiring

Sidedeck needs no wiring to run from USB-C. The battery, speaker and on/off switch are all optional.

![Schematic: battery, optional switch, ES3C35P board and speaker](schematic.png)

![Wiring seen from the back of the board, with USB-C at the top](breadboard.png)

The board and battery are drawn to scale. The switch is enlarged.

| From | To | Wire |
|---|---|---|
| Battery + | Switch pin 2 (middle) | Red |
| Switch pin 1 (either outer pin) | Board `BAT +` | Red |
| Battery − | Board `BAT −` | Black |
| Speaker | Board `SPEAKER` | Either way round |

## The switch is optional

**Without it:** plug the battery straight into the `BAT` socket. Turn the device off from its settings and wake it with BOOT. It still uses a little power while asleep.

**With it:** the switch goes in the red battery wire and disconnects the battery completely, which is better for storage. Use a slide switch rated 0.5 A or more (SS-12D00 type).

- The battery only charges while the switch is on.
- The board still runs from USB-C while the switch is off.

## Before you connect the battery

- **Check polarity with a multimeter.** Match + and − to the marks beside the `BAT` socket. Matching plugs don't guarantee matching wiring, and reversed polarity can destroy the board.
- Use a single-cell 3.7 V LiPo with built-in protection and a 1.25 mm 2-pin plug.
- If you add the switch, cut only the red wire. Cutting both at once can short the battery.
- Cover every solder joint, and keep the switch pins away from the battery.

## Edit it

Open [`sidedeck-wiring.fzz`](sidedeck-wiring.fzz) in [Fritzing](https://fritzing.org). The custom parts are included in the file. The PCB view isn't used.
