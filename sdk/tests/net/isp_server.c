/**
 *    Name:         isp_server.c
 *    Description:  A provider on the PC for a Saturn that calls (cheviman/saturn-chevoz#355, #47): isp.c's PPP server with a
 *                  TCP connection for its line, chevoz's --modem-line's far end, and a service on TCP port 7 that gives
 *                  each byte back with 5AH's bits turned. tests/netlink.py runs it
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *        isp_server [--hangup-after <bytes>] [--wrong <byte>]
 *
 *    It says "port <n>" first, then "called", "up", and at the end "done <bytes> <why>". --hangup-after closes the line when
 *    that many of the program's bytes have come; --wrong gives one byte back with a bit turned, the check's control.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <netinet/in.h>
#include <sys/socket.h>

#include <net.h>

#include "isp.h"
#include "isp_line.h"
#include "net-internal.h"

#define PORT		7
#define CALL_MS		(10U * 60U * 1000U)
#define RUN_MS		(10U * 60U * 1000U)

uint32_t
__net_ms_get(void)
{
	return isp_line_ms();
}

uint32_t
__net_ticks_get(void)
{
	return isp_line_ms();
}

void
__net_host_assert(const char *text, const char *file, int line)
{
	printf("FAIL lwIP: %s, %s:%d\n", text, file, line);
	exit(1);
}

int
main(int argc, char **argv)
{
	unsigned long hangup_after = 0;
	long wrong = -1;

	for (int i = 1; i < argc; i++) {
		if ((strcmp(argv[i], "--hangup-after") == 0) && ((i + 1) < argc)) {
			hangup_after = strtoul(argv[++i], NULL, 10);
		} else if ((strcmp(argv[i], "--wrong") == 0) && ((i + 1) < argc)) {
			wrong = strtol(argv[++i], NULL, 10);
		} else {
			fprintf(stderr, "usage: isp_server [--hangup-after <bytes>] [--wrong <byte>]\n");
			return 2;
		}
	}
	setvbuf(stdout, NULL, _IONBF, 0);

	const uint16_t port = isp_line_listen();

	if (port == 0) {
		printf("FAIL no port\n");
		return 1;
	}
	printf("port %u\n", port);
	if (!isp_line_accept(CALL_MS)) {
		printf("done 0 nobody called\n");
		return 1;
	}
	printf("called\n");

	const end_host_t host = {.read = isp_line_read, .write = isp_line_write, .seed = isp_line_ms()};

	if (!isp_open(&host, ISP_ASKS_CHAP)) {
		printf("FAIL no PPP\n");
		return 1;
	}

	struct sockaddr_in in;

	memset(&in, 0, sizeof(in));
	in.sin_family = AF_INET;
	in.sin_port = htons(PORT);

	const int listener = socket(AF_INET, SOCK_STREAM, 0);

	if ((listener < 0) || (bind(listener, (const struct sockaddr *)&in, sizeof(in)) != 0) || (listen(listener, 1) != 0)) {
		printf("FAIL no service\n");
		return 1;
	}
	(void)fcntl(listener, F_SETFL, O_NONBLOCK);

	uint8_t bytes[512];
	size_t held = 0;
	size_t given = 0;
	unsigned long came = 0;
	int fd = -1;
	bool up = false;
	const uint32_t start = isp_line_ms();
	const char *why = "too long";

	while ((isp_line_ms() - start) < RUN_MS) {
		net_poll();

		if (!up && isp_up()) {
			up = true;
			printf("up\n");
		}
		if (fd < 0) {
			fd = accept(listener, NULL, NULL);
			if (fd >= 0) {
				(void)fcntl(fd, F_SETFL, O_NONBLOCK);
			}
		} else {
			if (held == given) {
				const ssize_t got = recv(fd, bytes, sizeof(bytes), 0);

				if (got > 0) {
					for (ssize_t i = 0; i < got; i++) {
						bytes[i] ^= 0x5A;
						if ((long)came == wrong) {
							bytes[i] ^= 0x01;
						}
						came++;
					}
					held = (size_t)got;
					given = 0;
					if ((hangup_after != 0) && (came >= hangup_after)) {
						why = "hung up";
						break;
					}
				}
			}
			if (given < held) {
				const ssize_t sent = send(fd, &bytes[given], held - given, 0);

				if (sent > 0) {
					given += (size_t)sent;
				}
			}
		}
		if (isp_line_gone()) {
			why = up ? "the caller hung up" : "the caller went before PPP";
			break;
		}
		isp_line_sleep();
	}

	isp_line_close();
	printf("done %lu %s\n", came, why);

	return up ? 0 : 1;
}
