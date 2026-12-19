; Name:         transform.dsp
; Description:  The job system's test disc's SCU DSP program (#49): points (x, y, z, 1) through a 3x4 matrix, a
;               block of 16 points at a time, fetched from work RAM and left there by the DSP's own DMA. What an
;               SH-2 does in jobs.h's words (main.c's _transform), bit for bit.
; Version:      0.1.0
; Created:      29-11-2026
; Modified:     08-12-2026
; Author:       Sebastian Toyos
;
; The parameters, in data RAM 3 from word 0 (main.c writes them through the job system, cpu/job.h):
;   0  the points' address / 4       64 words a block: 16 points of x, y, z, 1
;   1  the results' address / 4      48 words a block: the 16 first results, the 16 second, the 16 third
;   2  the blocks to do, 1 or more
;   3  the matrix's address / 4      12 words, row by row
; RA0 and WA0 count long words (SCU User's Manual p. 87: "the external memory transfer begin address"; the
; emulators read the address as the register times 4).
;
; The DMAs use the address add number 2. The manual counts a B-bus transfer in 16-bit units (p. 134: a write is
; 16bit, and 32bit data goes in two halves), so 2 is the next long word. It gives no rule for work RAM: MAME's
; scudsp.cpp steps a work RAM read 4 bytes only with the add code's bit 1 set and leaves it in place with number 1,
; and the native steps it by half the number, so the two agree on 2. So does the console (this disc, 0.1.0, SD folder
; "J-49 jobs 904837a", 08-12-2026): its DSP did 336 of the 768 jobs and every step's results were the model's, so 2
; moves one long word in work RAM-H both ways, the points read in and the results written out. The other add numbers
; there are #559's and #560's.
;
; A DMA sets T0 and the program runs on (p. 87): each one is waited for before the RAM it fills is read.
; A jump is taken after the command that follows it (4.3, p. 85), so each has a NOP behind it, or a command the
; loop wants run.

POINTS = 16			; points a block: 64 words of data RAM, 4 a point
IN_WORDS = POINTS * 4
OUT_WORDS = POINTS * 3
MATRIX_WORDS = 12

start:
	MOV 3,CT3
	MOV M3,RA0			; the matrix into RAM 2
	MOV 0,CT2
	DMA2 D0,M2,MATRIX_WORDS
matrix_wait:
	JMP T0,matrix_wait
	NOP
	MOV 0,CT3
	MOV MC3,RA0			; the points' address
	MOV MC3,WA0			; the results' address; CT3 is left at the blocks' word

block:
	MOV 0,CT0
	DMA2 D0,M0,IN_WORDS		; a block of points into RAM 0; RA0 moves on to the next block
in_wait:
	JMP T0,in_wait
	MOV 0,CT1			; (the jump's slot) the results from RAM 1's word 0

; A row: the matrix's row r against each point, RAM 0's 64 words in order (CT0 comes back to 0 by itself) and RAM
; 2's 4 words of the row again for each point (CT2 set back at each point). One product a command: the multiplier
; gives RX * RY the command after they are loaded, MOV MUL,P takes it, and AD2 adds P to A the command after that.
;	1  x, m0 loaded
;	2  P = x * m0; y, m1 loaded; A = 0
;	3  A = x * m0; P = y * m1; z, m2 loaded
;	4  A += y * m1; P = z * m2; 1, m3 loaded
;	5  A += z * m2; P = m3; CT2 back to the row's first word
;	6  BTM: back to 1 for the next point, after the command below
;	7  the sum and m3, its low 32 bits into RAM 1

	MOV 0,CT2
	MVI POINTS - 1,LOP
	MOV row0,TOP
row0:
	MOV MC0,X  MOV MC2,Y
	MOV MC0,X  MOV MUL,P  MOV MC2,Y  CLR A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MUL,P  MOV ALU,A  MOV 0,CT2
	BTM
	AD2  MOV ALL,MC1

	MOV 4,CT2
	MVI POINTS - 1,LOP
	MOV row1,TOP
row1:
	MOV MC0,X  MOV MC2,Y
	MOV MC0,X  MOV MUL,P  MOV MC2,Y  CLR A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MUL,P  MOV ALU,A  MOV 4,CT2
	BTM
	AD2  MOV ALL,MC1

	MOV 8,CT2
	MVI POINTS - 1,LOP
	MOV row2,TOP
row2:
	MOV MC0,X  MOV MC2,Y
	MOV MC0,X  MOV MUL,P  MOV MC2,Y  CLR A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MC0,X  MOV MUL,P  MOV MC2,Y  MOV ALU,A
	AD2  MOV MUL,P  MOV ALU,A  MOV 8,CT2
	BTM
	AD2  MOV ALL,MC1

	MOV 0,CT1
	DMA2 M1,D0,OUT_WORDS		; the block's results out; WA0 moves on to the next block
out_wait:
	JMP T0,out_wait
	MOV 2,CT3			; (the jump's slot) the blocks' word

	MOV M3,A  MOV 1,PL		; the blocks left, less 1
	SUB  MOV ALL,MC3
	JMP NZ,block
	NOP
	END
