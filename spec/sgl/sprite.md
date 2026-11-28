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

//? With a texture table given to slInitSystem, the probe stopped inside slDispSprite4P as in slDispSpriteHV's case; not found yet. The cause, found in #255: the texture table was at 0x0600DC0A, an address 2 mod 4, and SGL reads the table 32 bits at a time; the native logged an address error in that run. With the table on a multiple of 4 the same sprite draws ("The texture table" in system.md); the sprite itself is still to measure here.
//? The case drew with a texture number while slInitSystem had no texture table (NULL): the sprite command's texture fields are not meaningful.

## `slDispSpriteHV`

`bool slDispSpriteHV(FIXED *, SPR_ATTR *, ANGLE)`

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slDispSpriteHV(pos, &attr, 0)`; `slDispSpriteHV(pos, &attr, 0)`; `slDispSpriteHV(pos, &attr, 0)`.
- VDP1 command table 3 (0x25c00060, END to reserved 3): now CMDCTRL 0A13, CMDLINK 0000, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0600, CMDSIZE 2000, CMDXA 0064, CMDYA 0064, CMDXB 3FFF, CMDYB 0087, CMDXC 0000, CMDYC 0000, CMDXD 0000, CMDYD 0000, CMDGRDA 0000
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000001

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slDispSpriteHV(pos, &attr, 0)`: printed ret1=00000000
- `slDispSpriteHV(pos, &attr, DEGtoANG(0.0))`: printed ret1=00000000
- `slDispSpriteHV(pos, &attr, DEGtoANG(30.0))`: printed ret1=00000000
- `slDispSpriteHV(pos, &attr, DEGtoANG(90.0))`: printed ret1=00000000
- `slDispSpriteHV(pos, &attr, DEGtoANG(180.0))`: printed ret1=00000000
- `slDispSpriteHV(pos, &attr, DEGtoANG(-45.0))`: printed ret1=00000000

//? With a texture table given to slInitSystem (one 16 by 16 RGB texture), the probe stopped inside slDispSpriteHV: the master SH-2 stayed at 0x06000952 (the BIOS area) and the slave in SGL's slave loop. SaturnRingLib's sprite samples draw on the native with the same library, so the case's arguments are the suspect; not found yet. The cause, found in #255: the texture table was at 0x0600DB6A, an address 2 mod 4, and SGL reads the table 32 bits at a time; the native logged an address error in that run. With the table on a multiple of 4 the same sprite draws ("The texture table" in system.md); the sprite itself is still to measure here.
//? The case drew with a texture number while slInitSystem had no texture table (NULL): the sprite command's texture fields are not meaningful.

## `slSetSprite`

`bool slSetSprite(SPRITE *, FIXED)`

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slSetSprite(&spr1, toFIXED(1.5))`; `slSetSprite(&spr2, toFIXED(-2.5))`; `slSetSprite(&spr3, toFIXED(100.0))`.
- VDP1 command table 3 (0x25c00060, END to scaled sprite): now CMDCTRL 0001, CMDLINK FFFF, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFEC, CMDYA FFEC, CMDXB 0014, CMDYB FFEC, CMDXC 0014, CMDYC 0014, CMDXD FFEC, CMDYD 0014, CMDGRDA 0000
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000001

Puts the given VDP1 command in this frame's list: with a texture table given to slInitSystem, slSetSprite(a SPRITE with CMDPMOD 00A8, CMDSRCA 3550, CMDSIZE 0210, at (-40, 30), z 200) returned 1 and table 3 held a normal sprite command with those words as they were given (CMDCTRL 0000, CMDPMOD 00A8, CMDSRCA 3550, CMDSIZE 0210, CMDXA FFD8, CMDYA 001E).

Measured: round 2, the case in every frame, against the same program loading the same texture without the call.

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slSetSprite(&spr1, toFIXED(1.5))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(0.0))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(1.0))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(-1.0))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(0.5))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(12.75))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(-100.25))`: printed ret1=00000000
- `slSetSprite(&spr1, toFIXED(1000.0))`: printed ret1=00000001

//? Not measured: what the z argument changes (sorting against other commands); a SPRITE with other command types.
//? The case drew with a texture number while slInitSystem had no texture table (NULL): the sprite command's texture fields are not meaningful.
