/**
 *    Name:         socket.c
 *    Description:  POSIX's sockets over lwIP's callbacks (#47): a table of a fixed size, non-blocking or waiting in
 *                  net_poll(), poll() and select(), with no thread
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    lwIP's own sockets need a thread of its own and semaphores. Here lwIP calls the functions at the top of this file
 *    from net_poll(), which only write down what happened in the socket, and the POSIX calls below read it. So a call
 *    never finds a socket half changed, and a call that waits is a loop: is it there? net_poll(). is it there?
 *
 *    The errors are POSIX's for each call (POSIX.1-2017, XSH) and, where it leaves a choice, Linux's, which is what the
 *    programs written for one expect.
 */

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

#include "lwip/ip4.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"

#include "net-internal.h"

// The datagrams a socket holds unread. One more is lost, as on any system.
#define DATAGRAMS_MAX		8

#define DATAGRAM_HEADERS	(20 + 8)	// IPv4's with no options, and UDP's
#define DATAGRAM_SIZE_MAX	(65535 - DATAGRAM_HEADERS)

#define WAIT_FOREVER		0

typedef enum kind {
	KIND_FREE,
	KIND_STREAM,
	KIND_LISTENER,
	// A connection of a listener that accept() hasn't given yet: no descriptor reaches it.
	KIND_PENDING,
	KIND_DATAGRAM
} kind_t;

typedef struct datagram {
	struct pbuf *bytes;
	ip4_addr_t address;
	uint16_t port;
} datagram_t;

typedef struct net_socket {
	uint8_t kind;
	bool nonblock;
	bool connecting;
	bool connected;		// Once, a stream; now, a datagram's connect()
	bool ended;		// The other end sends no more
	bool read_shut;
	bool write_shut;
	bool broadcast;
	bool abort;		// SO_LINGER with 0 seconds: close() resets the connection
	int error;		// SO_ERROR
	uint32_t receive_ms;	// SO_RCVTIMEO and SO_SNDTIMEO, WAIT_FOREVER for none
	uint32_t send_ms;

	// NULL once lwIP has let go of the connection.
	struct tcp_pcb *tcp;
	struct udp_pcb *udp;

	// A stream: what came and wasn't read, from offset on.
	struct pbuf *bytes;
	uint16_t offset;

	// KIND_PENDING: its listener, and its turn among the listener's.
	struct net_socket *listener;
	uint32_t order;

	datagram_t datagrams[DATAGRAMS_MAX];
	uint8_t datagrams_first;
	uint8_t datagrams_count;
} net_socket_t;

static net_socket_t _sockets[NET_SOCKETS_MAX];
static uint32_t _order;

static net_socket_t *
_socket_new(kind_t kind)
{
	for (uint32_t i = 0; i < NET_SOCKETS_MAX; i++) {
		net_socket_t * const s = &_sockets[i];

		if (s->kind == KIND_FREE) {
			(void)memset(s, 0, sizeof(*s));
			s->kind = kind;
			return s;
		}
	}

	return NULL;
}

static net_socket_t *
_socket_get(int fd)
{
	if ((fd >= NET_DESCRIPTOR_FIRST) && (fd < (NET_DESCRIPTOR_FIRST + NET_SOCKETS_MAX))) {
		net_socket_t * const s = &_sockets[fd - NET_DESCRIPTOR_FIRST];

		if ((s->kind != KIND_FREE) && (s->kind != KIND_PENDING)) {
			return s;
		}
	}

	errno = EBADF;

	return NULL;
}

static int
_descriptor(const net_socket_t *s)
{
	return (NET_DESCRIPTOR_FIRST + (int)(s - _sockets));
}

static int
_fail(int error)
{
	errno = error;

	return -1;
}

static int
_errno_of(err_t error)
{
	switch (error) {
	case ERR_OK:
		return 0;
	case ERR_MEM:
	case ERR_BUF:
		return ENOBUFS;
	case ERR_RTE:
	case ERR_IF:
		return ENETUNREACH;
	case ERR_USE:
		return EADDRINUSE;
	case ERR_ISCONN:
		return EISCONN;
	case ERR_CONN:
	case ERR_CLSD:
		return ENOTCONN;
	case ERR_ABRT:
	case ERR_TIMEOUT:
		return ETIMEDOUT;
	case ERR_RST:
		return ECONNRESET;
	default:
		return EINVAL;
	}
}

// lwIP goes on with the connection by itself, the last bytes and the close, and calls nobody.
static void
_tcp_detach(net_socket_t *s)
{
	struct tcp_pcb * const tcp = s->tcp;

	s->tcp = NULL;

	if (tcp != NULL) {
		tcp_arg(tcp, NULL);
		if (s->kind != KIND_LISTENER) {
			tcp_recv(tcp, NULL);
			tcp_err(tcp, NULL);
		}
	}
}

static err_t
_tcp_received(void *arg, struct tcp_pcb *tcp, struct pbuf *bytes, err_t error)
{
	net_socket_t * const s = arg;

	LWIP_UNUSED_ARG(error);

	if (bytes == NULL) {
		s->ended = true;
		// Both ways closed: lwIP frees the connection when its last wait ends, and doesn't say so.
		if (s->write_shut) {
			_tcp_detach(s);
		}
		return ERR_OK;
	}

	if (s->read_shut) {
		tcp_recved(tcp, bytes->tot_len);
		(void)pbuf_free(bytes);
		return ERR_OK;
	}

	if (s->bytes == NULL) {
		s->bytes = bytes;
		s->offset = 0;
	} else {
		pbuf_cat(s->bytes, bytes);
	}

	return ERR_OK;
}

// lwIP has already freed the connection.
static void
_tcp_failed(void *arg, err_t error)
{
	net_socket_t * const s = arg;

	s->tcp = NULL;
	s->ended = true;

	// Nobody has seen it: accept() never gives it.
	if (s->kind == KIND_PENDING) {
		if (s->bytes != NULL) {
			(void)pbuf_free(s->bytes);
		}
		s->kind = KIND_FREE;
		return;
	}

	if (s->connecting) {
		s->error = (error == ERR_RST) ? ECONNREFUSED : ETIMEDOUT;
	} else if (error != ERR_CLSD) {
		s->error = _errno_of(error);
	}

	s->connecting = false;
}

static err_t
_tcp_connected(void *arg, struct tcp_pcb *tcp, err_t error)
{
	net_socket_t * const s = arg;

	LWIP_UNUSED_ARG(tcp);
	LWIP_UNUSED_ARG(error);

	s->connecting = false;
	s->connected = true;

	return ERR_OK;
}

static void
_tcp_attach(net_socket_t *s, struct tcp_pcb *tcp)
{
	s->tcp = tcp;
	tcp_arg(tcp, s);
	tcp_recv(tcp, _tcp_received);
	tcp_err(tcp, _tcp_failed);
}

// The connection takes its place in the table here and not in accept(): what it sends before it is accepted needs one.
static err_t
_tcp_accepted(void *arg, struct tcp_pcb *tcp, err_t error)
{
	net_socket_t * const listener = arg;

	if ((tcp == NULL) || (error != ERR_OK) || (listener == NULL)) {
		return ERR_VAL;
	}

	net_socket_t * const s = _socket_new(KIND_PENDING);

	if (s == NULL) {
		// lwIP resets it.
		return ERR_MEM;
	}

	s->connected = true;
	s->listener = listener;
	s->order = _order++;
	_tcp_attach(s, tcp);
	tcp_backlog_delayed(tcp);

	return ERR_OK;
}

static void
_udp_received(void *arg, struct udp_pcb *udp, struct pbuf *bytes, const ip_addr_t *address, u16_t port)
{
	net_socket_t * const s = arg;

	LWIP_UNUSED_ARG(udp);

	if ((s->datagrams_count == DATAGRAMS_MAX) || s->read_shut) {
		(void)pbuf_free(bytes);
		return;
	}

	datagram_t * const d = &s->datagrams[(s->datagrams_first + s->datagrams_count) % DATAGRAMS_MAX];

	d->bytes = bytes;
	ip4_addr_copy(d->address, *address);
	d->port = port;
	s->datagrams_count++;
}

// POSIX has a wait last at least what it was told. The clock is in whole milliseconds, and start may be the end of one, so
// the next one has to have ended too.
static bool
_waited(uint32_t start, uint32_t limit_ms)
{
	return ((limit_ms == 0) || ((__net_ms_get() - start) > limit_ms));
}

// From start on, SO_RCVTIMEO's or SO_SNDTIMEO's. With false, errno is set and the call returns.
static bool
_wait(net_socket_t *s, bool nonblock, uint32_t start, uint32_t limit_ms)
{
	if (nonblock || s->nonblock) {
		errno = EAGAIN;
		return false;
	}

	if ((limit_ms != WAIT_FOREVER) && _waited(start, limit_ms)) {
		errno = EAGAIN;
		return false;
	}

	__net_wait();

	// The program's own wait closed it.
	if (s->kind == KIND_FREE) {
		errno = EBADF;
		return false;
	}

	return true;
}

static net_socket_t *
_pending_get(const net_socket_t *listener)
{
	net_socket_t *first = NULL;

	for (uint32_t i = 0; i < NET_SOCKETS_MAX; i++) {
		net_socket_t * const s = &_sockets[i];

		if ((s->kind == KIND_PENDING) && (s->listener == listener) &&
		    ((first == NULL) || ((int32_t)(s->order - first->order) < 0))) {
			first = s;
		}
	}

	return first;
}

static bool
_readable(const net_socket_t *s)
{
	switch (s->kind) {
	case KIND_LISTENER:
		return (_pending_get(s) != NULL);
	case KIND_DATAGRAM:
		return ((s->datagrams_count > 0) || s->read_shut || (s->error != 0));
	default:
		return ((s->bytes != NULL) || s->ended || s->read_shut || (s->error != 0));
	}
}

// What tcp_write() takes now, bytes.
static uint32_t
_stream_room(const net_socket_t *s)
{
	if ((s->tcp == NULL) || !s->connected || (tcp_sndqueuelen(s->tcp) >= (TCP_SND_QUEUELEN - 2))) {
		return 0;
	}

	return tcp_sndbuf(s->tcp);
}

static bool
_writable(const net_socket_t *s)
{
	switch (s->kind) {
	case KIND_LISTENER:
		return false;
	case KIND_DATAGRAM:
		return true;
	default:
		if (s->connecting) {
			return false;
		}
		// With an error or the way shut, send() says so at once.
		return ((s->error != 0) || s->write_shut || (s->connected && (s->tcp == NULL)) || (_stream_room(s) > 0));
	}
}

static int
_error_take(net_socket_t *s)
{
	const int error = s->error;

	s->error = 0;

	return error;
}

static void
_address_put(struct sockaddr *address, socklen_t *length, uint32_t ip, uint16_t port)
{
	if ((address == NULL) || (length == NULL)) {
		return;
	}

	struct sockaddr_in in;

	(void)memset(&in, 0, sizeof(in));
	in.sin_family = AF_INET;
	in.sin_port = htons(port);
	in.sin_addr.s_addr = ip;

	(void)memcpy(address, &in, (*length < sizeof(in)) ? *length : sizeof(in));
	*length = sizeof(in);
}

static bool
_address_get(const struct sockaddr *address, socklen_t length, ip4_addr_t *ip, uint16_t *port)
{
	struct sockaddr_in in;

	if ((address == NULL) || (length < sizeof(in))) {
		errno = EINVAL;
		return false;
	}

	(void)memcpy(&in, address, sizeof(in));

	if (in.sin_family != AF_INET) {
		errno = EAFNOSUPPORT;
		return false;
	}

	ip4_addr_set_u32(ip, in.sin_addr.s_addr);
	*port = ntohs(in.sin_port);

	return true;
}

// Whether an interface has the address.
static bool
_address_ours(const ip4_addr_t *ip)
{
	struct netif *netif;

	if (ip4_addr_isany(ip) || ip4_addr_isloopback(ip)) {
		return true;
	}

	NETIF_FOREACH(netif) {
		if (ip4_addr_eq(ip, netif_ip4_addr(netif))) {
			return true;
		}
	}

	return false;
}

int
socket(int domain, int type, int protocol)
{
	const bool nonblock = ((type & SOCK_NONBLOCK) != 0);

	type &= ~SOCK_NONBLOCK;

	if (domain != AF_INET) {
		return _fail(EAFNOSUPPORT);
	}
	if ((type != SOCK_STREAM) && (type != SOCK_DGRAM)) {
		return _fail(EPROTOTYPE);
	}
	if ((protocol != 0) && (protocol != ((type == SOCK_STREAM) ? IPPROTO_TCP : IPPROTO_UDP))) {
		return _fail(EPROTONOSUPPORT);
	}

	__net_start();

	net_socket_t * const s = _socket_new((type == SOCK_STREAM) ? KIND_STREAM : KIND_DATAGRAM);

	if (s == NULL) {
		return _fail(EMFILE);
	}

	s->nonblock = nonblock;

	if (type == SOCK_STREAM) {
		struct tcp_pcb * const tcp = tcp_new();

		if (tcp != NULL) {
			_tcp_attach(s, tcp);
			return _descriptor(s);
		}
	} else {
		s->udp = udp_new();

		if (s->udp != NULL) {
			udp_recv(s->udp, _udp_received, s);
			return _descriptor(s);
		}
	}

	s->kind = KIND_FREE;

	return _fail(ENOBUFS);
}

int
bind(int fd, const struct sockaddr *address, socklen_t length)
{
	net_socket_t * const s = _socket_get(fd);
	ip4_addr_t ip;
	uint16_t port;
	err_t error;

	if ((s == NULL) || !_address_get(address, length, &ip, &port)) {
		return -1;
	}
	if (!_address_ours(&ip)) {
		return _fail(EADDRNOTAVAIL);
	}

	if (s->kind == KIND_DATAGRAM) {
		if (s->udp->local_port != 0) {
			return _fail(EINVAL);
		}
		error = udp_bind(s->udp, &ip, port);
	} else {
		if ((s->kind != KIND_STREAM) || (s->tcp == NULL) || (s->tcp->local_port != 0)) {
			return _fail(EINVAL);
		}
		error = tcp_bind(s->tcp, &ip, port);
	}

	return (error == ERR_OK) ? 0 : _fail(_errno_of(error));
}

int
listen(int fd, int backlog)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if (s->kind == KIND_DATAGRAM) {
		return _fail(EOPNOTSUPP);
	}

	backlog = (backlog < 1) ? 1 : ((backlog > SOMAXCONN) ? SOMAXCONN : backlog);

	if (s->kind == KIND_LISTENER) {
		tcp_backlog_set(s->tcp, (u8_t)backlog);
		return 0;
	}
	if (s->connecting || s->connected || (s->tcp == NULL)) {
		return _fail(EINVAL);
	}

	// A smaller one takes the place of the connection, which is freed. With no bind() before, a port is chosen.
	err_t error = (s->tcp->local_port == 0) ? tcp_bind(s->tcp, IP4_ADDR_ANY, 0) : ERR_OK;
	struct tcp_pcb * const tcp = (error == ERR_OK) ? tcp_listen_with_backlog_and_err(s->tcp, (u8_t)backlog, &error) : NULL;

	if (tcp == NULL) {
		return _fail(_errno_of(error));
	}

	s->kind = KIND_LISTENER;
	s->tcp = tcp;
	tcp_arg(tcp, s);
	tcp_accept(tcp, _tcp_accepted);

	return 0;
}

int
accept(int fd, struct sockaddr *address, socklen_t *length)
{
	net_socket_t * const listener = _socket_get(fd);
	const uint32_t start = __net_ms_get();
	net_socket_t *s;

	if (listener == NULL) {
		return -1;
	}
	if (listener->kind != KIND_LISTENER) {
		return _fail((listener->kind == KIND_DATAGRAM) ? EOPNOTSUPP : EINVAL);
	}

	while ((s = _pending_get(listener)) == NULL) {
		if (!_wait(listener, false, start, listener->receive_ms)) {
			return -1;
		}
	}

	s->kind = KIND_STREAM;
	s->listener = NULL;

	if (s->tcp != NULL) {
		tcp_backlog_accepted(s->tcp);
		_address_put(address, length, ip4_addr_get_u32(&s->tcp->remote_ip), s->tcp->remote_port);
	}

	return _descriptor(s);
}

int
connect(int fd, const struct sockaddr *address, socklen_t length)
{
	net_socket_t * const s = _socket_get(fd);
	const uint32_t start = __net_ms_get();
	ip4_addr_t ip;
	uint16_t port;

	if (s == NULL) {
		return -1;
	}

	if (s->kind == KIND_DATAGRAM) {
		// AF_UNSPEC undoes it.
		if ((address != NULL) && (length >= sizeof(sa_family_t)) && (address->sa_family == AF_UNSPEC)) {
			udp_disconnect(s->udp);
			s->connected = false;
			return 0;
		}
		if (!_address_get(address, length, &ip, &port)) {
			return -1;
		}

		const err_t error = udp_connect(s->udp, &ip, port);

		if (error != ERR_OK) {
			return _fail(_errno_of(error));
		}
		s->connected = true;
		return 0;
	}

	if (s->kind == KIND_LISTENER) {
		return _fail(EOPNOTSUPP);
	}
	if (s->connecting) {
		return _fail(EALREADY);
	}
	if (s->error != 0) {
		return _fail(_error_take(s));
	}
	if (s->connected) {
		return _fail(EISCONN);
	}
	if (!_address_get(address, length, &ip, &port)) {
		return -1;
	}
	if (s->tcp == NULL) {
		// A connect() that failed took the connection with it, and another try starts from none.
		struct tcp_pcb * const tcp = tcp_new();

		if (tcp == NULL) {
			return _fail(ENOBUFS);
		}
		_tcp_attach(s, tcp);
		s->ended = false;
	}

	if (ip4_addr_isany(&ip)) {
		// This machine, as Linux takes it.
		ip4_addr_set_loopback(&ip);
	}

	s->connecting = true;

	const err_t error = tcp_connect(s->tcp, &ip, port, _tcp_connected);

	if (error != ERR_OK) {
		s->connecting = false;
		return _fail(_errno_of(error));
	}
	if (s->nonblock) {
		return _fail(EINPROGRESS);
	}

	while (s->connecting) {
		if (!_wait(s, false, start, s->send_ms)) {
			// POSIX: with the time over, the connection goes on being made.
			return _fail((errno == EAGAIN) ? EINPROGRESS : errno);
		}
	}

	return (s->error == 0) ? 0 : _fail(_error_take(s));
}

int
shutdown(int fd, int how)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if ((how != SHUT_RD) && (how != SHUT_WR) && (how != SHUT_RDWR)) {
		return _fail(EINVAL);
	}
	if (!s->connected) {
		return _fail(ENOTCONN);
	}

	if (how != SHUT_WR) {
		s->read_shut = true;
	}

	if ((how != SHUT_RD) && !s->write_shut) {
		s->write_shut = true;

		if (s->tcp != NULL) {
			(void)tcp_shutdown(s->tcp, 0, 1);
			if (s->ended) {
				_tcp_detach(s);
			}
		}
	}

	return 0;
}

static ssize_t
_stream_send(net_socket_t *s, const uint8_t *bytes, size_t size, int flags)
{
	const uint32_t start = __net_ms_get();
	size_t sent = 0;

	do {
		if (s->error != 0) {
			break;
		}
		if (s->write_shut || (s->connected && (s->tcp == NULL))) {
			// No SIGPIPE: there are no signals.
			errno = EPIPE;
			break;
		}
		if (!s->connected && !s->connecting) {
			errno = ENOTCONN;
			break;
		}

		const uint32_t room = _stream_room(s);
		const size_t left = size - sent;
		const uint32_t piece = (left < room) ? (uint32_t)left : room;

		if ((piece > 0) && (tcp_write(s->tcp, &bytes[sent], (u16_t)piece, TCP_WRITE_FLAG_COPY) == ERR_OK)) {
			sent += piece;
			// The bytes are in its queue whatever this gives: what doesn't go now goes in net_poll().
			(void)tcp_output(s->tcp);
			continue;
		}

		if ((size > 0) && !_wait(s, (flags & MSG_DONTWAIT) != 0, start, s->send_ms)) {
			break;
		}
	} while (sent < size);

	if ((sent > 0) || (size == 0)) {
		return (ssize_t)sent;
	}
	if (s->error != 0) {
		errno = _error_take(s);
	}

	return -1;
}

static ssize_t
_datagram_send(net_socket_t *s, const void *bytes, size_t size, const struct sockaddr *address, socklen_t length)
{
	ip4_addr_t ip;
	uint16_t port;

	if (address != NULL) {
		if (!_address_get(address, length, &ip, &port)) {
			return -1;
		}
	} else if (s->connected) {
		ip4_addr_copy(ip, s->udp->remote_ip);
		port = s->udp->remote_port;
	} else {
		return _fail(EDESTADDRREQ);
	}

	if (s->write_shut) {
		return _fail(EPIPE);
	}

	const struct netif * const netif = ip4_route(&ip);

	if (netif == NULL) {
		return _fail(ENETUNREACH);
	}
	if (ip4_addr_isbroadcast(&ip, netif) && !s->broadcast) {
		return _fail(EACCES);
	}
	// The loopback's mtu is 0, for none.
	if ((size > DATAGRAM_SIZE_MAX) || ((netif->mtu != 0) && ((size + DATAGRAM_HEADERS) > netif->mtu))) {
		return _fail(EMSGSIZE);
	}

	struct pbuf * const p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)size, PBUF_RAM);

	if (p == NULL) {
		return _fail(ENOBUFS);
	}

	if (size > 0) {
		(void)pbuf_take(p, bytes, (u16_t)size);
	}

	const err_t error = udp_sendto(s->udp, p, &ip, port);

	(void)pbuf_free(p);

	return (error == ERR_OK) ? (ssize_t)size : _fail(_errno_of(error));
}

ssize_t
sendto(int fd, const void *buffer, size_t size, int flags, const struct sockaddr *address, socklen_t length)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if ((flags & ~(MSG_DONTWAIT | MSG_NOSIGNAL)) != 0) {
		return _fail(EOPNOTSUPP);
	}

	if (s->kind == KIND_DATAGRAM) {
		return _datagram_send(s, buffer, size, address, length);
	}
	if (s->kind == KIND_LISTENER) {
		return _fail(ENOTCONN);
	}

	// An address given to a connection is passed over, as POSIX lets it be.
	return _stream_send(s, buffer, size, flags);
}

ssize_t
send(int fd, const void *buffer, size_t size, int flags)
{
	return sendto(fd, buffer, size, flags, NULL, 0);
}

// What came goes to the caller, and the window opens by as much.
static size_t
_stream_take(net_socket_t *s, uint8_t *bytes, size_t size, bool peek)
{
	if (s->bytes == NULL) {
		return 0;
	}

	const size_t there = (size_t)(s->bytes->tot_len - s->offset);
	const u16_t count = (u16_t)((size < there) ? size : there);

	(void)pbuf_copy_partial(s->bytes, bytes, count, s->offset);

	if (peek) {
		return count;
	}

	if (count == there) {
		(void)pbuf_free(s->bytes);
		s->bytes = NULL;
		s->offset = 0;
	} else {
		// The pieces read whole go back to the pool now: a stream read slowly would hold them all.
		s->offset = (uint16_t)(s->offset + count);

		while (s->offset >= s->bytes->len) {
			struct pbuf * const next = s->bytes->next;

			s->offset = (uint16_t)(s->offset - s->bytes->len);
			pbuf_ref(next);
			(void)pbuf_free(s->bytes);
			s->bytes = next;
		}
	}

	if (s->tcp != NULL) {
		tcp_recved(s->tcp, count);
	}

	return count;
}

static ssize_t
_stream_receive(net_socket_t *s, uint8_t *bytes, size_t size, int flags)
{
	const bool peek = ((flags & MSG_PEEK) != 0);
	const bool all = ((flags & MSG_WAITALL) != 0) && !peek;
	const uint32_t start = __net_ms_get();
	size_t taken = 0;

	if (size == 0) {
		return 0;
	}

	while (true) {
		taken += _stream_take(s, &bytes[taken], size - taken, peek);

		if ((taken == size) || ((taken > 0) && !all)) {
			return (ssize_t)taken;
		}
		if (s->error != 0) {
			break;
		}
		if (s->ended || s->read_shut) {
			return (ssize_t)taken;
		}
		if (!s->connected && !s->connecting) {
			return _fail(ENOTCONN);
		}
		if (!_wait(s, (flags & MSG_DONTWAIT) != 0, start, s->receive_ms)) {
			return (taken > 0) ? (ssize_t)taken : -1;
		}
	}

	return (taken > 0) ? (ssize_t)taken : _fail(_error_take(s));
}

static ssize_t
_datagram_receive(net_socket_t *s, void *bytes, size_t size, int flags, struct sockaddr *address, socklen_t *length)
{
	const uint32_t start = __net_ms_get();

	while (s->datagrams_count == 0) {
		if (s->read_shut) {
			return 0;
		}
		if (!_wait(s, (flags & MSG_DONTWAIT) != 0, start, s->receive_ms)) {
			return -1;
		}
	}

	datagram_t * const d = &s->datagrams[s->datagrams_first];
	// What doesn't fit is lost, as POSIX says of a datagram.
	const u16_t count = (u16_t)((size < d->bytes->tot_len) ? size : d->bytes->tot_len);

	(void)pbuf_copy_partial(d->bytes, bytes, count, 0);
	_address_put(address, length, ip4_addr_get_u32(&d->address), d->port);

	if ((flags & MSG_PEEK) == 0) {
		(void)pbuf_free(d->bytes);
		d->bytes = NULL;
		s->datagrams_first = (uint8_t)((s->datagrams_first + 1) % DATAGRAMS_MAX);
		s->datagrams_count--;
	}

	return count;
}

ssize_t
recvfrom(int fd, void *buffer, size_t size, int flags, struct sockaddr *address, socklen_t *length)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if ((flags & ~(MSG_PEEK | MSG_DONTWAIT | MSG_WAITALL | MSG_NOSIGNAL)) != 0) {
		return _fail(EOPNOTSUPP);
	}

	if (s->kind == KIND_DATAGRAM) {
		return _datagram_receive(s, buffer, size, flags, address, length);
	}
	if (s->kind == KIND_LISTENER) {
		return _fail(ENOTCONN);
	}

	if ((address != NULL) && (length != NULL)) {
		*length = 0;
	}

	return _stream_receive(s, buffer, size, flags);
}

ssize_t
recv(int fd, void *buffer, size_t size, int flags)
{
	return recvfrom(fd, buffer, size, flags, NULL, NULL);
}

int
getsockname(int fd, struct sockaddr *address, socklen_t *length)
{
	const net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}

	if (s->kind == KIND_DATAGRAM) {
		uint32_t own = ip4_addr_get_u32(&s->udp->local_ip);

		// Bound to every address and connected, it leaves by one of them. lwIP looks for it with each datagram and doesn't
		// write it down.
		if ((own == 0) && s->connected) {
			const struct netif * const netif = ip4_route(&s->udp->remote_ip);

			own = (netif == NULL) ? 0 : ip4_addr_get_u32(netif_ip4_addr(netif));
		}
		_address_put(address, length, own, s->udp->local_port);
	} else if (s->tcp != NULL) {
		_address_put(address, length, ip4_addr_get_u32(&s->tcp->local_ip), s->tcp->local_port);
	} else {
		_address_put(address, length, 0, 0);
	}

	return 0;
}

int
getpeername(int fd, struct sockaddr *address, socklen_t *length)
{
	const net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if (!s->connected || ((s->kind == KIND_STREAM) && (s->tcp == NULL))) {
		return _fail(ENOTCONN);
	}

	if (s->kind == KIND_DATAGRAM) {
		_address_put(address, length, ip4_addr_get_u32(&s->udp->remote_ip), s->udp->remote_port);
	} else {
		_address_put(address, length, ip4_addr_get_u32(&s->tcp->remote_ip), s->tcp->remote_port);
	}

	return 0;
}

static struct timeval
_timeval_of(uint32_t ms)
{
	struct timeval t;

	(void)memset(&t, 0, sizeof(t));
	t.tv_sec = ms / 1000;
	t.tv_usec = (ms % 1000) * 1000;

	return t;
}

// Milliseconds rounded up, so that a short wait isn't none.
static uint32_t
_ms_of(const struct timeval *t)
{
	const uint64_t ms = ((uint64_t)t->tv_sec * 1000) + (((uint64_t)t->tv_usec + 999) / 1000);

	return (ms > INT32_MAX) ? INT32_MAX : (uint32_t)ms;
}

int
getsockopt(int fd, int level, int name, void *value, socklen_t *length)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if ((value == NULL) || (length == NULL)) {
		return _fail(EFAULT);
	}

	const bool stream = (s->kind == KIND_STREAM);
	const struct ip_pcb * const pcb = (s->kind == KIND_DATAGRAM) ? (const struct ip_pcb *)s->udp : (const struct ip_pcb *)s->tcp;
	int number = 0;

	if ((level == IPPROTO_TCP) && (name == TCP_NODELAY) && stream) {
		number = (s->tcp != NULL) && tcp_nagle_disabled(s->tcp);
	} else if (level != SOL_SOCKET) {
		return _fail(ENOPROTOOPT);
	} else {
		switch (name) {
		case SO_ERROR:
			number = _error_take(s);
			break;
		case SO_TYPE:
			number = (s->kind == KIND_DATAGRAM) ? SOCK_DGRAM : SOCK_STREAM;
			break;
		case SO_ACCEPTCONN:
			number = (s->kind == KIND_LISTENER);
			break;
		case SO_REUSEADDR:
			number = (pcb != NULL) && (ip_get_option(pcb, SOF_REUSEADDR) != 0);
			break;
		case SO_KEEPALIVE:
			number = (pcb != NULL) && (ip_get_option(pcb, SOF_KEEPALIVE) != 0);
			break;
		case SO_BROADCAST:
			number = s->broadcast;
			break;
		case SO_SNDBUF:
			number = TCP_SND_BUF;
			break;
		case SO_RCVBUF:
			number = TCP_WND;
			break;
		case SO_RCVTIMEO:
		case SO_SNDTIMEO: {
			const struct timeval t = _timeval_of((name == SO_RCVTIMEO) ? s->receive_ms : s->send_ms);

			if (*length < sizeof(t)) {
				return _fail(EINVAL);
			}
			(void)memcpy(value, &t, sizeof(t));
			*length = sizeof(t);
			return 0;
		}
		case SO_LINGER: {
			const struct linger l = {.l_onoff = s->abort, .l_linger = 0};

			if (*length < sizeof(l)) {
				return _fail(EINVAL);
			}
			(void)memcpy(value, &l, sizeof(l));
			*length = sizeof(l);
			return 0;
		}
		default:
			return _fail(ENOPROTOOPT);
		}
	}

	if (*length < sizeof(number)) {
		return _fail(EINVAL);
	}
	(void)memcpy(value, &number, sizeof(number));
	*length = sizeof(number);

	return 0;
}

int
setsockopt(int fd, int level, int name, const void *value, socklen_t length)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}
	if (value == NULL) {
		return _fail(EFAULT);
	}

	if ((level == SOL_SOCKET) && ((name == SO_RCVTIMEO) || (name == SO_SNDTIMEO))) {
		struct timeval t;

		if (length < sizeof(t)) {
			return _fail(EINVAL);
		}
		(void)memcpy(&t, value, sizeof(t));
		if ((t.tv_sec < 0) || (t.tv_usec < 0) || (t.tv_usec >= 1000000)) {
			return _fail(EDOM);
		}
		if (name == SO_RCVTIMEO) {
			s->receive_ms = _ms_of(&t);
		} else {
			s->send_ms = _ms_of(&t);
		}
		return 0;
	}

	if ((level == SOL_SOCKET) && (name == SO_LINGER)) {
		struct linger l;

		if (length < sizeof(l)) {
			return _fail(EINVAL);
		}
		(void)memcpy(&l, value, sizeof(l));
		// close() doesn't wait here: with seconds to linger, lwIP sends what is left after it, in net_poll().
		s->abort = (l.l_onoff != 0) && (l.l_linger == 0);
		return 0;
	}

	int number;

	if (length < sizeof(number)) {
		return _fail(EINVAL);
	}
	(void)memcpy(&number, value, sizeof(number));

	if (level == IPPROTO_TCP) {
		if ((name != TCP_NODELAY) || (s->kind != KIND_STREAM)) {
			return _fail(ENOPROTOOPT);
		}
		if (s->tcp != NULL) {
			if (number != 0) {
				tcp_nagle_disable(s->tcp);
			} else {
				tcp_nagle_enable(s->tcp);
			}
		}
		return 0;
	}
	if (level != SOL_SOCKET) {
		return _fail(ENOPROTOOPT);
	}

	struct ip_pcb * const pcb = (s->kind == KIND_DATAGRAM) ? (struct ip_pcb *)s->udp : (struct ip_pcb *)s->tcp;

	switch (name) {
	case SO_REUSEADDR:
	case SO_KEEPALIVE: {
		const u8_t option = (name == SO_REUSEADDR) ? SOF_REUSEADDR : SOF_KEEPALIVE;

		if (pcb == NULL) {
			return 0;
		}
		if (number != 0) {
			ip_set_option(pcb, option);
		} else {
			ip_reset_option(pcb, option);
		}
		return 0;
	}
	case SO_BROADCAST:
		s->broadcast = (number != 0);
		return 0;
	case SO_SNDBUF:
	case SO_RCVBUF:
		// The buffers are what the library has: a program asks for a size and reads what it got.
		return 0;
	default:
		return _fail(ENOPROTOOPT);
	}
}

static int
_close(net_socket_t *s)
{
	if (s->kind == KIND_LISTENER) {
		net_socket_t *pending;

		while ((pending = _pending_get(s)) != NULL) {
			(void)_close(pending);
		}
	}

	if (s->udp != NULL) {
		udp_remove(s->udp);
		while (s->datagrams_count > 0) {
			(void)pbuf_free(s->datagrams[s->datagrams_first].bytes);
			s->datagrams_first = (uint8_t)((s->datagrams_first + 1) % DATAGRAMS_MAX);
			s->datagrams_count--;
		}
	}

	if (s->tcp != NULL) {
		struct tcp_pcb * const tcp = s->tcp;

		// A connection with bytes nobody read is reset by tcp_close(), as Linux's is: they count in its window.
		_tcp_detach(s);
		if (s->abort && (s->kind != KIND_LISTENER)) {
			tcp_abort(tcp);
		} else {
			(void)tcp_close(tcp);
		}
	}

	if (s->bytes != NULL) {
		(void)pbuf_free(s->bytes);
	}

	(void)memset(s, 0, sizeof(*s));

	return 0;
}

// The files' own (libjanus's libc/sys/file.c), when the program has them: these take their names, and give them
// what isn't a socket.
#ifndef NET_HOST
extern ssize_t __file_read(int fd, void *buffer, size_t size) __attribute__((weak));
extern ssize_t __file_write(int fd, const void *buffer, size_t size) __attribute__((weak));
extern int __file_close(int fd) __attribute__((weak));
#else
#define __file_read	((ssize_t (*)(int, void *, size_t))NULL)
#define __file_write	((ssize_t (*)(int, const void *, size_t))NULL)
#define __file_close	((int (*)(int))NULL)
#endif

static bool
_descriptor_ours(int fd)
{
	return (fd >= NET_DESCRIPTOR_FIRST);
}

int
close(int fd)
{
	if (!_descriptor_ours(fd) && (__file_close != NULL)) {
		return __file_close(fd);
	}

	net_socket_t * const s = _socket_get(fd);

	return (s == NULL) ? -1 : _close(s);
}

ssize_t
read(int fd, void *buffer, size_t size)
{
	if (!_descriptor_ours(fd) && (__file_read != NULL)) {
		return __file_read(fd, buffer, size);
	}

	return recvfrom(fd, buffer, size, 0, NULL, NULL);
}

ssize_t
write(int fd, const void *buffer, size_t size)
{
	if (!_descriptor_ours(fd) && (__file_write != NULL)) {
		return __file_write(fd, buffer, size);
	}

	return sendto(fd, buffer, size, 0, NULL, 0);
}

int
fcntl(int fd, int command, ...)
{
	net_socket_t * const s = _socket_get(fd);

	if (s == NULL) {
		return -1;
	}

	if (command == F_GETFL) {
		return O_RDWR | (s->nonblock ? O_NONBLOCK : 0);
	}
	if (command == F_SETFL) {
		va_list arguments;

		va_start(arguments, command);
		s->nonblock = ((va_arg(arguments, int) & O_NONBLOCK) != 0);
		va_end(arguments);
		return 0;
	}

	return _fail(EINVAL);
}

static short
_events(const net_socket_t *s)
{
	short events = 0;

	if (_readable(s)) {
		events |= POLLIN;
	}
	if (_writable(s)) {
		events |= POLLOUT;
	}
	if (s->error != 0) {
		events |= POLLERR;
	}
	// A stream with no connection, or with both ways closed.
	if ((s->kind == KIND_STREAM) && !s->connecting && (!s->connected || (s->ended && (s->write_shut || (s->tcp == NULL))))) {
		events |= POLLHUP;
	}

	return events;
}

int
poll(struct pollfd *polls, nfds_t count, int timeout)
{
	const uint32_t start = __net_ms_get();

	net_poll();

	while (true) {
		int ready = 0;

		for (nfds_t i = 0; i < count; i++) {
			struct pollfd * const p = &polls[i];

			p->revents = 0;

			if (p->fd < 0) {
				continue;
			}

			const int saved = errno;
			const net_socket_t * const s = _socket_get(p->fd);

			errno = saved;
			p->revents = (s == NULL) ? POLLNVAL : (short)(_events(s) & (p->events | POLLERR | POLLHUP));
			ready += (p->revents != 0);
		}

		if ((ready > 0) || ((timeout >= 0) && _waited(start, (uint32_t)timeout))) {
			return ready;
		}

		__net_wait();
	}
}

int
select(int count, fd_set *reads, fd_set *writes, fd_set *exceptions, struct timeval *timeout)
{
	const uint32_t start = __net_ms_get();

	if ((count < 0) || ((timeout != NULL) && ((timeout->tv_sec < 0) || (timeout->tv_usec < 0)))) {
		return _fail(EINVAL);
	}

	const uint32_t limit = (timeout == NULL) ? 0 : _ms_of(timeout);

	net_poll();

	while (true) {
		fd_set reads_ready;
		fd_set writes_ready;
		int ready = 0;

		FD_ZERO(&reads_ready);
		FD_ZERO(&writes_ready);

		for (int fd = 0; (fd < count) && (fd < (int)FD_SETSIZE); fd++) {
			const bool read_asked = (reads != NULL) && FD_ISSET(fd, reads);
			const bool write_asked = (writes != NULL) && FD_ISSET(fd, writes);

			if (!read_asked && !write_asked) {
				continue;
			}

			const net_socket_t * const s = _socket_get(fd);

			if (s == NULL) {
				return -1;
			}
			if (read_asked && _readable(s)) {
				FD_SET(fd, &reads_ready);
				ready++;
			}
			if (write_asked && _writable(s)) {
				FD_SET(fd, &writes_ready);
				ready++;
			}
		}

		if ((ready > 0) || ((timeout != NULL) && _waited(start, limit))) {
			if (reads != NULL) {
				*reads = reads_ready;
			}
			if (writes != NULL) {
				*writes = writes_ready;
			}
			// There is no urgent data, so nothing is ever exceptional.
			if (exceptions != NULL) {
				FD_ZERO(exceptions);
			}
			return ready;
		}

		__net_wait();
	}
}
