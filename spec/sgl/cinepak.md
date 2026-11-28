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

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_CreateGfsMovie`

`CpkHn CPK_CreateGfsMovie(CpkCreatePara *, GfsHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_DestroyGfsMovie`

`void CPK_DestroyGfsMovie(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_GetHeader`

`CpkHeader * CPK_GetHeader(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_GetPlayStatus`

`CpkPlayStatus CPK_GetPlayStatus(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_GetTime`

`int32_t CPK_GetTime(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_Init`

`bool CPK_Init(void)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_IsDispTime`

`bool CPK_IsDispTime(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_Pause`

`bool CPK_Pause(CpkHn, CpkPauseCmd)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_PreloadHeader`

`int32_t CPK_PreloadHeader(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_SetColor`

`void CPK_SetColor(CpkHn, CpkColorType)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_SetDecodeAddr`

`void CPK_SetDecodeAddr(CpkHn, void *, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_SetPan`

`void CPK_SetPan(CpkHn, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_SetSpeed`

`void CPK_SetSpeed(CpkHn, int32_t, bool)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_SetVolume`

`void CPK_SetVolume(CpkHn, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_Start`

`void CPK_Start(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_Stop`

`void CPK_Stop(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_Task`

`void CPK_Task(CpkHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CPK_VblIn`

`void CPK_VblIn(void)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.
