<!--
	Name:         polygon.md
	Description:  The behavior of SGL and SBL functions, module polygon (#22)
	Version:      0.2.0
	Created:      28-11-2026
	Modified:     30-11-2026
	Author:       Sebastian Toyos
-->
# 3D: polygons, perspective, lights, Gouraud

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## Models with several faces (#271)

What the polygon functions draw for a model, measured as "The list of a frame" in sprite.md says (commit 64dd70a (build/emu-msvc of 30-11-2026)): cubes of six faces, three quads in a row and single quads, drawn with each function (115 scenarios in [`records/list_models.txt`](records/list_models.txt), and the ones among sprites in [`records/list_depth.txt`](records/list_depth.txt)).

- **Faces.** Each face that is drawn is one command, with its own ATTR (the same index in both tables). The faces are sorted by their own depth, like the other commands, and equal keys keep the order of the table: three quads at one z come out as 1, 2, 3.
- **Corners.** Corner A to D of the command are the points the face's Vertices name, in that order (an index repeated gives its point twice), unless the corner it starts at moves ("The corner a command starts at" in sprite.md). The order of the vertices doesn't decide whether the face is drawn.
- **Single_Plane looks at the face's normal.** Without a turn, a Single_Plane face is drawn when its normal's z is negative and isn't with 0 or a positive z, in any order of the vertices; Dual_Plane is drawn in all three. The normal is the one given, not one worked out from the points (36 quads, each with its corners). //? How a turned or off-center face is told, at the edge, is not given as a rule; the cubes' turned faces are in the records.
- **The depth of the key.** SORT_MIN takes the least z of the face's corners, SORT_MAX the greatest, and SORT_CEN the mean of its four vertices, the sum divided by 4, rounded down (a repeated vertex counts twice); the key is its integer part. The z are after the matrix, and the key has no near plane taken away. It doesn't depend on which corner has which z. //? Whether the z keep their fraction through the matrix wasn't separated; the depths with a fraction measured are rounded down.
- **SORT_BFR** gives a face the key of the last face drawn before it in the same model, so it goes right after it when nothing else has that key. A face that isn't drawn (its normal) doesn't count, and the next SORT_BFR takes the one before. With no face drawn before it in its model, a SORT_BFR face isn't drawn. Nothing carries over from another model or from the sprites (6 scenarios of models among 15 sprites).
- **slPutPolygonS and slPutPolygonX** gave slPutPolygon's commands word by word for the 10 models of cubes and quads. **slDispPolygon** draws without perspective, and its second argument chooses the attributes: 0 uses the first ATTR for every face, and 1, 2, 3, 5 and 6 each face's own. The faces still sort by depth. //? Other values of the second argument aren't measured, nor what its bits are.
- **What they return.** The functions that return a value return 1 for a model with every face turned away, off the screen or too near, and 0 only for the limits in sprite.md. A cube at z 30, 10 or -300 had no command. The cubes moved off the screen, up to 1000 units across at z 300, still had their commands.
- **Points very far out.** SGL brings a polygon's far points closer to the center. With one point moved, the corner across stays where it is at 512 dots or less, (600, -20) gave (487, -17) and (1000, -20) gave (500, -10); with the whole quad moved it already changed for a corner at 520. //? The rule isn't known: it isn't the same factor for the points near each other or on both sides, so only the records give it, with the corner a command starts at for the same quads ([`records/list_corners.txt`](records/list_corners.txt)).

//? Not measured: textured, shaded, lit or UseDepth faces in a model with several faces, faces at the edges of the near plane, and the console.

## `slDispPolygon`

`bool slDispPolygon(PDATA *, uint16_t)`

Draws the polygon model without perspective: with a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200) and a second argument of 0, the polygon command (table 3) has corners (-10, -15), (30, -15), (30, 25), (-10, 25), the model's points moved by x 10 and y 5 with z left out (slPutPolygon's projection of the same quad is 32 dots wide, this one 40), and it returned 1.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slDispPolygon(&poly, 0)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF6, CMDYA FFF1, CMDXB 001E, CMDYB FFF1, CMDXC 001E, CMDYC 0019, CMDXD FFF6, CMDYD 0019, CMDGRDA 0000
- returned (ret1): 00000001

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slDispPolygon(&poly, 0)`: printed ret1=00000001
- `slDispPolygon(&poly, 0)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x1)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x2)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x4)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x8)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x10)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x20)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x40)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x80)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x100)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x200)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x400)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x800)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x1000)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x2000)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x4000)`: printed ret1=00000001
- `slDispPolygon(&poly, 0x8000)`: printed ret1=00000001

Argument 2, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: textured or shaded polygons, and second arguments other than 0, 1, 2, 3, 5 and 6 ("Models with several faces", at the head of this file, has what these do: #271).

## `slGouraudTblCopy`

`void slGouraudTblCopy(void)`

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slGouraudTblCopy()`.
- VDP1 command table 0: CMDCTRL 1009 to 2000, CMDLINK 0004 to 0200, CMDPMOD 0000 to 0600, CMDCOLR 0000 to 2000

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slInitGouraud`

`void slInitGouraud(GOURAUDTBL (*), uint32_t, uint32_t, uint8_t *)`

//? The case changed nothing the dump sees and printed no value: the calls `slInitGouraud(&g_gouraud_tbl, 4, 0xe000, g_vertex_buf)`; `slInitGouraud(&g_gouraud_tbl, 8, 0xe000 + (4 << 2), g_vertex_buf)`; `slInitGouraud(&g_gouraud_tbl, 16, 0xe000 + (8 << 2), g_vertex_buf)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slLight`

`void slLight(FIXED *)`

With UseLight in the quad's sort byte, the light's direction sets the polygon's color: without any slLight call the quad's CMDCOLR is BDFF (801F without UseLight); slLight((0, 0, 1)) left BDFF (the same as without the call), slLight((0, 0, -1)) gave 800F, and slLight((0.7071, 0, 0.7071)) gave AD7F. The quad's normal is (0, 0, -1).

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: the formula from the light and the normal to the color beyond these three directions; a light set once rather than every frame.
//? The case changed nothing the dump sees and printed no value: the calls `slLight(dir)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slNearClipFlag`

`void slNearClipFlag(uint32_t)`

With UseNearClip in the sort byte and the quad at z 15, slNearClipFlag(1) and slNearClipFlag(0) both changed nothing: the quad was not drawn either way (table 3 END), as the plain quad at z 15 isn't. A quad that crosses the near plane (turned 80 degrees about Y, centered at z 20) was not drawn either, with slNearClipFlag(1), with slNearClipFlag(0) or without the call.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: a polygon that SGL draws at all near the plane, where the flag could show; the near plane's depth.
//? The case changed nothing the dump sees and printed no value: the calls `slNearClipFlag(1)`; `slNearClipFlag(0)`; `slNearClipFlag(1)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slPerspective`

`void slPerspective(ANGLE)`

Sets the perspective's angle of view: after slPerspective(60 degrees), a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200) projected to corners (-14, -21), (41, -21), (41, 34), (-14, 34) where without the call it gave (-8, -12), (23, -12), (23, 19), (-8, 19).

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slPerspective(DEGtoANG(60.0))`.
- VDP1 command table 3: CMDXA FFF8 to FFF2, CMDYA FFF4 to FFEB, CMDXB 0017 to 0029, CMDYB FFF4 to FFEB, CMDXC 0017 to 0029, CMDYC 0013 to 0022, CMDXD FFF8 to FFF2, CMDYD 0013 to 0022

//? Not measured: the angle SGL uses before any call (the quad without the call is the default's projection); other angles.

## `slPutPolygon`

`bool slPutPolygon(PDATA *)`

Draws the polygon model for this frame: with a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), the frame's VDP1 list held, after SGL's clipping and local-coordinate commands (tables 0 to 2), a polygon command (table 3: CMDCTRL 0004, CMDPMOD 0028, CMDCOLR 801F) with corners (-8, -12), (23, -12), (23, 19), (-8, 19) from the local origin, and it returned 1. The quad shows on screen as a 32 by 32 dot red square.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygon(&poly)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000
- returned (ret1): 00000001

//? Not measured: textured, Gouraud and lit polygons. #271 measured the sort, the models with several faces ("Models with several faces", at the head of this file) and what makes it return 0 ("The limits" in sprite.md).

## `slPutPolygonS`

`bool slPutPolygonS(PDATA *)`

With a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), the frame's VDP1 list held the same polygon command as slPutPolygon's (table 3, same corners and color), and it returned 1.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygonS(&poly)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000
- returned (ret1): 00000001

//? Not measured: in what slPutPolygonS differs from slPutPolygon: with this quad, and with the models of several faces of #271 ("Models with several faces", at the head of this file), they gave the same commands.

## `slPutPolygonX`

`void slPutPolygonX(XPDATA *, FIXED *)`

With a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), one normal per vertex pointing at the viewer and a light vector (0, 0, 1), the frame's VDP1 list held the same polygon command as slPutPolygon's (table 3, color 801F, the same corners).

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygonX(&polyx, light)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000

//? With the models of several faces of #271 ("Models with several faces", at the head of this file) it gave slPutPolygon's commands. Not measured: the polygon was flat and unlit in its attributes, so the light and the vertex normals changed nothing seen here; a Gouraud or lit polygon is the case still to measure.

## `slSetAmbient`

`void slSetAmbient(uint16_t)`

On the lit quad (UseLight, the default light), slSetAmbient(7C1F) changed nothing: CMDCOLR stayed BDFF.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: the ambient color with a light that does not face the polygon, where it would show.
//? The case changed nothing the dump sees and printed no value: the calls `slSetAmbient(0x1234)`; `slSetAmbient(0x5678)`; `slSetAmbient(0x9ABC)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetDepthLimit`

`void slSetDepthLimit(uint32_t, uint16_t, uint16_t)`

With UseDepth in the quad's sort byte the polygon is drawn in Gouraud mode: CMDPMOD 002C and CMDGRDA 0006 where the plain quad has 0028 and 0000. slSetDepthLimit(0, 4, 5) changed CMDGRDA from 0006 to 001F.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: what each of the three arguments sets; other depths.
//? The case changed nothing the dump sees and printed no value: the calls `slSetDepthLimit(toFIXED(1.0), 0x0001, 0x0001)`; `slSetDepthLimit(toFIXED(10.0), 0xFFFF, 0x0002)`; `slSetDepthLimit(toFIXED(100.0), 0x00FF, 0x00FF)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetDepthTbl`

`void slSetDepthTbl(uint16_t *, uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slSetDepthTbl(depth_tbl, 0xe000, 32)`; `slSetDepthTbl(depth_tbl, 0xe020, 16)`; `slSetDepthTbl(depth_tbl, 0xe040, 8)`.
- VDP1 VRAM beyond the command tables: 224 bytes differ, from 0x25c70000

On the UseDepth quad, slSetDepthTbl(a table of 32 colors from 8000 to FFFF, 0x8000, 32) changed CMDGRDA from 0006 to 8006 and 252 bytes of VDP1 VRAM from 0x25C40002 on.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: what the second and third arguments set; how the 252 bytes come from the 32 colors.

## `slSetFlatColor`

`void slSetFlatColor(uint16_t)`

On the lit quad (UseLight, the default light), slSetFlatColor(7C1F) changed CMDCOLR from BDFF to BC1F; on the unlit quad (round 1) it changed nothing.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: other colors; what the color is combined with.
//? The case changed nothing the dump sees and printed no value: the calls `slSetFlatColor(0x1234)`; `slSetFlatColor(0x5678)`; `slSetFlatColor(0x9ABC)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetGouraudColor`

`void slSetGouraudColor(uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetGouraudColor(0x1234)`; `slSetGouraudColor(0x5678)`; `slSetGouraudColor(0x9ABC)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetGouraudTbl`

`void slSetGouraudTbl(uint16_t *)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetGouraudTbl(g_gouraud)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slWindow`

`bool slWindow(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t)`

Sets the 3D window: after slWindow(5, 5, 155, 105, 80, 55, 50), the last of three calls, the frame's VDP1 user clipping command (table 1) spans (5, 5) to (155, 105), the local coordinates command (table 2) is (55, 50), and the red quad at z 200 was not drawn (table 3 is END): the fifth argument, 80, is a depth limit the quad is beyond.

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slWindow(0, 0, 160, 112, 80, 56, 100)`; `slWindow(10, 10, 150, 100, 80, 55, 200)`; `slWindow(5, 5, 155, 105, 80, 55, 50)`.
- VDP1 command table 1: CMDXA 0000 to 0005, CMDYA 0000 to 0005, CMDXC 013F to 009B, CMDYC 00DF to 0069
- VDP1 command table 2: CMDXA 00A0 to 0037, CMDYA 0070 to 0032
- VDP1 command table 3: CMDCTRL 0004 to 8000 (END here now)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(1, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(-1, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(2, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(100, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(-100, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(255, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0x7FFF, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 1, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, -1, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 2, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 100, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, -100, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 255, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0x7FFF, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 0, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 1, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, -1, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 2, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 100, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, -100, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 255, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 0x7FFF, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 0, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 1, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, -1, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 2, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 100, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, -100, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 255, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 0x7FFF, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 0, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 1, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, -1, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 2, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 100, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, -100, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 255, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 0x7FFF, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 0, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 1, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, -1, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 2, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 100, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, -100, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 255, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 0x7FFF, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 0)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 1)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, -1)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 2)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, -100)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 255)`: printed ret1=00000001
- `slWindow(0, 0, 160, 112, 80, 56, 0x7FFF)`: printed ret1=00000001

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: that the quad's absence is the depth limit (a window with a limit past 200 is the case that shows it); what the earlier calls left; the first call's (0, 0, 160, 112, 80, 56, 100) user clipping.

## `slZdspLevel`

`void slZdspLevel(uint16_t)`

Moves the nearest depth that is drawn: the plain quad at z 15 is not drawn without the call (table 3 END) and is drawn after slZdspLevel(7) (table 3 a polygon command); at z 200, slZdspLevel(1) and slZdspLevel(7) changed nothing.

Measured: round 2, the case in every frame on the round-1 red quad (40 units square, color 801F, at x 10, y 5, z 200 unless said) with an option in its ATTR sort byte, against the same quad with the same option and without the call; VDP1's command table 3 is the quad's.

//? Not measured: the depth each level stands for; the level before any call.
//? The case changed nothing the dump sees and printed no value: the calls `slZdspLevel(1)`; `slZdspLevel(0x8000)`; `slZdspLevel(0xFFFF)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.
