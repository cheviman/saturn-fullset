/**
 *    Name:         wheel_force.h
 *    Description:  Force feedback for a wheel on our adapter: a spring, a constant force and a shake, sent through the
 *                  controller port in SH-2 direct mode (#1071)
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The protocol is docs/wheel-force.md. The adapter is an Arcade Racer to the SMPC, so the wheel is read as any other
 *    (smpc_peripheral_racing_port(), input_get()); these functions only add the forces. On any other device, and on a
 *    port with nothing on it, they do nothing: only a port whose last INTBACK says ID_RACING directly on it is asked
 *    whether it has force, and no other ever has a line driven by them.
 *
 *    The program says the force it wants once, not every frame. The messages go out by themselves, one a field at most
 *    on each port, from the SMPC's interrupt once the field's INTBACK is over, and only while the program keeps reading
 *    its peripherals (smpc_peripheral_process(), input_update()): one that hangs leaves the wheel loose within 0.6 s.
 *    So smpc_peripheral_init() has to have run, with its INTBACK on, and the FRT on an internal clock, as Janus leaves it.
 *
 *    //? No adapter exists yet: this is checked against a model written from the document (sdk/tests/wheel_force).
 */

#ifndef _JANUS_SMPC_WHEEL_FORCE_H_
#define _JANUS_SMPC_WHEEL_FORCE_H_

/// @file
/// @brief Force feedback for a wheel on our adapter.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @brief The strongest force: the adapter's own limit (docs/wheel-force.md, section 7).
#define SMPC_WHEEL_FORCE_MAX 255

/// @brief The way a constant force turns the wheel.
typedef enum smpc_wheel_force_dir {
	/// @brief To the left, towards WHEEL_LEFT.
	SMPC_WHEEL_FORCE_LEFT = 0,
	/// @brief To the right, towards WHEEL_RIGHT.
	SMPC_WHEEL_FORCE_RIGHT = 1
} smpc_wheel_force_dir_t;

/// @brief Whether the port has a wheel that makes force.
/// @details The answer comes from the adapter, a field or two after the first INTBACK that shows the wheel, so it is
/// false until then. The first call of any of these functions starts the asking.
/// @chip SMPC (PDR1, PDR2)
/// @param port 1 or 2.
/// @return true while an adapter with a motor answers on the port.
///
/// ### Example
/// @code{.c}
/// if (smpc_wheel_force_available(1)) {
/// 	// show the force's strength in the options
/// }
/// @endcode
extern bool smpc_wheel_force_available(uint8_t port);

/// @brief A force towards a position, for as long as nothing changes it.
/// @details It grows with the distance and is whole from 64 steps of the wheel's byte on.
/// @param port 1 or 2.
/// @param centre The position, as the wheel's byte has it: WHEEL_CENTER for the middle.
/// @param strength 0 (none) to SMPC_WHEEL_FORCE_MAX.
///
/// ### Example
/// @code{.c}
/// smpc_wheel_force_spring(1, WHEEL_CENTER, 120); // the steering comes back to the middle
/// @endcode
extern void smpc_wheel_force_spring(uint8_t port, uint8_t centre, uint8_t strength);

/// @brief A force of one size to one side, for as long as nothing changes it.
/// @param port 1 or 2.
/// @param dir The way it turns the wheel.
/// @param strength 0 (none) to SMPC_WHEEL_FORCE_MAX.
///
/// ### Example
/// @code{.c}
/// smpc_wheel_force_constant(1, SMPC_WHEEL_FORCE_LEFT, 60); // the car slides to the left
/// @endcode
extern void smpc_wheel_force_constant(uint8_t port, smpc_wheel_force_dir_t dir, uint8_t strength);

/// @brief A shake added to the other forces, which ends by itself.
/// @details One that is still going is replaced.
/// @param port 1 or 2.
/// @param strength 0 (ends the one there is) to SMPC_WHEEL_FORCE_MAX.
/// @param hz Its frequency, 1 to 255.
/// @param length Its length in hundredths of a second, 1 to 255.
///
/// ### Example
/// @code{.c}
/// smpc_wheel_force_shake(1, 200, 20, 30); // a crash: 20 Hz for 0.3 s
/// @endcode
extern void smpc_wheel_force_shake(uint8_t port, uint8_t strength, uint8_t hz, uint8_t length);

/// @brief Ends the three forces.
/// @param port 1 or 2.
///
/// ### Example
/// @code{.c}
/// smpc_wheel_force_stop(1); // the race is over
/// @endcode
extern void smpc_wheel_force_stop(uint8_t port);

__END_DECLS

#endif /* !_JANUS_SMPC_WHEEL_FORCE_H_ */
