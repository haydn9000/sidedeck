# Roadmap

A milestone is ticked only after it was confirmed on the real board by a person.

- [x] **0. Bring-up.** Screen and touch work.
- [ ] **1. City.** Home screen and all places, 30 frames per second. BOOT turns the device off and on.
- [ ] **1b. Cyberpunk arcade.** New look, seven games, two people playing at once with real fingers.
- [ ] **1c. Tools and signals.** Table tools, five more games, scanners checked against a phone, and Network checked on a real network.
- [ ] **1d. Getting around.** Tabs, turning the screen, stats pages, and the light on the back seen by a person.
- [ ] **1e. Painted city and more.** The new look, 23 games and the five new tools tried by a person, the tuner checked with an instrument, and the clock set from a phone.
- [ ] **2. Sound.** The new sounds liked by a person, radio, SD music, voice notes, alarm.
- [ ] **3. Wi-Fi.** Phone setup, clock, weather, to-dos from the phone.
- [ ] **4. Battery.** Real battery life measured, awake and off. Battery level checked against a meter. Charging noticed on a plain charger.
- [ ] **5. Release 1.0.** Photos, build guide, tagged release.

## Decisions
- **Standalone.** It works without a computer, an app or an account.
- **LVGL 8.4 and Arduino core 3.2.0** match the vendor drivers. Upgrade only as its own task.
- **Signal tools are for your own networks.** Most only listen. Network and Capture are for networks you own or are authorized to test. Nothing jams, fakes or disconnects.
- **Not in 1.0:** Bluetooth connections, updates over Wi-Fi, accounts.
