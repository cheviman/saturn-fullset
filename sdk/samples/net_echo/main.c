/**
 *    Name:         main.c
 *    Description:  The echo sample's Saturn side (#47): opens the link cable and calls echo.c's main() with a command line,
 *                  the server on one console and the client on the other, as the link says which is which
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The same disc goes in both consoles. The back screen says how it went: blue waiting for the cable, green with every byte
 *    back, red with an error.
 */

#include <janus.h>

#include <net.h>

#define ECHO_PORT	"7"
#define ECHO_BYTES	"16384"

#define COLOR_WAITING	RGB1555(1, 0, 0, 16)
#define COLOR_RUNNING	RGB1555(1, 16, 16, 0)
#define COLOR_GOOD	RGB1555(1, 0, 16, 0)
#define COLOR_FAILED	RGB1555(1, 16, 0, 0)

// Mednafen's debug port, for tests/net_disc.py: the SCI is the link's. On a console nothing is there.
#define DEBUG_PORT	0x22100001UL

// echo.c's main(), by the name CMakeLists.txt gives it.
int echo_main(int argc, char **argv);

static void
_screen(rgb1555_t color, const char *text)
{
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), color);
	dbgio_printf("\x1b[H\x1b[2J\x1b[4;4H%s", text);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// What the echo's blocking calls do while they wait: the display goes on, a frame at a time. The link's line is taken care
// of by its interrupts meanwhile.
static void
_frame(void *work __unused)
{
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	char *server[] = {"echo", "server", ECHO_PORT, "1", NULL};
	char *client[] = {"echo", "client", "link", ECHO_PORT, ECHO_BYTES, NULL};
	const net_link_config_t config = {.serial = net_sci_open(NULL)};

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	_screen(COLOR_WAITING, "Waiting for the other console");
	net_wait_set(_frame, NULL);
	(void)net_link_open(&config);
	while (!net_link_up()) {
		net_poll();
		_frame(NULL);
	}

	const bool first = (net_link_end_get() == NET_LINK_END_FIRST);

	_screen(COLOR_RUNNING, first ? "Server" : "Client: 16384 bytes and back");

	// The server's socket is there before the client asks for it.
	for (uint32_t i = 0; !first && (i < 30); i++) {
		net_poll();
		_frame(NULL);
	}

	const int result = first ? echo_main(4, server) : echo_main(5, client);

	_screen((result == 0) ? COLOR_GOOD : COLOR_FAILED, (result == 0) ? "Every byte came back" : "Failed");

	const char said[] = {'e', 'c', 'h', 'o', ':', ' ', (char)('0' + result), '\n'};

	for (uint32_t i = 0; i < sizeof(said); i++) {
		*(volatile uint8_t *)DEBUG_PORT = (uint8_t)said[i];
	}

	// The close goes on in here.
	while (true) {
		net_poll();
		_frame(NULL);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), COLOR_WAITING);
	vdp2_tvmd_display_set();
}
