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

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slInitSound(prog_buf, sizeof(prog_buf), map_buf, sizeof(map_buf))`.
- sound RAM 0x25a00000, 263 bytes: 0007FFFC000004000000040000000400 to 271011D62710271011D62710271011D6...
- sound RAM 0x25a0010a, 1 bytes: 04 to 00
- sound RAM 0x25a0010e, 1 bytes: 04 to 00
- sound RAM 0x25a00112, 1 bytes: 04 to 00
- sound RAM 0x25a00116, 1 bytes: 04 to 00
- sound RAM 0x25a0011a, 1 bytes: 04 to 00
- and 30 more spans of sound RAM
- SCSP registers 0x25b00001, 1 bytes: 25 to 00
- SCSP registers 0x25b00006, 6 bytes: 7FFF001F001F to 000000000000
- SCSP registers 0x25b00010, 1 bytes: 48 to 00
- SCSP registers 0x25b00015, 3 bytes: 0700E0 to 000000
- SCSP registers 0x25b00030, 1 bytes: 48 to 00
- SCSP registers 0x25b00037, 1 bytes: F6 to 00
- and 59 more spans of SCSP registers

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.
//? The probe did not reach its end marker: part of what it printed may be missing.

## `slPCMOff`

`bool slPCMOff(PCM *)`

//? The case changed nothing the dump sees and printed no value: the calls `slPCMOff(&probe_pcm)`; `slPCMOff(&probe_pcm)`; `slPCMOff(&probe_pcm)`, then a dump at frame 1200 against the same program with the calls switched off.
//? The probe did not reach its end marker.

## `slPCMOn`

`int8_t slPCMOn(PCM *, void *, uint32_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPCMOn(&probe_pcm, probe_data, 64)`; `slPCMOn(&probe_pcm, probe_data, 32)`; `slPCMOn(&probe_pcm, probe_data, 16)`.
- returned (ret1): FFFFFFFE
- returned (ret2): FFFFFFFE
- returned (ret3): FFFFFFFE

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPCMOn(&probe_pcm, probe_data, 64)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x1)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x2)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x4)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x8)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x10)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x20)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x40)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x80)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x100)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x200)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x400)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x800)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x1000)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x2000)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x4000)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x8000)`: printed ret1=FFFFFFFE
- `slPCMOn(&probe_pcm, probe_data, 0x80000000)`: printed ret1=FFFFFFFE

Argument 3, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 31.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPCMParmChange`

`bool slPCMParmChange(PCM *)`

//? The case changed nothing the dump sees and printed no value: the calls `slPCMParmChange(&pcm1)`; `slPCMParmChange(&pcm2)`; `slPCMParmChange(&pcm3)`, then a dump at frame 1200 against the same program with the calls switched off.
//? The probe did not reach its end marker.

## `slPCMStat`

`bool slPCMStat(PCM *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPCMStat(&pcm1)`; `slPCMStat(&pcm2)`; `slPCMStat(&pcm3)`.
- returned (ret1): 00000001
- returned (ret2): 00000001
- returned (ret3): 00000001

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `SND_ChgEfct`

`SndRet SND_ChgEfct(SndEfctBnkNum)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_ChgMap`

`SndRet SND_ChgMap(SndAreaMap)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_GetAnlHzVl`

`void SND_GetAnlHzVl(SndCdHzSrVl *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_GetAnlTlVl`

`void SND_GetAnlTlVl(SndCdVlAnl *, SndCdVlAnl *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_Init`

`void SND_Init(SndIniDt *)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_MoveData`

`void SND_MoveData(uint16_t *, uint32_t, uint16_t, uint16_t)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_SetCdDaLev`

`SndRet SND_SetCdDaLev(SndLev, SndLev)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_SetCdDaPan`

`SndRet SND_SetCdDaPan(SndPan, SndPan)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_StartVlAnl`

`SndRet SND_StartVlAnl(void)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.

## `SND_StopVlAnl`

`SndRet SND_StopVlAnl(void)`

//? Not measured: the probe has no disc files, CD audio, movie or sound driver yet. SaturnRingLib's samples that call it run on the native with Sega's library (the judge's reference), which is the measurement still to take.
