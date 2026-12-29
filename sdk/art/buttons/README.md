# The Saturn's buttons

Pictures of the pad's buttons for a game to show: "press A", a page of controls, a tutorial. They are CC0, as the
samples' assets are ([`ASSETS.md`](../../ASSETS.md)), so a game may use them, change them and sell them with no credit.

White, `fill`:

![The sheet in white](fill_32.png)

Outline, `outline`:

![The sheet in the outline style](outline_32.png)

Seventeen across, in this order, which is `button_art_t`'s:

1. A, B, C, X, Y, Z, START, and the cross's up, right, down and left as buttons. L and R, the 3D Control Pad's L and R, and the
   cross: with nothing pressed, and up.
2. The cross: right, down, left, left and right, up and down. The 3D Control Pad's stick: let go, up, right, down and left. The
   mouse: with nothing pressed, its left, middle and right buttons, and moved. The two controllers: the pad, and the 3D
   Control Pad.

The pad for a page of controls is `pad.png`, 280x184, and `pad_keys.png` and `pad_shoulders.png` have each of its buttons
lit:

![The pad](pad.png)

## In a program

```cmake
saturn_add_button_art(game STYLES fill outline SIZE 16 PAD)
```

converts them into the program, and with libgame2d:

```c
#include "button_art.h"
#include "button_art_fill.h"

static const SpriteAsset prompts_asset = SPRITE_ASSET(button_art_fill, BUTTON_ART_FILL);

Sprite prompts = loadSprite(&prompts_asset);
drawSpriteFrame(prompts, BUTTON_ART_A, 100, 180, FLIP_NONE);
drawText("JUMP", 120, 184, COLOR_WHITE);
```

- `STYLES`: `fill`, `outline` or the two. Each is `button_art_<style>`, a `sprite4` sheet with a frame a picture, and
  `button_art_<style>_start`, START twice as wide: at 16 dots its word is hard to read in the width of the others.
- `SIZE`: 16, 24 or 32 dots. At 16 a style takes 4,352 bytes of VDP1 VRAM, and its wide START 256 more.
- `PAD`: `button_art_pad`, `button_art_pad_keys` and `button_art_pad_shoulders`, 33,184 bytes of VDP1 VRAM.
- `button_art.h`: each picture's number, the bits of `input.h` that it shows (`button_art_inputs`), where each lit piece goes
  on the pad (`button_art_pieces`), the picture of the controller that is plugged in (`button_art_device_get()`), and `button_art_colors_set()`, which writes a sheet's palette in another colour.

[The `buttons` sample](../../samples/buttons/README.md) uses all of it.

What isn't white in a picture is ink, not clear, so it reads over any background. The dots are square: on a 4:3 television at
320 across a round button is a little higher than wide, but the pad is drawn for that shape and its buttons are round there.

## The files

| file | what it is |
| --- | --- |
| `fill/*.svg`, `outline/*.svg`, `pad.svg` | the drawings, 64x64 and the pad's 280x184, for another use |
| `fill_<size>.png`, `outline_<size>.png` | the sheets, and `<style>_start_<size>.png` START's |
| `pad.png`, `pad_keys.png`, `pad_shoulders.png` | the pad and its lit pieces |
| `button_art.h` | the numbers and places above |
| `kenney/*.svg` | the glyphs they are made from |
| `make_buttons.py` | draws all of them but `kenney/` |

They come from [Kenney](https://www.kenney.nl)'s Input Prompts 1.5A, CC0 ([`kenney/License.txt`](kenney/License.txt)), which
has no Saturn: the round buttons, START and the shoulders are its Xbox set's, with C, Z, L and R from its keyboard's; the
arrows, the cross and the stick, its Steam Controller's; the mouse, its own. The pad and the 3D Control Pad
are drawn by the script.

```
py sdk/art/buttons/make_buttons.py                          # writes them again
py sdk/art/buttons/make_buttons.py --check                  # compares what is here with what it draws
py sdk/art/buttons/make_buttons.py --check --control        # a dot changed, which must fail
py sdk/art/buttons/make_buttons.py --size 40x38 --out art   # the two sheets at another size, for saturn_add_asset
```

It needs Pillow.
