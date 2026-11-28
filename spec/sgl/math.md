<!--
	Name:         math.md
	Description:  The behavior of SGL and SBL functions, module math (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Math: matrices, vectors, angles

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slCalcPoint`

`FIXED slCalcPoint(FIXED, FIXED, FIXED, FIXED *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slCalcVector`

`FIXED slCalcVector(FIXED *, FIXED *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slCheckOnScreen`

`FIXED slCheckOnScreen(FIXED *, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slConvert3Dto2DFX`

`FIXED slConvert3Dto2DFX(FIXED *, FIXED *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slGetMatrix`

`void slGetMatrix(FIXED (*)[3])`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slInversMatrix`

`void slInversMatrix(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slLoadMatrix`

`void slLoadMatrix(FIXED (*)[3])`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slLookAt`

`void slLookAt(FIXED *, FIXED *, ANGLE)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slMultiMatrix`

`void slMultiMatrix(FIXED (*)[3])`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPopMatrix`

`bool slPopMatrix(void)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPushMatrix`

`bool slPushMatrix(void)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPushUnitMatrix`

`bool slPushUnitMatrix(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotAX`

`void slRotAX(FIXED, FIXED, FIXED, ANGLE)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotX`

`void slRotX(ANGLE)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotXSC`

`void slRotXSC(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotY`

`void slRotY(ANGLE)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotYSC`

`void slRotYSC(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotZ`

`void slRotZ(ANGLE)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRotZSC`

`void slRotZSC(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScale`

`void slScale(FIXED, FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slTranslate`

`void slTranslate(FIXED, FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slTransposeMatrix`

`void slTransposeMatrix(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slUnitAngle`

`void slUnitAngle(FIXED (*)[3])`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slUnitMatrix`

`void slUnitMatrix(FIXED (*)[3])`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slUnitTranslate`

`void slUnitTranslate(FIXED (*)[3])`

//? Not measured yet. SaturnRingLib names it 1 time.
