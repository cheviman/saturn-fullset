/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <smpc/peripheral.h>

#include <assert.h>
#include <string.h>

#include "smpc-internal.h"

// The two pad button bytes that every digital, analog, racing and keyboard format starts with.
#define BUTTON_BYTES 2

void
smpc_peripheral_analog_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_analog_t *analog)
{
        assert(peripheral != NULL);
        assert(analog != NULL);

        analog->connected = peripheral->connected;
        analog->port = peripheral->port;
        analog->type = peripheral->type;
        analog->size = peripheral->size;

        // Invert the button bytes so 1 = pressed; copy the axes and triggers as the SMPC reports
        // them (ST-169 section 3.3). Bytes past the peripheral's size are zero.
        for (int i = 0; i < (int)sizeof(analog->pressed.raw); i++) {
                if (i < peripheral->size) {
                        analog->pressed.raw[i] =
                            (i < BUTTON_BYTES) ? ~peripheral->data[i] : peripheral->data[i];
                        analog->previous.pressed.raw[i] =
                            (i < BUTTON_BYTES) ? ~peripheral->previous_data[i] :
                                peripheral->previous_data[i];
                } else {
                        analog->pressed.raw[i] = 0;
                        analog->previous.pressed.raw[i] = 0;
                }
        }

        const uint16_t now = (analog->pressed.raw[0] << 8) | analog->pressed.raw[1];
        const uint16_t before = (analog->previous.pressed.raw[0] << 8) |
            analog->previous.pressed.raw[1];

        analog->held.raw = (now & before) & PERIPHERAL_DIGITAL_ALL;
        analog->released.raw = (before & ~now) & PERIPHERAL_DIGITAL_ALL;

        analog->parent = peripheral->parent;
}

void
smpc_peripheral_analog_port(uint8_t port, smpc_peripheral_analog_t *analog)
{
        assert(analog != NULL);

        smpc_peripheral_analog_get(smpc_peripheral_raw_port(port)->peripheral, analog);
}

void
smpc_peripheral_digital_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_digital_t *digital)
{
        assert(peripheral != NULL);
        assert(digital != NULL);

        digital->connected = peripheral->connected;
        digital->port = peripheral->port;
        digital->type = peripheral->type;
        digital->size = peripheral->size;

        // The SMPC reports a pad button bit as 0 when pressed (ST-169 section 3.3); invert the two
        // button bytes and mask to the 13 buttons (PERIPHERAL_DIGITAL_ALL), the low 3 bits of the
        // second byte being extension data (ST-169 table 3.10).
        digital->pressed.raw =
            ~((peripheral->data[0] << 8) | peripheral->data[1]) & PERIPHERAL_DIGITAL_ALL;
        digital->previous.pressed.raw =
            ~((peripheral->previous_data[0] << 8) | peripheral->previous_data[1]) &
            PERIPHERAL_DIGITAL_ALL;

        // libyaul computed held as "pressed this frame" (diff & raw), against its name (#36).
        digital->held.raw = digital->pressed.raw & digital->previous.pressed.raw;
        digital->released.raw = digital->previous.pressed.raw & ~digital->pressed.raw;

        digital->parent = peripheral->parent;
}

void
smpc_peripheral_digital_port(uint8_t port, smpc_peripheral_digital_t *digital)
{
        assert(digital != NULL);

        smpc_peripheral_digital_get(smpc_peripheral_raw_port(port)->peripheral, digital);
}

void
smpc_peripheral_keyboard_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_keyboard_t *keyboard)
{
        assert(peripheral != NULL);
        assert(keyboard != NULL);

        keyboard->connected = peripheral->connected;
        keyboard->port = peripheral->port;
        keyboard->type = peripheral->type;
        keyboard->size = peripheral->size;

        // Invert the two button bytes (1 = pressed); copy the lock/make/break flag byte and the key
        // number as the SMPC reports them (ST-169 table 3.20). Bytes past the size are zero.
        for (int i = 0; i < (int)sizeof(keyboard->raw); i++) {
                if (i < peripheral->size) {
                        keyboard->raw[i] =
                            (i < BUTTON_BYTES) ? ~peripheral->data[i] : peripheral->data[i];
                } else {
                        keyboard->raw[i] = 0;
                }
        }
}

void
smpc_peripheral_keyboard_port(uint8_t port, smpc_peripheral_keyboard_t *keyboard)
{
        assert(keyboard != NULL);

        smpc_peripheral_keyboard_get(smpc_peripheral_raw_port(port)->peripheral, keyboard);
}

void
smpc_peripheral_mouse_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_mouse_t *mouse)
{
        assert(peripheral != NULL);
        assert(mouse != NULL);

        mouse->connected = peripheral->connected;
        mouse->port = peripheral->port;
        mouse->type = peripheral->type;
        mouse->size = peripheral->size;

        // The mouse's buttons and flags are already 1 when set (ST-169 table 3.16); copy them as the
        // SMPC reports them. Bytes past the size are zero.
        for (int i = 0; i < (int)sizeof(mouse->raw); i++) {
                mouse->raw[i] = (i < peripheral->size) ? peripheral->data[i] : 0;
        }
}

void
smpc_peripheral_mouse_port(uint8_t port, smpc_peripheral_mouse_t *mouse)
{
        assert(mouse != NULL);

        smpc_peripheral_mouse_get(smpc_peripheral_raw_port(port)->peripheral, mouse);
}

void
smpc_peripheral_racing_get(const smpc_peripheral_t *peripheral,
    smpc_peripheral_racing_t *racing)
{
        assert(peripheral != NULL);
        assert(racing != NULL);

        racing->connected = peripheral->connected;
        racing->port = peripheral->port;
        racing->type = peripheral->type;
        racing->size = peripheral->size;

        // Invert the two button bytes (1 = pressed); copy the wheel byte as the SMPC reports it
        // (WHEEL_LEFT/CENTER/RIGHT). Bytes past the size are zero.
        for (int i = 0; i < (int)sizeof(racing->raw); i++) {
                if (i < peripheral->size) {
                        racing->raw[i] =
                            (i < BUTTON_BYTES) ? ~peripheral->data[i] : peripheral->data[i];
                } else {
                        racing->raw[i] = 0;
                }
        }
}

void
smpc_peripheral_racing_port(uint8_t port, smpc_peripheral_racing_t *racing)
{
        assert(racing != NULL);

        smpc_peripheral_racing_get(smpc_peripheral_raw_port(port)->peripheral, racing);
}

const smpc_peripheral_port_t *
smpc_peripheral_raw_port(uint8_t port)
{
        assert((port == 1) || (port == 2));

        return &__smpc_peripheral_ports[(port - 1) & 1];
}
