/**
 *    Name:         echo.c
 *    Description:  An echo server and its client over TCP (#47), written for any POSIX system: nothing of Janus is in this
 *                  file. "cc echo.c -o echo" builds it on Linux and macOS, and main.c runs it on the Saturn
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *        echo server <port> [connections]          0 connections, the default, for ever
 *        echo client <host> <port> [bytes]
 *
 *    The client sends blocks of bytes that don't repeat, reads each one back and compares it. Both give 0 when all went
 *    well.
 */

#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#define BLOCK_SIZE	512
#define BYTES_DEFAULT	4096

static int
fail(const char *what)
{
	fprintf(stderr, "echo: %s: %s\n", what, strerror(errno));

	return 1;
}

static int
send_all(int fd, const unsigned char *bytes, size_t size)
{
	while (size > 0) {
		const ssize_t sent = send(fd, bytes, size, 0);

		if (sent < 0) {
			return -1;
		}
		bytes += sent;
		size -= (size_t)sent;
	}

	return 0;
}

static int
server(const char *port, int connections)
{
	unsigned char block[BLOCK_SIZE];
	struct sockaddr_in address;
	const int one = 1;
	const int listener = socket(AF_INET, SOCK_STREAM, 0);

	if (listener < 0) {
		return fail("socket");
	}

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_ANY);
	address.sin_port = htons((in_port_t)atoi(port));

	if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) < 0) {
		return fail("setsockopt");
	}
	if (bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0) {
		return fail("bind");
	}
	if (listen(listener, 2) < 0) {
		return fail("listen");
	}

	for (int served = 0; (connections == 0) || (served < connections); served++) {
		const int fd = accept(listener, NULL, NULL);
		ssize_t size;

		if (fd < 0) {
			return fail("accept");
		}

		while ((size = recv(fd, block, sizeof(block), 0)) > 0) {
			if (send_all(fd, block, (size_t)size) < 0) {
				return fail("send");
			}
		}

		if (size < 0) {
			return fail("recv");
		}
		close(fd);
	}

	close(listener);

	return 0;
}

static int
client(const char *host, const char *port, long bytes)
{
	unsigned char sent[BLOCK_SIZE];
	unsigned char got[BLOCK_SIZE];
	struct addrinfo hints;
	struct addrinfo *found;
	unsigned int number = 1;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;

	const int error = getaddrinfo(host, port, &hints, &found);

	if (error != 0) {
		fprintf(stderr, "echo: %s: %s\n", host, gai_strerror(error));
		return 1;
	}

	const int fd = socket(found->ai_family, found->ai_socktype, found->ai_protocol);

	if (fd < 0) {
		return fail("socket");
	}
	if (connect(fd, found->ai_addr, found->ai_addrlen) < 0) {
		return fail("connect");
	}
	freeaddrinfo(found);

	for (long left = bytes; left > 0;) {
		const size_t size = (left < BLOCK_SIZE) ? (size_t)left : BLOCK_SIZE;

		for (size_t i = 0; i < size; i++) {
			number = (number * 1103515245U) + 12345U;
			sent[i] = (unsigned char)(number >> 16);
		}

		if (send_all(fd, sent, size) < 0) {
			return fail("send");
		}

		for (size_t there = 0; there < size;) {
			const ssize_t part = recv(fd, &got[there], size - there, 0);

			if (part < 0) {
				return fail("recv");
			}
			if (part == 0) {
				fprintf(stderr, "echo: the server closed\n");
				return 1;
			}
			there += (size_t)part;
		}

		if (memcmp(sent, got, size) != 0) {
			fprintf(stderr, "echo: what came back isn't what was sent\n");
			return 1;
		}
		left -= (long)size;
	}

	// The server sees the end, and closes too.
	if ((shutdown(fd, SHUT_WR) < 0) || (recv(fd, got, sizeof(got), 0) != 0)) {
		return fail("close");
	}
	close(fd);
	printf("echo: %ld bytes back\n", bytes);

	return 0;
}

int
main(int argc, char **argv)
{
	if ((argc >= 3) && (strcmp(argv[1], "server") == 0)) {
		return server(argv[2], (argc > 3) ? atoi(argv[3]) : 0);
	}
	if ((argc >= 4) && (strcmp(argv[1], "client") == 0)) {
		return client(argv[2], argv[3], (argc > 4) ? atol(argv[4]) : BYTES_DEFAULT);
	}

	fprintf(stderr, "echo server <port> [connections]\necho client <host> <port> [bytes]\n");

	return 2;
}
