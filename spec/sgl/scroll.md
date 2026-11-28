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

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x1234)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x1)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x2)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x4)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x8)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x10)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x20)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x40)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x80)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x100)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x200)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x400)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x800)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x1000)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x2000)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x4000)`: BKTAU 12F1
- `slBack1ColSet((void*)(VDP2_VRAM_A1 + 0x1fffe), 0x8000)`: BKTAU 12F1

Argument 2, bit by bit against 0 (the register bits that change): none; no register bit changes for bits 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 160 to 160 master cycles after the V-blank-in interrupt (1 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slBitMapNbg0`

`void slBitMapNbg0(uint16_t, uint16_t, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBitMapNbg0(1, 0x2, buf)`; `slBitMapNbg0(0, 0x6, buf)`; `slBitMapNbg0(2, 0x7, buf)`.
- VDP2 CHCTLA: 1010 to 1007
- VDP2 MPOFN: 0000 to 0007

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slBitMapNbg0(1, 0x2, buf)`: CHCTLA 1003, MPOFN 0007
- `slBitMapNbg0(0, 0x2, buf)`: CHCTLA 1003, MPOFN 0007
- `slBitMapNbg0(0x1, 0x2, buf)`: CHCTLA 1003, MPOFN 0007
- `slBitMapNbg0(0x2, 0x2, buf)`: CHCTLA 1003, MPOFN 0007
- `slBitMapNbg0(0x4, 0x2, buf)`: CHCTLA 1007, MPOFN 0007
- `slBitMapNbg0(0x8, 0x2, buf)`: CHCTLA 100B, MPOFN 0007
- `slBitMapNbg0(0x10, 0x2, buf)`: CHCTLA 1013, MPOFN 0007
- `slBitMapNbg0(0x20, 0x2, buf)`: CHCTLA 1023, MPOFN 0007
- `slBitMapNbg0(0x40, 0x2, buf)`: CHCTLA 1043, MPOFN 0007
- `slBitMapNbg0(0x80, 0x2, buf)`: CHCTLA 1083, MPOFN 0007
- `slBitMapNbg0(0x100, 0x2, buf)`: CHCTLA 1183, MPOFN 0007
- `slBitMapNbg0(0x200, 0x2, buf)`: CHCTLA 1383, MPOFN 0007
- `slBitMapNbg0(0x400, 0x2, buf)`: CHCTLA 1783, MPOFN 0007
- `slBitMapNbg0(0x800, 0x2, buf)`: CHCTLA 1F83, MPOFN 0007
- `slBitMapNbg0(0x1000, 0x2, buf)`: CHCTLA 1F83, MPOFN 0007
- `slBitMapNbg0(0x2000, 0x2, buf)`: CHCTLA 3F83, MPOFN 0007
- `slBitMapNbg0(0x4000, 0x2, buf)`: CHCTLA 7F83, MPOFN 0007
- `slBitMapNbg0(0x8000, 0x2, buf)`: CHCTLA FF83, MPOFN 0007
- `slBitMapNbg0(1, 0, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x1, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x2, buf)`: CHCTLA FF83, MPOFN 0007
- `slBitMapNbg0(1, 0x4, buf)`: CHCTLA FF85, MPOFN 0007
- `slBitMapNbg0(1, 0x8, buf)`: CHCTLA FF89, MPOFN 0007
- `slBitMapNbg0(1, 0x10, buf)`: CHCTLA FF91, MPOFN 0007
- `slBitMapNbg0(1, 0x20, buf)`: CHCTLA FFA1, MPOFN 0007
- `slBitMapNbg0(1, 0x40, buf)`: CHCTLA FFC1, MPOFN 0007
- `slBitMapNbg0(1, 0x80, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x100, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x200, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x400, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x800, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x1000, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x2000, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x4000, buf)`: CHCTLA FF81, MPOFN 0007
- `slBitMapNbg0(1, 0x8000, buf)`: CHCTLA FF81, MPOFN 0007

Argument 1, bit by bit against 0 (the register bits that change): bit 2: CHCTLA 0004; bit 3: CHCTLA 0008; bit 4: CHCTLA 0010; bit 5: CHCTLA 0020; bit 6: CHCTLA 0040; bit 7: CHCTLA 0080; bit 8: CHCTLA 0180; bit 9: CHCTLA 0380; bit 10: CHCTLA 0780; bit 11: CHCTLA 0F80; bit 12: CHCTLA 0F80; bit 13: CHCTLA 2F80; bit 14: CHCTLA 6F80; bit 15: CHCTLA EF80; no register bit changes for bits 0, 1.

Argument 2, bit by bit against 0 (the register bits that change): bit 1: CHCTLA 0002; bit 2: CHCTLA 0004; bit 3: CHCTLA 0008; bit 4: CHCTLA 0010; bit 5: CHCTLA 0020; bit 6: CHCTLA 0040; no register bit changes for bits 0, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (22 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slBitMapNbg1`

`void slBitMapNbg1(uint16_t, uint16_t, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBitMapNbg1(0, 0x7, buf)`; `slBitMapNbg1(1, 0x6, buf)`; `slBitMapNbg1(2, 0x2, buf)`.
- VDP2 CHCTLA: 1010 to 0310
- VDP2 MPOFN: 0000 to 0070

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slBitMapNbg1(0, 0x7, buf)`: CHCTLA 0710, MPOFN 0070
- `slBitMapNbg1(0, 0x7, buf)`: CHCTLA 0710, MPOFN 0070
- `slBitMapNbg1(0x1, 0x7, buf)`: CHCTLA 0710, MPOFN 0070
- `slBitMapNbg1(0x2, 0x7, buf)`: CHCTLA 0710, MPOFN 0070
- `slBitMapNbg1(0x4, 0x7, buf)`: CHCTLA 0710, MPOFN 0070
- `slBitMapNbg1(0x8, 0x7, buf)`: CHCTLA 0F10, MPOFN 0070
- `slBitMapNbg1(0x10, 0x7, buf)`: CHCTLA 1710, MPOFN 0070
- `slBitMapNbg1(0x20, 0x7, buf)`: CHCTLA 2710, MPOFN 0070
- `slBitMapNbg1(0x40, 0x7, buf)`: CHCTLA 4710, MPOFN 0070
- `slBitMapNbg1(0x80, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x100, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x200, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x400, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x800, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x1000, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x2000, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x4000, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0x8000, 0x7, buf)`: CHCTLA C710, MPOFN 0070
- `slBitMapNbg1(0, 0, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x1, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x2, buf)`: CHCTLA C310, MPOFN 0070
- `slBitMapNbg1(0, 0x4, buf)`: CHCTLA C510, MPOFN 0070
- `slBitMapNbg1(0, 0x8, buf)`: CHCTLA C910, MPOFN 0070
- `slBitMapNbg1(0, 0x10, buf)`: CHCTLA D110, MPOFN 0070
- `slBitMapNbg1(0, 0x20, buf)`: CHCTLA E110, MPOFN 0070
- `slBitMapNbg1(0, 0x40, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x80, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x100, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x200, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x400, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x800, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x1000, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x2000, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x4000, buf)`: CHCTLA C110, MPOFN 0070
- `slBitMapNbg1(0, 0x8000, buf)`: CHCTLA C110, MPOFN 0070

Argument 1, bit by bit against 0 (the register bits that change): bit 3: CHCTLA 0800; bit 4: CHCTLA 1000; bit 5: CHCTLA 2000; bit 6: CHCTLA 4000; bit 7: CHCTLA C000; bit 8: CHCTLA C000; bit 9: CHCTLA C000; bit 10: CHCTLA C000; bit 11: CHCTLA C000; bit 12: CHCTLA C000; bit 13: CHCTLA C000; bit 14: CHCTLA C000; bit 15: CHCTLA C000; no register bit changes for bits 0, 1, 2.

Argument 2, bit by bit against 0 (the register bits that change): bit 1: CHCTLA 0200; bit 2: CHCTLA 0400; bit 3: CHCTLA 0800; bit 4: CHCTLA 1000; bit 5: CHCTLA 2000; no register bit changes for bits 0, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 159 to 168 master cycles after the V-blank-in interrupt (13 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slBitMapRbg0`

`void slBitMapRbg0(uint16_t, uint16_t, void *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBitMapRbg0(0x0001, 0x0002, &addr)`; `slBitMapRbg0(0x0002, 0x0006, &addr)`; `slBitMapRbg0(0x0003, 0x0001, &addr)`.
- VDP2 CHCTLB: 1000 to 0300
- VDP2 MPOFR: 0000 to 0307
- returned (ret1): 00000000
- returned (ret2): 00000100
- returned (ret3): 00000200

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slBitMapRbg0(0x0001, 0x0002, &addr)`: CHCTLB 0300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0, 0x0002, &addr)`: CHCTLB 0300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x1, 0x0002, &addr)`: CHCTLB 0300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x2, 0x0002, &addr)`: CHCTLB 0300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x4, 0x0002, &addr)`: CHCTLB 0700, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x8, 0x0002, &addr)`: CHCTLB 0B00, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x10, 0x0002, &addr)`: CHCTLB 1300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x20, 0x0002, &addr)`: CHCTLB 2300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x40, 0x0002, &addr)`: CHCTLB 4300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x80, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x100, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x200, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x400, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x800, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x1000, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x2000, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x4000, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x8000, 0x0002, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x1, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x2, &addr)`: CHCTLB 8300, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x4, &addr)`: CHCTLB 8500, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x8, &addr)`: CHCTLB 8900, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x10, &addr)`: CHCTLB 9100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x20, &addr)`: CHCTLB A100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x40, &addr)`: CHCTLB C100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x80, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x100, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x200, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x400, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x800, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x1000, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x2000, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x4000, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200
- `slBitMapRbg0(0x0001, 0x8000, &addr)`: CHCTLB 8100, MPOFR 0307; printed ret1=00000000 ret2=00000100 ret3=00000200

Argument 1, bit by bit against 0 (the register bits that change): bit 2: CHCTLB 0400; bit 3: CHCTLB 0800; bit 4: CHCTLB 1000; bit 5: CHCTLB 2000; bit 6: CHCTLB 4000; bit 7: CHCTLB 8000; bit 8: CHCTLB 8000; bit 9: CHCTLB 8000; bit 10: CHCTLB 8000; bit 11: CHCTLB 8000; bit 12: CHCTLB 8000; bit 13: CHCTLB 8000; bit 14: CHCTLB 8000; bit 15: CHCTLB 8000; no register bit changes for bits 0, 1.

Argument 2, bit by bit against 0 (the register bits that change): bit 1: CHCTLB 0200; bit 2: CHCTLB 0400; bit 3: CHCTLB 0800; bit 4: CHCTLB 1000; bit 5: CHCTLB 2000; bit 6: CHCTLB 4000; no register bit changes for bits 0, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: 15 of 15 variants wrote VDP2 during the call; the others in the transfer after V-blank-in.

//? Not measured: values outside the sweep, and arguments swept together.

## `slBMPalette`

`void slBMPalette(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slBMPalette(1, 0x001F)`; `slBMPalette(2, 0x0F00)`; `slBMPalette(3, 0xF000)`.
- VDP2 BMPNA: 0000 to 001F

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slBMPalette(1, 0x001F)`: BMPNA 001F
- `slBMPalette(0, 0x001F)`: BMPNA 1F1F
- `slBMPalette(0x1, 0x001F)`: BMPNA 1F1F
- `slBMPalette(0x2, 0x001F)`: BMPNA 1F1F, BMPNB 1F00
- `slBMPalette(0x4, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C
- `slBMPalette(0x8, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00
- `slBMPalette(0x10, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00
- `slBMPalette(0x20, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00
- `slBMPalette(0x40, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28
- `slBMPalette(0x80, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x100, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x200, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x400, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x800, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x1000, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x2000, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x4000, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(0x8000, 0x001F)`: BMPNA 1F1F, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0)`: BMPNA 1F10, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x1)`: BMPNA 1F11, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x2)`: BMPNA 1F12, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x4)`: BMPNA 1F14, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x8)`: BMPNA 1F18, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x10)`: BMPNA 1F10, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x20)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x40)`: BMPNA 1F70, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x80)`: BMPNA 1FB0, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x100)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x200)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x400)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x800)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x1000)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x2000)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x4000)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01
- `slBMPalette(1, 0x8000)`: BMPNA 1F30, BMPNB 1F00, PNCN0 1F0C, PNCN2 1F00, MPOFN 1F00, MPABN3 1F00, MPMNRB 3F28, BKTAU 1F01

Argument 1, bit by bit against 0 (the register bits that change): bit 1: BMPNB 1F00; bit 2: BMPNB 1F00, PNCN0 9F00; bit 3: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00; bit 4: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00; bit 5: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00; bit 6: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700; bit 7: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 8: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 9: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 10: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 11: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 12: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 13: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 14: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; bit 15: BMPNB 1F00, PNCN0 9F00, PNCN2 DF00, MPOFN 1F00, MPABN3 1F00, MPMNRB 1700, BKTAU 1F00; no register bit changes for bit 0.

Argument 2, bit by bit against 0 (the register bits that change): bit 0: BMPNA 0001; bit 1: BMPNA 0002; bit 2: BMPNA 0004; bit 3: BMPNA 0008; bit 5: BMPNA 0020; bit 6: BMPNA 0060; bit 7: BMPNA 00A0; bit 8: BMPNA 0020; bit 9: BMPNA 0020; bit 10: BMPNA 0020; bit 11: BMPNA 0020; bit 12: BMPNA 0020; bit 13: BMPNA 0020; bit 14: BMPNA 0020; bit 15: BMPNA 0020; no register bit changes for bit 4.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (19 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCharNbg0`

`void slCharNbg0(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg0(0x0001, 0x0002)`; `slCharNbg0(0x0003, 0x0004)`.
- VDP2 CHCTLA: 1010 to 1007

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCharNbg0(0x0001, 0x0002)`: CHCTLA 1003
- `slCharNbg0(0, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x1, 0x0002)`: CHCTLA 1003
- `slCharNbg0(0x2, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x4, 0x0002)`: CHCTLA 1006
- `slCharNbg0(0x8, 0x0002)`: CHCTLA 100A
- `slCharNbg0(0x10, 0x0002)`: CHCTLA 1012
- `slCharNbg0(0x20, 0x0002)`: CHCTLA 1022
- `slCharNbg0(0x40, 0x0002)`: CHCTLA 1042
- `slCharNbg0(0x80, 0x0002)`: CHCTLA 1082
- `slCharNbg0(0x100, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x200, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x400, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x800, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x1000, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x2000, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x4000, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x8000, 0x0002)`: CHCTLA 1002
- `slCharNbg0(0x0001, 0)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x1)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x2)`: CHCTLA 1003
- `slCharNbg0(0x0001, 0x4)`: CHCTLA 1005
- `slCharNbg0(0x0001, 0x8)`: CHCTLA 1009
- `slCharNbg0(0x0001, 0x10)`: CHCTLA 1011
- `slCharNbg0(0x0001, 0x20)`: CHCTLA 1021
- `slCharNbg0(0x0001, 0x40)`: CHCTLA 1041
- `slCharNbg0(0x0001, 0x80)`: CHCTLA 1081
- `slCharNbg0(0x0001, 0x100)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x200)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x400)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x800)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x1000)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x2000)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x4000)`: CHCTLA 1001
- `slCharNbg0(0x0001, 0x8000)`: CHCTLA 1001

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CHCTLA 0001; bit 2: CHCTLA 0004; bit 3: CHCTLA 0008; bit 4: CHCTLA 0010; bit 5: CHCTLA 0020; bit 6: CHCTLA 0040; bit 7: CHCTLA 0080; no register bit changes for bits 1, 8, 9, 10, 11, 12, 13, 14, 15.

Argument 2, bit by bit against 0 (the register bits that change): bit 1: CHCTLA 0002; bit 2: CHCTLA 0004; bit 3: CHCTLA 0008; bit 4: CHCTLA 0010; bit 5: CHCTLA 0020; bit 6: CHCTLA 0040; bit 7: CHCTLA 0080; no register bit changes for bits 0, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (20 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCharNbg1`

`void slCharNbg1(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg1(2, 2)`; `slCharNbg1(4, 4)`; `slCharNbg1(8, 8)`.
- VDP2 CHCTLA: 1010 to 0810

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCharNbg1(2, 2)`: CHCTLA 0210
- `slCharNbg1(0, 2)`: CHCTLA 0210
- `slCharNbg1(0x1, 2)`: CHCTLA 0310
- `slCharNbg1(0x2, 2)`: CHCTLA 0210
- `slCharNbg1(0x4, 2)`: CHCTLA 0610
- `slCharNbg1(0x8, 2)`: CHCTLA 0A10
- `slCharNbg1(0x10, 2)`: CHCTLA 1210
- `slCharNbg1(0x20, 2)`: CHCTLA 2210
- `slCharNbg1(0x40, 2)`: CHCTLA 4210
- `slCharNbg1(0x80, 2)`: CHCTLA 8210
- `slCharNbg1(0x100, 2)`: CHCTLA 0210
- `slCharNbg1(0x200, 2)`: CHCTLA 0210
- `slCharNbg1(0x400, 2)`: CHCTLA 0210
- `slCharNbg1(0x800, 2)`: CHCTLA 0210
- `slCharNbg1(0x1000, 2)`: CHCTLA 0210
- `slCharNbg1(0x2000, 2)`: CHCTLA 0210
- `slCharNbg1(0x4000, 2)`: CHCTLA 0210
- `slCharNbg1(0x8000, 2)`: CHCTLA 0210
- `slCharNbg1(2, 0)`: CHCTLA 0210
- `slCharNbg1(2, 0x1)`: CHCTLA 0310
- `slCharNbg1(2, 0x2)`: CHCTLA 0210
- `slCharNbg1(2, 0x4)`: CHCTLA 0610
- `slCharNbg1(2, 0x8)`: CHCTLA 0A10
- `slCharNbg1(2, 0x10)`: CHCTLA 1210
- `slCharNbg1(2, 0x20)`: CHCTLA 2210
- `slCharNbg1(2, 0x40)`: CHCTLA 4210
- `slCharNbg1(2, 0x80)`: CHCTLA 8210
- `slCharNbg1(2, 0x100)`: CHCTLA 0210
- `slCharNbg1(2, 0x200)`: CHCTLA 0210
- `slCharNbg1(2, 0x400)`: CHCTLA 0210
- `slCharNbg1(2, 0x800)`: CHCTLA 0210
- `slCharNbg1(2, 0x1000)`: CHCTLA 0210
- `slCharNbg1(2, 0x2000)`: CHCTLA 0210
- `slCharNbg1(2, 0x4000)`: CHCTLA 0210
- `slCharNbg1(2, 0x8000)`: CHCTLA 0210

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CHCTLA 0100; bit 2: CHCTLA 0400; bit 3: CHCTLA 0800; bit 4: CHCTLA 1000; bit 5: CHCTLA 2000; bit 6: CHCTLA 4000; bit 7: CHCTLA 8000; no register bit changes for bits 1, 8, 9, 10, 11, 12, 13, 14, 15.

Argument 2, bit by bit against 0 (the register bits that change): bit 0: CHCTLA 0100; bit 2: CHCTLA 0400; bit 3: CHCTLA 0800; bit 4: CHCTLA 1000; bit 5: CHCTLA 2000; bit 6: CHCTLA 4000; bit 7: CHCTLA 8000; no register bit changes for bits 1, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (19 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCharNbg2`

`void slCharNbg2(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg2(1, 2)`; `slCharNbg2(3, 4)`; `slCharNbg2(5, 6)`.
- VDP2 CHCTLB: 1000 to 1006

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCharNbg2(1, 2)`: CHCTLB 1002
- `slCharNbg2(0, 2)`: CHCTLB 1002
- `slCharNbg2(0x1, 2)`: CHCTLB 1002
- `slCharNbg2(0x2, 2)`: CHCTLB 1002
- `slCharNbg2(0x4, 2)`: CHCTLB 1002
- `slCharNbg2(0x8, 2)`: CHCTLB 1003
- `slCharNbg2(0x10, 2)`: CHCTLB 1002
- `slCharNbg2(0x20, 2)`: CHCTLB 1006
- `slCharNbg2(0x40, 2)`: CHCTLB 100A
- `slCharNbg2(0x80, 2)`: CHCTLB 1012
- `slCharNbg2(0x100, 2)`: CHCTLB 1032
- `slCharNbg2(0x200, 2)`: CHCTLB 1072
- `slCharNbg2(0x400, 2)`: CHCTLB 10F2
- `slCharNbg2(0x800, 2)`: CHCTLB 10F2
- `slCharNbg2(0x1000, 2)`: CHCTLB 10F2
- `slCharNbg2(0x2000, 2)`: CHCTLB 10F2
- `slCharNbg2(0x4000, 2)`: CHCTLB 10F2
- `slCharNbg2(0x8000, 2)`: CHCTLB 10F2
- `slCharNbg2(1, 0)`: CHCTLB 10F0
- `slCharNbg2(1, 0x1)`: CHCTLB 10F1
- `slCharNbg2(1, 0x2)`: CHCTLB 10F2
- `slCharNbg2(1, 0x4)`: CHCTLB 10F4
- `slCharNbg2(1, 0x8)`: CHCTLB 10F8
- `slCharNbg2(1, 0x10)`: CHCTLB 10F0
- `slCharNbg2(1, 0x20)`: CHCTLB 10F0
- `slCharNbg2(1, 0x40)`: CHCTLB 10F0
- `slCharNbg2(1, 0x80)`: CHCTLB 10F0
- `slCharNbg2(1, 0x100)`: CHCTLB 10F0
- `slCharNbg2(1, 0x200)`: CHCTLB 10F0
- `slCharNbg2(1, 0x400)`: CHCTLB 10F0
- `slCharNbg2(1, 0x800)`: CHCTLB 10F0
- `slCharNbg2(1, 0x1000)`: CHCTLB 10F0
- `slCharNbg2(1, 0x2000)`: CHCTLB 10F0
- `slCharNbg2(1, 0x4000)`: CHCTLB 10F0
- `slCharNbg2(1, 0x8000)`: CHCTLB 10F0

Argument 1, bit by bit against 0 (the register bits that change): bit 3: CHCTLB 0001; bit 5: CHCTLB 0004; bit 6: CHCTLB 0008; bit 7: CHCTLB 0010; bit 8: CHCTLB 0030; bit 9: CHCTLB 0070; bit 10: CHCTLB 00F0; bit 11: CHCTLB 00F0; bit 12: CHCTLB 00F0; bit 13: CHCTLB 00F0; bit 14: CHCTLB 00F0; bit 15: CHCTLB 00F0; no register bit changes for bits 0, 1, 2, 4.

Argument 2, bit by bit against 0 (the register bits that change): bit 0: CHCTLB 0001; bit 1: CHCTLB 0002; bit 2: CHCTLB 0004; bit 3: CHCTLB 0008; no register bit changes for bits 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 152 to 167 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCharNbg3`

`void slCharNbg3(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharNbg3(COL_TYPE_16, CHAR_SIZE_1x1)`; `slCharNbg3(COL_TYPE_16, CHAR_SIZE_2x2)`; `slCharNbg3(COL_TYPE_256, CHAR_SIZE_1x1)`.
- VDP2 CHCTLB: 1000 to 1020

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCharNbg3(COL_TYPE_16, CHAR_SIZE_1x1)`: no VDP2 register differs
- `slCharNbg3(0, CHAR_SIZE_1x1)`: no VDP2 register differs
- `slCharNbg3(0x1, CHAR_SIZE_1x1)`: CHCTLB 1002
- `slCharNbg3(0x2, CHAR_SIZE_1x1)`: CHCTLB 1006
- `slCharNbg3(0x4, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x8, CHAR_SIZE_1x1)`: CHCTLB 101E
- `slCharNbg3(0x10, CHAR_SIZE_1x1)`: CHCTLB 102E
- `slCharNbg3(0x20, CHAR_SIZE_1x1)`: CHCTLB 104E
- `slCharNbg3(0x40, CHAR_SIZE_1x1)`: CHCTLB 108E
- `slCharNbg3(0x80, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x100, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x200, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x400, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x800, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x1000, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x2000, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x4000, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(0x8000, CHAR_SIZE_1x1)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x1)`: CHCTLB 101E
- `slCharNbg3(COL_TYPE_16, 0x2)`: CHCTLB 102E
- `slCharNbg3(COL_TYPE_16, 0x4)`: CHCTLB 104E
- `slCharNbg3(COL_TYPE_16, 0x8)`: CHCTLB 108E
- `slCharNbg3(COL_TYPE_16, 0x10)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x20)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x40)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x80)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x100)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x200)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x400)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x800)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x1000)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x2000)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x4000)`: CHCTLB 100E
- `slCharNbg3(COL_TYPE_16, 0x8000)`: CHCTLB 100E

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CHCTLB 0002; bit 1: CHCTLB 0006; bit 2: CHCTLB 000E; bit 3: CHCTLB 001E; bit 4: CHCTLB 002E; bit 5: CHCTLB 004E; bit 6: CHCTLB 008E; bit 7: CHCTLB 000E; bit 8: CHCTLB 000E; bit 9: CHCTLB 000E; bit 10: CHCTLB 000E; bit 11: CHCTLB 000E; bit 12: CHCTLB 000E; bit 13: CHCTLB 000E; bit 14: CHCTLB 000E; bit 15: CHCTLB 000E.

Argument 2, bit by bit against 0 (the register bits that change): bit 0: CHCTLB 0010; bit 1: CHCTLB 0020; bit 2: CHCTLB 0040; bit 3: CHCTLB 0080; no register bit changes for bits 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (13 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCharRbg0`

`void slCharRbg0(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCharRbg0(0x0001, 0x0001)`; `slCharRbg0(0x0002, 0x0002)`; `slCharRbg0(0x0003, 0x0003)`.
- VDP2 CHCTLB: 1000 to 0300

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCharRbg0(0x0001, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x1, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x2, 0x0001)`: CHCTLB 0300
- `slCharRbg0(0x4, 0x0001)`: CHCTLB 0500
- `slCharRbg0(0x8, 0x0001)`: CHCTLB 0900
- `slCharRbg0(0x10, 0x0001)`: CHCTLB 1100
- `slCharRbg0(0x20, 0x0001)`: CHCTLB 2100
- `slCharRbg0(0x40, 0x0001)`: CHCTLB 4100
- `slCharRbg0(0x80, 0x0001)`: CHCTLB 8100
- `slCharRbg0(0x100, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x200, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x400, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x800, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x1000, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x2000, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x4000, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x8000, 0x0001)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x1)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x2)`: CHCTLB 0300
- `slCharRbg0(0x0001, 0x4)`: CHCTLB 0500
- `slCharRbg0(0x0001, 0x8)`: CHCTLB 0900
- `slCharRbg0(0x0001, 0x10)`: CHCTLB 1100
- `slCharRbg0(0x0001, 0x20)`: CHCTLB 2100
- `slCharRbg0(0x0001, 0x40)`: CHCTLB 4100
- `slCharRbg0(0x0001, 0x80)`: CHCTLB 8100
- `slCharRbg0(0x0001, 0x100)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x200)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x400)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x800)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x1000)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x2000)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x4000)`: CHCTLB 0100
- `slCharRbg0(0x0001, 0x8000)`: CHCTLB 0100

Argument 1, bit by bit against 0 (the register bits that change): bit 1: CHCTLB 0200; bit 2: CHCTLB 0400; bit 3: CHCTLB 0800; bit 4: CHCTLB 1000; bit 5: CHCTLB 2000; bit 6: CHCTLB 4000; bit 7: CHCTLB 8000; no register bit changes for bits 0, 8, 9, 10, 11, 12, 13, 14, 15.

Argument 2, bit by bit against 0 (the register bits that change): bit 1: CHCTLB 0200; bit 2: CHCTLB 0400; bit 3: CHCTLB 0800; bit 4: CHCTLB 1000; bit 5: CHCTLB 2000; bit 6: CHCTLB 4000; bit 7: CHCTLB 8000; no register bit changes for bits 0, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (17 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColOffsetA`

`void slColOffsetA(int16_t, int16_t, int16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetA(10, -5, 20)`; `slColOffsetA(0, 100, -100)`; `slColOffsetA(-1, -1, -1)`.
- VDP2 COAR: 0000 to FFFF
- VDP2 COAG: 0000 to FFFF
- VDP2 COAB: 0000 to FFFF

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColOffsetA(10, -5, 20)`: COAR 000A, COAG FFFB, COAB 0014
- `slColOffsetA(0, -5, 20)`: COAG FFFB, COAB 0014
- `slColOffsetA(1, -5, 20)`: COAR 0001, COAG FFFB, COAB 0014
- `slColOffsetA(-1, -5, 20)`: COAR FFFF, COAG FFFB, COAB 0014
- `slColOffsetA(2, -5, 20)`: COAR 0002, COAG FFFB, COAB 0014
- `slColOffsetA(100, -5, 20)`: COAR 0064, COAG FFFB, COAB 0014
- `slColOffsetA(-100, -5, 20)`: COAR FF9C, COAG FFFB, COAB 0014
- `slColOffsetA(255, -5, 20)`: COAR 00FF, COAG FFFB, COAB 0014
- `slColOffsetA(0x7FFF, -5, 20)`: COAR 7FFF, COAG FFFB, COAB 0014
- `slColOffsetA(10, 0, 20)`: COAR 000A, COAB 0014
- `slColOffsetA(10, 1, 20)`: COAR 000A, COAG 0001, COAB 0014
- `slColOffsetA(10, -1, 20)`: COAR 000A, COAG FFFF, COAB 0014
- `slColOffsetA(10, 2, 20)`: COAR 000A, COAG 0002, COAB 0014
- `slColOffsetA(10, 100, 20)`: COAR 000A, COAG 0064, COAB 0014
- `slColOffsetA(10, -100, 20)`: COAR 000A, COAG FF9C, COAB 0014
- `slColOffsetA(10, 255, 20)`: COAR 000A, COAG 00FF, COAB 0014
- `slColOffsetA(10, 0x7FFF, 20)`: COAR 000A, COAG 7FFF, COAB 0014
- `slColOffsetA(10, -5, 0)`: COAR 000A, COAG FFFB
- `slColOffsetA(10, -5, 1)`: COAR 000A, COAG FFFB, COAB 0001
- `slColOffsetA(10, -5, -1)`: COAR 000A, COAG FFFB, COAB FFFF
- `slColOffsetA(10, -5, 2)`: COAR 000A, COAG FFFB, COAB 0002
- `slColOffsetA(10, -5, 100)`: COAR 000A, COAG FFFB, COAB 0064
- `slColOffsetA(10, -5, -100)`: COAR 000A, COAG FFFB, COAB FF9C
- `slColOffsetA(10, -5, 255)`: COAR 000A, COAG FFFB, COAB 00FF
- `slColOffsetA(10, -5, 0x7FFF)`: COAR 000A, COAG FFFB, COAB 7FFF

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (25 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColOffsetAUse`

`void slColOffsetAUse(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetAUse(1)`; `slColOffsetAUse(2)`; `slColOffsetAUse(3)`.
- VDP2 CLOFEN: 0000 to 0003

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColOffsetAUse(1)`: CLOFEN 0001
- `slColOffsetAUse(0)`: CLOFEN 0001
- `slColOffsetAUse(0x1)`: CLOFEN 0001
- `slColOffsetAUse(0x2)`: CLOFEN 0003
- `slColOffsetAUse(0x4)`: CLOFEN 0007
- `slColOffsetAUse(0x8)`: CLOFEN 000F
- `slColOffsetAUse(0x10)`: CLOFEN 001F
- `slColOffsetAUse(0x20)`: CLOFEN 003F
- `slColOffsetAUse(0x40)`: CLOFEN 007F
- `slColOffsetAUse(0x80)`: CLOFEN 00FF
- `slColOffsetAUse(0x100)`: CLOFEN 01FF
- `slColOffsetAUse(0x200)`: CLOFEN 03FF
- `slColOffsetAUse(0x400)`: CLOFEN 07FF
- `slColOffsetAUse(0x800)`: CLOFEN 0FFF
- `slColOffsetAUse(0x1000)`: CLOFEN 1FFF
- `slColOffsetAUse(0x2000)`: CLOFEN 3FFF
- `slColOffsetAUse(0x4000)`: CLOFEN 7FFF
- `slColOffsetAUse(0x8000)`: CLOFEN FFFF

Argument 1, bit by bit against 0 (the register bits that change): bit 1: CLOFEN 0002; bit 2: CLOFEN 0006; bit 3: CLOFEN 000E; bit 4: CLOFEN 001E; bit 5: CLOFEN 003E; bit 6: CLOFEN 007E; bit 7: CLOFEN 00FE; bit 8: CLOFEN 01FE; bit 9: CLOFEN 03FE; bit 10: CLOFEN 07FE; bit 11: CLOFEN 0FFE; bit 12: CLOFEN 1FFE; bit 13: CLOFEN 3FFE; bit 14: CLOFEN 7FFE; bit 15: CLOFEN FFFE; no register bit changes for bit 0.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (16 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColOffsetB`

`void slColOffsetB(int16_t, int16_t, int16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetB(100, -50, 200)`; `slColOffsetB(-255, 128, 0)`; `slColOffsetB(30, 40, 50)`.
- VDP2 COBR: 0000 to 001E
- VDP2 COBG: 0000 to 0028
- VDP2 COBB: 0000 to 0032

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColOffsetB(100, -50, 200)`: COBR 0064, COBG FFCE, COBB 00C8
- `slColOffsetB(0, -50, 200)`: COBG FFCE, COBB 00C8
- `slColOffsetB(1, -50, 200)`: COBR 0001, COBG FFCE, COBB 00C8
- `slColOffsetB(-1, -50, 200)`: COBR FFFF, COBG FFCE, COBB 00C8
- `slColOffsetB(2, -50, 200)`: COBR 0002, COBG FFCE, COBB 00C8
- `slColOffsetB(100, -50, 200)`: COBR 0064, COBG FFCE, COBB 00C8
- `slColOffsetB(-100, -50, 200)`: COBR FF9C, COBG FFCE, COBB 00C8
- `slColOffsetB(255, -50, 200)`: COBR 00FF, COBG FFCE, COBB 00C8
- `slColOffsetB(0x7FFF, -50, 200)`: COBR 7FFF, COBG FFCE, COBB 00C8
- `slColOffsetB(100, 0, 200)`: COBR 0064, COBB 00C8
- `slColOffsetB(100, 1, 200)`: COBR 0064, COBG 0001, COBB 00C8
- `slColOffsetB(100, -1, 200)`: COBR 0064, COBG FFFF, COBB 00C8
- `slColOffsetB(100, 2, 200)`: COBR 0064, COBG 0002, COBB 00C8
- `slColOffsetB(100, 100, 200)`: COBR 0064, COBG 0064, COBB 00C8
- `slColOffsetB(100, -100, 200)`: COBR 0064, COBG FF9C, COBB 00C8
- `slColOffsetB(100, 255, 200)`: COBR 0064, COBG 00FF, COBB 00C8
- `slColOffsetB(100, 0x7FFF, 200)`: COBR 0064, COBG 7FFF, COBB 00C8
- `slColOffsetB(100, -50, 0)`: COBR 0064, COBG FFCE
- `slColOffsetB(100, -50, 1)`: COBR 0064, COBG FFCE, COBB 0001
- `slColOffsetB(100, -50, -1)`: COBR 0064, COBG FFCE, COBB FFFF
- `slColOffsetB(100, -50, 2)`: COBR 0064, COBG FFCE, COBB 0002
- `slColOffsetB(100, -50, 100)`: COBR 0064, COBG FFCE, COBB 0064
- `slColOffsetB(100, -50, -100)`: COBR 0064, COBG FFCE, COBB FF9C
- `slColOffsetB(100, -50, 255)`: COBR 0064, COBG FFCE, COBB 00FF
- `slColOffsetB(100, -50, 0x7FFF)`: COBR 0064, COBG FFCE, COBB 7FFF

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (25 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColOffsetBUse`

`void slColOffsetBUse(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetBUse(1)`; `slColOffsetBUse(2)`; `slColOffsetBUse(3)`.
- VDP2 CLOFEN: 0000 to 0003
- VDP2 CLOFSL: 0000 to 0003
- returned (ret1): 00000000
- returned (ret2): 00000000
- returned (ret3): 00000000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColOffsetBUse(1)`: CLOFEN 0001, CLOFSL 0001; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0)`: CLOFSL 0001; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x1)`: CLOFEN 0001, CLOFSL 0001; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x2)`: CLOFEN 0002, CLOFSL 0003; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x4)`: CLOFEN 0004, CLOFSL 0007; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x8)`: CLOFEN 0008, CLOFSL 000F; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x10)`: CLOFEN 0010, CLOFSL 001F; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x20)`: CLOFEN 0020, CLOFSL 003F; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x40)`: CLOFEN 0040, CLOFSL 007F; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x80)`: CLOFEN 0080, CLOFSL 00FF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x100)`: CLOFEN 0100, CLOFSL 01FF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x200)`: CLOFEN 0200, CLOFSL 03FF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x400)`: CLOFEN 0400, CLOFSL 07FF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x800)`: CLOFEN 0800, CLOFSL 0FFF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x1000)`: CLOFEN 1000, CLOFSL 1FFF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x2000)`: CLOFEN 2000, CLOFSL 3FFF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x4000)`: CLOFEN 4000, CLOFSL 7FFF; printed ret1=00000000 ret2=00000000 ret3=00000000
- `slColOffsetBUse(0x8000)`: CLOFEN 8000, CLOFSL FFFF; printed ret1=00000000 ret2=00000000 ret3=00000000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CLOFEN 0001; bit 1: CLOFEN 0002, CLOFSL 0002; bit 2: CLOFEN 0004, CLOFSL 0006; bit 3: CLOFEN 0008, CLOFSL 000E; bit 4: CLOFEN 0010, CLOFSL 001E; bit 5: CLOFEN 0020, CLOFSL 003E; bit 6: CLOFEN 0040, CLOFSL 007E; bit 7: CLOFEN 0080, CLOFSL 00FE; bit 8: CLOFEN 0100, CLOFSL 01FE; bit 9: CLOFEN 0200, CLOFSL 03FE; bit 10: CLOFEN 0400, CLOFSL 07FE; bit 11: CLOFEN 0800, CLOFSL 0FFE; bit 12: CLOFEN 1000, CLOFSL 1FFE; bit 13: CLOFEN 2000, CLOFSL 3FFE; bit 14: CLOFEN 4000, CLOFSL 7FFE; bit 15: CLOFEN 8000, CLOFSL FFFE.

When: 18 of 18 variants wrote VDP2 during the call; the others in the transfer after V-blank-in.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColOffsetOn`

`void slColOffsetOn(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColOffsetOn(0x0001)`; `slColOffsetOn(0x0002)`; `slColOffsetOn(0x0004)`.
- VDP2 CLOFEN: 0000 to 0004

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColOffsetOn(0x0001)`: CLOFEN 0001
- `slColOffsetOn(0)`: no VDP2 register differs
- `slColOffsetOn(0x1)`: CLOFEN 0001
- `slColOffsetOn(0x2)`: CLOFEN 0002
- `slColOffsetOn(0x4)`: CLOFEN 0004
- `slColOffsetOn(0x8)`: CLOFEN 0008
- `slColOffsetOn(0x10)`: CLOFEN 0010
- `slColOffsetOn(0x20)`: CLOFEN 0020
- `slColOffsetOn(0x40)`: CLOFEN 0040
- `slColOffsetOn(0x80)`: CLOFEN 0080
- `slColOffsetOn(0x100)`: CLOFEN 0100
- `slColOffsetOn(0x200)`: CLOFEN 0200
- `slColOffsetOn(0x400)`: CLOFEN 0400
- `slColOffsetOn(0x800)`: CLOFEN 0800
- `slColOffsetOn(0x1000)`: CLOFEN 1000
- `slColOffsetOn(0x2000)`: CLOFEN 2000
- `slColOffsetOn(0x4000)`: CLOFEN 4000
- `slColOffsetOn(0x8000)`: CLOFEN 8000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CLOFEN 0001; bit 1: CLOFEN 0002; bit 2: CLOFEN 0004; bit 3: CLOFEN 0008; bit 4: CLOFEN 0010; bit 5: CLOFEN 0020; bit 6: CLOFEN 0040; bit 7: CLOFEN 0080; bit 8: CLOFEN 0100; bit 9: CLOFEN 0200; bit 10: CLOFEN 0400; bit 11: CLOFEN 0800; bit 12: CLOFEN 1000; bit 13: CLOFEN 2000; bit 14: CLOFEN 4000; bit 15: CLOFEN 8000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColorCalc`

`void slColorCalc(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColorCalc(0x0001)`; `slColorCalc(0x0002)`; `slColorCalc(0x0004)`.
- VDP2 CCCTL: 0000 to 0004

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColorCalc(0x0001)`: CCCTL 0001
- `slColorCalc(0)`: no VDP2 register differs
- `slColorCalc(0x1)`: CCCTL 0001
- `slColorCalc(0x2)`: CCCTL 0002
- `slColorCalc(0x4)`: CCCTL 0004
- `slColorCalc(0x8)`: CCCTL 0008
- `slColorCalc(0x10)`: CCCTL 0010
- `slColorCalc(0x20)`: CCCTL 0020
- `slColorCalc(0x40)`: CCCTL 0040
- `slColorCalc(0x80)`: CCCTL 0080
- `slColorCalc(0x100)`: CCCTL 0100
- `slColorCalc(0x200)`: CCCTL 0200
- `slColorCalc(0x400)`: CCCTL 0400
- `slColorCalc(0x800)`: CCCTL 0800
- `slColorCalc(0x1000)`: CCCTL 1000
- `slColorCalc(0x2000)`: CCCTL 3000
- `slColorCalc(0x4000)`: CCCTL 7000
- `slColorCalc(0x8000)`: CCCTL F000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CCCTL 0001; bit 1: CCCTL 0002; bit 2: CCCTL 0004; bit 3: CCCTL 0008; bit 4: CCCTL 0010; bit 5: CCCTL 0020; bit 6: CCCTL 0040; bit 7: CCCTL 0080; bit 8: CCCTL 0100; bit 9: CCCTL 0200; bit 10: CCCTL 0400; bit 11: CCCTL 0800; bit 12: CCCTL 1000; bit 13: CCCTL 3000; bit 14: CCCTL 7000; bit 15: CCCTL F000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColorCalcOn`

`void slColorCalcOn(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColorCalcOn(0x0001)`; `slColorCalcOn(0x0002)`; `slColorCalcOn(0x0003)`.
- VDP2 CCCTL: 0000 to 0003

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColorCalcOn(0x0001)`: CCCTL 0001
- `slColorCalcOn(0)`: no VDP2 register differs
- `slColorCalcOn(0x1)`: CCCTL 0001
- `slColorCalcOn(0x2)`: CCCTL 0002
- `slColorCalcOn(0x4)`: CCCTL 0004
- `slColorCalcOn(0x8)`: CCCTL 0008
- `slColorCalcOn(0x10)`: CCCTL 0010
- `slColorCalcOn(0x20)`: CCCTL 0020
- `slColorCalcOn(0x40)`: CCCTL 0040
- `slColorCalcOn(0x80)`: CCCTL 0080
- `slColorCalcOn(0x100)`: no VDP2 register differs
- `slColorCalcOn(0x200)`: no VDP2 register differs
- `slColorCalcOn(0x400)`: no VDP2 register differs
- `slColorCalcOn(0x800)`: no VDP2 register differs
- `slColorCalcOn(0x1000)`: no VDP2 register differs
- `slColorCalcOn(0x2000)`: no VDP2 register differs
- `slColorCalcOn(0x4000)`: no VDP2 register differs
- `slColorCalcOn(0x8000)`: no VDP2 register differs

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CCCTL 0001; bit 1: CCCTL 0002; bit 2: CCCTL 0004; bit 3: CCCTL 0008; bit 4: CCCTL 0010; bit 5: CCCTL 0020; bit 6: CCCTL 0040; bit 7: CCCTL 0080; no register bit changes for bits 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (11 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColRAMMode`

`void slColRAMMode(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColRAMMode(CRM16_2048)`; `slColRAMMode(1)`; `slColRAMMode(2)`.
- VDP2 RAMCTL: 1327 to 2327

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColRAMMode(CRM16_2048)`: no VDP2 register differs
- `slColRAMMode(0)`: RAMCTL 0327
- `slColRAMMode(0x1)`: no VDP2 register differs
- `slColRAMMode(0x2)`: RAMCTL 2327
- `slColRAMMode(0x4)`: RAMCTL 4327
- `slColRAMMode(0x8)`: RAMCTL C327
- `slColRAMMode(0x10)`: RAMCTL C327
- `slColRAMMode(0x20)`: RAMCTL C327
- `slColRAMMode(0x40)`: RAMCTL C327
- `slColRAMMode(0x80)`: RAMCTL C327
- `slColRAMMode(0x100)`: RAMCTL C327
- `slColRAMMode(0x200)`: RAMCTL C327
- `slColRAMMode(0x400)`: RAMCTL C327
- `slColRAMMode(0x800)`: RAMCTL C327
- `slColRAMMode(0x1000)`: RAMCTL C327
- `slColRAMMode(0x2000)`: RAMCTL C327
- `slColRAMMode(0x4000)`: RAMCTL C327
- `slColRAMMode(0x8000)`: RAMCTL C327

Argument 1, bit by bit against 0 (the register bits that change): bit 0: RAMCTL 1000; bit 1: RAMCTL 2000; bit 2: RAMCTL 4000; bit 3: RAMCTL C000; bit 4: RAMCTL C000; bit 5: RAMCTL C000; bit 6: RAMCTL C000; bit 7: RAMCTL C000; bit 8: RAMCTL C000; bit 9: RAMCTL C000; bit 10: RAMCTL C000; bit 11: RAMCTL C000; bit 12: RAMCTL C000; bit 13: RAMCTL C000; bit 14: RAMCTL C000; bit 15: RAMCTL C000.

When: 5 of 5 variants wrote VDP2 during the call; the others in the transfer after V-blank-in.

//? Not measured: values outside the sweep, and arguments swept together.

## `slColRate`

`void slColRate(int16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slColRate(0, 15)`; `slColRate(1, 7)`; `slColRate(2, 31)`.
- VDP2 CCRNA: 0000 to 0F07
- VDP2 CCRNB: 0000 to 1F00

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slColRate(0, 15)`: CCRNA 0F00
- `slColRate(0, 15)`: CCRNA 0F00
- `slColRate(1, 15)`: CCRNA 0F0F
- `slColRate(-1, 15)`: CCRSD 000F, CCRNA 0F0F
- `slColRate(2, 15)`: CCRSD 000F, CCRNA 0F0F, CCRNB 0F00
- `slColRate(100, 15)`: CCRSD 000F, CCRNA 0F0F, CCRNB 0F00
- `slColRate(-100, 15)`: LSTA1U 0F00, CCRSD 000F, CCRNA 0F0F, CCRNB 0F00
- `slColRate(255, 15)`: LSTA1U 0F00, CCRSD 000F, CCRNA 0F0F, CCRNB 0F00
- `slColRate(0x7FFF, 15)`: LSTA1U 0F00, CCRSD 000F, CCRNA 0F0F, CCRNB 0F00
- `slColRate(0, 0)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x1)`: LSTA1U 0F00, CCRSD 000F, CCRNA 010F, CCRNB 0F00
- `slColRate(0, 0x2)`: LSTA1U 0F00, CCRSD 000F, CCRNA 020F, CCRNB 0F00
- `slColRate(0, 0x4)`: LSTA1U 0F00, CCRSD 000F, CCRNA 040F, CCRNB 0F00
- `slColRate(0, 0x8)`: LSTA1U 0F00, CCRSD 000F, CCRNA 080F, CCRNB 0F00
- `slColRate(0, 0x10)`: LSTA1U 0F00, CCRSD 000F, CCRNA 100F, CCRNB 0F00
- `slColRate(0, 0x20)`: LSTA1U 0F00, CCRSD 000F, CCRNA 200F, CCRNB 0F00
- `slColRate(0, 0x40)`: LSTA1U 0F00, CCRSD 000F, CCRNA 400F, CCRNB 0F00
- `slColRate(0, 0x80)`: LSTA1U 0F00, CCRSD 000F, CCRNA 800F, CCRNB 0F00
- `slColRate(0, 0x100)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x200)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x400)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x800)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x1000)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x2000)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x4000)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00
- `slColRate(0, 0x8000)`: LSTA1U 0F00, CCRSD 000F, CCRNA 000F, CCRNB 0F00

Argument 2, bit by bit against 0 (the register bits that change): bit 0: CCRNA 0100; bit 1: CCRNA 0200; bit 2: CCRNA 0400; bit 3: CCRNA 0800; bit 4: CCRNA 1000; bit 5: CCRNA 2000; bit 6: CCRNA 4000; bit 7: CCRNA 8000; no register bit changes for bits 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCurRpara`

`void slCurRpara(uint16_t)`

//? The case changed nothing the dump sees and printed no value: the calls `slCurRpara(0x01)`; `slCurRpara(0x02)`; `slCurRpara(0x03)`, then a dump at frame 1200 against the same program with the calls switched off.

## `slKtableRA`

`void slKtableRA(void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slKtableRA((void*)0x05100000, K_LINE | K_2WORD | K_ON)`; `slKtableRA((void*)0x05100000, K_DOT | K_2WORD | K_ON)`; `slKtableRA(nullptr, K_OFF)`.
- VDP2 RAMCTL: 1327 to 1321
- VDP2 VRAM 0x25e3ff54, 2 bytes: C080 to 0000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slKtableRA((void*)0x05100000, K_LINE | K_2WORD | K_ON)`: KTCTL 0001, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0)`: KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x1)`: KTCTL 0001, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x2)`: KTCTL 0002
- `slKtableRA((void*)0x05100000, 0x4)`: KTCTL 0004, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x8)`: KTCTL 0008, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x10)`: KTCTL 0010, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x20)`: RAMCTL 1321, KTCTL 0020, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x40)`: RAMCTL 1321, KTCTL 0040, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x80)`: RAMCTL 1321, KTCTL 0080, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x100)`: RAMCTL 1321, KTCTL 0100, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x200)`: RAMCTL 1321, KTCTL 0300, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x400)`: RAMCTL 1321, KTCTL 0700, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x800)`: RAMCTL 1321, KTCTL 0F00, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x1000)`: RAMCTL 1321, KTCTL 1F00, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x2000)`: RAMCTL 1321, KTCTL 3F00, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x4000)`: RAMCTL 1321, KTCTL 7F00, KTAOF 0004
- `slKtableRA((void*)0x05100000, 0x8000)`: RAMCTL 1321, KTCTL FF00, KTAOF 0004

Argument 2, bit by bit against 0 (the register bits that change): bit 0: KTCTL 0001; bit 1: KTCTL 0002, KTAOF 0004; bit 2: KTCTL 0004; bit 3: KTCTL 0008; bit 4: KTCTL 0010; bit 5: RAMCTL 0006, KTCTL 0020; bit 6: RAMCTL 0006, KTCTL 0040; bit 7: RAMCTL 0006, KTCTL 0080; bit 8: RAMCTL 0006, KTCTL 0100; bit 9: RAMCTL 0006, KTCTL 0300; bit 10: RAMCTL 0006, KTCTL 0700; bit 11: RAMCTL 0006, KTCTL 0F00; bit 12: RAMCTL 0006, KTCTL 1F00; bit 13: RAMCTL 0006, KTCTL 3F00; bit 14: RAMCTL 0006, KTCTL 7F00; bit 15: RAMCTL 0006, KTCTL FF00.

When: VDP2 got each change in SGL's transfer after V-blank-in, 166 to 175 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slKtableRB`

`void slKtableRB(void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slKtableRB((void*)0x05E00000, K_LINE | K_2WORD | K_ON)`; `slKtableRB((void*)0x05E00000, K_DOT | K_2WORD | K_ON)`; `slKtableRB(nullptr, K_OFF)`.
- VDP2 RAMCTL: 1327 to 1321
- VDP2 VRAM 0x25e3ffd4, 2 bytes: C080 to 0000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slKtableRB((void*)0x05E00000, K_LINE | K_2WORD | K_ON)`: KTCTL 0100
- `slKtableRB((void*)0x05E00000, 0)`: no VDP2 register differs
- `slKtableRB((void*)0x05E00000, 0x1)`: KTCTL 0100
- `slKtableRB((void*)0x05E00000, 0x2)`: KTCTL 0200
- `slKtableRB((void*)0x05E00000, 0x4)`: KTCTL 0400
- `slKtableRB((void*)0x05E00000, 0x8)`: KTCTL 0800
- `slKtableRB((void*)0x05E00000, 0x10)`: KTCTL 1000
- `slKtableRB((void*)0x05E00000, 0x20)`: RAMCTL 1321, KTCTL 2000
- `slKtableRB((void*)0x05E00000, 0x40)`: RAMCTL 1321, KTCTL 4000
- `slKtableRB((void*)0x05E00000, 0x80)`: RAMCTL 1321, KTCTL 8000
- `slKtableRB((void*)0x05E00000, 0x100)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x200)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x400)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x800)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x1000)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x2000)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x4000)`: RAMCTL 1321
- `slKtableRB((void*)0x05E00000, 0x8000)`: RAMCTL 1321

Argument 2, bit by bit against 0 (the register bits that change): bit 0: KTCTL 0100; bit 1: KTCTL 0200; bit 2: KTCTL 0400; bit 3: KTCTL 0800; bit 4: KTCTL 1000; bit 5: RAMCTL 0006, KTCTL 2000; bit 6: RAMCTL 0006, KTCTL 4000; bit 7: RAMCTL 0006, KTCTL 8000; bit 8: RAMCTL 0006; bit 9: RAMCTL 0006; bit 10: RAMCTL 0006; bit 11: RAMCTL 0006; bit 12: RAMCTL 0006; bit 13: RAMCTL 0006; bit 14: RAMCTL 0006; bit 15: RAMCTL 0006.

When: VDP2 got each change in SGL's transfer after V-blank-in, 167 to 175 master cycles after the V-blank-in interrupt (11 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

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

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slOverPatRA(0x1234)`: OVPNRA 1234
- `slOverPatRA(0)`: no VDP2 register differs
- `slOverPatRA(0x1)`: OVPNRA 0001
- `slOverPatRA(0x2)`: OVPNRA 0002
- `slOverPatRA(0x4)`: OVPNRA 0004
- `slOverPatRA(0x8)`: OVPNRA 0008
- `slOverPatRA(0x10)`: OVPNRA 0010
- `slOverPatRA(0x20)`: OVPNRA 0020
- `slOverPatRA(0x40)`: OVPNRA 0040
- `slOverPatRA(0x80)`: OVPNRA 0080
- `slOverPatRA(0x100)`: OVPNRA 0100
- `slOverPatRA(0x200)`: OVPNRA 0200
- `slOverPatRA(0x400)`: OVPNRA 0400
- `slOverPatRA(0x800)`: OVPNRA 0800
- `slOverPatRA(0x1000)`: OVPNRA 1000
- `slOverPatRA(0x2000)`: OVPNRA 2000
- `slOverPatRA(0x4000)`: OVPNRA 4000
- `slOverPatRA(0x8000)`: OVPNRA 8000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: OVPNRA 0001; bit 1: OVPNRA 0002; bit 2: OVPNRA 0004; bit 3: OVPNRA 0008; bit 4: OVPNRA 0010; bit 5: OVPNRA 0020; bit 6: OVPNRA 0040; bit 7: OVPNRA 0080; bit 8: OVPNRA 0100; bit 9: OVPNRA 0200; bit 10: OVPNRA 0400; bit 11: OVPNRA 0800; bit 12: OVPNRA 1000; bit 13: OVPNRA 2000; bit 14: OVPNRA 4000; bit 15: OVPNRA 8000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slOverPatRB`

`void slOverPatRB(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverPatRB(1)`; `slOverPatRB(2)`; `slOverPatRB(3)`.
- VDP2 OVPNRB: 0000 to 0003

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slOverPatRB(1)`: OVPNRB 0001
- `slOverPatRB(0)`: no VDP2 register differs
- `slOverPatRB(0x1)`: OVPNRB 0001
- `slOverPatRB(0x2)`: OVPNRB 0002
- `slOverPatRB(0x4)`: OVPNRB 0004
- `slOverPatRB(0x8)`: OVPNRB 0008
- `slOverPatRB(0x10)`: OVPNRB 0010
- `slOverPatRB(0x20)`: OVPNRB 0020
- `slOverPatRB(0x40)`: OVPNRB 0040
- `slOverPatRB(0x80)`: OVPNRB 0080
- `slOverPatRB(0x100)`: OVPNRB 0100
- `slOverPatRB(0x200)`: OVPNRB 0200
- `slOverPatRB(0x400)`: OVPNRB 0400
- `slOverPatRB(0x800)`: OVPNRB 0800
- `slOverPatRB(0x1000)`: OVPNRB 1000
- `slOverPatRB(0x2000)`: OVPNRB 2000
- `slOverPatRB(0x4000)`: OVPNRB 4000
- `slOverPatRB(0x8000)`: OVPNRB 8000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: OVPNRB 0001; bit 1: OVPNRB 0002; bit 2: OVPNRB 0004; bit 3: OVPNRB 0008; bit 4: OVPNRB 0010; bit 5: OVPNRB 0020; bit 6: OVPNRB 0040; bit 7: OVPNRB 0080; bit 8: OVPNRB 0100; bit 9: OVPNRB 0200; bit 10: OVPNRB 0400; bit 11: OVPNRB 0800; bit 12: OVPNRB 1000; bit 13: OVPNRB 2000; bit 14: OVPNRB 4000; bit 15: OVPNRB 8000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slOverRA`

`void slOverRA(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverRA(0x0001)`; `slOverRA(0x0002)`; `slOverRA(0x0003)`.
- VDP2 PLSZ: 0000 to 0C00

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slOverRA(0x0001)`: PLSZ 0400
- `slOverRA(0)`: no VDP2 register differs
- `slOverRA(0x1)`: PLSZ 0400
- `slOverRA(0x2)`: PLSZ 0800
- `slOverRA(0x4)`: PLSZ 1000
- `slOverRA(0x8)`: PLSZ 3000
- `slOverRA(0x10)`: PLSZ 7000
- `slOverRA(0x20)`: PLSZ F000
- `slOverRA(0x40)`: PLSZ F000
- `slOverRA(0x80)`: PLSZ F000
- `slOverRA(0x100)`: PLSZ F000
- `slOverRA(0x200)`: PLSZ F000
- `slOverRA(0x400)`: PLSZ F000
- `slOverRA(0x800)`: PLSZ F000
- `slOverRA(0x1000)`: PLSZ F000
- `slOverRA(0x2000)`: PLSZ F000
- `slOverRA(0x4000)`: PLSZ F000
- `slOverRA(0x8000)`: PLSZ F000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 0400; bit 1: PLSZ 0800; bit 2: PLSZ 1000; bit 3: PLSZ 3000; bit 4: PLSZ 7000; bit 5: PLSZ F000; bit 6: PLSZ F000; bit 7: PLSZ F000; bit 8: PLSZ F000; bit 9: PLSZ F000; bit 10: PLSZ F000; bit 11: PLSZ F000; bit 12: PLSZ F000; bit 13: PLSZ F000; bit 14: PLSZ F000; bit 15: PLSZ F000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 161 master cycles after the V-blank-in interrupt (8 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slOverRB`

`void slOverRB(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slOverRB(1)`; `slOverRB(2)`; `slOverRB(3)`.
- VDP2 PLSZ: 0000 to C000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slOverRB(1)`: PLSZ 4000
- `slOverRB(0)`: no VDP2 register differs
- `slOverRB(0x1)`: PLSZ 4000
- `slOverRB(0x2)`: PLSZ 8000
- `slOverRB(0x4)`: no VDP2 register differs
- `slOverRB(0x8)`: no VDP2 register differs
- `slOverRB(0x10)`: no VDP2 register differs
- `slOverRB(0x20)`: no VDP2 register differs
- `slOverRB(0x40)`: no VDP2 register differs
- `slOverRB(0x80)`: no VDP2 register differs
- `slOverRB(0x100)`: no VDP2 register differs
- `slOverRB(0x200)`: no VDP2 register differs
- `slOverRB(0x400)`: no VDP2 register differs
- `slOverRB(0x800)`: no VDP2 register differs
- `slOverRB(0x1000)`: no VDP2 register differs
- `slOverRB(0x2000)`: no VDP2 register differs
- `slOverRB(0x4000)`: no VDP2 register differs
- `slOverRB(0x8000)`: no VDP2 register differs

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 4000; bit 1: PLSZ 8000; no register bit changes for bits 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (5 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPageNbg0`

`void slPageNbg0(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg0(cellAddr, palData, 0x01)`; `slPageNbg0(cellAddr, palData, 0x02)`; `slPageNbg0(cellAddr, palData, 0x03)`.
- VDP2 PNCN0: 800C to 0023

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPageNbg0(cellAddr, palData, 0x01)`: PNCN0 0061
- `slPageNbg0(cellAddr, palData, 0)`: PNCN0 0061
- `slPageNbg0(cellAddr, palData, 0x1)`: PNCN0 0061
- `slPageNbg0(cellAddr, palData, 0x2)`: PNCN0 0063
- `slPageNbg0(cellAddr, palData, 0x4)`: PNCN0 0065
- `slPageNbg0(cellAddr, palData, 0x8)`: PNCN0 0069
- `slPageNbg0(cellAddr, palData, 0x10)`: PNCN0 0071
- `slPageNbg0(cellAddr, palData, 0x20)`: PNCN0 0061
- `slPageNbg0(cellAddr, palData, 0x40)`: PNCN0 0061
- `slPageNbg0(cellAddr, palData, 0x80)`: PNCN0 00E1
- `slPageNbg0(cellAddr, palData, 0x100)`: PNCN0 0161
- `slPageNbg0(cellAddr, palData, 0x200)`: PNCN0 0261
- `slPageNbg0(cellAddr, palData, 0x400)`: PNCN0 0461
- `slPageNbg0(cellAddr, palData, 0x800)`: PNCN0 0861
- `slPageNbg0(cellAddr, palData, 0x1000)`: PNCN0 1061
- `slPageNbg0(cellAddr, palData, 0x2000)`: PNCN0 2061
- `slPageNbg0(cellAddr, palData, 0x4000)`: PNCN0 4061
- `slPageNbg0(cellAddr, palData, 0x8000)`: PNCN0 8061

Argument 3, bit by bit against 0 (the register bits that change): bit 1: PNCN0 0002; bit 2: PNCN0 0004; bit 3: PNCN0 0008; bit 4: PNCN0 0010; bit 7: PNCN0 0080; bit 8: PNCN0 0100; bit 9: PNCN0 0200; bit 10: PNCN0 0400; bit 11: PNCN0 0800; bit 12: PNCN0 1000; bit 13: PNCN0 2000; bit 14: PNCN0 4000; bit 15: PNCN0 8000; no register bit changes for bits 0, 5, 6.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPageNbg1`

`void slPageNbg1(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg1(cellAddr, palAddr, mapMode)`.
- VDP2 PNCN1: C00C to 0001

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPageNbg1(cellAddr, palAddr, mapMode)`: PNCN1 0001
- `slPageNbg1(cellAddr, palAddr, 0)`: PNCN1 0000
- `slPageNbg1(cellAddr, palAddr, 0x1)`: PNCN1 0001
- `slPageNbg1(cellAddr, palAddr, 0x2)`: PNCN1 0002
- `slPageNbg1(cellAddr, palAddr, 0x4)`: PNCN1 0004
- `slPageNbg1(cellAddr, palAddr, 0x8)`: PNCN1 0008
- `slPageNbg1(cellAddr, palAddr, 0x10)`: PNCN1 0010
- `slPageNbg1(cellAddr, palAddr, 0x20)`: PNCN1 0020
- `slPageNbg1(cellAddr, palAddr, 0x40)`: PNCN1 0040
- `slPageNbg1(cellAddr, palAddr, 0x80)`: PNCN1 0080
- `slPageNbg1(cellAddr, palAddr, 0x100)`: PNCN1 0100
- `slPageNbg1(cellAddr, palAddr, 0x200)`: PNCN1 0200
- `slPageNbg1(cellAddr, palAddr, 0x400)`: PNCN1 0400
- `slPageNbg1(cellAddr, palAddr, 0x800)`: PNCN1 0800
- `slPageNbg1(cellAddr, palAddr, 0x1000)`: PNCN1 1000
- `slPageNbg1(cellAddr, palAddr, 0x2000)`: PNCN1 2000
- `slPageNbg1(cellAddr, palAddr, 0x4000)`: PNCN1 4000
- `slPageNbg1(cellAddr, palAddr, 0x8000)`: PNCN1 8000

Argument 3, bit by bit against 0 (the register bits that change): bit 0: PNCN1 0001; bit 1: PNCN1 0002; bit 2: PNCN1 0004; bit 3: PNCN1 0008; bit 4: PNCN1 0010; bit 5: PNCN1 0020; bit 6: PNCN1 0040; bit 7: PNCN1 0080; bit 8: PNCN1 0100; bit 9: PNCN1 0200; bit 10: PNCN1 0400; bit 11: PNCN1 0800; bit 12: PNCN1 1000; bit 13: PNCN1 2000; bit 14: PNCN1 4000; bit 15: PNCN1 8000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPageNbg2`

`void slPageNbg2(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg2(cell_addr, palette, mode)`; `slPageNbg2((void *)0x00030000, (void *)0x00040000, 2)`; `slPageNbg2((void *)0x00050000, (void *)0x00060000, 3)`.
- VDP2 PNCN2: C000 to 000B

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPageNbg2(cell_addr, palette, mode)`: PNCN2 0003
- `slPageNbg2(cell_addr, palette, 0)`: PNCN2 0002
- `slPageNbg2(cell_addr, palette, 0x1)`: PNCN2 0003
- `slPageNbg2(cell_addr, palette, 0x2)`: PNCN2 0002
- `slPageNbg2(cell_addr, palette, 0x4)`: PNCN2 0006
- `slPageNbg2(cell_addr, palette, 0x8)`: PNCN2 000A
- `slPageNbg2(cell_addr, palette, 0x10)`: PNCN2 0012
- `slPageNbg2(cell_addr, palette, 0x20)`: PNCN2 0022
- `slPageNbg2(cell_addr, palette, 0x40)`: PNCN2 0042
- `slPageNbg2(cell_addr, palette, 0x80)`: PNCN2 0082
- `slPageNbg2(cell_addr, palette, 0x100)`: PNCN2 0102
- `slPageNbg2(cell_addr, palette, 0x200)`: PNCN2 0202
- `slPageNbg2(cell_addr, palette, 0x400)`: PNCN2 0402
- `slPageNbg2(cell_addr, palette, 0x800)`: PNCN2 0802
- `slPageNbg2(cell_addr, palette, 0x1000)`: PNCN2 1002
- `slPageNbg2(cell_addr, palette, 0x2000)`: PNCN2 2002
- `slPageNbg2(cell_addr, palette, 0x4000)`: PNCN2 4002
- `slPageNbg2(cell_addr, palette, 0x8000)`: PNCN2 8002

Argument 3, bit by bit against 0 (the register bits that change): bit 0: PNCN2 0001; bit 2: PNCN2 0004; bit 3: PNCN2 0008; bit 4: PNCN2 0010; bit 5: PNCN2 0020; bit 6: PNCN2 0040; bit 7: PNCN2 0080; bit 8: PNCN2 0100; bit 9: PNCN2 0200; bit 10: PNCN2 0400; bit 11: PNCN2 0800; bit 12: PNCN2 1000; bit 13: PNCN2 2000; bit 14: PNCN2 4000; bit 15: PNCN2 8000; no register bit changes for bit 1.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPageNbg3`

`void slPageNbg3(void *, void *, uint16_t)`

Sets NBG3's pattern name control: slPageNbg3(cell address 0x25E20000, color address 0x25F00200, PNB_1WORD | CN_12BIT) left PNCN3 C024: bit 15 and bit 14 set from PNB_1WORD and CN_12BIT, and the low bits from the two addresses.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, PNB_1WORD | CN_12BIT)`.
- VDP2 PNCN3: C000 to C024

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, PNB_1WORD | CN_12BIT)`: PNCN3 C024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0)`: PNCN3 0024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x1)`: PNCN3 0025
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x2)`: PNCN3 0026
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x4)`: PNCN3 0024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x8)`: PNCN3 002C
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x10)`: PNCN3 0034
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x20)`: PNCN3 0024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x40)`: PNCN3 0064
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x80)`: PNCN3 00A4
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x100)`: PNCN3 0124
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x200)`: PNCN3 0224
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x400)`: PNCN3 0424
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x800)`: PNCN3 0824
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x1000)`: PNCN3 1024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x2000)`: PNCN3 2024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x4000)`: PNCN3 4024
- `slPageNbg3((void *)0x25E20000, (void *)0x25F00200, 0x8000)`: PNCN3 8024

Argument 3, bit by bit against 0 (the register bits that change): bit 0: PNCN3 0001; bit 1: PNCN3 0002; bit 3: PNCN3 0008; bit 4: PNCN3 0010; bit 6: PNCN3 0040; bit 7: PNCN3 0080; bit 8: PNCN3 0100; bit 9: PNCN3 0200; bit 10: PNCN3 0400; bit 11: PNCN3 0800; bit 12: PNCN3 1000; bit 13: PNCN3 2000; bit 14: PNCN3 4000; bit 15: PNCN3 8000; no register bit changes for bits 2, 5.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: which bits come from the cell address and which from the color address; other data types.

## `slPageRbg0`

`void slPageRbg0(void *, void *, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPageRbg0((void*)cell_addr, (void*)tile_pal, map_mode)`; `slPageRbg0((void*)0x00100020, (void*)tile_pal, 0x0001)`; `slPageRbg0((void*)0x00100040, (void*)tile_pal, 0x0002)`.
- VDP2 PNCR: C000 to 0022

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, map_mode)`: PNCR 0060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0)`: PNCR 0060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x1)`: PNCR 0061
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x2)`: PNCR 0062
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x4)`: PNCR 0064
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x8)`: PNCR 0068
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x10)`: PNCR 0070
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x20)`: PNCR 0060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x40)`: PNCR 0060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x80)`: PNCR 00E0
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x100)`: PNCR 0160
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x200)`: PNCR 0260
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x400)`: PNCR 0460
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x800)`: PNCR 0860
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x1000)`: PNCR 1060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x2000)`: PNCR 2060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x4000)`: PNCR 4060
- `slPageRbg0((void*)cell_addr, (void*)tile_pal, 0x8000)`: PNCR 8060

Argument 3, bit by bit against 0 (the register bits that change): bit 0: PNCR 0001; bit 1: PNCR 0002; bit 2: PNCR 0004; bit 3: PNCR 0008; bit 4: PNCR 0010; bit 7: PNCR 0080; bit 8: PNCR 0100; bit 9: PNCR 0200; bit 10: PNCR 0400; bit 11: PNCR 0800; bit 12: PNCR 1000; bit 13: PNCR 2000; bit 14: PNCR 4000; bit 15: PNCR 8000; no register bit changes for bits 5, 6.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 159 master cycles after the V-blank-in interrupt (16 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPlaneNbg0`

`void slPlaneNbg0(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg0(0x100)`; `slPlaneNbg0(0x200)`.
- returned (ret1): 00000000
- returned (ret2): 00000000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPlaneNbg0(0x100)`: printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0)`: printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x1)`: PLSZ 0001; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x2)`: PLSZ 0002; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x4)`: PLSZ 0004; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x8)`: PLSZ 000C; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x10)`: PLSZ 001C; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x20)`: PLSZ 003C; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x40)`: PLSZ 007C; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x80)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x100)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x200)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x400)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x800)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x1000)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x2000)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x4000)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000
- `slPlaneNbg0(0x8000)`: PLSZ 00FC; printed ret1=00000000 ret2=00000000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 0001; bit 1: PLSZ 0002; bit 2: PLSZ 0004; bit 3: PLSZ 000C; bit 4: PLSZ 001C; bit 5: PLSZ 003C; bit 6: PLSZ 007C; bit 7: PLSZ 00FC; bit 8: PLSZ 00FC; bit 9: PLSZ 00FC; bit 10: PLSZ 00FC; bit 11: PLSZ 00FC; bit 12: PLSZ 00FC; bit 13: PLSZ 00FC; bit 14: PLSZ 00FC; bit 15: PLSZ 00FC.

When: 8 of 8 variants wrote VDP2 during the call; the others in the transfer after V-blank-in.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPlaneNbg1`

`void slPlaneNbg1(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg1(1)`; `slPlaneNbg1(2)`; `slPlaneNbg1(4)`.
- VDP2 PLSZ: 0000 to 0010

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPlaneNbg1(1)`: PLSZ 0004
- `slPlaneNbg1(0)`: no VDP2 register differs
- `slPlaneNbg1(0x1)`: PLSZ 0004
- `slPlaneNbg1(0x2)`: PLSZ 0008
- `slPlaneNbg1(0x4)`: PLSZ 0010
- `slPlaneNbg1(0x8)`: PLSZ 0030
- `slPlaneNbg1(0x10)`: PLSZ 0070
- `slPlaneNbg1(0x20)`: PLSZ 00F0
- `slPlaneNbg1(0x40)`: PLSZ 00F0
- `slPlaneNbg1(0x80)`: PLSZ 00F0
- `slPlaneNbg1(0x100)`: PLSZ 00F0
- `slPlaneNbg1(0x200)`: PLSZ 00F0
- `slPlaneNbg1(0x400)`: PLSZ 00F0
- `slPlaneNbg1(0x800)`: PLSZ 00F0
- `slPlaneNbg1(0x1000)`: PLSZ 00F0
- `slPlaneNbg1(0x2000)`: PLSZ 00F0
- `slPlaneNbg1(0x4000)`: PLSZ 00F0
- `slPlaneNbg1(0x8000)`: PLSZ 00F0

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 0004; bit 1: PLSZ 0008; bit 2: PLSZ 0010; bit 3: PLSZ 0030; bit 4: PLSZ 0070; bit 5: PLSZ 00F0; bit 6: PLSZ 00F0; bit 7: PLSZ 00F0; bit 8: PLSZ 00F0; bit 9: PLSZ 00F0; bit 10: PLSZ 00F0; bit 11: PLSZ 00F0; bit 12: PLSZ 00F0; bit 13: PLSZ 00F0; bit 14: PLSZ 00F0; bit 15: PLSZ 00F0.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (8 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPlaneNbg2`

`void slPlaneNbg2(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg2(0x01)`; `slPlaneNbg2(0x02)`; `slPlaneNbg2(0x03)`.
- VDP2 PLSZ: 0000 to 0030

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPlaneNbg2(0x01)`: PLSZ 0010
- `slPlaneNbg2(0)`: no VDP2 register differs
- `slPlaneNbg2(0x1)`: PLSZ 0010
- `slPlaneNbg2(0x2)`: PLSZ 0020
- `slPlaneNbg2(0x4)`: PLSZ 0040
- `slPlaneNbg2(0x8)`: PLSZ 00C0
- `slPlaneNbg2(0x10)`: PLSZ 00C0
- `slPlaneNbg2(0x20)`: PLSZ 00C0
- `slPlaneNbg2(0x40)`: PLSZ 00C0
- `slPlaneNbg2(0x80)`: PLSZ 00C0
- `slPlaneNbg2(0x100)`: PLSZ 00C0
- `slPlaneNbg2(0x200)`: PLSZ 00C0
- `slPlaneNbg2(0x400)`: PLSZ 00C0
- `slPlaneNbg2(0x800)`: PLSZ 00C0
- `slPlaneNbg2(0x1000)`: PLSZ 00C0
- `slPlaneNbg2(0x2000)`: PLSZ 00C0
- `slPlaneNbg2(0x4000)`: PLSZ 00C0
- `slPlaneNbg2(0x8000)`: PLSZ 00C0

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 0010; bit 1: PLSZ 0020; bit 2: PLSZ 0040; bit 3: PLSZ 00C0; bit 4: PLSZ 00C0; bit 5: PLSZ 00C0; bit 6: PLSZ 00C0; bit 7: PLSZ 00C0; bit 8: PLSZ 00C0; bit 9: PLSZ 00C0; bit 10: PLSZ 00C0; bit 11: PLSZ 00C0; bit 12: PLSZ 00C0; bit 13: PLSZ 00C0; bit 14: PLSZ 00C0; bit 15: PLSZ 00C0.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (6 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPlaneNbg3`

`void slPlaneNbg3(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneNbg3(PL_SIZE_1x1)`; `slPlaneNbg3(PL_SIZE_2x1)`; `slPlaneNbg3(PL_SIZE_2x2)`.
- VDP2 PLSZ: 0000 to 00C0

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPlaneNbg3(PL_SIZE_1x1)`: no VDP2 register differs
- `slPlaneNbg3(0)`: no VDP2 register differs
- `slPlaneNbg3(0x1)`: PLSZ 0040
- `slPlaneNbg3(0x2)`: PLSZ 0080
- `slPlaneNbg3(0x4)`: no VDP2 register differs
- `slPlaneNbg3(0x8)`: no VDP2 register differs
- `slPlaneNbg3(0x10)`: no VDP2 register differs
- `slPlaneNbg3(0x20)`: no VDP2 register differs
- `slPlaneNbg3(0x40)`: no VDP2 register differs
- `slPlaneNbg3(0x80)`: no VDP2 register differs
- `slPlaneNbg3(0x100)`: no VDP2 register differs
- `slPlaneNbg3(0x200)`: no VDP2 register differs
- `slPlaneNbg3(0x400)`: no VDP2 register differs
- `slPlaneNbg3(0x800)`: no VDP2 register differs
- `slPlaneNbg3(0x1000)`: no VDP2 register differs
- `slPlaneNbg3(0x2000)`: no VDP2 register differs
- `slPlaneNbg3(0x4000)`: no VDP2 register differs
- `slPlaneNbg3(0x8000)`: no VDP2 register differs

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 0040; bit 1: PLSZ 0080; no register bit changes for bits 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 152 to 153 master cycles after the V-blank-in interrupt (3 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPlaneRA`

`void slPlaneRA(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneRA(0x0002)`; `slPlaneRA(0x0004)`; `slPlaneRA(0x0008)`.
- VDP2 PLSZ: 0000 to 0C00

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPlaneRA(0x0002)`: PLSZ 0200
- `slPlaneRA(0)`: no VDP2 register differs
- `slPlaneRA(0x1)`: PLSZ 0100
- `slPlaneRA(0x2)`: PLSZ 0200
- `slPlaneRA(0x4)`: PLSZ 0400
- `slPlaneRA(0x8)`: PLSZ 0C00
- `slPlaneRA(0x10)`: PLSZ 1C00
- `slPlaneRA(0x20)`: PLSZ 3C00
- `slPlaneRA(0x40)`: PLSZ 7C00
- `slPlaneRA(0x80)`: PLSZ FC00
- `slPlaneRA(0x100)`: PLSZ FC00
- `slPlaneRA(0x200)`: PLSZ FC00
- `slPlaneRA(0x400)`: PLSZ FC00
- `slPlaneRA(0x800)`: PLSZ FC00
- `slPlaneRA(0x1000)`: PLSZ FC00
- `slPlaneRA(0x2000)`: PLSZ FC00
- `slPlaneRA(0x4000)`: PLSZ FC00
- `slPlaneRA(0x8000)`: PLSZ FC00

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 0100; bit 1: PLSZ 0200; bit 2: PLSZ 0400; bit 3: PLSZ 0C00; bit 4: PLSZ 1C00; bit 5: PLSZ 3C00; bit 6: PLSZ 7C00; bit 7: PLSZ FC00; bit 8: PLSZ FC00; bit 9: PLSZ FC00; bit 10: PLSZ FC00; bit 11: PLSZ FC00; bit 12: PLSZ FC00; bit 13: PLSZ FC00; bit 14: PLSZ FC00; bit 15: PLSZ FC00.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (10 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPlaneRB`

`void slPlaneRB(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPlaneRB(0x00)`; `slPlaneRB(0x01)`; `slPlaneRB(0x02)`.
- VDP2 PLSZ: 0000 to 2000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPlaneRB(0x00)`: no VDP2 register differs
- `slPlaneRB(0)`: no VDP2 register differs
- `slPlaneRB(0x1)`: PLSZ 1000
- `slPlaneRB(0x2)`: PLSZ 2000
- `slPlaneRB(0x4)`: PLSZ 4000
- `slPlaneRB(0x8)`: PLSZ C000
- `slPlaneRB(0x10)`: PLSZ C000
- `slPlaneRB(0x20)`: PLSZ C000
- `slPlaneRB(0x40)`: PLSZ C000
- `slPlaneRB(0x80)`: PLSZ C000
- `slPlaneRB(0x100)`: PLSZ C000
- `slPlaneRB(0x200)`: PLSZ C000
- `slPlaneRB(0x400)`: PLSZ C000
- `slPlaneRB(0x800)`: PLSZ C000
- `slPlaneRB(0x1000)`: PLSZ C000
- `slPlaneRB(0x2000)`: PLSZ C000
- `slPlaneRB(0x4000)`: PLSZ C000
- `slPlaneRB(0x8000)`: PLSZ C000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: PLSZ 1000; bit 1: PLSZ 2000; bit 2: PLSZ 4000; bit 3: PLSZ C000; bit 4: PLSZ C000; bit 5: PLSZ C000; bit 6: PLSZ C000; bit 7: PLSZ C000; bit 8: PLSZ C000; bit 9: PLSZ C000; bit 10: PLSZ C000; bit 11: PLSZ C000; bit 12: PLSZ C000; bit 13: PLSZ C000; bit 14: PLSZ C000; bit 15: PLSZ C000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 153 master cycles after the V-blank-in interrupt (4 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slPriority`

`void slPriority(int16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPriority(0, 3)`; `slPriority(1, 1)`; `slPriority(2, 2)`.
- VDP2 PRINA: 0307 to 0301
- VDP2 PRINB: 0102 to 0202

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slPriority(0, 3)`: no VDP2 register differs
- `slPriority(0, 3)`: no VDP2 register differs
- `slPriority(1, 3)`: PRINA 0303
- `slPriority(-1, 3)`: PRISD 0503, PRINA 0303
- `slPriority(2, 3)`: PRISD 0503, PRINA 0303, PRINB 0302
- `slPriority(100, 3)`: PRISD 0503, PRINA 0303, PRINB 0302
- `slPriority(-100, 3)`: SCXN3 0300, PRISD 0503, PRINA 0303, PRINB 0302
- `slPriority(255, 3)`: SCXN3 0300, PRISD 0503, PRINA 0303, PRINB 0302
- `slPriority(0x7FFF, 3)`: SCXN3 0300, PRISD 0503, PRINA 0303, PRINB 0302
- `slPriority(0, 0)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x1)`: SCXN3 0300, PRISD 0503, PRINA 0103, PRINB 0302
- `slPriority(0, 0x2)`: SCXN3 0300, PRISD 0503, PRINA 0203, PRINB 0302
- `slPriority(0, 0x4)`: SCXN3 0300, PRISD 0503, PRINA 0403, PRINB 0302
- `slPriority(0, 0x8)`: SCXN3 0300, PRISD 0503, PRINA 0803, PRINB 0302
- `slPriority(0, 0x10)`: SCXN3 0300, PRISD 0503, PRINA 1003, PRINB 0302
- `slPriority(0, 0x20)`: SCXN3 0300, PRISD 0503, PRINA 2003, PRINB 0302
- `slPriority(0, 0x40)`: SCXN3 0300, PRISD 0503, PRINA 4003, PRINB 0302
- `slPriority(0, 0x80)`: SCXN3 0300, PRISD 0503, PRINA 8003, PRINB 0302
- `slPriority(0, 0x100)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x200)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x400)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x800)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x1000)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x2000)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x4000)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302
- `slPriority(0, 0x8000)`: SCXN3 0300, PRISD 0503, PRINA 0003, PRINB 0302

Argument 2, bit by bit against 0 (the register bits that change): bit 0: PRINA 0100; bit 1: PRINA 0200; bit 2: PRINA 0400; bit 3: PRINA 0800; bit 4: PRINA 1000; bit 5: PRINA 2000; bit 6: PRINA 4000; bit 7: PRINA 8000; no register bit changes for bits 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (14 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slRparaInitSet`

`void slRparaInitSet(ROTSCROLL *)`

//? Not measured: no probe case yet (it takes a ROTSCROLL structure to fill).

## `slRparaMode`

`void slRparaMode(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slRparaMode(1)`; `slRparaMode(2)`; `slRparaMode(4)`.
- VDP2 RPMD: 0000 to 0004

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRparaMode(1)`: RPMD 0001
- `slRparaMode(0)`: no VDP2 register differs
- `slRparaMode(0x1)`: RPMD 0001
- `slRparaMode(0x2)`: RPMD 0002
- `slRparaMode(0x4)`: RPMD 0004
- `slRparaMode(0x8)`: RPMD 0008
- `slRparaMode(0x10)`: RPMD 0010
- `slRparaMode(0x20)`: RPMD 0020
- `slRparaMode(0x40)`: RPMD 0040
- `slRparaMode(0x80)`: RPMD 0080
- `slRparaMode(0x100)`: RPMD 0100
- `slRparaMode(0x200)`: RPMD 0200
- `slRparaMode(0x400)`: RPMD 0400
- `slRparaMode(0x800)`: RPMD 0800
- `slRparaMode(0x1000)`: RPMD 1000
- `slRparaMode(0x2000)`: RPMD 2000
- `slRparaMode(0x4000)`: RPMD 4000
- `slRparaMode(0x8000)`: RPMD 8000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: RPMD 0001; bit 1: RPMD 0002; bit 2: RPMD 0004; bit 3: RPMD 0008; bit 4: RPMD 0010; bit 5: RPMD 0020; bit 6: RPMD 0040; bit 7: RPMD 0080; bit 8: RPMD 0100; bit 9: RPMD 0200; bit 10: RPMD 0400; bit 11: RPMD 0800; bit 12: RPMD 1000; bit 13: RPMD 2000; bit 14: RPMD 4000; bit 15: RPMD 8000.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (18 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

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

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrAutoDisp(0x01)`: CYCB0L FFFF, CYCB1L 044F, CYCB1U EEEE, BGON 0001; printed ret1=00000000
- `slScrAutoDisp(0)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x1)`: CYCB0L FFFF, CYCB1L 044F, CYCB1U EEEE, BGON 0001; printed ret1=00000000
- `slScrAutoDisp(0x2)`: CYCB0L FFFF, CYCB1L 155F, CYCB1U EEEE, BGON 0002; printed ret1=00000000
- `slScrAutoDisp(0x4)`: CYCA0L 26FE, CYCA1L FFFE, CYCB1L FEEE, CYCB1U EEEE, BGON 0004; printed ret1=00000000
- `slScrAutoDisp(0x8)`: CYCA0L 37FE, CYCA1L FFFE, CYCB1L FEEE, CYCB1U EEEE, BGON 0008; printed ret1=00000000
- `slScrAutoDisp(0x10)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0010; printed ret1=00000000
- `slScrAutoDisp(0x20)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0020; printed ret1=00000000
- `slScrAutoDisp(0x40)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0040; printed ret1=00000000
- `slScrAutoDisp(0x80)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0080; printed ret1=00000000
- `slScrAutoDisp(0x100)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x200)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x400)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x800)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x1000)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x2000)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x4000)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x8000)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000
- `slScrAutoDisp(0x80000000)`: CYCB1L FEEE, CYCB1U EEEE, BGON 0000; printed ret1=00000000

Argument 1, bit by bit against 0 (the register bits that change): bit 0: CYCB0L 0111, CYCB1L FAA1, BGON 0001; bit 1: CYCB0L 0111, CYCB1L EBB1, BGON 0002; bit 2: CYCA0L D810, CYCA1L 0110, BGON 0004; bit 3: CYCA0L C910, CYCA1L 0110, BGON 0008; bit 4: BGON 0010; bit 5: BGON 0020; bit 6: BGON 0040; bit 7: BGON 0080; no register bit changes for bits 8, 9, 10, 11, 12, 13, 14, 15, 31.

When: 11 of 11 variants wrote VDP2 during the call; the others in the transfer after V-blank-in.

//? Not measured: values outside the sweep, and arguments swept together.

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

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrPosNbg0(toFIXED(12.5), toFIXED(-3.0))`: SCXIN0 000C, SCXDN0 8000, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(0.0), toFIXED(-3.0))`: SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(1.0), toFIXED(-3.0))`: SCXIN0 0001, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(-1.0), toFIXED(-3.0))`: SCXIN0 FFFF, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(0.5), toFIXED(-3.0))`: SCXDN0 8000, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(12.75), toFIXED(-3.0))`: SCXIN0 000C, SCXDN0 C000, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(-100.25), toFIXED(-3.0))`: SCXIN0 FF9B, SCXDN0 C000, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(1000.0), toFIXED(-3.0))`: SCXIN0 03E8, SCYIN0 FFFD
- `slScrPosNbg0(toFIXED(12.5), toFIXED(0.0))`: SCXIN0 000C, SCXDN0 8000
- `slScrPosNbg0(toFIXED(12.5), toFIXED(1.0))`: SCXIN0 000C, SCXDN0 8000, SCYIN0 0001
- `slScrPosNbg0(toFIXED(12.5), toFIXED(-1.0))`: SCXIN0 000C, SCXDN0 8000, SCYIN0 FFFF
- `slScrPosNbg0(toFIXED(12.5), toFIXED(0.5))`: SCXIN0 000C, SCXDN0 8000, SCYDN0 8000
- `slScrPosNbg0(toFIXED(12.5), toFIXED(12.75))`: SCXIN0 000C, SCXDN0 8000, SCYIN0 000C, SCYDN0 C000
- `slScrPosNbg0(toFIXED(12.5), toFIXED(-100.25))`: SCXIN0 000C, SCXDN0 8000, SCYIN0 FF9B, SCYDN0 C000
- `slScrPosNbg0(toFIXED(12.5), toFIXED(1000.0))`: SCXIN0 000C, SCXDN0 8000, SCYIN0 03E8

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 159 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: a y with a fraction (SCYDN0 stayed 0000); whether VDP2 is written at the call or at the next V-blank.

## `slScrPosNbg1`

`void slScrPosNbg1(FIXED, FIXED)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg1(toFIXED(5.5), toFIXED(2.5))`.
- VDP2 SCXIN1: 0000 to 0005
- VDP2 SCXDN1: 0000 to 8000
- VDP2 SCYIN1: 0000 to 0002
- VDP2 SCYDN1: 0000 to 8000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrPosNbg1(toFIXED(5.5), toFIXED(2.5))`: SCXIN1 0005, SCXDN1 8000, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(0.0), toFIXED(2.5))`: SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(1.0), toFIXED(2.5))`: SCXIN1 0001, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(-1.0), toFIXED(2.5))`: SCXIN1 FFFF, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(0.5), toFIXED(2.5))`: SCXDN1 8000, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(12.75), toFIXED(2.5))`: SCXIN1 000C, SCXDN1 C000, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(-100.25), toFIXED(2.5))`: SCXIN1 FF9B, SCXDN1 C000, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(1000.0), toFIXED(2.5))`: SCXIN1 03E8, SCYIN1 0002, SCYDN1 8000
- `slScrPosNbg1(toFIXED(5.5), toFIXED(0.0))`: SCXIN1 0005, SCXDN1 8000
- `slScrPosNbg1(toFIXED(5.5), toFIXED(1.0))`: SCXIN1 0005, SCXDN1 8000, SCYIN1 0001
- `slScrPosNbg1(toFIXED(5.5), toFIXED(-1.0))`: SCXIN1 0005, SCXDN1 8000, SCYIN1 FFFF
- `slScrPosNbg1(toFIXED(5.5), toFIXED(0.5))`: SCXIN1 0005, SCXDN1 8000, SCYDN1 8000
- `slScrPosNbg1(toFIXED(5.5), toFIXED(12.75))`: SCXIN1 0005, SCXDN1 8000, SCYIN1 000C, SCYDN1 C000
- `slScrPosNbg1(toFIXED(5.5), toFIXED(-100.25))`: SCXIN1 0005, SCXDN1 8000, SCYIN1 FF9B, SCYDN1 C000
- `slScrPosNbg1(toFIXED(5.5), toFIXED(1000.0))`: SCXIN1 0005, SCXDN1 8000, SCYIN1 03E8

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slScrPosNbg2`

`void slScrPosNbg2(FIXED, FIXED)`

Sets NBG2's scroll position, integer part only: x = 12.5 left SCXN2 000C, y = -3.0 left SCYN2 FFFD; NBG2 has no fraction register.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg2(toFIXED(12.5), toFIXED(-3.0))`.
- VDP2 SCXN2: 0000 to 000C
- VDP2 SCYN2: 0000 to FFFD

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrPosNbg2(toFIXED(12.5), toFIXED(-3.0))`: SCXN2 000C, SCYN2 FFFD
- `slScrPosNbg2(toFIXED(0.0), toFIXED(-3.0))`: SCYN2 FFFD
- `slScrPosNbg2(toFIXED(1.0), toFIXED(-3.0))`: SCXN2 0001, SCYN2 FFFD
- `slScrPosNbg2(toFIXED(-1.0), toFIXED(-3.0))`: SCXN2 FFFF, SCYN2 FFFD
- `slScrPosNbg2(toFIXED(0.5), toFIXED(-3.0))`: SCYN2 FFFD
- `slScrPosNbg2(toFIXED(12.75), toFIXED(-3.0))`: SCXN2 000C, SCYN2 FFFD
- `slScrPosNbg2(toFIXED(-100.25), toFIXED(-3.0))`: SCXN2 FF9B, SCYN2 FFFD
- `slScrPosNbg2(toFIXED(1000.0), toFIXED(-3.0))`: SCXN2 03E8, SCYN2 FFFD
- `slScrPosNbg2(toFIXED(12.5), toFIXED(0.0))`: SCXN2 000C
- `slScrPosNbg2(toFIXED(12.5), toFIXED(1.0))`: SCXN2 000C, SCYN2 0001
- `slScrPosNbg2(toFIXED(12.5), toFIXED(-1.0))`: SCXN2 000C, SCYN2 FFFF
- `slScrPosNbg2(toFIXED(12.5), toFIXED(0.5))`: SCXN2 000C
- `slScrPosNbg2(toFIXED(12.5), toFIXED(12.75))`: SCXN2 000C, SCYN2 000C
- `slScrPosNbg2(toFIXED(12.5), toFIXED(-100.25))`: SCXN2 000C, SCYN2 FF9B
- `slScrPosNbg2(toFIXED(12.5), toFIXED(1000.0))`: SCXN2 000C, SCYN2 03E8

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: other argument values; whether VDP2 is written at the call or at the next V-blank.

## `slScrPosNbg3`

`void slScrPosNbg3(FIXED, FIXED)`

Sets NBG3's scroll position, integer part only: the last call, x = 100 and y = -100, left SCXN3 0064 and SCYN3 FF9C.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrPosNbg3(toFIXED(10.0), toFIXED(20.0))`; `slScrPosNbg3(toFIXED(-5.5), toFIXED(0.25))`; `slScrPosNbg3(toFIXED(100.0), toFIXED(-100.0))`.
- VDP2 SCXN3: 0000 to 0064
- VDP2 SCYN3: 0000 to FF9C

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrPosNbg3(toFIXED(10.0), toFIXED(20.0))`: SCXN3 000A, SCYN3 0014
- `slScrPosNbg3(toFIXED(0.0), toFIXED(20.0))`: SCYN3 0014
- `slScrPosNbg3(toFIXED(1.0), toFIXED(20.0))`: SCXN3 0001, SCYN3 0014
- `slScrPosNbg3(toFIXED(-1.0), toFIXED(20.0))`: SCXN3 FFFF, SCYN3 0014
- `slScrPosNbg3(toFIXED(0.5), toFIXED(20.0))`: SCYN3 0014
- `slScrPosNbg3(toFIXED(12.75), toFIXED(20.0))`: SCXN3 000C, SCYN3 0014
- `slScrPosNbg3(toFIXED(-100.25), toFIXED(20.0))`: SCXN3 FF9B, SCYN3 0014
- `slScrPosNbg3(toFIXED(1000.0), toFIXED(20.0))`: SCXN3 03E8, SCYN3 0014
- `slScrPosNbg3(toFIXED(10.0), toFIXED(0.0))`: SCXN3 000A
- `slScrPosNbg3(toFIXED(10.0), toFIXED(1.0))`: SCXN3 000A, SCYN3 0001
- `slScrPosNbg3(toFIXED(10.0), toFIXED(-1.0))`: SCXN3 000A, SCYN3 FFFF
- `slScrPosNbg3(toFIXED(10.0), toFIXED(0.5))`: SCXN3 000A
- `slScrPosNbg3(toFIXED(10.0), toFIXED(12.75))`: SCXN3 000A, SCYN3 000C
- `slScrPosNbg3(toFIXED(10.0), toFIXED(-100.25))`: SCXN3 000A, SCYN3 FF9B
- `slScrPosNbg3(toFIXED(10.0), toFIXED(1000.0))`: SCXN3 000A, SCYN3 03E8

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: what the earlier calls left (one has fractions, -5.5 and 0.25, which NBG3's integer-only registers cannot hold); when VDP2 is written.

## `slScrScaleNbg0`

`void slScrScaleNbg0(FIXED, FIXED)`

Sets NBG0's scale, written as the reciprocal: the last call, x scale 4.0 and y scale 1.0, left ZMXIN0 0000 and ZMXDN0 4000 (an increment of 0.25 per dot, 1 / 4.0), and the y increment at 1.0 as before.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrScaleNbg0(toFIXED(1.5), toFIXED(2.0))`; `slScrScaleNbg0(toFIXED(0.5), toFIXED(0.25))`; `slScrScaleNbg0(toFIXED(4.0), toFIXED(1.0))`.
- VDP2 ZMXIN0: 0001 to 0000
- VDP2 ZMXDN0: 0000 to 4000

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(2.0))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(0.0), toFIXED(2.0))`: ZMXIN0 7FFF, ZMXDN0 FFFF, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(1.0), toFIXED(2.0))`: ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(-1.0), toFIXED(2.0))`: ZMXIN0 FFFF, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(0.5), toFIXED(2.0))`: ZMXIN0 0002, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(12.75), toFIXED(2.0))`: ZMXIN0 0000, ZMXDN0 1414, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(-100.25), toFIXED(2.0))`: ZMXIN0 FFFF, ZMXDN0 FD73, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(1000.0), toFIXED(2.0))`: ZMXIN0 0000, ZMXDN0 0041, ZMYIN0 0000, ZMYDN0 8000
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(0.0))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 7FFF, ZMYDN0 FFFF
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(1.0))`: ZMXIN0 0000, ZMXDN0 AAAA
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(-1.0))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 FFFF
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(0.5))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 0002
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(12.75))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 0000, ZMYDN0 1414
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(-100.25))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 FFFF, ZMYDN0 FD73
- `slScrScaleNbg0(toFIXED(1.5), toFIXED(1000.0))`: ZMXIN0 0000, ZMXDN0 AAAA, ZMYIN0 0000, ZMYDN0 0041

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: scales below 1.0 alone (the earlier calls, 1.5 and 0.5, were overwritten); how a scale whose reciprocal VDP2 can't hold is limited; when VDP2 is written.

## `slScrScaleNbg1`

`void slScrScaleNbg1(FIXED, FIXED)`

Sets NBG1's scale, written as the reciprocal: the last call, x scale -1.5 and y scale 1.5, left ZMXIN1 FFFF and ZMXDN1 5556 (-0.6667, 1 / -1.5) and ZMYIN1 0000 (with ZMYDN1 holding the fraction of 1 / 1.5).

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrScaleNbg1(toFIXED(2.0), toFIXED(0.5))`; `slScrScaleNbg1(toFIXED(0.25), toFIXED(4.0))`; `slScrScaleNbg1(toFIXED(-1.5), toFIXED(1.5))`.
- VDP2 ZMXIN1: 0001 to FFFF
- VDP2 ZMXDN1: 0000 to 5556
- VDP2 ZMYIN1: 0001 to 0000
- VDP2 ZMYDN1: 0000 to AAAA

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(0.5))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(0.0), toFIXED(0.5))`: ZMXIN1 7FFF, ZMXDN1 FFFF, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(1.0), toFIXED(0.5))`: ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(-1.0), toFIXED(0.5))`: ZMXIN1 FFFF, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(0.5), toFIXED(0.5))`: ZMXIN1 0002, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(12.75), toFIXED(0.5))`: ZMXIN1 0000, ZMXDN1 1414, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(-100.25), toFIXED(0.5))`: ZMXIN1 FFFF, ZMXDN1 FD73, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(1000.0), toFIXED(0.5))`: ZMXIN1 0000, ZMXDN1 0041, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(0.0))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 7FFF, ZMYDN1 FFFF
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(1.0))`: ZMXIN1 0000, ZMXDN1 8000
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(-1.0))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 FFFF
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(0.5))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 0002
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(12.75))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 0000, ZMYDN1 1414
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(-100.25))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 FFFF, ZMYDN1 FD73
- `slScrScaleNbg1(toFIXED(2.0), toFIXED(1000.0))`: ZMXIN1 0000, ZMXDN1 8000, ZMYIN1 0000, ZMYDN1 0041

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: what the earlier calls (2.0 and 0.5, 0.25 and 4.0) left; when VDP2 is written.

## `slScrTransparent`

`void slScrTransparent(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScrTransparent(0x0001)`; `slScrTransparent(0x0002)`; `slScrTransparent(0x0003)`.
- VDP2 BGON: 0013 to 0313

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScrTransparent(0x0001)`: BGON 0113
- `slScrTransparent(0)`: no VDP2 register differs
- `slScrTransparent(0x1)`: BGON 0113
- `slScrTransparent(0x2)`: BGON 0213
- `slScrTransparent(0x4)`: BGON 0413
- `slScrTransparent(0x8)`: BGON 0813
- `slScrTransparent(0x10)`: BGON 1013
- `slScrTransparent(0x20)`: BGON 2013
- `slScrTransparent(0x40)`: BGON 4013
- `slScrTransparent(0x80)`: BGON 8013
- `slScrTransparent(0x100)`: no VDP2 register differs
- `slScrTransparent(0x200)`: no VDP2 register differs
- `slScrTransparent(0x400)`: no VDP2 register differs
- `slScrTransparent(0x800)`: no VDP2 register differs
- `slScrTransparent(0x1000)`: no VDP2 register differs
- `slScrTransparent(0x2000)`: no VDP2 register differs
- `slScrTransparent(0x4000)`: no VDP2 register differs
- `slScrTransparent(0x8000)`: no VDP2 register differs

Argument 1, bit by bit against 0 (the register bits that change): bit 0: BGON 0100; bit 1: BGON 0200; bit 2: BGON 0400; bit 3: BGON 0800; bit 4: BGON 1000; bit 5: BGON 2000; bit 6: BGON 4000; bit 7: BGON 8000; no register bit changes for bits 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (11 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slSpriteCCalcCond`

`void slSpriteCCalcCond(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slSpriteCCalcCond(0x0001)`; `slSpriteCCalcCond(0x0002)`; `slSpriteCCalcCond(0x0003)`.
- VDP2 SPCTL: 0023 to 3023

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slSpriteCCalcCond(0x0001)`: SPCTL 1023
- `slSpriteCCalcCond(0)`: no VDP2 register differs
- `slSpriteCCalcCond(0x1)`: SPCTL 1023
- `slSpriteCCalcCond(0x2)`: SPCTL 2023
- `slSpriteCCalcCond(0x4)`: SPCTL 4023
- `slSpriteCCalcCond(0x8)`: SPCTL C023
- `slSpriteCCalcCond(0x10)`: SPCTL C023
- `slSpriteCCalcCond(0x20)`: SPCTL C023
- `slSpriteCCalcCond(0x40)`: SPCTL C027
- `slSpriteCCalcCond(0x80)`: SPCTL C02F
- `slSpriteCCalcCond(0x100)`: SPCTL C03F
- `slSpriteCCalcCond(0x200)`: SPCTL C03F
- `slSpriteCCalcCond(0x400)`: SPCTL C07F
- `slSpriteCCalcCond(0x800)`: SPCTL C0FF
- `slSpriteCCalcCond(0x1000)`: SPCTL C0FF
- `slSpriteCCalcCond(0x2000)`: SPCTL C0FF
- `slSpriteCCalcCond(0x4000)`: SPCTL C0FF
- `slSpriteCCalcCond(0x8000)`: SPCTL C0FF

Argument 1, bit by bit against 0 (the register bits that change): bit 0: SPCTL 1000; bit 1: SPCTL 2000; bit 2: SPCTL 4000; bit 3: SPCTL C000; bit 4: SPCTL C000; bit 5: SPCTL C000; bit 6: SPCTL C004; bit 7: SPCTL C00C; bit 8: SPCTL C01C; bit 9: SPCTL C01C; bit 10: SPCTL C05C; bit 11: SPCTL C0DC; bit 12: SPCTL C0DC; bit 13: SPCTL C0DC; bit 14: SPCTL C0DC; bit 15: SPCTL C0DC.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 160 master cycles after the V-blank-in interrupt (11 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slSpriteCCalcNum`

`void slSpriteCCalcNum(uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slSpriteCCalcNum(1)`; `slSpriteCCalcNum(2)`; `slSpriteCCalcNum(3)`.
- VDP2 SPCTL: 0023 to 0323

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slSpriteCCalcNum(1)`: SPCTL 0123
- `slSpriteCCalcNum(0)`: no VDP2 register differs
- `slSpriteCCalcNum(0x1)`: SPCTL 0123
- `slSpriteCCalcNum(0x2)`: SPCTL 0223
- `slSpriteCCalcNum(0x4)`: SPCTL 0423
- `slSpriteCCalcNum(0x8)`: SPCTL 0823
- `slSpriteCCalcNum(0x10)`: SPCTL 1823
- `slSpriteCCalcNum(0x20)`: SPCTL 3823
- `slSpriteCCalcNum(0x40)`: SPCTL 7823
- `slSpriteCCalcNum(0x80)`: SPCTL F823
- `slSpriteCCalcNum(0x100)`: SPCTL F823
- `slSpriteCCalcNum(0x200)`: SPCTL F823
- `slSpriteCCalcNum(0x400)`: SPCTL F827
- `slSpriteCCalcNum(0x800)`: SPCTL F82F
- `slSpriteCCalcNum(0x1000)`: SPCTL F83F
- `slSpriteCCalcNum(0x2000)`: SPCTL F83F
- `slSpriteCCalcNum(0x4000)`: SPCTL F87F
- `slSpriteCCalcNum(0x8000)`: SPCTL F8FF

Argument 1, bit by bit against 0 (the register bits that change): bit 0: SPCTL 0100; bit 1: SPCTL 0200; bit 2: SPCTL 0400; bit 3: SPCTL 0800; bit 4: SPCTL 1800; bit 5: SPCTL 3800; bit 6: SPCTL 7800; bit 7: SPCTL F800; bit 8: SPCTL F800; bit 9: SPCTL F800; bit 10: SPCTL F804; bit 11: SPCTL F80C; bit 12: SPCTL F81C; bit 13: SPCTL F81C; bit 14: SPCTL F85C; bit 15: SPCTL F8DC.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (15 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.

## `slZoomMode`

`void slZoomMode(uint16_t, uint16_t)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slZoomMode(1, 2)`.
- VDP2 ZMCTL: 0000 to 0002

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slZoomMode(1, 2)`: ZMCTL 0002
- `slZoomMode(0, 2)`: ZMCTL 0202
- `slZoomMode(0x1, 2)`: ZMCTL 0202
- `slZoomMode(0x2, 2)`: ZMCTL 0202, SCRCTL 0200
- `slZoomMode(0x4, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200
- `slZoomMode(0x8, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200
- `slZoomMode(0x10, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200
- `slZoomMode(0x20, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200
- `slZoomMode(0x40, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200
- `slZoomMode(0x80, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x100, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x200, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x400, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x800, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x1000, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x2000, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x4000, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(0x8000, 2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x1)`: ZMCTL 0201, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x2)`: ZMCTL 0202, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x4)`: ZMCTL 0204, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x8)`: ZMCTL 0208, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x10)`: ZMCTL 0210, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x20)`: ZMCTL 0220, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x40)`: ZMCTL 0240, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x80)`: ZMCTL 0280, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x100)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x200)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x400)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x800)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x1000)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x2000)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x4000)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200
- `slZoomMode(1, 0x8000)`: ZMCTL 0200, SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200

Argument 1, bit by bit against 0 (the register bits that change): bit 1: SCRCTL 0200; bit 2: SCRCTL 0200, VCSTAU 0200; bit 3: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200; bit 4: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200; bit 5: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200; bit 6: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200; bit 7: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 8: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 9: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 10: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 11: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 12: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 13: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 14: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; bit 15: SCRCTL 0200, VCSTAU 0200, LSTA0U 0200, LCTAU 0200, OVPNRA 0200, LWTA0U 0200, COAB 0200; no register bit changes for bit 0.

Argument 2, bit by bit against 0 (the register bits that change): bit 0: ZMCTL 0001; bit 1: ZMCTL 0002; bit 2: ZMCTL 0004; bit 3: ZMCTL 0008; bit 4: ZMCTL 0010; bit 5: ZMCTL 0020; bit 6: ZMCTL 0040; bit 7: ZMCTL 0080; no register bit changes for bits 8, 9, 10, 11, 12, 13, 14, 15.

When: VDP2 got each change in SGL's transfer after V-blank-in, 151 to 154 master cycles after the V-blank-in interrupt (19 variants), never during the call.

//? Not measured: values outside the sweep, and arguments swept together.
