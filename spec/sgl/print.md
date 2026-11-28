<!--
	Name:         print.md
	Description:  The behavior of SGL and SBL functions, module print (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Text on the scroll screen

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slCurColor`

`void slCurColor(uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slCurColor(0x1234)`; `slCurColor(0x5678)`; `slCurColor(0x9ABC)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slDec2Hex`

`uint32_t slDec2Hex(uint32_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDec2Hex(123)`; `slDec2Hex(255)`; `slDec2Hex(1999)`.
- returned (ret1): 00000051
- returned (ret2): 000000A5
- returned (ret3): 00000343

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.
