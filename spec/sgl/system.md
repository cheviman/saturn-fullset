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
- table 3 (0x25C00060): END: CMDCTRL 8000, CMDLINK 0600, CMDPMOD 92F4, CMDCOLR 0600, CMDSRCA 92F0; CMDSIZE to CMDGRDA (0x6A-0x7D) hold addresses of SGL's own link, which this file doesn't give

Past the END command (table 3) the VDP1 reads nothing (ST-013-R3, END). Its other words are not constant: between the plain control and the traced run (0x20 bytes longer) the words at +64, +68, +7C each grew by 0x20, the low halves of work RAM addresses (0600xxxx), so they follow the program's own layout. With the frame count -1 (fm1) table 3's words past END differ again (0x60-0x9D).

- m240tex: table 0: CMDYC 00DF to 00EF; table 1: CMDYC 00DF to 00EF; table 2: CMDYA 0070 to 0078.
- m256: table 0: CMDYC 00DF to 00FF; table 1: CMDYC 00DF to 00FF; table 2: CMDYA 0070 to 0080.
- m704: table 0: CMDXC 013F to 02BF, CMDYC 00DF to 01DF; table 1: CMDXC 013F to 02BF, CMDYC 00DF to 01DF; table 2: CMDXA 00A0 to 0160, CMDYA 0070 to 00F0.

Beyond the tables, slInitSystem (pre224 to init224) wrote VDP1 VRAM only at 0x25C7FF08-0x25C7FFFF (248 bytes). The 256 bytes at 0x25C7FF00 are 32 groups of 4 words, group k holding k times 0421 (k = 0 to 31, so 0000 to 7FFF: the 32 greys of RGB 5:5:5); the script checked every word.
Everything else in VDP1 VRAM is what the BIOS left (pre224): 283873 non-zero bytes, SHA-256 of the whole 512 KB e2aa591926956a45... before, 3512b39269059c32... in m224. //? Whether the frame buffer areas the BIOS drew matter to a program is not measured: SGL never erases VRAM outside its tables.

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

slInitSystem wrote color RAM only at 0x25F00002, 30 bytes, the 15 words after the first one: FFFF; a grey, bit 15 and 13 in each of blue (bits 14 to 10), green (bits 9 to 5) and red (bits 4 to 0); 12 blues, bit 15 and blue 9, 11, 13 and so on up to 31, green and red 0; FFFF. What those words held before the call is what the boot left, and isn't SGL's; the rest (2324 non-zero bytes in all) is the BIOS's, SHA-256 of the 4 KB 3c7555f446b2af5c... in m224. The frames change nothing; the other resolutions leave the same.

### What slInitSystem writes to the chips' registers

From the --events trace of m224, between the marks around the call (1832253 master cycles; 5 V-blank-ins pass inside it). By chip, in order:

- VDP1: VDP1 TVMR 0000, VDP1 FBCR 0000, VDP1 PTMR 0002, VDP1 EWDR 0000, VDP1 EWLR 0000, VDP1 EWRR 58FF, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000, VDP1 FBCR 0000
- SCU: SCU IMS FFFFF17C, SCU IST FFFFF17C, SCU IMS FFFFF9FF, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C, SCU IMS FFFFF1FF, SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001, SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080, SCU IMS FFFFF17C, SCU IMS FFFFF1FC, SCU IMS FFFFF17C, SCU IMS FFFFF1FE, SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101, SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C
- SMPC: SMPC DDR1 00, SMPC DDR2 00, SMPC IOSEL 00, SMPC IOSEL 00, SMPC EXLE 00, SMPC EXLE 00, SMPC SF 01, SMPC COMREG 19, SMPC SF 01, SMPC COMREG 03, SMPC SF 01, SMPC COMREG 02, SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 01, SMPC COMREG 10, SMPC IREG0 80, SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 00, SMPC COMREG 10, SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 00, SMPC COMREG 10
- MINIT: MINIT 6508, MINIT FFFF, MINIT 650C, MINIT 6500, MINIT 6504, MINIT 6500, MINIT 6504, MINIT 6500, MINIT 6504, MINIT 6500
- VDP2: 720 writes; the values they leave are the init224 registers above.
- interrupts taken during the call: V-blank-in 5, V-blank-out 5, level-0 DMA end 1, H-blank-in 6, sprite draw end 4, level-1 DMA end 4, system manager 4

SMPC commands slInitSystem sends (ST-169-R1 Table 2.2 names; the IREGs written before each): RESENAB; SSHOFF; SSHON; INTBACK (IREG0 01, IREG1 08, IREG2 F0); INTBACK (IREG0 00, IREG1 08, IREG2 F0); INTBACK (IREG0 00, IREG1 08, IREG2 F0).

### One frame with nothing drawn

The last 6 frames of m224 before the dump, each from one V-blank-in to the next, write the same registers with the same values, in the same order (HCNT, VCNT and TVSTAT aside). One of them, in order, the cycles counted from its V-blank-in (449204 master cycles to the next):

- at 0: interrupt, V-blank-in
- at 45: SCU: SCU IMS FFFFF1FF
- at 152: VDP2, 144 writes, offsets 0x000 to 0x11E, each the value the register already holds (the table above)
- at 9032: SCU: SCU IMS 00000080, SCU IST 00000080, SCU AIACK 00000001
- at 9042: interrupt, H-blank-in
- at 9080: interrupt, sprite draw end
- at 9124: SCU: SCU IMS FFFFE080, SCU IMS 00000080, SCU IMS FFFFFFFF, SCU IMS 00000080
- at 10248: interrupt, H-blank-in
- at 10291: SCU: SCU IMS FFFFFFFF, SCU IMS 00000080
- at 11557: SMPC: SMPC SF 01, SMPC IREG2 F0, SMPC IREG1 08, SMPC IREG0 00, SMPC COMREG 10
- at 11647: SCU: SCU IMS FFFFF17C
- at 13664: interrupt, system manager
- at 13707: SCU: SCU IMS FFFFF1FC, SCU IMS FFFFF17C
- at 66612: interrupt, V-blank-out
- at 66656: SCU: SCU IMS FFFFF1FE
- at 66745: VDP1: VDP1 FBCR 0000
- at 66767: SCU: SCU D1EN 00000000, SCU D1W 06058000, SCU D1AD 00000101, SCU D1MD 01000007, SCU D1EN 00000101
- at 66785: interrupt, level-1 DMA end
- at 66829: SCU: SCU IMS FFFFFDFF, SCU IMS FFFFF1FE, SCU IMS FFFFF17C
- at 67125: MINIT: MINIT 6500, MINIT 6504
- reads in the frame: SMPC SR 2 times, SMPC SF once, VDP2 HCNT once, SMPC OREG0 to OREG31 once each

The SCU's interrupt mask (IMS, SCU manual 3.5, a 1 masks): the last value slInitSystem writes is FFFFF17C, and in every frame SGL's handlers change it 15 times and leave FFFFF17C. The DMA it starts in each V-blank-out is level 1 (D1W, D1AD, D1MD, D1EN above). Its read address D1R and count D1C are written nowhere in the trace (frame 600 on), only D1W (06058000, in work RAM), which fits the indirect mode, where the write address register holds the address of the table of transfers (SCU manual, the write address register of 3.1). //? D1MD's mode bit was not read against the manual, and the table (work RAM, which the dump does not hold) is not measured.

SMPC commands in that frame: INTBACK (IREG0 00, IREG1 08, IREG2 F0).

### slSynch and slInitSystem's third argument

Each of the 8 slSynch calls after "case done" is between two marks; what passed between them:

- m224, third argument 1 (TV_320x224): V-blank-ins in each call 1 1 1 1 1 1 1 1; each returned 744 to 760 master cycles after the last V-blank-out.
- m240tex, third argument 1: V-blank-ins in each call 1 1 1 1 1 1 1 1; each returned 746 to 760 master cycles after the last V-blank-out.
- f2, third argument 2: V-blank-ins in each call 2 2 2 2 2 2 2 2; each returned 747 to 766 master cycles after the last V-blank-out.
- f3, third argument 3: V-blank-ins in each call 3 3 3 3 3 3 3 3; each returned 747 to 763 master cycles after the last V-blank-out.
- fm1, third argument -1: V-blank-ins in each call 1 1 1 1 1 1 1 1; each returned 778 to 787 master cycles after the last V-blank-out.
- fm2, third argument -2: V-blank-ins in each call 2 2 2 2 2 2 2 2; each returned 777 to 785 master cycles after the last V-blank-out.

So slSynch returns once the V-blank-out of the frame it waits for has passed (the VDP1 frame change, FBCR, and the level-1 DMA above are done in that V-blank-out), and the third argument n of slInitSystem makes each slSynch last n V-blank-ins (checked for n = 1, 2 and 3). With -1 and -2 (SaturnRingLib passes -1 for SRL_FRAMERATE 0, and calls slDynamicFrame(ON), which these runs do not) each slSynch lasted 1 and 2 V-blank-ins, as 1 and 2 do. //? What a negative argument changes with slDynamicFrame on, or with a frame that draws more than the VDP1 finishes in one frame, is not measured.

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

### What SGL's start does before main

srl_probe has a global constructor, which SaturnRingLib's start file runs after zeroing the BSS and installing the work area, right before it calls `___Start`: it reads the master SH-2's registers and writes a marked word at 17 places (the program's BSS and data, each SGL buffer, the heap's last word, `TransList`, the system area, below and at `MasterStack`, the last word of work RAM, low work RAM at 0x06003F00); main reads the registers again and every word. Measured (native emulator, SCI text at frame 1200):

- R15: 06001FE4 in the constructor (the BIOS's stack, inside the start file's frames), 060FFC00 when main starts (read 060FFB78 after main's own prologue, which takes 0x88 bytes): `MasterStack`.
- SR: 00000001 before, 000000F0 at main: the interrupt mask bits (I3-I0, bits 7-4) are all set, so main starts with every interrupt masked.
- GBR: 00000000 before, 060FFC00 at main. VBR: 06000000 before and at main (unchanged).
- The 17 marked words: all still hold their marks at main: SGL's start clears none of those places.
- Chip registers: between a read of the SCU's version register at the end of the constructor and one at the start of main (134 master cycles apart in the --events trace) there is no access to any chip register: SGL's start sends no SMPC command, starts no slave and sets no interrupt; slInitSystem does that (the traced run printed the same SCI text as the run quoted here).

//? Not measured: how SGL's start reaches main (a jump or a call), and what happens if main returns.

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

So a program sees the IP through the BIOS's boot: its start frame and the memory the BIOS fills. A build meant to give the same frames as one linked with SaturnRingLib's IP.BIN has to boot with that IP.BIN. //? Which header field changes the BIOS's boot (the maker ID, the areas, the peripherals or the IP size) is not separated.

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

From the --events traces (#255, "slSynch and slInitSystem's third argument" at the head of this file): each slSynch returns 744 to 787 master cycles after a V-blank-out, after as many V-blank-ins as slInitSystem's third argument (checked for 1, 2 and 3; -1 and -2 gave 1 and 2 without slDynamicFrame). What one frame writes, from V-blank-in to the next, is listed there.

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
