/**
 *    Name:         reload.c
 *    Description:  janus reload (#28): watches the files of a project's assets, converts what changed with the build's own
 *                  satasset command, and sends it to the program that runs on the console, over the serial line its
 *                  pc_link.h server is on.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    docs/pc-link.md is the protocol, and its commands 40H to 42H are the ones used here. The build says what each asset
 *    is made with, in <build>/janus_reload/<program>.<asset>.json (sdk/cmake/saturn_asset.cmake). The program says which
 *    assets it takes, and with which layout and size: one it doesn't, or whose layout changed, isn't sent, and why is
 *    said here; the program refuses it too.
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "host.h"
#include "port.h"
#include "reload.h"

#define BUILD_DIR "build"
#define PRESET_DEFAULT "saturn"
#define RELOAD_DIR "janus_reload"
#define OUT_DIR "out"
#define OUT_TOKEN "@OUT@"
#define ASSET_FILE_OWNER "files"	/* saturn_asset_file's, which are of no program */
#define SPEED_DEFAULT 9600ul	/* PC_LINK_RATE_DEFAULT, and libssusb's */
#define WAIT_DEFAULT 10ul
#define WATCH_MS 200u
#define JSON_LIMIT (1u << 20)

/* libjanus's kernel/link/pc_link-internal.h has the same. */
#define COMMAND_INFO 0x40
#define COMMAND_ASSET_INFO 0x41
#define COMMAND_ASSET 0x42
#define PROTOCOL_VERSION 1
#define NAME_MAX_BYTES 47
#define HEAD_BYTES 9
#define HEAD_LONG_BYTES 13
#define ASSETS_MAX 256u

typedef struct {
	char *path;
	unsigned long long time;	/* of the last conversion; 0: it wasn't there */
} input_file;

typedef struct {
	char *name;
	char *program;
	char **command;		/* NULL at its end */
	char *data;		/* the converted bytes' file */
	char *header;		/* with <NAME>_LAYOUT */
	char *depfile;		/* NULL: it reads what inputs says and no more */
	input_file *inputs;
	size_t input_count;
	int settling;		/* a change seen, not converted yet */
} asset;

typedef struct {
	char name[NAME_MAX_BYTES + 1];
	uint32_t layout;
	uint32_t size;
} console_asset;

typedef struct {
	asset *assets;
	size_t count;
	const char *folder;	/* <build>/janus_reload */
	const char *program;
	int failed;
	console_asset *on_console;
	uint32_t on_console_count;
	uint32_t room;		/* the server's staging buffer */
	unsigned long speed;
	unsigned wait_ms;
} session;

/* ---- the line ---- */

static uint8_t check_of(uint8_t check, const uint8_t *data, size_t size)
{
	for (size_t i = 0; i < size; i++) {
		check ^= data[i];
		for (int bit = 0; bit < 8; bit++) check = (uint8_t)((check & 0x80) ? (check << 1) ^ 0x07 : check << 1);
	}
	return check;
}

static void put_long(uint8_t *at, uint32_t value)
{
	for (int i = 0; i < 4; i++) at[i] = (uint8_t)(value >> (24 - 8 * i));
}

static uint32_t get_long(const uint8_t *at)
{
	return ((uint32_t)at[0] << 24) | ((uint32_t)at[1] << 16) | ((uint32_t)at[2] << 8) | at[3];
}

static const char *status_text(int status)
{
	static const char *const TEXTS[] = {
		"done", "it came damaged (the check)", "a part of it was lost on the line", "the address isn't the PC's to write",
		"it doesn't fit in the server's staging buffer", "the program registers no such asset",
		"it has another size in the program", "the program was built with another version of it",
		"a value of the command is wrong"
	};
	return (status >= 0 && (size_t)status < sizeof(TEXTS) / sizeof(TEXTS[0])) ? TEXTS[status] : "an answer with no meaning";
}

/* COMMAND_INFO's or COMMAND_ASSET_INFO's answer: how many bytes it has, 0 to 255, or -1. */
static int ask(const session *s, uint8_t command, uint32_t value, uint8_t *answer)
{
	uint8_t head[HEAD_BYTES] = { command };
	uint8_t start[2];
	uint8_t check;
	put_long(&head[1], value);
	if (port_write(head, sizeof(head)) != 0) return -1;
	if (port_read(start, 1, s->wait_ms) != 1 || start[0] != 0) return -1;
	if (port_read(&start[1], 1, s->wait_ms) != 1) return -1;
	if (port_read(answer, start[1], s->wait_ms) != start[1] || port_read(&check, 1, s->wait_ms) != 1) return -1;
	return check_of(0, answer, start[1]) == check ? start[1] : -1;
}

/* What the program on the console takes. Asked before each asset is sent: another program may have been run since. */
static int console_read(session *s)
{
	uint8_t answer[256];
	s->on_console_count = 0;
	port_drain();
	int size = ask(s, COMMAND_INFO, 0, answer);
	if (size < 8) {
		fprintf(stderr, "janus: no answer from the console: is the program there, with pc_link_open() at %lu bits a second?\n",
			s->speed);
		return -1;
	}
	if (answer[0] != PROTOCOL_VERSION) {
		fprintf(stderr, "janus: the program's server speaks version %d of the protocol, this janus %d\n", answer[0],
			PROTOCOL_VERSION);
		return -1;
	}
	uint32_t count = get_long(answer) & 0xFFFFFFu;
	s->room = get_long(&answer[4]);
	if (count > ASSETS_MAX) return -1;
	free(s->on_console);
	s->on_console = (console_asset *)calloc(count ? count : 1, sizeof(console_asset));
	if (!s->on_console) return -1;
	for (uint32_t i = 0; i < count; i++) {
		console_asset *c = &s->on_console[i];
		size = ask(s, COMMAND_ASSET_INFO, i, answer);
		if (size < 9 || answer[8] > NAME_MAX_BYTES || size < 9 + answer[8]) {
			fprintf(stderr, "janus: the console's answer about its asset %lu didn't come whole\n", (unsigned long)i);
			return -1;
		}
		c->layout = get_long(answer);
		c->size = get_long(&answer[4]);
		memcpy(c->name, &answer[9], answer[8]);
	}
	s->on_console_count = count;
	return 0;
}

static int console_find(const session *s, const char *name)
{
	for (uint32_t i = 0; i < s->on_console_count; i++) {
		if (strcmp(s->on_console[i].name, name) == 0) return (int)i;
	}
	return -1;
}

/* ---- what the build made of each asset ---- */

static char *file_text(const char *path)
{
	size_t size;
	return read_text(path, JSON_LIMIT, &size);
}

/* text with every @OUT@ replaced by out. */
static char *out_fill(const char *text, const char *out)
{
	size_t n = strlen(text) + 1, lo = strlen(out), lt = strlen(OUT_TOKEN);
	for (const char *p = strstr(text, OUT_TOKEN); p; p = strstr(p + lt, OUT_TOKEN)) n += lo;
	char *r = (char *)malloc(n);
	if (!r) return NULL;
	char *w = r;
	while (*text) {
		if (strncmp(text, OUT_TOKEN, lt) == 0) {
			memcpy(w, out, lo);
			w += lo;
			text += lt;
		} else {
			*w++ = *text++;
		}
	}
	*w = '\0';
	return r;
}

static int input_add(asset *a, const char *path)
{
	for (size_t i = 0; i < a->input_count; i++) {
		if (strcmp(a->inputs[i].path, path) == 0) return 0;
	}
	input_file *grown = (input_file *)realloc(a->inputs, (a->input_count + 1) * sizeof(*grown));
	if (!grown) return -1;
	a->inputs = grown;
	input_file *f = &grown[a->input_count];
	f->path = str_dup(path);
	f->time = 0;
	if (!f->path) return -1;
	if (file_mtime(path, &f->time) != 0) f->time = 0;
	a->input_count++;
	return 0;
}

static void asset_free(asset *a)
{
	for (char **p = a->command; p && *p; p++) free(*p);
	for (size_t i = 0; i < a->input_count; i++) free(a->inputs[i].path);
	free(a->command); free(a->inputs); free(a->name); free(a->program); free(a->data); free(a->header); free(a->depfile);
}

static const char *text_of(const cJSON *object, const char *key)
{
	const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
	return cJSON_IsString(item) ? item->valuestring : NULL;
}

static int asset_fill(const session *s, const cJSON *json, asset *a)
{
	const char *name = text_of(json, "name"), *program = text_of(json, "program"), *data = text_of(json, "data");
	const cJSON *command = cJSON_GetObjectItemCaseSensitive(json, "command");
	const cJSON *inputs = cJSON_GetObjectItemCaseSensitive(json, "inputs");
	const cJSON *word;
	int count = cJSON_IsArray(command) ? cJSON_GetArraySize(command) : 0;
	if (!name || !program || !data || count == 0 || !cJSON_IsArray(inputs)) return -1;

	size_t n = strlen(s->folder) + strlen(OUT_DIR) + strlen(program) + strlen(name) + 4;
	char *out = (char *)malloc(n);
	if (!out) return -1;
	snprintf(out, n, "%s/%s/%s.%s", s->folder, OUT_DIR, program, name);
	a->name = str_dup(name);
	a->program = str_dup(program);
	a->data = out_fill(data, out);
	a->header = out_fill(OUT_TOKEN ".h", out);
	a->command = (char **)calloc((size_t)count + 1, sizeof(char *));
	int ok = a->name && a->program && a->data && a->header && a->command;
	int i = 0;
	cJSON_ArrayForEach(word, command) {
		if (!ok || !cJSON_IsString(word)) { ok = 0; break; }
		a->command[i] = out_fill(word->valuestring, out);
		if (!a->command[i]) { ok = 0; break; }
		if (i > 0 && strcmp(a->command[i - 1], "--depfile") == 0) a->depfile = str_dup(a->command[i]);
		i++;
	}
	cJSON_ArrayForEach(word, inputs) {
		if (!ok || !cJSON_IsString(word) || input_add(a, word->valuestring) != 0) { ok = 0; break; }
	}
	free(out);
	return ok ? 0 : -1;
}

static int json_seen(const char *file, int is_dir, void *user)
{
	session *s = (session *)user;
	size_t n = strlen(file);
	if (is_dir || n < 6 || strcmp(file + n - 5, ".json") != 0) return 0;
	char *path = str_join(s->folder, file);
	char *text = path ? file_text(path) : NULL;
	cJSON *json = text ? cJSON_Parse(text) : NULL;
	const char *program = json ? text_of(json, "program") : NULL;
	/* With --program, that one's and the disc's files; another program's asset of the same name isn't this one. */
	if (program && s->program && strcmp(program, s->program) != 0 && strcmp(program, ASSET_FILE_OWNER) != 0) goto out;

	asset *grown = (asset *)realloc(s->assets, (s->count + 1) * sizeof(*grown));
	if (grown) {
		s->assets = grown;
		memset(&grown[s->count], 0, sizeof(*grown));
		if (json && asset_fill(s, json, &grown[s->count]) == 0) {
			s->count++;
			goto out;
		}
		asset_free(&grown[s->count]);
	}
	fprintf(stderr, "janus: %s: not what the build writes there; configure it again\n", path ? path : file);
	s->failed = 1;
out:
	cJSON_Delete(json);
	free(text);
	free(path);
	return 0;
}

static int assets_read(session *s)
{
	if (!path_is_dir(s->folder) || list_dir(s->folder, json_seen, s) != 0) {
		fprintf(stderr, "janus: no %s: configure the project; saturn_add_asset(... RELOAD) or saturn_asset_file makes it\n",
			s->folder);
		return -1;
	}
	if (s->failed) return -1;
	for (size_t i = 0; i < s->count; i++) {
		for (size_t j = i + 1; j < s->count; j++) {
			if (strcmp(s->assets[i].name, s->assets[j].name) == 0) {
				fprintf(stderr, "janus: both %s and %s have an asset %s: say which program runs, with --program\n",
					s->assets[i].program, s->assets[j].program, s->assets[i].name);
				return -1;
			}
		}
	}
	return 0;
}

/* ---- a conversion ---- */

/* The files of a depfile's rule, "<target>: <file> <file> \": what a map's or a model's file names. */
static void depfile_read(asset *a)
{
	char *text = a->depfile ? file_text(a->depfile) : NULL;
	/* The colon that ends the target has a space after it; a drive's has a separator. */
	char *p = text ? strstr(text, ": ") : NULL;
	if (!p) { free(text); return; }
	p += 2;
	while (*p) {
		while (isspace((unsigned char)*p) || (*p == '\\' && (p[1] == '\n' || p[1] == '\r'))) p++;
		char *start = p, *w = p;
		if (!*p) break;
		while (*p && !isspace((unsigned char)*p)) {
			/* An escaped space or # is of the name; $$ is a $. */
			if (*p == '\\' && (p[1] == ' ' || p[1] == '#')) p++;
			else if (*p == '$' && p[1] == '$') p++;
			*w++ = *p++;
		}
		int more = *p != '\0';
		*w = '\0';
		if (more) p++;
		if (w > start) input_add(a, start);
	}
	free(text);
}

/* <NAME>_LAYOUT of the header the conversion wrote. */
static int layout_read(const asset *a, uint32_t *layout)
{
	char *text = file_text(a->header);
	const char *p = text ? strstr(text, "_LAYOUT 0x") : NULL;
	if (p) *layout = (uint32_t)strtoul(p + strlen("_LAYOUT "), NULL, 16);
	free(text);
	return p ? 0 : -1;
}

static int asset_convert(asset *a, uint8_t **data, size_t *size, uint32_t *layout)
{
	child_end end;
	int rc = run_process(a->command, &end);
	if (rc != 0) {
		if (!end.started) fprintf(stderr, "janus: %s did not start\n", a->command[0]);
		fprintf(stderr, "janus: %s: not converted, and the console keeps the one it has\n", a->name);
		return -1;
	}
	depfile_read(a);
	*data = read_file(a->data, size);
	if (*data && layout_read(a, layout) == 0) return 0;
	fprintf(stderr, "janus: %s: satasset gave no layout for it: is it this Janus's?\n", a->name);
	free(*data);
	*data = NULL;
	return -1;
}

static int asset_send(const session *s, const char *name, uint32_t index, const uint8_t *data, uint32_t size,
	uint32_t layout)
{
	uint8_t head[HEAD_LONG_BYTES] = { COMMAND_ASSET };
	uint8_t status;
	put_long(&head[1], index);
	put_long(&head[5], size);
	put_long(&head[9], layout);
	uint8_t check = check_of(check_of(0, head, sizeof(head)), data, size);
	/* 10 bits a character; what a port's own buffers hold is still on its way when the last write comes back. */
	unsigned long line_ms = (unsigned long)((size + 14ull) * 10000ull / s->speed);
	if (port_write(head, sizeof(head)) != 0 || port_write(data, size) != 0 || port_write(&check, 1) != 0
		|| port_read(&status, 1, (unsigned)(s->wait_ms + line_ms * 2)) != 1) {
		fprintf(stderr, "janus: %s: sent, and the console didn't answer\n", name);
		return -1;
	}
	if (status != 0) {
		fprintf(stderr, "janus: %s: the console refused it: %s\n", name, status_text(status));
		return -1;
	}
	printf("janus: %s: %lu bytes, on the console\n", name, (unsigned long)size);
	return 0;
}

static int asset_again(session *s, asset *a)
{
	uint8_t *data = NULL;
	size_t size = 0;
	uint32_t layout = 0;
	int rc = -1;
	if (asset_convert(a, &data, &size, &layout) != 0) return -1;
	if (console_read(s) != 0) goto out;
	int index = console_find(s, a->name);
	if (index < 0) {
		fprintf(stderr, "janus: %s: the program on the console doesn't register it (pc_link_assets_set())\n", a->name);
		goto out;
	}
	const console_asset *c = &s->on_console[index];
	if (size != c->size) {
		fprintf(stderr, "janus: %s: %lu bytes now and %lu in the program on the console: build it again and run it\n", a->name,
			(unsigned long)size, (unsigned long)c->size);
	} else if (layout != c->layout) {
		fprintf(stderr, "janus: %s: its sizes and counts aren't those the program on the console was built with: build it "
			"again and run it\n", a->name);
	} else if (size > s->room) {
		fprintf(stderr, "janus: %s: %lu bytes, and the server's staging buffer takes %lu\n", a->name, (unsigned long)size,
			(unsigned long)s->room);
	} else {
		rc = asset_send(s, a->name, (uint32_t)index, data, (uint32_t)size, layout);
	}
out:
	free(data);
	fflush(stdout);
	return rc;
}

/* 1 once a file of the asset has another time than at the last look, and has kept it since the look before: an editor
   that is still writing it moves it again. */
static int asset_changed(asset *a)
{
	int moved = 0;
	for (size_t i = 0; i < a->input_count; i++) {
		unsigned long long t;
		/* Gone: an editor that saves to another file and renames it. It is looked at when it is back. */
		if (file_mtime(a->inputs[i].path, &t) != 0 || t == a->inputs[i].time) continue;
		a->inputs[i].time = t;
		moved = 1;
	}
	int ready = a->settling && !moved;
	a->settling = moved;
	return ready;
}

/* ---- the command ---- */

static int number_read(const char *text, unsigned long *value)
{
	char *end;
	if (!isdigit((unsigned char)text[0])) return -1;
	*value = strtoul(text, &end, 10);
	return (*end == '\0' && *value > 0 && *value <= 10000000ul) ? 0 : -1;
}

/* janus reload [<project folder>] [--preset <name> | --build <folder>] [--program <name>] [--port <port>]
   [--speed <bits/s>] [--wait <seconds>] [--once] */
int cmd_reload(const char *root, int argc, char **argv)
{
	(void)root;
	const char *project = ".", *preset = PRESET_DEFAULT, *build = NULL;
	/* libssusb's variables: one setting for ssshell and for this. */
	const char *port = getenv("SSUSB_SERIAL_PORT"), *speed_text = getenv("SSUSB_SERIAL_SPEED");
	unsigned long wait = WAIT_DEFAULT;
	int once = 0, have_project = 0, rc = 2;
	session s;
	char *base = NULL, *build_dir = NULL, *folder = NULL, *out = NULL;
	memset(&s, 0, sizeof(s));

	for (int i = 2; i < argc; i++) {
		const char *a = argv[i];
		if (strcmp(a, "--once") == 0) {
			once = 1;
		} else if (strcmp(a, "--preset") == 0 || strcmp(a, "--build") == 0 || strcmp(a, "--program") == 0
			|| strcmp(a, "--port") == 0 || strcmp(a, "--speed") == 0 || strcmp(a, "--wait") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "janus: %s requires a value\n", a); return 2; }
			const char *v = argv[++i];
			if (strcmp(a, "--preset") == 0) preset = v;
			else if (strcmp(a, "--build") == 0) build = v;
			else if (strcmp(a, "--program") == 0) s.program = v;
			else if (strcmp(a, "--port") == 0) port = v;
			else if (strcmp(a, "--speed") == 0) speed_text = v;
			else if (number_read(v, &wait) != 0 || wait > 3600) {
				fprintf(stderr, "janus: --wait %s: not a number of seconds\n", v);
				return 2;
			}
		} else if (a[0] == '-' && a[1] != '\0') {
			fprintf(stderr, "janus: unknown option %s\n", a);
			return 2;
		} else if (!have_project) {
			project = a;
			have_project = 1;
		} else {
			fprintf(stderr, "janus: too many arguments\n");
			return 2;
		}
	}
	if (!port || !*port) {
		fprintf(stderr, "janus: reload needs --port: a serial port, or tcp:<port> for the emulator's\n");
		return 2;
	}
	s.speed = SPEED_DEFAULT;
	if (speed_text && number_read(speed_text, &s.speed) != 0) {
		fprintf(stderr, "janus: --speed %s: not a number of bits a second\n", speed_text);
		return 2;
	}
	s.wait_ms = (unsigned)(wait * 1000);

	base = str_join(project, BUILD_DIR);
	build_dir = build ? str_dup(build) : (base ? str_join(base, preset) : NULL);
	folder = build_dir ? str_join(build_dir, RELOAD_DIR) : NULL;
	out = folder ? str_join(folder, OUT_DIR) : NULL;
	if (!out) goto done;
	s.folder = folder;
	if (assets_read(&s) != 0) goto done;
	if (!path_is_dir(out) && make_dir(out) != 0) {
		fprintf(stderr, "janus: cannot create %s\n", out);
		goto done;
	}
	if (port_open(port, s.speed) != 0) goto done;
	rc = 1;
	if (console_read(&s) != 0) goto done;

	size_t matched = 0;
	for (size_t i = 0; i < s.count; i++) matched += console_find(&s, s.assets[i].name) >= 0;
	for (uint32_t i = 0; i < s.on_console_count; i++) {
		size_t j = 0;
		while (j < s.count && strcmp(s.assets[j].name, s.on_console[i].name) != 0) j++;
		if (j == s.count) fprintf(stderr, "janus: %s: the program takes it, and this build makes none\n", s.on_console[i].name);
	}
	if (matched == 0) {
		fprintf(stderr, "janus: the program on the console takes none of this build's assets\n");
		goto done;
	}
	if (once) {
		rc = 0;
		for (size_t i = 0; i < s.count; i++) {
			if (console_find(&s, s.assets[i].name) >= 0 && asset_again(&s, &s.assets[i]) != 0) rc = 1;
		}
		goto done;
	}

	/* What a file names besides itself is known after a conversion. */
	for (size_t i = 0; i < s.count; i++) {
		asset *a = &s.assets[i];
		child_end end;
		if (a->depfile && run_process(a->command, &end) == 0) depfile_read(a);
	}
	printf("janus: %lu assets watched; Ctrl+C ends it\n", (unsigned long)matched);
	fflush(stdout);
	for (;;) {
		sleep_ms(WATCH_MS);
		for (size_t i = 0; i < s.count; i++) {
			if (asset_changed(&s.assets[i])) asset_again(&s, &s.assets[i]);
		}
	}
done:
	port_close();
	for (size_t i = 0; i < s.count; i++) asset_free(&s.assets[i]);
	free(s.assets); free(s.on_console);
	free(base); free(build_dir); free(folder); free(out);
	return rc;
}
