/**
 *    Name:         input.c
 *    Description:  Unified input layer for all Saturn controllers, built on the SMPC peripheral driver.
 *    Version:      0.3.0
 *    Created:      18-11-2026
 *    Modified:     25-11-2026, 22-12-2026 (0.3.0: the list in the program's own storage with no multitap, #919)
 *    Author:       Sebastian Toyos
 */

#include <input.h>

#include <assert.h>
#include <string.h>
#include <sys/queue.h>

#include <cpu/intc.h>

/* Byte indices in smpc_peripheral_t::data, per device type. */
#define BYTE_BUTTONS_HI   0 /* High byte of pad buttons (ST-169 table 3.10). */
#define BYTE_BUTTONS_LO   1 /* Low byte of pad buttons (ST-169 table 3.10). */
#define BYTE_AX           2 /* Analog X axis (ST-169 table 3.11). */
#define BYTE_AY           3 /* Analog Y axis (ST-169 table 3.11). */
#define BYTE_AZ           4 /* Analog Z axis (ST-169 table 3.11). */
#define BYTE_3D_R         4 /* 3D Control Pad right trigger (libyaul/htmlsaturn). */
#define BYTE_3D_L         5 /* 3D Control Pad left trigger (libyaul/htmlsaturn). */
#define BYTE_BX           6 /* Mission Stick 6-axis X2 (Mission Stick bulletin table 2.1). */
#define BYTE_BY           7 /* Mission Stick 6-axis Y2 (Mission Stick bulletin table 2.1). */
#define BYTE_BZ           8 /* Mission Stick 6-axis Z2 (Mission Stick bulletin table 2.1). */
#define BYTE_WHEEL        2 /* Arcade Racer steering axis (Arcade Racer bulletin). */
#define BYTE_MOUSE_FLAGS  0 /* SATURN mouse flags (ST-169 table 3.16). */
#define BYTE_MOUSE_X      1 /* SATURN mouse X magnitude (ST-169 table 3.16). */
#define BYTE_MOUSE_Y      2 /* SATURN mouse Y magnitude (ST-169 table 3.16). */
#define BYTE_KEY_FLAGS    2 /* SATURN keyboard flags (ST-169 table 3.20). */
#define BYTE_KEY_NUMBER   3 /* SATURN keyboard key number (ST-169 table 3.20). */

/* Button masks. */
#define BUTTONS_MASK          0xFFF8U /* 13 buttons; low 3 bits of second byte are extension data (ST-169 table 3.10). */
#define MD3B_BUTTONS_MASK     0xFF00U /* Mega Drive 3-button pad (ST-169 table 3.14). */

/* MD 6-button second byte bits (ST-169 table 3.15). */
#define MD6B_MODE   0x80
#define MD6B_X      0x40
#define MD6B_Y      0x20
#define MD6B_Z      0x10

/* SATURN mouse flag bits (ST-169 table 3.16). */
#define MOUSE_Y_OVER  0x80
#define MOUSE_X_OVER  0x40
#define MOUSE_Y_SIGN  0x20
#define MOUSE_X_SIGN  0x10
#define MOUSE_START   0x08
#define MOUSE_MIDDLE  0x04
#define MOUSE_RIGHT   0x02
#define MOUSE_LEFT    0x01

/* SATURN keyboard flag bits (ST-169 table 3.20). */
#define KEY_FLAG_CAPS   0x40
#define KEY_FLAG_NUM    0x20
#define KEY_FLAG_SCROLL 0x10
#define KEY_FLAG_MAKE   0x08
#define KEY_FLAG_BREAK  0x01

/* The list of the most the two ports can take. SMPC_PERIPHERAL_NO_MULTITAP() (smpc/peripheral.h) gives the program's
 * own instead, and then the linker drops this one (#919) */
static input_device_t _devices_full[INPUT_DEVICES_MAX];

const __weak struct __input_devices_config __input_devices_config = { _devices_full, INPUT_DEVICES_MAX };

_Static_assert(sizeof(input_device_t) == (__INPUT_DEVICE_LONGWORDS * sizeof(uint32_t)),
	"__INPUT_DEVICE_LONGWORDS is input_device_t's size");

#define _devices ((input_device_t *)__input_devices_config.devices)

static uint8_t _count = 0;
static input_buttons_t _previous_held[MAX_PORTS][MAX_PERIPHERALS + 1];

static uint8_t
_read_byte(const smpc_peripheral_t *peripheral, uint8_t index)
{
	if (index < peripheral->size) {
		return peripheral->data[index];
	}
	return 0;
}

static input_buttons_t
pad_buttons(const smpc_peripheral_t *peripheral)
{
	uint8_t hi = _read_byte(peripheral, BYTE_BUTTONS_HI);
	uint8_t lo = _read_byte(peripheral, BYTE_BUTTONS_LO);
	return ~((hi << 8) | lo) & BUTTONS_MASK;
}

static void
_decode_device(input_device_t *device, const smpc_peripheral_t *peripheral, uint8_t port,
	uint8_t connector)
{
	memset(device, 0, sizeof(*device));
	device->port = port;
	device->connector = connector;
	device->id = peripheral->type;

	switch (peripheral->type) {
	case ID_DIGITAL:
		device->kind = INPUT_KIND_PAD;
		device->held = pad_buttons(peripheral);
		break;

	case ID_MD3B:
		device->kind = INPUT_KIND_MD_PAD;
		device->held = ~(_read_byte(peripheral, BYTE_BUTTONS_HI) << 8) & MD3B_BUTTONS_MASK;
		break;

	case ID_MD6B:
	{
		device->kind = INPUT_KIND_MD_PAD;
		device->held = ~(_read_byte(peripheral, BYTE_BUTTONS_HI) << 8) & MD3B_BUTTONS_MASK;
		uint8_t b1 = _read_byte(peripheral, BYTE_BUTTONS_LO);
		if (!(b1 & MD6B_MODE)) {
			device->held |= INPUT_MD_MODE;
		}
		if (!(b1 & MD6B_X)) {
			device->held |= INPUT_X;
		}
		if (!(b1 & MD6B_Y)) {
			device->held |= INPUT_Y;
		}
		if (!(b1 & MD6B_Z)) {
			device->held |= INPUT_Z;
		}
		break;
	}

	case ID_MISSION_STICK:
		device->kind = INPUT_KIND_ANALOG;
		device->held = pad_buttons(peripheral);
		device->axis[INPUT_AXIS_X] = _read_byte(peripheral, BYTE_AX);
		device->axis[INPUT_AXIS_Y] = _read_byte(peripheral, BYTE_AY);
		device->axis[INPUT_AXIS_Z] = _read_byte(peripheral, BYTE_AZ);
		break;

	case ID_MISSION_STICK_6AXIS:
		device->kind = INPUT_KIND_ANALOG;
		device->held = pad_buttons(peripheral);
		device->axis[INPUT_AXIS_X]  = _read_byte(peripheral, BYTE_AX);
		device->axis[INPUT_AXIS_Y]  = _read_byte(peripheral, BYTE_AY);
		device->axis[INPUT_AXIS_Z]  = _read_byte(peripheral, BYTE_AZ);
		device->axis[INPUT_AXIS_X2] = _read_byte(peripheral, BYTE_BX);
		device->axis[INPUT_AXIS_Y2] = _read_byte(peripheral, BYTE_BY);
		device->axis[INPUT_AXIS_Z2] = _read_byte(peripheral, BYTE_BZ);
		break;

	case ID_ANALOG:
		//? The 3D Control Pad's format is libyaul's and htmlsaturn's and in no manual read.
		device->kind = INPUT_KIND_ANALOG;
		device->held = pad_buttons(peripheral);
		device->axis[INPUT_AXIS_X] = _read_byte(peripheral, BYTE_AX);
		device->axis[INPUT_AXIS_Y] = _read_byte(peripheral, BYTE_AY);
		device->axis[INPUT_AXIS_R] = _read_byte(peripheral, BYTE_3D_R);
		device->axis[INPUT_AXIS_L] = _read_byte(peripheral, BYTE_3D_L);
		break;

	case ID_RACING:
		device->kind = INPUT_KIND_WHEEL;
		device->held = pad_buttons(peripheral);
		device->axis[INPUT_AXIS_X] = _read_byte(peripheral, BYTE_WHEEL);
		break;

	case ID_MOUSE:
	case ID_POINTER:
	{
		device->kind = INPUT_KIND_MOUSE;
		uint8_t b0 = _read_byte(peripheral, BYTE_MOUSE_FLAGS);
		device->mouse_y_over = (b0 & MOUSE_Y_OVER) != 0;
		device->mouse_x_over = (b0 & MOUSE_X_OVER) != 0;
		if (b0 & MOUSE_START) {
			device->held |= INPUT_START;
		}
		if (b0 & MOUSE_MIDDLE) {
			device->held |= INPUT_MOUSE_MIDDLE;
		}
		if (b0 & MOUSE_RIGHT) {
			device->held |= INPUT_MOUSE_RIGHT;
		}
		if (b0 & MOUSE_LEFT) {
			device->held |= INPUT_MOUSE_LEFT;
		}
		//? Which way is positive on the screen is not stated.
		int16_t x_val = _read_byte(peripheral, BYTE_MOUSE_X);
		int16_t y_val = _read_byte(peripheral, BYTE_MOUSE_Y);
		device->mouse_x = (b0 & MOUSE_X_SIGN) ? -x_val : x_val;
		device->mouse_y = (b0 & MOUSE_Y_SIGN) ? -y_val : y_val;
		break;
	}

	case ID_KEYBOARD:
	{
		device->kind = INPUT_KIND_KEYBOARD;
		device->held = pad_buttons(peripheral);
		uint8_t b2 = _read_byte(peripheral, BYTE_KEY_FLAGS);
		if (b2 & KEY_FLAG_CAPS) {
			device->locks |= INPUT_LOCK_CAPS;
		}
		if (b2 & KEY_FLAG_NUM) {
			device->locks |= INPUT_LOCK_NUM;
		}
		if (b2 & KEY_FLAG_SCROLL) {
			device->locks |= INPUT_LOCK_SCROLL;
		}
		device->key_make  = (b2 & KEY_FLAG_MAKE)  != 0;
		device->key_break = (b2 & KEY_FLAG_BREAK) != 0;
		device->key       = _read_byte(peripheral, BYTE_KEY_NUMBER);
		break;
	}

	default:
		device->kind = INPUT_KIND_UNKNOWN;
		break;
	}
}

// The Stunner on a port, from what the SMPC driver read at VBLANK-IN (#36).
static void
_decode_gun(input_device_t *device, const smpc_peripheral_gun_t *gun, uint8_t port)
{
	memset(device, 0, sizeof(*device));
	device->kind = INPUT_KIND_GUN;
	device->id = PORT_STATUS_STUNNER;
	device->port = port;
	device->held = (gun->trigger ? INPUT_TRIGGER : 0) | (gun->start ? INPUT_START : 0);
	device->gun_latched = gun->latched;
	device->gun_h = gun->hcnt;
	device->gun_v = gun->vcnt;
}

static void
_edges(input_device_t *device, uint8_t port, uint8_t connector,
	input_buttons_t next_held[MAX_PORTS][MAX_PERIPHERALS + 1])
{
	input_buttons_t prev = _previous_held[port - 1][connector];
	device->pressed  = device->held & ~prev;
	device->released = prev & ~device->held;
	next_held[port - 1][connector] = device->held;
	_count++;
}

static void
_append_device(input_device_t *device, const smpc_peripheral_t *peripheral, uint8_t port,
	uint8_t connector, input_buttons_t next_held[MAX_PORTS][MAX_PERIPHERALS + 1])
{
	// The parser keeps at most MAX_PERIPHERALS on a port, so both ports fit in INPUT_DEVICES_MAX; with no multitap,
	// one.
	assert(_count < __input_devices_config.count);

	_decode_device(device, peripheral, port, connector);
	_edges(device, port, connector, next_held);
}

void
input_init(void)
{
	smpc_peripheral_init();
	memset(_devices, 0, __input_devices_config.count * sizeof(input_device_t));
	_count = 0;
	memset(_previous_held, 0, sizeof(_previous_held));
}

bool
input_update(void)
{
	if (!smpc_peripheral_process()) {
		for (uint8_t i = 0; i < _count; i++) {
			_devices[i].pressed = 0;
			_devices[i].released = 0;
		}
		return false;
	}

	input_buttons_t next_held[MAX_PORTS][MAX_PERIPHERALS + 1];
	memset(next_held, 0, sizeof(next_held));
	_count = 0;

	for (uint8_t port = 1; port <= MAX_PORTS; port++) {
		const smpc_peripheral_port_t *port_info = smpc_peripheral_raw_port(port);
		if (!port_info || !port_info->peripheral) {
			continue;
		}

		const smpc_peripheral_t *peripheral = port_info->peripheral;
		const smpc_peripheral_gun_t *gun = smpc_peripheral_gun_get(port);

		if (gun != NULL) {
			// A port in SH-2 direct mode has no INTBACK data: its gun is the only device on it. VBLANK-IN's
			// handler rewrites the gun's state, so it is copied with that interrupt masked: the latch and
			// its counters come from one frame.
			const uint8_t level = cpu_intc_mask_get();
			cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
			const smpc_peripheral_gun_t snapshot = *gun;
			cpu_intc_mask_set(level);

			assert(_count < __input_devices_config.count);
			_decode_gun(&_devices[_count], &snapshot, port);
			_edges(&_devices[_count], port, 0, next_held);
		} else if (peripheral->connected > 0 && peripheral->capacity == 0) {
			_append_device(&_devices[_count], peripheral, port, 0, next_held);
		} else if (peripheral->capacity > 1) {
			const smpc_peripheral_t *child;
			TAILQ_FOREACH(child, &port_info->peripherals, peripherals) {
				if (!child->connected) {
					continue;
				}
				_append_device(&_devices[_count], child, port, child->port, next_held);
			}
		}
	}

	memcpy(_previous_held, next_held, sizeof(_previous_held));
	return true;
}

uint8_t
input_count(void)
{
	return _count;
}

const input_device_t *
input_get(uint8_t index)
{
	if (index >= _count) {
		return NULL;
	}
	return &_devices[index];
}

const input_device_t *
input_find(uint8_t port, uint8_t connector)
{
	for (uint8_t i = 0; i < _count; i++) {
		if (_devices[i].port == port && _devices[i].connector == connector) {
			return &_devices[i];
		}
	}
	return NULL;
}
