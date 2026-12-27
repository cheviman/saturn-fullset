/**
 *    Name:         main.c
 *    Description:  libnet's NetLink modem on the Saturn (cheviman/saturn-chevoz#355, #47), run by tests/netlink.py: opens the
 *                  modem, calls, brings PPP up, exchanges bytes over TCP with the PC's server (tests/net/isp_server.c), and
 *                  hangs up
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The answers go by the emulator's debug port and on the screen, a line each: "ok <what>", "FAIL <what>" and
 *    "info <what>". "end" is the last one.
 */

#include <janus.h>

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <net.h>

// Mednafen's debug port, which chevoz's --mednafen-debug writes to a file.
#define DEBUG_PORT		0x22100001UL

#define PORT			7
#define NUMBER			"5551234"
#define BYTES			8192
#define CHUNK			512
// The line's most, bit/s, and what CONNECT says with it.
#define LINE_RATE		28800
#define START_MS		10000
#define CALL_MS			20000
#define PPP_MS			30000
#define EXCHANGE_MS		60000
#define END_MS			10000

static uint8_t _sent[CHUNK];
static uint8_t _came[CHUNK];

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

	dbgio_puts(text);
	dbgio_puts("\n");
	dbgio_flush();
}

static bool
_check(bool good, const char *what)
{
	_line("%s %s", good ? "ok" : "FAIL", what);

	return good;
}

static uint32_t
_ms(void)
{
	return (cpu_perf_ticks_us(cpu_perf_count_get(), CPU_FRT_CLOCK_DIV_8, cpu_perf_clock_get()) / 1000);
}

// A frame of the program's: the network's turn until the next V-blank.
static void
_frame(void)
{
	net_poll();
	vdp2_sync();
	vdp2_sync_wait();
	net_poll();
}

static uint8_t
_pattern(uint32_t place)
{
	return (uint8_t)((place * 7) + (place >> 8) + 3);
}

// The bytes there and back. The server gives each one back with 5AH's bits turned, so what comes is its own.
static void
_exchange(void)
{
	struct sockaddr_in in;

	(void)memset(&in, 0, sizeof(in));
	in.sin_family = AF_INET;
	in.sin_port = htons(PORT);
	// The server's address is the one it gives names with (tests/net/isp.h).
	in.sin_addr.s_addr = htonl(NET_ADDRESS(10, 64, 0, 1));

	const int fd = socket(AF_INET, SOCK_STREAM, 0);

	if (!_check(connect(fd, (const struct sockaddr *)&in, sizeof(in)) == 0, "a connection to the server")) {
		return;
	}

	struct sockaddr_in own;
	socklen_t length = sizeof(own);

	_check((getsockname(fd, (struct sockaddr *)&own, &length) == 0) &&
	    (ntohl(own.sin_addr.s_addr) == NET_ADDRESS(10, 64, 0, 2)), "the address the server gave");
	(void)fcntl(fd, F_SETFL, O_NONBLOCK);

	uint32_t sent = 0;
	uint32_t came = 0;
	uint32_t wrong = 0;
	const uint32_t start = _ms();

	while ((came < BYTES) && ((_ms() - start) < EXCHANGE_MS) && (net_ppp_state_get() == NET_PPP_UP)) {
		if (sent < BYTES) {
			const uint32_t size = ((BYTES - sent) < CHUNK) ? (BYTES - sent) : CHUNK;

			for (uint32_t i = 0; i < size; i++) {
				_sent[i] = _pattern(sent + i);
			}

			const ssize_t taken = send(fd, _sent, size, 0);

			if (taken > 0) {
				sent += (uint32_t)taken;
			}
		}

		_frame();

		ssize_t got;

		while ((got = recv(fd, _came, sizeof(_came), 0)) > 0) {
			for (ssize_t i = 0; i < got; i++) {
				wrong += (_came[i] != (uint8_t)(_pattern(came + (uint32_t)i) ^ 0x5A)) ? 1 : 0;
			}
			came += (uint32_t)got;
			if ((came / 2048) != ((came - (uint32_t)got) / 2048)) {
				_line("info came %lu", (unsigned long)came);
			}
		}
	}

	const uint32_t taken_ms = _ms() - start;

	_line("info exchanged %lu of %u in %lu ms", (unsigned long)came, BYTES, (unsigned long)taken_ms);
	if (net_ppp_state_get() != NET_PPP_UP) {
		const net_ppp_state_t ppp = net_ppp_state_get();
		const net_modem_state_t state = net_modem_state_get();
		const net_modem_result_t result = net_modem_result_get();

		_line("info PPP ended, state %d, modem %d, result %d", ppp, state, result);
		_check(ppp == NET_PPP_LOST, "PPP says the call was lost");
		_check(net_modem_result_get() == NET_MODEM_NO_CARRIER, "the modem says no carrier");
	} else {
		_check(came == BYTES, "every byte came back");
		_check(wrong == 0, "each one as the server changes it");
	}

	(void)close(fd);
}

static void
_run(void)
{
	const net_serial_t * const modem = net_modem_open(NULL);

	if (modem == NULL) {
		_line((net_modem_result_get() == NET_MODEM_NONE) ? "info no modem in the slot" : "FAIL net_modem_open");
		return;
	}

	uint32_t start = _ms();

	while ((net_modem_state_get() == NET_MODEM_STARTING) && ((_ms() - start) < START_MS)) {
		_frame();
	}
	if (!_check(net_modem_state_get() == NET_MODEM_READY, "the modem is ready")) {
		return;
	}

	start = _ms();
	(void)_check(net_modem_dial(NUMBER), "dialling");
	while ((net_modem_state_get() == NET_MODEM_CALLING) && ((_ms() - start) < CALL_MS)) {
		_frame();
	}
	if (net_modem_state_get() != NET_MODEM_CONNECTED) {
		_line((net_modem_result_get() == NET_MODEM_NO_CARRIER) ? "info no carrier" : "FAIL the call, another end");
		net_modem_close();
		return;
	}
	_line("info carrier in %lu ms", (unsigned long)(_ms() - start));
	_check(net_modem_rate_get() == LINE_RATE, "28800 bit/s of line");

	const net_ppp_config_t config = {.serial = modem, .user = "player", .password = "check"};

	start = _ms();
	(void)_check(net_ppp_open(&config), "PPP opened");
	while ((net_ppp_state_get() == NET_PPP_CONNECTING) && ((_ms() - start) < PPP_MS)) {
		_frame();
	}
	if (!_check(net_ppp_state_get() == NET_PPP_UP, "PPP is up")) {
		net_modem_close();
		return;
	}
	_line("info PPP up in %lu ms", (unsigned long)(_ms() - start));

	_exchange();

	net_modem_counts_t counts;

	net_modem_counts_get(&counts);
	_check((counts.overruns == 0) && (counts.full == 0), "no byte was lost");

	if (net_ppp_state_get() == NET_PPP_UP) {
		net_ppp_close();
		start = _ms();
		while ((net_ppp_state_get() == NET_PPP_CONNECTING) && ((_ms() - start) < END_MS)) {
			_frame();
		}
		_check(net_ppp_state_get() == NET_PPP_CLOSED, "PPP closed");

		net_modem_hangup();
		start = _ms();
		while ((net_modem_state_get() == NET_MODEM_HANGING_UP) && ((_ms() - start) < END_MS)) {
			_frame();
		}
		_check((net_modem_state_get() == NET_MODEM_READY) && (net_modem_result_get() == NET_MODEM_OK), "hung up");
	}

	net_modem_close();
}

void
main(void)
{
	cpu_perf_init();
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	_run();
	_line("end");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	vdp2_tvmd_display_set();
}
