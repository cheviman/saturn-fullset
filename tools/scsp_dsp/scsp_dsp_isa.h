/**
 *    Name:         scsp_dsp_isa.h
 *    Description:  The fields of a step of the SCSP's DSP (#1240): where each one is in the step's 64 bits
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A step is four 16-bit words of MPRO, the first one's bits the step's highest (SCSP User's Manual ST-077-R2
 *    p. 32 and 107: 128 steps of 64 bits).
 *
 *    //? The manual has no table of a step's bits. These are the ones the native emulator reads, ScspEngine::
 *    _decodeDsp in saturn-chevoz's src/scsp/scsp.cpp, which runs the commercial games' DSP programs; Janus's
 *    own two programs (scsp_cd_level.c, sdk/tests/dsp_effect/echo.h) are written with them. The console hasn't
 *    been asked about each.
 */

#ifndef SATSCSP_SCSP_DSP_ISA_H
#define SATSCSP_SCSP_DSP_ISA_H

/* The sizes of the DSP's memories (ST-077-R2 p. 31-32 and 107). */
#define SCSP_DSP_ISA_STEPS		128
#define SCSP_DSP_ISA_STEP_WORDS		4
#define SCSP_DSP_ISA_COEFS		64
#define SCSP_DSP_ISA_ADDRESSES		32
#define SCSP_DSP_ISA_TEMPS		128
#define SCSP_DSP_ISA_MEMS		32
#define SCSP_DSP_ISA_MIXS		16
#define SCSP_DSP_ISA_EXTS		2
#define SCSP_DSP_ISA_EFREGS		16

/* A coefficient is 13 bits, signed, at the word's top (Figure 4.5): 4096 is 1, which isn't one of them. */
#define SCSP_DSP_ISA_COEF_ONE		4096
#define SCSP_DSP_ISA_COEF_SHIFT		3

/* The ring: 8K words at RBL 0, twice as many at each one more (scsp/control.h). */
#define SCSP_DSP_ISA_RING_WORDS		8192
#define SCSP_DSP_ISA_RBL_MAX		3

/* The float 0, in the words the DSP reads without NOFL. //? The format is the native emulator's (integerADspFloat(0) in
 * saturn-chevoz's src/scsp/scsp.cpp): ST-077-R2 doesn't give it. */
#define SCSP_DSP_ISA_SILENCE_FLOAT	0x6000

/* What INPUTS is, by IRA: MEMS from 0, MIXS from 20H, EXTS at 30H and 31H; from 32H on it stays as it was. */
#define SCSP_DSP_ISA_IRA_MIXS		0x20
#define SCSP_DSP_ISA_IRA_EXTS		0x30
#define SCSP_DSP_ISA_IRA_HELD		0x32

/* Y, by YSEL: FRC_REG, COEF, or one of two parts of Y_REG. */
enum {
	SCSP_DSP_ISA_YSEL_FRC,
	SCSP_DSP_ISA_YSEL_COEF,
	SCSP_DSP_ISA_YSEL_YREG_HIGH,	/* Y_REG's bits 23 to 11 */
	SCSP_DSP_ISA_YSEL_YREG_LOW	/* Y_REG's bits 15 to 4 */
};

/* The shifter, SHFT1 and SHFT0: as it is or doubled, held to 24 bits or wrapping. */
enum {
	SCSP_DSP_ISA_SHIFT_SATURATE,	/* x1, held */
	SCSP_DSP_ISA_SHIFT_DOUBLE,	/* x2, held */
	SCSP_DSP_ISA_SHIFT_DOUBLE_WRAP,	/* x2 */
	SCSP_DSP_ISA_SHIFT_WRAP		/* x1 */
};

/* The fields, each with its name in the language, its word of the step (0 the highest), its bit and its width. */
#define SCSP_DSP_ISA_FIELDS(X) \
	X(TRA,   "tra",    0, 8,  7) \
	X(TWT,   "twt",    0, 7,  1) \
	X(TWA,   "twa",    0, 0,  7) \
	X(XSEL,  "xsel",   1, 15, 1) \
	X(YSEL,  "ysel",   1, 13, 2) \
	X(IRA,   "ira",    1, 6,  6) \
	X(IWT,   "iwt",    1, 5,  1) \
	X(IWA,   "iwa",    1, 0,  5) \
	X(TABLE, "table",  2, 15, 1) \
	X(MWT,   "mwt",    2, 14, 1) \
	X(MRT,   "mrt",    2, 13, 1) \
	X(EWT,   "ewt",    2, 12, 1) \
	X(EWA,   "ewa",    2, 8,  4) \
	X(ADRL,  "adrl",   2, 7,  1) \
	X(FRCL,  "frcl",   2, 6,  1) \
	X(SHIFT, "shift",  2, 4,  2) \
	X(YRL,   "yrl",    2, 3,  1) \
	X(NEGB,  "negb",   2, 2,  1) \
	X(ZERO,  "zero",   2, 1,  1) \
	X(BSEL,  "bsel",   2, 0,  1) \
	X(CRA,   "cra",    3, 9,  6) \
	X(NOFL,  "nofl",   3, 8,  1) \
	X(MASA,  "masa",   3, 2,  5) \
	X(ADREB, "adreb",  3, 1,  1) \
	X(NXADR, "nxadr",  3, 0,  1)

#define SCSP_DSP_ISA_FIELD_ENUM(id, name, word, bit, width)	FIELD_##id,
enum { SCSP_DSP_ISA_FIELDS(SCSP_DSP_ISA_FIELD_ENUM) FIELD_COUNT };
#undef SCSP_DSP_ISA_FIELD_ENUM

#endif
