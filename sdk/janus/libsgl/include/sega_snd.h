/**
 *    Name:         sega_snd.h
 *    Description:  SGL's header of this name, the 24 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

/**
 * @file
 * @brief SGL's header of this name, the 24 names of it interface.json gives.
 */

#ifndef _JANUS_SGL_SEGA_SND_H_
#define _JANUS_SGL_SEGA_SND_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
/** The value 2: one of sega_snd.h's sound constants. */
#define SND_KD_DSP_PRG 2

/** A type alias for uint8_t, naming a sound area map index. */
typedef uint8_t SndAreaMap;

/** A type alias for uint16_t, the type of the left and right members of SndCdHzVl. */
typedef uint16_t SndCdVlAnl;

/** A structure holding two SndCdVlAnl members, left and right. */
typedef struct {
	/** The left channel's level. */
	SndCdVlAnl left;
	/** The right channel's level. */
	SndCdVlAnl right;
} SndCdHzVl;

/** A structure holding three SndCdHzVl members: high, mid and low. */
typedef struct {
	/** A member of SndCdHzSrVl of type SndCdHzVl, named high. */
	SndCdHzVl high;
	/** A member of SndCdHzSrVl of type SndCdHzVl, named mid. */
	SndCdHzVl mid;
	/** A member of SndCdHzSrVl of type SndCdHzVl, named low. */
	SndCdHzVl low;
} SndCdHzSrVl;

/** A type alias for uint8_t, the type SND_ChgEfct takes as its parameter. */
typedef uint8_t SndEfctBnkNum;

/**
 * A structure of four members: the uint16_t pointers prg_adr and ara_adr, each with a uint16_t size, prg_sz and ara_sz;
 * SND_Init takes it.
 */
typedef struct {
	/** A member of SndIniDt of type uint16_t *, named prg_adr. */
	uint16_t *prg_adr;
	/** A member of SndIniDt of type uint16_t, named prg_sz. */
	uint16_t prg_sz;
	/** A member of SndIniDt of type uint16_t *, named ara_adr. */
	uint16_t *ara_adr;
	/** A member of SndIniDt of type uint16_t, named ara_sz. */
	uint16_t ara_sz;
} SndIniDt;

/** A type alias for uint8_t, the type of both parameters of SND_SetCdDaLev. */
typedef uint8_t SndLev;

/** A type alias for int8_t, the type of both parameters of SND_SetCdDaPan. */
typedef int8_t SndPan;

/**
 * A type alias for uint8_t, the return type of SND_ChgEfct, SND_ChgMap, SND_SetCdDaLev, SND_SetCdDaPan, SND_StartVlAnl
 * and SND_StopVlAnl.
 */
typedef uint8_t SndRet;

/**
 * libsgl has no body for it: what it gives isn't measured (spec/sgl/sound.md), so a program that calls it doesn't link.
 *
 * @return A SndRet.
 *
 * ### Example
 * @code{.c}
 * extern SndEfctBnkNum arg1; // the program's own
 * SndRet result = SND_ChgEfct(arg1);
 * @endcode
 */
extern SndRet SND_ChgEfct(SndEfctBnkNum);
/**
 * Waits until the driver has done every command before it. There is no map to change: Janus's driver places its data
 * itself.
 *
 * @return 0.
 *
 * ### Example
 * @code{.c}
 * extern SndAreaMap arg1; // the program's own
 * SndRet result = SND_ChgMap(arg1);
 * @endcode
 */
extern SndRet SND_ChgMap(SndAreaMap);
/**
 * libsgl has no body for it: what it gives isn't measured (spec/sgl/sound.md), so a program that calls it doesn't link.
 *
 * ### Example
 * @code{.c}
 * extern SndCdHzSrVl arg1[]; // the program's own
 * SND_GetAnlHzVl(arg1);
 * @endcode
 */
extern void SND_GetAnlHzVl(SndCdHzSrVl *);
/**
 * libsgl has no body for it: what it gives isn't measured (spec/sgl/sound.md), so a program that calls it doesn't link.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern SndCdVlAnl arg1[];
 * extern SndCdVlAnl arg2[];
 * SND_GetAnlTlVl(arg1, arg2);
 * @endcode
 */
extern void SND_GetAnlTlVl(SndCdVlAnl *, SndCdVlAnl *);
/**
 * Starts the sound: the 68EC000 is stopped, Janus's driver goes to sound RAM and starts. The driver and the map the
 * structure gives are Sega's data and aren't read. The program embeds the driver, with saturn_add_sound_driver() in
 * CMake.
 *
 * ### Example
 * @code{.c}
 * extern SndIniDt arg1[]; // the program's own
 * SND_Init(arg1);
 * @endcode
 */
extern void SND_Init(SndIniDt *);
/**
 * libsgl has no body for it: what it gives isn't measured (spec/sgl/sound.md), so a program that calls it doesn't link.
 *
 * @return A SndRet.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern uint16_t arg1[];
 * extern uint32_t arg2;
 * extern uint16_t arg3;
 * extern uint16_t arg4;
 * SND_MoveData(arg1, arg2, arg3, arg4);
 * @endcode
 */
extern void SND_MoveData(uint16_t *, uint32_t, uint16_t, uint16_t);
/**
 * Sets the level of the CD's sound, the left channel's and the right one's, 0 (none) to 7. A step is 6 dB. The pans
 * stay. SND_Init and slInitSound leave both at 0.
 *
 * @return 0, or 1 when the driver's queue is full; the same call again then gives both.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern SndLev arg1;
 * extern SndLev arg2;
 * SndRet result = SND_SetCdDaLev(arg1, arg2);
 * @endcode
 */
extern SndRet SND_SetCdDaLev(SndLev, SndLev);
/**
 * Sets the pan of the CD's two channels: 0 is the middle, 1 to 15 take the left output down 3 dB a step, and 17 to 31
 * the right one. 15 and 31 leave only the other. The levels stay.
 *
 * @return 0, or 1 when the driver's queue is full; the same call again then gives both.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern SndPan arg1;
 * extern SndPan arg2;
 * SndRet result = SND_SetCdDaPan(arg1, arg2);
 * @endcode
 */
extern SndRet SND_SetCdDaPan(SndPan, SndPan);
/**
 * libsgl has no body for it: what it gives isn't measured (spec/sgl/sound.md), so a program that calls it doesn't link.
 *
 * @return A SndRet.
 *
 * ### Example
 * @code{.c}
 * SndRet result = SND_StartVlAnl();
 * @endcode
 */
extern SndRet SND_StartVlAnl(void);
/**
 * libsgl has no body for it: what it gives isn't measured (spec/sgl/sound.md), so a program that calls it doesn't link.
 *
 * @return A SndRet.
 *
 * ### Example
 * @code{.c}
 * SndRet result = SND_StopVlAnl();
 * @endcode
 */
extern SndRet SND_StopVlAnl(void);

#ifdef __cplusplus
}
#endif

#include "sega_snd_macros.h"

#endif /* _JANUS_SGL_SEGA_SND_H_ */
