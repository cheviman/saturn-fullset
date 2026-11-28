<!--
	Name:         sound.md
	Description:  The behavior of SGL and SBL functions, module sound (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Sound

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slInitSound`

`void slInitSound(uint8_t *, uint32_t, uint8_t *, uint32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPCMOff`

`bool slPCMOff(PCM *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPCMOn`

`int8_t slPCMOn(PCM *, void *, uint32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPCMParmChange`

`bool slPCMParmChange(PCM *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slPCMStat`

`bool slPCMStat(PCM *)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `SND_ChgEfct`

`SndRet SND_ChgEfct(SndEfctBnkNum)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_ChgMap`

`SndRet SND_ChgMap(SndAreaMap)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_GetAnlHzVl`

`void SND_GetAnlHzVl(SndCdHzSrVl *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_GetAnlTlVl`

`void SND_GetAnlTlVl(SndCdVlAnl *, SndCdVlAnl *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_Init`

`void SND_Init(SndIniDt *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_MoveData`

`void SND_MoveData(uint16_t *, uint32_t, uint16_t, uint16_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_SetCdDaLev`

`SndRet SND_SetCdDaLev(SndLev, SndLev)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `SND_SetCdDaPan`

`SndRet SND_SetCdDaPan(SndPan, SndPan)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_StartVlAnl`

`SndRet SND_StartVlAnl(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SND_StopVlAnl`

`SndRet SND_StopVlAnl(void)`

//? Not measured yet. SaturnRingLib names it 1 time.
