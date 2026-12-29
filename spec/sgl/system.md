<!--
	Name:         system.md
	Description:  The behavior of SGL and SBL functions, module system (#22)
	Version:      0.4.4
	Created:      28-11-2026
	Modified:     29-12-2026
	Author:       Sebastian Toyos
-->
# System: start, frames, interrupts, the slave, DMA

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## The state slInitSystem and the frames leave (#255)

Every record in this file and the others is a difference against the same program with the call switched off. That program is: slInitSystem(TV_320x224, NULL, 1), 8 frames (slSynch), then slSynch in a loop, with the dump at frame 1200 (the program starts near frame 690). This part gives that program's own state, so the records can be read as absolute values. It was measured, as the records were, on the native emulator, with Sega's SGL 3.02j linked, booted by the BIOS 1.01a (U).

The runs (all of them the control program, nothing called):

| run | slInitSystem's arguments | why |
|---|---|---|
| m224 | TV_320x224, NULL, 1 | the records' own control: every record in spec/ is a difference against it |
| m240tex | TV_320x240, a table of 100 zeroed TEXTUREs, 1 | what every SaturnRingLib sample passes (its default NTSC resolution, its texture table, SRL_FRAMERATE 1) |
| m256 | TV_320x256, the same table, 1 | SaturnRingLib's PAL default |
| m704 | TV_704x480, the same table, 1 | SaturnRingLib's SRL_HIGH_RES default |
| pre224 | (stops before slInitSystem) | what the BIOS leaves when the program starts |
| init224, init240tex | (stop right after slInitSystem, no frame) | what slInitSystem writes by itself |
| f2, f3, fm1, fm2 | TV_320x240, the table, and 2, 3, -1, -2 | the third argument |

Controls: two runs of the records' control binary gave dumps equal to the byte. The runs that trace (m224 and the rest) read the SCU's version register as marks around slInitSystem and slSynch, which makes the program 0x20 bytes longer; against the plain control their dumps differ only in VDP1 VRAM at 0x65, 0x69, 0x7d (see VDP1 VRAM below: words past the END command that follow the program's own addresses).

pre224's program never reached main: GCC dropped slInitSystem after an endless loop, and the program ended at address 0 (found on 30-11-2026, #16). It was run again with the same IP and to the same frame, stopped in main by a loop GCC keeps, its SCI text showing it got there. VDP1 VRAM, VDP2 VRAM, VDP2's registers, color RAM and sound RAM came out byte for byte the same as pre224's, so every value below that comes from pre224 stands.

### VDP2 registers

Every register at frame 1200 in m224 (ST-058-R2 16.1 names; HCNT, VCNT and TVSTAT are counters and status, read at the dump's moment). A register marked * holds the same value before slInitSystem (pre224): slInitSystem may have left it or written the same value.

- TVMD 8100, EXTEN 0000*, TVSTAT 02F0, VRSIZE 0000*, HCNT 0000*, VCNT 0000*, RAMCTL 1327, CYCA0L FEEE
- CYCA0U EEEE, CYCA1L FEEE, CYCA1U EEEE, CYCB0L FEEE, CYCB0U EEEE, CYCB1L 0441, CYCB1U 55FE, BGON 0013
- MZCTL 0000*, SFSEL 0000*, SFCODE 0000*, CHCTLA 1010, CHCTLB 1000, BMPNA 0000*, BMPNB 0000*, PNCN0 800C
- PNCN1 C00C, PNCN2 C000, PNCN3 C000, PNCR C000, PLSZ 0000*, MPOFN 0000*, MPOFR 0000*, MPABN0 3B3B
- MPCDN0 3B3B, MPABN1 3D3C, MPCDN1 3F3E, MPABN2 0000*, MPCDN2 0000*, MPABN3 0000*, MPCDN3 0000*, MPABRA 2020
- MPCDRA 2020, MPEFRA 2020, MPGHRA 2020, MPIJRA 2020, MPKLRA 2020, MPMNRA 2020, MPOPRA 2020, MPABRB 2828
- MPCDRB 2828, MPEFRB 2828, MPGHRB 2838, MPIJRB 2828, MPKLRB 2828, MPMNRB 2828, MPOPRB 2828, SCXIN0 0000*
- SCXDN0 0000*, SCYIN0 0000*, SCYDN0 0000*, ZMXIN0 0001*, ZMXDN0 0000*, ZMYIN0 0001*, ZMYDN0 0000*, SCXIN1 0000*
- SCXDN1 0000*, SCYIN1 0000*, SCYDN1 0000*, ZMXIN1 0001*, ZMXDN1 0000*, ZMYIN1 0001*, ZMYDN1 0000*, SCXN2 0000*
- SCYN2 0000*, SCXN3 0000*, SCYN3 0000*, ZMCTL 0000*, SCRCTL 0000*, VCSTAU 0000*, VCSTAL 0000*, LSTA0U 0000*
- LSTA0L 0000*, LSTA1U 0000*, LSTA1L 0000*, LCTAU 0000*, LCTAL 0000*, BKTAU 0001, BKTAL FFFF, RPMD 0000*
- RPRCTL 0000*, KTCTL 0000*, KTAOF 0000*, OVPNRA 0000*, OVPNRB 0000*, RPTAU 0001, RPTAL FF80, WPSX0 0000*
- WPSY0 0000*, WPEX0 027E, WPEY0 01BE, WPSX1 0000*, WPSY1 0000*, WPEX1 027E, WPEY1 01BE, WCTLA 0000*
- WCTLB 0000*, WCTLC 0000*, WCTLD 0000*, LWTA0U 0000*, LWTA0L 0000*, LWTA1U 0000*, LWTA1L 0000*, SPCTL 0023
- SDCTL 0000*, CRAOFA 0000*, CRAOFB 0000*, LNCLEN 0000*, SFPRMD 0000*, CCCTL 0000*, SFCCMD 0000*, PRISA 0506
- PRISB 0505, PRISC 0505, PRISD 0505, PRINA 0307, PRINB 0102, PRIR 0004, CCRSA 0000*, CCRSB 0000*
- CCRSC 0000*, CCRSD 0000*, CCRNA 0000*, CCRNB 0000*, CCRR 0000*, CCRLB 0000*, CLOFEN 0000, CLOFSL 0000*
- COAR 0000, COAG 0000, COAB 0000, COBR 0000*, COBG 0000*, COBB 0000*

Right after slInitSystem, before any frame (init224), the registers are the same except: none.

With slInitSystem(TV_320x240, a table of 100 zeroed TEXTUREs, 1) (m240tex), the registers that differ from m224: TVMD 8110.
With slInitSystem(TV_320x256, the same table, 1) (m256), the registers that differ from m224: TVMD 8120.
With slInitSystem(TV_704x480, the same table, 1) (m704), the registers that differ from m224: TVMD 81D3, SPCTL 000C.

The texture table changes no register and no byte of any dump: slInitSystem(TV_320x240, NULL, 1) (m240) and the same with the table (m240tex) gave dumps equal to the byte. What it changes is the sprites drawn with a texture number: see "The texture table" below.

### VDP1 VRAM

The command tables SGL leaves at the start of VDP1 VRAM (0x25C00000, 32 bytes each, ST-013-R3 chapter 6), m224:

- table 0 (0x25C00000): system clipping: CMDCTRL 1009, CMDLINK 0004, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0000, CMDSIZE 0000, CMDXA 0000, CMDYA 0000, CMDXB 0000, CMDYB 0000, CMDXC 013F, CMDYC 00DF, CMDXD 0000, CMDYD 0000, CMDGRDA 0000
- table 1 (0x25C00020): user clipping: CMDCTRL 1008, CMDLINK 0008, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0000, CMDSIZE 0000, CMDXA 0000, CMDYA 0000, CMDXB 0000, CMDYB 0000, CMDXC 013F, CMDYC 00DF, CMDXD 0000, CMDYD 0000, CMDGRDA 0000
- table 2 (0x25C00040): local coordinates: CMDCTRL 100A, CMDLINK 000C, CMDPMOD 0000, CMDCOLR 0000, CMDSRCA 0000, CMDSIZE 0000, CMDXA 00A0, CMDYA 0070, CMDXB 0000, CMDYB 0000, CMDXC 0000, CMDYC 0000, CMDXD 0000, CMDYD 0000, CMDGRDA 0000
- table 3 (0x25C00060): END: CMDCTRL 8000. The 14 words after it (0x62-0x7D) are no command's parameters: they are seven longwords, addresses of the program's own link, under "Which of those words SGL writes" below

Past the END command (table 3) the VDP1 reads nothing (ST-013-R3, END). Its other words are not constant: between the plain control and the traced run (0x20 bytes longer) the words at +64, +68, +7C each grew by 0x20, the low halves of work RAM addresses (0600xxxx), so they follow the program's own layout. With the frame count -1 (fm1) the frames put a command of SGL's own in table 3 and END in table 4 ("Frames with a negative frame count (#505)" below).

Which of those words SGL writes (#350, 30-11-2026), the same in the four resolutions (TV_320x224, 320x240, 320x256 and 704x480):

- slInitSystem writes these, and no other word from 0x25C00000 to 0x25C003FF:
  - table 0: CMDCTRL, CMDLINK, CMDXC, CMDYC (0x00-0x03, 0x14-0x17);
  - table 1: CMDCTRL, CMDLINK, CMDXA, CMDYA, CMDXC, CMDYC (0x20-0x23, 0x2C-0x2F, 0x34-0x37);
  - table 2: CMDCTRL, CMDLINK, CMDXA, CMDYA (0x40-0x43, 0x4C-0x4F);
  - table 3: its 15 words, CMDCTRL to CMDGRDA (0x60-0x7D).
- The frames write the same words of tables 1, 2 and 3 again, and none of table 0. With the frame count -1 (fm1, TV_320x224) slInitSystem writes the same words as above, and the frames also write 0x80-0x9D, the first 15 words of a fifth table (table 4: "Frames with a negative frame count (#505)" below).
- Every other word keeps what was there before slInitSystem, the 16th of each table (+1E) included: the 0000 the list above gives for such a word is what the BIOS had left, not a value of SGL's. In table 2 they include the 17 bytes that follow the IP ("SaturnRingLib's IP.BIN and Janus's IP").
- The written words of tables 0, 1 and 2 have the values given above for each resolution. In table 3, CMDCTRL is 8000 and the rest, past END, are seven longwords. The ones at 0x62 and 0x66 are the addresses of the program's `SortList` and `Zbuffer` variables (the variables', not their buffers'). The other five (0x6A-0x7D, 20 bytes) are addresses of SGL's own link, and this file doesn't give them (Sebas, 01-12-2026, #412): the four at 0x6A, 0x6E, 0x72 and 0x76 held the same values in every run, also with `MasterStack` somewhere else, and the one at 0x7A is an address inside SLPROG, where SGL's own code is linked, with bit 31 set, its low half changing from one link to another. None has a value a program without SGL's code could work out, the VDP1 reads none of them (they are past END), and a verdict doesn't compare them ([`README.md`](../README.md), "Asking for a verdict"). The 30 bytes of table 3 are also in each program's own image, exactly once and inside SLPROG: what SGL leaves there is a copy of 30 bytes of its own section, the END word and what the link put after it.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U), Janus's IP, to frame 1200; case m16_where. Each word from 0x25C00000 to 0x25C003FF is filled with 5A5A in one run and C3C3 in another, before slInitSystem (read right after it, and after the frames) or right after it (read after the frames: what the frames alone write). A word is written when both runs leave the same value, and kept when each holds its pattern; none was neither. Controls: the program stopped in main right after the fill, its SCI text showing it got there, keeps the 512 words, in each resolution with the fill before slInitSystem and in TV_320x224 with the fill after it. `SortList` and `Zbuffer`: the two longwords equal the symbols' addresses in the 16 runs filled before slInitSystem (four resolutions, two patterns, with and without frames) and in one of fm1's right after slInitSystem. They also follow the two variables when the work area puts them 68 bytes apart and in the other order. `MasterStack` (01-12-2026, #412, the same case, native build and frame count, TV_320x224): with it at 060FFB00 and at 060FE000 instead of 060FFC00 the stack pointer in main moved with it (060FFAE8 and 060FDFE8 against 060FFBE8) and table 3's 30 bytes stayed the same, so no longword there follows it; the control, the same program without the line that prints the stack pointer, gave the bytes of 30-11-2026 again. The copy: in 24 programs (these and the runs above) table 3's 30 bytes are in the image the disc holds exactly once, inside SLPROG; the 30 bytes of table 2, which SGL builds from the screen's size, are in none of 8 (the control).

**Frames with a negative frame count (#505, 07-12-2026).** With slInitSystem's third argument -1 (fm1) or -2, in TV_320x224, TV_320x240 and TV_320x256, every frame's list starts with a command of SGL's own in table 3, and the frame's commands go one table later: from table 4 on, in the order of "The list of a frame" (sprite.md), with END in the table after the last. So table 4's first 15 words are those of the frame's first command, and with nothing drawn they are what table 3 holds with the frame count 1: END and the seven longwords above, the same 30 bytes. slInitSystem itself leaves table 3 as with 1 (END and the longwords); the command comes with the first frame, and every frame has it. Tables 0 to 2 are as with 1. Table 3's command, word by word (ST-013-R3):

- CMDCTRL 0501: a scaled sprite (command 1, 7.5) with its zoom point (bits 11 to 8) at 5H, the character's upper left (6.1, Figure 6.1), read direction 0 and jump 0, so the VDP1 goes on to table 4.
- CMDLINK 0000.
- CMDPMOD 0040: only SPD (bit 6) set, transparent pixels drawn (6.3); color mode 0 (16 colors, color bank), color calculation 0 (replace), no clipping bit.
- CMDCOLR 0000: color bank 0.
- CMDSRCA FFE0: the character at 0x7FF00 (FFE0 times 8), where slInitSystem leaves the first group of its 32 greys, 4 words of 0000 ("Beyond the tables", below).
- CMDSIZE 0101: 8 dots across and 1 line.
- CMDXA and CMDYA: the zoom point at minus table 2's local coordinates, the screen's top left: FF60 and FF90 with TV_320x224's 160 and 112, FF60 and FF88 in TV_320x240, FF60 and FF80 in TV_320x256, and FF9C and FFB0 in each after slWindow(40, 30, 279, 193, 0x7FFF, 100, 80) moved them to 100 and 80.
- CMDXB and CMDYB: the display width, table 0's CMDXC and CMDYC: 013F and 00DF in TV_320x224, 013F and 00EF in TV_320x240, 013F and 00FF in TV_320x256, the same after the slWindow.
- CMDXC to CMDGRDA (0x74-0x7D, 10 bytes): the VDP1 doesn't read them for this command (with a zoom point it ignores +14H to +1AH, 7.5, and CMDGRDA serves only the Gouraud modes of color calculation, 6.3). They held the same 10 bytes in every run, and those 10 bytes are in each program's image exactly once, inside SLPROG: a copy of SGL's own section, which this file doesn't give, like table 3's longwords (above); a verdict doesn't compare them.
- The 16th word (+1E) isn't written: it keeps what was there.

So such a frame clears the frame buffer with a draw: a character of 8 by 1 dots of color 0, which SPD draws instead of leaving out, stretched over the whole screen before the frame's own commands. With TV_704x480 and -1 there is no such command: its frames' tables are those of the frame count 1, the frame's commands from table 3 on.

Measured (#505): native emulator, commit 5ad1d480 (chevoz_headless.exe of r10-base), Sega's SGL 3.02j linked, SaturnRingLib's IP, to frame 1500; case c505 (spec side). VDP1 VRAM's first 0x400 bytes and its last 0x100 are filled with 5A5A in one run and C3C3 in another before slInitSystem; tables 3 and 4 are read right after slInitSystem, and then in 16 frames, each read after its slSynch, the frames drawing 0, 1, 3, 0, 2, 5, 1, 0, 0, 2, 1, 4, 0, 3, 0 and 1 slSetSprite commands (z 200, each its own color), with slWindow(40, 30, 279, 193, 0x7FFF, 100, 80) at the head of the ninth. The rule above, as a model, gives tables 3 to END of all 224 frames: the 128 with the command (TV_320x224 with -1 and both fills, with -2, and with -1 and SpriteBuf filled with a pattern before each frame's calls; TV_320x240 and TV_320x256 with -1 and both fills), and the 96 without it (the frame count 1 in the four resolutions, and TV_704x480 with -1 and both fills). Its broken copies miss: without the command 0 of the 128, with slInitSystem's local coordinates for CMDXA and CMDYA 32, and with the width and height one more 0. SpriteBuf's pattern shows in none of the command's words.

//? Not measured: what table 3's longwords are for, frame counts below -2, and why TV_704x480 has no such command.

- m240tex: table 0: CMDYC 00DF to 00EF; table 1: CMDYC 00DF to 00EF; table 2: CMDYA 0070 to 0078.
- m256: table 0: CMDYC 00DF to 00FF; table 1: CMDYC 00DF to 00FF; table 2: CMDYA 0070 to 0080.
- m704: table 0: CMDXC 013F to 02BF, CMDYC 00DF to 01DF; table 1: CMDXC 013F to 02BF, CMDYC 00DF to 01DF; table 2: CMDXA 00A0 to 0160, CMDYA 0070 to 00F0.

Beyond the tables, slInitSystem (pre224 to init224) changed VDP1 VRAM only at 0x25C7FF08-0x25C7FFFF (248 bytes). The 256 bytes at 0x25C7FF00 are 32 groups of 4 words, group k holding k times 0421 (k = 0 to 31, so 0000 to 7FFF: the 32 greys of RGB 5:5:5); the script checked every word. The first group's 8 bytes are written too: with the 256 bytes filled with 5A5A or C3C3 before slInitSystem, all 256 held the groups right after it, in TV_320x224, 320x240, 320x256 and 704x480, with the frame count 1, -1 and -2, and the frames didn't change them (case c505, #505).
Everything else in VDP1 VRAM is what the BIOS left (pre224): 283873 non-zero bytes, SHA-256 of the whole 512 KB e2aa591926956a45... before, 3512b39269059c32... in m224. On the native m704 keeps the same outside its tables, across the clock change ("TV_704x480: the clock change" below). //? Whether the frame buffer areas the BIOS drew matter to a program is not measured: SGL never erases VRAM outside its tables.

### VDP2 VRAM

After slInitSystem (init224) VDP2 VRAM is zero everywhere except the regions below. Of the 37386 non-zero bytes the BIOS had left (pre224), 36129 are zero now; 0 non-zero bytes outside the regions are left from the BIOS, and 0 bytes inside them happen to hold the value the BIOS had there.

- 0x25E00040-0x25E025FF, 9664 bytes, 3048 non-zero, SHA-256 756bdfa82f2df460...
- 0x25E3FF00-0x25E3FFDF, 224 bytes, 32 non-zero: +00 00B0000000C800000000000000000000; +10 00010000000100000000000000010000; +20 00000000000000000000000000010000; +30 00000000010001000100000001000100; +40 01000000000000000000000000010000; +50 00010000C08000000000000000000000; +80 00B0000000C800000000000000000000; +90 00010000000100000000000000010000; +A0 00000000000000000000000000010000; +B0 00000000010001000100000001000100; +C0 01000000000000000000000000010000; +D0 00010000C08000000000000000000000
- 0x25E60040-0x25E625FF, 9664 bytes, 3048 non-zero: the same bytes as the region at 0x25E00040
- 0x25E63F50-0x25E63FBF, 112 bytes, 23 non-zero: +00 00000001000001010000010000010000; +10 00000100000001010000010000000000; +20 00000001000101010000000000000000; +40 01010001000000000000000001000000; +50 01000000010000000001000001000000; +60 01000001000000000000000000000000

//? The 19552 bytes of the regions given by hash are SGL's own data (they look like 8 by 8 character cells); the spec gives where they are, their size and a hash, not the bytes, which are SGL's and stay on the spec side. What they are for (slPrint's font is the likely one), and whether the bytes the BIOS left matter to a program, are not measured.

The frames after it (init224 to m224) change VDP2 VRAM nowhere.
- m240tex: 0x25E3FF05: C8 to C4, 0x25E3FF85: C8 to C4.
- m256: 0x25E3FF05: C8 to C0, 0x25E3FF85: C8 to C0.
- m704: 0x25E3FF01: B0000000C8 to 5000000088, 0x25E3FF81: B0000000C8 to 5000000088.

### Color RAM

slInitSystem wrote color RAM only at 0x25F00002, 30 bytes, the 15 words after the first one: FFFF; a grey, bit 15 and 13 in each of blue (bits 14 to 10), green (bits 9 to 5) and red (bits 4 to 0); 12 blues, bit 15 and blue 9, 11, 13 and so on up to 31, green and red 0; FFFF. What those words held before the call is what the boot left, and isn't SGL's; the rest (2324 non-zero bytes in all) is the BIOS's, SHA-256 of the 4 KB 3c7555f446b2af5c... in m224. The frames change nothing; the other resolutions leave the same (m704 on the native, across its clock change: "TV_704x480: the clock change" below).

### What slInitSystem writes to the chips' registers

From the --events trace of m224, between the marks around the call (1832253 master cycles; 5 V-blank-ins pass inside it). By chip, in order:

- VDP1: VDP1 TVMR 0000, VDP1 FBCR 0000, VDP1 PTMR 0002, VDP1 EWDR 0000, VDP1 EWLR 0000, VDP1 EWRR 58FF, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000
- SCU: SCU IMS FFFFF17C, SCU IST FFFFF17C, SCU IMS FFFFF9FF, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C
- SMPC: SMPC DDR1 00, SMPC DDR2 00, SMPC IOSEL 00, SMPC IOSEL 00, SMPC EXLE 00, SMPC EXLE 00, SMPC SF 01, SMPC COMREG 19, SMPC SF 01, SMPC COMREG 03, SMPC SF 01, SMPC COMREG 02, SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 01, SMPC COMREG 10, SMPC IREG0 80, SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 00, SMPC COMREG 10, SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 00, SMPC COMREG 10
- MINIT: MINIT 6508, MINIT FFFF, MINIT 650C, MINIT 6500, MINIT 6504, MINIT 6500, MINIT 6504, MINIT 6500, MINIT 6504, MINIT 6500
- VDP2: 720 writes; the values they leave are the init224 registers above.
- interrupts taken during the call: V-blank-in 5, V-blank-out 5, level-0 DMA end 1, H-blank-in 6, sprite draw end 4, level-1 DMA end 4, system manager 4

SMPC commands slInitSystem sends (ST-169-R1 Table 2.2 names; the IREGs written before each): RESENAB; SSHOFF; SSHON; INTBACK (IREG0 01, IREG1 08, IREG2 F0); INTBACK (IREG0 00, IREG1 08, IREG2 F0); INTBACK (IREG0 00, IREG1 08, IREG2 F0).

### TV_704x480: the clock change (#435)

With TV_704x480 (m704) slInitSystem changes the system clock to the 352 mode's first, before its own code writes any chip register, and the command comes from the boot ROM's code, not from SGL's: SGL has the boot ROM's routine do it. The writes to the SMPC's COMREG inside the call, in order, with the code each comes from (told by the region the program counter was in, never by reading code) and the master cycles from the call's start:

- the boot ROM's code: RESDISA (at 197); then the SCU's AIACK and AREF written with 0, and CKCHG352 (at 14290);
- 2,687,580 master cycles later, the boot ROM's code again: 00, MSHON in Table 2.2 (at 2701870). Then it writes the SCU's RSEL with 1, reads TVSTAT twice, writes TVMD 0001, and sets the SCU's registers: the three DMA levels' read and write addresses, counts, add values and enables to 0 and their modes to 7, DSTP 0, PPAF 0, ASR0 and ASR1 1FF01FF0, AREF 1F, AIACK 1, T0C 3FF, T1S 1FF, T1MD 0;
- code the BIOS keeps in low work RAM (below the program's 0x06004000): IMS FFFFFFFF, IST FFFFFFFF, then RESENAB (at 2715469);
- then SGL's own code, from the SMPC's port registers on: its writes to the SMPC, the SCU and VDP2 are m224's (the list above), the same registers in the same order with the same values, except the values TVMD and SPCTL take (m704's, under "VDP2 registers") and the word it writes at TVSTAT's address, a read-only status register: 0258 in m224, 0000 in m704. Its SMPC commands are m224's: RESENAB, SSHOFF, SSHON and the three INTBACKs. VDP1 gets TVMR 0001, FBCR 0000, PTMR 0002, EWDR 0000, EWLR 0000, EWRR 58FF, then FBCR 0008 and 000C in turn, one in each field, where m224 has TVMR 0000 and FBCR 0000.

The call lasts 6,213,083 master cycles, with 8 V-blank-ins inside it (m224 on the same native: 1,540,499 and 4).

- **The slave.** ST-169-R1 (CKCHG352, p.30) says the clock change leaves the slave SH-2 off. The SSHOFF and SSHON SGL sends after it are the ones it sends in m224, so it starts the slave again as it does in the 320 modes.
- **The NMI vector.** The master SH-2's vector table (VBR 06000000, its 128 longwords) read before slInitSystem, right after it and after the 8 frames does not change in m704, the NMI's vector (11) included: the same as in m224 ("The exception vectors" below). //? What the routine does with the NMI during the change is not measured: ST-169-R1 has the master wait for the command's end (p.13 and p.30), and the trace holds chip registers and the SCU's interrupts, not work RAM or the NMI.
- **The field and the sound.** From the change on, a field lasts 478,660 master cycles (449,204 before it, and in m224). The native's audio, a WAV at 44,100 Hz, holds 221,140 samples over the 300 fields from frame 1200 to 1500 in m704 and 221,141 in m224: 737.13 samples a field in both. On the console a field of m704 has 735.72 (220,715 samples in 300 fields, and 221,135 in m224; US Model 2, `sdk/tests/sgl_field`, 23-12-2026, #269): the interlaced field is 262.5 lines there, and the native gives it 263 (cheviman/saturn-chevoz#334). At frame 1200, m704's audio holds 792 samples fewer than m224's.
- **The first VDP2 write (#514's verdict, 08-12-2026).** SGL's first write to a VDP2 register in the call is TVMD with the call's mode and DISP (bit 15) at 0: 01D3 in m704, 18,818 master cycles after MSHON, before the call's next V-blank-in; 0100 in m224, 4,416 after the call's start, before its first V-blank-in. DISP comes on after a V-blank-in (81D3, 8100), and later fields write the same value again. On the native the first field after the change already lasts 478,660 master cycles. (m704 and m224 linked with SGL, native at 165f7f9b, --events from frame 600 to 800; m224 twice, the same cycles; m704 again with the call 53,863 master cycles later: 01D3 at 19,475 after MSHON, the first field 478,659.)
- **What the change leaves.** At frame 1200 m704's dumps differ from m224's (same native) in 9 bytes of VDP1 VRAM (the table words under "VDP1 VRAM"), 4 of VDP2 VRAM (under "VDP2 VRAM"), and TVMD and SPCTL; color RAM and sound RAM are equal. The SCSP's registers differ in 196 bytes (m704 leaves 4 non-zero), and the SCU DSP's program RAM is zero in m704 where m224 keeps 256 non-zero bytes the BIOS left: the native sets the chips to their power-on values at the clock change (#279). m704's VDP1 VRAM, VDP2 VRAM and color RAM are byte for byte the ones measured on 28-11-2026, before #279: the native's reset clears no memory, so outside its tables m704 keeps the BIOS's bytes there as m224 does. //? ST-169-R1 (CKCHG352, p.30) says VRAM is not retained after the change: what the console leaves in VDP1 VRAM, VDP2 VRAM and color RAM after it is not measured (#439), so a program can't count on the BIOS's bytes there with TV_704x480.

Measured (#435, 05-12-2026): native emulator of the SDK round 9 (1129befd, with #279), Sega's SGL 3.02j linked, BIOS 1.01a (U), SaturnRingLib's IP.BIN as in the runs above; m224 and m704 to frame 1200, the --events trace from frame 600; the audio of the same discs to frames 1200 and 1500, with the trace of 1200 to 1500; case m16_where (M16_VEC) with TV_704x480, and its control (vector 127 changed between the first two reads, reported as the only change). Controls: m704 run twice gave the same trace and dumps; m224's VDP1 VRAM, VDP2 VRAM and color RAM give this file's SHA-256 and counts again. TVSTAT's two bytes in the register dump are 0000 on this native in both (02F0 before): the native's, set aside ([`README.md`](../README.md), "Asking for a verdict").

//? Not measured: the other modes of the 352 family, and TV_704x480 called after another slInitSystem; the console (#439).

### One frame with nothing drawn

The last 6 frames of m224 before the dump, each from one V-blank-in to the next, write the same registers with the same values, in the same order (HCNT, VCNT and TVSTAT aside). One of them, in order, the cycles counted from its V-blank-in (449204 master cycles to the next):

- at 0: interrupt, V-blank-in
- at 40: SCU: SCU IMS FFFFF1FF
- at 158: VDP2, 144 writes, offsets 0x000 to 0x11E, each the value the register already holds (the table above)
- at 8933: SCU: SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001
- at 8945: interrupt, H-blank-in
- at 8983: interrupt, sprite draw end
- at 9031: SCU: SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080
- at 10251: interrupt, H-blank-in
- at 10292: SCU: SCU IMS FFFFFFFF, SCU IMS 00000080
- at 11623: SMPC: SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 00, SMPC COMREG 10
- at 11795: SCU: SCU IMS FFFFF17C
- at 64904: interrupt, V-blank-out
- at 64944: SCU: SCU IMS FFFFF1FE
- at 65045: VDP1: VDP1 FBCR 0000 (this program's third argument is 1; the others are in "What FBCR gets at each V-blank-out", below)
- at 65070: SCU: SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101
- at 65112: interrupt, level-1 DMA end
- at 65158: SCU: SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C
- at 65529: MINIT: MINIT 6500, MINIT 6504
- at 422330: interrupt, system manager
- at 422378: SCU: SCU IMS FFFFF1FC, SCU IMS FFFFF17C
- reads in the frame: SMPC SR 2 times, SMPC SF once, VDP2 HCNT once, SMPC OREG0 to OREG31 once each

The SCU's interrupt mask (IMS, SCU manual 3.5, a 1 masks): the last value slInitSystem writes is FFFFF17C, and in every frame SGL's handlers change it 15 times and leave FFFFF17C. The DMA it starts in each V-blank-out is level 1 (D1W, D1AD, D1MD, D1EN above). Its read address D1R and count D1C are written nowhere in the trace (frame 600 on), only D1W, which fits the indirect mode, where the write address register holds the address of the table of transfers (SCU manual, the write address register of 3.1). D1W is the program's own address: the start of the buffer its `SortList` points to. Seen in four programs with that buffer in three places (06058000 in two of our probes, the value of the lists in this file, and 06050000 and 06060000 in SaturnRingLib's Sound - CDDA (simple) and VDP1 - Cinepak; native, chevoz cad81ca2, 25-12-2026). //? D1MD's mode bit was not read against the manual, and the table's own words are not measured.

The writes, their values and their order are SGL's; the cycles are the native's (#1000: taken again on 25-12-2026 with chevoz cad81ca2, chevoz_headless.exe SHA-256 starting 66901a4cb9821b89). The native these lists were first taken on gave the V-blank-out at 66612, one line later than the console (cheviman/saturn-chevoz#297), and the INTBACK's interrupt at 13664; every write was the same, in the same order but for that interrupt's two IMS writes, which follow it.

SMPC commands in that frame: INTBACK (IREG0 00, IREG1 08, IREG2 F0).

### slSynch and slInitSystem's third argument

Each of the 8 slSynch calls after "case done" is between two marks; what passed between them:

- m224, third argument 1 (TV_320x224): V-blank-ins in each call 1 1 1 1 1 1 1 1; each returned 744 to 760 master cycles after the last V-blank-out.
- m240tex, third argument 1: V-blank-ins in each call 1 1 1 1 1 1 1 1; each returned 746 to 760 master cycles after the last V-blank-out.
- f2, third argument 2: V-blank-ins in each call 2 2 2 2 2 2 2 2; each returned 747 to 766 master cycles after the last V-blank-out.
- f3, third argument 3: V-blank-ins in each call 3 3 3 3 3 3 3 3; each returned 747 to 763 master cycles after the last V-blank-out.
- fm1, third argument -1: V-blank-ins in each call 1 1 1 1 1 1 1 1; each returned 778 to 787 master cycles after the last V-blank-out.
- fm2, third argument -2: V-blank-ins in each call 2 2 2 2 2 2 2 2; each returned 777 to 785 master cycles after the last V-blank-out.

So slSynch returns once the V-blank-out of the frame it waits for has passed (the VDP1 frame change, FBCR, and the level-1 DMA above are done in that V-blank-out), and the third argument n of slInitSystem makes each slSynch last n V-blank-ins (checked for n = 1, 2 and 3). With -1 and -2 (SaturnRingLib passes -1 for SRL_FRAMERATE 0, and calls slDynamicFrame(ON), which these runs do not) each slSynch lasted 1 and 2 V-blank-ins, as 1 and 2 do. What a negative argument changes when the VDP1 needs more than one frame for a list is in the next part.

### What FBCR gets at each V-blank-out (#1206)

In each V-blank-out SGL writes FBCR (the VDP1's frame buffer change register, ST-013-R3 4.2) once or not at all, and starts the level-1 DMA that takes the frame's list, or doesn't. Four things decide it: SynchConst, SynchCount as the V-blank-out finds it (before taking its 1), the TV mode, and whether the dynamic frame is on. The third argument n of slInitSystem only sets two of them: SynchConst, and the dynamic frame, on where n is negative. A program that writes SynchConst, or calls slDynamicFrame, gets what the table says for what it wrote, whatever n was; n = 0 does as 1. "A new list" below is one whose slSynch was called after the last list went.

Without interlace, and with the dynamic frame off (n of 0 or more, or slDynamicFrame(OFF)):

| SynchConst | SynchCount | FBCR | the list |
|---|---|---|---|
| 1 | 0 or more | 0000 | goes when it is new and SynchCount is 0 |
| not 1 | 2 or more | no write | no |
| not 1 | 1 | 0002 | no |
| not 1 | 0 or less | 0003 | goes, also when it isn't new |

So with SynchConst 2 a frame is 0002, 0003; with 3, no write, 0002, 0003; with 4 and 5, one V-blank-out with no write more each. A late frame takes SynchCount below 0 and gets 0003, with the same list again, at every V-blank-out until a slSynch comes. A list the VDP1 is still drawing changes nothing here: the 0003 is written and the next list goes over it.

Without interlace, and with the dynamic frame on (n below 0, or slDynamicFrame(ON)):

| SynchCount | EDSR | FBCR | the list |
|---|---|---|---|
| not 0 | not read | no write | no |
| 0 | read: CEF (bit 1, ST-013-R3 4.6) at 0, the VDP1 is still drawing | no write | no |
| 0 | read: CEF at 1, no new list | no write | no |
| 0 | read: CEF at 1, a new list | 0003 | goes |

SynchConst 1 is no exception here. 0002 is never written. BEF, EDSR's bit 0, doesn't count: with EDSR at 0002 the list goes as with 0003. SynchCount stays at 0 while it waits, so a frame lasts SynchConst V-blank-outs, or as many more as the VDP1 needs to end the list before: a list is never cut, and slSynch returns after the V-blank-out in which its own goes. Late frames aren't made up.

With interlace (TV_704x480 and TV_320x448), whatever SynchConst, SynchCount and the dynamic frame are, every V-blank-out reads TVSTAT and writes FBCR by the field: 000C where ODD (bit 1) is 1 and 0008 where it is 0, that is DIE set, and DIL as ODD (4.2, p. 43). It follows the field and not the count: with SynchConst 3, or SynchCount written so that the frames begin at the other field, the values keep to ODD. The list goes when it is new and SynchCount is 0, and EDSR is never read. slInitSystem leaves SynchConst at 2 for n = 1, 2, -1 and -2, and at 4 for 3 (TV_704x480; 1 and 2 also in TV_320x448).

What slInitSystem itself runs before it returns (without interlace, n from -3 to 3): a first V-blank-out that gets 0000 whatever n is, then four frames, four lists, with SynchConst already set and the dynamic frame off also where n is negative. So with n = -1 those V-blank-outs get 0000, and with -2 and -3 what 2 and 3 give. The first V-blank-out after slInitSystem returns is already by the second table.

Measured (#1206): native emulator, chevoz a9ed3799, Sega's SGL: [`records/synch_fbcr.txt`](records/synch_fbcr.txt), 51 programs with n from -3 to 5, SynchConst 0 to 5, slDynamicFrame before or among the frames, four TV modes, frames 1 to 12 V-blank-ins late and lists the VDP1 is still drawing up to 8 V-blank-outs later. The tables give what is written and whether the list goes at all 3369 V-blank-outs, and SynchCount's changes (below) all 1893 it could be followed through. Broken copies miss: interlace as the other modes, 1000; DIL by the count, 117; no dynamic frame, 893; the dynamic frame sending a list that isn't new, 89, not waiting for CEF, 264, writing 0002 at 1, 202; SynchConst 1 as the others, 440; 0002 also at 2, 140; the list only at 0, 78.

//? Not measured: the console. The other interlaced modes. What a program sees of the VDP1's side is the native's (when the frame changes after the write, and when EDSR shows it).

### The texture table

slInitSystem keeps the table's address, not a copy: a sprite drawn in every frame with texture 0 (slDispSpriteHV, the table 16 by 16 at CGADDRESS >> 3 = 3550) gave command table 3 with CMDSRCA 3550 and CMDSIZE 0210; the same program with entry 0 changed after slInitSystem (8 by 8, address + 0x20, HVsize (8 << 5) | 8) gave CMDSRCA 3570 and CMDSIZE 0108 (cases m255_tex_same and m255_tex_kept, the same code and layout, the dump at frame 1200). CMDSRCA is the entry's CGadr and CMDSIZE its HVsize, as they are at draw time.

The table must be at an address that is a multiple of 4: with the table at an address 2 mod 4 (the first run of m255_tex_same, before its layout was matched to m255_tex_kept), the master SH-2 took an address error on a longword read at the table plus 4, inside SGL, in the first slDispSpriteHV. //? Which call reads it first, and whether only the sprite functions read it, is not measured.

### The matrix stack after slInitSystem

After slInitSystem and the warm-up frames the current matrix, read with slGetMatrix into a matrix filled with A5, is 000100000000000000000000000000000001000000000000000000000000000000010000000000000000000000000000 (the unit matrix, its fourth row 0), and slPopMatrix returns 0, then 0 (case m255_start): the stack holds only the current matrix.
From there, 19 slPushMatrix calls in a row returned 1, and the next one did not return: it wrote past the stack, over the program's own code (the master SH-2 took an undefined instruction at the start of slPushMatrix, 0x0000 where its code was; case m256_row4, run to frame 2400). That push was not refused: it wrote. //? How many pushes the stack really holds (the 19 that returned may already have written past it, over memory nothing read afterwards), where the stack is, and what an overflow overwrites in another program's layout, are not measured.

## What SGL's link expects of a program (#260)

Measured on the spec side on two programs linked as SaturnRingLib links (its `sgl.linker`, its start file `preloader.cxx`, its `workarea.c`, and LIBCPK, SEGA_SYS, LIBCD, LIBSGL and, with SGL's sound driver, LIBSND): srl_probe, a program of the spec side's own built with SaturnRingLib's defaults, and SaturnRingLib's sample "Debug - Print". Those three files are SaturnRingLib's (MIT), not Sega's; what this part gives is what Sega's libraries need of them and of the program.

### The symbols the libraries use and none of them defines

From the libraries' symbol tables (37 names), what the program and its link must provide:

- the work area, 22 variables (interface.json, `variables`, defined by the program): `CLOfstBuf`, `CommandBuf`, `EventBuf`, `EventSize`, `MasterStack`, `MaxEvents`, `MaxPolygons`, `MaxVertices`, `MaxWorks`, `PCM_WkSize`, `PCM_Work`, `Pbuffer`, `RemainEvent`, `RemainWork`, `SortList`, `SortListSize`, `SpriteBuf`, `SpriteBufSize`, `TransList`, `WorkBuf`, `WorkSize`, `Zbuffer`;
- `main`: LIBSGL's start jumps to it (below);
- GCC's SH helpers: `__ashiftrt_r4_10`, `__ashiftrt_r4_11`, `__ashiftrt_r4_8`, `__ashrsi3`, `__sdivsi3`, `__udivsi3` (libgcc gives them);
- C library functions: `memcmp`, `memcpy`, `memset`, `strlen`, `strncmp`, `strncpy`;
- `PerDigitalBuf` (sl_def.h declares `PerDigital PerDigitalBuf[4]`): LIBSGL.A's sglI00.o lists it as external, but no relocation of that object uses it, so the link needs no definition; neither build defines it and both link.
- `SlaveStack`

Where the libraries' code and data go, by section (bytes in each library): LIBCPK.A .text 28624; LIBCPK.A .bss 52; SEGA_SYS.A .text 1650; SEGA_SYS.A .bss 4; LIBCD.A .text 46770; LIBCD.A .bss 36; LIBSGL.A .text 296; LIBSGL.A .data 128; LIBSGL.A SLPROG 106902; LIBSGL.A SLSTART 40; LIBSND.A .text 4276; LIBSND.A .bss 40. LIBSGL's code is in SLPROG and SLSTART, the others' in .text.

SLSTART is SGL's start (`___Start`): 0x28 bytes of LIBSGL.A's sglI00.o, the object that also holds `slInitInterrupt` and the V-blank handlers. An archive gives an object only when something references one of its symbols, and `sgl.linker` itself defines `___Start` at SLSTART's start: a program that references no symbol of sglI00.o gets an empty SLSTART, and the start file runs on into whatever follows (srl_probe's first build, which called no SGL function: the master SH-2 took an undefined instruction at 0x06004150, SLSTART's address). Any SGL program that calls slInitSystem has it; srl_probe now references `slInitInterrupt` without calling it.

### The memory map

From the two link maps (address and size of each output section, hex):

| section | srl_probe (SaturnRingLib's defaults) | Debug - Print (a SaturnRingLib sample) |
|---|---|---|
| PRELOADER | 06004000 +150 | 06004000 +16C |
| SLSTART | 06004150 +28 | 06004170 +28 |
| .text | 06004180 +1958 | 060041A0 +C8D2 |
| SLPROG | 06005AE0 +20A0 | 06010A80 +5C00 |
| .tors | 06007B80 +8 | 06016680 +8 |
| .data | 06007B90 +30 | 06016690 +2F0 |
| .rodata | 06007BC0 +313 | 06016980 +782 |
| .bss | 06007EE0 +4D6B0 | 06017110 +40100 |
| HEAP | 060555A0 +0 | 06057220 +0 |
| SYSTEM_START | 060FB800 +0 | 060FB800 +0 |
| SYSTEM_END | 060FFC00 +0 | 060FFC00 +0 |

In both, the program starts at 0x06004000 (PRELOADER, the start file's code, where the IP's first read address sends the BIOS), SGL's start follows, then the code, SLPROG, the constructor table, data, read-only data and the BSS; the heap runs from the end of the BSS (`__heap_start`, 060555A0 in srl_probe) to `__heap_end` = 060FB800; 0x060FB800 to 0x060FFC00 is the reserved system area (`TransList` at its start, the master's stack below its end).

### The system area: the transfer list and the master's stack (#746)

What the libraries write between `TransList` and `MasterStack` (060FB800 and 060FFC00 in SaturnRingLib's link, 17408 bytes):

- **The transfer list takes at most 240 bytes at `TransList`: 20 transfers of 12 bytes.** `slTransferEntry` (`_Bool slTransferEntry(void *, void *, uint16_t)`, from the compiler; its own section is below, with when and how the list is copied) adds one transfer to the list: three longwords, the byte count (the third argument), the destination (the second) and the source (the first), and the list's last transfer has bit 31 of its source set. That is the SCU's indirect DMA table, three longwords a transfer with the end in the last read address ([`docs/decisions.md`](../../docs/decisions.md), #275: Sega's SCU bulletin, item 25). Each frame's list starts again at `TransList`: n calls in a frame wrote 12 x n bytes from there, and each frame's copy was in its destination when the next slSynch returned. Up to 20 calls in a frame returned true; from the 21st on they returned false, and no word past the 20th transfer was written. The limit did not move with anything a program sets that was tried: it was 20 with `MaxPolygons` at 1700 and at 100, with TV_320x224 and TV_704x480, with 4 and with 256 bytes a transfer, and with `TransList` at 060FB800 and at 060FD000. slInitSystem and the frames after it, with no call, write no word there; and no other object of the libraries refers to slTransferEntry (their symbol tables), so the 20 are all the program's.
- **The rest of the area is the master's stack.** No other word of the area was written: from the end of the list's 240 bytes up to where the fill stopped, the only words that changed were one run going down from there: the stack's. None of the libraries' fixed addresses falls in the area: the 327 absolute symbols of LIBSGL.A start at 060FFC00. So with SaturnRingLib's values the master's stack has 060FB8F0 to 060FFC00, 17168 bytes, and below `TransList` + 240 a stack overwrites the transfer list first, then whatever the link put below `TransList` (the heap's end in SaturnRingLib's link).
- **Past that room, measured (case s746_ovf):** the program moved its own stack pointer down to a chosen place, kept a block of its own data on the stack above it, and from there ran 4 frames of 4 transfers, 4 quads (slPutPolygon) and slSynch. In none of the three cases did anything of SGL's react to the depth:
  - **The stack pointer at or below `TransList`** (at `TransList`, 0x100 below it and 0x2000 below it): the 4 frames ran as in the control. Every call returned true, every copy reached its destination, there was no stop, no reset and no message, and the program returned and ran one more frame. The list was written at `TransList` as always, so its 48 bytes landed on the program's own data that was there: the only words of that block that changed were 060FB800 to 060FB830. The stack's words, more than 0x2000 bytes past the room in the deepest run, drew no reaction.
  - **The stack pointer inside the list** (`TransList` + 0x40, + 0x80 and + 0xC0): the entries were written right, then the next calls' stack frames wrote over them (the list's place held the stack's words, work RAM addresses among them, where the counts and addresses had been), and the program stopped in that same frame: at + 0x40 and + 0x80 before slSynch was called, at + 0xC0 after slSynch was called and before it returned. The control is the same depth with no transfer in the frame: at all three the 4 frames ran and the program ended. So the stop needs transfers in the frame's list; the stack's depth alone did not stop the program at any depth tried.
  - **Just above the list** (`TransList` + 0x100, 16 bytes above its end): the 4 frames ran and every copy arrived, though the stack's words went down to 0x1C below `TransList`, through the list, during each frame.

  With the stack pointer at `TransList` + 0x400 (the control, the stack's words all above the list's end) nothing changed below the list and no word of the program's own block was written. Each setting ran with both patterns, with the same text but for the fill itself where a run with no transfer printed the list's place.
- **How deep SGL goes on the master's stack, the program's own frames taken out (#773).** Measured below the stack pointer each SGL call starts with: the program fills the free room (from `TransList` + 240 up to its own stack pointer) with a pattern, calls SGL through a jump of its own that records the stack pointer and puts nothing on the stack, and after the call finds the lowest word that no longer holds the pattern. The interrupts taken during a call push on the same stack, so they are in the figures:
  - slInitSystem: 252 to 268 bytes. Called at 16 points of the frame (the program waited 0 to 105000 turns of a loop before it, in steps of 7000), it went 252 deep at 15 and 264 at the first; builds of other sizes gave 252, 256, 260, 264 and 268. SGL's code is the same in all of them; what differs is when in the frame slInitSystem runs. The console: 260 and 256;
  - SGL's interrupts alone, while the program waits for 8 V-blanks in a loop of its own that calls nothing: 232 to 236 bytes below whatever stack pointer the program had when they came. The console: 236;
  - slSynch, nothing drawn: 228 to 240 bytes (64 frames: 228 in 21, 232 in 5, 236 in 21, 240 in 17). In every build with the list and the slave's stack moved (`TransList` at 060FD000, `SlaveStack` at 060F0000), and only there, the first slSynch after the program's wait for V-blanks went 172 deep, and every other one 228 to 240. The console: 228 to 240 on disc A; on disc B (the places moved) the shallowest was 184 and the deepest 240;
  - the drawing calls of a frame, slPushMatrix, slTranslate, slPutPolygon and slPopMatrix for 20 quads, drawn right after slSynch returns with no interrupt coming during them: 52 bytes, and 64 on the console. The slSynch after them, 228 to 240 on both: drawing doesn't make slSynch deeper;
  - the same drawing calls run without a break across the V-blank-in, so that SGL's interrupts come inside them (8 frames at each of the 16 points): 224 to 288 bytes, 288 at 15 of the 16 points. 288 is the drawing calls' 52 and the interrupts' 236 together. The console: 300, its own 64 and the same 236;
  - 20 slTransferEntry calls: 4 bytes, and the slSynch after them 228 to 240. The console: 4, and 232 and 240.

  With TV_704x480 (one build, 8 frames): slInitSystem 264, the interrupts alone 232, slSynch 224 to 236, the drawing calls 52. So the deepest SGL went is 300 bytes on the console (288 on the native) below the stack pointer of a drawing call when an interrupt came inside it, and 236 below any point of the program where interrupts are on. With SaturnRingLib's values, a program whose stack pointer is never below 060FBA1C (`TransList` + 240 + 300) where it calls SGL, nor below 060FB9DC (+ 236) anywhere with interrupts on, leaves SGL the room these calls took on the console: 16868 of the 17168 bytes are the program's. The depths #746 gave (0x12C to 0x2CC below `MasterStack`) include the probe's own frames: main's, its scan's and its printing's.

Measured: native emulator at 2909b5a0, Sega's SGL 3.02j linked as SaturnRingLib links (its IP.BIN), BIOS 1.01a (U), to frame 1500 (each probe printed its last line by frame 723, 759 with TV_704x480); case s746_sys. Before slInitSystem the program fills the area with 5A5A5A5A in one run and C3C3C3C3 in another, from `TransList`'s place up to 0x40 below main's stack pointer. After slInitSystem and the 8 warm-up frames, and after each frame of a sweep (n calls of slTransferEntry in a frame, n going through 1 to 8, 10, 12, 16, 20, 24, 32, 48, 64, 96, 128, 192 and 256, the same 4 bytes from the program's BSS to VDP2 VRAM at 25E7F000), it prints every run of words that no longer holds the fill; a word is written when either pattern's run saw it changed, and the two runs agree on every run of words. Controls, where the answer is known: with `TransList` at 060FD000 the 240 bytes were written there and 060FB800 kept its fill; with `MasterStack` at 060FE000 the stack's words went down from there, 0x2C4 below it; a word the program wrote itself at 060FD000 before the sweep was printed, alone, in every scan after it; and each frame's destination held the source after slSynch (4 of 4 bytes, 256 of 256 with 256-byte transfers).

Measured (#773): the same emulator, SGL and BIOS, TV_320x224 unless said; case x773m. Before each measurement the program fills the room from `TransList` + 240 up to its own stack pointer; SGL is called through an assembly jump that stores the stack pointer and leaves the return address as the program's own, and the fill, the scan and the wait for V-blanks are assembly that use no stack, so the only words below that stack pointer during a call are SGL's and its interrupts'. The same build ran with 5A5A5A5A and with C3C3C3C3 for 8 frames, for 64, and for the drawing across the V-blank-in at the first point, with the same text each time. Controls, where the answer is known: an assembly function of the program's that writes a known number of bytes below its own stack pointer (256 and 708), each found to the byte; and the drawing calls with the interrupts masked (SR's mask at 15) gave the same 52, with no interrupt in them. The console's disc, case c773 (these measurements, the slave's below and #772's in one program, each answer on the screen beside the native's: a value a rule fixes, or the range above where the answer depends on when in the frame the call runs), read every answer it checks right on the native, as disc A with SaturnRingLib's places and as disc B with the list at 060FD000 and the slave's stack at 060F0000, and a build with one expected answer off by 4 read that line wrong. On the console (14-12-2026, both discs run from the SAROO, a photo of each showing its own tag and id) the two discs gave the same answers but for the values that move with the frame, and every answer agreed with the native's but three: the drawing calls' 64 (and so 300 with an interrupt in them), the copies into work RAM-H and the line the list is copied on (slTransferEntry).

//? Not measured: what the program runs when it stops with an overwritten list (only where its text ends: before slSynch at two depths, within it at the third); whether + 0x100's run had its copies right by timing, and at what depth above the list a frame stops writing through it; SGL's other functions (only those named above were measured), what makes one slSynch 172 deep (184 on the console), slInitSystem at points of the frame between the 16 tried, and the interrupts on top of a deeper call than the drawing calls; why the drawing calls go 12 bytes deeper on the console than on the native (another path through the same code, or a short interrupt during them that the native doesn't give there: not told apart; the shallow slSynch is 12 deeper there too).

### The slave's stack (#773)

The slave SH-2's stack starts at the program's `SlaveStack` (06001E00 with SaturnRingLib's values) and goes down; SGL uses very little of it:

- **Where.** After slInitSystem, the only word written in the 2 KB below `SlaveStack` and the 512 bytes above it is the one right below `SlaveStack`. A function given to slSlaveFunc starts with the slave's stack pointer 36 bytes below `SlaveStack` (06001DDC), with VBR 06000400, SR's interrupt mask at 15 and GBR 060FFC00, the master's at main.
- **How deep SGL goes.** No deeper than that function's entry: after 160 slPutPolygonS (20 a frame for 8 frames, all returning true) and the slSlaveFunc calls, the lowest word written was still 36 bytes below `SlaveStack`, and no word above `SlaveStack` was written.
- **Its neighbours.** Nothing of SGL's is next to it: in the 2 KB below `SlaveStack` and the 512 above it, no word but the stack's is written, and in the first 16 KB of work RAM-H (06000000 to 06004000, below the program) slInitSystem and the warm-up frames changed 41 words, all below 06000B00, and the slave's work none. The slave's vector table (VBR 06000400, 06000400 to 060005FF) is among the words left as they were. So with SaturnRingLib's values the words SGL's run writes are all below 06000B00, 4864 bytes under `SlaveStack`, and the slave's stack needs 36 of them.

Measured: the same emulator, SGL and BIOS, TV_320x224; case x773s. Before slInitSystem, while the slave isn't running, the program copies work RAM-H's first 16 KB and fills `SlaveStack` - 0x800 to `SlaveStack` + 0x200 with a pattern (5A5A5A5A in one run, C3C3C3C3 in another: the same text in both). After slInitSystem and 8 frames it copies the 16 KB again, gives the slave an assembly function of its own that stores its stack pointer, VBR, SR and GBR (slSlaveFunc, then slSynch), draws, and scans the filled stretch through the uncached addresses after each step. Controls, where the answer is known: a second slave function that writes 0x400 bytes below its own stack pointer, which the scan found to the word (the lowest word written was its stack pointer - 0x400); and `SlaveStack` moved to 060F0000, where the one word, the function's entry 36 bytes below it and the 0x400 control all moved with it, and the same stretch around 06001E00, filled too, kept its pattern. The console agreed on both of case c773's discs: the function's stack pointer 36 bytes below `SlaveStack`, VBR 06000400, the lowest word written 36 bytes below `SlaveStack` after 160 slPutPolygonS (all true), none above it, the 0x400 control found to the word, and with `SlaveStack` moved, 06001E00's stretch kept its pattern.

//? Not measured: a slave function that calls SGL, the slave's interrupts (the function runs masked), whether the BIOS reads any word of the room between 06000B00 and `SlaveStack` (they keep their values through the run, which says nothing of reads), and, on the console, the 16 KB of work RAM-H below the program (the disc doesn't scan them).

### What SGL's start does before main

srl_probe has a global constructor, which SaturnRingLib's start file runs after zeroing the BSS and installing the work area, right before it calls `___Start`: it reads the master SH-2's registers and writes a marked word at 17 places (the program's BSS and data, each SGL buffer, the heap's last word, `TransList`, the system area, below and at `MasterStack`, the last word of work RAM, low work RAM at 0x06003F00); main reads the registers again and every word. Measured (native emulator, SCI text at frame 1200):

- R15: 06001FE4 in the constructor (the BIOS's stack, inside the start file's frames), 060FFC00 when main starts (read 060FFB78 after main's own prologue, which takes 0x88 bytes): `MasterStack`.
- SR: 00000001 before, 000000F0 at main: the interrupt mask bits (I3-I0, bits 7-4) are all set, so main starts with every interrupt masked.
- GBR: 00000000 before, 060FFC00 at main. VBR: 06000000 before and at main (unchanged).
- The 17 marked words: all still hold their marks at main: SGL's start clears none of those places.
- Chip registers: between a read of the SCU's version register at the end of the constructor and one at the start of main (134 master cycles apart in the --events trace) there is no access to any chip register: SGL's start sends no SMPC command, starts no slave and sets no interrupt; slInitSystem does that (the traced run printed the same SCI text as the run quoted here).

//? Not measured: how SGL's start reaches main (a jump or a call), and what happens if main returns.

### The on-chip modules' vectors and levels (#536)

SGL writes none of the master's vector number and level registers: VCRA, VCRB, VCRC, VCRD, VCRWDT, VCRDIV, VCRDMA0, VCRDMA1, IPRA and IPRB keep what the program finds, which is what the BIOS left, and what the program itself writes before slInitSystem. The slave's, read in its own function, are the BIOS's too. A program that needs a vector number or a level reads it or sets it itself.

Measured (#536): native emulator, chevoz cad81ca2, Sega's SGL, BIOS 1.01a (U), TV_320x224: [`records/onchip.txt`](records/onchip.txt): the ten read before slInitSystem, right after it, after 8 frames, after slDMACopy, slDMAWait and slSlaveFunc, and 60 frames later; the slave's inside its function. The control: ten other values written right before slInitSystem, read back then and still there at each of those points.

//? Not measured: the calls that weren't made (the SBL libraries' among them), other resolutions, and what the console's BIOS leaves.

### The exception vectors (#364)

slInitSystem and the 8 frames after it change none of the 128 longwords of the master SH-2's vector table (VBR 06000000, 06000000 to 060001FF). The CPU's exceptions, vectors 4 to 12 (the address error is 9), stay as the BIOS left them, and so do the interrupts' there.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U), Janus's IP, TV_320x224; case m16_where (M16_VEC): the table read before slInitSystem, right after it and after the 8 frames. The control, vector 127 changed on purpose between the first two reads, is reported as the only change.

//? Not measured: the slave SH-2's table, later frames, the other resolutions, and what slIntFunction or another call changes. Nor the console.

### The work area with SaturnRingLib's defaults

srl_probe is built with SaturnRingLib's defaults (SGL_MAX_VERTICES 2500, SGL_MAX_POLYGONS 1700, SGL_MAX_EVENTS 64, SGL_MAX_WORKS 256, SGL_SLAVE_BUF_SIZE 71680). At main the work area's variables hold: MaxVertices 2500, MaxPolygons 1700, MaxEvents 64, MaxWorks 256, EventSize 128, WorkSize 64, SortListSize 20472, SpriteBufSize 122832; TransList 060FB800, MasterStack 060FFC00, SlaveStack 06001E00. The buffers:

- `CommandBuf` at 0600E4E0, 71680 bytes to the next
- `CLOfstBuf` at 0601FCE0, 3072 bytes to the next
- `Pbuffer` at 060208E0, 40000 bytes to the next
- `SpriteBuf` at 0602A520, 122832 bytes to the next
- `Zbuffer` at 060484F0, 31504 bytes to the next
- `SortList` at 06050000, aligned to 0x10000
- `EventBuf` at 0600C3E0, `WorkBuf` at 060082E0 (the arrays workarea.c defines)

All of them are inside the program's BSS (06007EE0 to 06055590), below the heap (SaturnRingLib keeps the buffers in its own static storage). The distances match the sizes: CommandBuf 71680 (SGL_SLAVE_BUF_SIZE), CLOfstBuf 3072 (32 x 3 x 32), Pbuffer 40000 (16 x 2500), SpriteBuf SpriteBufSize, and SortList on a boundary that is a power of two at least its size, as the work area's contract asks. //? Whether SGL needs that order, or only each buffer's size and alignment, is not measured.

### SaturnRingLib's IP.BIN and Janus's IP

The header fields that differ, SaturnRingLib's IP.BIN (its 796552f) against the IP Janus builds (`ip.sx`, field order and sizes from it), both read by script:

- maker: `Powered by SRL` / `SEGA TP KAISHA-A`
- product: `` / `JANUS`
- date: `20240714` / `19940101`
- areas: `JTUE` / `JTUBKAEL`
- peripherals: `J` / `JAMKST`
- ip_size: `00001800` / `0000100C`
- stack_m: `00000000` / `06004000`
- stack_s: `00000000` / `06001E00`
- title: `SRL APP` / the program's own

The same in both: hardware ID, version, device information, the first read address 06004000, the first read size 0. After the header the files are equal for 3584 bytes, then differ (the area blocks and the start code; given by hash only).

Measured with the same program on each IP (the disc rebuilt with the other IP.BIN, nothing else changed; native emulator, BIOS 1.01a (U), dumps at frame 1200):

- srl_probe: the registers and the marked words it prints are the same with either IP (with Janus's IP's Stack-M 06004000 and Stack-S 06001E00 the constructor still sees R15 06001FE4).
- What the BIOS leaves (srl_probe touches no chip): bytes that differ, vdp1-vram 27, vdp2-vram 35761, cram 956, vdp2-regs 0, sound-ram 32275, scsp-regs 380; the control, the same IP twice: vdp1-vram 0, vdp2-vram 0, cram 0, vdp2-regs 0, sound-ram 0, scsp-regs 0.
- The records' control program (slInitSystem and the frames): it starts at frame 684 with Janus's IP and 689 with SaturnRingLib's (the first SCI character), and at frame 1200 the dumps differ in vdp1-vram 17, vdp2-vram 0, cram 956, vdp2-regs 0, sound-ram 32275, scsp-regs 380: what slInitSystem leaves of the BIOS's work (color RAM, the words of VDP1 command table 2 SGL does not write, sound RAM and the SCSP) follows the IP.
- The same two discs on the native of commit 31809f2a (30-11-2026): the start frames are 683 and 691, and the dumps differ in vdp1-vram 17, vdp2-vram 0, cram 956, vdp2-regs 1 (TVSTAT, a status read at the dump's moment), sound-ram 32303, scsp-regs 379. The start frames moved with the native's changes between 29-11-2026 12:16 and 30-11-2026 09:26, so they are the emulator's, not SGL's.

So a program sees the IP through the BIOS's boot: its start frame and the memory the BIOS fills. A build meant to give the same frames as one linked with SaturnRingLib's IP.BIN has to boot with that IP.BIN. //? Which header field changes the BIOS's boot (the maker ID, the areas, the peripherals or the IP size) is not separated.

## The variables SaturnRingLib declares itself (#257)

SaturnRingLib's `saturnringlib/srl_base.hpp` declares five of SGL's variables `extern`, with its own types; no Sega header it includes declares them, and its code reads and writes them, so a library that stands for SGL has to define them with the same meaning. LIBSGL.A defines all five in its object sglK01.o, which holds nothing but absolute symbols (327 of them, and no code, data or debug information; its other symbols are 3 section names): each variable is an address in SGL's work area and nothing more. So the size given here is the gap to the next symbol of that object, and the type is SaturnRingLib's; what the runs show of each type is said under the variable.

| variable | SaturnRingLib's type | size (bytes, the gap to the next symbol) | address in LIBSGL.A |
|---|---|---|---|
| `SynchConst` | `uint8_t` | 1 | 0x060FFC12 |
| `SynchCount` | `int8_t` | 1 | 0x060FFC13 |
| `VDP2_EXTEN` | `uint16_t` | 2 | 0x060FFCC2 |
| `MsScreenDist` | `FIXED` | 4 | 0x060FFC68 |
| `VDP2_RAMCTL` | `uint16_t` | 2 | 0x060FFCCE |

VDP2_EXTEN and VDP2_RAMCTL belong to a block: sglK01.o names 143 symbols VDP2_<name> from 0x060ffcc0 on, and 126 of them sit at the same offset from 0x060ffcc0 as the VDP2 register of that name from VDP2's register base (ST-058-R2 16.1, 0x25F80000 on the bus); 16 more name a pair of registers as one longword at the pair's offset (VDP2_BKTA at BKTAU and BKTAL, VDP2_SCXN0 at SCXIN0 and SCXDN0); and VDP2_PRMSIZE at 0x120 is past the last register. EXTEN is at offset 0x002 and RAMCTL at 0x00E.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); the case m257_vars after the 8 warm-up frames: the five read right after slInitSystem (before any frame), after the warm-up, while polling for about 6 frames with no slSynch (each change of SynchCount logged, with a mark the --events trace places against the interrupts), and after each of 6 slSynch; nothing printed until that part was over (the serial line takes about a frame for each 60 characters). The --events trace from frame 600, the dump at frame 1200. The runs:

| run | slInitSystem's arguments | what the case wrote before the polling |
|---|---|---|
| v_f1 | TV_320x224, NULL, 1 | nothing written (the reads only) |
| v_f2 | TV_320x224, NULL, 2 | nothing written |
| v_f3 | TV_320x224, NULL, 3 | nothing written |
| v_fm1 | TV_320x224, NULL, -1 | nothing written |
| v_fm2 | TV_320x224, NULL, -2 | nothing written |
| v_dyn1 | TV_320x224, NULL, -1 | slDynamicFrame(ON), then SynchConst = 1 (SaturnRingLib's SRL_FRAMERATE 0) |
| v_dyn2 | TV_320x224, NULL, -2 | slDynamicFrame(ON), then SynchConst = 2 (SaturnRingLib's SRL_FRAMERATE -2) |
| v_c2 | TV_320x224, NULL, 1 | SynchConst = 2 |
| v_c3 | TV_320x224, NULL, 1 | SynchConst = 3 |
| v_f2c1 | TV_320x224, NULL, 2 | SynchConst = 1 |
| v_cnt4 | TV_320x224, NULL, 1 | SynchCount = 4 right before one more slSynch, after the timed ones |
| v_f2cnt5 | TV_320x224, NULL, 2 | SynchCount = 5 right before one more slSynch, after the timed ones |
| v_exten | TV_320x224, NULL, 1 | VDP2_EXTEN = 0x0200 (SaturnRingLib's ExternalSignalEnable) |
| v_ramctl | TV_320x224, NULL, 1 | VDP2_RAMCTL = 0x1300 (what SaturnRingLib's VDP2_RAMCTL &= 0xff00 leaves of 1327) |
| v_direct | TV_320x224, NULL, 1 | VDP2's RAMCTL register itself (0x25F8000E) = 0x1300, the variable left alone |
| v_dist | TV_320x224, NULL, 1 | MsScreenDist = 0x01000000 (256.0) |
| v_r240 | TV_320x240, a table of 100 zeroed TEXTUREs, 1 | nothing written |
| v_r704 | TV_704x480, a table of 100 zeroed TEXTUREs, 1 | nothing written |

## `SynchConst`

The number of V-blank-ins each slSynch lasts. slInitSystem sets it from its third argument n: right after the call it held 1 for n = 1, 2 for n = 2, 3 for n = 3, 1 for n = -1, 2 for n = -2 (TV_320x224); 1 with TV_320x240 and n = 1; and 2 with TV_704x480 and n = 1. No frame changed it: in the 13 runs that do not write it, the 9 reads (after slInitSystem, after the warm-up, after each of the 6 slSynch and at the end) are equal.

Writing it changes how long the next slSynch calls last, by the rule under SynchCount: once a slSynch has left SynchCount at SynchConst - 1, each slSynch lasts SynchConst V-blank-ins. In the runs that wrote it, those calls lasted: v_c2 (SynchConst = 2): 2 2; v_c3 (SynchConst = 3): 3 3 3; v_dyn1 (slDynamicFrame(ON), then SynchConst = 1 (SaturnRingLib's SRL_FRAMERATE 0)): 1 1 1 1 1 1; v_dyn2 (slDynamicFrame(ON), then SynchConst = 2 (SaturnRingLib's SRL_FRAMERATE -2)): 2 2 2 2 2; v_f2c1 (SynchConst = 1): 1 1 1 1 1 1. The VDP2 registers are copied once each SynchConst V-blank-ins (under VDP2_RAMCTL).

With 0 slSynch stops waiting (#1206): the first one leaves SynchCount at -1, and from there every slSynch returns at once. With the dynamic frame off every V-blank-out gets 0003 and sends the list; with it on none does any more, since SynchCount never is 0 again, and the picture stays.

//? Not measured: values above 127.

## `SynchCount`

The V-blank-outs slSynch waits for, less one. Right after slInitSystem it held SynchConst - 1 in every run (0 in v_f1, 1 in v_f2, 2 in v_f3, 1 in v_fm2, 1 in v_r704).

While nothing calls slSynch, each V-blank-out takes 1 from it while it is above 0 (one change a frame in every run's polling). It is the V-blank-out and not the V-blank-in (#550, [`records/synch_late.txt`](records/synch_late.txt)): a wait that ends after a V-blank-in alone finds the count as it was, and on the V-blank-out's first line, with no other V-blank-in, it is one less. At 0 the runs differ:

- it stays at 0: v_f1, v_fm1, v_fm2, v_dyn1, v_dyn2, v_f2c1, v_cnt4, v_exten, v_ramctl, v_direct, v_dist, v_r240.
- it goes on below 0, as a signed byte (0, -1, -2, ..., read as 255, 254, ...): v_f2, v_f3, v_c2, v_c3, v_f2cnt5; for example v_f3 polled 2 1 0 -1 -2 -3 -4, one value a frame.
- it goes back to 1 and down again: v_r704 (polled 1 0 1 0 1 0 1).

What decides (#1206, the same 51 programs): with interlace, a V-blank-out that finds it at 0 leaves it at 1, whatever SynchConst is (3 and 4 also go 0, 1, 0, 1) and whatever the argument's sign; without it, it stays at 0 where SynchConst is 1 or the dynamic frame is on, by the argument's sign or by slDynamicFrame(ON), and goes on below 0 everywhere else, whether slInitSystem set SynchConst or the program wrote it.

slSynch, called in the active display (after a V-blank-out, before the next V-blank-in) with SynchCount at c (read as a signed byte) and SynchConst at k: when c is 0 or more it returns after c + 1 V-blank-ins, 753 to 815 master cycles after the V-blank-out that follows the last of them, and leaves SynchCount at k - 1; when c is below 0 it returns at once, with no V-blank-in or V-blank-out, and leaves c + k. Counted in V-blank-outs the rule is the same wherever it is called: it returns after c + 1 of them. Checked against all 110 calls whose c the runs know (97 that waited, 13 that did not), in all 18 runs; all of them began in the active display. Called inside the vertical blank (after a V-blank-in, before its V-blank-out) with SynchCount at 0, it returned at that V-blank-out, with no V-blank-in: the first slSynch after the case's printing (many frames long), in the runs where SynchCount stays at 0, lasted no V-blank-in and one V-blank-out where it began inside the blank (v_cnt4, v_direct, v_dist, v_dyn2, v_exten, v_f1, v_fm1, v_r240, v_ramctl) and one V-blank-in where it began in the active display (v_dyn1, v_f2c1, v_fm2). With SynchConst 2 and 3, called inside the blank with SynchCount at 0, 1 and 2, it lasted 0, 1 and 2 V-blank-ins (runs g, h and j of synch_late.txt). So frames that run late, in the runs where SynchCount goes below 0, are made up by the next slSynch calls returning at once until SynchCount is back at 0 or more: v_c2 polled down to -6, and its 6 slSynch then lasted 0 0 0 1 2 2 V-blank-ins, leaving -4 -2 0 1 1 1. Where it stays at 0, late frames are not made up: the first slSynch after the printing waited for the next V-blank-out, as above, and none of probe.c's 8 marked slSynch in those runs returned without one.

Writing it sets the length of the next slSynch by that rule: SynchCount = 4 right before a slSynch made it last 5 V-blank-ins (v_cnt4, SynchConst 1), and 5 made it last 6 (v_f2cnt5, SynchConst 2).

With the dynamic frame on, a slSynch that waits takes one V-blank-out more for each one that finds SynchCount at 0 and the VDP1 still drawing ("What FBCR gets at each V-blank-out", above). A negative value written by the program where SynchCount stays at 0 is made up as the ones below 0 are: with -3, SynchConst 1, dynamic frame off and on, three slSynch returned at once, leaving -2, -1 and 0, and the next one waited (#1206).

//? Not measured: a V-blank-out that finds a negative value the program wrote, where SynchConst is 1.

## `VDP2_EXTEN`

SGL's copy of VDP2's EXTEN register (offset 0x002, ST-058-R2 16.1): after slInitSystem it held 0000 in every run, and VDP2's EXTEN held the same in the dump. Writing it changes VDP2's register at the next V-blank-in: in v_exten, VDP2_EXTEN = 0x0200 (SaturnRingLib's ExternalSignalEnable), the first write to VDP2's EXTEN after it came 153 master cycles after the first V-blank-in that followed, with 0200, and so did the next 2 (152, 152 cycles after theirs); the dump at frame 1200 holds 0200.

0200 is EXLTEN, which lets an outside signal latch the counters: the Stunner's position needs it (peripheral.md, "The entries", #948). //? Nothing on the console.

## `VDP2_RAMCTL`

SGL's copy of VDP2's RAMCTL register (offset 0x00E, ST-058-R2 16.1): after slInitSystem it held 1327 in every run, and VDP2's RAMCTL held the same in the dump. Writing it changes VDP2's register at the next V-blank-in: in v_ramctl, VDP2_RAMCTL = 0x1300 (what SaturnRingLib's VDP2_RAMCTL &= 0xff00 leaves of 1327), the first write to VDP2's RAMCTL after it came 152 master cycles after the first V-blank-in that followed, with 1300, and so did the next 2 (153, 152 cycles after theirs); the dump at frame 1200 holds 1300.

A write to VDP2's RAMCTL itself does not last: in v_direct, VDP2's RAMCTL register itself (0x25F8000E) = 0x1300, the variable left alone, the next V-blank-in's copy wrote 1327 back (152 cycles after it), and the dump holds 1327.

Both are written with the whole block (offsets 0x000 to 0x11E, "One frame with nothing drawn" above), once each SynchConst V-blank-ins: of the last 6 frames before the dump, v_f1 (SynchConst 1) wrote them in 6 of 6; v_f2 (SynchConst 2) wrote them in 3 of 6; v_f3 (SynchConst 3) wrote them in 2 of 6; v_c2 (SynchConst 2) wrote them in 3 of 6; v_fm2 (SynchConst 2) wrote them in 3 of 6; v_r704 (SynchConst 2) wrote them in 3 of 6, one V-blank-in in each SynchConst.

//? Not measured: which V-blank-in of the SynchConst carries the copy, against the slSynch that returned; RAMCTL's effect on VRAM access (with RDBS 27 to 00, v_ramctl's dump held the same VDP1 VRAM, VDP2 VRAM, color RAM and VDP2 registers as v_f1's, RAMCTL and the counters aside).

## `MsScreenDist`

Right after slInitSystem it held 160.0 (16.16 fixed point, 00A00000) with TV_320x224 and TV_320x240, and 352.0 (01600000) with TV_704x480: half the screen width, for the two widths measured. No frame changed it. slPerspective sets it: slPerspective(DEGtoANG(90.0)) left 00A00000 (160.0, the value slInitSystem leaves) and slPerspective(DEGtoANG(60.0)) left 011535DB (277.2104), and both were still there after a slSynch (case m257_dist, TV_320x224).

Writing it does not change the projection and does not last: written to 01000000 (256.0), it held through 6 V-blank-ins with no slSynch, and the next slSynch left 00A00000 again (v_dist); written to 01400000 (320.0) before the round-2 quad in every frame, the quad's corners in VDP1 command table 3 were (-8, -12), (23, -12), (23, 19), (-8, 19), as without the write ((-8, -12), (23, -12), (23, 19), (-8, 19)), where slPerspective(DEGtoANG(60.0)) gave (-14, -21), (41, -21), (41, 34), (-14, 34) (case m257_dist, the dump at frame 1200). SaturnRingLib's own code names it only where it declares it.

slPerspective's rule, from the angle to this value, is in polygon.md (#386): 277.2104 comes from the half angle taken in steps of 8 and its tangent rounded down, not from the true tangent (160 / tan(30 degrees) is 277.128).

//? Not measured: where slSynch takes the value it puts back from; what reads MsScreenDist; other resolutions (640 and 352 wide).

## `DMA_ScuMemCopy`

`void DMA_ScuMemCopy(void *, void *, uint32_t)`

Copies its third argument's count of bytes from its second argument to its first: the first is the destination. The two can't both be in work RAM-H (see below); on the native of round 1, which allowed it, DMA_ScuMemCopy(dst_buf, src_buf, 64) left dst_buf holding src_buf's 64 bytes (the words A5A5A5A5 to A5A5A5B4).

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `DMA_ScuMemCopy(dst_buf, src_buf, 64)`.
- wrote through its pointer (out1): A5A5A5A5A5A5A5A6A5A5A5A7A5A5A5A8A5A5A5A9A5A5A5AAA5A5A5ABA5A5A5ACA5A5A5ADA5A5A5AEA5A5A5AFA5A5A5B0...

It copies with the SCU's level-0 DMA and returns without waiting for it: inside the call it writes D0R (the source), D0W (the destination), D0C (the count), D0AD 0102 (both addresses move, 4 bytes a write), D0MD 0007 (started by D0EN) and D0EN 0101. With 32768 bytes, at its return DSTA was 0010 (level 0 in operation) and the destination's first and last longwords were still as they were, and a loop over the block later 8180 of its 8192 longwords were copied.

Measured (round 9): native emulator, commit 1129befd, Sega's SGL: [`records/misc9.txt`](records/misc9.txt) (#251), its DMA_ScuMemCopy lines.

It purges nothing (#981): what the cache held of the destination before the call still reads old once the transfer is over, though memory has the new data, and the rest of the cache is as it was (from 1024 bytes up 248 of the 256 longwords looked at, the other 8 pushed out by what the CPU read meanwhile). A program that reads the destination through the cache has to purge it, or read it through the cache-through addresses. With both ends in work RAM-H the SCU refuses the transfer and nothing is copied, at any size, even after waiting (the console's rule, chevoz#286); an older native copied there, which is what the 64 bytes and the 32768 bytes above show.

Measured (#981): native emulator, chevoz cad81ca2, Sega's SGL: [`records/dma_purge.txt`](records/dma_purge.txt), its DMA_ScuMemCopy parts, 16 to 32768 bytes from VDP2 VRAM and from VDP1 VRAM to work RAM-H, twice each. The control beside them, the same copy made by cache-through writes, leaves the cache old, and with a purge after it (slDMACopy's second control) all new (the loop itself pushes lines out from 8192 bytes up).

//? Not measured: other sizes and alignments. Nothing on the console.

## `slCheckIntBackSet`

`bool slCheckIntBackSet(void)`

Says whether SGL is reading the peripherals with INTBACK in every frame: FFFFFFFF in R0 (true as a bool) while it is, as slInitSystem leaves it, and 0 after slIntBackCancel. It reads and writes no SMPC register.

With INTBACK running, every frame writes SF 1, IREG2 F0, IREG1 08, IREG0 00 and COMREG 10 (INTBACK) after its V-blank-in, and the port functions (slSetPortDir1 and 2, slSetPortSelect1 and 2) refuse to change the ports. slRequestCommand puts its command before the next INTBACK.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: once before slIntBackCancel and twice after it, in [`records/smpc_ports.txt`](records/smpc_ports.txt), and at the end of slRequestCommand's programs that get there.

//? Nothing on the console.

## `slDMACopy`

`void slDMACopy(void *, void *, uint32_t)`

Copies its third argument's count of bytes from its first argument to its second: the first is the source. Called as (dst_buf, src_buf, 32) and then (dst_buf, src_buf, 16), dst_buf kept what it held (zeros, then AAAA in every word); slDMAWait's case calls it as (src, dst, 8) and finds dst holding src's bytes.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDMACopy(dst_buf, src_buf, sizeof(src_buf))`; `slDMACopy(dst_buf, src_buf, 8 * sizeof(uint16_t))`.
- wrote through its pointer (out1): 0000000000000000000000000000000000000000000000000000000000000000
- wrote through its pointer (out2): AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slDMACopy(dst_buf, src_buf, sizeof(src_buf))`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x1)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x2)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x4)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x8)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x10)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x20)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x40)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x80)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x100)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x200)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x400)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x800)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x1000)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x2000)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x4000)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x8000)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
- `slDMACopy(dst_buf, src_buf, 0x80000000)`: printed out1:0000000000000000000000000000000000000000000000000000000000000000 out2:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA

Argument 3, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 31.

//? Not measured: values outside the sweep, and arguments swept together.
It doesn't use the SCU's DMA: copying 32768 bytes it wrote none of its registers. On the native the call and three reads after it took 242 master cycles, and the 32 KB were all copied at its return, before slDMAWait.

Measured (round 9): native emulator, commit 1129befd, Sega's SGL: [`records/misc9.txt`](records/misc9.txt) (#250), its slDMACopy lines.

It copies the exact count, also when it isn't a multiple of 4 (#934): with every count from 0 to 100, to work RAM on a 32-byte boundary and 4 bytes after one (from a source 8 bytes after one), and with the even ones to color RAM, the bytes written are the count's and the next one keeps what it had. Such counts come up: SaturnRingLib's VDP1 - Clipping loads a palette of 253 colors, 506 bytes, with it.

Measured (#934): native emulator, chevoz cad81ca2, Sega's SGL: [`records/dma_count.txt`](records/dma_count.txt). //? Not measured: which of its transfers carries the last bytes, and a source or a destination on an odd address.

It copies with channel 0 of the CPU's own DMAC, and purges the whole cache at the call (#981). It writes the source to SAR0, the destination to DAR0 and, for the counts traced (16 to 32768, all multiples of 16), the count over 4 to TCR0 (//? how the 1 to 3 bytes over a multiple of 4 are copied isn't traced; they are, see above), starts the channel with CHCR0 00005E01 (16 bytes a transfer, which TCR0 counts as four; both addresses going up; its own request, one bus turn at a time) and DMAOR 00000009 (the DMAC on, its two channels in turns), and 21 to 33 cycles after the start writes CCR's CP bit once. At its return nothing the cache held before the call reads old: not the destination, not a block with nothing to do with the copy; nor, read after slDMAWait, the 4 lines after the destination. The purge comes after the start, not after the end.

Measured (#981): native emulator, chevoz cad81ca2, Sega's SGL: [`records/dma_purge.txt`](records/dma_purge.txt), its slDMACopy parts, 16 to 32768 bytes twice each, and the registers from a trace of the writes. The two controls: the same copy made by cache-through writes leaves the cache old (at 32768 bytes the loop itself pushes some lines out), and with CCR's CP after it, all new.

//? Not shown: whether the copy is complete at the return on the console. The native makes an SH-2 DMAC transfer whole when it starts (docs/decisions.md); on a console, a line of the destination read while a long copy is still running would be cached with what memory had then, and slDMAWait wouldn't take it out. What src_buf held after the round-1 calls (the case did not print it).

## `slDMAWait`

`void slDMAWait(void)`

After slDMACopy(src, dst, 8) and slDMAWait(), dst held src's 8 bytes, 1234 5678 9ABC DEF0.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDMAWait()`.
- wrote through its pointer (out1): 123456789ABCDEF0

With 32768 bytes copied by slDMACopy, dst held all of them before slDMAWait on the native, and slDMAWait changed nothing in it.

Measured (round 9): native emulator, commit 1129befd, Sega's SGL: [`records/misc9.txt`](records/misc9.txt) (#250), its slDMACopy lines.

It purges nothing (#981): a block read through the cache after slDMACopy's return and then changed in memory still reads old after slDMAWait, all 128 of its longwords, in the 12 calls of [`records/dma_purge.txt`](records/dma_purge.txt) that look.

//? Not shown: what the wait waits for on the console, where the copy takes its time (see slDMACopy).

## `slDynamicFrame`

`bool slDynamicFrame(uint16_t)`

Turns the dynamic frame on (ON) or off (OFF): with it on a frame lasts until the VDP1 has ended the list before, instead of a fixed number of V-blank-outs. What it changes in each V-blank-out is in "What FBCR gets at each V-blank-out", at the head of this file. A negative third argument of slInitSystem turns it on, and slDynamicFrame(OFF) takes that back; a positive one leaves it off, and slDynamicFrame(ON) turns it on, with SynchConst as it is. With interlace it changes nothing.

What the call itself does (#1206):

- ON, without interlace, reads EDSR. With CEF at 1 it returns with nothing written. With CEF at 0, the VDP1 still drawing, it writes 0003 to FBCR once and returns only when it reads CEF at 1. The write changes the frame at the next V-blank-out, so the drawing is cut and the VDP1 begins the same list again: a list that takes between 8 and 9 frames kept the call waiting for 8 or 9 V-blank-outs. While it waits, every V-blank-in finds SynchCount at 3, and the V-blank-outs write nothing and send no list; after it, SynchCount goes on from SynchConst - 1.
- ON with interlace and OFF in either read and write no VDP1 register and don't wait.

**ON can leave the program waiting for ever.** With SynchConst 1 and the dynamic frame off, FBCR is left at 0000, where the VDP1 changes frame, and begins its list again, at every field. A slDynamicFrame(ON) called right after the slSynch that sent a list longer than a field still reads the CEF of the list before, 1, and writes nothing: FBCR stays at 0000, the long list is cut at every field and never ends, CEF is never 1 again, and the next slSynch doesn't return (85 V-blank-outs watched, to the end of the trace). The same call a little later, once EDSR shows the VDP1 drawing, writes its 0003 and the program goes on; with SynchConst 2 FBCR is left at 0003 and the call right after slSynch does no harm.

Measured (#1206): native emulator, chevoz a9ed3799, Sega's SGL: [`records/synch_fbcr.txt`](records/synch_fbcr.txt), its last part for the call. //? Not measured on the console, where the time EDSR takes to show the new list decides how long the bad moment lasts.

Both calls, slDynamicFrame(ON) then slDynamicFrame(OFF), returned 1, and the dump showed no difference from the control.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slDynamicFrame(ON)`; `slDynamicFrame(OFF)`.
- returned (ret1): 00000001
- returned (ret2): 00000001

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slDynamicFrame(ON)`: printed ret1=00000001
- `slDynamicFrame(0)`: printed ret1=00000001
- `slDynamicFrame(0x1)`: printed ret1=00000001
- `slDynamicFrame(0x2)`: printed ret1=00000001
- `slDynamicFrame(0x4)`: printed ret1=00000001
- `slDynamicFrame(0x8)`: printed ret1=00000001
- `slDynamicFrame(0x10)`: printed ret1=00000001
- `slDynamicFrame(0x20)`: printed ret1=00000001
- `slDynamicFrame(0x40)`: printed ret1=00000001
- `slDynamicFrame(0x80)`: printed ret1=00000001
- `slDynamicFrame(0x100)`: printed ret1=00000001
- `slDynamicFrame(0x200)`: printed ret1=00000001
- `slDynamicFrame(0x400)`: printed ret1=00000001
- `slDynamicFrame(0x800)`: printed ret1=00000001
- `slDynamicFrame(0x1000)`: printed ret1=00000001
- `slDynamicFrame(0x2000)`: printed ret1=00000001
- `slDynamicFrame(0x4000)`: printed ret1=00000001
- `slDynamicFrame(0x8000)`: printed ret1=00000001

Argument 1, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

//? Not measured: values outside the sweep, and arguments swept together.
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

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slInitSystem(TV_640x480, &probe_tex, 3)`: TVMD 81D2, SPCTL 000C
- `slInitSystem(0, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x1, &probe_tex, 3)`: TVMD 8110
- `slInitSystem(0x2, &probe_tex, 3)`: TVMD 8120
- `slInitSystem(0x4, &probe_tex, 3)`: TVMD 8101
- `slInitSystem(0x8, &probe_tex, 3)`: TVMD 8102, SPCTL 000C
- `slInitSystem(0x10, &probe_tex, 3)`: TVMD 81C0
- `slInitSystem(0x20, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x40, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x80, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x100, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x200, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x400, &probe_tex, 3)`: no VDP2 register differs
- `slInitSystem(0x800, &probe_tex, 3)`: no VDP2 register differs
- the probe stopped after variant 13: the variants from 14 on left no record

Argument 1, bit by bit against 0 (the register bits that change): bit 0: TVMD 0010; bit 1: TVMD 0020; bit 2: TVMD 0001; bit 3: TVMD 0002, SPCTL 002F; bit 4: TVMD 00C0; no register bit changes for bits 5, 6, 7, 8, 9, 10, 11.

When: 8 of 8 variants wrote VDP2 during the call; the others in the transfer after V-blank-in.

The state slInitSystem and the frames leave, for TV_320x224, TV_320x240, TV_320x256 and TV_704x480, is in "The state slInitSystem and the frames leave" at the head of this file (#255): every VDP2 register, the VDP1 command tables, what VDP1 VRAM, VDP2 VRAM and color RAM hold, the writes to VDP1, the SCU and the SMPC, and one frame. The four VDP2 VRAM bytes above are in the 224 bytes at 0x25E3FF00 that slInitSystem fills; RPTAU and RPTAL hold 0001 FF80 after it. The texture table is kept as an address and must be on a multiple of 4; the third argument n makes each slSynch last n V-blank-ins.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: what the first two calls (TV_640x480, TV_320x240) left before the third replaced it.

## `slIntBackCancel`

`bool slIntBackCancel(void)`

Stops SGL's INTBACK of every frame, and returns 0. From the next frame on SGL writes none of its registers (IREG0 to IREG2 and COMREG), so the peripherals aren't read, slCheckIntBackSet gives 0, the port functions change the ports and slRequestCommand sends its command in the call. It writes no SMPC register itself. Calling it again changes nothing and returns 0 too. slRequestCommand(SMPC_GETPER, SMPC_NO_WAIT), or SMPC_GETSTS (#948), starts INTBACK again: from the next frame on COMREG gets 10, and slCheckIntBackSet gives FFFFFFFF.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 4 calls in [`records/smpc_ports.txt`](records/smpc_ports.txt): after each one, the INTBACK of the 3 frames after it, which the same steps without the calls have, doesn't come, nor in any step after it.

//? Not measured: the call with an INTBACK that has already started. Nothing on the console.

## `slIntFunction`

`void slIntFunction(void (*) (void))`

Sets the function SGL calls in every V-blank-in, from its V-blank-in interrupt, whether the program calls slSynch or not. Another call replaces it, and with NULL there is none.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL; the function counts its calls, reads TVSTAT and SR, and reads the SCU's version register as a mark in the native's --events:
- None when slIntFunction returned, and one more after each of the 5 slSynch that followed (with slInitSystem's third argument at 1). In a loop of 400,000 turns without slSynch it was called 7 more times.
- Inside it TVSTAT's V-blank bit is 1 and SR's interrupt mask is 0, so the CPU takes any interrupt that reaches it, but the SCU lets through only its three DMA ends meanwhile (IMS is FFFFF1FF, see below). Its marks fall 265 to 378 cycles after the V-blank-in interrupt, in 16 calls.
- After a second slIntFunction the first function wasn't called again, and the second one was, once for each of 4 slSynch. After slIntFunction(NULL), neither was called again in 4 slSynch.

**A function set before slInitSystem is lost (#562).** With slIntFunction called before slInitSystem, the function wasn't called in slInitSystem, nor in the 8 slSynch after it, nor in 4 more; the same function given again later was called once for each of 4 slSynch.

**Its place in SGL's V-blank-in work.** The interrupt, SGL's transfer of the VDP2 registers (its 144 writes end 155 to 184 cycles after the interrupt), then the function, then the rest of SGL's work:
- SR's interrupt mask, 0 in the function, goes to 15; then come IMS 00000080 and IST 00000080, with the mask still at 15; and only then does the mask go back to 0 (#562: SR read at every write to the SCU's IMS and IST, in 11 fields with a function and without one).
- These two writes don't depend on the function: they are made in every V-blank-in SGL does its frame's work in, with a function, without one and after slIntFunction(NULL) (#562: one IST 00000080 in each of 49 fields, 45 of them with no function). With slInitSystem's third argument at 2 that is one V-blank-in of every 2; in the other one there is no IST write, no VDP2 transfer and no SMPC command, but the function is called all the same (18 fields of each kind): 12 times in 6 slSynch.
- They come 331 to 339 cycles after the function's end with the third argument at 1, 277 to 284 with it at 2, or 8813 to 9103 cycles after the interrupt when the function has ended before that. Then the INTBACK (SF, IREG2 to IREG0 and COMREG), 2669 to 2925 cycles after them, or 3323 to 3588 when the V-blank-out interrupt comes in between.

**A function may last past the V-blank-out, but not a whole field (#1000).** From the V-blank-in interrupt until the IMS write after the function the SCU's IMS is FFFFF1FF (SCU manual 3.5, p. 57: a 1 masks, and bit 1 is the V-blank-out), so a V-blank-out that comes during the function is held. The IMS write lets it through to the CPU, whose mask is at 15; the IST write that follows doesn't take it back; and the interrupt is taken when the mask goes to 0, 9 cycles after the IST write. The program goes on: a call for each slSynch. In TV_320x224, where the V-blank-out interrupt comes 64904 cycles after the V-blank-in one:
- a function that ended 1328 cycles or less after the interrupt: the INTBACK 52994 to 53395 cycles before V-BLANK-OUT, about where it is without a function (84 of 84 fields);
- one that ended 58819 to 58852 cycles after it: the INTBACK 2788 to 2897 before V-BLANK-OUT, and the V-blank-out at its time (6 of 6); 62871 to 62888 after it: the V-blank-out at its time, and the INTBACK 1627 to 1815 after it (6 of 6);
- one that ended 64888 to 64906 cycles after it, just before V-BLANK-OUT or just past it: the V-blank-out interrupt 340 to 348 cycles after the function's end, and the INTBACK 3784 to 3929 after V-BLANK-OUT (6 of 6);
- one that ended past V-BLANK-OUT, 68909 to 68942 or 121393 to 121410 cycles after the interrupt: the V-blank-out interrupt 286 to 348 cycles after its end, the INTBACK 7726 to 7867 or 60285 to 60348 cycles after V-BLANK-OUT, and the level-1 DMA in every field (18 of 18). With the third argument at 2, in the V-blank-ins without SGL's frame work, the V-blank-out interrupt 306 to 314 cycles after its end (6 of 6);
- one longer than a field (807,000 cycles) stops the program: the next V-blank-in is taken as soon as the function ends, so main never runs again and slSynch never returns.

Every field had exactly one INTBACK, with a function or without it, but for that last case and for the fields the third argument at 2 leaves without one.

Measured (#250, taken again for #1000 and #562): native emulator, chevoz cad81ca2, Sega's SGL, TV_320x224: one program a run, with its function's marks, SGL's V-blank interrupts and its chip writes from --events ([`records/intf.txt`](records/intf.txt)); the V-blank-ins with no function are of two programs of four 4-slSynch steps. Controls: the LOOPS_MID 6400 and 6800 programs with one data byte off, so that they never call slIntFunction, print none of the steps; the program that doesn't call slIntFunction before slInitSystem prints the same as the one that does.

**What the records said before, and why.** Rounds 9 and sdk01-r9 (#250, #827) read on natives of 5 to 16-12-2026 that a function ending past the V-blank-out stopped the program, with no V-blank-out taken any more. Those natives took a request back from the CPU when IST was written with 0 on its bit. The console doesn't: a request the SCU has passed to the CPU is taken after such a write (cheviman/saturn-fullset#780, `sdk/tests/scu_mask_chg`, timer 0, 4 of 4), and the native has followed it since (cheviman/saturn-chevoz#280). SGL's writes are the same in both; that the program goes on is what the console's rule gives.

//? Not measured: on the console, with SGL. Every cycle count above is the native's timing, and so is which LOOPS_MID ends before or past V-BLANK-OUT (#839 showed that the native's INTBACK timing wasn't the console's); what doesn't hang on it is the order seen in every field: the function, the mask at 15, the IMS and IST writes, the mask at 0, a held V-blank-out, then the INTBACK. On this native: not the other resolutions, where V-BLANK-OUT falls elsewhere.

## `slSlaveFunc`

`void slSlaveFunc(void (*) (void *), void *)`

Runs the function on the slave SH-2, with the second argument as its argument, and returns without waiting for it. The functions run in the order they were given, one after another. slSynch waits until the slave has run all of them.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL; the functions write what they read in uncached memory:
- BCR1's bit 15 (1 on the slave: docs/decisions.md has 03F1 and 83F1 for the two CPUs) was 1 in the function and 0 in main, and its argument was the one given (1234H). A function that does nothing else had already run when the master read its flag, right after the call returned.
- Three calls in a row ran three times, with 1, 2 and 3 as their arguments, in that order. A loop of 20000 turns and then another function: both ran, and the second one had its argument.
- A function with a loop of 200000 turns hadn't finished when the call returned, and it had when the slSynch after it returned. The same with 20000 turns.

//? Not measured: how many functions can wait, what drawing calls given to the slave after it do (slPutPolygonS), a function that calls SGL, and the slave's cache: what the function writes in cached memory, and what it reads there of the master's.

## `slSynch`

`void slSynch(void)`

Waits for the end of the frame, and also for the slave's functions. It returns 744 to 787 master cycles after a V-blank-out, after as many V-blank-ins as slInitSystem's third argument says (1, 2 and 3 checked; -1 and -2 gave 1 and 2 without slDynamicFrame). What one frame writes, from V-blank-in to the next one, is in "One frame with nothing drawn", at the head of this file. It also waits for the functions given to slSlaveFunc before it: one that takes several frames had finished when slSynch returned.

Measured (#255): native emulator, the --events traces of "slSynch and slInitSystem's third argument", at the head of this file. The round-1 case, three calls of slSynch against the same program without them, changed nothing in the dumps at frame 1200.

Measured (#250): native emulator, commit 31809f2a: the slave's function in slSlaveFunc's record.

**When a frame's list goes to the VDP1 (#18, #550).** Every slSynch leaves its frame's list waiting, in place of the one that waited, whether it waits for a V-blank or returns at once. The list goes at the next V-blank-out that finds SynchCount (above) at 0 or less, before taking its 1 from it, and at no other; with the dynamic frame on (a negative third argument, or slDynamicFrame(ON)) that V-blank-out must also find that the VDP1 has ended the list before ("What FBCR gets at each V-blank-out", at the head of this file, #1206). So, with it off:

- A slSynch that waits returns after the V-blank-out that sent its own list, the last one it waits for: with SynchConst 2 the one in the middle sends nothing and doesn't change VDP1's frame.
- Where SynchCount is below 0, the slSynch calls after a late frame return at once, with no V-blank-in. When the next slSynch comes before the V-blank-out that would send it, the list of the one that returned is never in VDP1 VRAM.
- When a V-blank-out falls between a slSynch that returned at once and the next slSynch, what that slSynch left in SynchCount decides. At 0 or less, that V-blank-out sends the list of the slSynch that returned: VDP1's table 3 holds that frame's command from there on, with the program still at the next frame. At 1 it sends nothing, and the V-blank-out after it does, if no slSynch comes before; at 2, neither. What the program has drawn since that slSynch isn't in the list, the V-blank-in before the V-blank-out changes nothing in the table, and a V-blank-out after the one that sent it changes nothing more.

Measured (#550): native emulator, chevoz a9ed3799, Sega's SGL: [`records/synch_late.txt`](records/synch_late.txt), ten programs with SynchConst 1, 2 or 3, a sprite in every frame with the frame's number as its color, and one frame of every 15 made 2 to 9 V-blank-ins late, its slSynch called in the vertical blank or in the active display and leaving SynchCount from -5 to 2. After the late slSynch the program waits in one of six ways, for none, one or two V-blank-outs or for a V-blank-in alone, with the next frame's sprite already drawn or not. The rule gives the table at all 1132 marks (after each slSynch, where the table changes during the wait, and after it). Broken copies miss: only a slSynch that waits sends its list, 120; any V-blank-out sends it, whatever SynchCount holds, 10; the V-blank-out that finds SynchCount at 1 or less, 7; the V-blank-in, 15. The control is the case with no V-blank-out in between: there the late frame's list is never in the table. In a trace of 77 V-blank-outs of the first program, the 40 that write 0003 to VDP1's FBCR start the level-1 DMA ("One frame with nothing drawn", at the head of this file), and the 37 that write 0002 don't: those are the ones in the middle of a slSynch, and a frame that runs late has the first kind one after another.

Measured (#18): with SynchConst 2 and a frame made 5 V-blank-ins late, the late frame's own slSynch and the next one returned at once (SynchCount -1, then 1), table 3 still held the list of the frame before the late one after both, and after the next slSynch, which waited one V-blank-in, it held that slSynch's own list: of the lists 10A, 10B and 10C, only 10C was ever in VRAM. The same with the second late frame. With SynchConst 1 no slSynch returned at once, and every frame's list was in VRAM after its slSynch, the late one's included. So a list waiting for a V-blank is replaced by the next slSynch's when that one comes before the V-blank. (One slSetSprite in every frame of 40, its color the frame's number, two frames made late on purpose by a loop that counts V-blank-ins with slIntFunction; after each slSynch: SynchCount, the V-blank-ins counted, VCNT and tables 3 and 4. Native emulator, commit 1129befd, Sega's SGL.)

//? Not measured: what the wait for the slave does to the number of frames when the slave's function takes longer than one; a V-blank-out that comes while the slave still makes the polygons of the list that waits (synch_late.txt's frames have one sprite); and on the console.

## `slTransferEntry`

`bool slTransferEntry(void *, void *, uint16_t)`

Adds one copy to the frame's transfer list, which SGL hands to the SCU at the next V-blank-in: the first argument is the source, the second the destination, the third the byte count. It returns true while the frame's list has room for it, 20 copies, and false from the frame's 21st call on, and for a count of 0 (it writes nothing then). The list is the SCU's indirect DMA table at `TransList` ("The system area: the transfer list and the master's stack", above): each call that returns true writes the next 12 bytes there, the count (zero-extended to a longword), the destination and the source, each as it was given, sets bit 31 of its own source and clears it in the transfer before, so the last one always ends the table. The list starts again at `TransList` in the next frame.

- **When and by what it is copied.** By the SCU's level-2 DMA, in indirect mode, which SGL starts from its V-blank-in interrupt, right after its writes of the VDP2 registers: D2EN 0, D2W the address of `TransList` (the table's address, in indirect mode), D2AD 0101 (the read address goes on 4 bytes, the write address 2), D2MD 01000007 (indirect, started by the enable bit), and D2EN 0101 (enable and start). The level-2 end interrupt (vector 49H) follows. A frame with no call writes no level-2 register. So a list made during a frame is copied at the V-blank-in its slSynch waits for. In master cycles from the V-blank-in interrupt: D2EN 0101 at 299 to 322; one copy of 4 bytes to two VDP2 registers the display wasn't using (LCTA) arrived at 315, 2 cycles after D2EN, and the end interrupt came at 305 to 363 with 1, 3 and 20 copies of 4 bytes. The level-1 DMA SGL starts after every V-blank-out, indirect too, is another transfer of its own, with and without a list. On the console a list whose entries read VDP2's counters (EXTEN, which latches them, then VCNT and HCNT) read line 226, two lines past the V-blank-in's first (224 with TV_320x224), where the native read 224; and HCNT 870 and 872, a value whose bit 0 carries no count in this mode (ST-058-R2 p. 23, Table 2.3), where the native read 170 to 192.
- **slSynch doesn't wait for the copy.** It returns after the V-blank-out, some 67000 cycles after the V-blank-in, and a short list is long in its destinations by then; a long one may not be. One copy of 65532 bytes ended 33107 cycles after the V-blank-in, before the V-blank-out (66612 on that native). Four of them ended at 131393, past the V-blank-out and 63918 cycles after slSynch had returned (at 67475): right after slSynch only two of the four destinations held their last longword, and all four did a frame later. The level-1 transfer SGL starts after the V-blank-out waited on the native until the level-2 copy was over (its end interrupt came 54 cycles after level 2's).
- **A refused call writes nothing.** With 21, 22 and 25 calls in a frame, each with its own source, destination and count, the list's 240 bytes and the 12 after them held the 20-call list byte for byte before slSynch and after it, the 20 copies arrived, and the refused calls' destinations kept their guard bytes. The copy leaves the list as it was.
- **Counts and addresses are not checked.** Counts 1 to 8 and 12, and sources and destinations 1, 2 and 3 bytes past a longword, all returned true and were stored as given, and the native copied exactly the bytes asked for, from work RAM-H to VDP2 VRAM and from VDP2 VRAM to work RAM-H, the bytes around the destination untouched. The write address goes on 2 bytes for every entry, work RAM-H included, where the SCU manual asks for 4 (010B) for any destination off the A-bus and the B-bus (Table 3.3 and p. 43). The console agrees for VDP2 VRAM as the destination: every count and offset, the 20 entries of 4 to 10 bytes and the first 16 KB of 65532 bytes from work RAM-H arrived as on the native. Not for work RAM-H: from VDP2 VRAM, 1 to 4 bytes arrived right, and with 5 to 8 the bytes past the fourth landed on the destination's first longword, over the first four, while the longword after it kept its guard (8 bytes left only the source's bytes 4 to 7 there). That is what a destination that goes on 2 bytes a longword, each longword written at its address rounded down to 4, gives: the CRCs of all four counts match it, and none of 255 other ways of copying that were tried. So on the console a copy of more than 4 bytes into work RAM-H doesn't arrive whole.
- **A count of 0 is refused.** It returns false and writes nothing: the list, filled with a pattern before the call, kept it whole; the next call, with a count of 4, took the first entry; and two 0-byte calls among 21 valid ones left 20 true, so they took no room. Their destinations kept their guard bytes.

Measured (#772): native emulator (the build #746's runs used, at 2909b5a0), Sega's SGL 3.02j linked as SaturnRingLib links it, BIOS 1.01a (U), TV_320x224; case x772, one program a part, results through the SCI. The time and the level from the native's --events: in one program, frames of 0, 1, 3, 20 and 0 calls, each frame marked by reads of the SCU's version register; the level-2 registers are written only in the frames with calls. The refused calls against the 20-call frame of the same program; the counts and addresses one copy a frame into 32 guard bytes. The 0-byte calls against a list filled with 5A5A5A5A before them; the long copies with marks right before slSynch and right after it returns, and the last longword of each destination read at once. The console: case c773 ("The system area", above), discs A and B, with the 20 calls, the 21st, the 0-byte call and the long copy checked as above, the 33 copies of the counts and addresses as a CRC-16 of the 32 bytes around each destination, and a last list that reads VDP2's counters; both discs gave the same answers there but HCNT, and the 20-entry limit, the refused call (the list kept byte for byte, its destination untouched), the 0-byte call and the long copy (its first 16 KB) came out as on the native.

//? Not measured: the console: which of the two DMA levels it runs first when the list's copy outlasts the V-blank; work RAM-H as the destination with more than 8 bytes, or 1 to 3 bytes past a longword (what the console does above predicts them; not run), and the A-bus as either end; the bytes for 5 to 8 into work RAM-H are known from their CRCs, not read one by one. An entry whose pair of addresses the SCU refuses (work RAM-H to work RAM-H, work RAM-L at either end: in indirect mode it holds the SCU and the master, docs/decisions.md, #286), which nothing tried here suggests slTransferEntry would turn down, was not run. Nor a list made in a frame whose slSynch returns at once (slSynch, #18).

## `slTVOff`

`void slTVOff(void)`

Turns the display off in the call itself: it writes TVMD with bit 15 (DISP) at 0 (8100 becomes 0100 with slInitSystem's TV_320x224), and SGL's transfer after each V-blank-in writes the same value from then on. With the display already off it writes TVMD again. Nothing else in VDP1 VRAM, VDP2 VRAM, color RAM or the VDP2 registers changes.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slTVOff()`.
- VDP2 TVMD: 8100 to 0100

Measured (#250): native emulator, commit 31809f2a, Sega's SGL, TV_320x224, the chip-register events of 9 steps, each with its calls between two marks and three slSynch after them, against the same steps without the calls: slTVOff, slTVOn, slTVOn, slTVOff, slTVOff, slTVOn, then slTVOff and slTVOn together, slTVOn and slTVOff together, and slTVOn. Each slTVOff has one write of 0100 to TVMD (0x25F80000) inside the call, and the three transfers after it, 163 to 171 cycles after each V-blank-in, write 0100. slTVOn has no write inside the call, and the three transfers after it write 8100. The last call before a transfer decides its value: slTVOff and slTVOn together gave 0100 inside the call and then 8100.

//? Not measured: other resolutions, and on the console. The native gives no frame image with the display off (#249), so only the registers were compared.

## `slTVOn`

`void slTVOn(void)`

Turns the display on from the next V-blank on: it writes nothing in the call, and SGL's transfer after each V-blank-in writes TVMD with bit 15 (DISP) at 1 from then on (0100 becomes 8100 with slInitSystem's TV_320x224). With the display already on, as slInitSystem leaves it, nothing changes.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL, TV_320x224: the steps of slTVOff's record, where slTVOn is measured with the display off (two steps) and on (two steps), and right after and right before a slTVOff.

//? Not measured: other resolutions, and on the console.

## `SYS_CheckTrack`

`void SYS_CheckTrack(int32_t)`

Checks that the disc has the CD-DA track given. It ends the file transfer that may be going on (commands 75H and 06H), and then reads the disc's table of contents (02H, and 06H to end it). When the track is there, it moves the pickup to it (command 11H, with the track in CR2's high byte and index 0) and returns. When it isn't, it leaves for the BIOS's CD player, as SYS_Exit does: its commands go on with 00H, 04H and 75H, and it doesn't return.

Measured (#251): native emulator, commit 31809f2a, BIOS 1.01a (U), Sega's SYS with CDC linked: one program for each case, with the CD block's commands from the native's events between a mark before the call and one after it. With CDC's disc (tracks 2 and 3 are audio), track 2 returned after 1,741,614 cycles, with 1100 0200 0000 0000 as its last command, and the program went on. Track 5, which isn't on it, didn't return. Tracks 1 (data) and 2 on a disc with only its data track didn't either. The commands of the three that didn't return are the same, and at the end of two of them, the ones on the data disc, the picture is the BIOS's CD player.

//? Not measured: whether a data track that is on the disc counts as there (1 is the only one tried, on a disc with nothing else), the other arguments, and whether the drive is still paused when the call returns. Nothing on the console.

## `SYS_Exit`

`void SYS_Exit(int32_t)`

Leaves the program for the BIOS's CD player, and doesn't come back. 0 and 1 end in the same picture. The call starts by writing 0BE1 to HIRQ; its first commands to the CD block are then 00H, 04H (CDC_CdInit with zeros) and 75H.

Measured (#251): native emulator, commit 31809f2a, BIOS 1.01a (U), Sega's SYS (SEGA_SYS.A) with CDC (LIBCD.A) linked: one program for each argument. Between the mark before the call and the end of the run (frame 1300, over 600 frames after it) nothing after the call ran, and the last picture was the BIOS's CD player. The two arguments' pictures are equal.

//? Not measured: the rest of what it does before the BIOS runs (it leaves the flag of the next part as it finds it), other arguments, and what the argument means to the BIOS. Nothing on the console.

### The state the BIOS's CD player is entered in (#1205)

The player is entered by a call to the address that the BIOS's table holds at 0600026CH, the one Janus's bios_cd_player_execute() reads. That call alone is enough: a program that sent no command to the CD block before it gets the player too. It puts most of the machine in order itself, so few things have to be right at the call:

| what | value at the call | when it isn't |
|---|---|---|
| work RAM high, 060002D0H to 060002FFH and 06000D00H to 06000D7FH | as the BIOS left it | the player never shows: the master ends in an exception. Each block was zeroed on its own |
| the master's input capture flag, bit 7 of FTCSR (FFFFFE11H) | either, by the SH7604's manual; 0 on an emulator that keeps the FRT's registers through the standby mode | on that emulator the screen stays black: the player opens that interrupt after its clock change, and the master takes it again and again |

**The flag, and why it isn't a condition of the player.** A write to 21800000H sets it, which is how a slave tells the master that it is done. The player changes the clock to the 320 mode's, and for that the master sleeps from about 0.6 to 6.6 frames after the call. SBYCR (FFFFFE91H) reads 80H during that sleep, so it is the standby mode, and in it every register of the FRT goes back to its initial value (SH7604 hardware manual, 14.4.1 and table 14.3, pp. 389-390): FTCSR to 00H, the flag with it. The slave is off from that change on (SMPC manual ST-169-R1, CKCHG320, p. 31), so nothing sets it again. An SGL program gets to SYS_Exit with the flag at 0, after a slSlaveFunc job too. saturn-chevoz f3ef7547 has no standby mode and keeps the flag, and that is where its black screen comes from (cheviman/saturn-chevoz#387).

A program that has to leave on such an emulator too stops the slave first (SSHOFF) and then clears the flag: a read of FTCSR, and a write with bit 7 at 0. The order matters. A slave that writes 21800000H all the time and is stopped after the flag is cleared leaves the screen black, and so does one left running: the program's own interrupts are still served for the first tenths of a frame, and OutRunners' had its slave set the flag 0.39 frames after the call.

**What doesn't matter.** Each of these was put in place on its own right before the call, and the player showed:

  - The master: its interrupt mask at 0 and at 15; VBR in the program's memory; the stack in low work RAM and at the end of high work RAM; the cache off and with two ways; the call made from inside the V-blank-in interrupt; the FRT's overflow and compare flags set with their interrupts on; the WDT counting, and its interval flag set; the DMAC's end flag, DIVU's overflow and the SCI's empty transmitter, each with its interrupt on.
  - The slave: waiting for work, in an endless loop, or off.
  - The SCU: IMS with every source masked and with none; the timers on; a level 0 DMA waiting for a V-blank or an H-blank; the DSP in an endless loop.
  - The VDP1: a manual change with no plot, TVMR at 1, the drawing stopped, VRAM filled with FFH.
  - The VDP2: 352 dots with the 320 mode's clock, 704 by 480 interlaced, the display off, color RAM modes 1 and 2, a color offset to black, the registers from 20H to 11EH at FFFFH, VRAM and color RAM filled with FFH.
  - The SMPC: the sound CPU off or on, the reset button disabled, the pads in the direct mode. The 352 mode's clock, when it was set through the BIOS's routine.
  - The CD block: just initialized, a play whose sectors nobody takes, the buffer full, a data transfer or a table of contents asked for and not ended, HIRQ's mask at 0; the drive paused or on standby; the lid opened right before the call or right after it.
  - Memory: low work RAM and sound RAM filled, high work RAM filled from the program's end on, and 06000000H to 060002CFH (but the address at 0600026CH), 06000300H to 06000CFFH and 06000D80H to 06001DFFH zeroed, in blocks.

**What the player does to the machine**, in frames from the call: HIRQ's mask to 0 at once; its own commands to the CD block from 0.2 on; the clock change from 0.6 to 6.6, with the display off after it; the SCU's sources masked, the VDP1's TVMR and FBCR at 0 and PTMR at 2 by 18.2; the sound CPU off at 22. It writes over low work RAM from between the 5th and the 8th frame, and by the 30th nearly all of both work RAMs and sound RAM: nothing of the program can be counted on after the call.

Measured (#1205): native emulator, saturn-chevoz f3ef7547, BIOS 1.01a (U). A small Janus program puts one thing out of place and calls the player; the verdict is the picture 400 frames later against the player's, with the same program and nothing out of place as the control. The processor's registers were read back right before the call, and the chips' writes in the trace. The memory blocks were read back in two cases only. OutRunners, a whole game, was made to leave at frames 2050, 2600 and 3300: black in the three as it is, and the player in the three with the slave stopped and the flag cleared. The flag's cause was tried on a copy of the emulator where the standby mode does to the FRT what the manual says, and nothing else: the small program, SYS_Exit(0) and OutRunners in the same three moments go from black to the player with no change of theirs. The flag set, cleared, and the control were repeated on eight more BIOS versions (1.00a U, 1.00 J, 1.01 J, the European one, V-Saturn 1.01, Hi-Saturn 1.01 and 1.02, and Game Navi 1.03), with the same results.

//? Not measured on the console: that the flag reads 0 after the BIOS's clock change (the manual says so, and no probe has read it), and that the player shows with it set. Not measured either: two of these things out of place at once, but for what OutRunners has; the two memory blocks on the other BIOS versions, and which bytes of them count; a PAL program; an MPEG card or a cartridge in place.
