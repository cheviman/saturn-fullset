<!--
	Name:         math.md
	Description:  The behavior of SGL and SBL functions, module math (#22)
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# Math: matrices, vectors, angles

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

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

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slConvert3Dto2DFX(pos, result)`; `slConvert3Dto2DFX(pos2, result2)`.
- returned (ret1): 00000000
- wrote through its pointer (out1): 0000000000000000
- returned (ret2): 00000000
- wrote through its pointer (out2): 0000000000000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slGetMatrix`

`void slGetMatrix(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slGetMatrix(mat_buf)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slInversMatrix`

`void slInversMatrix(void)`

Replaces the current matrix with its inverse: after slTranslate(10, -4, 3) and slRotY(30 degrees), the matrix read back has the rotation transposed (rows 0.8661 0 0.4999; 0 1 0; -0.4999 0 0.8661) and the translation row (-7.1601, 4.0000, -7.5938), the point that the inverse carries the translated origin back to.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slInversMatrix()`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.8661 0.0000 0.4999; 0.0000 1.0000 0.0000; -0.4999 0.0000 0.8661; -7.1601 4.0000 -7.5938 (hex 0000DDB80000000000007FF8000000000001000000000000FFFF8008000000000000DDB9FFF8D70200040000FFF86800)

//? Not measured: a matrix with scaling; precision beyond these four decimals.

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

//? Not measured: values outside the sweep, and arguments swept together.
//? Not shown: how the basis and translation change with a non-zero up angle or different camera/target coordinates; whether slUnitMatrix reset the matrix before slLookAt or if slLookAt replaces the matrix unconditionally.

## `slMultiMatrix`

`void slMultiMatrix(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slMultiMatrix(probe_mat)`; `slMultiMatrix(probe_mat)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000
- wrote through its pointer (out2): 000200000000000000000000000000000003000000000000000000000000000000040000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPopMatrix`

`bool slPopMatrix(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPopMatrix()`; `slPopMatrix()`; `slPopMatrix()`.
- returned (ret1): 00000001
- returned (ret2): 00000000
- returned (ret3): 00000000

//? The measured record above is what is known: with several calls the dump shows the state after the last one, so what each argument sets is not separated; other argument values, and when within the frame the change is written, are not measured.

## `slPushMatrix`

`bool slPushMatrix(void)`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slPushMatrix()`; `slPushMatrix()`; `slPushMatrix()`.
- returned (ret1): 00000001
- returned (ret2): 00000001
- returned (ret3): 00000001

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

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slUnitMatrix`

`void slUnitMatrix(FIXED (*)[3])`

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slUnitMatrix(mat)`.
- wrote through its pointer (out1): 000100000000000000000000000000000001000000000000000000000000000000010000

//? The measured record above is what is known: other argument values, and when within the frame the change is written, are not measured.

## `slUnitTranslate`

`void slUnitTranslate(FIXED (*)[3])`

Clears the translation of the current matrix and keeps its rotation: after slTranslate(7, -2, 5.5) and slRotZ(45 degrees), the matrix read back has the rotation rows 0.7071 0.7071 0; -0.7071 0.7071 0; 0 0 1 and the translation row 0 0 0.

Measured: native emulator, dump at frame 1200, against the same program with the call switched off; the calls: `slUnitTranslate(CURRENT)`.
- wrote the matrix (out1), rows as 16.16 fixed point: 0.7071 0.7071 0.0000; -0.7071 0.7071 0.0000; 0.0000 0.0000 1.0000; 0.0000 0.0000 0.0000 (hex 0000B5030000B50400000000FFFF4AFC0000B50300000000000000000000000000010000000000000000000000000000)

//? Not measured: the argument other than CURRENT.
