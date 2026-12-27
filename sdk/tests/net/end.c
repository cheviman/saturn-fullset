/**
 *    Name:         end.c
 *    Description:  What each machine of the check of libnet does (#47): the calls by themselves over the loopback, and the
 *                  parts that two machines play over the link
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The answers expected are POSIX.1-2017's for each call and, where it leaves a choice, Linux's.
 */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

#include <net.h>

#include "end.h"
#include "isp.h"

#define PORT		7000
#define COUNT_OF(a)	(sizeof(a) / sizeof((a)[0]))

int echo_main(int argc, char **argv);

static const end_host_t *_host;
static uint32_t _waits;

#define CHECK(condition) do { \
	if (!(condition)) { \
		_host->failed(_host->work, #condition, __FILE__, __LINE__); \
		return 1; \
	} \
} while (0)
// A call that must fail, and how.
#define CHECK_FAILS(call, error) do { \
	errno = 0; \
	CHECK((call) == -1); \
	CHECK(errno == (error)); \
} while (0)

uint32_t
__net_ms_get(void)
{
	return _host->ms(_host->work);
}

uint32_t
__net_ticks_get(void)
{
	return _host->ms(_host->work);
}

void
__net_host_assert(const char *text, const char *file, int line)
{
	_host->failed(_host->work, text, file, line);
}

static void
_wait(void *work)
{
	(void)work;
	_waits++;
	_host->wait(_host->work);
}

// The rest of the world goes on for so many milliseconds, and this machine's network with it.
static void
_pass(uint32_t ms)
{
	const uint32_t start = __net_ms_get();

	while ((__net_ms_get() - start) < ms) {
		net_poll();
		_host->wait(_host->work);
	}
}

static struct sockaddr_in
_at(uint32_t address, uint16_t port)
{
	struct sockaddr_in in;

	memset(&in, 0, sizeof(in));
	in.sin_family = AF_INET;
	in.sin_port = htons(port);
	in.sin_addr.s_addr = htonl(address);

	return in;
}

static int
_listener(uint16_t port, int backlog)
{
	const struct sockaddr_in in = _at(INADDR_ANY, port);
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	const int one = 1;

	// The case before may have left a connection of this port in its last wait.
	(void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	if ((bind(fd, (const struct sockaddr *)&in, sizeof(in)) != 0) || (listen(fd, backlog) != 0)) {
		return -1;
	}

	return fd;
}

static int
_connected(uint32_t address, uint16_t port)
{
	const struct sockaddr_in in = _at(address, port);
	const int fd = socket(AF_INET, SOCK_STREAM, 0);

	return (connect(fd, (const struct sockaddr *)&in, sizeof(in)) == 0) ? fd : -1;
}

static int
_stream(void)
{
	static uint8_t sent[6000];
	static uint8_t got[6000];
	struct sockaddr_in in;
	socklen_t length = sizeof(in);
	const int listener = _listener(PORT, 1);

	CHECK(listener >= NET_DESCRIPTOR_FIRST);

	const int a = _connected(INADDR_LOOPBACK, PORT);

	CHECK(a >= 0);

	const int b = accept(listener, (struct sockaddr *)&in, &length);

	CHECK(b >= 0);
	CHECK((length == sizeof(in)) && (in.sin_family == AF_INET) && (in.sin_addr.s_addr == htonl(INADDR_LOOPBACK)));

	const in_port_t port = in.sin_port;

	length = sizeof(in);
	CHECK(getsockname(a, (struct sockaddr *)&in, &length) == 0);
	CHECK(in.sin_port == port);
	length = sizeof(in);
	CHECK(getpeername(a, (struct sockaddr *)&in, &length) == 0);
	CHECK((in.sin_port == htons(PORT)) && (in.sin_addr.s_addr == htonl(INADDR_LOOPBACK)));

	CHECK(fcntl(a, F_SETFL, O_NONBLOCK) == 0);
	CHECK((fcntl(a, F_GETFL) & O_NONBLOCK) != 0);
	CHECK((fcntl(b, F_GETFL) & O_NONBLOCK) == 0);
	CHECK_FAILS(recv(a, got, 1, 0), EAGAIN);
	CHECK_FAILS(recv(b, got, 1, MSG_DONTWAIT), EAGAIN);

	for (size_t i = 0; i < sizeof(sent); i++) {
		sent[i] = (uint8_t)((i * 7) ^ (i >> 8));
	}

	// More than both buffers hold: a non-blocking send() takes a part, and the rest once the other end has read.
	size_t out = 0;
	size_t back = 0;
	uint32_t refused = 0;

	while (back < sizeof(got)) {
		if (out < sizeof(sent)) {
			const ssize_t part = send(a, &sent[out], sizeof(sent) - out, 0);

			if (part > 0) {
				out += (size_t)part;
				continue;
			}
			CHECK(errno == EAGAIN);
			refused++;
		}
		_pass(20);

		const ssize_t part = recv(b, &got[back], 777, MSG_DONTWAIT);

		CHECK(part > 0);
		back += (size_t)part;
	}
	CHECK(refused > 0);
	CHECK(memcmp(sent, got, sizeof(sent)) == 0);

	// A look leaves it there. read() and write() are recv() and send() with no flags.
	CHECK(write(b, "saturn", 6) == 6);
	_pass(20);
	CHECK(recv(a, got, 3, MSG_PEEK) == 3);
	CHECK(read(a, got, sizeof(got)) == 6);
	CHECK(memcmp(got, "saturn", 6) == 0);

	// One way closed: the other end reads what was on its way and then the end, and still sends.
	CHECK(send(a, "last", 4, 0) == 4);
	CHECK(shutdown(a, SHUT_WR) == 0);
	CHECK_FAILS(send(a, "x", 1, 0), EPIPE);
	CHECK(recv(b, got, sizeof(got), MSG_WAITALL) == 4);
	CHECK(recv(b, got, sizeof(got), 0) == 0);
	CHECK(send(b, "still", 5, 0) == 5);
	_pass(20);
	CHECK(recv(a, got, sizeof(got), 0) == 5);
	CHECK(close(b) == 0);
	_pass(20);
	CHECK(recv(a, got, sizeof(got), 0) == 0);
	CHECK(close(a) == 0);
	CHECK_FAILS(close(a), EBADF);
	CHECK(close(listener) == 0);

	return 0;
}

static int
_datagram(void)
{
	uint8_t bytes[600];
	struct sockaddr_in in = _at(INADDR_LOOPBACK, PORT);
	socklen_t length;
	const int a = socket(AF_INET, SOCK_DGRAM, 0);
	const int b = socket(PF_INET, SOCK_DGRAM | SOCK_NONBLOCK, IPPROTO_UDP);

	CHECK(bind(a, (const struct sockaddr *)&in, sizeof(in)) == 0);
	CHECK_FAILS(recv(b, bytes, sizeof(bytes), 0), EAGAIN);
	CHECK_FAILS(send(b, "x", 1, 0), EDESTADDRREQ);

	CHECK(sendto(b, "one", 3, 0, (const struct sockaddr *)&in, sizeof(in)) == 3);
	CHECK(sendto(b, "twenty", 6, 0, (const struct sockaddr *)&in, sizeof(in)) == 6);
	CHECK(sendto(b, "", 0, 0, (const struct sockaddr *)&in, sizeof(in)) == 0);

	// Each one by itself, and what doesn't fit is lost.
	length = sizeof(in);
	CHECK(recvfrom(a, bytes, sizeof(bytes), 0, (struct sockaddr *)&in, &length) == 3);
	CHECK(memcmp(bytes, "one", 3) == 0);
	CHECK(recv(a, bytes, 2, 0) == 2);
	CHECK(memcmp(bytes, "tw", 2) == 0);
	CHECK(recv(a, bytes, sizeof(bytes), 0) == 0);

	// The answer to the address it came from, and connect()'s filter.
	CHECK(connect(a, (const struct sockaddr *)&in, length) == 0);
	CHECK(send(a, "back", 4, 0) == 4);
	_pass(5);
	CHECK(recv(b, bytes, sizeof(bytes), 0) == 4);

	const int c = socket(AF_INET, SOCK_DGRAM, 0);

	in = _at(INADDR_LOOPBACK, PORT);
	CHECK(sendto(c, "stranger", 8, 0, (const struct sockaddr *)&in, sizeof(in)) == 8);
	_pass(5);
	CHECK_FAILS(recv(a, bytes, sizeof(bytes), MSG_DONTWAIT), EAGAIN);

	// More than are kept: the first ones stay.
	for (int i = 0; i < 12; i++) {
		CHECK(sendto(b, &i, sizeof(i), 0, (const struct sockaddr *)&in, sizeof(in)) == sizeof(i));
		_pass(1);
	}
	for (int i = 0; i < 8; i++) {
		int number;

		CHECK(recv(a, &number, sizeof(number), MSG_DONTWAIT) == sizeof(number));
		CHECK(number == i);
	}
	CHECK_FAILS(recv(a, bytes, sizeof(bytes), MSG_DONTWAIT), EAGAIN);

	CHECK((close(a) == 0) && (close(b) == 0) && (close(c) == 0));

	return 0;
}

static int
_errors(void)
{
	struct sockaddr_in in = _at(INADDR_LOOPBACK, PORT);
	int fds[NET_SOCKETS_MAX];
	int value;
	socklen_t length;

	CHECK_FAILS(socket(AF_UNSPEC, SOCK_STREAM, 0), EAFNOSUPPORT);
	CHECK_FAILS(socket(AF_INET, 77, 0), EPROTOTYPE);
	CHECK_FAILS(socket(AF_INET, SOCK_STREAM, IPPROTO_UDP), EPROTONOSUPPORT);
	CHECK_FAILS(send(NET_DESCRIPTOR_FIRST, "x", 1, 0), EBADF);
	CHECK_FAILS(recv(-1, &value, 1, 0), EBADF);
	CHECK_FAILS(fcntl(5, F_GETFL), EBADF);

	// Every descriptor is there, once.
	for (uint32_t i = 0; i < COUNT_OF(fds); i++) {
		fds[i] = socket(AF_INET, SOCK_DGRAM, 0);
		CHECK(fds[i] == (NET_DESCRIPTOR_FIRST + (int)i));
	}
	CHECK_FAILS(socket(AF_INET, SOCK_DGRAM, 0), EMFILE);
	for (uint32_t i = 0; i < COUNT_OF(fds); i++) {
		CHECK(close(fds[i]) == 0);
	}

	// Nobody listens there.
	const int a = socket(AF_INET, SOCK_STREAM, 0);

	CHECK_FAILS(connect(a, (const struct sockaddr *)&in, sizeof(in)), ECONNREFUSED);

	// The same with no wait: EINPROGRESS, then poll() says it is over and SO_ERROR how.
	CHECK(fcntl(a, F_SETFL, O_NONBLOCK) == 0);
	CHECK_FAILS(connect(a, (const struct sockaddr *)&in, sizeof(in)), EINPROGRESS);
	CHECK_FAILS(connect(a, (const struct sockaddr *)&in, sizeof(in)), EALREADY);

	struct pollfd p = {.fd = a, .events = POLLOUT};

	CHECK(poll(&p, 1, 1000) == 1);
	CHECK((p.revents & (POLLOUT | POLLERR)) == (POLLOUT | POLLERR));
	length = sizeof(value);
	CHECK(getsockopt(a, SOL_SOCKET, SO_ERROR, &value, &length) == 0);
	CHECK(value == ECONNREFUSED);
	length = sizeof(value);
	CHECK(getsockopt(a, SOL_SOCKET, SO_ERROR, &value, &length) == 0);
	CHECK(value == 0);
	CHECK_FAILS(send(a, "x", 1, 0), ENOTCONN);
	CHECK_FAILS(getpeername(a, (struct sockaddr *)&in, &length), ENOTCONN);
	CHECK(close(a) == 0);

	const int listener = _listener(PORT, 1);
	const int b = socket(AF_INET, SOCK_STREAM, 0);

	in = _at(INADDR_ANY, PORT);
	CHECK_FAILS(bind(b, (const struct sockaddr *)&in, sizeof(in)), EADDRINUSE);
	in = _at(NET_ADDRESS(192, 168, 1, 1), PORT);
	CHECK_FAILS(bind(b, (const struct sockaddr *)&in, sizeof(in)), EADDRNOTAVAIL);
	CHECK_FAILS(connect(b, (const struct sockaddr *)&in, sizeof(in)), ENETUNREACH);
	CHECK_FAILS(bind(b, (const struct sockaddr *)&in, 4), EINVAL);
	CHECK_FAILS(accept(b, NULL, NULL), EINVAL);
	CHECK_FAILS(recv(listener, &value, 1, 0), ENOTCONN);
	CHECK(fcntl(listener, F_SETFL, O_NONBLOCK) == 0);
	CHECK_FAILS(accept(listener, NULL, NULL), EAGAIN);
	CHECK((close(b) == 0) && (close(listener) == 0));

	// The other end resets: what came is read first, then the error, once.
	const int again = _listener(PORT, 1);
	const int c = _connected(INADDR_LOOPBACK, PORT);
	const int d = accept(again, NULL, NULL);
	const struct linger none = {.l_onoff = 1, .l_linger = 0};

	CHECK((c >= 0) && (d >= 0));
	CHECK_FAILS(connect(c, (const struct sockaddr *)&in, sizeof(in)), EISCONN);
	CHECK(setsockopt(d, SOL_SOCKET, SO_LINGER, &none, sizeof(none)) == 0);
	CHECK(send(d, "!", 1, 0) == 1);
	_pass(20);
	CHECK(close(d) == 0);
	_pass(20);
	CHECK(recv(c, &value, 1, 0) == 1);
	CHECK_FAILS(recv(c, &value, 1, 0), ECONNRESET);
	CHECK(recv(c, &value, 1, 0) == 0);
	CHECK_FAILS(send(c, "x", 1, 0), EPIPE);
	CHECK((close(c) == 0) && (close(again) == 0));

	return 0;
}

// The time a call waits, and that the program's own work goes on meanwhile.
static int
_waiting(void)
{
	const int fd = socket(AF_INET, SOCK_DGRAM, 0);
	const struct timeval limit = {.tv_sec = 0, .tv_usec = 50000};
	struct timeval t;
	socklen_t length = sizeof(t);
	uint8_t byte;
	fd_set reads;
	fd_set writes;

	CHECK(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)) == 0);
	CHECK(getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, &length) == 0);
	CHECK((t.tv_sec == 0) && (t.tv_usec == 50000));

	const uint32_t waits = _waits;
	uint32_t start = __net_ms_get();

	CHECK_FAILS(recv(fd, &byte, 1, 0), EAGAIN);
	// One more than it was told: a millisecond had begun.
	CHECK((__net_ms_get() - start) == 51);
	CHECK((_waits - waits) == 51);

	struct pollfd p[2] = {{.fd = fd, .events = POLLIN}, {.fd = -1, .events = POLLIN}};

	start = __net_ms_get();
	CHECK(poll(p, 2, 30) == 0);
	CHECK((__net_ms_get() - start) == 31);
	CHECK(poll(p, 2, 0) == 0);
	CHECK((__net_ms_get() - start) == 31);
	p[1].fd = 50;
	CHECK(poll(p, 2, -1) == 1);
	CHECK((p[0].revents == 0) && (p[1].revents == POLLNVAL));

	FD_ZERO(&reads);
	FD_ZERO(&writes);
	FD_SET(fd, &reads);
	t.tv_sec = 0;
	t.tv_usec = 20000;
	start = __net_ms_get();
	CHECK(select(fd + 1, &reads, &writes, NULL, &t) == 0);
	CHECK((__net_ms_get() - start) == 21);
	CHECK(!FD_ISSET(fd, &reads));
	FD_SET(fd, &reads);
	FD_SET(fd, &writes);
	CHECK(select(fd + 1, &reads, &writes, NULL, NULL) == 1);
	CHECK(!FD_ISSET(fd, &reads) && FD_ISSET(fd, &writes));

	CHECK(close(fd) == 0);

	return 0;
}

static int
_names(void)
{
	struct addrinfo hints;
	struct addrinfo *found;
	struct in_addr address;
	char text[INET_ADDRSTRLEN];
	char service[NI_MAXSERV];

	CHECK(inet_pton(AF_INET, "10.0.0.255", &address) == 1);
	CHECK(address.s_addr == htonl(NET_ADDRESS(10, 0, 0, 255)));
	CHECK(strcmp(inet_ntop(AF_INET, &address, text, sizeof(text)), "10.0.0.255") == 0);
	CHECK(inet_ntop(AF_INET, &address, text, 5) == NULL);
	CHECK(strcmp(inet_ntoa(address), "10.0.0.255") == 0);
	CHECK(inet_pton(AF_INET, "10.0.0.256", &address) == 0);
	CHECK(inet_pton(AF_INET, "10.0.0", &address) == 0);
	CHECK(inet_pton(AF_INET, "10.0.0.1x", &address) == 0);
	CHECK(inet_pton(AF_INET, "010.0.0.1", &address) == 0);
	CHECK_FAILS(inet_pton(77, "10.0.0.1", &address), EAFNOSUPPORT);
	CHECK(inet_addr("1.2.3.4") == htonl(NET_ADDRESS(1, 2, 3, 4)));
	CHECK(inet_addr("no") == INADDR_NONE);

	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = SOCK_STREAM;
	CHECK(getaddrinfo("localhost", "http", &hints, &found) == 0);
	CHECK((found->ai_family == AF_INET) && (found->ai_socktype == SOCK_STREAM) && (found->ai_next == NULL));
	CHECK(((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr == htonl(INADDR_LOOPBACK));
	CHECK(((struct sockaddr_in *)found->ai_addr)->sin_port == htons(80));
	CHECK(getnameinfo(found->ai_addr, found->ai_addrlen, text, sizeof(text), service, sizeof(service), 0) == 0);
	CHECK((strcmp(text, "127.0.0.1") == 0) && (strcmp(service, "80") == 0));
	freeaddrinfo(found);

	hints.ai_flags = AI_PASSIVE;
	hints.ai_socktype = 0;
	CHECK(getaddrinfo(NULL, "7000", &hints, &found) == 0);
	CHECK(((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr == htonl(INADDR_ANY));
	CHECK((found->ai_next != NULL) && (found->ai_next->ai_socktype == SOCK_DGRAM));
	freeaddrinfo(found);

	CHECK(getaddrinfo("localhost", "70000", NULL, &found) == EAI_SERVICE);
	CHECK(getaddrinfo("localhost", "gopher", NULL, &found) == EAI_SERVICE);
	CHECK(getaddrinfo(NULL, NULL, NULL, &found) == EAI_NONAME);
	// No transport gave a server to ask.
	CHECK(getaddrinfo("example.org", "80", NULL, &found) == EAI_NONAME);
	hints.ai_flags = AI_NUMERICHOST;
	CHECK(getaddrinfo("localhost", "80", &hints, &found) == EAI_NONAME);
	CHECK(gethostbyname("localhost") != NULL);

	return 0;
}

static int
_link_open(void)
{
	static net_serial_t serial;

	serial.read = _host->read;
	serial.write = _host->write;
	serial.work = _host->work;

	const net_link_config_t config = {.serial = &serial, .end = (net_link_end_t)_host->end, .seed = _host->seed};

	CHECK(net_link_open(&config));

	return 0;
}

static int
_link_wait(uint32_t limit_ms)
{
	const uint32_t start = __net_ms_get();

	while (!net_link_up()) {
		CHECK((__net_ms_get() - start) < limit_ms);
		_pass(1);
	}

	return 0;
}

// The echo's two programs as they are. Each stays until the other has all it was sent.
static int
_echo(bool server, const char *bytes)
{
	char *server_arguments[] = {"echo", "server", "7", "1", NULL};
	char *client_arguments[] = {"echo", "client", "link", "7", (char *)bytes, NULL};

	if ((_link_open() != 0) || (_link_wait(60000) != 0)) {
		return 1;
	}

	if (!server) {
		_pass(100);
	}

	const int result = server ? echo_main(4, server_arguments) : echo_main(5, client_arguments);

	_pass(3000);

	return result;
}

static int
_greeting(void)
{
	if ((_link_open() != 0) || (_link_wait(3000) != 0)) {
		return 1;
	}

	const bool first = (net_link_end_get() == NET_LINK_END_FIRST);

	CHECK((_host->end == 0) || (net_link_end_get() == (net_link_end_t)_host->end));

	// A datagram each way, by the name.
	const int fd = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in in = _at(INADDR_ANY, PORT);
	socklen_t length = sizeof(in);
	struct addrinfo hints;
	struct addrinfo *found;
	uint32_t address;
	uint8_t big[NET_LINK_MTU];

	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = SOCK_DGRAM;
	CHECK(bind(fd, (const struct sockaddr *)&in, sizeof(in)) == 0);
	_pass(50);
	CHECK(getaddrinfo("link", "7000", &hints, &found) == 0);
	address = ((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr;
	CHECK(address == htonl(first ? NET_LINK_ADDRESS_SECOND : NET_LINK_ADDRESS_FIRST));
	CHECK(sendto(fd, &address, sizeof(address), 0, found->ai_addr, found->ai_addrlen) == sizeof(address));
	CHECK(recvfrom(fd, &address, sizeof(address), 0, (struct sockaddr *)&in, &length) == sizeof(address));
	// What it sent is this end's own address, and it came from the other's.
	CHECK(address == htonl(first ? NET_LINK_ADDRESS_FIRST : NET_LINK_ADDRESS_SECOND));
	CHECK(in.sin_addr.s_addr == ((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr);

	// The largest one, and one byte more.
	// The two bytes that are escaped, and nothing else: as long as a packet gets on the line.
	for (size_t i = 0; i < sizeof(big); i++) {
		big[i] = (uint8_t)(0x7E - (i & 1));
	}
	CHECK(sendto(fd, big, NET_LINK_MTU - 28, 0, found->ai_addr, found->ai_addrlen) == (NET_LINK_MTU - 28));
	CHECK_FAILS(sendto(fd, big, NET_LINK_MTU - 27, 0, found->ai_addr, found->ai_addrlen), EMSGSIZE);
	memset(big, 0, sizeof(big));
	CHECK(recv(fd, big, sizeof(big), 0) == (NET_LINK_MTU - 28));
	CHECK((big[0] == 0x7E) && (big[NET_LINK_MTU - 29] == 0x7D));
	freeaddrinfo(found);
	CHECK(close(fd) == 0);
	_pass(500);

	return 0;
}

// The second machine is switched off in the middle of a connection and comes back as another one.
static int
_restart(bool stays)
{
	uint8_t byte;

	if ((_link_open() != 0) || (_link_wait(3000) != 0)) {
		return 1;
	}

	if (stays) {
		const net_link_end_t end = net_link_end_get();
		const int listener = _listener(PORT, 1);
		const int fd = accept(listener, NULL, NULL);

		CHECK(fd >= 0);
		CHECK(recv(fd, &byte, 1, 0) == 1);
		while (net_link_up()) {
			_pass(1);
		}
		// By the other's silence, before it is back.
		_pass(200);
		CHECK(!net_link_up());
		if (_link_wait(20000) != 0) {
			return 1;
		}
		CHECK(net_link_end_get() == end);

		// Somebody else answers now, who doesn't know the connection.
		CHECK(send(fd, "?", 1, 0) == 1);
		CHECK_FAILS(recv(fd, &byte, 1, 0), ECONNRESET);
		CHECK(close(fd) == 0);

		const int again = accept(listener, NULL, NULL);

		CHECK(again >= 0);
		CHECK((recv(again, &byte, 1, 0) == 1) && (byte == 'b'));
		CHECK((close(again) == 0) && (close(listener) == 0));
		_pass(500);
		return 0;
	}

	const uint32_t peer = (net_link_end_get() == NET_LINK_END_FIRST) ? NET_LINK_ADDRESS_SECOND : NET_LINK_ADDRESS_FIRST;
	const struct linger none = {.l_onoff = 1, .l_linger = 0};
	int fd;

	_pass(100);
	fd = _connected(peer, PORT);
	CHECK(fd >= 0);
	CHECK(send(fd, "a", 1, 0) == 1);
	_pass(100);
	net_link_close();
	CHECK(setsockopt(fd, SOL_SOCKET, SO_LINGER, &none, sizeof(none)) == 0);
	CHECK(close(fd) == 0);
	_pass(4000);

	if ((_link_open() != 0) || (_link_wait(3000) != 0)) {
		return 1;
	}
	_pass(1000);
	fd = _connected((net_link_end_get() == NET_LINK_END_FIRST) ? NET_LINK_ADDRESS_SECOND : NET_LINK_ADDRESS_FIRST, PORT);
	CHECK(fd >= 0);
	CHECK(send(fd, "b", 1, 0) == 1);
	CHECK(recv(fd, &byte, 1, 0) == 0);
	CHECK(close(fd) == 0);
	_pass(500);

	return 0;
}

// Two that ask for the same end, or a line joined to itself.
static int
_never(void)
{
	if (_link_open() != 0) {
		return 1;
	}
	_pass(5000);
	CHECK(!net_link_up());

	return 0;
}

// Names are asked of the server the provider gave, and its address is this machine's own by then.
static int
_dials(const char *password, bool allow_pap, net_ppp_state_t end)
{
	static net_serial_t serial;
	const uint32_t start = __net_ms_get();

	serial.read = _host->read;
	serial.write = _host->write;
	serial.work = _host->work;

	const net_ppp_config_t config = {.serial = &serial, .user = ISP_USER, .password = password, .allow_pap = allow_pap,
	    .seed = _host->seed};

	CHECK(net_ppp_open(&config));
	CHECK(!net_ppp_open(&config));
	while (net_ppp_state_get() == NET_PPP_CONNECTING) {
		CHECK((__net_ms_get() - start) < 60000);
		_pass(1);
	}
	CHECK(net_ppp_state_get() == end);
	if (end != NET_PPP_UP) {
		return 0;
	}

	char *arguments[] = {"echo", "client", "echo.test", "7", "5000", NULL};
	struct addrinfo hints;
	struct addrinfo *found;

	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = SOCK_STREAM;
	CHECK(getaddrinfo("echo.test", "7", &hints, &found) == 0);
	CHECK(((struct sockaddr_in *)found->ai_addr)->sin_addr.s_addr == htonl(ISP_ADDRESS));

	const int fd = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in own;
	socklen_t length = sizeof(own);

	CHECK(connect(fd, found->ai_addr, found->ai_addrlen) == 0);
	CHECK(getsockname(fd, (struct sockaddr *)&own, &length) == 0);
	CHECK(own.sin_addr.s_addr == htonl(ISP_CALLER_ADDRESS));
	CHECK(close(fd) == 0);
	freeaddrinfo(found);

	CHECK(echo_main(5, arguments) == 0);
	_pass(1000);

	net_ppp_close();
	while (net_ppp_state_get() == NET_PPP_CONNECTING) {
		CHECK((__net_ms_get() - start) < 200000);
		_pass(1);
	}
	CHECK(net_ppp_state_get() == NET_PPP_CLOSED);

	return 0;
}

// The provider: names and an echo, until the caller goes. With `connects` false nobody gets that far.
static int
_provides(isp_ask_t ask, bool connects)
{
	uint8_t bytes[512];
	uint32_t start = __net_ms_get();

	CHECK(isp_open(_host, ask));

	const int names = socket(AF_INET, SOCK_DGRAM, 0);
	const struct sockaddr_in in = _at(INADDR_ANY, 53);
	const int listener = _listener(7, 1);
	int fd = -1;

	CHECK(bind(names, (const struct sockaddr *)&in, sizeof(in)) == 0);
	CHECK(fcntl(listener, F_SETFL, O_NONBLOCK) == 0);

	if (!connects) {
		while ((__net_ms_get() - start) < 5000) {
			CHECK(!isp_up());
			_pass(1);
		}
	}

	while (connects && !isp_up()) {
		CHECK((__net_ms_get() - start) < 60000);
		_pass(1);
	}
	while (isp_up()) {
		ssize_t size;

		CHECK((__net_ms_get() - start) < 200000);
		isp_names_answer(names);
		if (fd < 0) {
			fd = accept(listener, NULL, NULL);
		} else if ((size = recv(fd, bytes, sizeof(bytes), MSG_DONTWAIT)) > 0) {
			CHECK(send(fd, bytes, (size_t)size, 0) == size);
		} else if (size == 0) {
			(void)shutdown(fd, SHUT_WR);
		}
		_pass(1);
	}
	CHECK(connects == (fd >= 0));
	CHECK((fd < 0) || (close(fd) == 0));
	CHECK((close(names) == 0) && (close(listener) == 0));
	start = __net_ms_get();
	while (!isp_close()) {
		CHECK((__net_ms_get() - start) < 20000);
		_pass(1);
	}

	return 0;
}

static int
_line_open(const char *user)
{
	static net_serial_t serial;

	serial.read = _host->read;
	serial.write = _host->write;
	serial.work = _host->work;

	const net_ppp_config_t config = {.serial = &serial, .user = user, .password = ISP_PASSWORD, .seed = _host->seed};

	CHECK(net_ppp_open(&config));

	return 0;
}

static int
_line_close(void)
{
	const uint32_t start = __net_ms_get();

	net_ppp_close();
	while (net_ppp_state_get() == NET_PPP_CONNECTING) {
		CHECK((__net_ms_get() - start) < 60000);
		_pass(1);
	}
	CHECK(net_ppp_state_get() == NET_PPP_CLOSED);

	return 0;
}

// Requests that make the longest answers. The guards around lwIP's buffers (MEM_OVERFLOW_CHECK) say when one is passed.
static int
_flooded(void)
{
	char name[257];

	memset(name, 'n', sizeof(name));
	name[256] = '\0';

	const net_ppp_config_t config = {.serial = &(const net_serial_t){.work = _host->work}, .user = name, .password = ""};

	CHECK(!net_ppp_open(&config));
	if (_line_open(ISP_USER) != 0) {
		return 1;
	}
	_pass(5000);
	CHECK(net_ppp_state_get() == NET_PPP_CONNECTING);

	return _line_close();
}

// Each option as many times as `size` has room for.
static void
_request_send(uint8_t id, const uint8_t *option, uint32_t size)
{
	static uint8_t bytes[ISP_FRAME_MAX];
	const uint32_t whole = 4 + (((size - 4) / option[1]) * option[1]);

	bytes[0] = 1;
	bytes[1] = id;
	bytes[2] = (uint8_t)(whole >> 8);
	bytes[3] = (uint8_t)whole;
	for (uint32_t i = 4; i < whole; i++) {
		bytes[i] = option[(i - 4) % option[1]];
	}
	isp_frame_send(ISP_PROTOCOL_LCP, bytes, whole);
}

static int
_floods(const uint8_t *option, uint32_t size)
{
	const uint32_t start = __net_ms_get();
	uint8_t id = 0;

	isp_raw_open(_host);
	while ((__net_ms_get() - start) < 5000) {
		// After five Naks lwIP rejects instead.
		if ((((__net_ms_get() - start) % 1000) == 500) && (id < 4)) {
			_request_send(++id, option, size);
		}
		isp_raw_turn();
		_pass(1);
	}

	return 0;
}

#define CHALLENGES		64

// Challenges it can't answer, and its heap after them.
static int
_challenged(const char *user)
{
	const uint32_t start = __net_ms_get();

	if (_line_open(user) != 0) {
		return 1;
	}
	while (net_ppp_state_get() == NET_PPP_CONNECTING) {
		CHECK((__net_ms_get() - start) < 60000);
		_pass(1);
	}
	CHECK(net_ppp_state_get() == NET_PPP_UP);
	_pass(500);

	const uint32_t left = isp_heap_left();

	CHECK(left > 0);
	_pass(5000);
	CHECK(isp_heap_left() == left);
	CHECK(net_ppp_state_get() == NET_PPP_UP);

	return _line_close();
}

static int
_challenges(isp_ask_t ask)
{
	// A challenge of no bytes, and one that says it has 200 and has 2.
	static const uint8_t challenges[2][7] = {{1, 1, 0, 4}, {1, 2, 0, 7, 200, 1, 2}};
	const uint32_t start = __net_ms_get();

	CHECK(isp_open(_host, ask));
	while (!isp_up()) {
		CHECK((__net_ms_get() - start) < 60000);
		_pass(1);
	}
	_pass(2000);
	for (int i = 0; i < CHALLENGES; i++) {
		isp_frame_send(ISP_PROTOCOL_CHAP, challenges[i & 1], challenges[i & 1][3]);
		_pass(20);
	}
	while (isp_up()) {
		CHECK((__net_ms_get() - start) < 60000);
		_pass(1);
	}
	while (!isp_close()) {
		CHECK((__net_ms_get() - start) < 80000);
		_pass(1);
	}

	return 0;
}

// RFC 1661's options: a unit of 1 byte, below what lwIP takes, and an authentication nobody has.
static const uint8_t _option_unit[4] = {1, 4, 0, 1};
static const uint8_t _option_login[4] = {3, 4, 0xC1, 0x23};

END_EXPORT int
end_run(const end_host_t *host, const char *part, end_counts_t *counts)
{
	int result = 1;

	_host = host;
	net_wait_set(_wait, NULL);

	if (strcmp(part, "stream") == 0) {
		result = _stream();
	} else if (strcmp(part, "datagram") == 0) {
		result = _datagram();
	} else if (strcmp(part, "errors") == 0) {
		result = _errors();
	} else if (strcmp(part, "waiting") == 0) {
		result = _waiting();
	} else if (strcmp(part, "names") == 0) {
		result = _names();
	} else if (strcmp(part, "greeting") == 0) {
		result = _greeting();
	} else if (strcmp(part, "stays") == 0) {
		result = _restart(true);
	} else if (strcmp(part, "restarts") == 0) {
		result = _restart(false);
	} else if (strcmp(part, "never") == 0) {
		result = _never();
	} else if (strcmp(part, "server") == 0) {
		result = _echo(true, NULL);
	} else if (strncmp(part, "client ", 7) == 0) {
		result = _echo(false, &part[7]);
	} else if (strcmp(part, "dials") == 0) {
		result = _dials(ISP_PASSWORD, false, NET_PPP_UP);
	} else if (strcmp(part, "dials pap") == 0) {
		result = _dials(ISP_PASSWORD, true, NET_PPP_UP);
	} else if (strcmp(part, "dials chap only") == 0) {
		result = _dials(ISP_PASSWORD, false, NET_PPP_LOST);
	} else if (strcmp(part, "dials wrong") == 0) {
		result = _dials("another", false, NET_PPP_REFUSED);
	} else if (strcmp(part, "provides") == 0) {
		result = _provides(ISP_ASKS_CHAP, true);
	} else if (strcmp(part, "provides pap") == 0) {
		result = _provides(ISP_ASKS_PAP, true);
	} else if (strcmp(part, "refuses pap") == 0) {
		result = _provides(ISP_ASKS_PAP, false);
	} else if (strcmp(part, "refuses") == 0) {
		result = _provides(ISP_ASKS_CHAP, false);
	} else if (strcmp(part, "flooded") == 0) {
		result = _flooded();
	} else if (strcmp(part, "floods units") == 0) {
		result = _floods(_option_unit, ISP_FRAME_MAX);
	} else if (strcmp(part, "floods logins") == 0) {
		// 102 of them, whose Nak is of 510 bytes: within lwIP's buffer for it, and past the request's.
		result = _floods(_option_login, 4 + (102 * sizeof(_option_login)));
	} else if (strcmp(part, "floods short logins") == 0) {
		// The most that a pool buffer holds with the protocol before it.
		result = _floods(_option_login, 126);
	} else if (strcmp(part, "challenged") == 0) {
		result = _challenged(ISP_USER);
	} else if (strcmp(part, "challenged unready") == 0) {
		result = _challenged(NULL);
	} else if (strcmp(part, "challenges") == 0) {
		result = _challenges(ISP_ASKS_CHAP);
	} else if (strcmp(part, "challenges unready") == 0) {
		result = _challenges(ISP_ASKS_NOTHING);
	}

	net_link_counts_t link;

	net_link_counts_get(&link);
	counts->sent = link.sent;
	counts->received = link.received;
	counts->damaged = link.damaged;
	counts->waits = _waits;
	net_link_close();

	return result;
}
