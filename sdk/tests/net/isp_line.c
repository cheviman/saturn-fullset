/**
 *    Name:         isp_line.c
 *    Description:  The phone line of the PC's provider (isp_server.c): a TCP connection, chevoz's --modem-line's far end.
 *                  Built without libnet's names, as these are the PC's sockets (cheviman/saturn-chevoz#355)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
typedef SOCKET socket_t;
#define NO_SOCKET	INVALID_SOCKET
#define socket_close	closesocket
#else
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int socket_t;
#define NO_SOCKET	(-1)
#define socket_close	close
#endif

#include "isp_line.h"

static socket_t _listener = NO_SOCKET;
static socket_t _call = NO_SOCKET;
static bool _gone;

static bool
_readable(socket_t fd, uint32_t limit_ms)
{
	fd_set set;
	struct timeval limit = {.tv_sec = (long)(limit_ms / 1000), .tv_usec = (long)((limit_ms % 1000) * 1000)};

	FD_ZERO(&set);
	FD_SET(fd, &set);

	return (select((int)fd + 1, &set, NULL, NULL, &limit) > 0);
}

uint16_t
isp_line_listen(void)
{
	struct sockaddr_in in;
#ifdef _WIN32
	WSADATA data;
	int length = sizeof(in);

	if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
		return 0;
	}
#else
	socklen_t length = sizeof(in);
#endif

	memset(&in, 0, sizeof(in));
	in.sin_family = AF_INET;
	in.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	_listener = socket(AF_INET, SOCK_STREAM, 0);
	if ((_listener == NO_SOCKET) || (bind(_listener, (struct sockaddr *)&in, sizeof(in)) != 0) ||
	    (listen(_listener, 1) != 0) || (getsockname(_listener, (struct sockaddr *)&in, &length) != 0)) {
		return 0;
	}

	return ntohs(in.sin_port);
}

bool
isp_line_accept(uint32_t limit_ms)
{
	if (!_readable(_listener, limit_ms)) {
		return false;
	}
	_call = accept(_listener, NULL, NULL);
	if (_call == NO_SOCKET) {
		return false;
	}

	const int one = 1;

	(void)setsockopt(_call, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
	// A call that was answered: no other is.
	(void)socket_close(_listener);
	_listener = NO_SOCKET;

	return true;
}

uint32_t
isp_line_read(void *work, uint8_t *bytes, uint32_t size)
{
	(void)work;
	if ((_call == NO_SOCKET) || !_readable(_call, 0)) {
		return 0;
	}

	const int got = (int)recv(_call, (char *)bytes, (int)size, 0);

	if (got <= 0) {
		_gone = true;
		isp_line_close();
		return 0;
	}

	return (uint32_t)got;
}

uint32_t
isp_line_write(void *work, const uint8_t *bytes, uint32_t size)
{
	(void)work;
	if (_call == NO_SOCKET) {
		return 0;
	}
#ifdef _WIN32
	const int sent = send(_call, (const char *)bytes, (int)size, 0);
#elif defined(MSG_NOSIGNAL)
	const int sent = (int)send(_call, bytes, size, MSG_NOSIGNAL);
#else
	const int sent = (int)send(_call, bytes, size, 0);
#endif

	return (sent < 0) ? 0 : (uint32_t)sent;
}

bool
isp_line_gone(void)
{
	return _gone;
}

void
isp_line_close(void)
{
	if (_call != NO_SOCKET) {
		(void)socket_close(_call);
		_call = NO_SOCKET;
	}
}

uint32_t
isp_line_ms(void)
{
#ifdef _WIN32
	return (uint32_t)GetTickCount64();
#else
	struct timespec now;

	(void)clock_gettime(CLOCK_MONOTONIC, &now);

	return (uint32_t)(((uint64_t)now.tv_sec * 1000) + (uint64_t)(now.tv_nsec / 1000000));
#endif
}

void
isp_line_sleep(void)
{
#ifdef _WIN32
	Sleep(1);
#else
	const struct timespec ms = {.tv_sec = 0, .tv_nsec = 1000000};

	(void)nanosleep(&ms, NULL);
#endif
}
