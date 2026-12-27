<!--
	Name:         net.md
	Description:  libnet's calls, one line each, to find the one a task needs (#47)
	Version:      0.2.0
	Created:      27-12-2026
	Modified:     27-12-2026
	Author:       Sebastian Toyos
-->

# libnet: the calls

From `net/net.h`, `net/net/rollback.h` and the POSIX headers under `<Janus>/sh2eb-elf/include/net/`. This page finds the call; **the header is
the reference** for using it. The library's `README.md` has its memory, its costs and what isn't POSIX.

## The network's turn and the transports: `<net.h>`

- `net_poll()` — takes what came, answers and sends again what was lost; a game calls it once a frame, and nothing else moves the network.
- `net_wait_set(wait, work)` — what a call that waits does besides the network: draw a frame, for one.
- `net_sci_open(config)` — takes the master SH-2's SCI (the link cable's line); `NULL` for the defaults. Silences stdout and the log.
- `net_sci_close()`, `net_sci_rate_get()`, `net_sci_counts_get(counts)` — gives it back; its real rate; the characters it lost.
- `net_link_open(config)` — two machines over a line of bytes, an IP address each; it comes up later, in `net_poll()`.
- `net_link_up()`, `net_link_end_get()`, `net_link_close()`, `net_link_counts_get(counts)` — whether the other end answers; which end this is; frames sent, received and damaged.
- `net_ppp_open(config)`, `net_ppp_close()`, `net_ppp_state_get()` — PPP over a line whose modem has already called. The password goes with CHAP; a provider that only has PAP is refused unless `config.allow_pap`, which sends it in clear. The line is `net_modem_open()`'s, once connected.
- `net_modem_open(config)`, `net_modem_close()` — the NetLink modem in the cartridge slot, `NULL` for the defaults; `NULL` back with no modem. Not run on a console.
- `net_modem_dial(number)`, `net_modem_answer()`, `net_modem_hangup()` — the call, finished in later `net_poll()`s.
- `net_modem_state_get()`, `net_modem_result_get()`, `net_modem_rate_get()`, `net_modem_counts_get(counts)` — what it is doing; how the last thing ended; the line's rate from CONNECT; bytes lost.
- `NET_LINK_ADDRESS_FIRST`, `NET_LINK_ADDRESS_SECOND`, `NET_ADDRESS(a, b, c, d)` — 10.0.0.1, 10.0.0.2, and any other, in the machine's order (`htonl`).

## POSIX

- `<sys/socket.h>` — `socket` (`AF_INET`, `SOCK_STREAM`, `SOCK_DGRAM`, `SOCK_NONBLOCK`), `bind`, `listen`, `accept`, `connect`, `shutdown`, `send`, `sendto`, `recv`, `recvfrom`, `getsockname`, `getpeername`, `getsockopt`, `setsockopt`.
- `<unistd.h>`, `<fcntl.h>`, `<poll.h>`, `<sys/select.h>` — `close`, `read`, `write`, `fcntl` (`O_NONBLOCK`), `poll`, `select`.
- `<netdb.h>`, `<arpa/inet.h>` — `getaddrinfo` (`"localhost"`, `"link"` for the other console), `getnameinfo`, `inet_pton`, `inet_ntop`.

## Rollback: `<net/rollback.h>`

- `rollback_memory_size(regions, count, frames)` — the bytes its saved states take.
- `rollback_start(rollback, config)` — a match: the state's memory, `step` (a frame of the rules) and `send` (a packet).
- `rollback_receive(rollback, bytes, size)` — a packet of the other console's.
- `rollback_frame(rollback, input)` — one frame: puts right what was guessed wrong, plays it, sends this player's buttons; false when it waited.
- `rollback_apart(rollback, frame)` — whether the two consoles' states came apart: something the rules read isn't in the state.
- `rollback_counts_get(rollback)` — frames played, waited and played again.
