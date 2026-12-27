/**
 *    Name:         isp.c
 *    Description:  The other end of a call in the check of libnet's PPP (#47): what a provider does. It asks for a user and a
 *                  password, gives an address and a server of names, and answers that server's questions
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    lwIP's own PPP server, which the library doesn't have (PPP_SERVER is the check's). So both ends are lwIP's: what a
 *    provider of another make does isn't seen here. Its line is read by net_test.c, which knows a frame by itself.
 */

#include <string.h>

#include <netinet/in.h>
#include <sys/socket.h>

#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "netif/ppp/ppp_impl.h"
#include "netif/ppp/pppos.h"

#include "isp.h"
#include "net-internal.h"

#define DNS_PORT		53
#define DNS_HEADER		12
#define DNS_ANSWER		16

static const end_host_t *_host;
static ppp_pcb *_ppp;
static struct netif _netif;
static bool _up;
static uint8_t _send[8192];
static uint32_t _send_head;
static uint32_t _send_tail;

static u32_t
_output(ppp_pcb *ppp, const void *bytes, u32_t size, void *work)
{
	(void)ppp;
	(void)work;
	if ((sizeof(_send) - (_send_head - _send_tail)) < size) {
		return 0;
	}
	for (uint32_t i = 0; i < size; i++) {
		_send[(_send_head++) % sizeof(_send)] = ((const uint8_t *)bytes)[i];
	}

	return size;
}

static void
_status(ppp_pcb *ppp, int error, void *work)
{
	(void)ppp;
	(void)work;
	_up = (error == PPPERR_NONE);
}

static void
_turn(void)
{
	uint8_t bytes[64];
	uint32_t size;

	while ((size = _host->read(_host->work, bytes, sizeof(bytes))) > 0) {
		pppos_input(_ppp, bytes, (int)size);
	}
	while ((_send_head != _send_tail) && (_host->write(_host->work, &_send[_send_tail % sizeof(_send)], 1) == 1)) {
		_send_tail++;
	}
}

bool
isp_open(const end_host_t *host, isp_ask_t ask)
{
	ip4_addr_t address;

	_host = host;
	__net_start();
	__net_random_mix(host->seed);
	(void)ppp_init();
	_ppp = pppos_create(&_netif, _output, _status, NULL);
	if (_ppp == NULL) {
		return false;
	}

	ip4_addr_set_u32(&address, htonl(ISP_ADDRESS));
	ppp_set_ipcp_ouraddr(_ppp, &address);
	ppp_set_ipcp_dnsaddr(_ppp, 0, &address);
	ip4_addr_set_u32(&address, htonl(ISP_CALLER_ADDRESS));
	ppp_set_ipcp_hisaddr(_ppp, &address);
	if (ask != ISP_ASKS_NOTHING) {
		ppp_set_auth(_ppp, (ask == ISP_ASKS_PAP) ? PPPAUTHTYPE_PAP : PPPAUTHTYPE_CHAP, ISP_USER, ISP_PASSWORD);
		ppp_set_auth_required(_ppp, 1);
	}
	ppp_set_silent(_ppp, 1);
	__net_ppp_turn = _turn;
	// As ppp.c does, and for the same.
	_send[_send_head++] = 0x7E;

	return (ppp_listen(_ppp) == ERR_OK);
}

bool
isp_up(void)
{
	return _up;
}

bool
isp_close(void)
{
	(void)ppp_close(_ppp, 1);
	if (ppp_free(_ppp) != ERR_OK) {
		return false;
	}
	_ppp = NULL;
	__net_ppp_turn = NULL;
	_send_head = 0;
	_send_tail = 0;
	_up = false;

	return true;
}

void
isp_raw_open(const end_host_t *host)
{
	_host = host;
	_send_head = 0;
	_send_tail = 0;
}

void
isp_raw_turn(void)
{
	uint8_t bytes[64];

	while (_host->read(_host->work, bytes, sizeof(bytes)) > 0) {
	}
	while ((_send_head != _send_tail) && (_host->write(_host->work, &_send[_send_tail % sizeof(_send)], 1) == 1)) {
		_send_tail++;
	}
}

static uint16_t
_byte_send(uint16_t crc, uint8_t byte)
{
	crc ^= byte;
	for (int i = 0; i < 8; i++) {
		crc = (uint16_t)((crc >> 1) ^ (((crc & 1) != 0) ? 0x8408 : 0));
	}
	if ((byte < 0x20) || (byte == 0x7D) || (byte == 0x7E)) {
		_send[(_send_head++) % sizeof(_send)] = 0x7D;
		byte ^= 0x20;
	}
	_send[(_send_head++) % sizeof(_send)] = byte;

	return crc;
}

// RFC 1662's frame. It is queued whole behind what is waiting, so it never cuts one of lwIP's.
void
isp_frame_send(uint16_t protocol, const uint8_t *bytes, uint32_t size)
{
	const uint8_t head[4] = {0xFF, 0x03, (uint8_t)(protocol >> 8), (uint8_t)protocol};
	uint16_t crc = 0xFFFF;

	_send[(_send_head++) % sizeof(_send)] = 0x7E;
	for (uint32_t i = 0; i < sizeof(head); i++) {
		crc = _byte_send(crc, head[i]);
	}
	for (uint32_t i = 0; i < size; i++) {
		crc = _byte_send(crc, bytes[i]);
	}
	crc ^= 0xFFFF;
	(void)_byte_send(0, (uint8_t)crc);
	(void)_byte_send(0, (uint8_t)(crc >> 8));
	_send[(_send_head++) % sizeof(_send)] = 0x7E;
}

uint32_t
isp_heap_left(void)
{
	struct pbuf *taken = NULL;
	struct pbuf *p;
	uint32_t count = 0;

	while ((p = pbuf_alloc(PBUF_RAW, 64, PBUF_RAM)) != NULL) {
		p->next = taken;
		taken = p;
		count++;
	}
	while (taken != NULL) {
		p = taken;
		taken = p->next;
		p->next = NULL;
		(void)pbuf_free(p);
	}

	return count;
}

// One name, whatever is asked: RFC 1035's answer is the question with a count changed and the address after it.
void
isp_names_answer(int fd)
{
	uint8_t bytes[256];
	struct sockaddr_in from;
	socklen_t length = sizeof(from);
	const ssize_t size = recvfrom(fd, bytes, sizeof(bytes) - DNS_ANSWER, MSG_DONTWAIT, (struct sockaddr *)&from, &length);
	const uint8_t answer[DNS_ANSWER] = {0xC0, DNS_HEADER, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4,
	    (uint8_t)(ISP_ADDRESS >> 24), (uint8_t)(ISP_ADDRESS >> 16), (uint8_t)(ISP_ADDRESS >> 8), (uint8_t)ISP_ADDRESS};

	if (size < DNS_HEADER) {
		return;
	}
	bytes[2] = 0x81;
	bytes[3] = 0x80;
	bytes[7] = 1;
	memcpy(&bytes[size], answer, sizeof(answer));
	(void)sendto(fd, bytes, (size_t)size + sizeof(answer), 0, (const struct sockaddr *)&from, length);
}
