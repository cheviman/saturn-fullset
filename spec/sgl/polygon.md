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

//? Not measured yet. SaturnRingLib names it 1 time.

## `slGouraudTblCopy`

`void slGouraudTblCopy(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slInitGouraud`

`void slInitGouraud(GOURAUDTBL (*), uint32_t, uint32_t, uint8_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slLight`

`void slLight(FIXED *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slNearClipFlag`

`void slNearClipFlag(uint32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPerspective`

`void slPerspective(ANGLE)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPutPolygon`

`bool slPutPolygon(PDATA *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPutPolygonS`

`bool slPutPolygonS(PDATA *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPutPolygonX`

`void slPutPolygonX(XPDATA *, FIXED *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetAmbient`

`void slSetAmbient(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetDepthLimit`

`void slSetDepthLimit(uint32_t, uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetDepthTbl`

`void slSetDepthTbl(uint16_t *, uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetFlatColor`

`void slSetFlatColor(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetGouraudColor`

`void slSetGouraudColor(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetGouraudTbl`

`void slSetGouraudTbl(uint16_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slWindow`

`bool slWindow(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slZdspLevel`

`void slZdspLevel(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.
