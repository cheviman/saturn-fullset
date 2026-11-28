<!--
	Name:         cinepak.md
	Description:  The behavior of SGL and SBL functions, module cinepak (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Cinepak movies (CPK)

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `CPK_CompleteDisp`

`void CPK_CompleteDisp(CpkHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_CreateGfsMovie`

`CpkHn CPK_CreateGfsMovie(CpkCreatePara *, GfsHn)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_DestroyGfsMovie`

`void CPK_DestroyGfsMovie(CpkHn)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_GetHeader`

`CpkHeader * CPK_GetHeader(CpkHn)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_GetPlayStatus`

`CpkPlayStatus CPK_GetPlayStatus(CpkHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_GetTime`

`int32_t CPK_GetTime(CpkHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_Init`

`bool CPK_Init(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_IsDispTime`

`bool CPK_IsDispTime(CpkHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_Pause`

`bool CPK_Pause(CpkHn, CpkPauseCmd)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_PreloadHeader`

`int32_t CPK_PreloadHeader(CpkHn)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_SetColor`

`void CPK_SetColor(CpkHn, CpkColorType)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_SetDecodeAddr`

`void CPK_SetDecodeAddr(CpkHn, void *, int32_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_SetPan`

`void CPK_SetPan(CpkHn, int32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_SetSpeed`

`void CPK_SetSpeed(CpkHn, int32_t, bool)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_SetVolume`

`void CPK_SetVolume(CpkHn, int32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_Start`

`void CPK_Start(CpkHn)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CPK_Stop`

`void CPK_Stop(CpkHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_Task`

`void CPK_Task(CpkHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CPK_VblIn`

`void CPK_VblIn(void)`

//? Not measured yet. SaturnRingLib names it 1 time.
