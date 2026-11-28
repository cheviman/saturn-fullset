<!--
	Name:         cd.md
	Description:  The behavior of SGL and SBL functions, module cd (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# CD: GFS files and CDC

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `CDC_CdInit`

`int32_t CDC_CdInit(int32_t, int32_t, int32_t, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CDC_CdPlay`

`int32_t CDC_CdPlay(CdcPly *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CDC_CdSeek`

`int32_t CDC_CdSeek(CdcPos *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CDC_GetCurStat`

`int32_t CDC_GetCurStat(CdcStat *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `CDC_TgetToc`

`int32_t CDC_TgetToc(uint32_t *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_ByteToSct`

`int32_t GFS_ByteToSct(GfsHn, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Close`

`void GFS_Close(GfsHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Fread`

`int32_t GFS_Fread(GfsHn, int32_t, void *, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_GetDirInfo`

`int32_t GFS_GetDirInfo(int32_t, GfsDirId *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_GetFileInfo`

`void GFS_GetFileInfo(GfsHn, int32_t *, int32_t *, int32_t *, int32_t *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_GetFileSize`

`void GFS_GetFileSize(GfsHn, int32_t *, int32_t *, int32_t *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Init`

`int32_t GFS_Init(int32_t, void *, GfsDirTbl *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_IsEof`

`bool GFS_IsEof(GfsHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Load`

`int32_t GFS_Load(int32_t, int32_t, void *, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_LoadDir`

`int32_t GFS_LoadDir(int32_t, GfsDirTbl *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_NameToId`

`int32_t GFS_NameToId(int8_t *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Open`

`GfsHn GFS_Open(int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Seek`

`int32_t GFS_Seek(GfsHn, int32_t, int32_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_SetDir`

`int32_t GFS_SetDir(GfsDirTbl *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `GFS_Tell`

`int32_t GFS_Tell(GfsHn)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.
