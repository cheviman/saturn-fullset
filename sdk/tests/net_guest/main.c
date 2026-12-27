/**
 *    Name:         main.c
 *    Description:  libnet on the Saturn (#47), run by tests/net_disc.py: its calls over the loopback, what they cost, what a
 *                  character costs the SCI's interrupts, and two machines joined by their SCIs
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The answers go by the emulator's debug port, a line each, as the SCI is the link's: "ok <what>", "FAIL <what>" and
 *    "cost <what> <cycles>". "end" is the last one.
 */

#include <janus.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <net.h>

// Mednafen's debug port, which chevoz's --mednafen-debug writes to a file.
#define DEBUG_PORT		0x22100001UL

#define PORT			7000
#define CYCLES_PER_TICK		8	// cpu_perf_init()'s phi/8
#define REPEATS			16
#define STREAM_SIZE		20000
#define ROUND_TRIPS		60
#define STATE_SIZE		32
#define LINK_LIMIT_MS		8000
// Both within a frame, from the end of a V-blank's work on: with one more V-blank in one of the two measurements, its work is
// charged to the characters.
#define IDLE_LOOPS		20000
#define SCI_BYTES		55	// 150,000 cycles of the loop's 162,000
#define SCI_FRAMES		60
#ifndef GUEST_RATE
#define GUEST_RATE		0	// the library's own
#endif

static volatile uint32_t _vblanks;
static uint8_t _bytes[1024];
// The loop with no character coming nor going, ticks.
static uint32_t _quiet;

static void
_line(const char *format, ...)
{
	char text[96];
	va_list arguments;

	va_start(arguments, format);
	(void)vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);

	for (const char *c = text; *c != '\0'; c++) {
		*(volatile uint8_t *)DEBUG_PORT = (uint8_t)*c;
	}
	*(volatile uint8_t *)DEBUG_PORT = '\n';
}

static bool
_check(bool good, const char *what)
{
	_line("%s %s", good ? "ok" : "FAIL", what);

	return good;
}

static void
_vblank_in(void *work __unused)
{
	_vblanks++;
}

static uint32_t
_ms(void)
{
	return (cpu_perf_ticks_us(cpu_perf_count_get(), CPU_FRT_CLOCK_DIV_8, cpu_perf_clock_get()) / 1000);
}

static struct sockaddr_in
_at(uint32_t address)
{
	struct sockaddr_in in;

	(void)memset(&in, 0, sizeof(in));
	in.sin_family = AF_INET;
	in.sin_port = htons(PORT);
	in.sin_addr.s_addr = htonl(address);

	return in;
}

// The least of REPEATS, in cycles: the rest have an interrupt in them.
#define COST(what, call) do { \
	uint32_t least = UINT32_MAX; \
	for (uint32_t i = 0; i < REPEATS; i++) { \
		const uint32_t start = cpu_perf_count_get(); \
		call; \
		const uint32_t ticks = cpu_perf_count_get() - start; \
		least = (ticks < least) ? ticks : least; \
		net_poll(); \
		net_poll(); \
		(void)recv(b, _bytes, sizeof(_bytes), MSG_DONTWAIT); \
	} \
	_line("cost %s %lu", what, (unsigned long)(least * CYCLES_PER_TICK)); \
} while (0)

static void
_waiting(void)
{
	// A blocking call, and the V-blank's work while it waits.
	const int c = socket(AF_INET, SOCK_DGRAM, 0);
	const struct timeval limit = {.tv_sec = 0, .tv_usec = 200000};
	const uint32_t before = _vblanks;
	const uint32_t ms = _ms();

	(void)setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
	_check((recv(c, _bytes, 1, 0) == -1) && (errno == EAGAIN), "a recv() that waits gives up at its time");

	const uint32_t waited = _ms() - ms;
	const uint32_t blanks = _vblanks - before;

	_line("info waited %lu ms, %lu V-blanks", (unsigned long)waited, (unsigned long)blanks);
	_check((waited >= 200) && (waited <= 203), "it waits what it was told");
	_check((blanks >= 11) && (blanks <= 13), "the V-blanks go on meanwhile");
	(void)close(c);
}

// Both ends here.
static void
_stream(void)
{
	const struct sockaddr_in in = _at(INADDR_LOOPBACK);
	const int listener = socket(AF_INET, SOCK_STREAM, 0);
	const int d = socket(AF_INET, SOCK_STREAM, 0);

	(void)bind(listener, (const struct sockaddr *)&in, sizeof(in));
	_check(listen(listener, 1) == 0, "a listener");
	_check(connect(d, (const struct sockaddr *)&in, sizeof(in)) == 0, "a connection over the loopback");

	const int b = accept(listener, NULL, NULL);

	_check(b >= 0, "accepted");
	COST("send 32 of a stream", (void)send(d, _bytes, 32, MSG_DONTWAIT));
	COST("send 512 of a stream", (void)send(d, _bytes, 512, MSG_DONTWAIT));

	// Weak names (libjanus's file.c): a socket's close() here, a file's there.
	_check((close(b) == 0) && (close(d) == 0) && (close(listener) == 0), "closed");
	_check((close(5) == -1) && (errno == EBADF), "a file's descriptor that isn't open");
}

static void
_loopback(void)
{
	struct sockaddr_in in = _at(INADDR_LOOPBACK);
	const int a = socket(AF_INET, SOCK_DGRAM, 0);
	const int b = socket(AF_INET, SOCK_DGRAM, 0);

	_check((a >= 0) && (bind(b, (const struct sockaddr *)&in, sizeof(in)) == 0), "a datagram socket bound");
	_check(connect(a, (const struct sockaddr *)&in, sizeof(in)) == 0, "a datagram socket connected");
	(void)memset(_bytes, 0x5A, sizeof(_bytes));
	_check(send(a, _bytes, 64, 0) == 64, "a datagram sent");
	_check(recv(b, _bytes, sizeof(_bytes), 0) == 64, "a datagram back over the loopback");

	COST("net_poll idle", net_poll());
	COST("recv with nothing", (void)recv(b, _bytes, sizeof(_bytes), MSG_DONTWAIT));
	COST("send a datagram of 32", (void)send(a, _bytes, 32, 0));
	COST("send a datagram of 512", (void)send(a, _bytes, 512, 0));
	(void)send(a, _bytes, 32, 0);

	uint32_t start = cpu_perf_count_get();

	net_poll();

	uint32_t ticks = cpu_perf_count_get() - start;
	_line("cost net_poll with a datagram of 32 %lu", (unsigned long)(ticks * CYCLES_PER_TICK));
	start = cpu_perf_count_get();
	(void)recv(b, _bytes, sizeof(_bytes), MSG_DONTWAIT);
	ticks = cpu_perf_count_get() - start;
	_line("cost recv a datagram of 32 %lu", (unsigned long)(ticks * CYCLES_PER_TICK));
	(void)close(a);
	(void)close(b);

	_waiting();
	_stream();
}

// One copy for every measurement: inlined, each place's own takes a different time per turn.
static uint32_t __noinline
_idle_ticks(void)
{
	const uint32_t start = cpu_perf_count_get();

	for (volatile uint32_t i = 0; i < IDLE_LOOPS; i++) {
	}

	return cpu_perf_count_get() - start;
}

// A character's interrupt, by how much longer a loop takes with them. The master's SCI needs no other end to send. Both
// loops start at the same place of the frame and are longer than the characters, so what the V-blanks take is in both.
static void
_sci_cost(const net_serial_t *serial)
{
	vdp2_tvmd_vblank_in_next_wait(1);

	_quiet = _idle_ticks();

	(void)memset(_bytes, 0x7E, sizeof(_bytes));
	vdp2_tvmd_vblank_in_next_wait(1);
	(void)serial->write(serial->work, _bytes, SCI_BYTES);

	const uint32_t with = _idle_ticks();

	_line("info a loop of %lu cycles, %lu with the characters", (unsigned long)(_quiet * CYCLES_PER_TICK),
	    (unsigned long)(with * CYCLES_PER_TICK));
	_line("cost a character sent %lu", (unsigned long)(((with - _quiet) * CYCLES_PER_TICK) / SCI_BYTES));
}

// One end sends flags for some frames, and the other measures how much less it does while they come. The quiet loop is
// _sci_cost()'s: here the other end may have begun already. Of the frames the shortest, as in some another interrupt falls.
static void
_receive_cost(const net_serial_t *serial, bool sends)
{
	uint32_t shortest = UINT32_MAX;
	uint32_t count = 0;

	if (sends) {
		(void)memset(_bytes, 0x7E, sizeof(_bytes));
		for (uint32_t i = 0; i < SCI_FRAMES; i++) {
			vdp2_tvmd_vblank_in_next_wait(1);
			(void)serial->write(serial->work, _bytes, SCI_BYTES);
		}
		return;
	}

	for (uint32_t i = 0; i < SCI_FRAMES; i++) {
		vdp2_tvmd_vblank_in_next_wait(1);
		(void)serial->read(serial->work, _bytes, sizeof(_bytes));

		const uint32_t with = _idle_ticks();
		const uint32_t came = serial->read(serial->work, _bytes, sizeof(_bytes));

		if ((came >= (SCI_BYTES / 2)) && (with < shortest)) {
			shortest = with;
			count = came;
		}
	}
	if (_check(count != 0, "characters in a frame's loop")) {
		_line("cost a character received %lu, of %lu", (unsigned long)(((shortest - _quiet) * CYCLES_PER_TICK) / count),
		    (unsigned long)count);
	}
}

static void
_two(void)
{
	const net_sci_config_t sci_config = {.rate = GUEST_RATE};
	const net_serial_t * const serial = net_sci_open(&sci_config);

	if (!_check(serial != NULL, "the SCI opened")) {
		return;
	}
	_line("info %lu bit/s", (unsigned long)net_sci_rate_get());
	_sci_cost(serial);

	const net_link_config_t config = {.serial = serial};
	uint32_t start = _ms();

	(void)net_link_open(&config);
	while (!net_link_up() && ((_ms() - start) < LINK_LIMIT_MS)) {
		net_poll();
	}
	if (!net_link_up()) {
		_line("info no other end");
		net_link_close();
		net_sci_close();
		return;
	}

	const bool first = (net_link_end_get() == NET_LINK_END_FIRST);
	struct sockaddr_in in = _at(INADDR_ANY);
	struct sockaddr_in peer = _at(first ? NET_LINK_ADDRESS_SECOND : NET_LINK_ADDRESS_FIRST);
	const struct timeval limit = {.tv_sec = 2, .tv_usec = 0};
	int fd = socket(AF_INET, SOCK_DGRAM, 0);
	uint32_t lost = 0;

	_line("ok the link is up in %lu ms, %s", (unsigned long)(_ms() - start), first ? "first" : "second");
	(void)bind(fd, (const struct sockaddr *)&in, sizeof(in));
	(void)connect(fd, (const struct sockaddr *)&peer, sizeof(peer));
	(void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));

	const int listener = socket(AF_INET, SOCK_STREAM, 0);

	// The loopback's connection left this port in its last wait.
	const int one = 1;

	(void)setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	_check(bind(listener, (const struct sockaddr *)&in, sizeof(in)) == 0, "the port again");
	_check(listen(listener, 1) == 0, "a listener on the link");

	// A game's state there and back.
	if (first) {
		vdp2_tvmd_vblank_in_next_wait(10);
		start = _ms();
		for (uint32_t i = 0; i < ROUND_TRIPS; i++) {
			_bytes[0] = (uint8_t)i;
			(void)send(fd, _bytes, STATE_SIZE, 0);
			if ((recv(fd, _bytes, STATE_SIZE, 0) != STATE_SIZE) || (_bytes[0] != (uint8_t)i)) {
				lost++;
			}
		}
		_line("info a state of %u there and back %lu us", STATE_SIZE, (unsigned long)(((_ms() - start) * 1000) / ROUND_TRIPS));
	} else {
		for (uint32_t i = 0; i < ROUND_TRIPS; i++) {
			if (recv(fd, _bytes, STATE_SIZE, 0) != STATE_SIZE) {
				lost++;
			}
			(void)send(fd, _bytes, STATE_SIZE, 0);
		}
	}
	_check(lost == 0, "every state came");

	// A stream one way.
	uint32_t moved = 0;
	bool good = true;

	if (first) {
		const int from = accept(listener, NULL, NULL);
		ssize_t size;

		start = _ms();
		while ((size = recv(from, _bytes, sizeof(_bytes), 0)) > 0) {
			for (ssize_t i = 0; i < size; i++) {
				good = good && (_bytes[i] == (uint8_t)((moved + (uint32_t)i) * 13));
			}
			moved += (uint32_t)size;
		}
		_line("info %lu bytes in %lu ms", (unsigned long)moved, (unsigned long)(_ms() - start));
		_check(good && (moved == STREAM_SIZE), "the stream came whole");
		(void)close(from);
	} else {
		const int to = socket(AF_INET, SOCK_STREAM, 0);

		_check(connect(to, (const struct sockaddr *)&peer, sizeof(peer)) == 0, "connected over the link");
		while (moved < STREAM_SIZE) {
			const uint32_t size = ((STREAM_SIZE - moved) < sizeof(_bytes)) ? (STREAM_SIZE - moved) : sizeof(_bytes);

			for (uint32_t i = 0; i < size; i++) {
				_bytes[i] = (uint8_t)((moved + i) * 13);
			}
			if (send(to, _bytes, size, 0) != (ssize_t)size) {
				break;
			}
			moved += size;
		}
		(void)shutdown(to, SHUT_WR);
		_check((moved == STREAM_SIZE) && (recv(to, _bytes, 1, 0) == 0), "the stream went whole");
		(void)close(to);
	}

	// So that the other end's last bytes are answered.
	start = _ms();
	while ((_ms() - start) < 1000) {
		net_poll();
	}

	net_sci_counts_t sci;
	net_link_counts_t link;

	net_sci_counts_get(&sci);
	net_link_counts_get(&link);
	_line("info frames sent %lu received %lu damaged %lu full %lu", (unsigned long)link.sent, (unsigned long)link.received,
	    (unsigned long)link.damaged, (unsigned long)link.full);
	_line("info characters overrun %lu framing %lu full %lu", (unsigned long)sci.overruns, (unsigned long)sci.framings,
	    (unsigned long)sci.full);
	_check((sci.overruns + sci.framings + sci.full) == 0, "no character was lost");

	(void)close(fd);
	(void)close(listener);
	net_link_close();
	_receive_cost(serial, first);
	net_sci_close();
}

void
main(void)
{
	cpu_perf_init();
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	_loopback();
	_two();
	_line("end");

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	vdp2_tvmd_display_set();
}
