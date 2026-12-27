/**
 *    Name:         port.c
 *    Description:  The line to a console for janus reload (#28): a serial port at any rate, or the emulator's serial port
 *                  on this PC (tcp:<port>, chevoz's --sci-port).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The console's rates divide its CPU's clock and none is a PC's usual one (docs/pc-link.md), so a port is opened at a
 *    number and not at one of termios's constants: Windows takes any, Linux with TCSETS2 and BOTHER, macOS with
 *    IOSSIOSPEED. //? The Linux and macOS halves haven't been compiled yet.
 */

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
/* The kernel's termios2, which has the rate as a number. <termios.h> declares the same names: not with it. */
#include <asm/termbits.h>
#else
#include <termios.h>
#endif
#ifdef __APPLE__
#include <IOKit/serial/ioss.h>
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"

#define TCP_PREFIX "tcp:"
/* A write goes in pieces of this many bytes, and the wait is for one of them, not for the whole asset. */
#define PIECE 256
#define PIECE_WAIT_MS 10000

/* The TCP port of "tcp:<port>", on this PC only; 0 when name is a serial port's. */
static unsigned tcp_of(const char *name)
{
	if (strncmp(name, TCP_PREFIX, strlen(TCP_PREFIX)) != 0) return 0;
	unsigned long n = strtoul(name + strlen(TCP_PREFIX), NULL, 10);
	return (n > 0 && n <= 65535) ? (unsigned)n : 65536;
}

static struct sockaddr_in local_address(unsigned tcp)
{
	struct sockaddr_in a;
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)tcp);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	return a;
}

#ifdef _WIN32

static HANDLE serial = INVALID_HANDLE_VALUE;
static SOCKET sock = INVALID_SOCKET;

void sleep_ms(unsigned ms)
{
	Sleep(ms);
}

static int serial_open(const char *name, unsigned long speed)
{
	/* A port past COM9 opens only by its device path. */
	char path[256];
	int n = snprintf(path, sizeof(path), "%s%s", strncmp(name, "\\\\", 2) == 0 ? "" : "\\\\.\\", name);
	if (n < 0 || (size_t)n >= sizeof(path)) return -1;
	serial = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (serial == INVALID_HANDLE_VALUE) {
		fprintf(stderr, "janus: %s: the port doesn't open (Windows error %lu)\n", name, GetLastError());
		return -1;
	}
	DCB dcb;
	memset(&dcb, 0, sizeof(dcb));
	dcb.DCBlength = sizeof(dcb);
	if (GetCommState(serial, &dcb)) {
		dcb.BaudRate = speed;
		dcb.ByteSize = 8;
		dcb.Parity = NOPARITY;
		dcb.StopBits = ONESTOPBIT;
		dcb.fBinary = TRUE;
		dcb.fParity = FALSE;
		dcb.fOutxCtsFlow = FALSE;
		dcb.fOutxDsrFlow = FALSE;
		dcb.fDsrSensitivity = FALSE;
		dcb.fDtrControl = DTR_CONTROL_ENABLE;
		dcb.fRtsControl = RTS_CONTROL_ENABLE;
		dcb.fOutX = FALSE;
		dcb.fInX = FALSE;
		dcb.fNull = FALSE;
		dcb.fErrorChar = FALSE;
		dcb.fAbortOnError = FALSE;
		if (SetCommState(serial, &dcb)) return 0;
	}
	fprintf(stderr, "janus: %s doesn't take %lu bits a second (Windows error %lu)\n", name, speed, GetLastError());
	port_close();
	return -1;
}

static int tcp_open(unsigned tcp)
{
	WSADATA data;
	if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return -1;
	struct sockaddr_in a = local_address(tcp);
	sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (sock != INVALID_SOCKET && connect(sock, (struct sockaddr *)&a, sizeof(a)) == 0) return 0;
	port_close();
	return -1;
}

void port_close(void)
{
	if (serial != INVALID_HANDLE_VALUE) CloseHandle(serial);
	if (sock != INVALID_SOCKET) closesocket(sock);
	serial = INVALID_HANDLE_VALUE;
	sock = INVALID_SOCKET;
}

static int piece_write(const char *data, size_t size)
{
	if (sock != INVALID_SOCKET) return send(sock, data, (int)size, 0);
	COMMTIMEOUTS wait = { 0, 0, 0, 0, PIECE_WAIT_MS };
	DWORD done = 0;
	if (!SetCommTimeouts(serial, &wait) || !WriteFile(serial, data, (DWORD)size, &done, NULL)) return -1;
	return (int)done;
}

/* What there is, up to size; 0 when nothing came. */
static int piece_read(char *data, size_t size, unsigned wait_ms)
{
	if (sock != INVALID_SOCKET) {
		fd_set set;
		struct timeval wait = { (long)(wait_ms / 1000), (long)(wait_ms % 1000) * 1000 };
		FD_ZERO(&set);
		FD_SET(sock, &set);
		int ready = select(0, &set, NULL, NULL, &wait);
		if (ready <= 0) return ready;
		int n = recv(sock, data, (int)size, 0);
		return n > 0 ? n : -1;
	}
	/* These three together: back with the first bytes there are, or after the constant with none. */
	COMMTIMEOUTS wait = { MAXDWORD, MAXDWORD, wait_ms > 0 ? wait_ms : 1, 0, PIECE_WAIT_MS };
	DWORD done = 0;
	if (!SetCommTimeouts(serial, &wait) || !ReadFile(serial, data, (DWORD)size, &done, NULL)) return -1;
	return (int)done;
}

#else

static int line = -1;

void sleep_ms(unsigned ms)
{
	struct timespec t = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000L };
	nanosleep(&t, NULL);
}

/* 8 bits, no parity, 1 stop bit, no flow control, the bytes as they are, at speed. */
static int serial_set(int fd, unsigned long speed)
{
#ifdef __linux__
	struct termios2 t;
	if (ioctl(fd, TCGETS2, &t) != 0) return -1;
#else
	struct termios t;
	if (tcgetattr(fd, &t) != 0) return -1;
#endif
	t.c_iflag = IGNBRK;
	t.c_oflag = 0;
	t.c_lflag = 0;
	t.c_cflag = CS8 | CREAD | CLOCAL;
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
#ifdef __linux__
	t.c_cflag |= BOTHER;
	t.c_ispeed = (speed_t)speed;
	t.c_ospeed = (speed_t)speed;
	return ioctl(fd, TCSETS2, &t);
#elif defined(__APPLE__)
	/* tcsetattr refuses a rate that isn't one of its own: a usual one first, and then the number. */
	speed_t number = (speed_t)speed;
	if (cfsetspeed(&t, B9600) != 0 || tcsetattr(fd, TCSANOW, &t) != 0) return -1;
	return ioctl(fd, IOSSIOSPEED, &number);
#else
	/* The BSDs' speed_t is the number itself. */
	if (cfsetspeed(&t, (speed_t)speed) != 0) return -1;
	return tcsetattr(fd, TCSANOW, &t);
#endif
}

static int serial_open(const char *name, unsigned long speed)
{
	/* O_NONBLOCK, or the open waits for a carrier on a port that has the line. */
	line = open(name, O_RDWR | O_NOCTTY | O_NONBLOCK);
	if (line < 0) {
		fprintf(stderr, "janus: %s: %s\n", name, strerror(errno));
		return -1;
	}
	if (serial_set(line, speed) == 0) return 0;
	fprintf(stderr, "janus: %s doesn't take %lu bits a second: %s\n", name, speed, strerror(errno));
	port_close();
	return -1;
}

static int tcp_open(unsigned tcp)
{
	struct sockaddr_in a = local_address(tcp);
	line = socket(AF_INET, SOCK_STREAM, 0);
	if (line >= 0 && connect(line, (struct sockaddr *)&a, sizeof(a)) == 0) return 0;
	port_close();
	return -1;
}

void port_close(void)
{
	if (line >= 0) close(line);
	line = -1;
}

/* select and not poll: macOS's poll doesn't take a terminal in every version. */
static int line_ready(int writing, unsigned wait_ms)
{
	fd_set set;
	struct timeval wait;
	if (line < 0 || line >= FD_SETSIZE) return -1;
	wait.tv_sec = (time_t)(wait_ms / 1000);
	wait.tv_usec = (suseconds_t)(wait_ms % 1000) * 1000;
	FD_ZERO(&set);
	FD_SET(line, &set);
	return select(line + 1, writing ? NULL : &set, writing ? &set : NULL, NULL, &wait);
}

static int piece_write(const char *data, size_t size)
{
	if (line_ready(1, PIECE_WAIT_MS) <= 0) return -1;
	return (int)write(line, data, size);
}

static int piece_read(char *data, size_t size, unsigned wait_ms)
{
	int ready = line_ready(0, wait_ms);
	if (ready <= 0) return ready;
	int n = (int)read(line, data, size);
	return n > 0 ? n : -1;
}

#endif

int port_open(const char *name, unsigned long speed)
{
	unsigned tcp = tcp_of(name);
	port_close();
	if (tcp == 0) return serial_open(name, speed);
	if (tcp <= 65535 && tcp_open(tcp) == 0) return 0;
	fprintf(stderr, "janus: %s: no emulator listens there (chevoz's --sci-port says its port)\n", name);
	return -1;
}

int port_write(const void *data, size_t size)
{
	const char *p = (const char *)data;
	while (size > 0) {
		int n = piece_write(p, size < PIECE ? size : PIECE);
		if (n <= 0) return -1;
		p += n;
		size -= (size_t)n;
	}
	return 0;
}

int port_read(void *data, size_t size, unsigned wait_ms)
{
	size_t got = 0;
	while (got < size) {
		int n = piece_read((char *)data + got, size - got, wait_ms);
		if (n < 0) return -1;
		if (n == 0) break;
		got += (size_t)n;
	}
	return (int)got;
}

void port_drain(void)
{
	char scrap[PIECE];
	while (piece_read(scrap, sizeof(scrap), 50) > 0) {}
}
