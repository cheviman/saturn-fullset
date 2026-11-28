<!--
	Name:         scroll.md
	Description:  The behavior of SGL and SBL functions, module scroll (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# VDP2: scroll screens, rotation, color calculation, priorities

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## `sl16MapRA`

`void sl16MapRA(uint8_t *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `sl16MapRA(probe_layout)`.
- VDP2 RAMCTL: 1327 to 1306
- VDP2 MPABRA: 2020 to 0000
- VDP2 MPCDRA: 2020 to 0100
- VDP2 MPEFRA: 2020 to 0101
- VDP2 MPGHRA: 2020 to 0201
- VDP2 MPIJRA: 2020 to 0202
- VDP2 MPKLRA: 2020 to 0302
- VDP2 MPMNRA: 2020 to 0303
- VDP2 MPOPRA: 2020 to 0403

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `sl16MapRB`

`void sl16MapRB(uint8_t *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `sl16MapRB(layout)`.
- VDP2 RAMCTL: 1327 to 1306
- VDP2 MPABRB: 2828 to 0000
- VDP2 MPCDRB: 2828 to 0000
- VDP2 MPEFRB: 2828 to 0101
- VDP2 MPGHRB: 2838 to 0101
- VDP2 MPIJRB: 2828 to 0202
- VDP2 MPKLRB: 2828 to 0202
- VDP2 MPMNRB: 2828 to 0303
- VDP2 MPOPRB: 2828 to 0303
- wrote through its pointer (out1): 000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F202122232425262728292A2B2C2D2E2F...

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `sl1MapRA`

`void sl1MapRA(void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `sl1MapRA(&mapA)`; `sl1MapRA(&mapB)`; `sl1MapRA(&mapC)`.
- VDP2 RAMCTL: 1327 to 1306
- VDP2 MPABRA: 2020 to 0404
- VDP2 MPCDRA: 2020 to 0404
- VDP2 MPEFRA: 2020 to 0404
- VDP2 MPGHRA: 2020 to 0404
- VDP2 MPIJRA: 2020 to 0404
- VDP2 MPKLRA: 2020 to 0404
- VDP2 MPMNRA: 2020 to 0404
- VDP2 MPOPRA: 2020 to 0404

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `sl1MapRB`

`void sl1MapRB(void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `sl1MapRB(buf1)`; `sl1MapRB(buf2)`; `sl1MapRB(buf3)`.
- VDP2 RAMCTL: 1327 to 1306
- VDP2 MPABRB: 2828 to 0404
- VDP2 MPCDRB: 2828 to 0404
- VDP2 MPEFRB: 2828 to 0404
- VDP2 MPGHRB: 2838 to 0404
- VDP2 MPIJRB: 2828 to 0404
- VDP2 MPKLRB: 2828 to 0404
- VDP2 MPMNRB: 2828 to 0404
- VDP2 MPOPRB: 2828 to 0404

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slBack1ColSet`

`void slBack1ColSet(void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x1234)`; `slBack1ColSet((void*)(VDP2_VRAM_B1 + 0x1fee0), 0x5678)`; `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x9abc)`.
- VDP2 BKTAU: 0001 to 12F1
- VDP2 VRAM 0x25e3fffe, 2 bytes: 0000 to 9ABC
- VDP2 VRAM 0x25e7fee0, 2 bytes: 0000 to 5678

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slBitMapNbg0`

`void slBitMapNbg0(uint16_t, uint16_t, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBitMapNbg0(1, 0x2, buf)`; `slBitMapNbg0(0, 0x6, buf)`; `slBitMapNbg0(2, 0x7, buf)`.
- VDP2 CHCTLA: 1010 to 1007
- VDP2 MPOFN: 0000 to 0007

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slBitMapNbg1`

`void slBitMapNbg1(uint16_t, uint16_t, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBitMapNbg1(0, 0x7, buf)`; `slBitMapNbg1(1, 0x6, buf)`; `slBitMapNbg1(2, 0x2, buf)`.
- VDP2 CHCTLA: 1010 to 0310
- VDP2 MPOFN: 0000 to 0070

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slBitMapRbg0`

`void slBitMapRbg0(uint16_t, uint16_t, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBitMapRbg0(0x0001, 0x0002, &addr)`; `slBitMapRbg0(0x0002, 0x0006, &addr)`; `slBitMapRbg0(0x0003, 0x0001, &addr)`.
- VDP2 CHCTLB: 1000 to 0300
- VDP2 MPOFR: 0000 to 0307
- returned (ret1): 00000000
- returned (ret2): 00000100
- returned (ret3): 00000200

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slBMPalette`

`void slBMPalette(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBMPalette(1, 0x001F)`; `slBMPalette(2, 0x0F00)`; `slBMPalette(3, 0xF000)`.
- VDP2 BMPNA: 0000 to 001F

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCharNbg0`

`void slCharNbg0(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg0(0x0001, 0x0002)`; `slCharNbg0(0x0003, 0x0004)`.
- VDP2 CHCTLA: 1010 to 1007

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCharNbg1`

`void slCharNbg1(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg1(2, 2)`; `slCharNbg1(4, 4)`; `slCharNbg1(8, 8)`.
- VDP2 CHCTLA: 1010 to 0810

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCharNbg2`

`void slCharNbg2(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg2(1, 2)`; `slCharNbg2(3, 4)`; `slCharNbg2(5, 6)`.
- VDP2 CHCTLB: 1000 to 1006

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCharNbg3`

`void slCharNbg3(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg3(COL_TYPE_16, CHAR_SIZE_1x1)`; `slCharNbg3(COL_TYPE_16, CHAR_SIZE_2x2)`; `slCharNbg3(COL_TYPE_256, CHAR_SIZE_1x1)`.
- VDP2 CHCTLB: 1000 to 1020

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCharRbg0`

`void slCharRbg0(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharRbg0(0x0001, 0x0001)`; `slCharRbg0(0x0002, 0x0002)`; `slCharRbg0(0x0003, 0x0003)`.
- VDP2 CHCTLB: 1000 to 0300

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColOffsetA`

`void slColOffsetA(int16_t, int16_t, int16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetA(10, -5, 20)`; `slColOffsetA(0, 100, -100)`; `slColOffsetA(-1, -1, -1)`.
- VDP2 COAR: 0000 to FFFF
- VDP2 COAG: 0000 to FFFF
- VDP2 COAB: 0000 to FFFF

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColOffsetAUse`

`void slColOffsetAUse(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetAUse(1)`; `slColOffsetAUse(2)`; `slColOffsetAUse(3)`.
- VDP2 CLOFEN: 0000 to 0003

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColOffsetB`

`void slColOffsetB(int16_t, int16_t, int16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetB(100, -50, 200)`; `slColOffsetB(-255, 128, 0)`; `slColOffsetB(30, 40, 50)`.
- VDP2 COBR: 0000 to 001E
- VDP2 COBG: 0000 to 0028
- VDP2 COBB: 0000 to 0032

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColOffsetBUse`

`void slColOffsetBUse(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetBUse(1)`; `slColOffsetBUse(2)`; `slColOffsetBUse(3)`.
- VDP2 CLOFEN: 0000 to 0003
- VDP2 CLOFSL: 0000 to 0003
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColOffsetOn`

`void slColOffsetOn(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetOn(0x0001)`; `slColOffsetOn(0x0002)`; `slColOffsetOn(0x0004)`.
- VDP2 CLOFEN: 0000 to 0004

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColorCalc`

`void slColorCalc(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColorCalc(0x0001)`; `slColorCalc(0x0002)`; `slColorCalc(0x0004)`.
- VDP2 CCCTL: 0000 to 0004

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColorCalcOn`

`void slColorCalcOn(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColorCalcOn(0x0001)`; `slColorCalcOn(0x0002)`; `slColorCalcOn(0x0003)`.
- VDP2 CCCTL: 0000 to 0003

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColRAMMode`

`void slColRAMMode(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColRAMMode(CRM16_2048)`; `slColRAMMode(1)`; `slColRAMMode(2)`.
- VDP2 RAMCTL: 1327 to 2327

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slColRate`

`void slColRate(int16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColRate(0, 15)`; `slColRate(1, 7)`; `slColRate(2, 31)`.
- VDP2 CCRNA: 0000 to 0F07
- VDP2 CCRNB: 0000 to 1F00

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCurRpara`

`void slCurRpara(uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slCurRpara(0x01)`; `slCurRpara(0x02)`; `slCurRpara(0x03)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slKtableRA`

`void slKtableRA(void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slKtableRA((void*)0x05100000, K_LINE | K_2WORD | K_ON)`; `slKtableRA((void*)0x05100000, K_DOT | K_2WORD | K_ON)`; `slKtableRA(nullptr, K_OFF)`.
- VDP2 RAMCTL: 1327 to 1321
- VDP2 VRAM 0x25e3ff54, 2 bytes: C080 to 0000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slKtableRB`

`void slKtableRB(void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slKtableRB((void*)0x05E00000, K_LINE | K_2WORD | K_ON)`; `slKtableRB((void*)0x05E00000, K_DOT | K_2WORD | K_ON)`; `slKtableRB(nullptr, K_OFF)`.
- VDP2 RAMCTL: 1327 to 1321
- VDP2 VRAM 0x25e3ffd4, 2 bytes: C080 to 0000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slMakeKtable`

`void slMakeKtable(void *)`

Fills a rotation coefficient table: slMakeKtable(kt) wrote words FF000000 at the start of kt (the first 64 bytes printed, all FF000000).

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMakeKtable(kt)`.
- wrote through its pointer (out1): FF000000FF000000FF000000FF000000FF000000FF000000FF000000FF000000FF000000FF000000FF000000FF000000...

//? Not measured: the table's length and what the rest holds (the case printed 64 bytes and a hash of 2 KB); what the value means as a coefficient.

## `slMapNbg0`

`void slMapNbg0(void *, void *, void *, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMapNbg0(map0, map1, map2, map3)`; `slMapNbg0(map1, map2, map3, map0)`; `slMapNbg0(map2, map3, map0, map1)`.
- VDP2 MPABN0: 3B3B to 0404
- VDP2 MPCDN0: 3B3B to 0404

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slMapNbg1`

`void slMapNbg1(void *, void *, void *, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMapNbg1(a, b, c, d)`; `slMapNbg1(b, c, d, a)`; `slMapNbg1(c, d, a, b)`.
- VDP2 MPABN1: 3D3C to 0000
- VDP2 MPCDN1: 3F3E to 0000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slMapNbg2`

`void slMapNbg2(void *, void *, void *, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMapNbg2((void*)0x1000, (void*)0x2000, (void*)0x3000, (void*)0x4000)`; `slMapNbg2((void*)0x5000, (void*)0x6000, (void*)0x7000, (void*)0x8000)`.
- VDP2 PNCN2: C000 to 0000
- VDP2 MPABN2: 0000 to 0101
- VDP2 MPCDN2: 0000 to 0201

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slMapNbg3`

`void slMapNbg3(void *, void *, void *, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMapNbg3(a, b, c, d)`.
- VDP2 PNCN3: C000 to 800F
- VDP2 MPOFN: 0000 to 4000
- VDP2 MPABN3: 0000 to 3F3F
- VDP2 MPCDN3: 0000 to 3F3F

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slOverPatRA`

`void slOverPatRA(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverPatRA(0x1234)`; `slOverPatRA(0x5678)`; `slOverPatRA(0x9ABC)`.
- VDP2 OVPNRA: 0000 to 9ABC

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slOverPatRB`

`void slOverPatRB(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverPatRB(1)`; `slOverPatRB(2)`; `slOverPatRB(3)`.
- VDP2 OVPNRB: 0000 to 0003

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slOverRA`

`void slOverRA(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverRA(0x0001)`; `slOverRA(0x0002)`; `slOverRA(0x0003)`.
- VDP2 PLSZ: 0000 to 0C00

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slOverRB`

`void slOverRB(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverRB(1)`; `slOverRB(2)`; `slOverRB(3)`.
- VDP2 PLSZ: 0000 to C000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPageNbg0`

`void slPageNbg0(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg0(cellAddr, palData, 0x01)`; `slPageNbg0(cellAddr, palData, 0x02)`; `slPageNbg0(cellAddr, palData, 0x03)`.
- VDP2 PNCN0: 800C to 0023

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPageNbg1`

`void slPageNbg1(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg1(cellAddr, palAddr, mapMode)`.
- VDP2 PNCN1: C00C to 0001

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slPageNbg2`

`void slPageNbg2(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg2(cell_addr, palette, mode)`; `slPageNbg2((void *)0x00030000, (void *)0x00040000, 2)`; `slPageNbg2((void *)0x00050000, (void *)0x00060000, 3)`.
- VDP2 PNCN2: C000 to 000B

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPageNbg3`

`void slPageNbg3(void *, void *, uint16_t)`

Sets NBG3's pattern name control: slPageNbg3(cell address 0x25E20000, color address 0x25F00200, PNB_1WORD | CN_12BIT) left PNCN3 C024: bit 15 and bit 14 set from PNB_1WORD and CN_12BIT, and the low bits from the two addresses.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, PNB_1WORD | CN_12BIT)`.
- VDP2 PNCN3: C000 to C024

//? Not measured: which bits come from the cell address and which from the color address; other data types.

## `slPageRbg0`

`void slPageRbg0(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageRbg0((void*)cell_addr, (void*)tile_pal, map_mode)`; `slPageRbg0((void*)0x00100020, (void*)tile_pal, 0x0001)`; `slPageRbg0((void*)0x00100040, (void*)tile_pal, 0x0002)`.
- VDP2 PNCR: C000 to 0022

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPlaneNbg0`

`void slPlaneNbg0(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg0(0x100)`; `slPlaneNbg0(0x200)`.
- returned (ret1): 00000000
- returned (ret2): 00000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPlaneNbg1`

`void slPlaneNbg1(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg1(1)`; `slPlaneNbg1(2)`; `slPlaneNbg1(4)`.
- VDP2 PLSZ: 0000 to 0010

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPlaneNbg2`

`void slPlaneNbg2(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg2(0x01)`; `slPlaneNbg2(0x02)`; `slPlaneNbg2(0x03)`.
- VDP2 PLSZ: 0000 to 0030

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPlaneNbg3`

`void slPlaneNbg3(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg3(PL_SIZE_1x1)`; `slPlaneNbg3(PL_SIZE_2x1)`; `slPlaneNbg3(PL_SIZE_2x2)`.
- VDP2 PLSZ: 0000 to 00C0

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPlaneRA`

`void slPlaneRA(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneRA(0x0002)`; `slPlaneRA(0x0004)`; `slPlaneRA(0x0008)`.
- VDP2 PLSZ: 0000 to 0C00

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPlaneRB`

`void slPlaneRB(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneRB(0x00)`; `slPlaneRB(0x01)`; `slPlaneRB(0x02)`.
- VDP2 PLSZ: 0000 to 2000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPriority`

`void slPriority(int16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPriority(0, 3)`; `slPriority(1, 1)`; `slPriority(2, 2)`.
- VDP2 PRINA: 0307 to 0301
- VDP2 PRINB: 0102 to 0202

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slRparaInitSet`

`void slRparaInitSet(ROTSCROLL *)`

//? Not measured: no probe case yet (it takes a ROTSCROLL structure to fill).

## `slRparaMode`

`void slRparaMode(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slRparaMode(1)`; `slRparaMode(2)`; `slRparaMode(4)`.
- VDP2 RPMD: 0000 to 0004

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slScrAutoDisp`

`bool slScrAutoDisp(uint32_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrAutoDisp(0x01)`; `slScrAutoDisp(0x02)`; `slScrAutoDisp(0x03)`.
- VDP2 CYCB0L: FEEE to FFFF
- VDP2 CYCB0U: EEEE to FFFF
- VDP2 CYCB1L: 0441 to 0414
- VDP2 CYCB1U: 55FE to 1155
- VDP2 BGON: 0013 to 0003
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slScrMatConv`

`void slScrMatConv(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrMatConv()`; `slScrMatConv()`; `slScrMatConv()`.
- VDP2 VRAM 0x25e3ff44, 1 bytes: 00 to FF
- VDP2 VRAM 0x25e3ff48, 1 bytes: 00 to FF
- VDP2 VRAM 0x25e3ff54, 12 bytes: C08000000000000000000000 to 7FFFFFFF7FFFFFFF7FFFFFFF

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slScrMatSet`

`void slScrMatSet(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrMatSet()`.
- VDP2 VRAM 0x25e3ff44, 1 bytes: 00 to FF
- VDP2 VRAM 0x25e3ff48, 1 bytes: 00 to FF
- VDP2 VRAM 0x25e3ff54, 12 bytes: C08000000000000000000000 to 7FFFFFFF7FFFFFFF7FFFFFFF

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slScrPosNbg0`

`void slScrPosNbg0(FIXED, FIXED)`

Sets NBG0's scroll position: x = 12.5 left SCXIN0 000C (the integer part) and SCXDN0 8000 (the fraction, in the register's high byte); y = -3.0 left SCYIN0 FFFD.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg0(toFIXED(12.5), toFIXED(-3.0))`.
- VDP2 SCXIN0: 0000 to 000C
- VDP2 SCXDN0: 0000 to 8000
- VDP2 SCYIN0: 0000 to FFFD

//? Not measured: a y with a fraction (SCYDN0 stayed 0000); whether VDP2 is written at the call or at the next V-blank.

## `slScrPosNbg1`

`void slScrPosNbg1(FIXED, FIXED)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg1(toFIXED(5.5), toFIXED(2.5))`.
- VDP2 SCXIN1: 0000 to 0005
- VDP2 SCXDN1: 0000 to 8000
- VDP2 SCYIN1: 0000 to 0002
- VDP2 SCYDN1: 0000 to 8000

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slScrPosNbg2`

`void slScrPosNbg2(FIXED, FIXED)`

Sets NBG2's scroll position, integer part only: x = 12.5 left SCXN2 000C, y = -3.0 left SCYN2 FFFD; NBG2 has no fraction register.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg2(toFIXED(12.5), toFIXED(-3.0))`.
- VDP2 SCXN2: 0000 to 000C
- VDP2 SCYN2: 0000 to FFFD

//? Not measured: other argument values; whether VDP2 is written at the call or at the next V-blank.

## `slScrPosNbg3`

`void slScrPosNbg3(FIXED, FIXED)`

Sets NBG3's scroll position, integer part only: the last call, x = 100 and y = -100, left SCXN3 0064 and SCYN3 FF9C.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg3(toFIXED(10.0), toFIXED(20.0))`; `slScrPosNbg3(toFIXED(-5.5), toFIXED(0.25))`; `slScrPosNbg3(toFIXED(100.0), toFIXED(-100.0))`.
- VDP2 SCXN3: 0000 to 0064
- VDP2 SCYN3: 0000 to FF9C

//? Not measured: what the earlier calls left (one has fractions, -5.5 and 0.25, which NBG3's integer-only registers cannot hold); when VDP2 is written.

## `slScrScaleNbg0`

`void slScrScaleNbg0(FIXED, FIXED)`

Sets NBG0's scale, written as the reciprocal: the last call, x scale 4.0 and y scale 1.0, left ZMXIN0 0000 and ZMXDN0 4000 (an increment of 0.25 per dot, 1 / 4.0), and the y increment at 1.0 as before.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrScaleNbg0(toFIXED(1.5), toFIXED(2.0))`; `slScrScaleNbg0(toFIXED(0.5), toFIXED(0.25))`; `slScrScaleNbg0(toFIXED(4.0), toFIXED(1.0))`.
- VDP2 ZMXIN0: 0001 to 0000
- VDP2 ZMXDN0: 0000 to 4000

//? Not measured: scales below 1.0 alone (the earlier calls, 1.5 and 0.5, were overwritten); how a scale whose reciprocal VDP2 can't hold is limited; when VDP2 is written.

## `slScrScaleNbg1`

`void slScrScaleNbg1(FIXED, FIXED)`

Sets NBG1's scale, written as the reciprocal: the last call, x scale -1.5 and y scale 1.5, left ZMXIN1 FFFF and ZMXDN1 5556 (-0.6667, 1 / -1.5) and ZMYIN1 0000 (with ZMYDN1 holding the fraction of 1 / 1.5).

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrScaleNbg1(toFIXED(2.0), toFIXED(0.5))`; `slScrScaleNbg1(toFIXED(0.25), toFIXED(4.0))`; `slScrScaleNbg1(toFIXED(-1.5), toFIXED(1.5))`.
- VDP2 ZMXIN1: 0001 to FFFF
- VDP2 ZMXDN1: 0000 to 5556
- VDP2 ZMYIN1: 0001 to 0000
- VDP2 ZMYDN1: 0000 to AAAA

//? Not measured: what the earlier calls (2.0 and 0.5, 0.25 and 4.0) left; when VDP2 is written.

## `slScrTransparent`

`void slScrTransparent(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrTransparent(0x0001)`; `slScrTransparent(0x0002)`; `slScrTransparent(0x0003)`.
- VDP2 BGON: 0013 to 0313

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slSpriteCCalcCond`

`void slSpriteCCalcCond(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slSpriteCCalcCond(0x0001)`; `slSpriteCCalcCond(0x0002)`; `slSpriteCCalcCond(0x0003)`.
- VDP2 SPCTL: 0023 to 3023

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slSpriteCCalcNum`

`void slSpriteCCalcNum(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slSpriteCCalcNum(1)`; `slSpriteCCalcNum(2)`; `slSpriteCCalcNum(3)`.
- VDP2 SPCTL: 0023 to 0323

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slZoomMode`

`void slZoomMode(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slZoomMode(1, 2)`.
- VDP2 ZMCTL: 0000 to 0002

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.
