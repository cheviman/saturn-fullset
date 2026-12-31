/**
 *    Name:         input_text_test.c
 *    Description:  input_text_update on the PC (#1260): every key number with and without each Shift, Caps Lock and Num
 *                  Lock, and the order a keyboard's reports can come in. The expected characters are copied from the
 *                  USB HID Usage Tables 1.5, chapter 10 (Keyboard/Keypad Page), pages 89 to 91, not from the code.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <input.h>

#include <stdio.h>
#include <string.h>

typedef struct row {
	uint8_t key;
	// The usage's two characters: "Keyboard 1 and !" is "1!".
	char pair[3];
} row_t;

// The number beside each row is the table's Usage ID. A key whose usage names one thing types it with and without Shift.
static const row_t _typing[] = {
	{ KEY_A, "aA" }, { KEY_B, "bB" }, { KEY_C, "cC" }, { KEY_D, "dD" }, // 04-07
	{ KEY_E, "eE" }, { KEY_F, "fF" }, { KEY_G, "gG" }, { KEY_H, "hH" }, // 08-0B
	{ KEY_I, "iI" }, { KEY_J, "jJ" }, { KEY_K, "kK" }, { KEY_L, "lL" }, // 0C-0F
	{ KEY_M, "mM" }, { KEY_N, "nN" }, { KEY_O, "oO" }, { KEY_P, "pP" }, // 10-13
	{ KEY_Q, "qQ" }, { KEY_R, "rR" }, { KEY_S, "sS" }, { KEY_T, "tT" }, // 14-17
	{ KEY_U, "uU" }, { KEY_V, "vV" }, { KEY_W, "wW" }, { KEY_X, "xX" }, // 18-1B
	{ KEY_Y, "yY" }, { KEY_Z, "zZ" },                                   // 1C-1D
	{ KEY_1, "1!" }, { KEY_2, "2@" }, { KEY_3, "3#" }, { KEY_4, "4$" }, // 1E-21
	{ KEY_5, "5%" }, { KEY_6, "6^" }, { KEY_7, "7&" }, { KEY_8, "8*" }, // 22-25
	{ KEY_9, "9(" }, { KEY_0, "0)" },                                   // 26-27
	{ KEY_ENTER, "\r\r" },         // 28, Return (ENTER)
	{ KEY_ESCAPE, "\x1B\x1B" },    // 29
	{ KEY_BACKSPACE, "\b\b" },     // 2A, DELETE (Backspace)
	{ KEY_TAB, "\t\t" },           // 2B
	{ KEY_SPACE, "  " },           // 2C
	{ KEY_MINUS, "-_" },           // 2D
	{ KEY_EQUAL, "=+" },           // 2E
	{ KEY_LEFT_BRACKET, "[{" },    // 2F
	{ KEY_RIGHT_BRACKET, "]}" },   // 30
	{ KEY_BACKSLASH, "\\|" },      // 31
	{ KEY_COLON, ";:" },           // 33
	{ KEY_QUOTE, "'\"" },          // 34
	{ KEY_TILDE, "`~" },           // 35, Grave Accent and Tilde
	{ KEY_COMMA, ",<" },           // 36
	{ KEY_PERIOD, ".>" },          // 37
	{ KEY_FORWARD_SLASH, "/?" },   // 38
	{ KEY_KP_FORWARD_SLASH, "//" }, { KEY_KP_ASTERISK, "**" }, // 54-55
	{ KEY_KP_MINUS, "--" }, { KEY_KP_PLUS, "++" },             // 56-57
	{ KEY_KP_ENTER, "\r\r" }                                   // 58
};

// 59 to 63: "Keypad 1 and End" and on, the first of the two with Num Lock on and nothing with it off.
static const row_t _keypad[] = {
	{ KEY_KP_END, "1" }, { KEY_KP_DOWN_ARROW, "2" }, { KEY_KP_PAGE_DOWN, "3" }, { KEY_KP_LEFT_ARROW, "4" },
	{ KEY_KP_CENTER, "5" }, { KEY_KP_RIGHT_ARROW, "6" }, { KEY_KP_HOME, "7" }, { KEY_KP_UP_ARROW, "8" },
	{ KEY_KP_PAGE_UP, "9" }, { KEY_KP_INSERT, "0" }, { KEY_KP_DELETE, "." }
};

// Every other KEY_* types nothing.
static const uint8_t _silent[] = {
	KEY_CAPS_LOCK, KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
	KEY_PRINT_SCREEN, KEY_SCROLL_LOCK, KEY_PAUSE, KEY_INSERT, KEY_HOME, KEY_PAGE_UP, KEY_DELETE, KEY_END,
	KEY_PAGE_DOWN, KEY_RIGHT_ARROW, KEY_LEFT_ARROW, KEY_DOWN_ARROW, KEY_UP_ARROW, KEY_NUM_LOCK, KEY_LEFT_CTRL,
	KEY_LEFT_SHIFT, KEY_LEFT_ALT, KEY_LEFT_META, KEY_RIGHT_CTRL, KEY_RIGHT_SHIFT, KEY_RIGHT_ALT, KEY_RIGHT_META,
	KEY_MENU
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static uint32_t _failures;
static uint32_t _checks;

static input_device_t
report(uint8_t key, bool make, bool brk, uint8_t locks)
{
	return (input_device_t){
		.kind = INPUT_KIND_KEYBOARD, .key = key, .key_make = make, .key_break = brk, .locks = locks
	};
}

static void
expect(input_text_t *text, input_device_t device, char expected, const char *what)
{
	const char got = input_text_update(text, &device);

	_checks++;

	if (got != expected) {
		_failures++;

		printf("FAIL %s: key %02X make %d break %d locks %X shift %X: %02X, expected %02X\n", what, device.key,
		    device.key_make, device.key_break, device.locks, text->_shift, (uint8_t)got, (uint8_t)expected);
	}
}

static void
send(input_text_t *text, uint8_t key, bool make, bool brk)
{
	expect(text, report(key, make, brk, 0), 0, "a Shift types nothing");
}

static bool
listed(uint8_t key)
{
	for (size_t i = 0; i < COUNT(_typing); i++) {
		if (_typing[i].key == key) {
			return true;
		}
	}
	for (size_t i = 0; i < COUNT(_keypad); i++) {
		if (_keypad[i].key == key) {
			return true;
		}
	}

	return memchr(_silent, key, sizeof(_silent)) != NULL;
}

static char
wanted(uint8_t key, bool shift, uint8_t locks)
{
	for (size_t i = 0; i < COUNT(_typing); i++) {
		if (_typing[i].key == key) {
			const char plain = _typing[i].pair[0];

			// input.h: Caps Lock is for the letters, and Shift turns them back.
			if ((plain >= 'a') && (plain <= 'z') && ((locks & INPUT_LOCK_CAPS) != 0)) {
				shift = !shift;
			}

			return _typing[i].pair[shift ? 1 : 0];
		}
	}
	for (size_t i = 0; i < COUNT(_keypad); i++) {
		if (_keypad[i].key == key) {
			return ((locks & INPUT_LOCK_NUM) != 0) ? _keypad[i].pair[0] : 0;
		}
	}

	return 0;
}

static void
every_key(void)
{
	static const uint8_t shifts[][2] = {
		{ 0, 0 }, { KEY_LEFT_SHIFT, 0 }, { KEY_RIGHT_SHIFT, 0 }, { KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT }
	};

#define LISTED(name)                                                                                                    \
	_checks++;                                                                                                          \
	if (!listed(name)) {                                                                                                \
		_failures++;                                                                                                    \
		printf("FAIL %s is in no table of the test\n", #name);                                                          \
	}
	EVERY_KEY(LISTED)
#undef LISTED

	for (size_t s = 0; s < COUNT(shifts); s++) {
		for (uint8_t locks = 0; locks <= (INPUT_LOCK_CAPS | INPUT_LOCK_NUM | INPUT_LOCK_SCROLL); locks++) {
			for (uint32_t key = 0; key <= UINT8_MAX; key++) {
				input_text_t text = { 0 };

				for (size_t held = 0; held < 2; held++) {
					if (shifts[s][held] != 0) {
						send(&text, shifts[s][held], true, false);
					}
				}
				if ((key == KEY_LEFT_SHIFT) || (key == KEY_RIGHT_SHIFT)) {
					send(&text, key, true, false);
					continue;
				}

				expect(&text, report(key, true, false, locks), wanted(key, s != 0, locks), "every key");
				expect(&text, report(key, false, true, locks), 0, "a break");
				expect(&text, report(key, false, false, locks), 0, "no make");
			}
		}
	}
}

static void
orders(void)
{
	input_text_t text = { 0 };

	// Shift held over several fields: reports with nothing new between it and the key.
	send(&text, KEY_LEFT_SHIFT, true, false);
	for (uint32_t field = 0; field < 100; field++) {
		expect(&text, report(KEY_LEFT_SHIFT, false, false, 0), 0, "an idle field");
	}
	expect(&text, report(KEY_A, true, false, 0), 'A', "Shift held over fields");

	// A key held: one character each make.
	expect(&text, report(KEY_A, true, false, 0), 'A', "a second make");
	expect(&text, report(KEY_A, true, false, 0), 'A', "a third make");

	// Shift released before the key.
	send(&text, KEY_LEFT_SHIFT, false, true);
	expect(&text, report(KEY_A, true, false, 0), 'a', "a make after Shift's break");
	expect(&text, report(KEY_A, false, true, 0), 0, "the key's break");

	// Both Shifts: one is enough.
	send(&text, KEY_LEFT_SHIFT, true, false);
	send(&text, KEY_RIGHT_SHIFT, true, false);
	send(&text, KEY_LEFT_SHIFT, false, true);
	expect(&text, report(KEY_1, true, false, 0), '!', "the right Shift still down");
	send(&text, KEY_RIGHT_SHIFT, false, true);
	expect(&text, report(KEY_1, true, false, 0), '1', "both released");

	// A Shift that goes down and up in one report.
	send(&text, KEY_RIGHT_SHIFT, true, true);
	expect(&text, report(KEY_B, true, false, 0), 'b', "a tapped Shift");

	// The keyboard gone, and another device in its place, forget the Shift.
	send(&text, KEY_LEFT_SHIFT, true, false);
	_checks++;
	if ((input_text_update(&text, NULL) != 0) || (text._shift != 0)) {
		_failures++;
		printf("FAIL NULL keeps the Shift\n");
	}
	send(&text, KEY_LEFT_SHIFT, true, false);
	input_device_t pad = report(KEY_A, true, false, 0);
	pad.kind = INPUT_KIND_PAD;
	expect(&text, pad, 0, "a pad");
	expect(&text, report(KEY_C, true, false, 0), 'c', "after a pad");
}

int
main(int argc, char *argv[])
{
	every_key();
	orders();

	if ((argc > 1) && (strcmp(argv[1], "--control") == 0)) {
		input_text_t text = { 0 };

		expect(&text, report(KEY_A, true, false, 0), 'b', "the control");
	}

	printf("input_text_test: %u checks, %u failed\n", (unsigned)_checks, (unsigned)_failures);

	return (_failures != 0) ? 1 : 0;
}
