<!--
	Name:         math.md
	Description:  The behavior of SGL and SBL functions, module math (#22)
	Version:      0.3.0
	Created:      28-11-2026
	Modified:     31-12-2026
	Author:       Sebastian Toyos
-->
# Math: matrices, vectors, angles

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

When: every record of this file reads the current matrix (with slGetMatrix), the returned value or what the function wrote right after the call, before any slSynch, so the change each section gives is made when the call returns.

## The sine and cosine of the rotations (#256)

slRotX, slRotY and slRotZ take their sine and cosine from one table of 32768 steps: the angle's lowest bit is not used, so a and a + 1 give the same matrix for every even a. The table, for the step i = a >> 1 (0 to 32767):

- the sine is trunc(sin(2 pi i / 32768) x 65536), the true sine scaled to 16.16 and truncated toward zero, except at i = 0x3000 (angle 0x6000), 0000B503 where the rule gives 0000B504, i = 0x7000 (angle 0xE000), FFFF4AFD where the rule gives FFFF4AFC;
- the cosine is the sine a quarter turn on, sin(i + 8192), except in the last eighth of the turn (i = 0x7000 to 0x7FFF, angles 0xE000 to 0xFFFE), where it is larger by d, one digit for each i in order:

```
9999999899999998999999899999899999899999899998999989999899998999
8999899998999899989998998999899989989998998999899899899899899899
8998998998998998989989989899899898998989989898998989989898998989
8989899898989898989898989989898988989898989898989898988989898988
9898989889898898988989889898898988988989889889889898898898898898
8988988898898898889889888988988898889888988898889888988889888988
8898888988888988889888889888889888888988888889888888898888888889
8888888888889888888888888888888889888888888888888888888888888888
7888888888888888888887888888888887888888888788888888788888878888
8878888878888878888878888788887888878887888878887888788878887888
7887888788878878878887887887887887887887887887878878878878788787
8878788787887878878787887878787887878787878787878878787878787878
7787878787878787787878787787878778787877878778787787877877878778
7787787787787787787787787787787778778778777877787787778777877787
7778777877778777787777877778777778777778777777877777787777777877
7777778777777777778777777777777777777787777777777777777777777777
7777777677777777777777777767777777777767777777767777777767777776
7777767777767777767777677776777767777677767776777767767776777677
7677677767767767776776776776776776776767767767767677677676776767
7676767767676776767676776767676767676767676767676767676767676767
6766767676766767676676766767667676676766766767667667667667667667
6676676676676676667667666766676676667666766667666766667666766667
6666676666766666766666676666667666666667666666667666666666666766
6666666666666666666666666666666666666666666666666666666666566666
6666666566666666566666666566666656666656666665666656666566665666
6566665666566656665666566656665665666566566566566656656656656656
5665665665656656656566565665656656565665656565665656565656565665
6565656565656556565656565656556565655656565565656556565565565655
6556565565565565565565565565565556556556555655565565556555655556
5556555655556555565555655555655555655555565555556555555556555555
5556555555555555556555555555555555555555555555555555555555555555
4555555555555554555555555545555555455555554555554555554555554555
5455554555545555455545554555455545554554555455455545545545545545
5455455455455454554554545545455454554545545454545545454545455454
5454545454545454545454544545454545445454545445454454544545445454
4544545445445445445445445445445445444544544454454445444544454445
4444544454444544445444445444454444445444444544444445444444445444
4444444454444444444444444444444444544444443444444444444444444444
4444344444444444344444444344444443444444344444434444344444344443
4444344434444344434443444344344434434443443444344344344344344344
3434434434434344343443434434344343434344343434344343434343434343
4343434343434343343434343343434343343433434334343343433433433434
3343343343343343334334334333433433343334333433343334333433334333
3433334333343333343333334333333433333334333333333343333333333333
4333333333333333333333333333333333333333333332333333333333323333
3333323333333323333332333332333332333332333323333233323333233323
3323332333233233323323332332332332332332332332332323323323233233
2323233232332323233232323232332323232323232323232323232322323232
3232232323223232322323223232232232322322322323223223223222322322
3222322322232232223222322232222322232222322223222232222232222232
2222232222222322222222232222222222223222222222222222222222222222
2222222222222222222222221222222222222122222222122222221222222122
2222122221222221222212222122212221222212221221222122212212221221
2212212212212212212212212122122121221212212122121212212121212212
1212121212121212121212121212121212112121212112121211212112121121
2112112121121121121121121121121121112112112111211121112111211121
1121111211121111211111211111211111211111121111111211111111121111
1111111112111111111111111111111111111111111111111111111011111111
1111101111111110111111101111110111110111110111110111101111011101
1101111011011101110111011011101101101101101101101101101101011011
0101101011010110101011010101011010101010101010101010101010101010
1001010101001010100101001010010100101001001001010010010010010001
0010010001001000100010001000100010001000010000100001000001000001
0000001000000010000000010000000000010000000000000000000000000001
```

Every matrix element is that FIXED as a signed 32-bit word: the sine of a quarter turn is 00010000, of three quarters FFFF0000. The script rebuilt all 65536 (cosine, sine) pairs from these three lines and they equal the measurement, every one; SHA-256 of the 65536 pairs, each as two big-endian 32-bit words (cosine first), angle 0 to 0xFFFF: 9d64600455f7afa99e7049dd65d9458da5c28235ccc9688add47415ce67585fd. The rule holds in double precision: no step but the four exact ones (0, 8192, 16384, 24576) lands closer than 3.5e-6 to an integer before the truncation.

Measured (#256): native emulator, the values printed through the SCI and VDP2 VRAM: for each of the 65536 angles, slUnitMatrix(CURRENT) then slRotZ(a), slRotX(a), slRotY(a), each read back with slGetMatrix; slRotZ's row 0 (cosine, sine) written to VDP2 VRAM from 0x25E40000 and read from the dump at frame 1500 (four runs of 16384 angles; the same binary with the case off leaves that VRAM zero, as the base state does). Checked in the probe, angle by angle: slRotZ's matrix is rows (c, s, 0), (-s, c, 0), (0, 0, 1), (0, 0, 0) (0 angles disagree); slRotX holds c at [1][1] and [2][2] and s, -s at [1][2], [2][1] in either order, slRotY the same at [0][0], [2][2], [0][2], [2][0], the rest of the unit matrix untouched (0 and 0 angles disagree). Samples (angle: cosine sine): 0000: 00010000 00000000, 0002: 0000FFFF 0000000C, 0004: 0000FFFF 00000019, 0006: 0000FFFF 00000025, 1554: 0000DDB8 00007FF8, 2000: 0000B503 0000B504, 3FFE: 0000000C 0000FFFF, 4000: 00000000 00010000, 4002: FFFFFFF4 0000FFFF, 8000: FFFF0000 00000000, 8002: FFFF0001 FFFFFFF4, C000: 00000000 FFFF0000, FFFE: 00010000 FFFFFFF4.

//? Which of slRotX's and slRotY's off-diagonal places holds s and which -s is not read here: their round 1 records give it for 30 degrees. //? Rotations of a matrix that is not the unit one were not swept: the round 1 records give a few.

## The quotient of slInversMatrix and slLookAt (#1254)

Both functions divide a 64-bit dividend by a 32-bit divisor and keep 32 bits. The sections below write it q(n, d):

- the quotient n / d truncated toward zero, where it fits;
- 7FFFFFFF (n and d of the same sign, 0 counting as positive) or 80000000 (of different signs) when d is 0, or when m is 2^31 x |d| or more, m being n for a positive n and |n| - 1 for a negative one;
- so a negative n of exactly 2^31 x |d| is not saturated and gives 80000000 with either sign of d.

This is what the SH7604's division unit leaves in DVDNTL with OVFIE at 0 (SH7604 hardware manual, 10.3.3, with the edges as the console gave them in `sh2_divu` and `sh2_divu_edges`, #519), so an implementation that uses the unit has it without a test of its own.

Everything else in those sections is modulo 2^32 where it is stored: a sum, a difference or a change of sign that doesn't fit 32 bits wraps, so the negative of 80000000 is 80000000. floor(x / 2^16) is the arithmetic shift of the 64-bit value.

## `slCalcPoint`

`FIXED slCalcPoint(FIXED, FIXED, FIXED, FIXED *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(3.0), out)`; `slCalcPoint(toFIXED(-1.5), toFIXED(0.5), toFIXED(4.0), out)`; `slCalcPoint(toFIXED(0.1), toFIXED(-0.2), toFIXED(0.3), out)`.
- returned (ret1): 060066AC
- wrote through its pointer (out1): 000100000002000000030000
- returned (ret2): 060066AC
- wrote through its pointer (out2): FFFE80000000800000040000
- returned (ret3): 060066AC
- wrote through its pointer (out3): 00001999FFFFCCCD00004CCC

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000100000002000000030000 out2:000100000002000000030000 out3:000100000002000000030000
- `slCalcPoint(toFIXED(0.0), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000000000002000000030000 out2:000000000002000000030000 out3:000000000002000000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000100000002000000030000 out2:000100000002000000030000 out3:000100000002000000030000
- `slCalcPoint(toFIXED(-1.0), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:FFFF00000002000000030000 out2:FFFF00000002000000030000 out3:FFFF00000002000000030000
- `slCalcPoint(toFIXED(0.5), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000080000002000000030000 out2:000080000002000000030000 out3:000080000002000000030000
- `slCalcPoint(toFIXED(12.75), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000CC0000002000000030000 out2:000CC0000002000000030000 out3:000CC0000002000000030000
- `slCalcPoint(toFIXED(-100.25), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:FF9BC0000002000000030000 out2:FF9BC0000002000000030000 out3:FF9BC0000002000000030000
- `slCalcPoint(toFIXED(1000.0), toFIXED(2.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:03E800000002000000030000 out2:03E800000002000000030000 out3:03E800000002000000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(0.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000100000000000000030000 out2:000100000000000000030000 out3:000100000000000000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(1.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:000100000001000000030000 out2:000100000001000000030000 out3:000100000001000000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(-1.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:00010000FFFF000000030000 out2:00010000FFFF000000030000 out3:00010000FFFF000000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(0.5), toFIXED(3.0), out)`: printed ret1=0600694C out1:000100000000800000030000 out2:000100000000800000030000 out3:000100000000800000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(12.75), toFIXED(3.0), out)`: printed ret1=0600694C out1:00010000000CC00000030000 out2:00010000000CC00000030000 out3:00010000000CC00000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(-100.25), toFIXED(3.0), out)`: printed ret1=0600694C out1:00010000FF9BC00000030000 out2:00010000FF9BC00000030000 out3:00010000FF9BC00000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(1000.0), toFIXED(3.0), out)`: printed ret1=0600694C out1:0001000003E8000000030000 out2:0001000003E8000000030000 out3:0001000003E8000000030000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(0.0), out)`: printed ret1=0600694C out1:000100000002000000000000 out2:000100000002000000000000 out3:000100000002000000000000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(1.0), out)`: printed ret1=0600694C out1:000100000002000000010000 out2:000100000002000000010000 out3:000100000002000000010000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(-1.0), out)`: printed ret1=0600694C out1:0001000000020000FFFF0000 out2:0001000000020000FFFF0000 out3:0001000000020000FFFF0000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(0.5), out)`: printed ret1=0600694C out1:000100000002000000008000 out2:000100000002000000008000 out3:000100000002000000008000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(12.75), out)`: printed ret1=0600694C out1:0001000000020000000CC000 out2:0001000000020000000CC000 out3:0001000000020000000CC000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(-100.25), out)`: printed ret1=0600694C out1:0001000000020000FF9BC000 out2:0001000000020000FF9BC000 out3:0001000000020000FF9BC000
- `slCalcPoint(toFIXED(1.0), toFIXED(2.0), toFIXED(1000.0), out)`: printed ret1=0600694C out1:000100000002000003E80000 out2:000100000002000003E80000 out3:000100000002000003E80000

slCalcPoint(x, y, z, out) writes the point as a row vector times the current matrix: out[j] is the sum of x M[0][j], y M[1][j] and z M[2][j] as one 64-bit sum shifted right 16 bits arithmetically (floor), plus M[3][j]. The rule gives all 63 words below; the other rules tried (column vector, per-product shift, truncation, rounding) miss 25 or more.

Measured (#256): native emulator, the values printed through the SCI: slLoadMatrix(M) then slCalcPoint for each point; out as three words:
- M = B_half: (00000001 00000001 00000001) to 00008001 00008001 00008001; (FFFFFFFF FFFFFFFF FFFFFFFF) to 00007FFE 00007FFE 00007FFE; (00008000 00008000 00008000) to 00014000 00014000 00014000; (0037A7B3 FEFEAB34 FF7CE3A3) to FF5A1B45 FF5A1B45 FF5A1B45; (FFEC15BD FF48C971 FED47EA1) to FF052EE7 FF052EE7 FF052EE7; (FFB3F3AF FFAA4563 FFBF2B40) to FF8F3229 FF8F3229 FF8F3229; (00727662 FFD0FC94 0097877F) to 006DFD3A 006DFD3A 006DFD3A
- M = R0: (00000001 00000001 00000001) to 003E0701 FF90A945 FFCB938B; (FFFFFFFF FFFFFFFF FFFFFFFF) to 003E06F0 FF90A93A FFCB938C; (00008000 00008000 00008000) to 00428610 FF939AD0 FFCB4B29; (0037A7B3 FEFEAB34 FF7CE3A3) to FD8270B3 FC449457 03DEB0EB; (FFEC15BD FF48C971 FED47EA1) to FABCED90 FAA40C29 021D51ED; (FFB3F3AF FFAA4563 FFBF2B40) to FDA55AE9 FDDE582F 0015C8E6; (00727662 FFD0FC94 0097877F) to 03929029 015BB71C 01A542E3
- M = R2: (00000001 00000001 00000001) to FFF2C9EC 001C77B7 FFC811D4; (FFFFFFFF FFFFFFFF FFFFFFFF) to FFF2C9F1 001C77BC FFC811D9; (00008000 00008000 00008000) to FFF1B041 001B117B FFC6B89E; (0037A7B3 FEFEAB34 FF7CE3A3) to 00985873 02267C27 FEFCC829; (FFEC15BD FF48C971 FED47EA1) to 02056028 FFBE9932 FE8C506E; (FFB3F3AF FFAA4563 FFBF2B40) to 0083A821 01353981 00B36978; (00727662 FFD0FC94 0097877F) to FE95072D 01AA6A69 FF723B23

Every call returned 0600684C, which is not the address of out (060097A0 in that program) and was 060066AC and 0600694C in the round 1 and round 2 programs: it follows the program's layout. //? What the returned word is.

//? Not measured: values outside the sweep, and arguments swept together.

## `slCalcVector`

`FIXED slCalcVector(FIXED *, FIXED *)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCalcVector(src1, dst1)`; `slCalcVector(src2, dst2)`; `slCalcVector(src3, dst3)`.
- wrote through its pointer (out1): 000100000002000000030000
- wrote through its pointer (out2): FFFC00000005800000000000
- wrote through its pointer (out3): 00640000FF9C000000640000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slCheckOnScreen`

`FIXED slCheckOnScreen(FIXED *, FIXED)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slCheckOnScreen(&x, toFIXED(2.0))`; `slCheckOnScreen(&x, toFIXED(2.0))`.
- returned (ret1): FFFFFFFF
- returned (ret2): FFFFFFFF

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slCheckOnScreen(&x, toFIXED(2.0))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(0.0))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(1.0))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(-1.0))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(0.5))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(12.75))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(-100.25))`: printed ret1=FFFFFFFF ret2=FFFFFFFF
- `slCheckOnScreen(&x, toFIXED(1000.0))`: printed ret1=FFFFFFFF ret2=FFFFFFFF

//? Not measured: values outside the sweep, and arguments swept together.

## `slConvert3Dto2DFX`

`FIXED slConvert3Dto2DFX(FIXED *, FIXED *)`

Takes a point through the current matrix and the perspective. The second argument gets two FIXED values, the x and the y on the screen from its center; a third one is left as it was. With M the current matrix and (tx, ty, tz) its translation row, X, Y and Z are the point times M plus the translation, each with its three products and the translation added at 32.32 and rounded down to FIXED:

- When Z is less than the near plane (sprite.md, "The z that returns 0, and the near plane"; 80.0 after slInitSystem), it returns 0 and writes nothing.
- Otherwise it returns Z. The factor f is (the screen's distance << 16) / Z, rounded down to FIXED, and the two values are X times f and Y times f, each divided by 65536 and rounded down. The distance is 160.0 after slInitSystem, and twice the near plane after slPerspective.

Measured (#250): native emulator, commit 31809f2a, Sega's SGL: 400 calls ([`records/slConvert3Dto2DFX.txt`](records/slConvert3Dto2DFX.txt)), 40 of them with z from 0 to 195 in steps of 5, 60 random points with a unit matrix, 200 with a random translation and turns, and 100 after slPerspective(DEGtoANG(60.0)). 150 were projected and 250 returned 0. z at 80.0 is projected, and at 75.0 it isn't. The rule gives the returned value and the two written ones in all 400. Written again from this text it gives the same, and it doesn't when X times the distance is divided by Z at once (146 differ).

//? Not measured: slZdspLevel with it, the distance's last unit after slPerspective (twice the near plane or one more give the same 400 values), and values past 32 bits.

## `slGetMatrix`

`void slGetMatrix(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slGetMatrix(mat_buf)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000

slGetMatrix(m) copies all four rows (48 bytes): with the current matrix the unit plus translation (7, -8, 9), into a matrix filled with A5 it gave 00010000000000000000000000000000000100000000000000000000000000000001000000070000FFF8000000090000, row 3 written, 00070000 FFF80000 00090000 (#256, case m256_row4). The round 1 record above printed only 36 bytes because its case passed a 3 by 3 buffer.

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slInversMatrix`

`void slInversMatrix(void)`

Replaces the current matrix with its inverse: after slTranslate(10, -4, 3) and slRotY(30 degrees), the matrix read back has the rotation transposed (rows 0.8661 0 0.4999; 0 1 0; -0.4999 0 0.8661) and the translation row (-7.1601, 4.0000, -7.5938), the point that the inverse carries the translated origin back to.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slInversMatrix()`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.0000 0.4999; 0.0000 1.0000 0.0000; -0.4999 0.0000 0.8661; -7.1601 4.0000 -7.5938 (hex 0000DDB80000000000007FF8000000000001000000000000FFFF8008000000000000DDB9FFF8D70200040000FFF86800)

Measured (#256): native emulator, the values printed through the SCI: each matrix set up, printed (before), then slInversMatrix and slGetMatrix (after):
- 1, slUnitMatrix(CURRENT), slTranslate(10, -4, 3), slRotY(DEGtoANG(30.0)): before 0000DDB8 00000000 FFFF8008; 00000000 00010000 00000000; 00007FF8 00000000 0000DDB8; 000A0000 FFFC0000 00030000; after 0000DDB8 00000000 00007FF8; 00000000 00010000 00000000; FFFF8008 00000000 0000DDB9; FFF8D702 00040000 FFF86800
- 2, slUnitMatrix(CURRENT), slRotZ(DEGtoANG(30.0)): before 0000DDB8 00007FF8 00000000; FFFF8008 0000DDB8 00000000; 00000000 00000000 00010000; 00000000 00000000 00000000; after 0000DDB8 FFFF8008 00000000; 00007FF8 0000DDB9 00000000; 00000000 00000000 00010000; 00000000 00000000 00000000
- 3, slLoadMatrix of a scale (2, 0.5, 4) with translation (10, -4, 3): before 00020000 00000000 00000000; 00000000 00008000 00000000; 00000000 00000000 00040000; 000A0000 FFFC0000 00030000; after 00008000 00000000 00000000; 00000000 00020000 00000000; 00000000 00000000 00004000; FFFB0000 00080000 FFFF4000
- 4, slLoadMatrix(R0): before 0003D254 0000F72F 0002EA88; 0001DB23 00020033 FFFCA35E; 000350B7 0002EBBE FFFFE154; 003E06F9 FF90A940 FFCB938C; after 00006CDB 00006219 FFFF98D2; FFFF83E1 FFFF8CF2 0000CF7D; FFFFF23B FFFFA58B 00004284; FFACD2C0 FFA3AB82 0080DC00
- 5, slLoadMatrix(R1): before 000118A4 0001284B 000141B8; FFFD4C7D 00009970 FFFE94B9; 00005FFF FFFCCCE5 00037EEB; FF4984A6 00B5D6CB 0006B7C5; after FFFFDDA2 FFFF8E9B FFFFDE54; 00007D41 00002F3F FFFFE627; 00007654 00003768 0000352E; FF8B6DEF FF8C2A5E FFF8F700

The rotation part is not the exact transpose: case 2 gives [1][1] DDB9 where [0][0] is DDB8, and the scale (case 3) inverts to 0.5, 2, 0.25 with the translation -(t times the inverse), FFFB0000 00080000 FFFF4000.

The batches below vary these cases one element at a time.

Measured (#256, batches m256b and m256c): slInversMatrix on 646 matrices chosen to vary one element or one low bit at a time (diagonals, translations, triangular 2 by 2 blocks in each plane, a rotation with each element nudged, a general matrix with single bits flipped, random ones), each loaded with slLoadMatrix and read back with slGetMatrix; every pair is in [`records/slInversMatrix.txt`](records/slInversMatrix.txt). What holds on them, each checked by script against the words:

- a diagonal matrix d0, d1, d2: element [i][i] becomes trunc(2^32 / di), toward zero for negative di too, the other eight words 0 (1134 of 1134 words);
- its translation: for each axis j, t[j] times the new [j][j], divided by 2^24 toward zero, times 2^8, negated, so the eight low bits are lost: (0x12345 on the unit matrix gives FFFEDD00) (377 of 378 words);
- a block with a below the diagonal-1 corner, [[a, 0], [c, 1]] in any plane: the new [q][q] is trunc(2^32 / a) (107 of 107) and the off-diagonal trunc(-c 2^16 / a) (107 of 107);
- the same block with c above the diagonal, [[a, c], [0, 1]] or [[1, c], [0, a]]: trunc(-c 2^16 / a) gives 189 of 204, and in the cases it misses the new diagonal moves too (a = 5555, c = 12345 gives 0003000A where 2^32 / a is 00030003): c enters the computation of the diagonal.


The rule (#1254). The current matrix is the 3 by 3 part a, rows and columns 0 to 2, and the translation row t. The inverse is reached in three steps, k = 0, 1, 2, each one taking row k and one column, with q as in "The quotient of slInversMatrix and slLookAt" above:

- **The column c of step k** is the one, among those no earlier step took, whose a[k][c] has the largest magnitude (80000000 counts as 2^31, the largest of all). Among equals it is the first in this order: the columns start as 0, 1, 2, and the one a step takes changes places with the one standing in place k (after a step 0 that took column 2, the two left are looked at as 1, 0).
- **The step**, with p = a[k][c] and every right side the values before the step, for each row i other than k and each column j other than c:
	- a[k][c] becomes q(2^32, p);
	- a[k][j] becomes q(a[k][j] x 2^16, p);
	- a[i][c] becomes -q(a[i][c] x 2^16, p);
	- a[i][j] becomes a[i][j] - q(a[i][c] x a[k][j], p), the product whole, in 64 bits;
	- with y = q(t[c] x 2^8, p) x 2^8, not cut to 32 bits, t[c] becomes -y and t[j] becomes t[j] - floor(y x a[k][j] / 2^16). This is where the translation loses its eight low bits, and why it can't be worked out from the inverse read back.
- **The result**, c0, c1 and c2 being the columns the steps took: element [ck][m] of the inverse is a[k][cm], and element m of its translation row is t[cm].

There is no test for a matrix without an inverse, nor for an overflow: a p of 0 goes through q as any other divisor, and the call returns with what comes out.

Measured (#1254): native emulator (chevoz b705c990), Sega's SGL, each matrix loaded with slLoadMatrix and read back with slGetMatrix after the call. The rule gives the 12 words of:
- 646 of 646 matrices of `records/slInversMatrix.txt`, and the five numbered cases above;
- 10280 of 10280 new ones: 2 by 2 blocks, general matrices, turns about three axes with and without scales, translations along one axis, small values with equal elements, matrices with a repeated or combined row, and words up to 7FFFFFFF and 80000000. In 578 of these a divisor of 0 comes up. The last 2700 were made after the rule was fixed. 360 of them, by kind, are in [`records/slInversMatrix_general.txt`](records/slInversMatrix_general.txt);
- 240 of 240 matrices after slScrMatConv in [`records/slScrMatSet.txt`](records/slScrMatSet.txt), with the third row's signs changed.

Rules one step away miss, on the 10926 matrices of the first two lines: 80000000 taken as the smallest magnitude gives 10651, the last of equal columns 10378, the columns left always looked at from the lowest 10885, and a quotient of 0 for a divisor of 0 10348.

What follows from it:
- **[i][i] when row i and column i hold nothing else** is q(2^32, a[i][i]), that is trunc(2^32 / d), whatever the rest of the matrix is, as long as no step divides by 0: 6409 of 6409 such elements (d = 1 and 2 give 7FFFFFFF, -1 and -2 give 80000000). When a step divides by 0 it holds in 4 of 154. A matrix with an inverse can get there too, when a small a[i][j] is lost in the rounding: 00000003 0 80000001; 0 00000003 0; 0 0 00010000 gives D5555556 at [1][1].
- the four statements above for diagonals and triangular blocks are this rule's cases, and the ones they miss are those where row k's largest element isn't the diagonal one (a = 5555, c = 12345).

//? Not measured: on the console.

## `slLoadMatrix`

`void slLoadMatrix(FIXED (*)[3])`

slLoadMatrix replaces the current matrix with the contents of mx_in; the dump at frame 1200 shows the current matrix rows as 1.0000 2.0000 3.0000, 4.0000 5.0000 6.0000, 7.0000 8.0000 9.0000, and 10.0000 11.0000 12.0000, matching the input values exactly.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slLoadMatrix(mx_in)`.
- wrote the matrix (out1), rows as 16.16 fixed point: 1.0000 2.0000 3.0000; 4.0000 5.0000 6.0000; 7.0000 8.0000 9.0000; 10.0000 11.0000 12.0000 (hex 000100000002000000030000000400000005000000060000000700000008000000090000000A0000000B0000000C0000)

//? Not shown: the effect of slUnitMatrix or slGetMatrix on the final state; whether slLoadMatrix writes directly to the current matrix or uses an intermediate buffer; the behavior if the input pointer is invalid or points to a non-identity matrix.

## `slLookAt`

`void slLookAt(FIXED *, FIXED *, ANGLE)`

slLookAt overwrote the current matrix with a view transform built from the camera position, target, and up angle: rows 1–3 are the orthonormal basis (0.8944, 0, 0.4472), (0, 1, 0), (-0.4472, 0, 0.8944) and row 4 is the translation (-44.7205, 0, 89.4424).

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slLookAt(cam, tgt, DEGtoANG(0.0))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8944 0.0000 0.4472; 0.0000 1.0000 0.0000; -0.4472 0.0000 0.8944; -44.7205 0.0000 89.4424 (hex 0000E4F9000000000000727C000000000001000000000000FFFF8D84000000000000E4F9FFD347900000000000597144)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slLookAt(cam, tgt, DEGtoANG(0.0))`: printed the matrix 0.8944 0.0000 0.4472; 0.0000 1.0000 0.0000; -0.4472 0.0000 0.8944; -44.7205 0.0000 89.4424
- `slLookAt(cam, tgt, DEGtoANG(0.0))`: printed the matrix 0.8944 0.0000 0.4472; 0.0000 1.0000 0.0000; -0.4472 0.0000 0.8944; -44.7205 0.0000 89.4424
- `slLookAt(cam, tgt, DEGtoANG(30.0))`: printed the matrix 0.7746 0.4471 0.4472; -0.4999 0.8661 0.0000; -0.3873 -0.2236 0.8944; -38.7329 -22.3557 89.4424
- `slLookAt(cam, tgt, DEGtoANG(90.0))`: printed the matrix 0.0000 0.8944 0.4472; -1.0000 0.0000 0.0000; 0.0000 -0.4472 0.8944; 0.0000 -44.7205 89.4424
- `slLookAt(cam, tgt, DEGtoANG(180.0))`: printed the matrix -0.8944 0.0002 0.4472; -0.0002 -1.0000 0.0000; 0.4472 -0.0001 0.8944; 44.7189 -0.0092 89.4424
- `slLookAt(cam, tgt, DEGtoANG(-45.0))`: printed the matrix 0.6326 -0.6324 0.4472; 0.7071 0.7072 0.0000; -0.3163 0.3162 0.8944; -31.6284 31.6208 89.4424

Measured (#256): native emulator, the values printed through the SCI: slPushMatrix, the setup, slLookAt(camera, target, angle), slGetMatrix, slPopMatrix; camera and target in units:
- slUnitMatrix(CURRENT); camera (0, 0, -100), target (50, 0, 0), angle 0: 0000E4F9 00000000 0000727C; 00000000 00010000 00000000; FFFF8D84 00000000 0000E4F9; FFD34790 00000000 00597144
- slUnitMatrix(CURRENT); camera (10, 20, 30), target (-5, 7, 100), angle 0x1000: 0000EAED 000056EF FFFFCB3A; FFFF9F9C 0000E8B4 FFFFD243; 00002070 00003DD7 0000F649; FFFA8D6E FFE32D68 FFE8C5F2
- slUnitMatrix(CURRENT); camera (0, 0, 0), target (0, 0, 100), angle 0: 00010000 00000000 00000000; 00000000 00010000 00000000; 00000000 00000000 00010000; 00000000 00000000 00000000
- slUnitMatrix(CURRENT); camera (3.5, -2.25, -50), target (1.5, 4.75, 60), angle 0xE000: 0000B53A FFFF4B3A FFFFFB5B; 0000B4A4 0000B4AE 00001041; FFFFF7CB FFFFF137 0000FF70; FFFD81CC 00012BFA 003218B3
- slUnitMatrix(CURRENT); camera (0, 100, 0), target (0, 0, 0), angle 0: 7FFFFFFF 80000001 00000000; 00000000 00000000 FFFF0000; 7FFFFFFF 7FFFFFFF 00000000; 00000000 00000000 00640000
- slUnitMatrix(CURRENT), slRotZ(DEGtoANG(30.0)), slTranslate(1, 2, 3); camera (0, 0, -100), target (50, 0, 0), angle 0: 0000C64F 00007275 0000727C; FFFF8008 0000DDB8 00000000; FFFF9CD8 FFFFC6C5 0000E4F9; FFD92228 FFEBE05C 005C7144

Case 5 is case 0 with a rotation and a translation already in the current matrix, and gives other words: slLookAt does not replace the current matrix: its result depends on what the matrix held, as the rule below says.
Case 4 looks straight down (the camera above the target on the y axis): 7FFFFFFF 80000001 00000000; 00000000 00000000 FFFF0000; 7FFFFFFF 7FFFFFFF 00000000; 00000000 00000000 00640000: words 7FFFFFFF and 80000001 appear in rows 0 and 2.

The batch below gives the arithmetic.

Measured (#256, batch m256b): slLookAt on 83 views after slUnitMatrix(CURRENT): the direction varied in yaw alone, pitch alone and both, the camera moved with the direction kept, short directions, the angle alone and on a tilted view, straight up and down, and random ones; every one is in [`records/slLookAt.txt`](records/slLookAt.txt).

The rule (#1254), which takes the place of the one #256 gave here (no turn, and a root that was one or two too high). slLookAt works on the current matrix: it turns its rows by the angle, then by the pitch, then by the yaw, and then moves its translation row. q is as in "The quotient of slInversMatrix and slLookAt" above.

- d = target - camera, three words that wrap at 32 bits.
- **The root**: R(s) = 2 x floor(sqrt(floor(s / 4))), so it is always even, less than two below the true one. One exception, only for s of 2^62 or more: with h = floor(sqrt(floor(s / 4))) odd, it is 2 x (h - 1) when floor(s / 4) - (h - 1)^2 is 2^32 or more.
- H = R(dx^2 + dz^2) and L = R(dx^2 + dy^2 + dz^2), the squares whole. Both are kept as signed words: from 2^31 on they are negative, as divisors and as dividends.
- cy = q(dz x 2^16, H), ny = q(-dx x 2^16, H), cp = q(H x 2^16, L), sp = q(dy x 2^16, L). The sign goes with dx before the division, which only shows when H is 0.
- s and c are the sine and the cosine of the table at angle >> 1 ("The sine and cosine of the rotations").
- **The rows**, C0 to C3 being the current matrix's, each element the floor of the 64-bit sum of its products / 2^16:
	- the angle: A0 = c C0 + s C1, A1 = c C1 + (-s) C0;
	- the pitch: B1 = cp A1 + sp C2, B2 = cp C2 + (-sp) A1;
	- the yaw: M0 = cy A0 + (-ny) B2, M2 = cy B2 + ny A0, and M1 = B1.
- **The translation row**: M3[j] = C3[j] + floor(sum over i of (-camera[i]) x M[i][j] / 2^16), one 64-bit sum, the three negatives as words.

Straight up or down H is 0 and nothing is special: cy and ny are q(0, 0), 7FFFFFFF, both, cp is 0 and sp is q(dy x 2^16, L), and the angle and the current matrix go in as in any other view. With the camera on the target L is 0 too, and cp and sp are 7FFFFFFF.

Measured (#1254): native emulator (chevoz b705c990), Sega's SGL, each matrix loaded with slLoadMatrix, then slLookAt and slGetMatrix. The rule gives the 12 words of:
- 83 of 83 views of `records/slLookAt.txt`, and the six cases above, the one after a rotation and a translation included;
- 10200 of 10200 new ones: any angle, after the unit matrix and after others (turns, scales, any words), directions from one 65536th to past 7FFFFFFF, and words up to 7FFFFFFF and 80000000. 338 of all the views are straight up or down or have no direction, 122 of them with an angle and 172 after another matrix; 829 have a horizontal distance of 2^31 or more. 2600 were made to put the root at the step from one even number to the next, at every size from 2^16 up. The last 1300 were made after the rule was fixed. 340 of them, by kind, are in [`records/slLookAt_general.txt`](records/slLookAt_general.txt).

With floor(sqrt(s)) in place of R the same steps give 7697 of the 10283.

//? Not measured: on the console.

## `slMultiMatrix`

`void slMultiMatrix(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMultiMatrix(probe_mat)`; `slMultiMatrix(probe_mat)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000
- wrote through its pointer (out2): 000200000000000000000000000000000003000000000000000000000000000000040000

slMultiMatrix(B) replaces the current matrix A with B times A: for rows i = 0 to 2, element [i][j] is the sum over k of B[i][k] x A[k][j] taken as one 64-bit sum and shifted right 16 bits arithmetically (the floor of the sum / 65536, with no rounding); row 3 is the same sum of B[3][k] x A[k][j], plus A[3][j]. This rule gives every one of the 72 words below; the other rules the script tried (each product shifted before the sum, truncation toward zero, rounding to nearest, A times B) miss 40 words or more.

Measured (#256): native emulator, the values printed through the SCI: for each pair, slPushMatrix, slLoadMatrix(A), slMultiMatrix(B), slGetMatrix, slPopMatrix; matrices as their 4 rows of 3 words:
- A = H1, B = B_half: 00000001 00000001 00000001; 00000001 00000001 00000001; 00000001 00000001 00000001; 00000002 00000002 00000002
- A = H2, B = B_half: FFFFFFFE FFFFFFFE FFFFFFFE; FFFFFFFE FFFFFFFE FFFFFFFE; FFFFFFFE FFFFFFFE FFFFFFFE; FFFFFFFD FFFFFFFD FFFFFFFD
- A = H1, B = B_mhalf: FFFFFFFE FFFFFFFE FFFFFFFE; FFFFFFFE FFFFFFFE FFFFFFFE; FFFFFFFE FFFFFFFE FFFFFFFE; FFFFFFFF FFFFFFFF FFFFFFFF
- A = R0, B = R1: 000A8101 00070B7D FFFF27BF; FFF215BB FFFA7236 FFF64725; 00071582 00042BC7 000B6E6C; FEEC6BCB 005FE7C3 FB535075
- A = R2, B = R3: 00002B3B 00004EB5 FFF2D331; FFFAEDCC 0004D032 0000F967; FFFA920B 0010D5F4 0008E6D4; 00A45360 FFEC9DF5 FCB0D623
- A = R1, B = R0: 0002ACBC FFFBABD7 000DA06A; FFFB5E95 000E1A9F FFF3BDB2; FFFBB316 0005F89B FFFF9A48; 00A69BAD 0162A1F6 003B671E

The matrices: H1 = 00000001 00000001 00000001; 00000001 00000001 00000001; 00000001 00000001 00000001; 00000001 00000001 00000001; H2 = FFFFFFFF FFFFFFFF FFFFFFFF; FFFFFFFF FFFFFFFF FFFFFFFF; FFFFFFFF FFFFFFFF FFFFFFFF; FFFFFFFF FFFFFFFF FFFFFFFF; B_half = 00008000 00008000 00008000; 00008000 00008000 00008000; 00008000 00008000 00008000; 00008000 00008000 00008000; B_mhalf = FFFF8000 FFFF8000 FFFF8000; FFFF8000 FFFF8000 FFFF8000; FFFF8000 FFFF8000 FFFF8000; FFFF8000 FFFF8000 FFFF8000; R0 = 0003D254 0000F72F 0002EA88; 0001DB23 00020033 FFFCA35E; 000350B7 0002EBBE FFFFE154; 003E06F9 FF90A940 FFCB938C; R1 = 000118A4 0001284B 000141B8; FFFD4C7D 00009970 FFFE94B9; 00005FFF FFFCCCE5 00037EEB; FF4984A6 00B5D6CB 0006B7C5; R2 = FFFF76F3 FFFE40A9 FFFC605F; 00002E9C FFFC2F93 FFFF0CE9; FFFE2716 0002C347 0001E046; FFF2C9EF 001C77BA FFC811D7; R3 = 0003A0E0 FFFD3B46 FFFE958F; 0000FD33 0000121F 00027728; FFFF9569 FFFDD6BD 0002D8C7; 00B5E47A FF3FAFF8 FF583A7C.


//? Not measured: sums beyond 48 bits (the operands here stay within 4.0 and 200.0), where an SH-2 MAC could saturate.
//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPopMatrix`

`bool slPopMatrix(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPopMatrix()`; `slPopMatrix()`; `slPopMatrix()`.
- returned (ret1): 00000001
- returned (ret2): 00000000
- returned (ret3): 00000000

After slInitSystem the stack holds only the current matrix: slPopMatrix without a push returns 0, twice in a row (#255, case m255_start; "The matrix stack after slInitSystem" in system.md).

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPushMatrix`

`bool slPushMatrix(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPushMatrix()`; `slPushMatrix()`; `slPushMatrix()`.
- returned (ret1): 00000001
- returned (ret2): 00000001
- returned (ret3): 00000001

See "The matrix stack after slInitSystem" in system.md (#255): after slInitSystem 19 slPushMatrix calls in a row returned 1 and the 20th wrote past the stack and did not return.

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPushUnitMatrix`

`bool slPushUnitMatrix(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPushUnitMatrix()`; `slPushUnitMatrix()`; `slPushUnitMatrix()`.
- returned (ret1): 00000001
- returned (ret2): 00000001
- returned (ret3): 00000001

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slRotAX`

`void slRotAX(FIXED, FIXED, FIXED, ANGLE)`

Multiplies the current matrix by a rotation about an axis given as a vector: with the axis (0, 0, 1) and 30 degrees on a unit matrix, the rows read back are 0.8661 0.4999 0; -0.4999 0.8661 0; 0 0 1; 0 0 0, the same matrix slRotZ(30 degrees) gives.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000 (hex 0000DDB800007FF800000000FFFF80080000DDB800000000000000000000000000010000000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(1.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 1.0000 0.4999 0.1339; -0.4999 0.8661 0.4999; 0.1339 -0.4999 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(-1.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 1.0000 0.4999 -0.1339; -0.4999 0.8661 -0.4999; -0.1339 0.4999 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.5), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8996 0.4999 0.0670; -0.4999 0.8661 0.2499; 0.0670 -0.2499 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(12.75), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 22.6350 0.4999 1.7074; -0.4999 0.8661 6.3734; 1.7074 -6.3734 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(-100.25), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 1346.6813 0.4999 -13.4246; -0.4999 0.8661 -50.1128; -13.4246 50.1128 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(1000.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 2839.9989 0.4999 133.9111; -0.4999 0.8661 499.8779; 133.9111 -499.8779 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(1.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 -0.4999; -0.4999 1.0000 0.1339; 0.4999 0.1339 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(-1.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.4999; -0.4999 1.0000 -0.1339; -0.4999 -0.1339 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.5), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 -0.2499; -0.4999 0.8996 0.0670; 0.2499 0.0670 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(12.75), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 -6.3734; -0.4999 22.6350 1.7074; 6.3734 1.7074 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(-100.25), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 50.1128; -0.4999 1346.6813 -13.4246; -50.1128 -13.4246 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(1000.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 -499.8779; -0.4999 2839.9989 133.9111; 499.8779 133.9111 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(0.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.0000 0.0000; 0.0000 0.8661 0.0000; 0.0000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(-1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 -0.4999 0.0000; 0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(0.5), DEGtoANG(30.0))`: printed the matrix 0.8661 0.2499 0.0000; -0.2499 0.8661 0.0000; 0.0000 0.0000 0.8996; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(12.75), DEGtoANG(30.0))`: printed the matrix 0.8661 6.3734 0.0000; -6.3734 0.8661 0.0000; 0.0000 0.0000 22.6350; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(-100.25), DEGtoANG(30.0))`: printed the matrix 0.8661 -50.1128 0.0000; 50.1128 0.8661 0.0000; 0.0000 0.0000 1346.6813; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1000.0), DEGtoANG(30.0))`: printed the matrix 0.8661 499.8779 0.0000; -499.8779 0.8661 0.0000; 0.0000 0.0000 2271.9989; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(0.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(90.0))`: printed the matrix 0.0000 1.0000 0.0000; -1.0000 0.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(180.0))`: printed the matrix -1.0000 0.0002 0.0000; -0.0002 -1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotAX(toFIXED(0.0), toFIXED(0.0), toFIXED(1.0), DEGtoANG(-45.0))`: printed the matrix 0.7072 -0.7071 0.0000; 0.7071 0.7072 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: an axis that is not one of X, Y or Z; an axis that is not of length 1.

## `slRotX`

`void slRotX(ANGLE)`

Multiplies the current matrix by a 30-degree rotation about the X axis: row 1 stays 1.0000 0.0000 0.0000, row 2 becomes 0.0000 0.8661 0.4999, row 3 becomes 0.0000 -0.4999 0.8661, and row 4 stays 0.0000 0.0000 0.0000.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slRotX(DEGtoANG(30.0))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 1.0000 0.0000 0.0000; 0.0000 0.8661 0.4999; 0.0000 -0.4999 0.8661; 0.0000 0.0000 0.0000 (hex 000100000000000000000000000000000000DDB800007FF800000000FFFF80080000DDB8000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotX(DEGtoANG(30.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 0.4999; 0.0000 -0.4999 0.8661; 0.0000 0.0000 0.0000
- `slRotX(DEGtoANG(0.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotX(DEGtoANG(30.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 0.4999; 0.0000 -0.4999 0.8661; 0.0000 0.0000 0.0000
- `slRotX(DEGtoANG(90.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 -1.0000 0.0000; 0.0000 0.0000 0.0000
- `slRotX(DEGtoANG(180.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 -1.0000 0.0002; 0.0000 -0.0002 -1.0000; 0.0000 0.0000 0.0000
- `slRotX(DEGtoANG(-45.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.7072 -0.7071; 0.0000 0.7071 0.7072; 0.0000 0.0000 0.0000

slRotX takes its sine and cosine from the table in "The sine and cosine of the rotations" above, at a >> 1 (#256).

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: the effect of slUnitMatrix or slPushMatrix, other angle values, or whether the rotation is pre-multiplied or post-multiplied.

## `slRotXSC`

`void slRotXSC(FIXED, FIXED)`

Multiplies the current matrix by a rotation about the X axis, with the sine argument 0.4999 and cosine argument 0.8661: row 1 stays 1.0000 0.0000 0.0000, row 2 becomes 0.0000 0.8661 0.4999, row 3 becomes 0.0000 -0.4999 0.8661, and row 4 stays 0.0000 0.0000 0.0000.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: .
- wrote the matrix (out1), rows as 16.16 fixed point: 1.0000 0.0000 0.0000; 0.0000 0.8661 0.4999; 0.0000 -0.4999 0.8661; 0.0000 0.0000 0.0000 (hex 000100000000000000000000000000000000DDB800007FF800000000FFFF80080000DDB8000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotXSC(slSin(DEGtoANG(30.0)), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 0.4999; 0.0000 -0.4999 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(0.0), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 0.0000; 0.0000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(1.0), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 1.0000; 0.0000 -1.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(-1.0), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 -1.0000; 0.0000 1.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(0.5), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 0.5000; 0.0000 -0.5000 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(12.75), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 12.7500; 0.0000 -12.7500 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(-100.25), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 -100.2500; 0.0000 100.2500 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(toFIXED(1000.0), slCos(DEGtoANG(30.0)))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.8661 1000.0000; 0.0000 -1000.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(0.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.0000 0.4999; 0.0000 -0.4999 0.0000; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(1.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.4999; 0.0000 -0.4999 1.0000; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(-1.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 -1.0000 0.4999; 0.0000 -0.4999 -1.0000; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(0.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.5000 0.4999; 0.0000 -0.4999 0.5000; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(12.75))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 12.7500 0.4999; 0.0000 -0.4999 12.7500; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(-100.25))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 -100.2500 0.4999; 0.0000 -0.4999 -100.2500; 0.0000 0.0000 0.0000
- `slRotXSC(slSin(DEGtoANG(30.0)), toFIXED(1000.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1000.0000 0.4999; 0.0000 -0.4999 1000.0000; 0.0000 0.0000 0.0000

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: the effect of other rotation angles, whether the multiplication is left or right, or how the result differs if the current matrix is not the identity.

## `slRotY`

`void slRotY(ANGLE)`

slRotY(DEGtoANG(30.0)) multiplies the current matrix by a Y-axis rotation, producing rows: 0.8661, 0.0000, -0.4999; 0.0000, 1.0000, 0.0000; 0.4999, 0.0000, 0.8661; 0.0000, 0.0000, 0.0000.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slRotY(DEGtoANG(30.0))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.8661; 0.0000 0.0000 0.0000 (hex 0000DDB800000000FFFF800800000000000100000000000000007FF8000000000000DDB8000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotY(DEGtoANG(30.0))`: printed the matrix 0.8661 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotY(DEGtoANG(0.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotY(DEGtoANG(30.0))`: printed the matrix 0.8661 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotY(DEGtoANG(90.0))`: printed the matrix 0.0000 0.0000 -1.0000; 0.0000 1.0000 0.0000; 1.0000 0.0000 0.0000; 0.0000 0.0000 0.0000
- `slRotY(DEGtoANG(180.0))`: printed the matrix -1.0000 0.0000 -0.0002; 0.0000 1.0000 0.0000; 0.0002 0.0000 -1.0000; 0.0000 0.0000 0.0000
- `slRotY(DEGtoANG(-45.0))`: printed the matrix 0.7072 0.0000 0.7071; 0.0000 1.0000 0.0000; -0.7071 0.0000 0.7072; 0.0000 0.0000 0.0000

slRotY takes its sine and cosine from the table in "The sine and cosine of the rotations" above, at a >> 1 (#256).

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: the effect of slPushMatrix, slUnitMatrix, or slGetMatrix on the final state; whether the matrix is updated in-place or returned; the exact timing of the write within the frame.

## `slRotYSC`

`void slRotYSC(FIXED, FIXED)`

Multiplies the current matrix by a rotation about Y given as its sine and cosine: with slSin and slCos of 30 degrees on a unit matrix, the rows read back are 0.8661 0 -0.4999; 0 1 0; 0.4999 0 0.8661; 0 0 0, the same matrix slRotY(30 degrees) gives.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: .
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.8661; 0.0000 0.0000 0.0000 (hex 0000DDB800000000FFFF800800000000000100000000000000007FF8000000000000DDB8000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotYSC(slSin(DEGtoANG(30.0)), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(0.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(1.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 -1.0000; 0.0000 1.0000 0.0000; 1.0000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(-1.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 1.0000; 0.0000 1.0000 0.0000; -1.0000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(0.5), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 -0.5000; 0.0000 1.0000 0.0000; 0.5000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(12.75), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 -12.7500; 0.0000 1.0000 0.0000; 12.7500 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(-100.25), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 100.2500; 0.0000 1.0000 0.0000; -100.2500 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(toFIXED(1000.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 -1000.0000; 0.0000 1.0000 0.0000; 1000.0000 0.0000 0.8661; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(0.0))`: printed the matrix 0.0000 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.0000; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(1.0))`: printed the matrix 1.0000 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(-1.0))`: printed the matrix -1.0000 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 -1.0000; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(0.5))`: printed the matrix 0.5000 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 0.5000; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(12.75))`: printed the matrix 12.7500 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 12.7500; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(-100.25))`: printed the matrix -100.2500 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 -100.2500; 0.0000 0.0000 0.0000
- `slRotYSC(slSin(DEGtoANG(30.0)), toFIXED(1000.0))`: printed the matrix 1000.0000 0.0000 -0.4999; 0.0000 1.0000 0.0000; 0.4999 0.0000 1000.0000; 0.0000 0.0000 0.0000

//? Not measured: values outside the sweep, and arguments swept together.
//? Not measured: a sine and cosine that are not of one angle.

## `slRotZ`

`void slRotZ(ANGLE)`

slRotZ(DEGtoANG(30.0)) multiplies the current matrix by a Z-rotation: the resulting matrix has row 0 as 0.8661 0.4999 0.0000, row 1 as -0.4999 0.8661 0.0000, row 2 as 0.0000 0.0000 1.0000, and row 3 as 0.0000 0.0000 0.0000.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slRotZ(DEGtoANG(30.0))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000 (hex 0000DDB800007FF800000000FFFF80080000DDB800000000000000000000000000010000000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotZ(DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZ(DEGtoANG(0.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZ(DEGtoANG(30.0))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZ(DEGtoANG(90.0))`: printed the matrix 0.0000 1.0000 0.0000; -1.0000 0.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZ(DEGtoANG(180.0))`: printed the matrix -1.0000 0.0002 0.0000; -0.0002 -1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZ(DEGtoANG(-45.0))`: printed the matrix 0.7072 -0.7071 0.0000; 0.7071 0.7072 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000

slRotZ takes its sine and cosine from the table in "The sine and cosine of the rotations" above, at a >> 1 (#256).

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: the effect of other angles, the state of the matrix before the call (assumed identity here), or the internal representation of ANGLE.

## `slRotZSC`

`void slRotZSC(FIXED, FIXED)`

Applies a 30-degree rotation about the Z axis to the current matrix: row 1 is 0.8661 0.4999 0.0000, row 2 is -0.4999 0.8661 0.0000, row 3 is 0.0000 0.0000 1.0000, and row 4 is 0.0000 0.0000 0.0000.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: .
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000 (hex 0000DDB800007FF800000000FFFF80080000DDB800000000000000000000000000010000000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slRotZSC(slSin(DEGtoANG(30.0)), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.4999 0.0000; -0.4999 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(0.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.0000 0.0000; 0.0000 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(1.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 1.0000 0.0000; -1.0000 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(-1.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 -1.0000 0.0000; 1.0000 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(0.5), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 0.5000 0.0000; -0.5000 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(12.75), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 12.7500 0.0000; -12.7500 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(-100.25), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 -100.2500 0.0000; 100.2500 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(toFIXED(1000.0), slCos(DEGtoANG(30.0)))`: printed the matrix 0.8661 1000.0000 0.0000; -1000.0000 0.8661 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(0.0))`: printed the matrix 0.0000 0.4999 0.0000; -0.4999 0.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(1.0))`: printed the matrix 1.0000 0.4999 0.0000; -0.4999 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(-1.0))`: printed the matrix -1.0000 0.4999 0.0000; -0.4999 -1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(0.5))`: printed the matrix 0.5000 0.4999 0.0000; -0.4999 0.5000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(12.75))`: printed the matrix 12.7500 0.4999 0.0000; -0.4999 12.7500 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(-100.25))`: printed the matrix -100.2500 0.4999 0.0000; -0.4999 -100.2500 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slRotZSC(slSin(DEGtoANG(30.0)), toFIXED(1000.0))`: printed the matrix 1000.0000 0.4999 0.0000; -0.4999 1000.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: the effect of slPushMatrix, slUnitMatrix, slGetMatrix, or slPopMatrix individually; other rotation angles; whether the rotation is pre-multiplied or post-multiplied relative to existing matrix state.

## `slScale`

`void slScale(FIXED, FIXED, FIXED)`

Multiplies the current matrix by a diagonal scale matrix on the right, setting the diagonal entries to the three arguments: x = 2.0 gave row 1 col 1 2.0000, y = 0.5 gave row 2 col 2 0.5000, z = 3.0 gave row 3 col 3 3.0000, with all off-diagonal entries zero.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(3.0))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000 (hex 000200000000000000000000000000000000800000000000000000000000000000030000000000000000000000000000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(0.0), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 0.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(1.0), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(-1.0), toFIXED(0.5), toFIXED(3.0))`: printed the matrix -1.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(0.5), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 0.5000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(12.75), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 12.7500 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(-100.25), toFIXED(0.5), toFIXED(3.0))`: printed the matrix -100.2500 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(1000.0), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 1000.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.0), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.0000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(1.0), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(-1.0), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 -1.0000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(12.75), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 12.7500 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(-100.25), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 -100.2500 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(1000.0), toFIXED(3.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 1000.0000 0.0000; 0.0000 0.0000 3.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(0.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 0.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(1.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(-1.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 -1.0000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(0.5))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 0.5000; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(12.75))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 12.7500; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(-100.25))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 -100.2500; 0.0000 0.0000 0.0000
- `slScale(toFIXED(2.0), toFIXED(0.5), toFIXED(1000.0))`: printed the matrix 2.0000 0.0000 0.0000; 0.0000 0.5000 0.0000; 0.0000 0.0000 1000.0000; 0.0000 0.0000 0.0000

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: the effect on a non-identity current matrix (the probe used the identity matrix); whether the scale is applied pre-multiply or post-multiply relative to existing rotations or translations.

## `slTranslate`

`void slTranslate(FIXED, FIXED, FIXED)`

Sets the translation part of the current matrix: the fourth row holds the arguments as fixed-point values, x = 10.0 gave 10.0000, y = -4.0 gave -4.0000, and z = 3.5 gave 3.5000, while the first three rows remain the identity.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(3.5))`.
- wrote the matrix (out1), rows as 16.16 fixed point: 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 3.5000 (hex 000100000000000000000000000000000001000000000000000000000000000000010000000A0000FFFC000000038000)

Measured: round 2, one call per variant (each argument changed alone from the first call; the probe makes the call, then two frames pass; what is listed is what differs from the same program without the calls at that point):
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 3.5000
- `slTranslate(toFIXED(0.0), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.0000 -4.0000 3.5000
- `slTranslate(toFIXED(1.0), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 1.0000 -4.0000 3.5000
- `slTranslate(toFIXED(-1.0), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; -1.0000 -4.0000 3.5000
- `slTranslate(toFIXED(0.5), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 0.5000 -4.0000 3.5000
- `slTranslate(toFIXED(12.75), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 12.7500 -4.0000 3.5000
- `slTranslate(toFIXED(-100.25), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; -100.2500 -4.0000 3.5000
- `slTranslate(toFIXED(1000.0), toFIXED(-4.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 1000.0000 -4.0000 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(0.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 0.0000 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(1.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 1.0000 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(-1.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -1.0000 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(0.5), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 0.5000 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(12.75), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 12.7500 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(-100.25), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -100.2500 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(1000.0), toFIXED(3.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 1000.0000 3.5000
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(0.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 0.0000
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(1.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 1.0000
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(-1.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 -1.0000
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(0.5))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 0.5000
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(12.75))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 12.7500
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(-100.25))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 -100.2500
- `slTranslate(toFIXED(10.0), toFIXED(-4.0), toFIXED(1000.0))`: printed the matrix 1.0000 0.0000 0.0000; 0.0000 1.0000 0.0000; 0.0000 0.0000 1.0000; 10.0000 -4.0000 1000.0000

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: whether the translation is added to an existing fourth row or replaces it, the effect of the earlier slUnitMatrix call, or the state of the matrix stack after slPopMatrix.

## `slTransposeMatrix`

`void slTransposeMatrix(void)`

The current matrix was transposed in place: the input rows (1,2,3; 4,5,6; 7,8,9; 10,11,12) became columns, so the output rows are 1,4,7; 2,5,8; 3,6,9; and the fourth row is 0,0,0, replacing the input's fourth row of 10,11,12.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slTransposeMatrix()`.
- wrote the matrix (out1), rows as 16.16 fixed point: 1.0000 4.0000 7.0000; 2.0000 5.0000 8.0000; 3.0000 6.0000 9.0000; 0.0000 0.0000 0.0000 (hex 000100000004000000070000000200000005000000080000000300000006000000090000000000000000000000000000)

//? Not shown: whether the original fourth row (10,11,12) is discarded or moved elsewhere; the effect of slTransposeMatrix on a matrix with non-identity fourth-row values.

## `slUnitAngle`

`void slUnitAngle(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slUnitAngle(m)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000

slUnitAngle(m) writes rows 0 to 2 only (36 bytes): into a matrix filled with A5 it gave 000100000000000000000000000000000001000000000000000000000000000000010000A5A5A5A5A5A5A5A5A5A5A5A5, row 3 untouched (A5A5A5A5). slUnitAngle(CURRENT) with the translation (7, -8, 9) in the current matrix leaves 00010000 00000000 00000000; 00000000 00010000 00000000; 00000000 00000000 00010000; 00070000 FFF80000 00090000: the rotation part becomes the unit, the translation stays (#256, case m256_row4).

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slUnitMatrix`

`void slUnitMatrix(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slUnitMatrix(mat)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000

slUnitMatrix(m) writes all 48 bytes of m: rows 0 to 2 the unit matrix and row 3 zero; into a matrix filled with A5 first it gave 000100000000000000000000000000000001000000000000000000000000000000010000000000000000000000000000 (row 3 written, 00000000 00000000 00000000). slUnitMatrix(CURRENT) with a translation in the current matrix leaves 00010000 00000000 00000000; 00000000 00010000 00000000; 00000000 00000000 00010000; 00000000 00000000 00000000: the translation is cleared too (#256, case m256_row4).

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slUnitTranslate`

`void slUnitTranslate(FIXED (*)[3])`

Clears the translation of the current matrix and keeps its rotation: after slTranslate(7, -2, 5.5) and slRotZ(45 degrees), the matrix read back has the rotation rows 0.7071 0.7071 0; -0.7071 0.7071 0; 0 0 1 and the translation row 0 0 0.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slUnitTranslate(CURRENT)`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.7071 0.7071 0.0000; -0.7071 0.7071 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000 (hex 0000B5030000B50400000000FFFF4AFC0000B50300000000000000000000000000010000000000000000000000000000)

With a matrix of the program's it clears that matrix's translation and keeps its rotation, and the current matrix doesn't change: slUnitTranslate(m), with m the unit matrix translated by (7, -2, 5.5), left m the unit matrix, and the current matrix kept its rotation by 30 degrees about Z and its translation (3, 4, 5).

Measured (round 9): native emulator, commit 1129befd, Sega's SGL: [`records/misc9.txt`](records/misc9.txt) (#250), its first three lines.
