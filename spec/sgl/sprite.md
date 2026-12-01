<!--
	Name:         sprite.md
	Description:  The behavior of SGL and SBL functions, module sprite (#22)
	Version:      0.3.0
	Created:      28-11-2026
	Modified:     30-11-2026
	Author:       Sebastian Toyos
-->
# Sprites

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## The list of a frame (#271)

What SGL puts in VDP1 VRAM when a frame draws several things, for the functions of this file and of polygon.md. Measured on the native emulator, commit 64dd70a (build/emu-msvc of 30-11-2026), with Sega's SGL: 1046 scenarios, each making its calls before every slSynch for 4 frames, and VDP1's tables read by the SH-2 after each slSynch; each command's color word is a tag that says which call made it. The control is the same program drawing nothing: tables 0 to 2 and END in every frame. Each rule below is a model checked line by line against the records, with no difference; the models broken in one place each (the sine's angle, the turned corners, SORT_CEN, the order of equal keys, the near plane) miss.

### The tables

- Each frame's list is that frame's calls and nothing else: the system clipping, user clipping and local coordinates commands in tables 0 to 2, the commands from table 3 on in the order below, one table each, and END (CMDCTRL 8000) in the table after the last. A frame with 4, 1, 3 and 2 calls in turn had 4, 1, 3 and 2 commands from table 3, with that frame's own colors, read after that frame's slSynch: one list, written again from table 0, not two that take turns. ([`records/list_frames.txt`](records/list_frames.txt), with CMDLINK in every command.)
- The commands follow each other in VRAM (CMDCTRL's jump bits are 0), and CMDLINK is 0 in all of them but slSetSprite's, which keeps its SPRITE's own LINK.
- SGL writes nothing past the END table: what an earlier and longer frame put there stays. After 5 commands, the frames with none keep the old commands 2 to 5 from table 4 on. A word the command's type doesn't read isn't always cleared: in a scaled sprite, XC, YC, XD and YD can hold another command's corners, in the user clipping and local coordinates commands the words the VDP1 doesn't read hold other values. //? What those words hold is not given as a rule, nor the words of the END table after CMDCTRL: they change with the program.
- A frame's second window adds a user clipping and a local coordinates command before its commands; each window's commands are sorted on their own, and the windows follow each other in the order they were set. The first slWindow of a frame replaces the window of tables 1 and 2 when no command came before it, and is the second window when one did: then a third one is refused (CGADDRESS's sentence in interface.json), and the commands after it stay in the second window. A window holds in the frames after it until another slWindow (the coordinate limits below were read over several frames after one call).

### The order

- The list goes from the greatest key to the least, and equal keys in the order of their calls. The key is a whole number: for slSetSprite, slDispSpriteHV and slDispSprite4P, the integer part of z minus the near plane (below); for a polygon, the integer part of its depth, with no near plane taken away. So with the near plane at 80 a quad at z 200 goes with the sprites at z 280: after a sprite at 280 called before it, and before one at 279.
- Steps of 1/256, 1/16 and 1/4 in z keep the order of the calls while the integer part is the same, from 200, 1000 and 5000 (slSetSprite) and from 200 and 1000 (the others); steps of 1 sort, and so do 40 random z from 200 to 30200. The key is taken in the call: in a frame where slZdspLevel or slPerspective came after the sprites, the sprites kept the near plane of before. (279 scenarios, the polygons' ones in [`records/list_depth.txt`](records/list_depth.txt), the others in [`records/list_sort.txt`](records/list_sort.txt).)

### The z that returns 0, and the near plane

- slSetSprite, slDispSpriteHV and slDispSprite4P return 1, and their command is in the list, when z is greater than the near plane, and after slWindow only up to the near plane plus its fifth argument: with 1000, the last z that returns 1 is exactly 1080.0. Without a slWindow the greatest FIXED still returns 1.
- The near plane is the screen's distance (MsScreenDist, 160.0 after slInitSystem) shifted right by slZdspLevel's argument: 80.0 after slInitSystem and with 1, 40.0 with 2, 20.0 with 3 and 1.25 with 7. slPerspective moves it: 008A9AED (138.605) at 60 degrees, 002E2CC4 (46.175) at 120, and with 90 the order is that of 80.0. The call with z equal to the near plane returns 0; the next FIXED up returns 1.
- slPutPolygon returned 1 for every z from -32768.0 to 32767.99, drawn or not: z never makes it return 0. (16432 values, [`records/list_z.txt`](records/list_z.txt).)
- The sprite functions also return 0, and draw nothing, when a coordinate is too far out. The limits are the window's edges from its center with 320 more on each side across and 512 more up and down: with left, top, right, bottom and the center (cx, cy) of slWindow (slInitSystem's is 0, 0, 319, 223, 160, 112), x from left - cx - 320 to right + 1 - cx + 320, and y from top - cy - 512 to bottom + 1 - cy + 512, both ends included. So slInitSystem's are 480 and 624 on each side, and they follow the window in all 6 measured, one with its center out of the middle. slDispSprite4P compares all four corners, and slDispSpriteHV with an angle its four turned ones; with angle 0 slDispSpriteHV compares its position alone, whatever the scale, x by its whole part (480.99998 is still in) and y as it is (624.0 is the last). slSetSprite looks at no coordinate, and slDispSpriteHV at no scale. //? Only 320x224 was measured, so whether 320 and 512 follow the screen isn't known.

### The corner a command starts at

For the four-corner commands, slDispSprite4P, slDispSpriteHV with an angle and the polygons, SGL puts first a corner inside the window, so the VDP1 starts there. In the order of the call's corners A to D, if A is inside nothing changes; if not, the first of B, C and D inside becomes corner A, and CMDCTRL's direction bits turn over with it: across (bit 4, A with B and C with D) for B, both for C, down (bit 5, A with D and B with C) for D. With the four outside, it is across when they are all left of the window, down when they are all above it, and nothing when they are all right of it or below. //? All four outside in different directions isn't measured. The edges for x, measured one dot at a time with slInitSystem's window, are the window's own: -160 and 159 from its center are inside, -161 and 160 outside. With a smaller slWindow, corners inside the screen and outside the window count as outside. //? The edges' own dot isn't measured for y, nor in another window. (235 slDispSprite4P commands and 98 quads, [`records/list_corners.txt`](records/list_corners.txt).)

### When SGL reads a model

A polygon's model is read after the call returns. With one model for every call, its color written before each (L in [`records/list_frames.txt`](records/list_frames.txt)), two calls with colors 1 and 2 gave two commands with the same color: 2 in three of the four frames, and 1 in frame 2, the one where the program prints between the calls. A program that changes a model, or its ATTR, before the frame's slSynch gets what the memory, or the cache of the processor that reads it, holds then. A SPR_ATTR, a SPRITE and the FIXED array of the sprite functions can be changed as soon as the call returns: the program's were on the stack, and every command has its own call's values. //? Which processor reads the model and when, and how long after the call a model must stay as it is, are not measured.

### The limits

- **MaxPolygons** counts every command of the frame together, sprites and polygons. A call that would pass it returns 0 and adds nothing, in call order and not by z: with 8, the nearest 8 of 20 sprites called from the nearest one are drawn, and the farthest 8 of 20 called from the farthest one. The commands accepted before are drawn. A model that doesn't fit whole is refused whole: with 8 and six-face Dual_Plane cubes, the first is drawn and the next ones return 0. The frame after is complete again.
- **MaxVertices** counts the points of the frame's models (4 for a quad, 8 for a cube): a model that passes it returns 0. With 20, five quads or two cubes return 1 and the ones after them 0, and slSetSprite, slDispSpriteHV and slDispSprite4P use none. The two cubes are drawn in every frame, but with quads the list isn't what was accepted: in the 6 scenarios where quads passed the limit (7 of P, 8 of P, 9 of P, 20 of P, 6 of S, then 6 of P, 6 of P, then 6 of S), some frames lack commands, and in 5 of them frame 2, whose returns are given, lacks one or more of the calls that returned 1. //? Why isn't known, so a frame that passes MaxVertices has no rule here, only its records.
- **SortListSize** isn't checked by any call: with 120 (10 entries of 12 bytes) every call still returned 1. The list had the first 10 commands of the order, the 10 with the greatest keys, so the nearest ones were missing, and SGL wrote past the size it was given: up to 12 bytes times the commands plus one, with 9 to 20 commands, so already past it with the 10 that fit. After three frames of 20 commands the next one, with 3, still showed the 10 old ones, and the one two later was right; after 11 and 12 the next one was right. //? In the program that ran 33 scenarios one after another, the list stayed frozen for many scenarios after the first frame of 20; not explained, so every overflow here is its own program.
- **SpriteBufSize** isn't checked either: with 360 (10 times 36 bytes), frames of 9 to 20 sprites alone, and of 10, 11 and 20 polygons alone, came out complete, every call returning 1, while the bytes of SpriteBuf written went past 360 with polygons (536, 572 and 896). Frames with both stopped the program before frame 2's returns: 4 sprites and then 4 polygons, 8 commands in all, and the four larger mixes tried. //? Why it stops isn't measured, nor whether each kind of command has its own half of the buffer.

The frames, returns and bytes of every run are in [`records/list_limits.txt`](records/list_limits.txt). //? MaxPolygons' limit was measured at 8, the other limits at the one size given.

## `slDispSprite4P`

`bool slDispSprite4P(FIXED *, FIXED, SPR_ATTR *)`

Draws the texture texno of the table in the four corners given: `p` is eight FIXED values, the x and y of corners A, B, C and D, in dots from the window's center, each rounded down to a whole dot, and the second argument, z, sets only the order and whether it is drawn. slTranslate and slRotZ before it changed nothing: it uses no matrix and no perspective. Where it goes in the list, what makes it return 0 and the corner it starts at are in "The list of a frame" at the head of this file.

The command's CMDCTRL is the attribute's dir as it is (each bit from 0 to 11, and 0012, 0022 and 0032, measured), with the direction bits turned over when the corners are turned; dir 0002 gives a four-corner sprite. CMDPMOD, CMDCOLR and CMDGRDA are atrb, colno and gstb as they are, and CMDSRCA and CMDSIZE the table entry's CGadr and HVsize. CMDLINK is 0.

Measured (#271): native emulator, commit 64dd70a (build/emu-msvc of 30-11-2026); the call before every slSynch, its command read after each of 4 slSynch, against the same program that draws nothing: each argument changed alone, and the points with each corner inside or outside the window in every one of the 16 ways, out to the left, right, top and bottom. The rule gives what the call returned and the 15 words of the command in all 235 calls ([`records/list_sprites.txt`](records/list_sprites.txt) and [`records/list_corners.txt`](records/list_corners.txt)). The texture table has to be at a multiple of 4, as in system.md ("The texture table"); a SPR_ATTR in these runs was at one too.

//? Not measured: the words when dir asks for another command type (only its bits as they go to CMDCTRL are).
//? Not measured: on the console.

## `slDispSpriteHV`

`bool slDispSpriteHV(FIXED *, SPR_ATTR *, ANGLE)`

Draws the texture texno of the table with its own scales across and down and a turn: `pos` is five FIXED values, x, y, z, the scale across and the scale down. It uses neither the current matrix (slTranslate, slRotX, slRotZ and slScale before it changed nothing) nor the perspective: x and y are dots from the window's center, rounded down, and z sets only the order and whether it is drawn. Where it goes in the list, what makes it return 0 and the corner it starts at are in "The list of a frame" at the head of this file.

CMDPMOD, CMDCOLR and CMDGRDA are the attribute's atrb, colno and gstb as they are (each atrb bit measured), and CMDSRCA and CMDSIZE the table entry's CGadr and HVsize. The rest depends on the angle:

- **Angle 0 gives a scaled sprite.** CMDXA and CMDYA are x and y; CMDXB is the texture's Hsize times the size of the scale across, rounded down, minus 1, and never below 0, and CMDYB the same with Vsize and the scale down. CMDCTRL is dir's low byte XOR 3 (dir 0002 gives a scaled sprite, command 1), XOR 10H with a negative scale across and XOR 20H with a negative scale down, with dir's bits 11 to 8, the zoom point, or A (the center) when they are 0. The zoom point's invalid codes (1 to 4, 8 and C) go to the command as they are.
- **Any other angle gives a four-corner sprite.** The scaled size, w = Hsize times the scale across and h = Vsize times the scale down (a negative scale gives a negative size, which puts the corners on the other side), is turned around the zoom point, at (px, py) from the texture's top left. With [a] for a divided by 65536 and rounded down, in FIXED, and c and s the cosine and the sine below: corner A is at (x + [py s] - [px c], y - [px s] - [py c]), B is A plus ([w c], [w s]), D is A plus (-[h s], [h c]), and C is B plus what D adds. Each product is rounded on its own, not a corner's two together; only then is each coordinate rounded down to a dot. The sine and cosine come from the rule below, not from the table of slRotX, slRotY and slRotZ (math.md). An angle's lowest bit doesn't change them (a and a + 1 give the same for every even a but 0, which is the scaled sprite). Angle 0001H already tilts a sprite by a dot, and 4000H, 8000H and C000H are not exact quarter turns. The zoom point is the center of the texture for A and for any invalid code; 5, 6 and 7 take its top edge (left, middle, right), 9, A and B its middle, D, E and F its bottom (half a size is exact: a texture's sides are multiples of 8). CMDCTRL is dir's low byte (the command comes from it: 0002 is the four-corner one) with the zoom point's code, A for the invalid ones. With the zoom point on the right the corners are turned across, and at the bottom down, before the corner inside the window is looked for; every turn also turns CMDCTRL's bit 4 or 5 over. A negative scale doesn't change CMDCTRL here.

**The sine and cosine (#361).** Take the step i = angle >> 1 (0 to 32767), the quarter of the turn it is in, i >> 13, and the step in the quarter, k = i & 8191:

- v(k), for k from 0 to 8191, is the true sine 65536 x sin(2 pi k / 32768) rounded down, plus 2 when k is less than 4096 and plus 1 from 4096 on. So v(0) is 2, v(1) is 14, v(4095) is 46334, v(4096) is 46341 and v(8191) is 65536.
- The sine is v(k) in the first quarter, v(8191 - k) in the second, -v(k) - 1 in the third and -v(8191 - k) - 1 in the fourth: a quarter goes down the steps of the one before it from its last one, so it has no step of its own for the exact quarter turn, and a negative value is the NOT of the positive one.
- The cosine is the sine a quarter turn on, at the angle plus 4000H.

So 4000H has cosine -3 and sine 65536, 8000H cosine -65537 and sine -3, and C000H cosine 2 and sine -65537. No true sine here is closer to a whole number than 0.0000035 but v(0)'s, which is 0, so double precision is enough to round it.

Measured (#271): native emulator, commit 64dd70a (build/emu-msvc of 30-11-2026); the call before every slSynch, its command read after each of 4 slSynch, against the same program that draws nothing. Each argument changed alone from (20.0, -10.0, 200.0, 1.0, 1.0), angle 0; dir with each sign of the scales; every zoom point with and without an angle; angles next to 0 and to each quarter turn at scale 4; and 60 random positions, scales, angles and textures. The rule gives what the call returned and every word the command's type reads, in all 279 calls, 117 of them turned ([`records/list_sprites.txt`](records/list_sprites.txt)). The texture table has to be at a multiple of 4, as in system.md ("The texture table"); a SPR_ATTR in these runs was at one too.

Measured (#361): native emulator, commit 99fb11aa (SHA-256 68fe5cf8d5da0db5), through the coordinate limits: with a texture 1.0 across, 0 down and the zoom point at its top left, the corners are at the position and at the cosine and the sine from it, and the last position that returns 1 on each side of each axis gives them to 1/65536 with their sign. Every angle from 0001H to FFFFH was read, and the rule gives the two values in all 65535 ([`records/list_turns.txt`](records/list_turns.txt) has 167 of them and the SHA-256 of all). The way the corners are rounded was read through the same limits: 1080 readings of the four outermost coordinates, 600 with random angles, odd scales of both signs on one side or on both, the nine zoom points and the four textures, and 480 with sizes of 1.0, 2.0, 8.0 and 16.0 at 30 angles. The rule gives all of them, and rounding a corner's two products together (#271's rule, which the dots of its calls couldn't tell apart) misses 531. The sizes of [`records/list_sines.txt`](records/list_sines.txt) (#271), which couldn't show the sign, are the rule's in its 3039 angles. The commands: 320 new turned calls, 160 of them chosen because the true sine and cosine of the angle plus half a unit, #271's stand-in, give another word, 80 at random, and 80 whose position has the fraction that puts a corner on a whole dot, where rounding the products together gives another word. The rule gives every word the command's type reads in the 320 and in #271's 279; #271's rule misses 225 of the 320, and with only the products rounded together, the last 80. The control, the same binary with the calls off, has no command. The rule written again from this text gives the records, and it doesn't when a quarter goes down from 8192 - k, when a negative value is only the opposite, when v adds 1 everywhere, or when the products are rounded together.

//? Not measured: a scale so large that the size or a product passes 32 bits, or a corner the VDP1's range; a texture whose sides aren't multiples of 8.
//? Not measured: on the console.

## `slSetSprite`

`bool slSetSprite(SPRITE *, FIXED)`

Puts the given SPRITE in this frame's list as its own command: CTRL, LINK, PMOD, COLR, SRCA, SIZE, the four corners and GRDA go to the table as they were given, whatever the command type (CTRL 0000, 0001, 0002, 0004, 0005 and 0006 measured, and direction and zoom bits), and the last word (DMMY), which the VDP1 doesn't read, is 0. z sets only the order and whether the command is drawn; it returns 1 when it is drawn, 0 when it isn't. No coordinate is checked, and the corners aren't turned. Where it goes in the list, what makes it return 0 and the corner it starts at are in "The list of a frame" at the head of this file.

Measured (#271): native emulator, commit 64dd70a (build/emu-msvc of 30-11-2026); the call before every slSynch, its command read after each of 4 slSynch, against the same program that draws nothing: each of the 16 words changed alone (the word of the first line with its 16 bits turned over), 11 values of CTRL, and z 100, 1000 and 5000. The rule gives all 16 words of the 30 commands ([`records/list_sprites.txt`](records/list_sprites.txt)).

//? Not measured: CTRL with a jump, skip or END bit set (it would change the list itself), and clipping and local coordinates commands.
//? Not measured: on the console.
