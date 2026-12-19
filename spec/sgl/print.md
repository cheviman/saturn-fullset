<!--
	Name:         print.md
	Description:  The behavior of SGL and SBL functions, module print (#22)
	Version:      0.2.0
	Created:      28-11-2026
	Modified:     30-11-2026
	Author:       Sebastian Toyos
-->
# Text on the scroll screen

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slCurColor`

`void slCurColor(uint16_t)`

Sets the color slPrint writes with, from the next slPrint on: the 4 low bits of the argument become bits 15 to 12, the palette number, of each pattern name that slPrint writes (ST-058-R2 4.6). It changes no register and nothing in VDP2 VRAM itself.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL; before each slPrint("AB", slLocate(3, 4)), slCurColor with 0, 1, 15, 10H, 100H, FFFFH and 0, with the whole of VDP2 VRAM compared with a copy taken before each step. slCurColor changed nothing. slPrint's two pattern names, at 0x25E76206 and 0x25E76208, were 0082 0084, 1082 1084, F082 F084, 0082 0084, the same again, F082 F084 and 0082 0084. slPrint writes them during the call (marked 5A5A before the call and read right after it). The same steps without the calls changed nothing.

//? Not measured: other pattern name forms than the one slInitSystem leaves for slPrint's page.

## `slDec2Hex`

`uint32_t slDec2Hex(uint32_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDec2Hex(123)`; `slDec2Hex(255)`; `slDec2Hex(1999)`.
- returned (ret1): 00000051
- returned (ret2): 000000A5
- returned (ret3): 00000343

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slDec2Hex(123)`: printed ret1=00000051
- `slDec2Hex(0)`: printed ret1=00000000
- `slDec2Hex(0x1)`: printed ret1=00000001
- `slDec2Hex(0x2)`: printed ret1=00000002
- `slDec2Hex(0x4)`: printed ret1=00000004
- `slDec2Hex(0x8)`: printed ret1=00000008
- `slDec2Hex(0x10)`: printed ret1=0000000A
- `slDec2Hex(0x20)`: printed ret1=00000014
- `slDec2Hex(0x40)`: printed ret1=00000028
- `slDec2Hex(0x80)`: printed ret1=00000050
- `slDec2Hex(0x100)`: printed ret1=00000064
- `slDec2Hex(0x200)`: printed ret1=000000C8
- `slDec2Hex(0x400)`: printed ret1=00000190
- `slDec2Hex(0x800)`: printed ret1=00000320
- `slDec2Hex(0x1000)`: printed ret1=000003E8
- `slDec2Hex(0x2000)`: printed ret1=000007D0
- `slDec2Hex(0x4000)`: printed ret1=00000FA0
- `slDec2Hex(0x8000)`: printed ret1=00001F40
- `slDec2Hex(0x80000000)`: printed ret1=04C4B400

Argument 1, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 31.

//? Not measured: values outside the sweep, and arguments swept together.
