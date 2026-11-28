<!--
	Name:         peripheral.md
	Description:  The behavior of SGL and SBL functions, module peripheral (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Peripherals through the SMPC

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slGetPortData1`

`uint8_t slGetPortData1(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slGetPortData1()`; `slGetPortData1()`; `slGetPortData1()`.
- returned (ret1): 0000007F
- returned (ret2): 0000007F
- returned (ret3): 0000007F

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slGetPortData2`

`uint8_t slGetPortData2(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slGetPortData2()`; `slGetPortData2()`.
- returned (ret1): 0000007F
- returned (ret2): 0000007F

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slRequestCommand`

`bool slRequestCommand(uint8_t, uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slRequestCommand(1, 1)`; `slRequestCommand(2, 3)`; `slRequestCommand(4, 5)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortData1`

`void slSetPortData1(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortData1(0x7f)`; `slSetPortData1(0x01)`; `slSetPortData1(0x55)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortData2`

`void slSetPortData2(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortData2(0x7f)`; `slSetPortData2(0x00)`; `slSetPortData2(0xff)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortDir1`

`bool slSetPortDir1(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortDir1(0x00)`; `slSetPortDir1(0x40)`; `slSetPortDir1(0x80)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortDir2`

`bool slSetPortDir2(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortDir2(0x00)`; `slSetPortDir2(0x40)`; `slSetPortDir2(0x00)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortExt1`

`bool slSetPortExt1(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortExt1(0x01)`; `slSetPortExt1(0x02)`; `slSetPortExt1(0x03)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortExt2`

`bool slSetPortExt2(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortExt2(SMPC_EXL_ENA)`; `slSetPortExt2(SMPC_EXL_DIS)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortSelect1`

`bool slSetPortSelect1(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortSelect1(SMPC_SH2_DIRECT)`; `slSetPortSelect1(SMPC_CONTROL)`; `slSetPortSelect1(SMPC_SH2_DIRECT)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slSetPortSelect2`

`bool slSetPortSelect2(uint8_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slSetPortSelect2(SMPC_SH2_DIRECT)`; `slSetPortSelect2(SMPC_CONTROL)`; `slSetPortSelect2(SMPC_SH2_DIRECT)`, then a dump at frame 1200 against the same program with the calls switched off.
