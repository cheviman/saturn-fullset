/**
 *    Name:         input.h
 *    Description:  Unified input layer for all Saturn controllers, built on the SMPC peripheral driver.
 *    Version:      0.4.0
 *    Created:      18-11-2026
 *    Modified:     31-12-2026 (0.4.0: a keyboard's key as a character, input_text_update, #1260);
 *                  29-12-2026 (0.3.0: held buttons that repeat, input_repeat_update, #1166);
 *                  23-12-2026 (0.2.2: when to call input_update, #998);
 *                  18-12-2026 (0.2.1: an example for every function, #44);
 *                  25-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_INPUT_H_
#define _JANUS_INPUT_H_

/// @file
/// @brief Unified input layer for all Saturn controllers, built on the SMPC peripheral driver.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>
#include <smpc/peripheral.h>

__BEGIN_DECLS

/**
 * Maximum number of devices that can be connected simultaneously (2 ports * 6 peripherals per port).
 */
#define INPUT_DEVICES_MAX (MAX_PORTS * MAX_PERIPHERALS)

/**
 * Type of the connected input device.
 *
 * - INPUT_KIND_PAD: SATURN standard pad (ID_DIGITAL).
 * - INPUT_KIND_MD_PAD: Mega Drive 3-button or 6-button pad (ID_MD3B, ID_MD6B).
 * - INPUT_KIND_ANALOG: Mission Stick (3 or 6 axis), 3D Control Pad (ID_MISSION_STICK, ID_ANALOG, ID_MISSION_STICK_6AXIS).
 * - INPUT_KIND_WHEEL: Arcade Racer (ID_RACING).
 * - INPUT_KIND_MOUSE: SATURN mouse or pointing device (ID_MOUSE, ID_POINTER).
 * - INPUT_KIND_KEYBOARD: SATURN keyboard (ID_KEYBOARD).
 * - INPUT_KIND_GUN: Stunner / Virtua Gun, read in SH-2 direct mode (smpc_peripheral_gun_get()).
 * - INPUT_KIND_UNKNOWN: Any other connected peripheral.
 */
typedef enum input_kind {
	/// @brief No device is connected or the kind has not been determined.
	INPUT_KIND_NONE,
	/// @brief SATURN standard pad (ID_DIGITAL).
	INPUT_KIND_PAD,
	/// @brief Mega Drive 3-button or 6-button pad (ID_MD3B, ID_MD6B).
	INPUT_KIND_MD_PAD,
	/// @brief Mission Stick (3 or 6 axis) or 3D Control Pad.
	INPUT_KIND_ANALOG,
	/// @brief Arcade Racer (ID_RACING).
	INPUT_KIND_WHEEL,
	/// @brief SATURN mouse or pointing device (ID_MOUSE, ID_POINTER).
	INPUT_KIND_MOUSE,
	/// @brief SATURN keyboard (ID_KEYBOARD).
	INPUT_KIND_KEYBOARD,
	/// @brief Stunner / Virtua Gun, read in SH-2 direct mode.
	INPUT_KIND_GUN,
	/// @brief Any other connected peripheral.
	INPUT_KIND_UNKNOWN
} input_kind_t;

/**
 * Button state bitmask. 1 = pressed.
 *
 * Bits 15-3 correspond to the SATURN pad's two button bytes (ST-169 table 3.10).
 * Bits 20-16 hold what the SATURN pad has no bit for: the Mega Drive 6-button pad's MODE, the
 * mouse's left, right and middle buttons (the mouse's Start is INPUT_START) and the Stunner's trigger
 * (its start is INPUT_START).
 */
typedef uint32_t input_buttons_t;

/** SATURN Pad: Right button (ST-169 table 3.10). */
#define INPUT_RIGHT 0x8000U
/** SATURN Pad: Left button (ST-169 table 3.10). */
#define INPUT_LEFT 0x4000U
/** SATURN Pad: Down button (ST-169 table 3.10). */
#define INPUT_DOWN 0x2000U
/** SATURN Pad: Up button (ST-169 table 3.10). */
#define INPUT_UP 0x1000U
/** SATURN Pad: Start button (ST-169 table 3.10). */
#define INPUT_START 0x0800U
/** SATURN Pad: A button (ST-169 table 3.10). */
#define INPUT_A 0x0400U
/** SATURN Pad: C button (ST-169 table 3.10). */
#define INPUT_C 0x0200U
/** SATURN Pad: B button (ST-169 table 3.10). */
#define INPUT_B 0x0100U
/** SATURN Pad: R trigger (ST-169 table 3.10). */
#define INPUT_R 0x0080U
/** SATURN Pad: X trigger (ST-169 table 3.10). */
#define INPUT_X 0x0040U
/** SATURN Pad: Y trigger (ST-169 table 3.10). */
#define INPUT_Y 0x0020U
/** SATURN Pad: Z trigger (ST-169 table 3.10). */
#define INPUT_Z 0x0010U
/** SATURN Pad: L trigger (ST-169 table 3.10). */
#define INPUT_L 0x0008U
/** Mega Drive 6-button Pad: MODE button. */
#define INPUT_MD_MODE 0x00010000U
/** Mouse: Left button. */
#define INPUT_MOUSE_LEFT 0x00020000U
/** Mouse: Right button. */
#define INPUT_MOUSE_RIGHT 0x00040000U
/** Mouse: Middle button. */
#define INPUT_MOUSE_MIDDLE 0x00080000U
/** Stunner: trigger. */
#define INPUT_TRIGGER 0x00100000U

/**
 * Analog axis identifiers.
 *
 * Values are unsigned 0-255 as reported by the device.
 * - X: 0 (left) to 255 (right).
 * - Y: 0 (top) to 255 (bottom).
 * - Z: 0 (bottom) to 255 (top) (ST-169 table 3.11).
 *
 * Axis usage per device:
 * - Mission Stick: X, Y, Z (and X2, Y2, Z2 in 6-axis mode).
 * - 3D Control Pad: X, Y, R, L.
 * - Arcade Racer: X (0 left, 127 center, 255 right).
 */
typedef enum input_axis {
	/// @brief Horizontal axis, 0 (left) to 255 (right).
	INPUT_AXIS_X,
	/// @brief Vertical axis, 0 (top) to 255 (bottom).
	INPUT_AXIS_Y,
	/// @brief Third axis, 0 (bottom) to 255 (top).
	INPUT_AXIS_Z,
	/// @brief The R axis, which the 3D Control Pad reports.
	INPUT_AXIS_R,
	/// @brief The L axis, which the 3D Control Pad reports.
	INPUT_AXIS_L,
	/// @brief Second horizontal axis, used by the Mission Stick in 6-axis mode.
	INPUT_AXIS_X2,
	/// @brief Second vertical axis, used by the Mission Stick in 6-axis mode.
	INPUT_AXIS_Y2,
	/// @brief Second depth axis, used by the Mission Stick in 6-axis mode.
	INPUT_AXIS_Z2,
	/// @brief Number of axis entries in the axis array.
	INPUT_AXIS_COUNT
} input_axis_t;

/** Keyboard: Caps Lock is active. */
#define INPUT_LOCK_CAPS 0x01
/** Keyboard: Num Lock is active. */
#define INPUT_LOCK_NUM 0x02
/** Keyboard: Scroll Lock is active. */
#define INPUT_LOCK_SCROLL 0x04

/**
 * Represents a single connected input device.
 */
typedef struct input_device {
	/** Type of the device. */
	input_kind_t kind;
	/** SATURN peripheral ID reported by SMPC. */
	uint8_t id;
	/** Port number (1 or 2). */
	uint8_t port;
	/** Connector index (0 for direct, 1-6 for multitap). */
	uint8_t connector;
	/** Buttons held down in the last collection. */
	input_buttons_t held;
	/** Buttons pressed in the last collection (down now, up before). */
	input_buttons_t pressed;
	/** Buttons released in the last collection (up now, down before). */
	input_buttons_t released;
	/** Analog axis values (0-255). */
	uint8_t axis[INPUT_AXIS_COUNT];
	/** Mouse X movement since the last report, from the sign bit and the magnitude (ST-169 table 3.16).
	 *  //? Which way is positive on the screen is not stated. */
	int16_t mouse_x;
	/** Mouse Y movement since the last report, as mouse_x. */
	int16_t mouse_y;
	/** True if mouse X movement exceeded 255. */
	bool mouse_x_over;
	/** True if mouse Y movement exceeded 255. */
	bool mouse_y_over;
	/** Keyboard key number (KEY_* macros). */
	uint8_t key;
	/** True if key was pressed (make). */
	bool key_make;
	/** True if key was released (break). */
	bool key_break;
	/** Keyboard lock states (INPUT_LOCK_*). */
	uint8_t locks;
	/** Stunner: true when it saw the beam in the frame before this collection. */
	bool gun_latched;
	/** Stunner: VDP2's H counter latched at its last shot, 10 bits (in normal resolution the dot is
	 *  gun_h >> 1). The aim and the counters differ by the television: each game calibrates (bulletin). */
	uint16_t gun_h;
	/** Stunner: VDP2's V counter latched at its last shot, 10 bits. */
	uint16_t gun_v;
} input_device_t;

/**
 * The repeat of held buttons: a button acts when it is pressed, again after delay fields held, and then every period
 * fields. The program sets delay and period and zeroes the rest.
 */
typedef struct input_repeat {
	/** Fields from a press to the first repeat. */
	uint16_t delay;
	/** Fields between repeats after it; 0 is every call. */
	uint16_t period;
	/** Private: the buttons held at the last call, and the fields left to the next repeat. */
	input_buttons_t _held;
	uint16_t _wait;
} input_repeat_t;

/**
 * Takes the buttons held now and returns the ones that act: those pressed since the last call, and, when the repeat's
 * time has come, all that are held. A new press starts the wait again. It asks the pads for nothing, so it takes the
 * held bits of an input_device_t or of the program's own; the program masks out what mustn't repeat.
 *
 * @param repeat The repeat's state.
 * @param held The buttons held now, input_device_t's held.
 * @param fields The fields since the last call, 1 in a loop of one field.
 *
 * @return The buttons that act in this call.
 *
 * ### Example
 * @code{.c}
 * static input_repeat_t repeat = { .delay = 15, .period = 3 };
 * extern const input_device_t *pad; // from input_get()
 * const input_buttons_t act = input_repeat_update(&repeat, pad->held, 1);
 * if ((act & INPUT_DOWN) != 0) {
 * 	// a step down
 * }
 * @endcode
 */
static inline input_buttons_t
input_repeat_update(input_repeat_t *repeat, input_buttons_t held, uint32_t fields)
{
	const input_buttons_t pressed = held & ~repeat->_held;

	repeat->_held = held;

	if (pressed != 0) {
		repeat->_wait = repeat->delay;

		return pressed;
	}

	if (held == 0) {
		return 0;
	}

	if (repeat->_wait > fields) {
		repeat->_wait -= fields;

		return 0;
	}

	repeat->_wait = repeat->period;

	return held;
}

/**
 * What input_text_update keeps of one keyboard between its reports. It is the program's: zero it.
 */
typedef struct input_text {
	/** Private: the Shift keys down, left and right. */
	uint8_t _shift;
} input_text_t;

/**
 * Takes a keyboard's report and returns the character it types, following both Shift keys and Caps Lock.
 *
 * A character comes with the report that says its key went down (key_make): one for each make the keyboard sends.
 * Call it once for each collection, that is when input_update() returned true: after a false the device still holds
 * the last report's key and make, which would type it again, and a collection that isn't looked at can hide a Shift
 * going down or up. A program whose frame lasts several fields reads in smpc_peripheral_intback_t's complete handler;
 * the call can be made there, as it touches only its state.
 *
 * Enter (both), Backspace, Tab and Escape are ASCII's 0x0D, 0x08, 0x09 and 0x1B. The keypad's digits and point type with
 * Num Lock on, its operators always. Every other key, Delete included, gives 0: read key for those. Ctrl and Alt
 * don't change the character. Caps Lock is the one the keyboard reports (locks): it turns the letters to capitals and
 * Shift turns them back, the PC's convention (the manual only says the keyboard reports the lock).
 *
 * The keyboard is also a pad: Z, X, C, A, S, D, Q, E, Escape and the arrows set held bits (ST-169 table 3.20), so
 * where the player writes, don't act on a keyboard's held and pressed.
 *
 * The layout is the American one. Which key has which number is peripheral.h's KEY_* values; the characters on each
 * are those of the USB HID Usage Tables 1.5, chapter 10, Keyboard/Keypad Page.
 * //? No Sega manual read gives the key numbers or what is printed on the keys (ST-169 table 3.20 gives the report
 * only), and the Japanese keyboard's characters are not known here: not one is guessed, so there is no Japanese layout.
 * //? Whether a held key makes again by itself, or its make stays set from report to report, isn't measured on the
 * console.
 *
 * @param text The keyboard's state.
 * @param device The keyboard, or NULL when it is gone. NULL or any other kind of device forgets the Shift keys.
 *
 * @return The character, or 0 when this report types none.
 *
 * ### Example
 * @code{.c}
 * static input_text_t text;
 * if (input_update()) {
 * 	const char character = input_text_update(&text, input_find(1, 0));
 * 	if (character >= ' ') {
 * 		// add it to the name; '\b' takes one out, '\r' ends
 * 	}
 * }
 * @endcode
 */
char input_text_update(input_text_t *text, const input_device_t *device);

/**
 * Initializes the input layer.
 *
 * Calls smpc_peripheral_init() and clears the internal device list.
 *
 * ### Example
 * @code{.c}
 * input_init();
 * @endcode
 */
void input_init(void);

/**
 * Updates the input state.
 *
 * Must be called once per frame, at any point of it with smpc_peripheral_steady_set(true): it then gives
 * the collection that was whole at the last VBLANK-IN, so a press has the same delay whatever the frame did before the
 * call. That is the way for a loop that reads after vdp1_sync_wait().
 *
 * Without it the call gives the newest collection, and one comes in soon after each VBLANK-OUT. A read that is
 * sometimes before it and sometimes after sees the same press in one frame or in the next (#998), so the call goes
 * where it is always on the same side: right after vdp2_sync_wait() when that is the only wait (VBLANK-IN), or well
 * into the display, which has the pads a field sooner.
 *
 * A frame that takes several fields gets the last of their collections either way. The Stunner is read
 * at VBLANK-IN itself, so its state is the same with both.
 *
 * @return true if a new collection arrived and the device list was rebuilt.
 * @return false if no new collection arrived (pressed/released edges are cleared).
 *
 * ### Example
 * @code{.c}
 * // after input_init(): smpc_peripheral_steady_set(true);
 * // once a frame
 * if (input_update()) {
 * 	uint8_t count = input_count();
 * }
 * @endcode
 */
bool input_update(void);

/**
 * Returns the number of currently connected input devices.
 *
 * @return Number of connected devices.
 *
 * ### Example
 * @code{.c}
 * for (uint8_t i = 0; i < input_count(); i++) {
 * 	const input_device_t *device = input_get(i);
 * }
 * @endcode
 */
uint8_t input_count(void);

/**
 * Gets a device by its index in the internal list.
 *
 * @param index Index of the device (0 to input_count()-1).
 * @return Pointer to the device, or NULL if index is out of range.
 *
 * ### Example
 * @code{.c}
 * const input_device_t *pad = (input_count() > 0) ? input_get(0) : NULL;
 * if ((pad != NULL) && (pad->kind == INPUT_KIND_PAD) && ((pad->held & INPUT_A) != 0)) {
 * 	// A is held
 * }
 * @endcode
 */
const input_device_t *input_get(uint8_t index);

/**
 * Finds a device by its port and connector.
 *
 * @param port Port number (1 or 2).
 * @param connector Connector index (0 for direct, 1-6 for multitap).
 * @return Pointer to the device, or NULL if not found.
 *
 * ### Example
 * @code{.c}
 * const input_device_t *pad = input_find(1, 0);
 * if ((pad != NULL) && ((pad->pressed & INPUT_START) != 0)) {
 * 	// START was pressed this frame
 * }
 * @endcode
 */
const input_device_t *input_find(uint8_t port, uint8_t connector);

__END_DECLS

#endif /* !_JANUS_INPUT_H_ */
