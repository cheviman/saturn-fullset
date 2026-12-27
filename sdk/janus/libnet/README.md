# libnet

POSIX's sockets for the Saturn: `socket`, `connect`, `send`, `recv`, `poll` and the rest, with the headers, the constants
and the `errno` of any POSIX system, so a small program written for Linux builds here with nothing changed. Under them, the
transports: this machine itself (127.0.0.1), two consoles joined by the link cable, and PPP for a modem. On top, for a game
of two consoles, rollback.

A program takes it with `LIBRARIES net` in `saturn_add_disc`, or `janus add net`.

## Two consoles

The same disc goes in both, with the link cable between the two rear ports. The cable is a network of two machines,
10.0.0.1 and 10.0.0.2, and `link` is the other one's name.

```c
#include <net.h>

const net_link_config_t config = {.serial = net_sci_open(NULL)};

net_link_open(&config);
while (!net_link_up()) {
	net_poll();	// the two greet each other; it takes a fraction of a second
}
```

From there it is POSIX. [`sdk/samples/net_echo`](../../samples/net_echo) is a client and a server in `echo.c`, which
`cc echo.c -o echo` builds on Linux and macOS, and [`sdk/samples/net_pong`](../../samples/net_pong) a game.

## In a game's loop

Nothing here is a thread and nothing runs by itself: **`net_poll()` is the network's turn**, and a game calls it once a
frame. Its sockets are `O_NONBLOCK`, or its calls take `MSG_DONTWAIT`, and `recv` gives what came or `EAGAIN`.

A call that waits is for a menu or a tool. While it waits it goes round `net_poll()` and the function given to
`net_wait_set()`, which may draw a frame. The interrupts are never masked meanwhile, so the V-blank's work goes on.

## Rollback

[`rollback.h`](rollback.h), `#include <net/rollback.h>`: each console plays every frame at once with the other player's buttons
guessed, and when the guess was wrong it goes back and plays those frames again. The game gives its state's memory, the
function that plays a frame of its rules, and one that sends a packet. The rules must depend on that memory and the
players' buttons and on nothing else. `rollback_apart()` says when they don't: the two ends compare their states every 16
frames.

## What it costs

On the native emulator, master SH-2, `-O2` with LTO (`sdk/tests/net_disc.py`, 27-12-2026). Not measured on a console.

| | cycles |
| --- | --- |
| `net_poll()` with nothing to do | 370 |
| `recv` with nothing there (`EAGAIN`) | 424 |
| `send` of a datagram of 32 bytes; of 512 | 3,200; 7,300 |
| `net_poll()` with a datagram of 32 that came | 2,600 |
| `recv` of a datagram of 32 | 1,430 |
| `send` of 32 bytes of a stream; of 512 | 1,230; 3,350 |
| the interrupt of a character sent; received | 63; 79 |
| the longest `rollback_frame()` of `net_pong` | 12,700 |

A frame has 448,000. The line full both ways, 10,500 characters each way a second, is 5.5 % of the CPU.

Two emulators joined, at 104,976 bit/s: a state of 32 bytes goes and comes back in 19.4 ms, and a stream takes 9,600 bytes
a second of the 10,498 the line has.

## Memory

All of it static, nothing is malloc'd. A program has what it uses: the link's and the SCI's only with `net_link_open` and
`net_sci_open`, rollback's with `rollback_start`.

| | bytes |
| --- | --- |
| code, with TCP, UDP, the names, the link and the SCI | about 52 KB: lwIP 34, the sockets and names 13, the link and the SCI 4 |
| the sockets: 8, each with its datagrams' list | 1,188 |
| what is sent and not yet acknowledged | 8,208 |
| what came and wasn't read: 40 pieces of 128 | 5,763 |
| lwIP's connections, segments and tables | 2,600 |
| names (`getaddrinfo`, DNS) | 1,370 |
| the link | 4,799 |
| the SCI's buffers | 1,582 |
| the modem's buffers, over the rest | 3,200 of memory |
| PPP, over the rest | 4,800, and 32 KB of code |
| `rollback_t` | 688, and the state's size by the guessed frames plus one |

## What isn't POSIX

- **Descriptors** are 32 to 39: 8 sockets, the ones that wait for `accept` among them. `close`, `read` and `write` take them
  and the files' both; `poll`, `select` and `fcntl` take sockets alone. `write(1, ...)` reaches stdout only in a program that also uses
  files (`open`).
- **IPv4 alone**, `SOCK_STREAM` and `SOCK_DGRAM`. No `AF_UNIX`, no `socketpair`, no raw sockets, no `sendmsg` or `recvmsg`,
  no `MSG_OOB`.
- **No signals**: `send` on a closed connection gives `EPIPE` and no SIGPIPE, and no call gives `EINTR`.
- **One CPU, and not from an interrupt.** No threads: a server that serves several at once does it with `poll`.
- **No `fork`, `exec` or processes**: a program's `main` is one function of the disc's.
- `close` never waits, whatever `SO_LINGER` says: the last bytes leave in later `net_poll()`s. With a linger of 0 seconds it resets the
  connection, as POSIX says.
- `SO_SNDBUF` and `SO_RCVBUF` are taken and change nothing: a stream has 2,144 bytes each way.
- A datagram that doesn't fit the transport's packet gives `EMSGSIZE`: they aren't cut in pieces. Over the link it is
  548 bytes. Eight datagrams wait for each socket, and more are lost.
- `getaddrinfo` knows digits, `localhost`, `link`, and four services (`echo`, `domain`, `http`, `https`). Other names go to
  the DNS server the provider gave, over PPP; the link has none.

## The link's frames

PPP's framing (RFC 1662): `7E`, the bytes, their CRC-16 with the low byte first, `7E`; a `7E` or a `7D` among them goes as
`7D` and the byte with bit 5 turned. The first byte says what it is:

| byte | what follows |
| --- | --- |
| `01` | a greeting: the version (1), the address this end has already (1, 2, or 0 for none), its number and the number it heard from the other, 4 bytes each with the high one first |
| `02` | an IP packet, up to 576 bytes |

Each end draws a number and greets, four times a second until both have heard each other and once a second later. The lower
number is 10.0.0.1, unless one of the two has its address already: it keeps it when the other is started again. Three seconds with no greeting nor packet take the link down. A damaged frame is thrown away: a datagram
is lost, and TCP sends a stream's bytes again.

## The cable

The official link cable is HSS-0107. What it wires is known from schematics, listed with their sources in the
`saturn-link` project's `hw/pico-link/README.md`; **no console of ours has run this yet**:

- it crosses each SH-2's TxD and RxD, master to master and slave to slave, and joins the two SCKs and grounds;
- Jo Engine (2026.13, MIT, `jo_engine/serial.c`) drives it asynchronous with SMR and BRR at 0: a bit every 128 cycles.

libnet uses the master's SCI, asynchronous, 8 bits, no parity, one stop bit, at 111,861 bit/s by default (104,976 with the
clock of 320 pixels): half of what Jo Engine sets, so that a character is 2,560 cycles and an interrupt held for one
loses nothing. `net_sci_config_t.rate` changes it, up to 223,721.

- **The two consoles must have the same screen width.** 320 and 352 pixels are two clocks, 6.6 % apart, and a character
  goes wrong past 5 %. NTSC and PAL of one width are 0.7 % apart, and that is fine.
- While the link is open, the log's lines and stdout's text, which use the same line, wait in the log's memory and go out when
  it closes; the oldest are lost when they don't fit.

`//?` The clocked mode would be 8 times faster. Which of the two consoles would give the clock, and whether the cable
carries it, isn't known here.

## PPP

`net_ppp_open()` takes a line whose other end has already answered, agrees with the provider, gives it the user and the
password, and takes the address and the names' server it gets. From there the sockets are the same. A program that
doesn't call it carries none of its 32 KB.

The password is given with CHAP (RFC 1994), which sends a digest of it. With PAP (RFC 1334) it goes in clear, and it is
the other end that asks for one or the other: whoever answers the call could have it for the asking. So PAP is refused,
and a provider that has nothing else ends the call (`NET_PPP_LOST`), unless the program sets `allow_pap` in
`net_ppp_config_t`.

**No console has run it.** It runs on a PC against lwIP's own server (`sdk/tests/net`), and on the native emulator, whose
NetLink calls the same server over TCP (`sdk/tests/netlink.py`).

## The NetLink modem

```c
#include <net.h>

const net_serial_t * const modem = net_modem_open(NULL);	// NULL: no modem in the slot

while (net_modem_state_get() == NET_MODEM_STARTING) {
	net_poll();
}
net_modem_dial("5551234");
while (net_modem_state_get() == NET_MODEM_CALLING) {
	net_poll();
}
if (net_modem_state_get() == NET_MODEM_CONNECTED) {
	const net_ppp_config_t config = {.serial = modem, .user = "player", .password = "saturn"};

	net_ppp_open(&config);	// from here as above
}
```

`net_modem_open()` powers the modem in the cartridge slot (SMPC commands 0AH and 0BH), sets its 16550 UART (at
`0x25895001`, 57,600 bit/s by default) and takes its interrupt, the SCU's external 12. It unmasks the A-Bus's interrupts
(IMS bit 15) until `net_modem_close()`. `net_modem_dial()` and `net_modem_answer()` make the call with `ATDT` and `ATA`, and
`net_modem_hangup()` ends it by DTR, or with `+++` and `ATH0` if that doesn't. When the carrier is lost the state goes back to
`NET_MODEM_READY` with `NET_MODEM_NO_CARRIER`, and PPP over the line ends with `NET_PPP_LOST` without waiting for the other
end's silence. RTS is lowered while the driver's buffer is nearly full, so a program late with `net_poll()` loses nothing.

**Where the hardware's facts are from, and what isn't known.** Sega publishes no manual of the modem: the facts are Yabause's,
joengine's and saturn-libs's (each named in `modem.c`), and the native's modem is made from the same ones, so the two
agreeing says nothing about a console. `//?` What a console's modem takes to answer after its power is on, whether its
interrupt behaves as the native's, and the SCU's A-Bus acknowledge (AIACK), which the CD block's interrupts share, are all to
be measured. An incoming call (`RING`) isn't told to the program.

## lwIP

TCP, UDP and DNS are [lwIP](https://savannah.nongnu.org/projects/lwip/) 2.2.1 (tag `STABLE-2_2_1_RELEASE`, commit
`77dcd25a72509eb83f72b033d219b1d40cd8eb95`), by Adam Dunkels, the Swedish Institute of Computer Science and its
contributors, under the 3-clause BSD licence in [`lwip/COPYING`](lwip/COPYING): a program that carries it gives that
notice with its binary. Its PPP comes from pppd and has notices of its own at the head of each file of
[`lwip/netif/ppp`](lwip/netif/ppp), Carnegie Mellon University's among them: a program with `net_ppp_open()` gives those
too. [`lwip/`](lwip) has the files it needs, with LF line ends and the changes below. Its options are
[`port/lwipopts.h`](port/lwipopts.h)'s. Its own sockets aren't used: they need threads. `socket.c` is over its
callbacks, and `net.c` starts its parts one by one, as `lwip_init()` would bring PPP into every program.

Why TCP for two consoles, when a small protocol would do: it costs 34 KB of code against some 5, but `connect`, `accept`, a
half-closed stream and a full window are TCP's own rules, which that protocol would have to write again, and the modem
needs it whatever the cable does.

Our changes to its files, each marked `Janus (#47)` where it is. Master is `af676ca4`, of 04-12-2026:

| File in `lwip/netif/ppp` | What it does | In master |
|---|---|---|
| `lcp.c`, `lcp_reqci()` and `CILEN_MAXNAK` | The Nak of a Configure-Request stops where its buffer of 512 bytes ends. A request of 1,500 bytes, each option of 4 Nak'd with 4, wrote 984 bytes past it | yes, taken from it |
| `lcp.c`, `nakroom` in the same | It stops too where the request's own buffer ends, since the Nak is copied over it. An authentication asked for in 4 bytes is Nak'd in 5, so 102 of them wrote 102 bytes past it | no |
| `chap-new.c`, `chap_respond()` | The answer's buffer is taken after looking at the challenge: a short one, or one that comes when it isn't expected, kept its 332 bytes of the heap of 8 KB for ever | no |
| `utils.c`, `ppp_vslprintf()` | A text with its length isn't read past it. The other end's name in a challenge has no 0 after it, and was read up to the first one in memory | no |

To update it: the same files of a later tag, these changes again where the tag lacks them (`grep -r "Janus (#47)"` finds
them), and `ctest` of [`sdk/tests/net`](../../tests/net), whose controls undo each one but the last, which only a build
with ASan sees (`-fsanitize=address -DMEM_LIBC_MALLOC=1 -DMEMP_MEM_MALLOC=1`, the case `ppp`).

## Checks

- [`sdk/tests/net`](../../tests/net), on the PC with its own compiler: two machines, each its own copy of the library,
  joined by a line that loses, changes, repeats and swaps bytes; every call's answers; the echo's client and server as
  they are; PPP with a provider, with one that only takes PAP and with one that means harm (requests with the longest
  Naks, challenges that can't be answered), lwIP's guards around every buffer on; and 28 controls, the library or our
  changes to lwIP with a rule broken.
- [`sdk/tests/rollback`](../../tests/rollback), on the PC: a match of the two-console Pong through a network whose lag changes, each
  frame against the same buttons played with no network, and 9 controls, among them a piece of the state left out.
- [`sdk/tests/net_disc.py`](../../tests/net_disc.py), on the native emulator: the calls and their costs, and two emulators joined by
  their SCIs with the test's disc, the echo and the Pong.
