/**
 *    Name:         net.h
 *    Description:  libnet (#47): what POSIX's sockets don't say, the network's turn, what a blocking call does while it waits
 *                  and the transports
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A program links it with LIBRARIES net and uses <sys/socket.h>, <netinet/in.h>, <arpa/inet.h>, <netdb.h>, <poll.h>,
 *    <sys/select.h>, <fcntl.h> and <errno.h> as on any POSIX system. This header adds five things:
 *
 *    - net_poll(), the network's turn: nothing else moves it, no interrupt and no thread. A game calls it once a
 *      frame; the calls that wait make it themselves.
 *    - net_wait_set(), what a call that waits (a recv() with nothing to give, on a socket that isn't O_NONBLOCK) does
 *      besides the network: draw a frame, for one. With none, it goes round net_poll(). The interrupts are never masked in
 *      either, so the V-blank's own work goes on.
 *    - the link: two machines joined by a serial line (net_link_open()).
 *    - net_sci_open(), the console's link port as that line.
 *    - net_modem_open(), the NetLink modem as a line for PPP (net_ppp_open()).
 *
 *    sdk/janus/libnet/README.md has the memory it takes, what isn't POSIX and the link's frames.
 *
 *    One CPU calls all of it, and never from an interrupt's handler.
 */

#ifndef _LIBNET_NET_H_
#define _LIBNET_NET_H_

/// @file
/// @brief What POSIX's sockets don't say: the network's turn, what a blocking call does while it waits and the transports.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @defgroup NET Sockets and their transports
/// @{

/// @brief The sockets open at once, the ones that wait for accept() among them.
#define NET_SOCKETS_MAX		8

/// @brief The first socket's descriptor: the files' (`<fcntl.h>`'s open()) are below it, and all of them fit FD_SETSIZE.
#define NET_DESCRIPTOR_FIRST	32

/// @brief An IPv4 address in the machine's order, from its four numbers: htonl() makes it a `struct in_addr`'s.
#define NET_ADDRESS(a, b, c, d)	(((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

/// @brief The network's turn: takes what came, answers it, sends again what was lost and calls nobody.
///
/// @details A game calls it once a frame. What came between two calls waits in the transport's buffer, so a program that
/// stops calling it (a load from the disc) loses what doesn't fit there, and a stream's bytes are sent again later.
///
/// ### Example
/// @code{.c}
/// #include <sys/socket.h>
///
/// void
/// game_frame(int fd)
/// {
/// 	uint8_t bytes[64];
///
/// 	net_poll();
/// 	while (recv(fd, bytes, sizeof(bytes), MSG_DONTWAIT) > 0) {
/// 		// what the other console sent
/// 	}
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
/// @endcode
void net_poll(void);

/// @brief What a call that waits does at each pass, after the network's turn.
/// @param work The pointer given to net_wait_set().
typedef void (*net_wait_t)(void *work);

/// @brief Sets what a call that waits does besides the network, NULL for nothing.
/// @param wait The function, called over and over until the call has what it waits for. It may use other sockets, without
/// waiting on them, and may not close the one that waits.
/// @param work The pointer it is given.
///
/// ### Example
/// @code{.c}
/// static void
/// _frame(void *work)
/// {
/// 	// the waiting screen's own drawing goes here
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
///
/// void
/// waits_set(void)
/// {
/// 	net_wait_set(_frame, NULL);
/// }
/// @endcode
void net_wait_set(net_wait_t wait, void *work);

/// @brief A line of bytes both ways: what the link stands on. The bytes may be lost or damaged, not reordered.
typedef struct net_serial {
	/// The bytes that came since the last call, up to size. Returns how many.
	uint32_t (*read)(void *work, uint8_t *bytes, uint32_t size);
	/// Bytes to send. Returns how many it took, 0 when it is full.
	uint32_t (*write)(void *work, const uint8_t *bytes, uint32_t size);
	/// The pointer they are given.
	void *work;
	/// Whether the other end has gone for good, its last bytes read: PPP ends then. NULL for a line that can't tell.
	bool (*gone)(void *work);
} net_serial_t;

/// @brief Which address an end of the link takes.
typedef enum net_link_end {
	/// @brief The two ends agree by themselves: each draws a number and the lower one is the first.
	NET_LINK_END_AUTO = 0,
	/// @brief 10.0.0.1.
	NET_LINK_END_FIRST = 1,
	/// @brief 10.0.0.2.
	NET_LINK_END_SECOND = 2
} net_link_end_t;

/// @brief The address of the link's first end.
#define NET_LINK_ADDRESS_FIRST	NET_ADDRESS(10, 0, 0, 1)
/// @brief The address of the link's second end.
#define NET_LINK_ADDRESS_SECOND	NET_ADDRESS(10, 0, 0, 2)

/// @brief The largest IP packet of the link, bytes. A datagram carries 28 less.
#define NET_LINK_MTU		576

/// @brief What the link was given.
typedef struct net_link_config {
	/// The line, which must live as long as the link.
	const net_serial_t *serial;
	/// The end this program is. If both ask for the same one the link never comes up.
	net_link_end_t end;
	/// Added to the clock for the number drawn: anything that differs between two machines switched on together, such as
	/// the RTC's time or the buttons' moment. 0 leaves the clock alone, whose ticks (0.3 us) two consoles don't share.
	uint32_t seed;
} net_link_config_t;

/// @brief What went over the link since it was opened.
typedef struct net_link_counts {
	/// Frames sent.
	uint32_t sent;
	/// Frames received whole.
	uint32_t received;
	/// Frames thrown away: a wrong CRC, too long, or cut.
	uint32_t damaged;
	/// Frames not sent, with no room for them.
	uint32_t full;
} net_link_counts_t;

/// @brief Opens the link: two machines, one line between them, an IP address each.
/// @param config The line and the end.
/// @return False with no line. The link comes up later, in net_poll(), when the other end answers.
///
/// ### Example
/// @code{.c}
/// const net_link_config_t config = {.serial = net_sci_open(NULL)};
/// net_link_open(&config);
/// while (!net_link_up()) {
/// 	net_poll();
/// }
/// @endcode
bool net_link_open(const net_link_config_t *config);

/// @brief Closes the link. Its connections get no more bytes, and end by their own time.
///
/// ### Example
/// @code{.c}
/// net_link_close();
/// @endcode
void net_link_close(void);

/// @brief Whether the other end answers. Three seconds of silence take the link down, and it comes up by itself.
/// @return True when both ends have heard each other.
///
/// ### Example
/// @code{.c}
/// if (!net_link_up()) {
/// 	dbgio_puts("Connect the cable\n");
/// }
/// @endcode
bool net_link_up(void);

/// @brief Which end this program is. It stays while the link is open, also when the other console starts again.
/// @return The end: the one asked for or, from the first time the link comes up, the one agreed. NET_LINK_END_AUTO before.
///
/// ### Example
/// @code{.c}
/// const int player = (net_link_end_get() == NET_LINK_END_FIRST) ? 0 : 1;
/// @endcode
net_link_end_t net_link_end_get(void);

/// @brief The link's counts.
/// @param counts Where they go.
///
/// ### Example
/// @code{.c}
/// net_link_counts_t counts;
/// net_link_counts_get(&counts);
/// @endcode
void net_link_counts_get(net_link_counts_t *counts);

/// @brief How the master's SCI is set for the link.
typedef struct net_sci_config {
	/// Bits per second, NET_SCI_RATE_DEFAULT with 0. The nearest the clock gives, never over it.
	uint32_t rate;
	/// The receive and transmit interrupts' level, 1 to 15, NET_SCI_PRIORITY_DEFAULT with 0.
	uint8_t priority;
} net_sci_config_t;

/// @brief The rate with none asked.
#define NET_SCI_RATE_DEFAULT		112000
/// @brief The interrupts' level with none asked.
#define NET_SCI_PRIORITY_DEFAULT	15

/// @brief Characters the SCI lost, for the program that was late.
typedef struct net_sci_counts {
	/// Characters that came with the one before still unread: an interrupt was held too long.
	uint32_t overruns;
	/// Characters whose stop bit was wrong: noise, or another rate at the other end.
	uint32_t framings;
	/// Characters that came with the buffer full: net_poll() wasn't called for too long.
	uint32_t full;
} net_sci_counts_t;

/// @brief Takes the master SH-2's SCI, the rear port's lines 5 and 6, for the link.
///
/// @details While it is open the log's lines and stdout's text wait for its close: they would land inside a frame. The two
/// machines must have the same clock (both 320 or 352 pixels wide, #47): a bit is a whole number of 128 cycles at both ends.
/// @param config The rate and the level, NULL for the defaults.
/// @return The line for net_link_open(), NULL with a rate the clock can't give or from the slave.
///
/// ### Example
/// @code{.c}
/// const net_sci_config_t config = {.rate = 56000};
/// const net_serial_t * const serial = net_sci_open(&config);
/// @endcode
const net_serial_t *net_sci_open(const net_sci_config_t *config);

/// @brief Gives the SCI back to stdout and the log.
///
/// ### Example
/// @code{.c}
/// net_link_close();
/// net_sci_close();
/// @endcode
void net_sci_close(void);

/// @brief The rate the SCI has.
/// @return Bits per second, 0 when it isn't open.
///
/// ### Example
/// @code{.c}
/// const uint32_t bits = net_sci_rate_get();
/// @endcode
uint32_t net_sci_rate_get(void);

/// @brief The characters the SCI lost.
/// @param counts Where they go.
///
/// ### Example
/// @code{.c}
/// net_sci_counts_t counts;
/// net_sci_counts_get(&counts);
/// @endcode
void net_sci_counts_get(net_sci_counts_t *counts);

/// @brief How PPP goes.
typedef enum net_ppp_state {
	/// @brief Not open, or closed by net_ppp_close() to the end.
	NET_PPP_CLOSED = 0,
	/// @brief The two ends are agreeing, or saying goodbye.
	NET_PPP_CONNECTING,
	/// @brief The network is there: this machine has its address and a server of names.
	NET_PPP_UP,
	/// @brief The other end didn't take the user and the password.
	NET_PPP_REFUSED,
	/// @brief The other end closed it, or stopped answering. A provider that takes the password with PAP only ends here too,
	/// unless net_ppp_config_t's allow_pap is on.
	NET_PPP_LOST
} net_ppp_state_t;

/// @brief How PPP is opened.
typedef struct net_ppp_config {
	/// The line, with the other end already there: a modem that has called.
	const net_serial_t *serial;
	/// The user, 255 characters at most, or NULL for a provider that asks for none. It and the password must stay while it is
	/// open.
	const char *user;
	/// The password, 255 characters at most. It is given with CHAP, which sends a digest of it and never the password.
	const char *password;
	/// Gives the password with PAP too when the other end asks for that: in clear, to whoever is there. False is right unless
	/// the provider has nothing else.
	bool allow_pap;
	/// Mixed into the numbers it draws, as net_link_config_t's.
	uint32_t seed;
} net_ppp_config_t;

/// @brief Opens PPP over a line of bytes, for a modem. It agrees with the other end in later net_poll()s, takes the
/// address it is given and gives getaddrinfo() a server of names. Not with the link open.
///
/// The line is net_modem_open()'s once it is NET_MODEM_CONNECTED. **It has not run on a console.**
///
/// @param config The line, the user and the password.
/// @return False when it was open, or still closing, or the user or the password is too long.
///
/// ### Example
/// @code{.c}
/// bool
/// internet_open(const net_serial_t *modem)
/// {
/// 	const net_ppp_config_t config = {.serial = modem, .user = "player", .password = "saturn"};
///
/// 	if (!net_ppp_open(&config)) {
/// 		return false;
/// 	}
/// 	while (net_ppp_state_get() == NET_PPP_CONNECTING) {
/// 		net_poll();
/// 	}
///
/// 	return (net_ppp_state_get() == NET_PPP_UP);
/// }
/// @endcode
bool net_ppp_open(const net_ppp_config_t *config);

/// @brief Says goodbye to the other end, in later net_poll()s: the state is NET_PPP_CLOSED when it is done.
///
/// ### Example
/// @code{.c}
/// net_ppp_close();
/// while (net_ppp_state_get() == NET_PPP_CONNECTING) {
/// 	net_poll();
/// }
/// @endcode
void net_ppp_close(void);

/// @brief How it goes.
/// @return The state.
///
/// ### Example
/// @code{.c}
/// if (net_ppp_state_get() == NET_PPP_LOST) {
/// 	dbgio_puts("The call ended\n");
/// }
/// @endcode
net_ppp_state_t net_ppp_state_get(void);

/// @brief What the NetLink modem is doing.
typedef enum net_modem_state {
	/// @brief Not open, or it never answered (NET_MODEM_SILENT).
	NET_MODEM_CLOSED = 0,
	/// @brief Being reset and set up.
	NET_MODEM_STARTING,
	/// @brief Waiting for a call to be made.
	NET_MODEM_READY,
	/// @brief Dialling or answering.
	NET_MODEM_CALLING,
	/// @brief The call is up: the line's bytes are the other end's.
	NET_MODEM_CONNECTED,
	/// @brief Ending the call.
	NET_MODEM_HANGING_UP
} net_modem_state_t;

/// @brief How the last thing the modem did ended.
typedef enum net_modem_result {
	/// @brief Well, or nothing yet.
	NET_MODEM_OK = 0,
	/// @brief No modem in the slot.
	NET_MODEM_NONE,
	/// @brief The modem doesn't answer its commands.
	NET_MODEM_SILENT,
	/// @brief No carrier: nobody answered, or the call was lost.
	NET_MODEM_NO_CARRIER,
	/// @brief The line called is busy.
	NET_MODEM_BUSY,
	/// @brief No phone line in the modem's socket.
	NET_MODEM_NO_DIALTONE,
	/// @brief Nothing answered in time.
	NET_MODEM_NO_ANSWER,
	/// @brief The modem refused a command.
	NET_MODEM_ERROR
} net_modem_result_t;

/// @brief How the modem is opened.
typedef struct net_modem_config {
	/// Bits per second between the console and the modem, not the phone line's: 115200 divided by a whole number.
	/// NET_MODEM_RATE_DEFAULT with 0.
	uint32_t rate;
} net_modem_config_t;

/// @brief The rate with none asked: twice the line's most, so the line is never waiting for it.
#define NET_MODEM_RATE_DEFAULT	57600

/// @brief Bytes the modem's driver lost.
typedef struct net_modem_counts {
	/// Times the UART's FIFO was full when another byte came: an interrupt was held too long.
	uint32_t overruns;
	/// Bytes that came with the buffer full: RTS/CTS wasn't obeyed.
	uint32_t full;
} net_modem_counts_t;

/// @brief Powers the NetLink modem in the cartridge slot, takes its interrupt (the SCU's external 12) and sets it up.
///
/// @details The setting up goes on in later net_poll()s: the state is NET_MODEM_READY when it is done. It unmasks the
/// A-Bus's interrupts (IMS bit 15), which net_modem_close() puts back. It may take up to a second to see that there is no
/// modem. From the master CPU. **It has not run on a console.**
/// @param config The rate, NULL for the defaults.
/// @return The line for net_ppp_open(), to be used once the call is up; NULL with no modem in the slot
/// (net_modem_result_get() says NET_MODEM_NONE), a rate the UART can't give or from the slave.
///
/// ### Example
/// @code{.c}
/// const net_serial_t * const modem = net_modem_open(NULL);
///
/// if (modem == NULL) {
/// 	dbgio_puts("No modem in the cartridge slot\n");
/// }
/// @endcode
const net_serial_t *net_modem_open(const net_modem_config_t *config);

/// @brief Drops the call, powers the modem off and gives its interrupt back.
///
/// ### Example
/// @code{.c}
/// net_ppp_close();
/// net_modem_close();
/// @endcode
void net_modem_close(void);

/// @brief Calls a number (ATDT). The state is NET_MODEM_CALLING until the carrier or a failure.
/// @param number The number as a dial string, 40 characters at most.
/// @return False when the modem isn't NET_MODEM_READY or the string isn't a number.
///
/// ### Example
/// @code{.c}
/// net_modem_dial("5551234");
/// while (net_modem_state_get() == NET_MODEM_CALLING) {
/// 	net_poll();
/// }
/// if (net_modem_state_get() != NET_MODEM_CONNECTED) {
/// 	dbgio_puts("No answer\n");
/// }
/// @endcode
bool net_modem_dial(const char *number);

/// @brief Answers a call that is ringing (ATA). Nothing says that it rings: the program calls it when its player says.
/// @return False when the modem isn't NET_MODEM_READY.
///
/// ### Example
/// @code{.c}
/// net_modem_answer();
/// @endcode
bool net_modem_answer(void);

/// @brief Ends the call, or the dialling, in later net_poll()s: the state is NET_MODEM_READY when it is done.
///
/// ### Example
/// @code{.c}
/// net_modem_hangup();
/// while (net_modem_state_get() == NET_MODEM_HANGING_UP) {
/// 	net_poll();
/// }
/// @endcode
void net_modem_hangup(void);

/// @brief What it is doing.
/// @return The state.
///
/// ### Example
/// @code{.c}
/// if (net_modem_state_get() == NET_MODEM_READY) {
/// 	net_modem_dial("5551234");
/// }
/// @endcode
net_modem_state_t net_modem_state_get(void);

/// @brief How the last thing it did ended.
/// @return The result.
///
/// ### Example
/// @code{.c}
/// if (net_modem_result_get() == NET_MODEM_NO_CARRIER) {
/// 	dbgio_puts("The call ended\n");
/// }
/// @endcode
net_modem_result_t net_modem_result_get(void);

/// @brief The rate the modem said with its CONNECT: the phone line's.
/// @return Bits per second, 0 with no call or when it didn't say.
///
/// ### Example
/// @code{.c}
/// const uint32_t bits = net_modem_rate_get();
/// @endcode
uint32_t net_modem_rate_get(void);

/// @brief The bytes its driver lost.
/// @param counts Where they go.
///
/// ### Example
/// @code{.c}
/// net_modem_counts_t counts;
/// net_modem_counts_get(&counts);
/// @endcode
void net_modem_counts_get(net_modem_counts_t *counts);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_NET_H_ */
