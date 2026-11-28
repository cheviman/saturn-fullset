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

Copies its third argument's count of bytes from its second argument to its first: the first is the destination. DMA_ScuMemCopy(dst_buf, src_buf, 64) left dst_buf holding src_buf's 64 bytes (the words A5A5A5A5 to A5A5A5B4).

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `DMA_ScuMemCopy(dst_buf, src_buf, 64)`.
- wrote through its pointer (out1): A5A5A5A5A5A5A5A6A5A5A5A7A5A5A5A8A5A5A5A9A5A5A5AAA5A5A5ABA5A5A5ACA5A5A5ADA5A5A5AEA5A5A5AFA5A5A5B0...

//? Not shown: whether the copy is complete when it returns or the SCU's DMA is still running; other sizes and alignments.

## `slCheckIntBackSet`

`bool slCheckIntBackSet(void)`

//? The case changed nothing the dump sees and printed no value: the calls `slCheckIntBackSet()`; `slCheckIntBackSet()`, then a dump at frame 1200 against the same program with the calls switched off.

## `slDMACopy`

`void slDMACopy(void *, void *, uint32_t)`

Copies its third argument's count of bytes from its first argument to its second: the first is the source. Called as (dst_buf, src_buf, 32) and then (dst_buf, src_buf, 16), dst_buf kept what it held (zeros, then AAAA in every word); slDMAWait's case calls it as (src, dst, 8) and finds dst holding src's bytes.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDMACopy(dst_buf, src_buf, sizeof(src_buf))`; `slDMACopy(dst_buf, src_buf, 8 * sizeof(uint16_t))`.
- wrote through its pointer (out1): 0000000000000000000000000000000000000000000000000000000000000000
- wrote through its pointer (out2): AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA

//? Not shown: whether the copy is complete when slDMACopy returns, without slDMAWait; what src_buf held after these calls (the case did not print it).

## `slDMAWait`

`void slDMAWait(void)`

After slDMACopy(src, dst, 8) and slDMAWait(), dst held src's 8 bytes, 1234 5678 9ABC DEF0.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDMAWait()`.
- wrote through its pointer (out1): 123456789ABCDEF0

//? Not shown: whether dst held them already before slDMAWait, so what the wait itself changes is not measured.

## `slDynamicFrame`

`bool slDynamicFrame(uint16_t)`

Both calls, slDynamicFrame(ON) then slDynamicFrame(OFF), returned 1, and the dump showed no difference from the control.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDynamicFrame(ON)`; `slDynamicFrame(OFF)`.
- returned (ret1): 00000001
- returned (ret2): 00000001

//? Not shown: what ON changes in how frames are paced (the dump is taken after OFF); what a return of 0 means.

## `slInitSystem`

`void slInitSystem(uint16_t, TEXTURE *, int8_t)`

Called again after the probe's own slInitSystem(TV_320x224, NULL, 1), the last call, slInitSystem(TV_704x240, &probe_tex, 1), left VDP2's TVMD at 8113 and SPCTL at 000C, the VDP1 system and user clipping commands (tables 0 and 1) with their lower-right corner at (703, 239) (02BF, 00EF), and the local coordinates command (table 2) at (352, 120) (0160, 0078): the screen's center. Four bytes of VDP2 VRAM near 0x25E3FF00 changed too.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slInitSystem(TV_640x480, &probe_tex, 3)`; `slInitSystem(TV_320x240, &probe_tex, -2)`; `slInitSystem(TV_704x240, &probe_tex, 1)`.
- VDP2 TVMD: 8100 to 8113
- VDP2 SPCTL: 0023 to 000C
- VDP1 command table 0 (0x25c00000, system clip to system clip): CMDXC 013F to 02BF, CMDYC 00DF to 00EF
- VDP1 command table 1 (0x25c00020, user clip to user clip): CMDXC 013F to 02BF, CMDYC 00DF to 00EF
- VDP1 command table 2 (0x25c00040, local coordinates to local coordinates): CMDXA 00A0 to 0160, CMDYA 0070 to 0078
- VDP2 VRAM 0x25e3ff01, 1 bytes: B0 to 50
- VDP2 VRAM 0x25e3ff05, 1 bytes: C8 to C4
- VDP2 VRAM 0x25e3ff81, 1 bytes: B0 to 50
- VDP2 VRAM 0x25e3ff85, 1 bytes: C8 to C4

//? Not shown: what the first two calls (TV_640x480, TV_320x240) left; what the texture table and the frame count argument change; what the four VDP2 VRAM bytes are.

## `slIntBackCancel`

`bool slIntBackCancel(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slIntBackCancel()`; `slIntBackCancel()`; `slIntBackCancel()`.
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slIntFunction`

`void slIntFunction(void (*) (void))`

//? The case changed nothing the dump sees and printed no value: the calls , then a dump at frame 1200 against the same program with the calls switched off.
//? The probe did not reach its end marker.

## `slSlaveFunc`

`void slSlaveFunc(void (*) (void *), void *)`

//? The case changed nothing the dump sees and printed no value: the calls `slSlaveFunc(slave_probe, slave_buf)`; `slSlaveFunc(slave_probe, slave_buf + 2)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSynch`

`void slSynch(void)`

//? The case changed nothing the dump sees and printed no value: the calls `slSynch()`; `slSynch()`; `slSynch()`, then a dump at frame 1200 against the same program with the calls switched off.

## `slTVOff`

`void slTVOff(void)`

Turns the display off: VDP2 TVMD went from 8100 to 0100, its bit 15 (DISP) cleared, and nothing else in VDP1 VRAM, VDP2 VRAM, color RAM or the VDP2 registers changed.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slTVOff()`.
- VDP2 TVMD: 8100 to 0100

//? Not measured: when within the frame TVMD is written. The native gives no frame image with the display off (#249), so only the dump was compared.

## `slTVOn`

`void slTVOn(void)`

//? The case changed nothing the dump sees and printed no value: the calls `slTVOn()`, then a dump at frame 1200 against the same program with the calls switched off.
//? After slInitSystem the display is already on (VDP2 TVMD 8100, bit 15, DISP, set), so there was nothing for slTVOn to change: what it writes when the display is off is the case still to measure.

## `SYS_CheckTrack`

`void SYS_CheckTrack(int32_t)`

//? Not measured yet.

## `SYS_Exit`

`void SYS_Exit(int32_t)`

//? Not measured yet.
