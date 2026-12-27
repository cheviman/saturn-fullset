/**
 *    Name:         netdb.h
 *    Description:  POSIX's <netdb.h> for libnet's sockets (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LIBNET_NETDB_H_
#define _LIBNET_NETDB_H_

/// @file
/// @brief POSIX's names: a host's address and a service's port from their texts, and back.

#include <netinet/in.h>
#include <sys/socket.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @addtogroup NET
/// @{

/// @brief What getaddrinfo() is asked and what it gives, one after another.
struct addrinfo {
	/// AI_ flags, in what is asked.
	int ai_flags;
	/// AF_INET, or AF_UNSPEC in what is asked.
	int ai_family;
	/// SOCK_STREAM or SOCK_DGRAM, for socket(); 0 asks for both.
	int ai_socktype;
	/// IPPROTO_TCP or IPPROTO_UDP, for socket(); 0 asks for either.
	int ai_protocol;
	/// ai_addr's size, for connect() or bind().
	socklen_t ai_addrlen;
	/// The address with the port.
	struct sockaddr *ai_addr;
	/// The name, in the first one with AI_CANONNAME, or NULL.
	char *ai_canonname;
	/// The next one, or NULL.
	struct addrinfo *ai_next;
};

/// @brief A host, as gethostbyname() gives it.
struct hostent {
	/// Its name.
	char *h_name;
	/// Other names of it: none, a NULL.
	char **h_aliases;
	/// AF_INET.
	int h_addrtype;
	/// An address's size, 4.
	int h_length;
	/// Its addresses in network order, up to a NULL.
	char **h_addr_list;
};
#define h_addr h_addr_list[0]	///< The first address.

#define AI_PASSIVE	0x0001	///< With no name: INADDR_ANY, for bind().
#define AI_CANONNAME	0x0002	///< Gives ai_canonname.
#define AI_NUMERICHOST	0x0004	///< The name is digits: nobody is asked.
#define AI_ADDRCONFIG	0x0020	///< Taken: there is IPv4 alone.
#define AI_NUMERICSERV	0x0400	///< The service is digits.

#define NI_NUMERICHOST	1	///< The address in digits.
#define NI_NUMERICSERV	2	///< The port in digits.
#define NI_MAXHOST	1025	///< Room for any host's text.
#define NI_MAXSERV	32	///< Room for any service's.

#define EAI_BADFLAGS	(-1)	///< A flag there isn't.
#define EAI_NONAME	(-2)	///< No such name or service.
#define EAI_AGAIN	(-3)	///< The names' server didn't answer: later, perhaps.
#define EAI_FAIL	(-4)	///< The names' server failed.
#define EAI_FAMILY	(-6)	///< A family other than AF_INET.
#define EAI_SOCKTYPE	(-7)	///< A type there isn't.
#define EAI_SERVICE	(-8)	///< The service isn't one of that type's.
#define EAI_MEMORY	(-10)	///< No memory left.
#define EAI_SYSTEM	(-11)	///< The reason is in errno.
#define EAI_OVERFLOW	(-12)	///< The text doesn't fit.

/// @brief A host and a service as the addresses to connect() or bind() to. A name that isn't digits, `localhost` or `link` is
/// asked of the server that PPP gave, and the call waits for it.
///
/// @param node The host, or NULL for this machine.
/// @param service The port in digits, or `echo`, `domain`, `http` or `https`; or NULL.
/// @param hints What to look for, or NULL.
/// @param result Takes the first one, for freeaddrinfo().
/// @return 0, or an EAI_ error, which gai_strerror() explains.
///
/// ### Example
/// @code{.c}
/// #include <unistd.h>
///
/// int
/// server_connect(const char *name)
/// {
/// 	const struct addrinfo hints = {.ai_socktype = SOCK_STREAM};
/// 	struct addrinfo *found;
/// 	int fd = -1;
///
/// 	if (getaddrinfo(name, "7000", &hints, &found) == 0) {
/// 		fd = socket(found->ai_family, found->ai_socktype, found->ai_protocol);
/// 		if ((fd >= 0) && (connect(fd, found->ai_addr, found->ai_addrlen) != 0)) {
/// 			(void)close(fd);
/// 			fd = -1;
/// 		}
/// 		freeaddrinfo(found);
/// 	}
///
/// 	return fd;
/// }
/// @endcode
int getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **result);

/// @brief Gives back what getaddrinfo() gave, all of it.
///
/// @param result The first one.
///
/// ### Example
/// @code{.c}
/// bool
/// name_exists(const char *name)
/// {
/// 	struct addrinfo *found;
///
/// 	if (getaddrinfo(name, NULL, NULL, &found) != 0) {
/// 		return false;
/// 	}
/// 	freeaddrinfo(found);
///
/// 	return true;
/// }
/// @endcode
void freeaddrinfo(struct addrinfo *result);

/// @brief An EAI_ error in words.
///
/// @param error What getaddrinfo() or getnameinfo() returned.
/// @return The text, the library's.
///
/// ### Example
/// @code{.c}
/// dbgio_puts(gai_strerror(EAI_NONAME));
/// @endcode
const char *gai_strerror(int error);

/// @brief An address and its port as texts. Nobody is asked: the host is always in digits.
///
/// @param address The address, a `struct sockaddr_in`.
/// @param length Its size.
/// @param node Takes the host, or NULL.
/// @param node_size Its room.
/// @param service Takes the port, or NULL.
/// @param service_size Its room.
/// @param flags NI_ flags, or 0.
/// @return 0, or an EAI_ error.
///
/// ### Example
/// @code{.c}
/// #include <netinet/in.h>
///
/// void
/// address_print(const struct sockaddr_in *in)
/// {
/// 	char host[INET_ADDRSTRLEN];
///
/// 	if (getnameinfo((const struct sockaddr *)in, sizeof(*in), host, sizeof(host), NULL, 0, NI_NUMERICHOST) == 0) {
/// 		dbgio_puts(host);
/// 	}
/// }
/// @endcode
int getnameinfo(const struct sockaddr *address, socklen_t length, char *node, socklen_t node_size, char *service,
    socklen_t service_size, int flags);

/// @brief getaddrinfo() as it was before it, for a program that has it.
///
/// @param name The host.
/// @return The host, the library's until the next call, or NULL when there is none.
///
/// ### Example
/// @code{.c}
/// const struct hostent * const host = gethostbyname("localhost");
///
/// if (host != NULL) {
/// 	dbgio_puts(host->h_name);
/// }
/// @endcode
struct hostent *gethostbyname(const char *name);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_NETDB_H_ */
