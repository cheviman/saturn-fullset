/**
 *    Name:         netdb.c
 *    Description:  Names and addresses for libnet's sockets (#47): <arpa/inet.h>'s texts, getaddrinfo(), getnameinfo()
 *                  and gethostbyname()
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Three kinds of name: an address in digits, two of the library's own ("localhost", and "link", the machine at the
 *    link's other end), and the rest, which the DNS server the transport gave answers.
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "lwip/dns.h"
#include "lwip/ip4_addr.h"

#include "net-internal.h"

// What getaddrinfo() gives until freeaddrinfo(): a stream's entry and a datagram's for each name.
#define RESULTS_MAX	4
#define PORT_MAX	65535

typedef struct result {
	bool used;
	struct addrinfo infos[2];
	struct sockaddr_in address;
	char name[DNS_MAX_NAME_LENGTH];
} result_t;

typedef struct service {
	const char *name;
	uint16_t port;
} service_t;

typedef struct question {
	bool answered;
	bool found;
	uint32_t address;
} question_t;

// IANA's registry has thousands. These are the ones a game's client asks by name.
static const service_t _services[] = {
	{"echo", 7},
	{"domain", 53},
	{"http", 80},
	{"https", 443}
};

static result_t _results[RESULTS_MAX];
// One at a time: an answer that comes after its question was given up finds another number here.
static question_t _question;
static uint32_t _question_number;

in_addr_t
inet_addr(const char *text)
{
	return ipaddr_addr(text);
}

int
inet_aton(const char *text, struct in_addr *address)
{
	ip4_addr_t ip;

	if (ip4addr_aton(text, &ip) == 0) {
		return 0;
	}

	address->s_addr = ip4_addr_get_u32(&ip);

	return 1;
}

char *
inet_ntoa(struct in_addr address)
{
	static char text[INET_ADDRSTRLEN];

	(void)inet_ntop(AF_INET, &address, text, sizeof(text));

	return text;
}

// POSIX's form is the four numbers in decimal and nothing else, where inet_aton() takes octal, hexadecimal and fewer.
int
inet_pton(int family, const char *text, void *address)
{
	uint32_t ip = 0;

	if (family != AF_INET) {
		errno = EAFNOSUPPORT;
		return -1;
	}

	for (uint32_t i = 0; i < 4; i++) {
		uint32_t number = 0;
		uint32_t digits = 0;

		while ((*text >= '0') && (*text <= '9')) {
			number = (number * 10) + (uint32_t)(*text - '0');
			digits++;
			text++;
			// "01" isn't the decimal's own form.
			if ((number > 255) || ((digits > 1) && (number < 10))) {
				return 0;
			}
		}

		if ((digits == 0) || (*text != ((i < 3) ? '.' : '\0'))) {
			return 0;
		}

		text++;
		ip = (ip << 8) | number;
	}

	ip = htonl(ip);
	(void)memcpy(address, &ip, sizeof(ip));

	return 1;
}

const char *
inet_ntop(int family, const void *address, char *text, socklen_t size)
{
	ip4_addr_t ip;

	if (family != AF_INET) {
		errno = EAFNOSUPPORT;
		return NULL;
	}

	(void)memcpy(&ip, address, sizeof(ip));

	if (ip4addr_ntoa_r(&ip, text, (int)size) == NULL) {
		errno = ENOSPC;
		return NULL;
	}

	return text;
}

static void
_answered(const char *name, const ip_addr_t *address, void *arg)
{
	LWIP_UNUSED_ARG(name);

	if ((uint32_t)(uintptr_t)arg != _question_number) {
		return;
	}

	_question.answered = true;
	_question.found = (address != NULL);
	_question.address = (address != NULL) ? ip4_addr_get_u32(address) : 0;
}

// An EAI_ of <netdb.h>, 0 with the address in network order.
static int
_name_find(const char *name, bool numeric, uint32_t *address)
{
	struct in_addr in;

	if (inet_aton(name, &in) != 0) {
		*address = in.s_addr;
		return 0;
	}
	if (numeric) {
		return EAI_NONAME;
	}
	if (strcmp(name, "localhost") == 0) {
		*address = htonl(INADDR_LOOPBACK);
		return 0;
	}
	if ((strcmp(name, "link") == 0) && (__net_link_peer_get != NULL)) {
		*address = __net_link_peer_get();
		return (*address == 0) ? EAI_AGAIN : 0;
	}
	if (strlen(name) >= DNS_MAX_NAME_LENGTH) {
		return EAI_NONAME;
	}
	if (ip_addr_isany(dns_getserver(0))) {
		return EAI_NONAME;
	}

	ip_addr_t ip;

	_question.answered = false;
	_question_number++;

	switch (dns_gethostbyname(name, &ip, _answered, (void *)(uintptr_t)_question_number)) {
	case ERR_OK:
		*address = ip4_addr_get_u32(&ip);
		return 0;
	case ERR_INPROGRESS:
		// lwIP answers it, or gives it up after DNS_MAX_RETRIES.
		while (!_question.answered) {
			__net_wait();
		}
		*address = _question.address;
		return _question.found ? 0 : EAI_NONAME;
	default:
		return EAI_AGAIN;
	}
}

static int
_service_find(const char *service, bool numeric, uint16_t *port)
{
	if (service == NULL) {
		*port = 0;
		return 0;
	}

	if ((service[0] >= '0') && (service[0] <= '9')) {
		char *end;
		const unsigned long number = strtoul(service, &end, 10);

		if ((*end == '\0') && (number <= PORT_MAX)) {
			*port = (uint16_t)number;
			return 0;
		}
		return EAI_SERVICE;
	}

	if (!numeric) {
		for (uint32_t i = 0; i < (sizeof(_services) / sizeof(_services[0])); i++) {
			if (strcmp(service, _services[i].name) == 0) {
				*port = _services[i].port;
				return 0;
			}
		}
	}

	return numeric ? EAI_NONAME : EAI_SERVICE;
}

int
getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **result)
{
	static const struct addrinfo no_hints = {0};

	if (hints == NULL) {
		hints = &no_hints;
	}
	if ((node == NULL) && (service == NULL)) {
		return EAI_NONAME;
	}
	if ((hints->ai_family != AF_UNSPEC) && (hints->ai_family != AF_INET)) {
		return EAI_FAMILY;
	}
	if ((hints->ai_socktype != 0) && (hints->ai_socktype != SOCK_STREAM) && (hints->ai_socktype != SOCK_DGRAM)) {
		return EAI_SOCKTYPE;
	}
	if (((hints->ai_flags & AI_CANONNAME) != 0) && (node == NULL)) {
		return EAI_BADFLAGS;
	}

	__net_start();

	uint16_t port;
	uint32_t address = htonl(((hints->ai_flags & AI_PASSIVE) != 0) ? INADDR_ANY : INADDR_LOOPBACK);
	int error = _service_find(service, (hints->ai_flags & AI_NUMERICSERV) != 0, &port);

	if ((error == 0) && (node != NULL)) {
		error = _name_find(node, (hints->ai_flags & AI_NUMERICHOST) != 0, &address);
	}
	if (error != 0) {
		return error;
	}

	result_t *r = NULL;

	for (uint32_t i = 0; (i < RESULTS_MAX) && (r == NULL); i++) {
		r = _results[i].used ? NULL : &_results[i];
	}
	if (r == NULL) {
		return EAI_MEMORY;
	}

	(void)memset(r, 0, sizeof(*r));
	r->used = true;
	r->address.sin_family = AF_INET;
	r->address.sin_port = htons(port);
	r->address.sin_addr.s_addr = address;

	uint32_t count = 0;

	for (int type = SOCK_STREAM; type <= SOCK_DGRAM; type++) {
		const int protocol = (type == SOCK_STREAM) ? IPPROTO_TCP : IPPROTO_UDP;

		if (((hints->ai_socktype != 0) && (hints->ai_socktype != type)) ||
		    ((hints->ai_protocol != 0) && (hints->ai_protocol != protocol))) {
			continue;
		}

		struct addrinfo * const info = &r->infos[count];

		info->ai_family = AF_INET;
		info->ai_socktype = type;
		info->ai_protocol = protocol;
		info->ai_addrlen = sizeof(r->address);
		info->ai_addr = (struct sockaddr *)&r->address;
		if (count > 0) {
			r->infos[count - 1].ai_next = info;
		}
		count++;
	}

	if (count == 0) {
		r->used = false;
		return EAI_SOCKTYPE;
	}

	if ((hints->ai_flags & AI_CANONNAME) != 0) {
		(void)strncpy(r->name, node, sizeof(r->name) - 1);
		r->infos[0].ai_canonname = r->name;
	}

	*result = r->infos;

	return 0;
}

void
freeaddrinfo(struct addrinfo *result)
{
	for (uint32_t i = 0; i < RESULTS_MAX; i++) {
		if (result == _results[i].infos) {
			_results[i].used = false;
		}
	}
}

const char *
gai_strerror(int error)
{
	switch (error) {
	case 0:
		return "Success";
	case EAI_BADFLAGS:
		return "Invalid flags";
	case EAI_NONAME:
		return "Name or service not known";
	case EAI_AGAIN:
		return "Name can't be resolved now";
	case EAI_FAIL:
		return "Name resolution failed";
	case EAI_FAMILY:
		return "Address family not supported";
	case EAI_SOCKTYPE:
		return "Socket type not supported";
	case EAI_SERVICE:
		return "Service not known";
	case EAI_MEMORY:
		return "No room for the result";
	case EAI_SYSTEM:
		return "System error";
	case EAI_OVERFLOW:
		return "Buffer too small";
	default:
		return "Unknown error";
	}
}

int
getnameinfo(const struct sockaddr *address, socklen_t length, char *node, socklen_t node_size, char *service,
    socklen_t service_size, int flags)
{
	struct sockaddr_in in;

	if ((length < sizeof(in)) || (address->sa_family != AF_INET)) {
		return EAI_FAMILY;
	}
	(void)memcpy(&in, address, sizeof(in));

	// Always in digits, as NI_NUMERICHOST asks: nothing here goes from an address to a name.
	(void)flags;

	if ((node != NULL) && (node_size > 0) && (inet_ntop(AF_INET, &in.sin_addr, node, node_size) == NULL)) {
		return EAI_OVERFLOW;
	}
	if ((service != NULL) && (service_size > 0) &&
	    (snprintf(service, service_size, "%u", (unsigned int)ntohs(in.sin_port)) >= (int)service_size)) {
		return EAI_OVERFLOW;
	}

	return 0;
}

struct hostent *
gethostbyname(const char *name)
{
	static uint32_t address;
	static char *addresses[2];
	static char *aliases[1];
	static char text[DNS_MAX_NAME_LENGTH];
	static struct hostent entry;

	__net_start();

	if (_name_find(name, false, &address) != 0) {
		return NULL;
	}

	(void)strncpy(text, name, sizeof(text) - 1);
	addresses[0] = (char *)&address;
	entry.h_name = text;
	entry.h_aliases = aliases;
	entry.h_addrtype = AF_INET;
	entry.h_length = (int)sizeof(address);
	entry.h_addr_list = addresses;

	return &entry;
}
