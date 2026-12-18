/**
 *    Name:         smem.h
 *    Description:  The SMPC's battery-backed memory (SMEM) as the last INTBACK read it, and the console's
 *                  language the BIOS keeps there (#38).
 *    Version:      0.1.1
 *    Created:      25-11-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  25-11-2026
 *    Author:       Sebastian Toyos
 *
 *    SMEM is 4 bytes, SMEM1 to SMEM4: INTBACK's status returns them in OREG12-15 (ST-169-R1 p.41) and SETSMEM
 *    writes them (p.44). Janus's own INTBACK, every VBLANK-IN once input_init() has run, asks for the status
 *    (smpc_peripheral.c), so a program that reads the pads has SMEM a frame later.
 */

#ifndef _JANUS_SMPC_SMEM_H_
#define _JANUS_SMPC_SMEM_H_

/// @file
/// @brief The SMPC's battery-backed memory (SMEM) and the console language the BIOS stores there.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// The SMPC's battery-backed memory: SMEM1 to SMEM4 (ST-169-R1 p.44).
#define SMPC_SMEM_SIZE 4

/// The console's language, as the BIOS keeps it: the low nibble of SMEM4. Measured on the native emulator
/// running the US 1.01a, Japanese 1.01 and European BIOS with an audio CD (the CD player names its buttons in
/// it): 0 English, 1 German, 2 French, 3 Spanish, 4 Italian, 5 Japanese; 6 and 15 show English; the same value
/// in SMEM1 or in SMEM4's high nibble changes nothing (docs/decisions.md, #38).
//? On the console: not measured yet (the hardware link, #1-#3).
#define SMPC_SMEM_LANGUAGE_BYTE 3
/// @brief Bit mask (0x0F) isolating the language field in the low nibble of SMEM4.
#define SMPC_SMEM_LANGUAGE_MASK 0x0F

/// @brief The console language as the BIOS stores it in the low nibble of SMEM4.
typedef enum smpc_smem_language {
        /// @brief English (value 0).
        SMPC_SMEM_LANGUAGE_ENGLISH  = 0,
        /// @brief German (value 1).
        SMPC_SMEM_LANGUAGE_GERMAN   = 1,
        /// @brief French (value 2).
        SMPC_SMEM_LANGUAGE_FRENCH   = 2,
        /// @brief Spanish (value 3).
        SMPC_SMEM_LANGUAGE_SPANISH  = 3,
        /// @brief Italian (value 4).
        SMPC_SMEM_LANGUAGE_ITALIAN  = 4,
        /// @brief Japanese (value 5).
        SMPC_SMEM_LANGUAGE_JAPANESE = 5,
        /// @brief Sentinel holding the number of valid language values (6).
        SMPC_SMEM_LANGUAGE_COUNT
} smpc_smem_language_t;

/// SMEM as Janus's last INTBACK read it, or NULL before the first one (no input_init(), or no VBLANK-IN yet).
/// @return SMEM (SMEM1 to SMEM4) as Janus's last INTBACK read it, or NULL before the first one.
///
/// ### Example
/// @code{.c}
/// const uint8_t *smem = smpc_smem_get(); // NULL before Janus's first INTBACK
/// if (smem != NULL) {
/// 	uint8_t last = smem[SMPC_SMEM_SIZE - 1];
/// }
/// @endcode
extern const uint8_t *smpc_smem_get(void);

/// The console's language from SMEM's last read: SMEM4's low nibble, a value past Japanese being English as the
/// BIOS shows it. Before the first read, English: what the BIOS shows with SMEM at 0, a console with no battery.
/// @return The console language from SMEM4's low nibble; English before the first read or for an
/// unknown value.
///
/// ### Example
/// @code{.c}
/// if (smpc_smem_language_get() == SMPC_SMEM_LANGUAGE_JAPANESE) {
/// 	// the console is set to Japanese
/// }
/// @endcode
extern smpc_smem_language_t smpc_smem_language_get(void);

__END_DECLS

#endif /* !_JANUS_SMPC_SMEM_H_ */
