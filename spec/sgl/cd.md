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

//? Not measured yet. SaturnRingLib names it 1 time.

## `CDC_CdPlay`

`int32_t CDC_CdPlay(CdcPly *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CDC_CdSeek`

`int32_t CDC_CdSeek(CdcPos *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `CDC_GetCurStat`

`int32_t CDC_GetCurStat(CdcStat *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `CDC_TgetToc`

`int32_t CDC_TgetToc(uint32_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_ByteToSct`

`int32_t GFS_ByteToSct(GfsHn, int32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_Close`

`void GFS_Close(GfsHn)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `GFS_Fread`

`int32_t GFS_Fread(GfsHn, int32_t, void *, int32_t)`

//? Not measured yet. SaturnRingLib names it 4 times.

## `GFS_GetDirInfo`

`int32_t GFS_GetDirInfo(int32_t, GfsDirId *)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `GFS_GetFileInfo`

`void GFS_GetFileInfo(GfsHn, int32_t *, int32_t *, int32_t *, int32_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_GetFileSize`

`void GFS_GetFileSize(GfsHn, int32_t *, int32_t *, int32_t *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_Init`

`int32_t GFS_Init(int32_t, void *, GfsDirTbl *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_IsEof`

`bool GFS_IsEof(GfsHn)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_Load`

`int32_t GFS_Load(int32_t, int32_t, void *, int32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_LoadDir`

`int32_t GFS_LoadDir(int32_t, GfsDirTbl *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_NameToId`

`int32_t GFS_NameToId(int8_t *)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `GFS_Open`

`GfsHn GFS_Open(int32_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `GFS_Seek`

`int32_t GFS_Seek(GfsHn, int32_t, int32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_SetDir`

`int32_t GFS_SetDir(GfsDirTbl *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `GFS_Tell`

`int32_t GFS_Tell(GfsHn)`

//? Not measured yet. SaturnRingLib names it 1 time.
