/**
 *    Name:         sega_snd_macros.h
 *    Description:  The macros of sega_snd.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sega_snd.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SEGA_SND_MACROS_H_
#define _JANUS_SGL_SEGA_SND_MACROS_H_

/* These take the structure itself, not a pointer to it, unlike sega_cdc.h's and sgl_cpk.h's: SaturnRingLib
 * writes SND_INI_PRG_ADR(init) = ... with init a SndIniDt and then passes &init to SND_Init (srl_sound.hpp,
 * 796552f). The spec's sentences say "of a sound initialization structure" for both kinds. */

/** Accessor for the area address field of a sound initialization structure. */
#define SND_INI_ARA_ADR(s) ((s).ara_adr)

/** Accessor for the area size field of a sound initialization structure. */
#define SND_INI_ARA_SZ(s) ((s).ara_sz)

/** Accessor for the program address field of a sound initialization structure. */
#define SND_INI_PRG_ADR(s) ((s).prg_adr)

/** Accessor for the program size field of a sound initialization structure. */
#define SND_INI_PRG_SZ(s) ((s).prg_sz)

#endif /* _JANUS_SGL_SEGA_SND_MACROS_H_ */