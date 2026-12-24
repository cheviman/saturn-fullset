; Name:         points_dsp.dsp
; Description:  libmic3d's points through the mesh's matrix on the SCU DSP (#701), 15 at a time: each one's x, y and z
;               before the eye and the sort list its depth goes to, bit for bit what render.c's _points_project works
;               out on an SH-2.
; Version:      0.1.0
; Created:      24-12-2026
; Modified:     24-12-2026
; Author:       Sebastian Toyos
;
; The parameters, in data RAM 3 from word 0 (points_dsp.c writes them):
;   0  the points' address / 4        x, y, z each
;   1  the results' address / 4       64 words a block
;   2  the blocks to do, 1 or more
;   3  the matrix's address / 4       a fix16_mat43_t: the rotation's 9 words by rows, then the translation's 3
;   4  the depth's scale, 5 the sort lists' scale, 6 the depth's offset (points.h)
;
; A block's results: 15 x, 15 y, 15 z, 15 words whose upper half is the sort list, 3 words of nothing, and the blocks
; that were left when it was written, this one too: the last word the DMA moves, which the SH-2 waits for.
;
; The same bits: an SH-2 adds a row's three products in 64 bits, takes bits 47 to 16 (XTRCT) and adds the translation in
; 32. Here the accumulator is 48 bits and ALH is its bits 47 to 16 (SCU User's Manual ST-097-R5, 4.1), and the
; translation goes in before, as a product by 65536 (1.0): the same bits 47 to 16. The sort list is bits 47 to 32 of a
; product, which the 48 bits have, and _points_project takes no more of it (int16_t).
;
; The ways of the DMA, the waits and the loops are sdk/tests/jobs/transform.dsp's, whose results were right on the
; console (#49): add number 2 is the next long word of work RAM-H, a jump is taken after the command behind it, and a
; product is ready for MOV MUL,P the command after its factors are loaded.

POINTS = 15
IN_WORDS = POINTS * 3
VIEW_WORDS = POINTS * 3			; x, y and z, from RAM 1
LIST_WORDS = 64 - VIEW_WORDS		; the sort lists and the blocks' word, from RAM 0
LEFT_WORD = LIST_WORDS - 1
RAW = 16				; the matrix as memory has it, in RAM 3
ONE = 7					; 65536 in RAM 3
DEPTHS = 12				; the depth's factors in RAM 2

start:
	MOV 3,CT3
	MOV M3,RA0
	MOV RAW,CT3
	DMA2 D0,M3,12
matrix_wait:
	JMP T0,matrix_wait
	NOP

; RAM 2: the matrix's rows of four, the translation's part the fourth, then the depth's scale, 65536 and the lists' scale
	MOV RAW,CT3
	MOV 0,CT2
	MOV MC3,MC2
	MOV MC3,MC2
	MOV MC3,MC2
	MOV 4,CT2
	MOV MC3,MC2
	MOV MC3,MC2
	MOV MC3,MC2
	MOV 8,CT2
	MOV MC3,MC2
	MOV MC3,MC2
	MOV MC3,MC2
	MOV 3,CT2
	MOV MC3,MC2
	MOV 7,CT2
	MOV MC3,MC2
	MOV 11,CT2
	MOV MC3,MC2
	MOV 4,CT3
	MOV MC3,MC2
	MVI 65536,MC2
	MOV 5,CT3
	MOV MC3,MC2
	MOV ONE,CT3
	MVI 65536,MC3

	MOV 0,CT3
	MOV MC3,RA0
	MOV MC3,WA0

block:
	MOV 0,CT0
	DMA2 D0,M0,IN_WORDS		; RA0 moves on to the next block
in_wait:
	JMP T0,in_wait
	MOV 0,CT1

; A row against the block's points. A point's first factors are loaded in the command that stores the one before:
;	x, m0 loaded
;	P = x * m0; y, m1 loaded; A = 0
;	A = x * m0; P = y * m1; z, m2 loaded
;	A += y * m1; P = z * m2; 1.0 and the translation loaded
;	A += z * m2; P = 1.0 * t; CT2 back to the row's first word
;	BTM
;	bits 47 to 16 of the sum and P into RAM 1; the next point's x, m0 loaded
	MOV ONE,CT3
	MOV 0,CT0
	MOV 0,CT2
	MVI POINTS - 1,LOP
	MOV row0,TOP
	MOV MC0,X  MOV MC2,Y
row0:
	MOV MC0,X  MOV MUL,P  MOV MC2,Y  CLR A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV M3,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MUL,P  MOV ALU,A  MOV 0,CT2
	BTM
	AD2  MOV MC0,X  MOV MC2,Y  MOV ALH,MC1

	MOV 0,CT0
	MOV 4,CT2
	MVI POINTS - 1,LOP
	MOV row1,TOP
	MOV MC0,X  MOV MC2,Y
row1:
	MOV MC0,X  MOV MUL,P  MOV MC2,Y  CLR A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV M3,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MUL,P  MOV ALU,A  MOV 4,CT2
	BTM
	AD2  MOV MC0,X  MOV MC2,Y  MOV ALH,MC1

	MOV 0,CT0
	MOV 8,CT2
	MVI POINTS - 1,LOP
	MOV row2,TOP
	MOV MC0,X  MOV MC2,Y
row2:
	MOV MC0,X  MOV MUL,P  MOV MC2,Y  CLR A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV M3,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MUL,P  MOV ALU,A  MOV 8,CT2
	BTM
	AD2  MOV MC0,X  MOV MC2,Y  MOV ALH,MC1

; The sort lists: z times the depth's scale, bits 47 to 16, plus the offset, times the lists' scale: bits 47 to 16 of
; that product, the list its upper half.
	MOV 6,CT3
	MOV 0,CT0
	MOV POINTS * 2,CT1
	MOV DEPTHS,CT2
	MVI POINTS - 1,LOP
	MOV list,TOP
	MOV MC1,X  MOV MC2,Y  CLR A
list:
	MOV M3,X  MOV MUL,P  MOV MC2,Y	; P = z * scale; the offset, 65536 loaded
	AD2  MOV MUL,P  MOV ALU,A	; A = z * scale; P = offset * 65536
	AD2  MOV MC2,Y  CLR A  MOV ALH,RX	; their sum's bits 47 to 16 and the lists' scale loaded
	MOV MUL,P  MOV DEPTHS,CT2
	BTM
	AD2  MOV MC1,X  MOV MC2,Y  MOV ALH,MC0	; the next point's z, scale loaded

; The blocks left, this one too, after the lists, and the block out
	MOV 2,CT3
	MOV LEFT_WORD,CT0
	MOV M3,MC0
	MOV 0,CT1
	DMA2 M1,D0,VIEW_WORDS		; WA0 moves on
view_wait:
	JMP T0,view_wait
	MOV 0,CT0
	DMA2 M0,D0,LIST_WORDS
list_wait:
	JMP T0,list_wait
	MOV 2,CT3

	MOV M3,A  MOV 1,PL		; the blocks left, less 1
	SUB  MOV ALL,MC3
	JMP NZ,block
	NOP
	END
