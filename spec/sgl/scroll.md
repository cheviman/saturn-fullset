<!--
	Name:         scroll.md
	Description:  The behavior of SGL and SBL functions, module scroll (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# VDP2: scroll screens, rotation, color calculation, priorities

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `sl16MapRA`

`void sl16MapRA(uint8_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `sl16MapRB`

`void sl16MapRB(uint8_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `sl1MapRA`

`void sl1MapRA(void *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `sl1MapRB`

`void sl1MapRB(void *)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slBack1ColSet`

`void slBack1ColSet(void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slBitMapNbg0`

`void slBitMapNbg0(uint16_t, uint16_t, void *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slBitMapNbg1`

`void slBitMapNbg1(uint16_t, uint16_t, void *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slBitMapRbg0`

`void slBitMapRbg0(uint16_t, uint16_t, void *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slBMPalette`

`void slBMPalette(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 0 times.

## `slCharNbg0`

`void slCharNbg0(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slCharNbg1`

`void slCharNbg1(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slCharNbg2`

`void slCharNbg2(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slCharNbg3`

`void slCharNbg3(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slCharRbg0`

`void slCharRbg0(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColOffsetA`

`void slColOffsetA(int16_t, int16_t, int16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColOffsetAUse`

`void slColOffsetAUse(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColOffsetB`

`void slColOffsetB(int16_t, int16_t, int16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColOffsetBUse`

`void slColOffsetBUse(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColOffsetOn`

`void slColOffsetOn(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColorCalc`

`void slColorCalc(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColorCalcOn`

`void slColorCalcOn(uint16_t)`

//? Not measured yet. SaturnRingLib names it 4 times.

## `slColRAMMode`

`void slColRAMMode(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slColRate`

`void slColRate(int16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slCurRpara`

`void slCurRpara(uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slKtableRA`

`void slKtableRA(void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 6 times.

## `slKtableRB`

`void slKtableRB(void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 6 times.

## `slMakeKtable`

`void slMakeKtable(void *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slMapNbg0`

`void slMapNbg0(void *, void *, void *, void *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slMapNbg1`

`void slMapNbg1(void *, void *, void *, void *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slMapNbg2`

`void slMapNbg2(void *, void *, void *, void *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slMapNbg3`

`void slMapNbg3(void *, void *, void *, void *)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slOverPatRA`

`void slOverPatRA(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slOverPatRB`

`void slOverPatRB(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slOverRA`

`void slOverRA(uint16_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slOverRB`

`void slOverRB(uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPageNbg0`

`void slPageNbg0(void *, void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPageNbg1`

`void slPageNbg1(void *, void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPageNbg2`

`void slPageNbg2(void *, void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPageNbg3`

`void slPageNbg3(void *, void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPageRbg0`

`void slPageRbg0(void *, void *, uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPlaneNbg0`

`void slPlaneNbg0(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPlaneNbg1`

`void slPlaneNbg1(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPlaneNbg2`

`void slPlaneNbg2(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPlaneNbg3`

`void slPlaneNbg3(uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPlaneRA`

`void slPlaneRA(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPlaneRB`

`void slPlaneRB(uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slPriority`

`void slPriority(int16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slRparaInitSet`

`void slRparaInitSet(ROTSCROLL *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slRparaMode`

`void slRparaMode(uint16_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slScrAutoDisp`

`bool slScrAutoDisp(uint32_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slScrMatConv`

`void slScrMatConv(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrMatSet`

`void slScrMatSet(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrPosNbg0`

`void slScrPosNbg0(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrPosNbg1`

`void slScrPosNbg1(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrPosNbg2`

`void slScrPosNbg2(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrPosNbg3`

`void slScrPosNbg3(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrScaleNbg0`

`void slScrScaleNbg0(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrScaleNbg1`

`void slScrScaleNbg1(FIXED, FIXED)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slScrTransparent`

`void slScrTransparent(uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slSpriteCCalcCond`

`void slSpriteCCalcCond(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSpriteCCalcNum`

`void slSpriteCCalcNum(uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slZoomMode`

`void slZoomMode(uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 0 times.
