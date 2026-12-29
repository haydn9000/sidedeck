# Where the pictures come from

The city and characters were made for Sidedeck with image models running on a PC, then cut out, shrunk and packed.
The icons (`icons.py`, lines and circles), the courier (`courier.py`, a small 3D model seen from nine sides), the trains (`trains.py`), the coin and the playing cards (`lib/city/src/coin.cpp`, `cards.cpp`) are drawn by our own code.
No picture was made from someone else's picture or a named artist, film, game or brand.

| File | What |
|---|---|
| `art/night.jpg`, `mist`, `dusk`, `day`, `grey` | The same street in five lights, 480x434 |
| `art/depth.bin` | Which part is near and which is far, for the depth effect. Outlined by hand |
| `art/icons.bin` | All icons, and the small ones of the bottom bar. Drawn by `icons.py` |
| `art/sprites.bin` | Crab parts, vehicles, the carp, the wagons, and the views of the courier |

`trains.py` redraws only the wagons in `sprites.bin`, `courier.py` only the courier. `preview.cpp` shows the city, poses, coin, dice and cards on a PC.

## Models
- New pictures: Z-Image Turbo, 9 steps, guidance 1. The night street started from our own older drawn city.
- Changes to our own pictures (other times of day): Qwen-Image-Edit-2509 with the 4-step Lightning LoRA.

Licences are in [THIRD_PARTY.md](../../THIRD_PARTY.md).

## Prompts, to make more in the same style
- **Courier**, the picture its 3D model follows: "Product photo of an original adorable chibi robot toy, it wears an oversized bright lemon yellow raincoat with the hood up, the hood has two big pointed cat ears with pink inside. The face in the hood is one plain smooth empty black glass oval. Plain flat bright green background, no shadow, no text, no logo."
- **Crab:** "Product photo of an original cyborg crab robot, a wide low shell of overlapping dark gunmetal and pearl white armour plates with deep panel gaps that glow hot magenta, two big heavy mechanical claws in violet metal, six thick armoured jointed legs. Plain flat bright green background, no shadow, no text, no logo."
- **Vehicle:** "Side view product photo of *an invented vehicle*, facing right, exact side profile, whole vehicle visible, no brand, no logo, no text, plain flat bright chroma key green background, no shadow."

Look at every new picture for a likeness to a known character, product or logo, and make another one if in doubt.
