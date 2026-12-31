/**
 *    Name:         input_text.c
 *    Description:  A SATURN keyboard's report as the character it types (#1260): input.h's input_text_update. It
 *                  calls nothing, so it runs from an interrupt handler and builds on the PC for its test.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <input.h>

#include <stddef.h>

#define SHIFT_LEFT  0x01
#define SHIFT_RIGHT 0x02

#define ASCII_ESCAPE 0x1B

// The American keyboard: a key's character alone and with Shift (input.h names the source). KEY_* are all below 0x90.
static const char _characters[][2] = {
	[KEY_A] = { 'a', 'A' },
	[KEY_B] = { 'b', 'B' },
	[KEY_C] = { 'c', 'C' },
	[KEY_D] = { 'd', 'D' },
	[KEY_E] = { 'e', 'E' },
	[KEY_F] = { 'f', 'F' },
	[KEY_G] = { 'g', 'G' },
	[KEY_H] = { 'h', 'H' },
	[KEY_I] = { 'i', 'I' },
	[KEY_J] = { 'j', 'J' },
	[KEY_K] = { 'k', 'K' },
	[KEY_L] = { 'l', 'L' },
	[KEY_M] = { 'm', 'M' },
	[KEY_N] = { 'n', 'N' },
	[KEY_O] = { 'o', 'O' },
	[KEY_P] = { 'p', 'P' },
	[KEY_Q] = { 'q', 'Q' },
	[KEY_R] = { 'r', 'R' },
	[KEY_S] = { 's', 'S' },
	[KEY_T] = { 't', 'T' },
	[KEY_U] = { 'u', 'U' },
	[KEY_V] = { 'v', 'V' },
	[KEY_W] = { 'w', 'W' },
	[KEY_X] = { 'x', 'X' },
	[KEY_Y] = { 'y', 'Y' },
	[KEY_Z] = { 'z', 'Z' },

	[KEY_1] = { '1', '!' },
	[KEY_2] = { '2', '@' },
	[KEY_3] = { '3', '#' },
	[KEY_4] = { '4', '$' },
	[KEY_5] = { '5', '%' },
	[KEY_6] = { '6', '^' },
	[KEY_7] = { '7', '&' },
	[KEY_8] = { '8', '*' },
	[KEY_9] = { '9', '(' },
	[KEY_0] = { '0', ')' },

	[KEY_MINUS]         = { '-', '_' },
	[KEY_EQUAL]         = { '=', '+' },
	[KEY_LEFT_BRACKET]  = { '[', '{' },
	[KEY_RIGHT_BRACKET] = { ']', '}' },
	[KEY_BACKSLASH]     = { '\\', '|' },
	[KEY_COLON]         = { ';', ':' },
	[KEY_QUOTE]         = { '\'', '"' },
	[KEY_TILDE]         = { '`', '~' },
	[KEY_COMMA]         = { ',', '<' },
	[KEY_PERIOD]        = { '.', '>' },
	[KEY_FORWARD_SLASH] = { '/', '?' },

	[KEY_SPACE]     = { ' ', ' ' },
	[KEY_TAB]       = { '\t', '\t' },
	[KEY_ENTER]     = { '\r', '\r' },
	[KEY_BACKSPACE] = { '\b', '\b' },
	[KEY_ESCAPE]    = { ASCII_ESCAPE, ASCII_ESCAPE },

	[KEY_KP_ENTER]         = { '\r', '\r' },
	[KEY_KP_FORWARD_SLASH] = { '/', '/' },
	[KEY_KP_ASTERISK]      = { '*', '*' },
	[KEY_KP_MINUS]         = { '-', '-' },
	[KEY_KP_PLUS]          = { '+', '+' }
};

// The keypad's keys that type only with Num Lock on: peripheral.h names each by what it does with it off.
static const char _keypad[] = {
	[KEY_KP_INSERT]      = '0',
	[KEY_KP_END]         = '1',
	[KEY_KP_DOWN_ARROW]  = '2',
	[KEY_KP_PAGE_DOWN]   = '3',
	[KEY_KP_LEFT_ARROW]  = '4',
	[KEY_KP_CENTER]      = '5',
	[KEY_KP_RIGHT_ARROW] = '6',
	[KEY_KP_HOME]        = '7',
	[KEY_KP_UP_ARROW]    = '8',
	[KEY_KP_PAGE_UP]     = '9',
	[KEY_KP_DELETE]      = '.'
};

char
input_text_update(input_text_t *text, const input_device_t *device)
{
	if ((device == NULL) || (device->kind != INPUT_KIND_KEYBOARD)) {
		text->_shift = 0;

		return 0;
	}

	const uint8_t key = device->key;
	const uint8_t shift = (key == KEY_LEFT_SHIFT) ? SHIFT_LEFT : ((key == KEY_RIGHT_SHIFT) ? SHIFT_RIGHT : 0);

	if (shift != 0) {
		// A report with both flags is a tap: down, then up.
		if (device->key_make) {
			text->_shift |= shift;
		}
		if (device->key_break) {
			text->_shift &= (uint8_t)~shift;
		}

		return 0;
	}

	if (!device->key_make) {
		return 0;
	}

	if ((key < sizeof(_keypad)) && (_keypad[key] != '\0')) {
		return ((device->locks & INPUT_LOCK_NUM) != 0) ? _keypad[key] : 0;
	}

	if (key >= (sizeof(_characters) / sizeof(_characters[0]))) {
		return 0;
	}

	const char plain = _characters[key][0];
	bool shifted = (text->_shift != 0);

	// Caps Lock is for the letters only.
	if ((plain >= 'a') && (plain <= 'z') && ((device->locks & INPUT_LOCK_CAPS) != 0)) {
		shifted = !shifted;
	}

	return _characters[key][shifted ? 1 : 0];
}
