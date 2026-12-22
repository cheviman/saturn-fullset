; Name:         add.dsp
; Description:  jobs_collect's SCU DSP program (#949): adds ADDED to the parameter and leaves the sum in its place, so
;               the next job's parameter, written there too, can't be taken for this one's result.
; Version:      0.1.0
; Created:      21-12-2026
; Modified:     21-12-2026
; Author:       Sebastian Toyos
;
; The parameter and the result, in data RAM 3: word 0.

ADDED = 100			; jobs_collect.h's JOBS_COLLECT_ADDED

start:
	MOV 0,CT3
	MOV M3,A  MOV ADDED,PL
	ADD  MOV ALL,MC3
	END
