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

//? Not measured yet. SaturnRingLib names it 2 times.

## `slGetPortData2`

`uint8_t slGetPortData2(void)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slRequestCommand`

`bool slRequestCommand(uint8_t, uint8_t)`

//? Not measured yet. SaturnRingLib names it 0 times.

## `slSetPortData1`

`void slSetPortData1(uint8_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetPortData2`

`void slSetPortData2(uint8_t)`

//? Not measured yet. SaturnRingLib names it 1 time.

## `slSetPortDir1`

`bool slSetPortDir1(uint8_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slSetPortDir2`

`bool slSetPortDir2(uint8_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slSetPortExt1`

`bool slSetPortExt1(uint8_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slSetPortExt2`

`bool slSetPortExt2(uint8_t)`

//? Not measured yet. SaturnRingLib names it 2 times.

## `slSetPortSelect1`

`bool slSetPortSelect1(uint8_t)`

//? Not measured yet. SaturnRingLib names it 3 times.

## `slSetPortSelect2`

`bool slSetPortSelect2(uint8_t)`

//? Not measured yet. SaturnRingLib names it 3 times.
