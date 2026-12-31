/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_SMPC_PERIPHERAL_H_
#define _JANUS_SMPC_PERIPHERAL_H_

/// @file
/// @brief SMPC peripheral data: port and multitap structures, peripheral IDs, keyboard key codes.

#include <sys/queue.h>
#include <sys/cdefs.h>

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

__BEGIN_DECLS

/// @brief The number of controller ports the SMPC polls (2).
#define MAX_PORTS       2
/// @brief Maximum number of peripherals on a single multitap port (6).
#define MAX_PERIPHERALS 6 /* Max number of peripherals connected to a single port */
/// @brief Maximum data bytes a single peripheral can report (255).
#define MAX_PERIPHERAL_DATA_SIZE 255

/// @brief Keyboard scan code for the '0' key (0x45).
#define KEY_0                   0x45
/// @brief Keyboard scan code for the '1' key (0x16).
#define KEY_1                   0x16
/// @brief Keyboard scan code for the '2' key (0x1E).
#define KEY_2                   0x1E
/// @brief Keyboard scan code for the '3' key (0x26).
#define KEY_3                   0x26
/// @brief Keyboard scan code for the '4' key (0x25).
#define KEY_4                   0x25
/// @brief Keyboard scan code for the '5' key (0x2E).
#define KEY_5                   0x2E
/// @brief Keyboard scan code for the '6' key (0x36).
#define KEY_6                   0x36
/// @brief Keyboard scan code for the '7' key (0x3D).
#define KEY_7                   0x3D
/// @brief Keyboard scan code for the '8' key (0x3E).
#define KEY_8                   0x3E
/// @brief Keyboard scan code for the '9' key (0x46).
#define KEY_9                   0x46
/// @brief Keyboard scan code for the 'A' key (0x1C).
#define KEY_A                   0x1C
/// @brief Keyboard scan code for the 'B' key (0x32).
#define KEY_B                   0x32
/// @brief Keyboard scan code for the backslash key (0x5D).
#define KEY_BACKSLASH           0x5D
/// @brief Keyboard scan code for the backspace key (0x66).
#define KEY_BACKSPACE           0x66
/// @brief Keyboard scan code for the 'C' key (0x21).
#define KEY_C                   0x21
/// @brief Keyboard scan code for the Caps Lock key (0x58).
#define KEY_CAPS_LOCK           0x58
/// @brief Keyboard scan code for the colon key (0x4C).
#define KEY_COLON               0x4C
/// @brief Keyboard scan code for the comma key (0x41).
#define KEY_COMMA               0x41
/// @brief Keyboard scan code for the 'D' key (0x23).
#define KEY_D                   0x23
/// @brief Keyboard scan code for the Delete key (0x85).
#define KEY_DELETE              0x85
/// @brief Keyboard scan code for the Down Arrow key (0x8A).
#define KEY_DOWN_ARROW          0x8A
/// @brief Keyboard scan code for the 'E' key (0x24).
#define KEY_E                   0x24
/// @brief Keyboard scan code for the End key (0x88).
#define KEY_END                 0x88
/// @brief Keyboard scan code for the Enter key (0x5A).
#define KEY_ENTER               0x5A
/// @brief Keyboard scan code for the equal-sign key (0x55).
#define KEY_EQUAL               0x55
/// @brief Keyboard scan code for the Escape key (0x76).
#define KEY_ESCAPE              0x76
/// @brief Keyboard scan code for the F key, 0x2B.
#define KEY_F                   0x2B
/// @brief Keyboard scan code for the F1 key, 0x05.
#define KEY_F1                  0x05
/// @brief Keyboard scan code for the F10 key, 0x09.
#define KEY_F10                 0x09
/// @brief Keyboard scan code for the F11 key, 0x78.
#define KEY_F11                 0x78
/// @brief Keyboard scan code for the F12 key, 0x07.
#define KEY_F12                 0x07
/// @brief Keyboard scan code for the F2 key, 0x06.
#define KEY_F2                  0x06
/// @brief Keyboard scan code for the F3 key, 0x04.
#define KEY_F3                  0x04
/// @brief Keyboard scan code for the F4 key, 0x0C.
#define KEY_F4                  0x0C
/// @brief Keyboard scan code for the F5 key, 0x03.
#define KEY_F5                  0x03
/// @brief Keyboard scan code for the F6 key, 0x0B.
#define KEY_F6                  0x0B
/// @brief Keyboard scan code for the F7 key, 0x83.
#define KEY_F7                  0x83
/// @brief Keyboard scan code for the F8 key, 0x0A.
#define KEY_F8                  0x0A
/// @brief Keyboard scan code for the F9 key, 0x01.
#define KEY_F9                  0x01
/// @brief Keyboard scan code for the forward slash key, 0x4A.
#define KEY_FORWARD_SLASH       0x4A
/// @brief Keyboard scan code for the G key, 0x34.
#define KEY_G                   0x34
/// @brief Keyboard scan code for the H key, 0x33.
#define KEY_H                   0x33
/// @brief Keyboard scan code for the Home key, 0x87.
#define KEY_HOME                0x87
/// @brief Keyboard scan code for the I key, 0x43.
#define KEY_I                   0x43
/// @brief Keyboard scan code for the Insert key, 0x81.
#define KEY_INSERT              0x81
/// @brief Keyboard scan code for the J key, 0x3B.
#define KEY_J                   0x3B
/// @brief Keyboard scan code for the K key, 0x42.
#define KEY_K                   0x42
/// @brief Keyboard scan code for the keypad asterisk key, 0x7C.
#define KEY_KP_ASTERISK         0x7C
/// @brief Keyboard scan code for the keypad center key, 0x73.
#define KEY_KP_CENTER           0x73
/// @brief Keyboard scan code for the keypad delete key, 0x71.
#define KEY_KP_DELETE           0x71
/// @brief Keyboard scan code for the keypad down arrow key, 0x72.
#define KEY_KP_DOWN_ARROW       0x72
/// @brief Keyboard scan code for the keypad End key, 0x69.
#define KEY_KP_END              0x69
/// @brief Keyboard scan code for the keypad Enter key, 0x19.
#define KEY_KP_ENTER            0x19
/// @brief Keyboard scan code for the keypad forward slash key, 0x80.
#define KEY_KP_FORWARD_SLASH    0x80
/// @brief Keyboard scan code for the keypad Home key, 0x6C.
#define KEY_KP_HOME             0x6C
/// @brief Keyboard scan code for the keypad Insert key, 0x70.
#define KEY_KP_INSERT           0x70
/// @brief Keycode 0x6B for the numeric keypad left arrow.
#define KEY_KP_LEFT_ARROW       0x6B
/// @brief Keycode 0x7B for the numeric keypad minus sign.
#define KEY_KP_MINUS            0x7B
/// @brief Keycode 0x7D for the numeric keypad Page Up.
#define KEY_KP_PAGE_UP          0x7D
/// @brief Keycode 0x7A for the numeric keypad Page Down.
#define KEY_KP_PAGE_DOWN        0x7A
/// @brief Keycode 0x79 for the numeric keypad plus sign.
#define KEY_KP_PLUS             0x79
/// @brief Keycode 0x74 for the numeric keypad right arrow.
#define KEY_KP_RIGHT_ARROW      0x74
/// @brief Keycode 0x75 for the numeric keypad up arrow.
#define KEY_KP_UP_ARROW         0x75
/// @brief Keycode 0x4B for the L key.
#define KEY_L                   0x4B
/// @brief Keycode 0x11 for the left Alt key.
#define KEY_LEFT_ALT            0x11
/// @brief Keycode 0x86 for the left arrow key.
#define KEY_LEFT_ARROW          0x86
/// @brief Keycode 0x54 for the left bracket key.
#define KEY_LEFT_BRACKET        0x54
/// @brief Keycode 0x14 for the left Ctrl key.
#define KEY_LEFT_CTRL           0x14
/// @brief Keycode 0x1F for the left Meta (Windows/Command) key.
#define KEY_LEFT_META           0x1F
/// @brief Keycode 0x12 for the left Shift key.
#define KEY_LEFT_SHIFT          0x12
/// @brief Keycode 0x3A for the M key.
#define KEY_M                   0x3A
/// @brief Keycode 0x2F for the Menu (application context) key.
#define KEY_MENU                0x2F
/// @brief Keycode 0x4E for the minus/hyphen key.
#define KEY_MINUS               0x4E
/// @brief Keycode 0x31 for the N key.
#define KEY_N                   0x31
/// @brief Keycode 0x77 for the Num Lock key.
#define KEY_NUM_LOCK            0x77
/// @brief Keycode 0x44 for the O key.
#define KEY_O                   0x44
/// @brief Keycode 0x4D for the P key.
#define KEY_P                   0x4D
/// @brief Keycode 0x8C for the Page Down key.
#define KEY_PAGE_DOWN           0x8C
/// @brief Keycode 0x8B for the Page Up key.
#define KEY_PAGE_UP             0x8B
/// @brief Keycode 0x82 for the Pause/Break key.
#define KEY_PAUSE               0x82
/// @brief Keycode 0x49 for the period/full-stop key.
#define KEY_PERIOD              0x49
/// @brief Keycode 0x84 for the Print Screen key.
#define KEY_PRINT_SCREEN        0x84
/// @brief Keycode 0x15 for the Q key.
#define KEY_Q                   0x15
/// @brief Keycode 0x52 for the quote/apostrophe key.
#define KEY_QUOTE               0x52
/// @brief Keycode 0x2D for the R key.
#define KEY_R                   0x2D
/// @brief Keycode 0x17 for the right Alt key.
#define KEY_RIGHT_ALT           0x17
/// @brief The scancode 0x8D for the right arrow key on the SATURN keyboard.
#define KEY_RIGHT_ARROW         0x8D
/// @brief The scancode 0x5B for the right bracket key on the SATURN keyboard.
#define KEY_RIGHT_BRACKET       0x5B
/// @brief The scancode 0x18 for the right Ctrl key on the SATURN keyboard.
#define KEY_RIGHT_CTRL          0x18
/// @brief The scancode 0x27 for the right Meta key on the SATURN keyboard.
#define KEY_RIGHT_META          0x27
/// @brief The scancode 0x59 for the right Shift key on the SATURN keyboard.
#define KEY_RIGHT_SHIFT         0x59
/// @brief The scancode 0x1B for the S key on the SATURN keyboard.
#define KEY_S                   0x1B
/// @brief The scancode 0x7E for the Scroll Lock key on the SATURN keyboard.
#define KEY_SCROLL_LOCK         0x7E
/// @brief The scancode 0x29 for the Space key on the SATURN keyboard.
#define KEY_SPACE               0x29
/// @brief The scancode 0x2C for the T key on the SATURN keyboard.
#define KEY_T                   0x2C
/// @brief The scancode 0x0D for the Tab key on the SATURN keyboard.
#define KEY_TAB                 0x0D
/// @brief The scancode 0x0E for the Tilde key on the SATURN keyboard.
#define KEY_TILDE               0x0E
/// @brief The scancode 0x3C for the U key on the SATURN keyboard.
#define KEY_U                   0x3C
/// @brief The scancode 0x89 for the up arrow key on the SATURN keyboard.
#define KEY_UP_ARROW            0x89
/// @brief The scancode 0x2A for the V key on the SATURN keyboard.
#define KEY_V                   0x2A
/// @brief The scancode 0x1D for the W key on the SATURN keyboard.
#define KEY_W                   0x1D
/// @brief The scancode 0x22 for the X key on the SATURN keyboard.
#define KEY_X                   0x22
/// @brief The scancode 0x35 for the Y key on the SATURN keyboard.
#define KEY_Y                   0x35
/// @brief The scancode 0x1A for the Z key on the SATURN keyboard.
#define KEY_Z                   0x1A

// The Arcade Racer's wheel byte: left 0, right 255, centre 127 (Sega's Arcade Racer bulletin, data
// format). libyaul had the centre at 0x80 (#36).
/// @brief The Arcade Racer wheel byte value for full left (0x00).
#define WHEEL_LEFT      0x00
/// @brief The Arcade Racer wheel byte value for centre (0x7F).
#define WHEEL_CENTER    0x7F
/// @brief The Arcade Racer wheel byte value for full right (0xFF).
#define WHEEL_RIGHT     0xFF

// SATURN peripheral IDs as the SMPC reports them in SMPC control mode: the high nibble is the
// peripheral type, the low nibble the data size in bytes (ST-169-R1, the SMPC User's Manual, figure
// 3.15). The sources were read for #36; Sega's text never enters the repository, only these values.
/// @brief The SMPC peripheral ID 0x02 for the SATURN standard pad.
#define ID_DIGITAL              0x02 /* SATURN standard pad (ST-169 table 3.18) */
/// @brief The SMPC peripheral ID 0x13 for the Arcade Racer.
#define ID_RACING               0x13 /* Arcade Racer (Arcade Racer bulletin) */
/// @brief The SMPC peripheral ID 0x15 for the Mission Stick in three-axis mode.
#define ID_MISSION_STICK        0x15 /* Mission Stick, three-axis mode (ST-169 table 3.19) */
/// @brief The SMPC peripheral ID 0x16 for the 3D Control Pad.
#define ID_ANALOG               0x16 /* 3D Control Pad */
/// @brief The SMPC peripheral ID 0x19 for the Mission Stick in six-axis mode.
#define ID_MISSION_STICK_6AXIS  0x19 /* Mission Stick, six-axis mode (Mission Stick bulletin) */
/// @brief The SMPC peripheral ID 0x23 for the SATURN pointing device standard format.
#define ID_POINTER              0x23 /* SATURN pointing device standard format (ST-169 table 3.12) */
/// @brief The SMPC peripheral ID 0x34 for the SATURN keyboard.
#define ID_KEYBOARD             0x34 /* SATURN keyboard (ST-169 table 3.20) */
/// @brief The SMPC peripheral ID 0xE1 for the Mega Drive 3-button pad.
#define ID_MD3B                 0xE1 /* Mega Drive 3-button pad (ST-169 table 3.14) */
/// @brief The SMPC peripheral ID 0xE2 for the Mega Drive 6-button pad.
#define ID_MD6B                 0xE2 /* Mega Drive 6-button pad (ST-169 table 3.15) */
/// @brief SATURN mouse in SMPC control mode (ST-169 table 3.16).
#define ID_MOUSE                0xE3 /* SATURN mouse in SMPC control mode (ST-169 table 3.16) */
/// @brief A multitap connector with nothing on it (ST-169 figure 3.19).
#define ID_UNCONNECTED          0xFF /* A multitap connector with nothing on it (ST-169 figure 3.19) */
// ID_ANALOG: the 3D Control Pad is in neither ST-169 nor Sattechs; its format is the console's (#683, a US Model 2
// with a 3D pad in analog mode, 16-12-2026 and 21-12-2026): ID 16H and six bytes, two of buttons, X, Y, the right
// trigger, the left trigger. The stick rests at 80H 80H, left and up are 00H and down FEH; the triggers rest at 00H
// and give FFH at their whole throw, where they also clear the R and L bits of the second byte (7FH, F7H).
// libyaul's ID_MDMOUSE was 0xE3, which the manual gives to the SATURN mouse, and its ID_GUN (0xFA) is in
// no manual: the Stunner has no INTBACK data, see PORT_STATUS_STUNNER.

/// @brief The value 0x00; not used anywhere in the SDK's sources.
#define TYPE_DIGITAL    0x00
/// @brief The value 0x01; not used anywhere in the SDK's sources.
#define TYPE_ANALOG     0x01
/// @brief The value 0x02; not used anywhere in the SDK's sources.
#define TYPE_POINTER    0x02
/// @brief The value 0x03; not used anywhere in the SDK's sources.
#define TYPE_KEYBOARD   0x03
/// @brief The value 0x0E; not used anywhere in the SDK's sources.
#define TYPE_MD         0x0E
/// @brief The value 0x0F; used to detect an unrecognized peripheral type.
#define TYPE_UNKNOWN    0x0F

// The port status byte that opens each port's data: the multitap ID in the high nibble, the number of
// connectors in the low one (ST-169 figure 3.14, tables 3.5 to 3.7).
/// @brief Extracts the multitap ID from the high nibble of a port status byte.
/// @param status The port status byte.
#define PORT_STATUS_MULTITAP_ID(status)         (((status) >> 4) & 0x0F)
/// @brief Extracts the number of connectors from the low nibble of a port status byte.
/// @param status The port status byte.
#define PORT_STATUS_CONNECTORS(status)          ((status) & 0x0F)
/// @brief Port status byte 0xF0: nothing connected.
#define PORT_STATUS_NOTHING                     0xF0 /* Nothing connected */
/// @brief Port status byte 0xF1: one peripheral, directly connected.
#define PORT_STATUS_DIRECT                      0xF1 /* One peripheral, directly */
/// @brief Multitap ID 0x0: four connectors.
#define MULTITAP_ID_SEGA_TAP                    0x0  /* Four connectors */
/// @brief Multitap ID 0x1: six connectors, 15-byte port mode (ST-169 table 3.9).
#define MULTITAP_ID_6P                          0x1  /* Six connectors, 15-byte port mode (ST-169 table 3.9) */
/// @brief Multitap ID 0xF: direct connection, or nothing connected.
#define MULTITAP_ID_NONE                        0xF  /* Direct, or nothing */
// A device the SMPC does not recognize puts its Mega Drive peripheral ID where the multitap ID goes,
// with no connectors. The Stunner (Virtua Gun) is one: it is read in SH-2 direct mode (Stunner bulletin).
/// @brief Port status byte 0xA0: a device the SMPC does not recognize (Stunner).
#define PORT_STATUS_STUNNER                     0xA0

/// @brief Tail queue head type smpc_peripherals_t, a queue of smpc_peripheral entries.
///
/// ### Example
/// @code{.c}
/// smpc_peripherals_t list;
/// @endcode
typedef TAILQ_HEAD(smpc_peripherals, smpc_peripheral) smpc_peripherals_t;

/// @brief Keyboard peripheral state: connection, port, type, size, and button data.
typedef struct smpc_peripheral_keyboard {
        /// @brief Whether a keyboard is connected on this port.
        bool connected;
        /* If no children, port is 1 or 2. Otherwise, port is under
         * multi-terminal */
        /// @brief Port number (1 or 2, or under a multitap).
        uint8_t port;
        /// @brief Peripheral type identifier.
        uint8_t type;
        /// @brief Data size in bytes.
        uint8_t size;

        union {
                /// @brief Raw keyboard data bytes (4 bytes).
                uint8_t raw[4];  
                /// @brief Keyboard button and status fields packed into the raw data.
                struct {
                        /// @brief Right cursor key state.
                        unsigned int right:1; /* Right cursor */
                        /// @brief Left cursor key state.
                        unsigned int left:1;  /* Left cursor */
                        /// @brief Down cursor key state.
                        unsigned int down:1;  /* Down cursor */
                        /// @brief Up cursor key state.
                        unsigned int up:1;    /* Up cursor */
                        /// @brief Pad Start, the keyboard's Escape key.
                        unsigned int start:1; /* Escape */
                        /// @brief Pad A, the keyboard's Z key.
                        unsigned int a_trg:1; /* Z */
                        /// @brief Pad C, the keyboard's C key.
                        unsigned int c_trg:1; /* C */
                        /// @brief Pad B, the keyboard's X key.
                        unsigned int b_trg:1; /* X */

                        /// @brief Pad R, the keyboard's Q key (ST-169-R1 table 3.20, p.84).
                        unsigned int r_trg:1; /* Q */
                        /// @brief Pad X, the keyboard's A key.
                        unsigned int x_trg:1; /* A */
                        /// @brief Pad Y, the keyboard's S key.
                        unsigned int y_trg:1; /* S */
                        /// @brief Pad Z, the keyboard's D key.
                        unsigned int z_trg:1; /* D */
                        /// @brief Pad L, the keyboard's E key (ST-169-R1 table 3.20, p.84).
                        unsigned int l_trg:1; /* E */
                        /// @brief Always 0.
                        unsigned int kbt_2:1; /* Always 0 */
                        /// @brief Always 0.
                        unsigned int kbt_1:1; /* Always 0 */
                        /// @brief Always 0.
                        unsigned int kbt_0:1; /* Always 0 */

                        /// @brief Always 0.
                        unsigned int rsrv_0:1; /* Always 0 */
                        /// @brief Caps Lock state.
                        unsigned int caps_lock:1;
                        /// @brief Num Lock state.
                        unsigned int num_lock:1;
                        /// @brief Scroll Lock state.
                        unsigned int scr_lock:1;
                        /// @brief Make flag.
                        unsigned int mak_flag:1;
                        /// @brief Always 1.
                        unsigned int rsrv_1:1; /* Always 1 */
                        /// @brief Always 1.
                        unsigned int rsrv_2:1; /* Always 1 */
                        /// @brief Break flag.
                        unsigned int brk_flag:1;

                        /// @brief Last scancode, one of the KEY_* values.
                        uint8_t keycode;
                } __packed button; ///< Keyboard button and status byte, overlaid on raw[0].
        };
} __may_alias smpc_peripheral_keyboard_t;

/// @brief State of a SATURN mouse, filled by smpc_peripheral_mouse_get.
typedef struct smpc_peripheral_mouse {
        /// @brief Whether a mouse is connected to the port.
        bool connected;
        /* If no children, port is 1 or 2. Otherwise, port is under multi-terminal */
        /// @brief Port number: 1 or 2 when direct, under a multitap otherwise.
        uint8_t port;
        /// @brief Peripheral type byte from the INTBACK.
        uint8_t type;
        /// @brief Data size in bytes from the INTBACK.
        uint8_t size;

        union {
                /// @brief Raw INTBACK data, 3 bytes.
                uint8_t raw[3];  
                /// @brief Mouse button and status byte, overlaid on raw[0].
                struct {
                        /// @brief Y-axis overflow.
                        unsigned int y_ovr:1;
                        /// @brief X-axis overflow.
                        unsigned int x_ovr:1;
                        /// @brief Y-axis sign: 1 when negative.
                        unsigned int y_sgn:1;
                        /// @brief Sign of the X movement: 1 when negative.
                        unsigned int x_sgn:1;
                        /// @brief Start button state, 1 when pressed.
                        unsigned int start:1;
                        /// @brief Middle mouse button state, 1 when pressed.
                        unsigned int m_btn:1;
                        /// @brief Right mouse button state, 1 when pressed.
                        unsigned int r_btn:1;
                        /// @brief Left mouse button state, 1 when pressed.
                        unsigned int l_btn:1;

                        /// @brief X movement amount.
                        uint8_t x;
                        /// @brief Y movement amount.
                        uint8_t y;
                } __packed button; ///< Button and movement fields, aliasing the raw bytes.
        };
} __may_alias smpc_peripheral_mouse_t;

/// @brief Analog peripheral state: buttons, two axes, two triggers, and previous frame.
typedef struct smpc_peripheral_analog {
        /// @brief True when a peripheral is connected and data is valid.
        bool connected;
        /// @brief Port number (1 or 2), or the multitap port when behind one.
        uint8_t port;
        /// @brief Peripheral type byte as reported by the SMPC.
        uint8_t type;
        /// @brief Data size in bytes as reported by the SMPC.
        uint8_t size;

/// @brief Bit-field struct for 6-byte analog data: buttons, X/Y axes, R/L triggers.
/// @param struct_name Name given to the generated struct.
#define DATA(struct_name)                                                      \
        struct {                                                               \
                /* Byte #1 */                                                  \
                unsigned int right:1;                                          \
                unsigned int left:1;                                           \
                unsigned int down:1;                                           \
                unsigned int up:1;                                             \
                unsigned int start:1;                                          \
                unsigned int a:1;                                              \
                unsigned int c:1;                                              \
                unsigned int b:1;                                              \
                /* Byte #2 */                                                  \
                unsigned int r:1;                                              \
                unsigned int x:1;                                              \
                unsigned int y:1;                                              \
                unsigned int z:1;                                              \
                unsigned int l:1;                                              \
                /* 3 bits for extensions data */                               \
                struct {                                                       \
                        /* Byte #3 */                                          \
                        uint8_t x_axis;                                        \
                        /* Byte #4 */                                          \
                        uint8_t y_axis;                                        \
                } __packed axis;                                               \
                struct {                                                       \
                        /* Byte #5 */                                          \
                        uint8_t r;                                             \
                        /* Byte #6 */                                          \
                        uint8_t l;                                             \
                } __packed trigger;                                            \
        } __packed struct_name

/// @brief Bit-field struct for 2-byte digital data: 13 button bits.
/// @param struct_name Name given to the generated struct.
#define DATA_DIGITAL(struct_name)                                              \
        struct {                                                               \
                /* Byte #1 */                                                  \
                unsigned int right:1;                                          \
                unsigned int left:1;                                           \
                unsigned int down:1;                                           \
                unsigned int up:1;                                             \
                unsigned int start:1;                                          \
                unsigned int a:1;                                              \
                unsigned int c:1;                                              \
                unsigned int b:1;                                              \
                /* Byte #2 */                                                  \
                unsigned int r:1;                                              \
                unsigned int x:1;                                              \
                unsigned int y:1;                                              \
                unsigned int z:1;                                              \
                unsigned int l:1;                                              \
                /* 3 bits for extensions data */                               \
        } __packed struct_name

/// @brief Union of raw bytes and a named DATA bit-field struct.
/// @param struct_name Name given to the generated union.
/// @param data Name passed to the DATA macro.
#define REPR(struct_name, data)                                                \
        union {                                                                \
                uint8_t raw[6];                                                \
                DATA(data);                                                    \
        } struct_name

/// @brief Union of raw uint16 and a named DATA_DIGITAL bit-field struct.
/// @param struct_name Name given to the generated union.
/// @param data Name passed to the DATA_DIGITAL macro.
#define REPR_DIGITAL(struct_name, data)                                        \
        union {                                                                \
                uint16_t raw;                                                  \
                DATA_DIGITAL(data);                                            \
        } struct_name

/// @brief The value 0x08: bit 3 of the second byte.
#define PERIPHERAL_ANALOG_L             0x08
/// @brief The value 0x10: bit 4 of the second byte.
#define PERIPHERAL_ANALOG_Z             0x10
/// @brief The value 0x20: bit 5 of the second byte.
#define PERIPHERAL_ANALOG_Y             0x20
/// @brief The value 0x40: bit 6 of the second byte.
#define PERIPHERAL_ANALOG_X             0x40
/// @brief The value 0x80: bit 7 of the second byte.
#define PERIPHERAL_ANALOG_R             0x80
/// @brief The value 0x01: bit 0 of the first byte.
#define PERIPHERAL_ANALOG_B             0x01
/// @brief The value 0x02: bit 1 of the first byte.
#define PERIPHERAL_ANALOG_C             0x02
/// @brief The value 0x04: bit 2 of the first byte.
#define PERIPHERAL_ANALOG_A             0x04
/// @brief The value 0x08: bit 3 of the first byte.
#define PERIPHERAL_ANALOG_START         0x08
/// @brief The value 0x10: bit 4 of the first byte.
#define PERIPHERAL_ANALOG_UP            0x10
/// @brief The value 0x20: bit 5 of the first byte.
#define PERIPHERAL_ANALOG_DOWN          0x20
/// @brief The value 0x40: bit 6 of the first byte.
#define PERIPHERAL_ANALOG_LEFT          0x40
/// @brief The value 0x80: bit 7 of the first byte.
#define PERIPHERAL_ANALOG_RIGHT         0x80

/// @brief The value 0: the leftmost position of the analog X axis (range 0 to 255).
#define PERIPHERAL_ANALOG_X_AXIS_LEFT   0
/// @brief The centre value 127 of the analog X axis; set by analog_get on an empty port.
#define PERIPHERAL_ANALOG_X_AXIS_CENTER 127
/// @brief The value 255: the rightmost position of the analog X axis (range 0 to 255).
#define PERIPHERAL_ANALOG_X_AXIS_RIGTH  255
/// @brief The value 0: the topmost position of the analog Y axis (range 0 to 255).
#define PERIPHERAL_ANALOG_Y_AXIS_TOP    0
/// @brief The centre value 127 of the analog Y axis; set by analog_get on an empty port.
#define PERIPHERAL_ANALOG_Y_AXIS_CENTER 127
/// @brief The value 255: the bottommost position of the analog Y axis (range 0 to 255).
#define PERIPHERAL_ANALOG_Y_AXIS_BOTTOM 255

        /// @brief The analog button and axis state of the previous frame, for edge detection.
        struct {
                REPR(pressed, button);
        } previous; ///< The previous frame's analog state, same layout as pressed.

        /// @brief The buttons and axes this frame, a button 1 while it is pressed.
        REPR(pressed, button);
        /// @brief The buttons pressed this frame and the frame before.
        REPR_DIGITAL(held, button);
        /// @brief The buttons pressed the frame before and not this frame.
        REPR_DIGITAL(released, button);

#undef DATA
#undef DATA_DIGITAL
#undef REPR
#undef REPR_DIGITAL

        /// @brief Pointer to the parent port, or NULL when the peripheral is directly connected.
        struct smpc_peripheral_port *parent;
} smpc_peripheral_analog_t;

/// @brief Arcade Racer wheel state: buttons and the wheel position byte.
/// @details Filled by smpc_peripheral_racing_get() or smpc_peripheral_racing_port().
typedef struct smpc_peripheral_racing {
        /// @brief True when an Arcade Racer is connected to the port.
        bool connected;
        /// @brief The port number (1 or 2) the peripheral is on.
        uint8_t port;
        /// @brief The peripheral type reported by the SMPC (ID_RACING).
        uint8_t type;
        /// @brief The data size in bytes reported by the SMPC.
        uint8_t size;

        union {
                /// @brief Raw 3-byte data as received from the SMPC, before button inversion.
                uint8_t raw[3];  
                /// @brief Decoded button and wheel fields; buttons are 1 when pressed.
                struct {
                        /// @brief Right direction button, 1 when pressed.
                        unsigned int right:1;
                        /// @brief Left direction button, 1 when pressed.
                        unsigned int left:1;
                        /// @brief Down direction button, 1 when pressed.
                        unsigned int down:1;
                        /// @brief Up direction button, 1 when pressed.
                        unsigned int up:1;
                        /// @brief Start button, 1 when pressed.
                        unsigned int start:1;
                        /// @brief A trigger button, 1 when pressed.
                        unsigned int a_trg:1;
                        /// @brief C trigger button, 1 when pressed.
                        unsigned int c_trg:1;
                        /// @brief B trigger button, 1 when pressed.
                        unsigned int b_trg:1;

                        /// @brief R trigger button, 1 when pressed.
                        unsigned int r_trg:1;
                        /// @brief X trigger button, 1 when pressed.
                        unsigned int x_trg:1;
                        /// @brief Y trigger button, 1 when pressed.
                        unsigned int y_trg:1;
                        /// @brief Z trigger button, 1 when pressed.
                        unsigned int z_trg:1;
                        /// @brief L trigger button, 1 when pressed.
                        unsigned int l_trg:1;

                        /// @brief Wheel position byte: 0 left, 127 centre, 255 right.
                        uint8_t wheel;
                } __packed button; ///< Button flags and wheel byte packed into three raw bytes.
        };
} __may_alias smpc_peripheral_racing_t;

/// @brief State of a SATURN standard digital pad: buttons, pressed/held/released, and the port's parent
/// link.
typedef struct smpc_peripheral_digital {
        /// @brief True when a peripheral of this type is connected.
        bool connected;
        /// @brief Port number, 1 or 2.
        uint8_t port;
        /// @brief Peripheral type byte as the SMPC reports it.
        uint8_t type;
        /// @brief Data size in bytes as the SMPC reports it.
        uint8_t size;

/// @brief Bit-field layout of 13 digital pad buttons in two bytes.
/// @param struct_name The name to give the anonymous struct.
#define DATA(struct_name)                                                      \
        struct {                                                               \
                unsigned int right:1;                                          \
                unsigned int left:1;                                           \
                unsigned int down:1;                                           \
                unsigned int up:1;                                             \
                unsigned int start:1;                                          \
                unsigned int a:1;                                              \
                unsigned int c:1;                                              \
                unsigned int b:1;                                              \
                unsigned int r:1;                                              \
                unsigned int x:1;                                              \
                unsigned int y:1;                                              \
                unsigned int z:1;                                              \
                unsigned int l:1;                                              \
        } __aligned(2) struct_name

/// @brief Union of a uint16_t raw value and a DATA bit-field struct.
/// @param struct_name The name to give the union.
/// @param data The name to give the inner DATA struct.
#define REPR(struct_name, data)                                                \
        union {                                                                \
                uint16_t raw;                                                  \
                DATA(data);                                                    \
        } struct_name

/// @brief Bit 3 set: the L button.
#define PERIPHERAL_DIGITAL_L            0x0008
/// @brief Bit 4 set: the Z button.
#define PERIPHERAL_DIGITAL_Z            0x0010
/// @brief Bit 5 set: the Y button.
#define PERIPHERAL_DIGITAL_Y            0x0020
/// @brief Bit 6 set: the X button.
#define PERIPHERAL_DIGITAL_X            0x0040
/// @brief Bit 7 set: the R button.
#define PERIPHERAL_DIGITAL_R            0x0080
/// @brief Bit 8 set: the B button.
#define PERIPHERAL_DIGITAL_B            0x0100
/// @brief Bit 9 set: the C button.
#define PERIPHERAL_DIGITAL_C            0x0200
/// @brief Bit 10 set: the A button.
#define PERIPHERAL_DIGITAL_A            0x0400
/// @brief Bit 11 set: the Start button.
#define PERIPHERAL_DIGITAL_START        0x0800
/// @brief Bit 12 set: D-pad Up.
#define PERIPHERAL_DIGITAL_UP           0x1000
/// @brief Bit 13 set: D-pad Down.
#define PERIPHERAL_DIGITAL_DOWN         0x2000
/// @brief Bit 14 set: D-pad Left.
#define PERIPHERAL_DIGITAL_LEFT         0x4000
/// @brief Bit 15 set: D-pad Right.
#define PERIPHERAL_DIGITAL_RIGHT        0x8000
/// @brief Mask 0xF000: all four D-pad direction bits.
#define PERIPHERAL_DIGITAL_DIRECTIONS   0xF000
/// @brief Mask 0xFFF8: all 13 button bits, excluding the three low bits.
#define PERIPHERAL_DIGITAL_ALL          0xFFF8

        /// @brief Previous-frame pressed and button state, wrapped in a struct.
        struct {
                REPR(pressed, button);
        } previous; ///< Button state from the previous frame.

        /// @brief The buttons this frame, a button 1 while it is pressed.
        REPR(pressed, button);
        /// @brief The buttons pressed this frame and the frame before.
        REPR(held, button);
        /// @brief The buttons pressed the frame before and not this frame.
        REPR(released, button);

#undef DATA
#undef REPR

        /// @brief Parent port, NULL when directly connected.
        struct smpc_peripheral_port *parent;
} smpc_peripheral_digital_t;

/// @brief Raw peripheral data as the SMPC reports it in the INTBACK.
typedef struct smpc_peripheral smpc_peripheral_t;
/// @brief A single SMPC port with its status and list of peripherals.
typedef struct smpc_peripheral_port smpc_peripheral_port_t;

/// @brief Raw peripheral data as the SMPC reports it in the INTBACK.
struct smpc_peripheral {
        /// @brief Number of peripherals connected on this port.
        uint8_t connected; /* Number of peripherals connected */
        /// @brief Number of peripherals available for connection on this port.
        uint8_t capacity; /* Number of peripherals available for connection */
        /// @brief Port number, 1 or 2; a connector's index under a multitap.
        uint8_t port; /* 1 or 2 */
        /// @brief The whole ID byte the SMPC reports (ID_DIGITAL, ID_ANALOG...), or the multitap's ID for a
        /// multitap's own entry: smpc_peripheral.c stores the byte, not its high nibble (#747).
        uint8_t type;
        /// @brief Number of data bytes of this peripheral, the low nibble of its ID.
        uint8_t size;
        /* NULL if this peripheral is directly connected */
        /// @brief The port this peripheral is on, or NULL when it is connected directly.
        smpc_peripheral_port_t *parent;

        /// @brief The links of the port's list of peripherals (its multitap's connectors).
        TAILQ_ENTRY(smpc_peripheral) peripherals;

        // Previous frame peripheral data table: this port's, or this connector's of its multitap (#467). A
        // peripheral with no bytes of its own the INTBACK before (nothing there, or a multitap's own entry)
        // has its two button bytes released and its other bytes as data's. A pointer (#919): the driver stores
        // it behind data, as many bytes as it keeps of data.
        /// @brief Previous frame's data for this port or connector, for held and released.
        uint8_t *previous_data;
        // Peripheral data table, as the SMPC reports it: a pad button is 0 when pressed, a mouse button
        // or a keyboard flag 1 when set, and an axis is an unsigned value (ST-169 section 3.3). The
        // *_get functions below turn the buttons around; libyaul inverted every byte here, axes included
        // (#36). Last (#919): with SMPC_PERIPHERAL_NO_MULTITAP() the driver stores only the first 15 bytes.
        /// @brief Peripheral data as the SMPC reports it: a pad button is 0 when pressed,
        /// a mouse button or a keyboard flag 1 when set, an axis an unsigned value. `size` bytes of it are the
        /// peripheral's.
        uint8_t data[MAX_PERIPHERAL_DATA_SIZE + 1];
};

/// @brief State of one SMPC controller port: its peripheral, connected peripherals, and status.
struct smpc_peripheral_port {
        /// @brief The peripheral directly connected to this port.
        smpc_peripheral_t *peripheral;
        /// @brief List of peripherals behind a multitap on this port.
        smpc_peripherals_t peripherals;
        // The port status byte of the last INTBACK (PORT_STATUS_*): it tells a multitap from a direct
        // peripheral, and names a device the SMPC does not recognize, such as the Stunner (#36).
        // Volatile: smpc_peripheral_process() writes it and the VBLANK-IN interrupt reads it.
        /// @brief Last INTBACK port status byte (PORT_STATUS_*); volatile, written by process().
        volatile uint8_t status;
};

/// @brief Initializes the SMPC peripheral subsystem and sets both ports to SMPC control mode.
/// @chip SMPC (EXLE1, IOSEL1, DDR1, PDR1)
/// @details Allocates the port and connector peripheral structures, registers the system manager
/// handler.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_init();
/// @endcode
extern void smpc_peripheral_init(void);

/* What the driver and input.h's list are stored in (#919): the SDK's own, weak, holds the most the two ports can
 * take, and SMPC_PERIPHERAL_NO_MULTITAP() gives a program its own, smaller */
struct __smpc_peripheral_config {
        uint8_t *oregs;                     /* two buffers of oregs_size bytes, one after the other */
        uint8_t *blocks;                    /* each peripheral's, block_size bytes */
        smpc_peripheral_t **connectors;     /* MAX_PORTS * MAX_PERIPHERALS, or NULL with no multitap */
        uint16_t oregs_size;
        uint16_t block_size;
        uint16_t previous_offset;           /* previous_data's place in a block */
        uint8_t data_size;                  /* the data bytes kept of a peripheral */
        bool ports_15byte;                  /* smpc_peripheral_intback_t's, from smpc_peripheral_init() on */
};

struct __input_devices_config {
        void *devices;                      /* input_device_t's */
        uint8_t count;
};

extern const struct __smpc_peripheral_config __smpc_peripheral_config;
extern const struct __input_devices_config __input_devices_config;

/* IREG1's 15-byte mode (ST-169-R1 figure 3.8) */
#define __SMPC_NO_MULTITAP_DATA_SIZE 15
/* The SMPC's status, then two batches of the 32 OREGs (ST-169-R1 p.38): two ports' status byte, ID and 15 bytes are 34 */
#define __SMPC_NO_MULTITAP_OREGS_SIZE (3 * 32)
/* A peripheral with 15 data bytes and, after them, the 15 of the INTBACK before, a byte spare each, on 4 bytes */
#define __SMPC_NO_MULTITAP_BLOCK_SIZE \
        ((offsetof(smpc_peripheral_t, data) + (2 * (__SMPC_NO_MULTITAP_DATA_SIZE + 1)) + 3) & ~3)
/* sizeof(input_device_t) in longwords, which input.c asserts */
#define __INPUT_DEVICE_LONGWORDS 11

/// @brief Sizes the pads' buffers for a program with no multitap: each port's own peripheral, and nothing behind one.
/// @details Written once, at file scope, in one of the program's C or C++ files. smpc_peripheral_init() and
/// input.h's input_init() then work in about 0.7 KB of the program's RAM instead of 11 KB. A port with a multitap
/// reads as nothing connected, and each port is read in the SMPC's 15-byte mode, so a peripheral gives its first
/// 15 data bytes at most.
///
/// ### Example
/// @code{.c}
/// SMPC_PERIPHERAL_NO_MULTITAP();
///
/// int main(void) {
///     input_init();
/// }
/// @endcode
#define SMPC_PERIPHERAL_NO_MULTITAP()                                                                           \
        static uint8_t __smpc_no_multitap_oregs[2][__SMPC_NO_MULTITAP_OREGS_SIZE];                              \
        static uint32_t __smpc_no_multitap_blocks[MAX_PORTS][__SMPC_NO_MULTITAP_BLOCK_SIZE / 4];                \
        static uint32_t __smpc_no_multitap_devices[MAX_PORTS * __INPUT_DEVICE_LONGWORDS];                       \
        const struct __smpc_peripheral_config __smpc_peripheral_config = {                                      \
                &__smpc_no_multitap_oregs[0][0], (uint8_t *)__smpc_no_multitap_blocks, NULL,                    \
                __SMPC_NO_MULTITAP_OREGS_SIZE, __SMPC_NO_MULTITAP_BLOCK_SIZE,                                   \
                offsetof(smpc_peripheral_t, data) + __SMPC_NO_MULTITAP_DATA_SIZE + 1,                           \
                __SMPC_NO_MULTITAP_DATA_SIZE, true                                                              \
        };                                                                                                      \
        const struct __input_devices_config __input_devices_config = { __smpc_no_multitap_devices, MAX_PORTS }

// The INTBACK each VBLANK-IN issues once smpc_peripheral_init() has run (#486): its parameters, and whether it goes
// out at all. Janus's own: the SMPC's status too, acquisition time not optimized, and 255-byte mode on a port with
// no 6-player multitap (which always takes 15-byte mode), as smpc_peripheral_init() leaves them. A port in SH-2
// direct mode is in 0-byte mode whatever they say (ST-169-R1 figure 3.8's note).
/// @brief The parameters of the INTBACK issued at each VBLANK-IN.
typedef struct smpc_peripheral_intback {
        /// @brief IREG0's bit 0: the SMPC's status too (the time and SMEM, ST-169-R1 p.39 to 41). Without it
        /// smpc_peripheral_process() leaves the time and SMEM as they were, and time() has no clock from the
        /// collection: it gives EAGAIN.
        bool status;
        /// @brief IREG1's OPE at 0: the acquisition time optimized (ST-169-R1 figure 3.8).
        bool optimized;
        /// @brief Every port in 15-byte mode (P1MD and P2MD 00), not 255-byte: a peripheral's data past its 15th
        /// byte is not returned.
        bool ports_15byte;
        /// @brief The VBLANK-IN's handler doesn't issue it: the program does, once a frame, with
        /// smpc_peripheral_intback_issue(), from its own work.
        bool deferred;
        /// @brief Issued at the end of the VBLANK-IN's handler instead of at its start, after both VBLANK-IN
        /// callbacks (vdp_sync_vblank_in_set's, then vdp_sync_vblank_in_after_set's, where a vdp_frame_t runs its
        /// after callback): for a program whose V-blank-in work goes before the peripheral read (#835). It stays in
        /// ST-169-R1's window (p.17; p.56): with optimized, not before 300 us from VBLANK-IN, waited for in the
        /// handler (by the FRT, on an internal clock, as Janus leaves it); and none goes out that field when the
        /// callbacks end past VBLANK-OUT or in the last 114 us before it: the 50 us the send takes, and the blank's
        /// last line, where the VBLANK-OUT interrupt comes, which a send that lasts into it would lose (#486). A
        /// VBLANK-IN that comes inside the callbacks sends its own. Ignored with deferred.
        bool after_callbacks;
        /// @brief With after_callbacks, called from the VBLANK-IN's handler where the callbacks ended too late
        /// (past VBLANK-OUT, or in the last 114 us before it) and none goes out; NULL for none. It may send one with
        /// smpc_peripheral_intback_issue(), outside the window, as the program decides.
        void (*missed)(void);
        /// @brief Called once an INTBACK's collection is whole, from the SMPC's interrupt handler (level 8, during the
        /// display); NULL for none. For a program that wants the pads as soon as they arrive, whatever its main code
        /// is doing: smpc_peripheral_process() from it, and only from it (#932). Not with
        /// smpc_peripheral_steady_set(): the collection it gives is then the field before's.
        void (*complete)(void);
        /// @brief Asked at each VBLANK-IN whether its INTBACK goes out, from the handler, before the callbacks; NULL for
        /// one at every VBLANK-IN. For a program whose frame lasts several fields and that wants one reading a frame,
        /// so that a button pressed since the last one is new in one frame and not lost between two (#948). The
        /// collection of the INTBACK before is whole by then: smpc_peripheral_process() may take it here, and the guns are
        /// as the VBLANK-IN before left them. Not asked with the INTBACK off or deferred.
        bool (*due)(void);
        /// @brief Called as soon as the SMPC's status arrives, in an INTBACK that asked for it, from the SMPC's interrupt
        /// handler (level 8, some 300 us after the INTBACK, still in the V blank with the default window); NULL for none.
        /// smpc_peripheral_process() gives the same bytes once the whole collection is in, in the display (#948).
        void (*status_ready)(const uint8_t *oregs);
} smpc_peripheral_intback_t;

/// @brief The bytes of the SMPC's status an INTBACK returns: OREG0 to OREG15 (ST-169-R1 p.38 to 41).
#define SMPC_PERIPHERAL_STATUS_SIZE 16

/// @brief The SMPC's status as an INTBACK returned it.
typedef struct smpc_peripheral_status {
        /// @brief OREG0 to OREG15 (ST-169-R1 p.38 to 41): the SETTIME and reset bits, the clock's 7 bytes (the year's
        /// two, the week day and the month in one, the day, the hours, the minutes and the seconds), the cartridge
        /// code, the area code, the system status's two and SMEM1 to SMEM4.
        uint8_t oregs[SMPC_PERIPHERAL_STATUS_SIZE];
} smpc_peripheral_status_t;

/// @brief The parameters of the INTBACK the next VBLANK-INs issue.
/// @param intback The parameters; Janus's own are status true, optimized false, ports_15byte false.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_intback_t intback = { .status = false, .optimized = true, .ports_15byte = true };
/// smpc_peripheral_intback_set(&intback);
/// @endcode
extern void smpc_peripheral_intback_set(const smpc_peripheral_intback_t *intback);

/// @brief Whether the VBLANK-INs from the next one on issue the INTBACK (true, as smpc_peripheral_init() leaves
/// it) or none (false). An INTBACK already issued still ends as it would.
/// @param on true to issue it at each VBLANK-IN.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_intback_enable(false); // no INTBACK from the next V-blank-in on
/// // the program's own SMPC commands
/// smpc_peripheral_intback_enable(true);
/// @endcode
extern void smpc_peripheral_intback_enable(bool on);

/// @brief Issues the INTBACK now, as the VBLANK-IN's handler does when it isn't deferred: for a program whose
/// smpc_peripheral_intback_t has deferred, once a frame from its own interrupt work, or has after_callbacks, from
/// its missed handler. Nothing while the INTBACK is off, is neither, or smpc_peripheral_init() hasn't run.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_intback_t intback = { .status = false, .deferred = true };
/// smpc_peripheral_intback_set(&intback);
/// // from the program's interrupt work, once a frame
/// smpc_peripheral_intback_issue();
/// @endcode
extern void smpc_peripheral_intback_issue(void);

/// @brief Whether the VBLANK-INs issue the INTBACK (smpc_peripheral_intback_enable()).
/// @return true while they do.
///
/// ### Example
/// @code{.c}
/// if (smpc_peripheral_intback_enabled()) {
/// 	// the V-blank-ins issue the INTBACK
/// }
/// @endcode
extern bool smpc_peripheral_intback_enabled(void);

/// @brief Which collection smpc_peripheral_process() gives, and input_update() with it: the newest whole one (false,
/// Janus's own), or the one that was whole at the last VBLANK-IN (true), the same wherever in the field it is asked for.
/// @details The collection of a field's INTBACK is whole soon after VBLANK-OUT (a third of a millisecond with one pad,
/// on the native emulator; not measured on the console), about where a loop that ends its frame with
/// vdp1_sync_wait() reads the pads. By what each frame did before the read, the newest one is then this field's or the
/// one before's: the same press is seen a frame sooner or later, and some frames have no new reading (#998). With true
/// there is one delay and a new reading every field: that of a loop that reads as soon as its wait ends, with either
/// way. A program that always reads later in the display than the collection has this field's pads with false, and with
/// true they come a field later.
/// @param on true for the one whole at the last VBLANK-IN.
///
/// ### Example
/// @code{.c}
/// input_init();
/// smpc_peripheral_steady_set(true);
/// while (true) {
/// 	input_update(); // once a frame, anywhere in it
/// 	// the frame
/// 	vdp1_sync();
/// 	vdp2_sync();
/// 	vdp1_sync_wait();
/// 	vdp2_sync_wait();
/// }
/// @endcode
extern void smpc_peripheral_steady_set(bool on);

/// @brief The next INTBACK asks for the SMPC's status too, once, where smpc_peripheral_intback_t has status false: the
/// clock, SMEM and what smpc_peripheral_status_get() gives are read by the program's asking, not every field (#932).
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_intback_status_request(); // the clock with the next V-blank-in's INTBACK
/// @endcode
extern void smpc_peripheral_intback_status_request(void);

/// @brief Every INTBACK from the next one on asks for the SMPC's status too (true), or only those
/// smpc_peripheral_intback_t's status or smpc_peripheral_intback_status_request() ask for (false, Janus's own). It lasts
/// across smpc_peripheral_intback_set() (#948).
/// @param every true for the status in every one.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_intback_status_every_set(true); // a clock on the screen
/// @endcode
extern void smpc_peripheral_intback_status_every_set(bool every);

/// @brief The SMPC's status as the last processed INTBACK that asked for it returned it (smpc_peripheral_process()).
/// @param[out] status Its bytes; left as they were when there is none.
/// @return true when there is one, false before the first.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_status_t status;
/// if (smpc_peripheral_status_get(&status)) {
/// 	uint8_t area = status.oregs[9] & 0x0F; // the area code, OREG9
/// }
/// @endcode
extern bool smpc_peripheral_status_get(smpc_peripheral_status_t *status);

// Each *_get fills its structure from a peripheral of the matching ID, with buttons at 1 when
// pressed; each *_port does the same with the peripheral connected directly to port 1 or 2.
// A peripheral with no data of its own (connected 0, or a multitap's own entry, whose peripherals are in
// the port's list) gives no button pressed, held or released, the analog stick and the wheel at their
// centre and every other byte 0; connected still tells whether something is there. libyaul inverted the
// bytes of an empty port, so every button read held (#461).
// libyaul's keyboard, mouse and racing *_port returned the port's own structure cast to the device's,
// and gave garbage (#36).
/// @brief Fills an analog structure from a peripheral, with buttons at 1 when pressed.
/// @param peripheral The peripheral to read.
/// @param analog Output structure filled with the analog state.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_t *p = smpc_peripheral_raw_port(1)->peripheral;
/// smpc_peripheral_analog_t a;
/// smpc_peripheral_analog_get(p, &a);
/// @endcode
extern void smpc_peripheral_analog_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_analog_t *analog);
/// @brief Fills an analog structure from the peripheral directly connected to a port.
/// @param port Port number, 1 or 2.
/// @param analog Output structure filled with the analog state.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_analog_t a;
/// smpc_peripheral_analog_port(1, &a);
/// @endcode
extern void smpc_peripheral_analog_port(uint8_t port,
    smpc_peripheral_analog_t *analog);
/// @brief Fills a digital structure from a peripheral, with buttons at 1 when pressed.
/// @param peripheral The peripheral to read.
/// @param digital Output structure filled with the digital state.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_t *p = smpc_peripheral_raw_port(1)->peripheral;
/// smpc_peripheral_digital_t d;
/// smpc_peripheral_digital_get(p, &d);
/// @endcode
extern void smpc_peripheral_digital_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_digital_t *digital);
/// @brief Fills a digital structure from the peripheral directly connected to a port.
/// @param port Port number, 1 or 2.
/// @param digital Output structure filled with the digital state.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_digital_t d;
/// smpc_peripheral_digital_port(1, &d);
/// @endcode
extern void smpc_peripheral_digital_port(uint8_t port,
    smpc_peripheral_digital_t *digital);
/// @brief Fills a keyboard structure from a peripheral, with buttons at 1 when pressed.
/// @param peripheral The peripheral to read.
/// @param keyboard Output structure filled with the keyboard state.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_t *p = smpc_peripheral_raw_port(1)->peripheral;
/// smpc_peripheral_keyboard_t k;
/// smpc_peripheral_keyboard_get(p, &k);
/// @endcode
extern void smpc_peripheral_keyboard_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_keyboard_t *keyboard);
/// @brief Fills a keyboard structure from the peripheral directly connected to a port.
/// @param port Port number, 1 or 2.
/// @param keyboard Output structure filled with the keyboard state.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_keyboard_t k;
/// smpc_peripheral_keyboard_port(1, &k);
/// @endcode
extern void smpc_peripheral_keyboard_port(uint8_t port,
    smpc_peripheral_keyboard_t *keyboard);
/// @brief Fills a mouse structure from a peripheral.
/// @param peripheral The peripheral to read.
/// @param mouse Output structure filled with the mouse state.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_t *p = smpc_peripheral_raw_port(1)->peripheral;
/// smpc_peripheral_mouse_t m;
/// smpc_peripheral_mouse_get(p, &m);
/// @endcode
extern void smpc_peripheral_mouse_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_mouse_t *mouse);
/// @brief Fills a mouse structure from the peripheral directly connected to a port.
/// @param port Port number, 1 or 2.
/// @param mouse Output structure filled with the mouse state.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_mouse_t m;
/// smpc_peripheral_mouse_port(1, &m);
/// @endcode
extern void smpc_peripheral_mouse_port(uint8_t port,
    smpc_peripheral_mouse_t *mouse);
/// @brief Fills a racing structure from a peripheral, with buttons at 1 when pressed.
/// @param peripheral The peripheral to read.
/// @param racing Output structure filled with the racing state.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_t *p = smpc_peripheral_raw_port(1)->peripheral;
/// smpc_peripheral_racing_t r;
/// smpc_peripheral_racing_get(p, &r);
/// @endcode
extern void smpc_peripheral_racing_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_racing_t *racing);
/// @brief Fills a racing structure from the peripheral directly connected to a port.
/// @param port Port number, 1 or 2.
/// @param racing Output structure filled with the racing state.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_racing_t r;
/// smpc_peripheral_racing_port(1, &r);
/// @endcode
extern void smpc_peripheral_racing_port(uint8_t port,
    smpc_peripheral_racing_t *racing);
/// @brief Returns the port structure for the given port number.
/// @param port Port number, 1 or 2.
/// @return Pointer to the port structure, never NULL.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_port_t *p = smpc_peripheral_raw_port(1);
/// @endcode
extern const smpc_peripheral_port_t *smpc_peripheral_raw_port(uint8_t port);

// libyaul declared smpc_peripheral_intback_issue() here, and a program called it from its own
// VBLANK-OUT handler before smpc_peripheral_process(); it asked for both ports in 255-byte mode with
// acquisition time optimized. Janus's call of that name (#486) is not that one: it issues nothing unless the
// program asked for a deferred INTBACK (smpc_peripheral_intback_t), and otherwise the INTBACK is Janus's own job (#36).
// VBLANK-IN's handler (vdp_sync.c) calls __smpc_peripheral_vblank_in(), which issues it every frame once
// the last collection has been processed and SF says the SMPC is free, setting SF before the command
// (ST-169 section 2.2). It asks for peripheral data and the SMPC status, each port in 255-byte mode
// (15-byte behind a 6-player multitap, ST-169 table 3.9), acquisition time not optimized. Not optimized,
// the INTBACK may go out anywhere from 300 us before VBLANK-IN to VBLANK-OUT (ST-169, p. 56, on a collection
// time left unoptimized), and VBLANK-IN's handler runs inside that window
// every frame, so no program has to place it. A call kept for libyaul's programs would either do nothing,
// hiding that the request moved, or send a second INTBACK in the same frame.
//
// A program calls smpc_peripheral_process() once per frame to parse the last collection; it returns false
// when no new collection has arrived since the last call (#36). Which one is the last is smpc_peripheral_steady_set()'s.
/// @brief Parses the last completed INTBACK collection and updates peripheral state.
/// @details Returns false when no new collection has arrived since the last call. It also keeps the
/// time and the
/// SMEM bytes the INTBACK returned.
/// @return True if a new collection was parsed, false otherwise.
///
/// ### Example
/// @code{.c}
/// if (smpc_peripheral_process()) {
///     smpc_peripheral_digital_t d;
///     smpc_peripheral_digital_port(1, &d);
/// }
/// @endcode
extern bool smpc_peripheral_process(void);

// The Stunner (Virtua Gun) has no INTBACK data: in SMPC control mode its port status is PORT_STATUS_STUNNER
// and nothing follows (Stunner bulletin). When a collection shows one, Janus switches that port to SH-2
// direct mode at the next VBLANK-IN, in the bulletin's order (EXTEN's EXLTEN, IOSEL, DDR at 0 and PDR at 1,
// EXLE), and asks the INTBACKs after for that port in 0-byte mode (ST-169 figure 3.8's note). Each VBLANK-IN
// it then reads the gun: the H/V counters VDP2 latched when the gun saw the beam (TVSTAT's EXLTFG), the
// buttons from PDR, and the bulletin's ID check; a port whose ID is no longer the Stunner's goes back to SMPC
// control mode. With a gun on each port, EXLE goes to one port per frame ("2 Player Mode"), so each gun's
// shot is read every other frame. Reading TVSTAT clears EXLTFG: Janus reads it through
// vdp2_tvmd_tvstat_get(), which keeps it; a program that reads TVSTAT on its own may take a shot away.
/// @brief Gun state read at VBLANK-IN for the Virtua Gun (Stunner).
typedef struct smpc_peripheral_gun {
        /// @brief True when a gun is connected to this port.
        bool connected;
        /// @brief True while the trigger is held.
        bool trigger;   /* held */
        /// @brief True while the start button is held.
        bool start;     /* held; "differs from the control pad start button" in its signal only */
        /// @brief True when the gun saw the beam in the frame the last VBLANK-IN closed.
        bool latched;   /* the gun saw the beam in the frame the last VBLANK-IN closed */
        /// @brief Horizontal counter of the last shot, 10 bits, in normal resolution.
        uint16_t hcnt;  /* HCNT and VCNT of the last shot, 10 bits each (ST-058-R2): in normal */
        /// @brief Vertical counter (VCNT) latched by VDP2 when the gun saw the beam, 10 bits.
        uint16_t vcnt;  /* resolution the dot is hcnt >> 1. Each game calibrates them (bulletin) */
        /// @brief True when the gun saw the beam in the last frame whose shot was this port's, whichever VBLANK-IN closed
        /// it: with a gun on each port that is every other one, where latched is false for the port whose turn it wasn't.
        bool seen;
} smpc_peripheral_gun_t;

/// @brief Who puts a port with a Virtua Gun in SH-2 direct mode: Janus, as soon as a collection shows one (true, its own),
/// or the program (false), with smpc_port_direct_set() and vdp2_tvmd_external_latch_set() (#948).
/// @details With false a port whose last status was the Stunner's reads as nothing connected until the program makes it
/// direct; from then on, with the INTBACK on (smpc_peripheral_intback_enable()), each VBLANK-IN reads its gun for
/// smpc_peripheral_gun_get(), and EXLE goes to one port a frame, as with true. The port's pins (PDR and DDR) are the
/// program's: Janus only reads them, does no ID check, and leaves the port direct until the program puts it back. For a
/// program that does the bulletin's steps itself.
/// @param janus true for Janus.
///
/// ### Example
/// @code{.c}
/// smpc_peripheral_guns_auto_set(false);
/// // when smpc_peripheral_raw_port(1)->status == PORT_STATUS_STUNNER
/// vdp2_tvmd_external_latch_set(true);
/// smpc_port_direct_set(1, true);
/// @endcode
extern void smpc_peripheral_guns_auto_set(bool janus);

// The gun on port 1 or 2 as the last VBLANK-IN read it, or NULL when the port has none. VBLANK-IN's handler
// rewrites it: copy it with that interrupt masked, as input_update() does, to have one frame's fields.
/// @brief Returns the gun state the last VBLANK-IN read for a port.
/// @details VBLANK-IN's handler rewrites the structure; copy it with that interrupt masked.
/// @param port Port number, 1 or 2.
/// @return Pointer to the gun state, or NULL for a port other than 1 or 2 or one with no gun connected.
///
/// ### Example
/// @code{.c}
/// const smpc_peripheral_gun_t *gun = smpc_peripheral_gun_get(1);
/// @endcode
extern const smpc_peripheral_gun_t *smpc_peripheral_gun_get(uint8_t port);

__END_DECLS

#endif /* !_JANUS_SMPC_PERIPHERAL_H_ */
