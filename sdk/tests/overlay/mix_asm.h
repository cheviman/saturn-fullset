/*
 *    Name:         mix_asm.h
 *    Description:  The assembly function of each overlay of #1167's program: table[x & 3] + x + (calls << 16), with its code,
 *                  its table and its count in sections of its own, which the overlay must take.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include "mix_test.h"

	.macro	mix_asm name, table:vararg
	.section .text.\name, "ax", @progbits
	.align	2
	.global	_\name
	.type	_\name, @function
_\name:
	mov.l	.Lcalls_\name, r1
	mov.l	@r1, r2
	add	#1, r2
	mov.l	r2, @r1
	mov	r4, r0
	and	#3, r0
	shll2	r0
	mov.l	.Ltable_\name, r1
	mov.l	@(r0, r1), r0
	add	r4, r0
	shll16	r2
	rts
	add	r2, r0
	.align	2
.Lcalls_\name:
	.long	.Lcount_\name
.Ltable_\name:
	.long	.Lvalues_\name
	.size	_\name, . - _\name

	.section .rodata.\name, "a", @progbits
	.align	2
.Lvalues_\name:
	.long	\table

	.section .bss.\name, "aw", @nobits
	.align	2
.Lcount_\name:
	.space	4
	.endm
