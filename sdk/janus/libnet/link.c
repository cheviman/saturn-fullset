/**
 *    Name:         link.c
 *    Description:  The link (#47): two machines joined by a serial line, as an interface of lwIP's. IP packets in frames
 *                  with a CRC, and a greeting by which each end takes its address and knows the other is there
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A frame is HDLC's as PPP takes it (RFC 1662): 7EH, the bytes, two of CRC with the low one first, 7EH, where a
 *    7EH or a 7DH among them goes as 7DH and the byte exclusive-or 20H. The first byte says what the frame is:
 *
 *        01H   greeting: the version, the address this end has already (1, 2, or 0 for none), its number (4 bytes) and the
 *              number it heard from the other, or 0
 *        02H   an IP packet
 *
 *    A damaged frame is thrown away and nobody is told: a datagram is lost, and a stream's bytes are sent again by TCP,
 *    which is what counts them. So the link has no acknowledgements of its own, which would only repeat TCP's.
 *
 *    Each end greets four times a second until both have heard each other, and once a second from then on. The numbers
 *    decide the addresses: the lower one is 10.0.0.1, unless one end says that it has one already: the other was started
 *    again, and this one's sockets are bound to its address. An end that asked for an address takes 1 or FFFFFFFFH, which are
 *    never drawn. Two equal numbers are an echo, a line joined to itself, or two ends that asked for the same: the link
 *    doesn't come up with them, and one drawn is drawn again.
 */

#include <stddef.h>
#include <string.h>

#include "lwip/ip4.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"

#include "net-internal.h"

#define FRAME_FLAG		0x7E
#define FRAME_ESCAPE		0x7D
#define FRAME_ESCAPED		0x20

#define FRAME_GREETING		0x01
#define FRAME_PACKET		0x02

#define GREETING_VERSION	1
#define GREETING_SIZE		11	// the kind, the version, the address and the two numbers
#define GREETING_END		2
#define GREETING_NUMBER		3
#define GREETING_HEARD		7

#define CRC_SIZE		2
// RFC 1662's FCS-16: X.25's polynomial reflected, from all ones, and the value a whole frame gives with its own CRC.
#define CRC_START		0xFFFF
#define CRC_GOOD		0xF0B8

#define FRAME_SIZE_MAX		(1 + NET_LINK_MTU + CRC_SIZE)

// The bytes of the frames on their way: a stream's window whole, with every byte escaped in one packet of the four.
#define SEND_SIZE		4096
#define SEND_MASK		(SEND_SIZE - 1)

#define READ_SIZE		64

#define NUMBER_FIRST		1U
#define NUMBER_SECOND		0xFFFFFFFFU

#define GREET_DOWN_MS		250U
#define GREET_UP_MS		1000U
#define SILENCE_MS		3000U

static net_link_config_t _config;
static bool _open;
static bool _up;
static struct netif _netif;
static net_link_counts_t _counts;

static uint32_t _number;
static uint32_t _heard;
// net_link_end_t: what each has, or asked for.
static uint8_t _end;
static uint8_t _heard_end;
static uint32_t _greeted_ms;
static uint32_t _heard_ms;

static uint8_t _send[SEND_SIZE];
static uint32_t _send_head;
static uint32_t _send_tail;

static uint8_t _frame[FRAME_SIZE_MAX];
static uint32_t _frame_size;
static uint16_t _frame_crc;
static bool _frame_escaped;
// From the line's first byte, or after too long a frame, until the next flag.
static bool _frame_lost;

// A nibble at a time: 16 entries for the 256 of a byte at a time, whose cache misses cost more than the second step.
static const uint16_t _crc_table[16] = {
	0x0000, 0x1081, 0x2102, 0x3183, 0x4204, 0x5285, 0x6306, 0x7387,
	0x8408, 0x9489, 0xA50A, 0xB58B, 0xC60C, 0xD68D, 0xE70E, 0xF78F
};

static inline uint16_t
_crc_next(uint16_t crc, uint8_t byte)
{
	crc = (uint16_t)((crc >> 4) ^ _crc_table[(crc ^ byte) & 15]);

	return (uint16_t)((crc >> 4) ^ _crc_table[(crc ^ (byte >> 4)) & 15]);
}

static uint32_t
_big_get(const uint8_t *bytes)
{
	return (((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3]);
}

static void
_big_put(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)(value >> 24);
	bytes[1] = (uint8_t)(value >> 16);
	bytes[2] = (uint8_t)(value >> 8);
	bytes[3] = (uint8_t)value;
}

static void
_send_drain(void)
{
	while (_send_head != _send_tail) {
		const uint32_t from = _send_tail & SEND_MASK;
		const uint32_t there = _send_head - _send_tail;
		const uint32_t until_end = SEND_SIZE - from;
		const uint32_t taken = _config.serial->write(_config.serial->work, &_send[from],
		    (there < until_end) ? there : until_end);

		if (taken == 0) {
			break;
		}
		_send_tail += taken;
	}
}

typedef struct writer {
	uint32_t head;
	uint16_t crc;
	bool full;
} writer_t;

static inline void
_write_plain(writer_t *w, uint8_t byte)
{
	if ((w->head - _send_tail) == SEND_SIZE) {
		w->full = true;
		return;
	}

	_send[w->head & SEND_MASK] = byte;
	w->head++;
}

static void
_write_escaped(writer_t *w, uint8_t byte)
{
	if ((byte == FRAME_FLAG) || (byte == FRAME_ESCAPE)) {
		_write_plain(w, FRAME_ESCAPE);
		byte ^= FRAME_ESCAPED;
	}
	_write_plain(w, byte);
}

static void
_write_bytes(writer_t *w, const uint8_t *bytes, uint32_t size)
{
	for (uint32_t i = 0; i < size; i++) {
		w->crc = _crc_next(w->crc, bytes[i]);
		_write_escaped(w, bytes[i]);
	}
}

// The flag at the start ends what noise left on a line at rest.
static void
_frame_begin(writer_t *w)
{
	w->head = _send_head;
	w->crc = CRC_START;
	w->full = false;
	_write_plain(w, FRAME_FLAG);
}

// Whole or not at all.
static bool
_frame_end(writer_t *w)
{
	const uint16_t crc = (uint16_t)~w->crc;

	_write_escaped(w, (uint8_t)crc);
	_write_escaped(w, (uint8_t)(crc >> 8));
	_write_plain(w, FRAME_FLAG);

	if (w->full) {
		_counts.full++;
		return false;
	}

	_send_head = w->head;
	_counts.sent++;
	_send_drain();

	return true;
}

static void
_greet(uint32_t now)
{
	uint8_t bytes[GREETING_SIZE] = {FRAME_GREETING, GREETING_VERSION, _end};
	writer_t w;

	_big_put(&bytes[GREETING_NUMBER], _number);
	_big_put(&bytes[GREETING_HEARD], _heard);

	_frame_begin(&w);
	_write_bytes(&w, bytes, sizeof(bytes));
	(void)_frame_end(&w);

	_greeted_ms = now;
}

static void
_number_draw(void)
{
	__net_random_mix(__net_ticks_get());

	do {
		_number = __net_random();
	} while ((_number == 0) || (_number == NUMBER_FIRST) || (_number == NUMBER_SECOND));
}

static void
_down(void)
{
	_up = false;
	netif_set_link_down(&_netif);
}

// Each end works it out from the same four values, and comes to the opposite.
static bool
_first_get(void)
{
	if (_end != _heard_end) {
		return ((_end == NET_LINK_END_FIRST) || (_heard_end == NET_LINK_END_SECOND));
	}

	return (_number < _heard);
}

static void
_greeting_take(const uint8_t *bytes, uint32_t now)
{
	const uint32_t number = _big_get(&bytes[GREETING_NUMBER]);
	const uint32_t heard = _big_get(&bytes[GREETING_HEARD]);

	if ((bytes[1] != GREETING_VERSION) || (number == 0)) {
		return;
	}

	if (number == _number) {
		if (_config.end == NET_LINK_END_AUTO) {
			_number_draw();
			_heard = 0;
		}
		return;
	}

	if (number != _heard) {
		// The other end is another one, or the same started again: its connections are gone.
		_heard = number;
		if (_up) {
			_down();
		}
		_greet(now);
	}

	_heard_end = bytes[GREETING_END];

	if (!_up && (heard == _number)) {
		ip4_addr_t address;
		ip4_addr_t peer;
		ip4_addr_t mask;
		const bool first = _first_get();

		ip4_addr_set_u32(&address, lwip_htonl(first ? NET_LINK_ADDRESS_FIRST : NET_LINK_ADDRESS_SECOND));
		ip4_addr_set_u32(&peer, lwip_htonl(first ? NET_LINK_ADDRESS_SECOND : NET_LINK_ADDRESS_FIRST));
		ip4_addr_set_u32(&mask, lwip_htonl(NET_ADDRESS(255, 255, 255, 252)));

		netif_set_addr(&_netif, &address, &mask, &peer);
		_end = first ? NET_LINK_END_FIRST : NET_LINK_END_SECOND;
		_up = true;
		netif_set_link_up(&_netif);
		// So that the other end needn't wait for the next one.
		_greet(now);
	}
}

static void
_frame_take(uint32_t now)
{
	const uint32_t size = _frame_size - CRC_SIZE;

	_counts.received++;
	_heard_ms = now;

	if ((_frame[0] == FRAME_GREETING) && (size == GREETING_SIZE)) {
		_greeting_take(_frame, now);
		return;
	}
	if ((_frame[0] != FRAME_PACKET) || !_up || (size < 2)) {
		return;
	}

	struct pbuf * const p = pbuf_alloc(PBUF_RAW, (u16_t)(size - 1), PBUF_POOL);

	if (p == NULL) {
		return;
	}

	(void)pbuf_take(p, &_frame[1], (u16_t)(size - 1));

	if (_netif.input(p, &_netif) != ERR_OK) {
		(void)pbuf_free(p);
	}
}

static void
_byte_take(uint8_t byte, uint32_t now)
{
	if (byte == FRAME_FLAG) {
		// Two flags with nothing between them end one frame and begin the next.
		if ((_frame_size > 0) || _frame_escaped) {
			if (!_frame_escaped && (_frame_size > CRC_SIZE) && (_frame_crc == CRC_GOOD)) {
				_frame_take(now);
			} else {
				_counts.damaged++;
			}
		}
		_frame_size = 0;
		_frame_crc = CRC_START;
		_frame_escaped = false;
		_frame_lost = false;
		return;
	}

	if (_frame_lost) {
		return;
	}
	if (byte == FRAME_ESCAPE) {
		_frame_escaped = true;
		return;
	}
	if (_frame_escaped) {
		_frame_escaped = false;
		byte ^= FRAME_ESCAPED;
	}

	if (_frame_size == sizeof(_frame)) {
		_counts.damaged++;
		_frame_size = 0;
		_frame_lost = true;
		return;
	}

	_frame[_frame_size] = byte;
	_frame_size++;
	_frame_crc = _crc_next(_frame_crc, byte);
}

static void
_turn(void)
{
	const uint32_t now = __net_ms_get();
	uint8_t bytes[READ_SIZE];
	uint32_t count;

	while ((count = _config.serial->read(_config.serial->work, bytes, sizeof(bytes))) > 0) {
		for (uint32_t i = 0; i < count; i++) {
			_byte_take(bytes[i], now);
		}
	}

	if (_up && ((now - _heard_ms) >= SILENCE_MS)) {
		_heard = 0;
		_down();
	}
	if ((now - _greeted_ms) >= (_up ? GREET_UP_MS : GREET_DOWN_MS)) {
		_greet(now);
	}

	_send_drain();
}

static uint32_t
_peer_get(void)
{
	return _up ? ip4_addr_get_u32(netif_ip4_gw(&_netif)) : 0;
}

static err_t
_output(struct netif *netif, struct pbuf *p, const ip4_addr_t *address)
{
	writer_t w;

	LWIP_UNUSED_ARG(netif);
	LWIP_UNUSED_ARG(address);

	if (!_up) {
		return ERR_CONN;
	}
	if (p->tot_len > NET_LINK_MTU) {
		return ERR_BUF;
	}

	static const uint8_t kind = FRAME_PACKET;

	_send_drain();
	_frame_begin(&w);
	_write_bytes(&w, &kind, sizeof(kind));
	for (const struct pbuf *piece = p; piece != NULL; piece = piece->next) {
		_write_bytes(&w, piece->payload, piece->len);
	}

	return _frame_end(&w) ? ERR_OK : ERR_MEM;
}

static err_t
_netif_init(struct netif *netif)
{
	netif->name[0] = 's';
	netif->name[1] = 'l';
	netif->mtu = NET_LINK_MTU;
	netif->output = _output;

	return ERR_OK;
}

bool
net_link_open(const net_link_config_t *config)
{
	if ((config == NULL) || (config->serial == NULL)) {
		return false;
	}

	net_link_close();
	__net_start();

	_config = *config;
	(void)memset(&_counts, 0, sizeof(_counts));
	_send_head = 0;
	_send_tail = 0;
	_frame_size = 0;
	_frame_escaped = false;
	_frame_lost = true;
	_heard = 0;
	_end = (uint8_t)config->end;
	_heard_end = NET_LINK_END_AUTO;

	__net_random_mix(config->seed);
	switch (config->end) {
	case NET_LINK_END_FIRST:
		_number = NUMBER_FIRST;
		break;
	case NET_LINK_END_SECOND:
		_number = NUMBER_SECOND;
		break;
	default:
		_number_draw();
		break;
	}

	if (netif_add(&_netif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4, NULL, _netif_init, ip4_input) == NULL) {
		return false;
	}
	netif_set_default(&_netif);
	netif_set_up(&_netif);

	_open = true;
	__net_link_turn = _turn;
	__net_link_peer_get = _peer_get;
	_greet(__net_ms_get());

	return true;
}

void
net_link_close(void)
{
	if (!_open) {
		return;
	}

	_open = false;
	_up = false;
	__net_link_turn = NULL;
	__net_link_peer_get = NULL;
	netif_remove(&_netif);
}

bool
net_link_up(void)
{
	return _up;
}

net_link_end_t
net_link_end_get(void)
{
	return (net_link_end_t)_end;
}

void
net_link_counts_get(net_link_counts_t *counts)
{
	*counts = _counts;
}
