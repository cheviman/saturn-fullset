<!--
	Name:         system.md
	Description:  The behavior of SGL and SBL functions, module system (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# System: start, frames, interrupts, the slave, DMA

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `DMA_ScuMemCopy`

`void DMA_ScuMemCopy(void *, void *, uint32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slCheckIntBackSet`

`bool slCheckIntBackSet(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slDMACopy`

`void slDMACopy(void *, void *, uint32_t)`

//? Not measured yet. SaturnRingLib names it 26 times.

## `slDMAWait`

`void slDMAWait(void)`

//? Not measured yet. SaturnRingLib names it 5 times.

## `slDynamicFrame`

`bool slDynamicFrame(uint16_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slInitSystem`

`void slInitSystem(uint16_t, TEXTURE *, int8_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slIntBackCancel`

`bool slIntBackCancel(void)`

//? Not measured yet. SaturnRingLib names it 4 times.

## `slIntFunction`

`void slIntFunction(void (*) (void))`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSlaveFunc`

`void slSlaveFunc(void (*) (void *), void *)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSynch`

`void slSynch(void)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slTVOff`

`void slTVOff(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slTVOn`

`void slTVOn(void)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SYS_CheckTrack`

`void SYS_CheckTrack(int32_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `SYS_Exit`

`void SYS_Exit(int32_t)`

//? Not measured yet. SaturnRingLib names it 2 times.
