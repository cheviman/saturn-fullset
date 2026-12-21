/**
 *    Name:         port.h
 *    Description:  The two peripheral ports' pins, read and driven by the program itself: SH-2 direct mode (#932)
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A port's 7 pins are read by the SMPC, which gives them in an INTBACK (SMPC control mode, smpc/peripheral.h), or
 *    by the program through the port's own registers (SH-2 direct mode, ST-169-R1, 1.2, pp. 6 to 9). These functions
 *    are the second one, for a peripheral the SMPC doesn't know. Each writes its register in the call.
 *
 *    IOSEL and EXLE are write-only and one register for both ports, so Janus keeps their bits, the program's beside
 *    the ones the collection sets for a Virtua Gun; smpc_peripheral_init() puts them all at 0. A port in direct mode
 *    is left out of the INTBACK (0-byte mode, ST-169-R1 figure 3.8's note).
 */

#ifndef _JANUS_SMPC_PORT_H_
#define _JANUS_SMPC_PORT_H_

/// @file
/// @brief The peripheral ports' pins in SH-2 direct mode.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @brief A port's pins in PDR and DDR: bits 6 to 0 (ST-169-R1, p. 7).
#define SMPC_PORT_PINS 0x7F

/// @brief The port's pins (PDR1 or PDR2, ST-169-R1 p. 7), read in the call: a pin that is an output gives the value
/// set, an input the peripheral's.
/// @chip SMPC (PDR1, PDR2)
/// @param port 1 or 2.
/// @return The register as it reads.
///
/// ### Example
/// @code{.c}
/// smpc_port_direct_set(1, true);
/// uint8_t pins = smpc_port_data_get(1) & SMPC_PORT_PINS;
/// @endcode
extern uint8_t smpc_port_data_get(uint8_t port);

/// @brief The value of the port's output pins (PDR1 or PDR2).
/// @chip SMPC (PDR1, PDR2)
/// @param port 1 or 2.
/// @param data Bits 6 to 0, a pin each; bit 7 is not a pin and is written 0.
///
/// ### Example
/// @code{.c}
/// smpc_port_data_set(1, 0x40); // TH high, once smpc_port_direction_set() made it an output
/// @endcode
extern void smpc_port_data_set(uint8_t port, uint8_t data);

/// @brief Which of the port's pins the program drives (DDR1 or DDR2, ST-169-R1 p. 7).
/// @chip SMPC (DDR1, DDR2)
/// @param port 1 or 2.
/// @param outputs Bits 6 to 0, 1 for an output and 0 for an input. Pin 6 has to be an input with the port's latch on
/// (smpc_port_latch_set(), ST-169-R1 p. 9).
///
/// ### Example
/// @code{.c}
/// smpc_port_direction_set(1, 0x60); // TH and TR outputs, the others inputs
/// @endcode
extern void smpc_port_direction_set(uint8_t port, uint8_t outputs);

/// @brief Who reads the port (IOSEL, ST-169-R1 p. 8): the program (SH-2 direct mode) or the SMPC. The other port's
/// stays as it was.
/// @details With the collection running (smpc_peripheral_init()), a port goes from one to the other between two
/// INTBACKs: stop them first (smpc_peripheral_intback_enable()), as the SMPC may be reading it.
/// @chip SMPC (IOSEL)
/// @param port 1 or 2.
/// @param direct true for the program, false for the SMPC.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_intback_enable(false);
/// smpc_port_direct_set(2, true); // port 2 is the program's
/// @endcode
extern void smpc_port_direct_set(uint8_t port, bool direct);

/// @brief Whether the port's pin 6 latches VDP2's H and V counters and asks for the SCU's pad interrupt (EXLE,
/// ST-169-R1 p. 8): a light gun's. The other port's stays as it was.
/// @chip SMPC (EXLE)
/// @param port 1 or 2.
/// @param on true for the latch, false for a plain pin.
///
/// ### Example
/// @code{.c}
/// smpc_port_latch_set(1, true); // the gun on port 1 latches HCNT and VCNT
/// @endcode
extern void smpc_port_latch_set(uint8_t port, bool on);

__END_DECLS

#endif /* !_JANUS_SMPC_PORT_H_ */
