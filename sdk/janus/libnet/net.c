/**
 *    Name:         net.c
 *    Description:  libnet's start, its turn and its random numbers (#47)
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "lwip/dns.h"
#include "lwip/ip.h"
#include "lwip/mem.h"
#include "lwip/memp.h"
#include "lwip/netif.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/sys.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"

#include "net-internal.h"

void (*__net_link_turn)(void);
void (*__net_modem_turn)(void);
void (*__net_ppp_turn)(void);
uint32_t (*__net_link_peer_get)(void);

static bool _started;
static net_wait_t _wait;
static void *_wait_work;
static uint32_t _random_state;

// lwIP's clock.
u32_t
sys_now(void)
{
	return __net_ms_get();
}

// xorshift32 (G. Marsaglia, "Xorshift RNGs", 2003): for the first sequence numbers, the local ports and the link's
// numbers, none of them a secret.
uint32_t
__net_random(void)
{
	uint32_t x = _random_state;

	if (x == 0) {
		x = 0x9E3779B9U ^ __net_ticks_get();
		x = (x == 0) ? 1 : x;
	}

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	_random_state = x;

	return x;
}

void
__net_random_mix(uint32_t value)
{
	_random_state = __net_random() ^ value;
	(void)__net_random();
}

void
__net_start(void)
{
	if (_started) {
		return;
	}

	_started = true;
	// lwip_init()'s own calls less ppp_init(), which would bring PPP into every program that opens a socket: ppp.c makes it.
	mem_init();
	memp_init();
	netif_init();
	udp_init();
	tcp_init();
	dns_init();
	sys_timeouts_init();
}

void
net_poll(void)
{
	__net_start();

	if (__net_link_turn != NULL) {
		__net_link_turn();
	}
	if (__net_modem_turn != NULL) {
		__net_modem_turn();
	}
	if (__net_ppp_turn != NULL) {
		__net_ppp_turn();
	}

	netif_poll_all();
	sys_check_timeouts();
}

void
net_wait_set(net_wait_t wait, void *work)
{
	_wait = wait;
	_wait_work = work;
}

void
__net_wait(void)
{
	net_poll();

	if (_wait != NULL) {
		_wait(_wait_work);
	}
}
