<!--
	Name:         peripheral.md
	Description:  The behavior of SGL and SBL functions, module peripheral (#22)
	Version:      0.3.0
	Created:      28-11-2026
	Modified:     25-12-2026
	Author:       Sebastian Toyos
-->
# Peripherals through the SMPC

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## The entries: Smpc_Peripheral and Smpc_Status (#948)

Smpc_Peripheral points to 30 entries of 24 bytes (PerDigital and the structures that lie over it): port 1's are 0 to 14 and port 2's 15 to 29. A peripheral on the port itself is in its first entry, and a 6Player's connector n in entry n - 1 of its port.

**When they change.** SGL sends one INTBACK for each slSynch interval, in its first V-blank, 7 lines after V-blank-in (VCNT E7H in TV_320x224), and at that same moment writes in the entries what the INTBACK before it read. So with an interval of 1 they change once a frame, and with 2 once every two: a program that looks at them once for each slSynch sees every push once. That is so with port 2 read by the SMPC. With port 2 at SMPC_SH2_DIRECT, alone or with port 1, SGL sends the INTBACK in one of every two intervals, and the entries of both ports change once every two slSynch: a push stays in them for two, so a program that looks once for each slSynch sees it twice, and a press that begins and ends between two of those reads isn't seen.

**id.** The SMPC's peripheral id: 02 the pad, 16H the 3D pad, 13H the wheel, 34H the keyboard, E1H and E2H the Mega Drive pads of 3 and 6 buttons, E3H the mouse, FAH the Stunner while the SMPC reads its port, 25H (PER_ID_StnShooting) the Stunner on a port the program reads, and FFH (PER_ID_NotConnect) nothing.

**ext** is 0 in all of them.

**data, push and pull.** The three are 0 for "yes", a bit for each button in the peripheral data's order. data has 0 for a button that is down; push has 0 only in the first INTBACK that finds it down, and pull only in the first that finds it up again: push is data OR NOT old, and pull is old OR NOT data, with old the data of the INTBACK before. With nothing new both are FFFFH. An entry whose id is new starts with the three at FFFFH, even with a button already down, which comes as a push in the next one. An entry that loses its peripheral gets id FFH and the three at FFFFH (//? measured with no button down). The keyboard's data has its low 3 bits at 0 from the second INTBACK on, which come once as a push.

**x, y, z (byte 8 on).**

- The 3D pad: the stick's x and y in bytes 8 and 9, and then the right and the left trigger in 10 and 11.
- The wheel: its position in byte 8 (7FH in the entry's first INTBACK), with 9 and 10 at 7FH.
- The keyboard: its flags (make, break and the locks) in byte 8 and the key's code in byte 9.
- The mouse: x and y, 16 bits each (bytes 8 and 10), are sums: each INTBACK adds its movement to them, wrapping at 16 bits, and nothing puts them back to 0 but the program. x adds the mouse's x and y subtracts its y, so y grows downwards if the mouse's is positive upwards. The movement is taken as a number of 9 bits in two's complement: the data byte, less 256 when the sign bit is 1, and with the over bit another 256 in the sign's direction (so over adds 511 at most and takes away 512). ST-169-R1's table 3.16 calls the byte an absolute value: with a mouse that sent sign and size, a movement of -5 would move x by -251, and that is what the record has, since the native sends it so. The mouse's buttons are in data at the bits of A, B, C and START: left 0400H, right 0200H, middle 0100H, start 0800H. data has the movement too, as a pad's directions, 0 for yes: 8000H for x above 0, 4000H for x below 0, 1000H for y above 0 and 2000H for y below 0, with push and pull as for a button. The first INTBACK that finds the mouse adds no movement. //? With both over bits, a movement of (300, -300), only 8000H was at 0: the rule for a large movement isn't known.
- The other peripherals don't write there, and what was there before stays, also when the peripheral changes.

**The Stunner (Virtua Gun).** With INTBACK reading its port its entry has only the id FAH. Its position comes after slIntBackCancel, slSetPortSelect1 or 2 with SMPC_SH2_DIRECT, EXTEN's EXLTEN set (0200H in SGL's copy, VDP2_EXTEN) and slRequestCommand to start INTBACK again. The entry's id is then 25H (F0H for one slSynch at times), data has the trigger at 0400H and START at 0800H, with push and pull as above, x is HCNT (two for each dot in TV_320x224: 200 for dot 100) and y is VCNT, as VDP2 latched them. x and y are 0 when VDP2 latched nothing (TVSTAT's EXLTFG at 0): the gun aimed off the screen or at dark.

SGL reads each port in two V-blanks: in one it writes EXLE with that port's bit, so that the gun's signal latches the counters, and in the next it writes EXLE without it, reads PDR, and TVSTAT, and with EXLTFG at 1 VCNT and HCNT. Port 1 is armed in the interval's first V-blank and read in its last; port 2 is armed in the last and read in the first. So:

- With an interval of 2 or more, both work, together or alone.
- **With an interval of 1 it doesn't work**: the first V-blank is also the last, and port 1 is always armed and never read, port 2 always read and never armed. Port 1 alone ends with id 00 and data 0; port 2 alone has its id and buttons but x and y at 0; and with both, the two entries get port 2's buttons and port 1's position. SaturnRingLib says the same: its gun needs SRL_FRAMERATE at 2 or more.

That is what the EXLE of 01 in each frame of slSetPortSelect1's section is: port 1's latch, armed again in every interval. The value of slSetPortExt1 and 2 (SMPC_EXL_ENA or SMPC_EXL_DIS) lasts until then and changed nothing here.

**Smpc_Status** has what the last INTBACK that asked for the status gave: cond is OREG0 (80H here: the clock is set), rtc is OREG1 to OREG7 as they come (BCD: the year in two bytes, the day of the week and the month in one, 4 bits each, then the day, hours, minutes and seconds), ctg is OREG8, area OREG9, system OREG10 and OREG11 (3F02H, and 3E02H after SMPC_SNDOFF) and smem OREG12 to OREG15; the dummies are 0. It is filled right after that INTBACK, in the same V-blank. slInitSystem asks for it once and then SGL doesn't: rtc stands still until slRequestCommand(SMPC_GETSTS), and from then on it is filled in every INTBACK, until SMPC_GETPER.

Measured (#948): native emulator, chevoz cad81ca2, Sega's SGL, TV_320x224: [`records/smpc_entries.txt`](records/smpc_entries.txt), 11 programs with the inputs given frame by frame by the emulator, and one that waits for entry 0 to change. push and pull by the rule in the 57 entries that changed them (as 1 for "yes" it misses the 57), and the mouse's x and y in its 26 (with the byte as sign and size it misses 17). The V-blank's line: 11 changes seen by a program that watches entry 0 while it reads VCNT, all at E7H. The status against OREG5 to 15 read by the program beside it (OREG0 to 4 had the peripherals' data by then), and with SMEM given by the emulator.

//? Not measured: a real mouse's byte (two's complement or not: SGL's sum only makes sense with the first), and so y's direction in the hand; a new mouse's first x and y over another peripheral's; the 15 connectors of other taps; the mission stick; and a gun with an interval of 1 on the console. On the native the gun's position is given by the emulator, not by a light sensor. Nothing on the console.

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
| 13 SMPC_GETSTS | none but INTBACK's 10, with IREG0 at 01 from the next one on | 0 |
| 14 SMPC_GETPER | none but INTBACK's 10, with IREG0 back at 00 | 0 |
| 15 SMPC_SETMEM | 17, with IREG0 to 3 from Smpc_Status->smem | 0 |
| 16 SMPC_SETTIM | 16, with IREG0 to 6 from Smpc_Status->rtc | 0 |
| 17 SMPC_CMDMAX, 255 | none | FFFFFFFF |

So 0 in R0 is a command taken and FFFFFFFF one that isn't, and as a bool the first is false and the second true. With SMPC_WAIT (1) and INTBACK running, 3, 4, 5, 6, 11 and 12 return FFFFFFFF and send nothing, and 13 and 14 return 0. After slIntBackCancel, with SMPC_NO_WAIT, 2, 3, 4, 11 and 12 go to COMREG inside the call, which returns 0, and 14 (SMPC_GETPER) starts INTBACK again.

**SMPC_GETSTS and SMPC_GETPER** choose what every INTBACK from the next one on asks for: GETSTS puts IREG0 at 01, the status before the peripherals, which fills Smpc_Status in each one, and GETPER puts it back at 00, the peripherals alone. IREG1 (08, or 38 with port 1 at SMPC_SH2_DIRECT, C8 with port 2 and F8 with both) and IREG2 (F0) don't change. With port 2 direct IREG0 was FF, not 01, after GETSTS. With GETSTS SGL reads OREG0 to 15 and then writes 80 to IREG0, INTBACK's continue, and the peripherals' data comes after it; GETPER has no such write. They don't wait in the queue below: with a command asked for in the same frame, both go in the next V-blank, and of GETSTS and then GETPER the last one counts. After slIntBackCancel either starts INTBACK again, in the next V-blank, and returns 0 without waiting; GETSTS does so with SMPC_WAIT too.

**SMPC_SETMEM and SMPC_SETTIM** take their parameters from Smpc_Status when the command is sent: smem's 4 bytes in IREG0 to 3, and rtc's first 7 in IREG0 to 6, as they are (BCD, the day of the week in the month's upper 4 bits). So the program writes them there and then calls. A GETSTS that fills Smpc_Status in the meantime writes over them.

**Several commands in a frame.** With INTBACK running and SMPC_NO_WAIT they wait in a queue of 31, in order, and each call returns 0; one more while 31 are waiting returns FFFFFFFF and is lost. At each V-blank, before the INTBACK, SGL sends the first, and how many more depends on the master's free-running counter (FRC, which SGL leaves counting at the clock / 128): with FRC below 8000H only that one, and the next in the next V-blank; from 8000H on all that are waiting, each after SF goes to 0. FRC wraps every 18.7 frames, so a program sees about 9 frames with one command each and then 9 with all of them. The INTBACK goes on in each of those frames, after the commands.

After slIntBackCancel each call sends its command itself, after waiting for SF to be 0. With SMPC_NO_WAIT it returns at once, and with SMPC_WAIT when SF is 0 again, both with 0.

SSHON (1) with the slave running, SSHOFF (2) and NMIREQ (10) stopped the program on the native: the slave or the master had lost its program. After SYSRES (7) the native went on with it.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 33 programs of one call each in [`records/smpc_ports.txt`](records/smpc_ports.txt), with COMREG's writes from the native's events between a mark before the call and about 2 frames after it. The same programs without the call write only INTBACK's 10, and nothing after slIntBackCancel.

Measured (#948): native emulator, chevoz cad81ca2, Sega's SGL: [`records/smpc_commands.txt`](records/smpc_commands.txt): 16 programs of one plan each with the SMPC's registers in every frame, and 21 with the queue: 5 to 40 commands in one frame, asked for in four different frames, 1, 2 and 5 in each of 30 frames, and 2 in each with FRC written by the program before every slSynch (1000H and 7000H: one a frame in all; 9000H and E000H: two in all). The control is the program with no command.

//? Not measured: the first arguments 0, 1 and 5 to 10 after slIntBackCancel, GETPER with SMPC_WAIT after it, GETPER and then GETSTS in a frame, FRC's exact limit, and the real SYSRES. Nothing on the console, where a command takes the SMPC's own time. Whether sending one command a frame or all of them by FRC is a choice of SGL's or an error isn't known.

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

With INTBACK cancelled and an interval of 1, each frame writes EXLE once for each port at SMPC_SH2_DIRECT: once with either one, twice with both, and not at all with none. Port 1 sets bit 0. Port 2 clears bit 1 and leaves bit 0 as it was: 01 in every step of the record, where port 1 had been direct before, and 00 with port 2 alone (#948).

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 7 calls with INTBACK running and 8 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls. Round 2's sweep and #252 gave the FFFFFFFF of a running INTBACK for every value.

What SGL reads from a direct port and what that EXLE write is for: the light gun's latch, in "The entries" above (#948). It goes over what slSetPortExt1 and 2 set.

//? Nothing on the console.

## `slSetPortSelect2`

`bool slSetPortSelect2(uint8_t)`

As slSetPortSelect1, for port 2, with IOSEL's bit 1: port 1's bit stays as it was. With both ports read by the program IOSEL is 03. With INTBACK running it writes nothing and returns FFFFFFFF.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 6 calls with INTBACK running and 6 after slIntBackCancel, in [`records/smpc_ports.txt`](records/smpc_ports.txt), against the same steps without the calls. Round 2's sweep and #252 gave the FFFFFFFF of a running INTBACK for every value.

//? Nothing on the console.
