<!--
	Name:         peripheral.md
	Description:  The behavior of SGL and SBL functions, module peripheral (#22)
	Version:      0.2.0
	Created:      28-11-2026
	Modified:     30-11-2026
	Author:       Sebastian Toyos
-->
# Peripherals through the SMPC

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slGetPortData1`

`uint8_t slGetPortData1(void)`

Reads PDR1 (ST-169-R1) in the call and returns it: 7F with nothing set, and the value of slSetPortData1, 55, once port 1 was direct (slSetPortSelect1) with all its pins as outputs (slSetPortDir1). In the record bit 7 is 0.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 4 reads in [`records/smpc_ports.txt`](records/smpc_ports.txt), each with its read of PDR1 in the call.

//? Not measured: whether it clears bit 7 (PDR1's bit 7 read 0 in all of them). Nothing on the console.

## `slGetPortData2`

`uint8_t slGetPortData2(void)`

As slGetPortData1, for port 2: it reads PDR2 in the call and returns it (7F with nothing set).

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 2 reads in [`records/smpc_ports.txt`](records/smpc_ports.txt), each with its read of PDR2 in the call.

//? Not measured: whether it clears bit 7. Nothing on the console.

## `slRequestCommand`

`bool slRequestCommand(uint8_t, uint8_t)`

Asks for an SMPC command (ST-169-R1) by its place in enum SmpcCommand. With INTBACK running, as slInitSystem leaves it (`slCheckIntBackSet`), and the second argument at SMPC_NO_WAIT (0), the call itself writes nothing. The command goes to COMREG before the next INTBACK, and INTBACK goes on in the frames after it:

| first argument | COMREG | returns |
|---|---|---|
| 0 SMPC_MSHON | 00 | 0 |
| 1 SMPC_SSHON | 02 | 0 |
| 2 SMPC_SSHOFF | 03 | 0 |
| 3 SMPC_SNDON | 06 | 0 |
| 4 SMPC_SNDOFF | 07 | 0 |
| 5 SMPC_CDON | 08 | 0 |
| 6 SMPC_CDOFF | 09 | 0 |
| 7 SMPC_SYSRES | 0D | 0 |
| 8 SMPC_CKC352, 9 SMPC_CKC320 | none | FFFFFFFF |
| 10 SMPC_NMIREQ | 18 | 0 |
| 11 SMPC_RESENA | 19 | 0 |
| 12 SMPC_RESDIS | 1A | 0 |
| 13 SMPC_GETSTS, 14 SMPC_GETPER | none but INTBACK's 10 | 0 |
| 15 SMPC_SETMEM | 17 | 0 |
| 16 SMPC_SETTIM | 16 | 0 |
| 17 SMPC_CMDMAX, 255 | none | FFFFFFFF |

So 0 in R0 is a command taken and FFFFFFFF one that isn't, and as a bool the first is false and the second true. With SMPC_WAIT (1) and INTBACK running, 3, 4, 5, 6, 11 and 12 return FFFFFFFF and send nothing, and 13 and 14 return 0. After slIntBackCancel, with SMPC_NO_WAIT, 2, 3, 4, 11 and 12 go to COMREG inside the call, which returns 0, and 14 (SMPC_GETPER) starts INTBACK again.

SSHON (1) with the slave running, SSHOFF (2) and NMIREQ (10) stopped the program on the native: the slave or the master had lost its program. After SYSRES (7) the native went on with it.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 33 programs of one call each in [`records/smpc_ports.txt`](records/smpc_ports.txt), with COMREG's writes from the native's events between a mark before the call and about 2 frames after it. The same programs without the call write only INTBACK's 10, and nothing after slIntBackCancel.

//? Not measured: SMPC_WAIT after slIntBackCancel, the other first arguments there, the IREG values of SETMEM and SETTIM (the probe gave none), what 13 and 14 change in what INTBACK asks for, and the real SYSRES. Nothing on the console.

## `slSetPortData1`

`void slSetPortData1(uint8_t)`

Writes the 7 low bits of the argument to PDR1 (ST-169-R1) in the call (FF gives 7F), with INTBACK running or not.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 00, 55, 7F and FF, and 55 again in direct mode, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls. The 55, written before slIntBackCancel, was read back by slGetPortData1 once the port was direct with all its pins as outputs.

//? Nothing on the console.

## `slSetPortData2`

`void slSetPortData2(uint8_t)`

As slSetPortData1, for port 2: it writes the 7 low bits of the argument to PDR2 in the call.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 00, 2A and FF, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls.

//? Nothing on the console.

## `slSetPortDir1`

`bool slSetPortDir1(uint8_t)`

Sets which way port 1's pins go when the program drives them itself: DDR1 (ST-169-R1) becomes the 7 low bits of the argument (FF gives 7F) during the call, and it returns 0. While INTBACK is running (`slCheckIntBackSet`), as slInitSystem leaves it, it writes nothing and returns FFFFFFFF in R0 (true as a bool): the program has to call slIntBackCancel first.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 5 calls with INTBACK running (none written, in the call or in the 3 frames after it) and 7 after slIntBackCancel (each written once, in the call), in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls.

//? Nothing on the console.

## `slSetPortDir2`

`bool slSetPortDir2(uint8_t)`

As slSetPortDir1, for port 2: DDR2 becomes the 7 low bits of the argument. With INTBACK running it writes nothing and returns FFFFFFFF.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 4 values with INTBACK running and 5 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls. Round 2's sweep and #252 gave the FFFFFFFF of a running INTBACK for every value.

//? Nothing on the console.

## `slSetPortExt1`

`bool slSetPortExt1(uint8_t)`

Turns on port 1's external latch with SMPC_EXL_ENA (0), which sets EXLE's bit 0 (ST-169-R1), and turns it off with any other value (1, SMPC_EXL_DIS, and 2 measured), which clears it. Port 2's bit stays as it was. It writes EXLE in the call and returns 0, with INTBACK running or not.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 5 calls with INTBACK running and 2 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls.

//? Nothing on the console.

## `slSetPortExt2`

`bool slSetPortExt2(uint8_t)`

As slSetPortExt1, for port 2, with EXLE's bit 1: with both latches on EXLE is 03.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 5 calls with INTBACK running and 2 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls.

//? Nothing on the console.

## `slSetPortSelect1`

`bool slSetPortSelect1(uint8_t)`

Chooses who reads port 1: SMPC_SH2_DIRECT (0), the program, which sets IOSEL's bit 0 (ST-169-R1), or any other value (1, SMPC_CONTROL, and 2 and FF measured), the SMPC, which clears it. Port 2's bit stays as it was. It writes IOSEL in the call and returns 0. While INTBACK is running (`slCheckIntBackSet`) it writes nothing and returns FFFFFFFF in R0: the program has to call slIntBackCancel first.

With INTBACK cancelled, each frame writes EXLE with 01 once for each port the program reads: once with either one, twice with both, and not at all with none. It was so in every step of the record.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 7 calls with INTBACK running and 8 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls. Round 2's sweep and #252 gave the FFFFFFFF of a running INTBACK for every value.

//? Not measured: what SGL reads from a direct port in each frame, and what that EXLE write is for (it goes over what slSetPortExt1 and 2 set). Nothing on the console.

## `slSetPortSelect2`

`bool slSetPortSelect2(uint8_t)`

As slSetPortSelect1, for port 2, with IOSEL's bit 1: port 1's bit stays as it was. With both ports read by the program IOSEL is 03. With INTBACK running it writes nothing and returns FFFFFFFF.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 6 calls with INTBACK running and 6 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls. Round 2's sweep and #252 gave the FFFFFFFF of a running INTBACK for every value.

//? Nothing on the console.
