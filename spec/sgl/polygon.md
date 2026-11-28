<!--
	Name:         polygon.md
	Description:  The behavior of SGL and SBL functions, module polygon (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# 3D: polygons, perspective, lights, Gouraud

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slDispPolygon`

`bool slDispPolygon(PDATA *, uint16_t)`

Draws the polygon model without perspective: with a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200) and a second argument of 0, the polygon command (table 3) has corners (-10, -15), (30, -15), (30, 25), (-10, 25), the model's points moved by x 10 and y 5 with z left out (slPutPolygon's projection of the same quad is 32 dots wide, this one 40), and it returned 1.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slDispPolygon(&poly, 0)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF6, CMDYA FFF1, CMDXB 001E, CMDYB FFF1, CMDXC 001E, CMDYC 0019, CMDXD FFF6, CMDYD 0019, CMDGRDA 0000
- returned (ret1): 00000001

//? Not measured: the second argument's other values; textured or shaded polygons.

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

//? The case changed nothing the dump sees and printed no value: the calls `slLight(dir)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slNearClipFlag`

`void slNearClipFlag(uint32_t)`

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

//? Not measured: textured, Gouraud, lit and dual-plane polygons; the sort order with more than one polygon; what makes it return 0.

## `slPutPolygonS`

`bool slPutPolygonS(PDATA *)`

With a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), the frame's VDP1 list held the same polygon command as slPutPolygon's (table 3, same corners and color), and it returned 1.

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygonS(&poly)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000
- returned (ret1): 00000001

//? Not measured: in what slPutPolygonS differs from slPutPolygon: with this quad they gave the same command.

## `slPutPolygonX`

`void slPutPolygonX(XPDATA *, FIXED *)`

With a flat red quad (40 units square, centered at its origin, color 801F, CL32KRGB) after slTranslate(10, 5, 200), one normal per vertex pointing at the viewer and a light vector (0, 0, 1), the frame's VDP1 list held the same polygon command as slPutPolygon's (table 3, color 801F, the same corners).

Measured: native emulator, dump at frame 1200, the case in every frame (a sprite or polygon holds for one frame), against the same program with the call switched off; the calls: `slPutPolygonX(&polyx, light)`.
- VDP1 command table 3 (0x25c00060, END to polygon): now CMDCTRL 0004, CMDLINK 0000, CMDPMOD 0028, CMDCOLR 801F, CMDSRCA 0000, CMDSIZE 0000, CMDXA FFF8, CMDYA FFF4, CMDXB 0017, CMDYB FFF4, CMDXC 0017, CMDYC 0013, CMDXD FFF8, CMDYD 0013, CMDGRDA 0000

//? Not measured: the polygon was flat and unlit in its attributes, so the light and the vertex normals changed nothing seen here; a Gouraud or lit polygon is the case still to measure.

## `slSetAmbient`

`void slSetAmbient(uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetAmbient(0x1234)`; `slSetAmbient(0x5678)`; `slSetAmbient(0x9ABC)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetDepthLimit`

`void slSetDepthLimit(uint32_t, uint16_t, uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetDepthLimit(toFIXED(1.0), 0x0001, 0x0001)`; `slSetDepthLimit(toFIXED(10.0), 0xFFFF, 0x0002)`; `slSetDepthLimit(toFIXED(100.0), 0x00FF, 0x00FF)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.

## `slSetDepthTbl`

`void slSetDepthTbl(uint16_t *, uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, the case in every frame: the call, then a flat red quad (40 units square, at x 10, y 5, z 200, color 801F) drawn with slPutPolygon; against the same quad drawn without the call; the calls: `slSetDepthTbl(depth_tbl, 0xe000, 32)`; `slSetDepthTbl(depth_tbl, 0xe020, 16)`; `slSetDepthTbl(depth_tbl, 0xe040, 8)`.
- VDP1 VRAM beyond the command tables: 224 bytes differ, from 0x25c70000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slSetFlatColor`

`void slSetFlatColor(uint16_t)`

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

//? Not measured: that the quad's absence is the depth limit (a window with a limit past 200 is the case that shows it); what the earlier calls left; the first call's (0, 0, 160, 112, 80, 56, 100) user clipping.

## `slZdspLevel`

`void slZdspLevel(uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slZdspLevel(1)`; `slZdspLevel(0x8000)`; `slZdspLevel(0xFFFF)`, then the case in every frame, a dump at frame 1200 against the same program with the calls switched off.
