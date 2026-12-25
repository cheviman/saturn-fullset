<!--
	Name:         sound.md
	Description:  The behavior of SGL and SBL functions, module sound (#22)
	Version:      0.3.0
	Created:      28-11-2026
	Modified:     25-12-2026
	Author:       Sebastian Toyos
-->
# Sound

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `slInitSound`

`void slInitSound(uint8_t *, uint32_t, uint8_t *, uint32_t)`

Starts SGL's sound with the given driver and map (addresses and sizes in bytes). As SND_Init does, it copies the driver to the start of sound RAM and the map to 0x25A0A000, with 0200H written to the SCSP's 0x25B00400. Its order is different: the SMPC's SNDOFF and SNDON are the first two SMPC commands of the call. SaturnRingLib calls it after SND_Init and SND_ChgMap(0).

Measured (#251): native emulator, commit 31809f2a, Sega's SGL, and its driver (26610 bytes) and map (82 bytes). Between the marks on both sides of the call the native's events have SNDOFF, SNDON and then three of SGL's own INTBACK commands, and one write of the SCSP's registers. The call took 1,155,982 cycles. When it returned, 26302 of the driver's bytes were the same at the start of sound RAM, as they were thirty frames later, and all 82 bytes of the map were at 0x25A0A000.

//? Not measured: the bytes that differ from the driver's file, whether the copy is over before SNDON, what else is written to sound RAM and to the SCSP, and what it needs SND_Init for. Nothing on the console.

## `slPCMOff`

`bool slPCMOff(PCM *)`

Stops the PCM's sound: slPCMStat gives 0 right away. R0 isn't a truth value, although the header says bool: it was -16, 1, -13 and -13 in four calls with a sound playing on the channel, and 1 in the three with none. So only the stop is measured, not what it returns.

Measured (#251): native emulator, commit 31809f2a, Sega's SGL and its driver: the calls of [`records/pcm.txt`](records/pcm.txt), in slPCMOn's record, among them one with slPCMStat right after it and three frames later.

//? Not measured: what it returns, and the slots after it. Nothing on the console.

## `slPCMOn`

`int8_t slPCMOn(PCM *, void *, uint32_t)`

Starts a sound: `data`, `size` bytes of it, on the PCM's channel, with its mode (_Mono or _Stereo, and _PCM16Bit or _PCM8Bit), level, pan and pitch. It returns 0 for the first sound and 1 for the second one, which SGL plays from the two halves of PCM_Work. With no room left, or with a sound already on its channel, it returns -2. Two mono sounds fill PCM_Work when PCM_WkSize is 8000H. slPCMStat gives 1 at once.

With Sega's driver, a mono sound on channel 0 plays on SCSP slot 0 and one on channel 1 on slot 2. A stereo one on channel 0 plays on slots 0 and 1, panned to the sides (EF00 and FF00 at 16H): the first half of the data on slot 0, whose DIPAN 0FH is the right side alone by ST-077-R2's Table 4.28 (the left one attenuated to nothing), and the second half on slot 1, whose 1FH is the left side alone. So the data has the right side first and then the left, half of `size` each (#1004): with a tone of 5512 Hz in the first half and one of 2756 Hz in the second, the native's sound had the first on the right and the second on the left ([`records/snd_data.txt`](records/snd_data.txt)). The word at 10H is the pitch as it was given, and the word at 0 is 0827H for 16 bits and 0837H for 8 bits. The sound lasts at least 25 frames at 11025 Hz: sizes from 0 to 4096 bytes all ended at frame 25, and 8192 bytes of 16 bit samples at frame 47 or 48.

Measured (#251): native emulator, commit 31809f2a, Sega's SGL and its driver, started in SaturnRingLib's order: [`records/pcm.txt`](records/pcm.txt) has the calls, what they returned, the frame slPCMStat gave 0 and the SCSP slots that changed. Without a driver, round 1 and round 2's sweep had returned FFFFFFFE (-2) for every size.

While the sound plays, SGL copies it into sound RAM in every V-blank-in, with the SCU's level-2 DMA from the program's data. For one mono sound of 16 bits at 44100 Hz it copies the next 1536 bytes each frame (768 for 8 bits) into 16384 bytes of sound RAM, 7C000H to 7FFFFH with this PCM_Work, going round them; for 16 bits, each time it goes round it starts again 2 bytes back, with the last sample it had sent. In the V-blank-in where the data runs out, it first fills the rest of the frame's bytes from a buffer of its own, and then sends the sound's last piece as a transfer of its own. In that V-blank-in, inside its interrupt, it waits for the end interrupt of each of these two transfers, with every other SCU interrupt masked (IMS FFFFF1FF leaves the DMA ends).

On the console the program goes on (#399). A sound of 16384 bytes of 16 bits at 44100 Hz in mono, which stopped the native of 1129befd, played and the program went on after it, as it did after one of 16390 bytes. On the console a level-2 transfer into sound RAM ends long after the write that starts it (D2EN). Before the end interrupt the master, running from its cache, got through 45 instructions for 1 or 2 bytes, 53 to 62 for 4, 70 to 74 for 6, 77 to 85 for 8, 134 to 142 for 16 and 455 to 471 for 64. Each size ran three times from an aligned source and three times from one at 2 mod 16. The ranges cover both sources: with 1 or 2 bytes the second one gave 47 every time, and from 4 bytes up the count changed by a few from one run to the next. So the end interrupt comes when SGL is already in its wait ([`records/pcm_console.txt`](records/pcm_console.txt)).

On the native the program goes on too, since a level-2 transfer into sound RAM takes there a time fitted to the console's counts for 1 to 64 bytes (cheviman/saturn-chevoz#206). On commit 19f84898, 35 programs of one sound each go on after it: in mono at 44100 Hz, 4096 to 65536 bytes of 16 bits and 4096 to 19232 of 8 bits; in stereo, 8192 to 32768 bytes of 16 bits and 16384 of 8 bits; and at 11025 Hz (pitch 7000H), 16384 and 32768 bytes of 16 bits and 8192 and 19232 of 8 bits. A last piece of 1 or 2 bytes ends 47 to 49 master cycles after D2EN, one of 4 bytes 60 or 61, one of 6 bytes 75 and one of 8 bytes 87.

The native of 1129befd stopped 12 of those 35: every one with a last piece of 1 to 6 bytes, and no other. That was the native's error: the transfer ended 2 or 3 master cycles after D2EN, and its end interrupt was taken before SGL had gone two instructions past that write. From then on the master stayed in one place in SGL's wait, no other end interrupt came, and with the V-blank interrupts masked nothing else ran. Today's native with only that transfer's time taken out stops again on the five of the 12 that were run on it, and goes on with the seven others that were, as 1129befd did.

Measured (#399): native emulator, commit 1129befd, Sega's SGL and its driver: one program a sound, with its level-2 DMA registers after each frame and the chip events of the frames where the sound ends ([`records/pcm_end.txt`](records/pcm_end.txt)), and SaturnRingLib's sample, which played its three sounds whole, again and again, in 3600 frames. Measured again (#399), 21-12-2026: commit 19f84898, the same discs and one more for each size that had none, 1500 frames each, with two controls: the same 35 discs on 1129befd, and 12 of them on today's native without that time (the end of [`records/pcm_end.txt`](records/pcm_end.txt)). Measured on the console (#399), 06-12-2026: a Saturn with a SAROO, one disc that counts the master's instructions from D2EN to the end interrupt before SGL starts, with two controls (the end masked, and no start), then plays 16390 and 16384 bytes with SGL. The same disc ran on the native as its control ([`records/pcm_console.txt`](records/pcm_console.txt)).

//? Not measured: the sound that comes out but for the stereo one's sides, and those on the console (the native follows Table 4.28), the slots and the pitch at other rates, what the level and pan of slPCMOn itself change (level 127 and pan 0 here), and the effect fields. Nothing else on the console: the sizes besides 16384 and 16390, and the other modes and rates.

## `slPCMParmChange`

`bool slPCMParmChange(PCM *)`

Changes the level, pan and pitch of the PCM that is playing, as the structure has them when it is called. With Sega's driver, 3 frames later and with the sound on slot 0: level 60 and pan 10 give 6100 at 16H, level 127 and pan -10 give F100, and level 127 and pan 0 give E000. Pitch 6800H goes to 10H as it is. After the first change, the word at 0CH went from 0000 to 0070 and stayed so. R0 was an address after every call, and not a truth value, although the header says bool.

Measured (#251): native emulator, commit 31809f2a, Sega's SGL and its driver: 3 calls with a sound playing and one without, in [`records/pcm.txt`](records/pcm.txt), in slPCMOn's record.

//? Not measured: other levels and pans (so the rules from level and pan to the register), what the word at 0CH is for (TL, ST-077-R2) and the effect fields. Nothing on the console.

## `slPCMStat`

`bool slPCMStat(PCM *)`

Returns 1 while the PCM's sound is playing, from slPCMOn on, and 0 before it, after it ends and right after slPCMOff.

Measured (#251): native emulator, commit 31809f2a, Sega's SGL and its driver: the calls of [`records/pcm.txt`](records/pcm.txt), in slPCMOn's record. Round 1's three calls, with no driver and with structures that had never played, gave 1; why isn't known.

//? Not measured: how exactly its end follows the sound's (the frames are in slPCMOn's record). Nothing on the console.

## `SND_ChgEfct`

`SndRet SND_ChgEfct(SndEfctBnkNum)`

Changes the DSP's effect to the one with that number, which SND_MoveData put in sound RAM: command 83H with the number as it is (`SND_SetCdDaLev` has the commands). It returns 0, or 1 when there is no room, whether the effect is there or not.

The driver loads it 8 to 13 frames later (#1004). An effect is 540H bytes:

| bytes | what |
|---|---|
| 0 to 1FH | its name; any value does |
| 20H | RBL, the DSP ring buffer's length, in the low 2 bits: 4000H bytes shifted left by it |
| 21H | how many blocks of 0A00H bytes the effect wants after its ring buffer |
| 22H to 3FH | nothing seen: any value does |
| 40H to BFH | COEF, the SCSP's registers 700H to 77FH |
| C0H to FFH | MADRS, 780H to 7BFH |
| 100H to 13FH | 7C0H to 7FFH, which the SCSP doesn't have |
| 140H to 53FH | MPRO, 800H to BFFH |

COEF, MADRS and MPRO are written as they are. The ring buffer goes in the area map's area of kind 3, number 0, and that area has to have room for the buffer, the blocks byte 21H asks for and 40H more: (4000H << RBL) + 0A00H x blocks + 40H bytes. With RBL 0 and 0, 1 or 2 blocks one 2 bytes smaller doesn't do. If it isn't large enough, or if nothing was moved to that number, no register changes. The send levels of slots 0 to 15 (16H, EFSDL and EFPAN) and the CD's don't change, so the effect alone puts nothing in the output.

Measured (#1004): native emulator, chevoz cad81ca2, Sega's SND and driver, with an area map and effects of our own: [`records/snd_data.txt`](records/snd_data.txt): COEF's 64 words and MADRS's 32 read back right after a first effect and a second one, with the same number and with another, and with Sega's own effect the three equal the file's bytes; each of the header's 64 bytes at 1 alone, and at FFH but for 20H; up to 11 values of the byte at 20H with 13 sizes of the area (79 cases), and up to 20 of the one at 21H with 8 sizes: the rule for the size gives all of them. Measured (#251): the commands for 1 and 5 in [`records/snd.txt`](records/snd.txt).

//? Not measured: the size's exact edge with RBL 1 (it is between 8000H and 10000H) and 2 (between 10000H and 20000H), RBL 3, which never loaded with the largest area tried, 20000H, and RBL above 0 with blocks; RBL and RBP themselves (402H can't be read: RBL is what the area's size gives), what the driver puts in the blocks and in the 40H bytes, a number that isn't in the map, and how the driver is told to send an effect to the output. Nothing on the console.

## `SND_ChgMap`

`SndRet SND_ChgMap(SndAreaMap)`

Makes the area map whose number is given the one in use, and waits for the driver: with the 68000 stopped it doesn't return (4 seconds and more). With the driver running after SND_Init it returns 0.

Measured (#251): native emulator, commit 31809f2a, Sega's SND and its driver: SND_ChgMap(0) returned 0 in two programs, and in the one with the 68000 stopped ([`records/snd.txt`](records/snd.txt)) it hadn't returned when the run ended.

//? Not measured: the command and what the driver writes (it writes the map's areas to sound RAM, which are Sega's data, so they aren't given here), other numbers, and the SND_RET value when there is no such map. Nothing on the console.

## `SND_GetAnlHzVl`

`void SND_GetAnlHzVl(SndCdHzSrVl *)`

Writes the volume by bands: the structure's 12 bytes, high, mid and low, left and right of each. Left and right were the same in every run: one register feeds both. high is EFREG 9's, mid EFREG 10's and low EFREG 11's, by `SND_StartVlAnl`'s rule; what each one hears is the effect's doing.

With the effect SaturnRingLib loads (3BANDANA.EXB, Sega's), high has the low notes and low the high ones: sines of 40 to 250 Hz reach their largest value in high, 400 to 4000 Hz in mid (about as much in low at 4000), and 6300 to 18000 Hz in low. So the names look reversed. The largest value of a sine at 16000 in its own band is 10650 to 25011, a frame at a time, since each frame shows one sample.

Measured (#1004): in SND_StartVlAnl's record: 14 sines through the effect, with left and right the same in the 599 values, and the bands with fixed values in the three registers. With nothing playing the 12 bytes, 5A before the call, were 00 (#251).

//? Not measured: the effect's filters as such (their curve would be Sega's program). Nothing on the console.

## `SND_GetAnlTlVl`

`void SND_GetAnlTlVl(SndCdVlAnl *, SndCdVlAnl *)`

Writes the total volume of the CD's sound, left and then right (16 bits each, 0 to 7FFFH), through its two pointers: the running average of the samples' size that `SND_StartVlAnl` gives. It reads the driver's last values and doesn't wait.

Measured (#1004): in SND_StartVlAnl's record, on its private copy of the native: a constant 5000 on the left and -3000 on the right go to 1387H and 0BB7H, 32767 to 7FFEH and -32768 to 7FFFH; and with nothing playing both words, 5A5A before the call, were 0000 (#251).

//? As SND_StartVlAnl: on the native of cad81ca2 it is always 0, for the SCSP's register it can't read. Nothing on the console.

## `SND_Init`

`void SND_Init(SndIniDt *)`

Starts the sound driver. It stops the 68000 (the SMPC's SNDOFF, 07H), writes 0200H to the SCSP's 0x25B00400 (4 Mbit of sound RAM, ST-077-R2), copies the driver to the start of sound RAM and the area map to 0x25A0A000, and starts the 68000 again (SNDON, 06H).

Measured (#251): native emulator, commit 31809f2a, Sega's SND and its driver (26610 bytes) and map (82 bytes). Between the marks on both sides of the call the native's events have SNDOFF first and SNDON last, with two of SGL's own INTBACK commands in between, and one write of the SCSP's registers. The call took 661,461 cycles. When it returned, 26581 of the driver's bytes were the same at the start of sound RAM, as were 26580 thirty frames later, and all 82 bytes of the map were at 0x25A0A000.

//? Not measured: which of the driver's 29 bytes that differ the function writes and which ones the driver changes, what else is written to sound RAM, and drivers or maps of other sizes. Nothing on the console.

## `SND_MoveData`

`void SND_MoveData(uint16_t *, uint32_t, uint16_t, uint16_t)`

Copies `size` bytes from work RAM to the area of sound RAM that the area map in use has for that kind and number (the third argument and the fourth), and returns with them there. It copies all of them, also when they are more than the area's size (700H bytes in one of 600H), and nothing for a size of 0. A kind and number that aren't in the map copy nothing, and it returns. It doesn't change the map.

**The area map** (#1004), the file SND_Init takes, is 8 bytes for each area and FFFFH at the end:

| byte | what |
|---|---|
| 0 | the kind in the upper 4 bits and the number in the lower 4 |
| 1 to 3 | the area's address in sound RAM |
| 4 | 0 here |
| 5 to 7 | its size in bytes |

Kind 2 is the DSP programs (SND_KD_DSP_PRG) and 3 the DSP's ring buffer (`SND_ChgEfct`). 0 and 1 are only numbers here.

Measured (#1004): native emulator, chevoz cad81ca2, Sega's SND and driver, with a map of our own of five areas, one or two of each kind: [`records/snd_data.txt`](records/snd_data.txt): 256 random bytes to each, looked for in all of sound RAM and found at the map's address, and the other cases in a program each. With Sega's map (#251) 128 bytes of the probe's own for kind SND_KD_DSP_PRG and number 1 were at 0x25A16800, that map's address for it.

//? Not measured: what kinds 0 and 1 hold (only the place was measured), byte 4 at anything but 0, and a file with several maps, which SND_ChgMap's number suggests. Nothing on the console.

## `SND_SetCdDaLev`

`SndRet SND_SetCdDaLev(SndLev, SndLev)`

Sets the level of the CD's sound, left and then right, from 0 to 7. It puts a command for the sound driver in sound RAM and returns 0, without waiting for the driver.

**The commands.** They are 8 entries of 16 bytes from 0x25A00700 on, and SND's functions here use the first seven. An entry's first byte is the command, its second is 0, and its parameters follow. The function takes the first of the seven whose first byte is 0, whatever the rest of it holds, and writes only its first longword. With the seven taken it returns 1 and writes nothing. The driver takes the command and clears its first byte, and the parameters stay. The longword of each function measured here:

| function | longword |
|---|---|
| SND_SetCdDaLev(left, right) | 80 00, left x 20H, right x 20H |
| SND_SetCdDaPan(left, right) | 81 00, left, right |
| SND_ChgEfct(bank) | 83 00, bank, 00 |
| SND_StartVlAnl() | 0A 00 00 00 |
| SND_StopVlAnl() | 0B 00 00 00 |

With Sega's driver the level goes to EFSDL, bits 7 to 5 of the word at 16H of the SCSP's slots 16 (left) and 17 (right), which is how loud each of the CD's two channels is (ST-077-R2). (1, 2) gives 0020 and 0040, and (7, 7) gives 00E0 and 00E0.

Measured (#251): native emulator, commit 31809f2a, Sega's SND (LIBSND.A) and its driver, started with SND_Init: [`records/snd.txt`](records/snd.txt). The commands were read with the 68000 stopped (the SMPC's SNDOFF) so they stayed where they were written, with all 512 KB of sound RAM compared before and after each call and put back after it. The control, 5 frames with nothing called, changes nothing. Ten SND_SetCdDaLev in a row, not put back in between, returned 0 seven times and then 1, with one entry for each of the seven. With the first byte of the first entry at 0 it was taken, over 1234 or 0001 in its other bytes, and with it at 01 the second one was. With every entry but the fifth taken, the fifth was used, and the longword at 4 of the first one wasn't changed. The registers were read 10 frames after each call with the 68000 running. Then the entry held 8000E0A0 right after SND_SetCdDaLev(7, 5) and 0000E0A0 ten frames later, and the next command used it again.

//? Not measured: levels above 7, what the eighth entry is for, and the commands' place with another area map or driver. Nothing on the console.

## `SND_SetCdDaPan`

`SndRet SND_SetCdDaPan(SndPan, SndPan)`

Sets the pan of the CD's sound, left and then right: command 81H with the two values as they are (`SND_SetCdDaLev` has the commands). It returns 0, or 1 when there is no room. With Sega's driver each value goes to EFPAN, the low 5 bits of the same word as the level (slot 16 for left and slot 17 for right): with the levels at 7, (15, 31) gives 00EF and 00FF, and (16, 8) gives 00F0 and 00E8.

Measured (#251): three commands and four register values in [`records/snd.txt`](records/snd.txt), in SND_SetCdDaLev's record.

//? Not measured: values above 31. Nothing on the console.

## `SND_StartVlAnl`

`SndRet SND_StartVlAnl(void)`

Starts the driver's analysis of the CD's sound: command 0AH without parameters (`SND_SetCdDaLev` has the commands). It returns 0, or 1 when there is no room.

From then on the driver updates five values, the total's left and right and one for each band (#1004), about 62.6 times a second: one update in each frame, and two in one frame of every 21 or so. Each update reads one sample and gives

    value = (value + |sample|) >> 1

in 16 bits, |sample| being 0 to 8000H, and the values start at 0. So a constant level is reached from below, half of what is left at each update, up to 7FFFH, 12 updates later it is within 8 of it, and in silence the value halves each time and gets to 0 in 15 at most. A sound that isn't constant gives a value that jumps from one frame to the next, since only one sample in some 700 is looked at.

- The total (`SND_GetAnlTlVl`): the samples are the CD's own, as they come in, left and right. The level and pan of SND_SetCdDaLev and SND_SetCdDaPan don't change it: at level 0 it gives the same.
- The bands (`SND_GetAnlHzVl`): the samples are three outputs of the DSP, EFREG 9, 10 and 11 (0ED2H, 0ED4H and 0ED6H), so they are 0 without an effect that writes them (`SND_ChgEfct`).

SaturnRingLib calls SND_ChgEfct(1) before it only for the bands.

Measured (#1004): native emulator, chevoz cad81ca2, Sega's SGL, SND and driver, with CD tracks of our own: [`records/snd_analysis.txt`](records/snd_analysis.txt). The rule gives the 162 changes of the total over eight constant levels, 156 with one update since the frame before and 6 with two, 21 or 22 frames apart; as max(|sample|, value / 2) it misses 80, and as |sample| + value / 2, 81. The driver reads the CD's samples from the SCSP's EXTS words (0EE0H and 0EE2H), which ST-077-R2 (5.2) says can't be accessed: the native gives 0 there, so on it the total is always 0, and the total was measured on a private copy of the native where those words read the CD's sample of the moment. The bands were measured on both: with fixed values read in the three EFREG words each goes to its band by the same rule. Its command is in [`records/snd.txt`](records/snd.txt), in SND_SetCdDaLev's record.

//? Not measured: whether EXTS reads the sample on the console, which is what the total depends on (if it reads 0 there as well, the total is always 0), and the update's exact period. Nothing on the console.

## `SND_StopVlAnl`

`SndRet SND_StopVlAnl(void)`

Stops the analysis: command 0BH without parameters (`SND_SetCdDaLev` has the commands). It returns 0, or 1 when there is no room. The values stay as the last update left them: with the total at 00FE and 00FF it read the same for the 219 frames after it, with other levels playing (#1004).

Measured (#251): its command in [`records/snd.txt`](records/snd.txt), in SND_SetCdDaLev's record. It also returned 0 with the 68000 running. Measured (#1004): in [`records/snd_analysis.txt`](records/snd_analysis.txt), on SND_StartVlAnl's private copy of the native.

