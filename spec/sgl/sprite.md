<!--
	Name:         sprite.md
	Description:  The behavior of SGL and SBL functions, module sprite (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Sprites

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slDispSprite4P`

`bool slDispSprite4P(FIXED *, FIXED, SPR_ATTR *)`

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slDispSprite4P(pts, toFIXED(0.5), &attr)`; `slDispSprite4P(pts, toFIXED(1.5), &attr)`.
- returned (ret1): 00000000
- returned (ret2): 00000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.
//? The case drew with a texture number while slInitSystem had no texture table (NULL): the sprite command's texture fields are not meaningful.

## `slDispSpriteHV`

`bool slDispSpriteHV(FIXED *, SPR_ATTR *, ANGLE)`

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slDispSpriteHV(pos, &attr, 0)`; `slDispSpriteHV(pos, &attr, 0)`; `slDispSpriteHV(pos, &attr, 0)`.
- VDP1 command table 3 (0x25c00060, END to reserved 3): now CMDCTRL 0A13, CMDLINK 0000, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0600, CMDSIZE 2000, CMDXA 0064, CMDYA 0064, CMDXB 3FFF, CMDYB 0087, CMDXC 0000, CMDYC 0000, CMDXD 0000, CMDYD 0000, CMDGRDA 0000
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000001

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.
//? The case drew with a texture number while slInitSystem had no texture table (NULL): the sprite command's texture fields are not meaningful.

## `slSetSprite`

`bool slSetSprite(SPRITE *, FIXED)`

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slSetSprite(&spr1, toFIXED(1.5))`; `slSetSprite(&spr2, toFIXED(-2.5))`; `slSetSprite(&spr3, toFIXED(100.0))`.
- VDP1 command table 3 (0x25c00060, END to scaled sprite): now CMDCTRL 0001, CMDLINK FFFF, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFEC, CMDYA FFEC, CMDXB 0014, CMDYB FFEC, CMDXC 0014, CMDYC 0014, CMDXD FFEC, CMDYD 0014, CMDGRDA 0000
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000001

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.
//? The case drew with a texture number while slInitSystem had no texture table (NULL): the sprite command's texture fields are not meaningful.
