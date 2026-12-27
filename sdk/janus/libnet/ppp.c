/**
 *    Name:         ppp.c
 *    Description:  PPP over a line of bytes (#47): lwIP's, with its bytes to and from a net_serial_t
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    For a modem that has already called: from the moment the other end answers, the line is PPP's (RFC 1661), and it gives
 *    this end its address and the names' server (RFC 1332 and 1877). The call itself is the program's.
 *
 *    lwip_init() isn't called in this library (net.c), as it would start PPP and bring its 32 KB into every program: it is
 *    started here, with the first net_ppp_open().
 */

#include <string.h>

#include "lwip/netif.h"
#include "lwip/sys.h"
#include "netif/ppp/ppp_impl.h"
#include "netif/ppp/pppos.h"

#include "net-internal.h"

// Two of the largest packets with every byte escaped. A packet that finds no room is lost, as one on a bad line.
#define SEND_SIZE		4096
#define SEND_MASK		(SEND_SIZE - 1)

#define READ_SIZE		64

// PAP's lengths are a byte each (RFC 1334), and lwIP's CHAP answer has room for a name of 256.
#define TEXT_SIZE_MAX		255

// RFC 1662's flag, between two frames.
#define FRAME_FLAG		0x7E

static net_serial_t _serial;
static ppp_pcb *_ppp;
static struct netif _netif;
static net_ppp_state_t _state;
static bool _started;
// The session is over, and what it held is given back in the next turn: lwIP is still using it when it says so.
static bool _over;
// The program asked for it: the other end's goodbye to ours is an error to lwIP.
static bool _closing;

static uint8_t _send[SEND_SIZE];
static uint32_t _send_head;
static uint32_t _send_tail;

// PPP's numbers that must not repeat take it as one more thing to mix.
u32_t
sys_jiffies(void)
{
	return __net_ticks_get();
}

static u32_t
_output(ppp_pcb *ppp, const void *bytes, u32_t size, void *work)
{
	(void)ppp;
	(void)work;

	const uint8_t * const from = bytes;

	if ((SEND_SIZE - (_send_head - _send_tail)) < size) {
		return 0;
	}

	for (uint32_t i = 0; i < size; i++) {
		_send[(_send_head + i) & SEND_MASK] = from[i];
	}
	_send_head += size;

	return size;
}

static void
_status(ppp_pcb *ppp, int error, void *work)
{
	(void)ppp;
	(void)work;

	if (error == PPPERR_NONE) {
		_state = NET_PPP_UP;
		return;
	}

	if (_closing) {
		_state = NET_PPP_CLOSED;
	} else if (error == PPPERR_AUTHFAIL) {
		_state = NET_PPP_REFUSED;
	} else {
		_state = NET_PPP_LOST;
	}
	_over = true;
}

static void
_turn(void)
{
	uint8_t bytes[READ_SIZE];
	uint32_t size;

	while (!_over && ((size = _serial.read(_serial.work, bytes, sizeof(bytes))) > 0)) {
		pppos_input(_ppp, bytes, (int)size);
	}

	// The line says the call is over: the session ends now, not when the other end has been silent for long enough.
	if (!_over && !_closing && (_serial.gone != NULL) && _serial.gone(_serial.work)) {
		(void)ppp_close(_ppp, 1);
	}

	while (_send_head != _send_tail) {
		const uint32_t from = _send_tail & SEND_MASK;
		const uint32_t there = _send_head - _send_tail;
		const uint32_t until_end = SEND_SIZE - from;
		const uint32_t taken = _serial.write(_serial.work, &_send[from], (there < until_end) ? there : until_end);

		if (taken == 0) {
			break;
		}
		_send_tail += taken;
	}

	// Its last frame, the other's goodbye answered, leaves first.
	if (_over && (_send_head == _send_tail)) {
		(void)ppp_free(_ppp);
		_ppp = NULL;
		__net_ppp_turn = NULL;
	}
}

bool
net_ppp_open(const net_ppp_config_t *config)
{
	if ((config == NULL) || (config->serial == NULL) || (_ppp != NULL)) {
		return false;
	}
	if ((config->user != NULL) && ((strlen(config->user) > TEXT_SIZE_MAX) ||
	    ((config->password != NULL) && (strlen(config->password) > TEXT_SIZE_MAX)))) {
		return false;
	}

	__net_start();
	__net_random_mix(config->seed);
	if (!_started) {
		_started = true;
		(void)ppp_init();
	}

	_serial = *config->serial;
	// lwIP sends a flag before a frame only when the last one is some time old, and it takes the first for one that isn't.
	// The other end is waiting for a flag, or has the modem's last words: without this one it would lose the first request,
	// and the next is 6 seconds away.
	_send[0] = FRAME_FLAG;
	_send_head = 1;
	_send_tail = 0;
	_over = false;
	_closing = false;

	_ppp = pppos_create(&_netif, _output, _status, NULL);
	if (_ppp == NULL) {
		return false;
	}

	if (config->user != NULL) {
		// With PAP allowed the other end has the password for the asking, in clear: CHAP never sends it.
		const u8_t ways = config->allow_pap ? (PPPAUTHTYPE_CHAP | PPPAUTHTYPE_PAP) : PPPAUTHTYPE_CHAP;

		ppp_set_auth(_ppp, ways, config->user, (config->password == NULL) ? "" : config->password);
	}
	ppp_set_usepeerdns(_ppp, 1);
	ppp_set_default(_ppp);

	if (ppp_connect(_ppp, 0) != ERR_OK) {
		(void)ppp_free(_ppp);
		_ppp = NULL;
		return false;
	}

	_state = NET_PPP_CONNECTING;
	__net_ppp_turn = _turn;

	return true;
}

void
net_ppp_close(void)
{
	if ((_ppp != NULL) && !_over) {
		_closing = true;
		_state = NET_PPP_CONNECTING;
		(void)ppp_close(_ppp, 0);
	}
}

net_ppp_state_t
net_ppp_state_get(void)
{
	// Until what the session held is given back net_ppp_open() would refuse.
	return ((_ppp != NULL) && _over) ? NET_PPP_CONNECTING : _state;
}
