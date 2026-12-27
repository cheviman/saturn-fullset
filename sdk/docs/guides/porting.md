# Porting a game from SGL

A game written on Sega's SGL builds against libsgl: the same names, types and constants, over Janus's own libraries.
You need none of Sega's files. libsgl is where a port starts. The end is a game on Janus's calls, and you get there a
part at a time, with a game that runs at every step.

This page is one port, in order. [Porting a game](../../template/.claude/skills/janus/reference/porting.md) has the
other places to come from and the asset formats.

## 1. Build it as it is

```
saturn_add_disc(mygame SOURCES main.c model.c LIBRARIES sgl)
```

`LIBRARIES sgl` puts the headers where `#include <sgl.h>` finds them. This is a whole program:

```c
#include <sgl.h>

#define UNITS(n) ((FIXED)((int32_t)(n) * 65536)) // FIXED has 16 bits of fraction

extern TEXTURE textures[]; // the game's own data, as it was
extern PDATA ship;

int
main(void)
{
	ANGLE turn = 0;

	slInitSystem(0, textures, 1); // 0 is a screen of 320 x 224, 1 a picture every field

	for (;;) {
		slPushMatrix();
		slTranslate(UNITS(0), UNITS(0), UNITS(300));
		slRotY(turn);
		slPutPolygon(&ship);
		slPopMatrix();

		turn += DEGtoANG(1.5);
		slSynch();
	}
	return 0;
}
```

If the linker says a function is undefined, libsgl doesn't have it. The interface is what SaturnRingLib uses, 198
functions, and not all of SGL: `slPrint` isn't there, for one. Write down each one that is missing, then use Janus's
call for it, or ask for it in an issue.

Leave out of the project Sega's headers, libraries, linker script and start file. libsgl has its own.

## 2. Compare it

Run it beside the original, in the same scenes, and look for what differs before you change a line. From here on the
port is its own reference: `janus check` keeps a hash of a frame, and each step below has to leave it equal.

## 3. Move the arithmetic

It is the easy part, and the frames prove it. `FIXED` and `fix16_t` are the same 32 bits, and `ANGLE` and `angle_t`
the same 16.

```c
#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_trig.h>

void
move(fix16_t *x, fix16_t *z, angle_t heading, fix16_t speed)
{
	fix16_t sin;
	fix16_t cos;

	fix16_sincos(heading, &sin, &cos);
	*x += fix16_mul(sin, speed);
	*z += fix16_mul(cos, speed);
}
```

A last bit may change. libsgl keeps the values SGL gave where SGL was wrong, marked `SGL exception` in its code, and
Janus's own calls give the right ones. Look at the frame, and take the new hash if it is right.

## 4. Move the files and the sound

They don't touch the picture. [Files](files.md) and [Sound](sound.md) have the calls. Change how the game loads at the
same time: SGL games often read everything in one go, and
[this page](../../template/.claude/skills/janus/reference/game-structure.md) says what to do instead.

## 5. Move the drawing, all of it at once

This one can't go a call at a time. The VDP1 has one command list and the VDP2 one set of registers. While `slSynch`
runs the frame, they are libsgl's. So take one screen of the game, the title for a start, and move everything it
draws:

| from | to |
| --- | --- |
| `slInitSystem`, `slSynch` | `user_init` and `vdp1_sync`, or libgame2d's `initGame` and `endFrame` |
| `slPutPolygon`, `slPerspective`, `slLight` | libmic3d: `render_mesh_xform`, `render_perspective_set`, `light_dir_set` |
| `slDispSpriteHV`, `slSetSprite` | liblayer2d's `draw_list_sprite_add`, or libgame2d's `drawSprite` |
| `slScrPosNbg0`, `slMapNbg0`, `slScrAutoDisp` | liblayer2d's `plane_layer_set` and `plane_scroll_set` |
| `slInitEvent`, `slExecuteEvent` | libtask's `task_list_init` and `task_list_run` |
| `Smpc_Peripheral` | `input.h`, or libgame2d's `isButtonDown` |
| `slPCMOn`, `CDC_CdPlay` | `scsp_sound_play`, `cd_block_cdda_play` |

Models and pictures are better converted again from their source files, by `saturn_add_asset`, than carried over as
arrays.

## 6. Take libsgl out

When the last SGL call is gone, take `sgl` out of `LIBRARIES`. If it still builds, the port is done.
