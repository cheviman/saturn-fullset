/**
 *    Name:         update.c
 *    Description:  janus update, rollback, use and versions (#43): a release's package downloaded or given, checked by
 *                  its SHA-256, unpacked beside the installed ones and made the current one. A package is the SDK, the
 *                  toolchains, the emulator, the tools and the agent skill in one folder, so they move together.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The folder the packages are unpacked in (~/janus in getting started):
 *
 *        janus-0.2.0-windows-x64/      one folder a version, as its package holds it; none is ever changed
 *        janus-0.3.0-windows-x64/
 *        janus-current/current.txt     the current version's folder and, on the next line, the one before it
 *        janus-current/bin/            the launchers (launcher.c), one for each program of a package's bin/: this is the
 *                                      folder on PATH, the same whatever version is current
 *        janus-current/part/           a download and what is being unpacked; an update starts by emptying it
 *        janus-current/lock            held while a command changes any of this
 *
 *    current.txt has folder names, not paths, so the whole folder can be moved. What makes a version current is one
 *    rename, of the new current.txt over the old; everything before it touches only part/ and a folder nobody uses yet.
 *    So an update cut at any point leaves the version that was current working, and running it again finishes it:
 *    tools/tests/update/update_test.py cuts it at each of its steps.
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "host.h"
#include "sha256.h"
#include "update.h"

/* Where the releases are (docs/decisions.md, #43): <url>/latest/download/<file> is GitHub's address of the newest
   release's file, and <url>/download/v<version>/<file> of one release's. --url or JANUS_UPDATE_URL name another place
   laid out the same. */
#define RELEASES_URL "https://github.com/cheviman/saturn-fullset/releases"
#define RELEASES_ENV "JANUS_UPDATE_URL"
/* tools/package/release_info.py writes it: the version, and each package's name, size and SHA-256. */
#define RELEASE_INFO "janus-release.json"
#define CHANGELOG "CHANGELOG.md"

#define CURRENT_DIR "janus-current"
#define CURRENT_FILE CURRENT_DIR "/current.txt"
#define LAUNCHERS_DIR CURRENT_DIR "/bin"
#define PART_DIR CURRENT_DIR "/part"
#define UNPACK_DIR PART_DIR "/x"
#define LOCK_FILE CURRENT_DIR "/lock"
#define LAUNCHER "share/janus/launcher" PROGRAM_SUFFIX
/* The user's own file in an install (janus check's settings), which an update brings along. */
#define USER_INI "share/janus/emulator.ini"

/* The longest each text is read: far over what they are (0.1.0's MANIFEST.json is under 2 MB), and a limit for what
   isn't one of ours. */
#define INFO_LIMIT ((size_t)1 << 20)
#define TEXT_LIMIT ((size_t)64 << 20)
#define VERSION_PART_MAX 5	/* digits */
#define NAME_MAX_SIZE 128

/* tools/package/package.py's PLATFORMS. A zip holds no links; the tar.xz has the toolchain's. */
static const struct { const char *name, *ext; int links; } platforms[] = {
	{ "windows-x64", ".zip", 0 },
	{ "linux-x64", ".tar.xz", 1 },
	{ "macos-universal", ".tar.xz", 1 },
};
#define PLATFORMS (sizeof(platforms) / sizeof(platforms[0]))

static void say(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fputs("janus: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
}

/* update_test.py's cut: with JANUS_UPDATE_CUT=<n> the program ends at its n-th step as if it had been killed, with
   nothing closed or cleaned. Each change of a file or a folder below has a step before it and one after. */
static void step(void)
{
	static long count, cut = -1;
	if (cut < 0) {
		const char *env = getenv("JANUS_UPDATE_CUT");
		cut = env ? strtol(env, NULL, 10) : 0;
	}
	if (cut > 0 && ++count == cut) {
		fflush(stdout);
		_Exit(99);
	}
}

/* ---- versions ---- */

int version_parse(const char *text, release_version *v)
{
	for (int i = 0; i < 3; i++) {
		int digits = 0;
		v->part[i] = 0;
		while (*text >= '0' && *text <= '9') {
			if (++digits > VERSION_PART_MAX) return -1;
			v->part[i] = v->part[i] * 10 + (*text++ - '0');
		}
		if (digits == 0 || *text != (i < 2 ? '.' : '\0')) return -1;
		text++;
	}
	return 0;
}

int version_compare(const release_version *a, const release_version *b)
{
	for (int i = 0; i < 3; i++)
		if (a->part[i] != b->part[i]) return a->part[i] < b->part[i] ? -1 : 1;
	return 0;
}

/* ---- an installed Janus ---- */

/* What an install says it is: its MANIFEST.json's version and platform. */
typedef struct {
	char *version;
	const char *platform;	/* one of platforms */
	const char *ext;
	int links;
} install;

static const char *json_text(const cJSON *object, const char *key)
{
	const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
	return cJSON_IsString(item) ? item->valuestring : NULL;
}

static cJSON *read_json(const char *path, size_t limit)
{
	size_t size;
	char *text = read_text(path, limit, &size);
	cJSON *json = text ? cJSON_Parse(text) : NULL;
	free(text);
	return json;
}

static cJSON *read_manifest(const char *root)
{
	char *path = str_join(root, "MANIFEST.json");
	cJSON *json = path ? read_json(path, TEXT_LIMIT) : NULL;
	free(path);
	return json;
}

static int manifest_install(const cJSON *manifest, install *out)
{
	const char *version = json_text(manifest, "version"), *platform = json_text(manifest, "platform");
	release_version v;
	memset(out, 0, sizeof(*out));
	if (!version || !platform || version_parse(version, &v) != 0) return -1;
	for (size_t i = 0; i < PLATFORMS; i++) {
		if (strcmp(platform, platforms[i].name) != 0) continue;
		out->platform = platforms[i].name;
		out->ext = platforms[i].ext;
		out->links = platforms[i].links;
		out->version = str_dup(version);
		return out->version ? 0 : -1;
	}
	return -1;
}

/* 0, or -1 when <root> isn't a package unpacked. */
static int read_install(const char *root, install *out)
{
	cJSON *manifest = read_manifest(root);
	int rc = manifest ? manifest_install(manifest, out) : -1;
	if (!manifest) memset(out, 0, sizeof(*out));
	cJSON_Delete(manifest);
	return rc;
}

char *installed_version(const char *root)
{
	install in;
	if (read_install(root, &in) == 0) return in.version;
	return str_dup(JANUS_SDK_VERSION);
}

/* The folder a root is in: "" at the top of a POSIX tree, so that joining it gives /<name>. */
static char *parent_of(const char *root)
{
	char *home = str_dup(root);
	char *slash = home ? strrchr(home, '/') : NULL;
	if (slash) *slash = '\0';
	else if (home) *home = '\0';
	return home;
}

typedef struct {
	char *folder, *version;
} install_item;

/* Every installed version of a folder, for this computer's platform. */
typedef struct {
	const char *home, *platform;
	install_item *item;
	size_t count, room;
	int error;
} install_list;

static void free_installs(install_list *l)
{
	for (size_t i = 0; i < l->count; i++) {
		free(l->item[i].folder);
		free(l->item[i].version);
	}
	free(l->item);
	l->item = NULL;
	l->count = l->room = 0;
}

static int install_cb(const char *name, int is_dir, void *user)
{
	install_list *l = (install_list *)user;
	if (!is_dir || strcmp(name, CURRENT_DIR) == 0) return 0;
	char *path = str_join(l->home, name);
	install in = { 0 };
	int ours = path && read_install(path, &in) == 0;
	free(path);
	if (!ours) return 0;
	if (strcmp(in.platform, l->platform) != 0) { free(in.version); return 0; }
	if (l->count == l->room) {
		size_t room = l->room ? l->room * 2 : 8;
		install_item *bigger = (install_item *)realloc(l->item, room * sizeof(*l->item));
		if (!bigger) { free(in.version); l->error = 1; return 1; }
		l->item = bigger;
		l->room = room;
	}
	l->item[l->count].folder = str_dup(name);
	l->item[l->count].version = in.version;
	if (!l->item[l->count++].folder) { l->error = 1; return 1; }
	return 0;
}

static int by_version(const void *a, const void *b)
{
	const install_item *x = (const install_item *)a, *y = (const install_item *)b;
	release_version vx, vy;
	version_parse(x->version, &vx);
	version_parse(y->version, &vy);
	int c = version_compare(&vx, &vy);
	return c ? c : strcmp(x->folder, y->folder);
}

static int list_installs(const char *home, const char *platform, install_list *l)
{
	memset(l, 0, sizeof(*l));
	l->home = home;
	l->platform = platform;
	if (list_dir(*home ? home : "/", install_cb, l) != 0 || l->error) {
		free_installs(l);
		return -1;
	}
	if (l->count) qsort(l->item, l->count, sizeof(*l->item), by_version);
	return 0;
}

/* The folder name of an installed version, or NULL. */
static char *installed_folder(const char *home, const char *platform, const char *version)
{
	install_list l;
	char *folder = NULL;
	if (list_installs(home, platform, &l) != 0) return NULL;
	for (size_t i = 0; i < l.count && !folder; i++)
		if (strcmp(l.item[i].version, version) == 0) folder = str_dup(l.item[i].folder);
	free_installs(&l);
	return folder;
}

char *find_installed(const char *root, const char *version)
{
	install in;
	if (read_install(root, &in) != 0) return NULL;
	char *home = parent_of(root);
	char *folder = home ? installed_folder(home, in.platform, version) : NULL;
	char *path = folder ? str_join(home, folder) : NULL;
	free(folder);
	free(home);
	free(in.version);
	return path;
}

/* ---- current.txt ---- */

/* A folder's name and nothing that leads out of the folder it is in. */
static int plain_name(const char *s)
{
	if (!*s || strcmp(s, ".") == 0 || strcmp(s, "..") == 0) return 0;
	for (; *s; s++)
		if (*s == '/' || *s == '\\' || *s == ':' || (unsigned char)*s < 0x20) return 0;
	return 1;
}

typedef struct {
	char *current, *previous;	/* folder names; NULL when there is none */
} current_state;

static void free_state(current_state *s)
{
	free(s->current);
	free(s->previous);
	memset(s, 0, sizeof(*s));
}

static void read_state(const char *home, current_state *s)
{
	size_t size;
	memset(s, 0, sizeof(*s));
	char *path = str_join(home, CURRENT_FILE);
	char *text = path ? read_text(path, INFO_LIMIT, &size) : NULL;
	free(path);
	char **slot[2] = { &s->current, &s->previous };
	char *line = text;
	for (int i = 0; i < 2 && line; i++) {
		char *next = strchr(line, '\n');
		if (next) *next++ = '\0';
		size_t n = strlen(line);
		if (n && line[n - 1] == '\r') line[n - 1] = '\0';
		if (plain_name(line)) *slot[i] = str_dup(line);
		line = next;
	}
	free(text);
}

static int write_state(const char *home, const char *current, const char *previous)
{
	size_t n = strlen(current) + (previous ? strlen(previous) + 1 : 0) + 2;
	char *text = (char *)malloc(n), *path = str_join(home, CURRENT_FILE);
	int rc = -1;
	if (text && path) {
		snprintf(text, n, "%s\n%s%s", current, previous ? previous : "", previous ? "\n" : "");
		step();
		rc = write_file_whole(path, text, strlen(text));
		step();
	}
	free(text);
	free(path);
	return rc;
}

/* Makes janus-current and takes its lock. 0, or -1 with the reason said. */
static int take_lock(const char *home)
{
	char *dir = str_join(home, CURRENT_DIR), *lock = str_join(home, LOCK_FILE);
	int rc = -1;
	if (dir && lock) {
		step();
		if (!path_is_dir(dir) && make_dir(dir) != 0) {
			say("cannot create %s: Janus's folder must be one you can write in", dir);
		} else {
			step();
			int got = lock_file(lock);
			if (got == 0) rc = 0;
			else if (got > 0) say("another janus is changing the installed versions in %s: try again when it ends", *home ? home : "/");
			else say("cannot write %s", lock);
		}
	}
	free(dir);
	free(lock);
	return rc;
}

/* ---- the launchers ---- */

typedef struct {
	const char *bin, *launchers, *launcher;
	int error;
} launcher_ctx;

static int launcher_cb(const char *name, int is_dir, void *user)
{
	launcher_ctx *c = (launcher_ctx *)user;
	size_t n = strlen(name), s = strlen(PROGRAM_SUFFIX);
	if (is_dir || n <= s || strcmp(name + n - s, PROGRAM_SUFFIX) != 0) return 0;
	char *program = str_join(c->bin, name), *to = str_join(c->launchers, name);
	size_t room = n + sizeof(".part");
	char *part_name = (char *)malloc(room), *part = NULL;
	if (part_name) {
		snprintf(part_name, room, "%s.part", name);
		part = str_join(c->launchers, part_name);
	}
	if (!program || !to || !part) {
		c->error = 1;
	} else if (is_executable(program) && !path_exists(to)) {
		/* One that is there stays: it may be the one running this command, which Windows doesn't let be replaced,
		   and every version's does the same (launcher.c). */
		step();
		if (copy_file(c->launcher, part) != 0 || make_executable(part) != 0 || replace_file(part, to) != 0) {
			say("cannot write %s", to);
			c->error = 1;
		}
		step();
	}
	free(program);
	free(to);
	free(part_name);
	free(part);
	return c->error;
}

/* A launcher in janus-current/bin for each program of the version's bin/. The launcher is that version's, or this
   janus's when it is from before them (0.1.0). 0, or -1 with the reason said. */
static int make_launchers(const char *home, const char *folder, const char *root)
{
	char *version = str_join(home, folder);
	char *bin = version ? str_join(version, "bin") : NULL, *dir = str_join(home, LAUNCHERS_DIR);
	char *launcher = version ? str_join(version, LAUNCHER) : NULL;
	int rc = -1;
	if (launcher && !path_exists(launcher)) {
		free(launcher);
		launcher = str_join(root, LAUNCHER);
	}
	if (bin && dir && launcher) {
		launcher_ctx c = { bin, dir, launcher, 0 };
		step();
		if (!path_is_dir(dir) && make_dir(dir) != 0) say("cannot create %s", dir);
		else if (!path_exists(launcher)) say("no %s: is this an installed Janus?", launcher);
		else if (list_dir(bin, launcher_cb, &c) != 0) say("cannot read %s", bin);
		else rc = c.error ? -1 : 0;
	}
	free(version);
	free(bin);
	free(dir);
	free(launcher);
	return rc;
}

/* Says the PATH line when the janus a terminal finds isn't the launcher. */
static void say_path(const char *home)
{
	char *dir = str_join(home, LAUNCHERS_DIR), *found = find_program("janus" PROGRAM_SUFFIX);
	char *whole = found ? absolute_path(found) : NULL, *want = dir ? absolute_path(dir) : NULL;
	int same = 0;
	if (whole && want) {
		size_t n = strlen(want);
		same = strlen(whole) > n && whole[n] == '/';
		for (size_t i = 0; i < n && same; i++) {
#ifdef _WIN32
			same = tolower((unsigned char)whole[i]) == tolower((unsigned char)want[i]);
#else
			same = whole[i] == want[i];
#endif
		}
	}
	if (dir && !same)
		printf("\nPut this folder on your PATH, in place of another Janus's bin: it runs the current version, so later\n"
			"updates and rollbacks don't change it.\n  %s\n", dir);
	free(dir);
	free(found);
	free(whole);
	free(want);
}

/* Makes a folder the current version. root: this janus's. 0, or -1 with the reason said. */
static int make_current(const char *home, const char *folder, const char *root)
{
	current_state s;
	int rc = -1;
	read_state(home, &s);
	if (!s.current) {
		/* The first time, the version before is the one this janus is of. */
		s.current = last_component(root);
	}
	if (make_launchers(home, folder, root) == 0) {
		int same = s.current && strcmp(s.current, folder) == 0;
		const char *previous = same ? s.previous : s.current;
		if (previous && strcmp(previous, folder) == 0) previous = NULL;
		rc = write_state(home, folder, previous);
		if (rc != 0) say("cannot write %s/" CURRENT_FILE, home);
	}
	free_state(&s);
	return rc;
}

/* ---- the changelog ---- */

int changelog_between(const char *text, const char *from, const char *to, changelog_cb cb, void *user)
{
	release_version low, high, v;
	int count = 0;
	if (version_parse(from, &low) != 0 || version_parse(to, &high) != 0) return 0;
	const char *line = text, *heading = NULL, *body = NULL;
	size_t heading_size = 0;
	for (;;) {
		int is_heading = strncmp(line, "## ", 3) == 0;
		if (is_heading || !*line) {
			if (heading) cb(heading, heading_size, body, (size_t)(line - body), user), count++;
			heading = NULL;
			if (!*line) break;
			char number[3 * (VERSION_PART_MAX + 1)];
			size_t n = strspn(line + 3, "0123456789.");
			heading_size = strcspn(line, "\r\n");
			if (n < sizeof(number)) {
				memcpy(number, line + 3, n);
				number[n] = '\0';
				if (version_parse(number, &v) == 0 && version_compare(&v, &low) > 0 && version_compare(&v, &high) <= 0) {
					heading = line;
					body = line + heading_size;
				}
			}
		}
		const char *next = strchr(line, '\n');
		line = next ? next + 1 : line + strlen(line);
	}
	return count;
}

/* A release's text on the terminal: it came from outside, so its control characters (a terminal's commands) don't
   go through. */
static void print_plain(const char *text, size_t size)
{
	for (size_t i = 0; i < size; i++) {
		unsigned char c = (unsigned char)text[i];
		if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7F)) putchar(c);
	}
}

static void print_release(const char *heading, size_t heading_size, const char *body, size_t body_size, void *user)
{
	(void)user;
	print_plain(heading, heading_size);
	print_plain(body, body_size);
}

static void print_changes(const char *path, const char *from, const char *to)
{
	size_t size;
	char *text = read_text(path, TEXT_LIMIT, &size);
	if (!text) return;
	printf("\nWhat changes from %s to %s:\n\n", from, to);
	if (changelog_between(text, from, to, print_release, NULL) == 0) printf("(its changelog has no entry for it)\n");
	free(text);
}

/* ---- checking a package ---- */

/* A path inside a package, as package.py writes them: parts of printable ASCII between '/', with none of the
   characters a system reads as something else (Windows' '\\', ':' and wildcards), none "." or "..", and a blank only
   between two others (CMake's own help has "MSYS Makefiles.rst"). */
static int inner_path(const char *p, size_t n)
{
	size_t start = 0;
	if (n == 0 || n > 4096) return 0;
	for (size_t i = 0; i <= n; i++) {
		if (i == n || p[i] == '/') {
			size_t part = i - start;
			if (part == 0) return 0;	/* "/a", "a//b", "a/" */
			/* "." and "..", and what Windows takes for them: it drops a name's last dots. */
			if (p[i - 1] == '.' || p[i - 1] == ' ' || p[start] == ' ') return 0;
			start = i + 1;
			continue;
		}
		unsigned char c = (unsigned char)p[i];
		if (c < 0x20 || c >= 0x7F || strchr("\\:*?\"<>|", c)) return 0;
	}
	return 1;
}

typedef struct {
	const char *text;
	size_t size;
} span;

/* The next line of a text, without its end. 0 when there is none. */
static int next_line(const char **at, span *line)
{
	if (!**at) return 0;
	size_t n = strcspn(*at, "\n");
	line->text = *at;
	line->size = (n > 0 && (*at)[n - 1] == '\r') ? n - 1 : n;
	*at += n + ((*at)[n] == '\n');
	return 1;
}

/* The last word of a line, taken off it. */
static span last_word(span *line)
{
	size_t end = line->size, start;
	while (end > 0 && line->text[end - 1] == ' ') end--;
	start = end;
	while (start > 0 && line->text[start - 1] != ' ') start--;
	span word = { line->text + start, end - start };
	line->size = start;
	return word;
}

static int span_is(span a, const char *text)
{
	return a.size == strlen(text) && memcmp(a.text, text, a.size) == 0;
}

/* Where a link of the package points, read from the folder it is in: 0 when it leaves the package's folder. <at> is
   the link's own path, whose first part is that folder. */
static int link_inside(span at, span target)
{
	int depth = -1;	/* of the folder the link is in, counted from the package's */
	if (target.size == 0 || target.text[0] == '/') return 0;
	for (size_t i = 0; i < at.size; i++) depth += at.text[i] == '/';
	size_t start = 0;
	for (size_t i = 0; i <= target.size; i++) {
		if (i < target.size && target.text[i] != '/') {
			unsigned char c = (unsigned char)target.text[i];
			if (c <= 0x20 || c >= 0x7F || strchr("\\:", c)) return 0;
			continue;
		}
		span part = { target.text + start, i - start };
		if (span_is(part, "..")) {
			if (--depth < 0) return 0;
		} else if (part.size && !span_is(part, ".")) {
			depth++;
		}
		start = i + 1;
	}
	return 1;
}

typedef struct {
	span name;
	char kind;	/* - d l h, as tar lists it */
} archive_entry;

/* By name, in a system that doesn't tell A from a either, with '/' before any other character: what is under a path
   comes right after it. */
static int by_name(const void *a, const void *b)
{
	span x = ((const archive_entry *)a)->name, y = ((const archive_entry *)b)->name;
	for (size_t i = 0; i < x.size && i < y.size; i++) {
		int p = x.text[i] == '/' ? 0 : tolower((unsigned char)x.text[i]);
		int q = y.text[i] == '/' ? 0 : tolower((unsigned char)y.text[i]);
		if (p != q) return p - q;
	}
	return x.size == y.size ? 0 : x.size < y.size ? -1 : 1;
}

static int same_name(span a, span b)
{
	return a.size == b.size && memcmp(a.text, b.text, a.size) == 0;
}

/* Whether <entry> is <parent>'s name and more after a '/'. */
static int under(const archive_entry *entry, const archive_entry *parent)
{
	archive_entry start = *entry;
	if (entry->name.size <= parent->name.size || entry->name.text[parent->name.size] != '/') return 0;
	start.name.size = parent->name.size;
	return by_name(&start, parent) == 0;
}

/* An archive's entries before any is unpacked, since cmake -E tar writes one named "../x" or "/x" where it says
   (tried on CMake 4.2.3, 24-12-2026). names is what "tar tf" lists, a name a line; details what "tar tvf" does,
   whose first letter is the kind (- d l h) and whose end is the name and, for a link, "-> target" or
   "link to target". A name with a line break in it makes lines that aren't an entry's. NULL, or what is wrong. */
static const char *check_entries(const char *names, const char *details, const char *top, int links, span *bad)
{
	size_t count = 0, top_size = strlen(top);
	const char *at = names, *why = NULL;
	span line, detail;
	while (next_line(&at, &line)) count++;
	archive_entry *entry = count ? (archive_entry *)calloc(count, sizeof(*entry)) : NULL;
	bad->text = "";
	bad->size = 0;
	if (count == 0) return "it is empty";
	if (!entry) return "there is no memory for its listing";

	at = names;
	const char *detail_at = details;
	for (size_t i = 0; i < count; i++) {
		next_line(&at, &line);
		*bad = line;
		if (!next_line(&detail_at, &detail)) { why = "its listing can't be read"; goto out; }
		char kind = detail.size ? detail.text[0] : 0;
		if (kind == 'd' && line.size && line.text[line.size - 1] == '/') line.size--;
		if (!inner_path(line.text, line.size)) { why = "an entry's name isn't a path inside the package"; goto out; }
		if (line.size < top_size || memcmp(line.text, top, top_size) != 0
				|| (line.size > top_size ? line.text[top_size] != '/' : kind != 'd')) {
			why = "an entry is outside the package's folder";
			goto out;
		}
		entry[i].name = line;
		entry[i].kind = kind;
		if (kind == 'l' || kind == 'h') {
			span target = last_word(&detail);
			if (!links) { why = "an entry is a link, which this package has none of"; goto out; }
			if (kind == 'l') {
				if (!span_is(last_word(&detail), "->") || !link_inside(line, target)) {
					why = "a link points outside the package";
					goto out;
				}
			} else {
				/* A second name of a file: one that came before, by its path in the archive. */
				size_t j = 0;
				if (!span_is(last_word(&detail), "to") || !span_is(last_word(&detail), "link")) j = i;
				while (j < i && !same_name(entry[j].name, target)) j++;
				if (j == i) { why = "a link points outside the package"; goto out; }
			}
			/* Taken word by word: a link's name or target with a blank isn't read, and is refused. */
			span word = last_word(&detail);
			if (!same_name(word, line)) { why = "its listing can't be read"; goto out; }
		} else if (kind != '-' && kind != 'd') {
			why = "an entry is neither a file, a folder nor a link";
			goto out;
		} else {
			if (kind == 'd' && detail.text[detail.size - 1] == '/') detail.size--;
			if (detail.size <= line.size || detail.text[detail.size - line.size - 1] != ' '
					|| memcmp(detail.text + detail.size - line.size, line.text, line.size) != 0) {
				why = "its listing can't be read";
				goto out;
			}
		}
	}
	if (next_line(&detail_at, &detail)) { why = "its listing can't be read"; goto out; }
	/* A file unpacked "under" a link would be written where the link points: cmake -E tar does it on Linux (3.28.3,
	   24-12-2026). So nothing is under anything but a folder; and a name comes once, or a file could be written
	   through the link that had it. A zip's link made on Windows' side of the format (system byte 0) is listed as a
	   file, and cmake writes it as one: check_tree finds it. */
	qsort(entry, count, sizeof(*entry), by_name);
	for (size_t i = 1; i < count; i++) {
		const archive_entry *before = &entry[i - 1], *this = &entry[i];
		*bad = this->name;
		if (before->kind != 'd' && under(this, before)) { why = "an entry goes through a link or a file"; goto out; }
		if (by_name(before, this) == 0 && !(before->kind == 'd' && this->kind == 'd')
				&& !(links && before->kind == '-' && this->kind == '-' && !same_name(before->name, this->name))) {
			why = "it has a name twice";
			goto out;
		}
	}
out:
	free(entry);
	return why;
}

/* The files a folder has, links as what they are; a folder that is a link stops it. */
typedef struct {
	const char *folder;
	size_t files;
	int error;
} count_ctx;

static int count_cb(const char *name, int is_dir, void *user)
{
	count_ctx *c = (count_ctx *)user;
	char *path = str_join(c->folder, name);
	int type = path ? path_type(path) : 0;
	(void)is_dir;
	if (type == 'd') {
		count_ctx inner = { path, 0, 0 };
		if (list_dir(path, count_cb, &inner) != 0 || inner.error) c->error = 1;
		c->files += inner.files;
	} else if (type == 'f' || (type == 'l' && !path_is_dir(path))) {
		c->files++;
	} else {
		c->error = 1;
	}
	free(path);
	return c->error;
}

static int by_text(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* An unpacked package against its MANIFEST.json: each file's size and SHA-256. just_unpacked: also that nothing else is
   there, and each file goes to the disk, so that a power cut after the update doesn't leave a file half written.
   0, or -1 with the reason said. */
static int check_tree(const char *root, const char *version, const char *platform, int just_unpacked)
{
	int rc = -1;
	install in = { 0 };
	cJSON *manifest = read_manifest(root);
	char *whole = absolute_path(root);
	const char **paths = NULL;
	size_t count = 0;
	if (!manifest || manifest_install(manifest, &in) != 0) {
		say("%s has no MANIFEST.json of a package", root);
		goto out;
	}
	if (strcmp(in.version, version) != 0 || strcmp(in.platform, platform) != 0) {
		say("%s says it is Janus %s for %s, not %s for %s", root, in.version, in.platform, version, platform);
		goto out;
	}
	const cJSON *files = cJSON_GetObjectItemCaseSensitive(manifest, "files"), *file;
	int n = cJSON_IsArray(files) ? cJSON_GetArraySize(files) : 0;
	paths = n > 0 ? (const char **)malloc((size_t)n * sizeof(*paths)) : NULL;
	if (!paths || !whole) {
		say("%s: its MANIFEST.json names no files", root);
		goto out;
	}
	cJSON_ArrayForEach(file, files) {
		const char *rel = json_text(file, "path"), *sum = json_text(file, "sha256");
		const cJSON *size = cJSON_GetObjectItemCaseSensitive(file, "size");
		const cJSON *executable = cJSON_GetObjectItemCaseSensitive(file, "executable");
		if (!rel || !sum || !cJSON_IsNumber(size) || !inner_path(rel, strlen(rel))) {
			say("%s: its MANIFEST.json has an entry that is no file of a package", root);
			goto out;
		}
		char *path = str_join(root, rel), got[SHA256_TEXT_SIZE];
		unsigned long long got_size = 0;
		const char *why = NULL;
		if (!path) goto out;
		if (path_type(path) == 'l') {
			/* The listing followed each link by its words; here the system did. */
			char *real = absolute_path(path);
			size_t w = strlen(whole);
			if (!real || strncmp(real, whole, w) != 0 || real[w] != '/') why = "points outside the package";
			free(real);
		}
		if (!why && sha256_file(path, got, &got_size) != 0) why = "is missing";
		if (!why && ((double)got_size != size->valuedouble || strcmp(got, sum) != 0)) why = "isn't the file its MANIFEST.json says";
		if (!why && cJSON_IsTrue(executable) && !is_executable(path)) why = "can't be run";
		if (why) say("%s %s", path, why);
		else if (just_unpacked) write_out(path);
		free(path);
		if (why) goto out;
		paths[count++] = rel;
	}
	if (just_unpacked) {
		count_ctx c = { root, 0, 0 };
		if (list_dir(root, count_cb, &c) != 0 || c.error) {
			say("%s: a folder of it can't be read, or is a link", root);
			goto out;
		}
		/* As many files as names, no name twice, and every name a file: nothing is there that has no name. */
		qsort(paths, count, sizeof(*paths), by_text);
		int twice = 0;
		for (size_t i = 1; i < count; i++) twice |= strcmp(paths[i - 1], paths[i]) == 0;
		if (twice || c.files != count + 1) {
			say("%s has files its MANIFEST.json doesn't name", root);
			goto out;
		}
		char *last = str_join(root, "MANIFEST.json");
		if (!last) goto out;
		flush_all(last);
		free(last);
	}
	rc = 0;
out:
	free((void *)paths);
	free(whole);
	free(in.version);
	cJSON_Delete(manifest);
	return rc;
}

/* ---- getting a package ---- */

typedef struct {
	const char *root;	/* this janus's */
	char *home;
	char *folder;		/* this janus's, a name */
	install here;
	char *cmake;		/* the package's, or the one on PATH */
	/* Where a release's files come from: a releases address, or a folder. */
	const char *url;
	char *from_dir;
	char *version;		/* the version asked for, NULL the newest */
	/* The release's file for this computer. */
	char *name, *archive;	/* janus-<version>-<platform>, and that with its extension */
	char sum[SHA256_TEXT_SIZE];
	unsigned long long size;	/* 0: not known */
} update_ctx;

static void free_update(update_ctx *u)
{
	free(u->home); free(u->folder); free(u->here.version); free(u->cmake); free(u->from_dir); free(u->version);
	free(u->name); free(u->archive);
	memset(u, 0, sizeof(*u));
}

/* https, a file:// address, or http to this same computer, where nobody is between: update_test.py's server. */
static int allowed_url(const char *url)
{
	static const char *const local[] = { "http://127.0.0.1", "http://localhost" };
	for (const char *c = url; *c; c++)
		if ((unsigned char)*c <= 0x20 || (unsigned char)*c == 0x7F || *c == '"' || *c == '\\') return 0;
	if (strncmp(url, "https://", 8) == 0 || strncmp(url, "file://", 7) == 0) return 1;
	for (size_t i = 0; i < sizeof(local) / sizeof(local[0]); i++) {
		size_t n = strlen(local[i]);
		if (strncmp(url, local[i], n) != 0) continue;
		const char *rest = url + n;
		/* Digits after a ':' and then the path, so "http://127.0.0.1:80@elsewhere/" isn't this computer. */
		if (*rest == ':') rest += 1 + strspn(rest + 1, "0123456789");
		if (*rest == '\0' || *rest == '/') return 1;
	}
	return 0;
}

/* One of the release's files into <to>. 0, or -1 with the reason said. */
static int fetch(const update_ctx *u, const char *file, const char *to)
{
	int rc = -1;
	step();
	if (u->from_dir) {
		char *from = str_join(u->from_dir, file);
		rc = from ? copy_file(from, to) : -1;
		if (rc != 0) say("cannot read %s", from ? from : file);
		free(from);
		step();
		return rc;
	}
	size_t n = strlen(u->url) + strlen(file) + (u->version ? strlen(u->version) : 0) + 64;
	char *url = (char *)malloc(n), *out = NULL, *script = str_join(u->root, "share/janus/cmake/janus_download.cmake");
	size_t m = strlen(to) + sizeof("-DOUTPUT=");
	char *url_arg = (char *)malloc(n + sizeof("-DURL="));
	out = (char *)malloc(m);
	if (url && url_arg && out && script) {
		if (u->version) snprintf(url, n, "%s/download/v%s/%s", u->url, u->version, file);
		else snprintf(url, n, "%s/latest/download/%s", u->url, file);
		snprintf(url_arg, n + sizeof("-DURL="), "-DURL=%s", url);
		snprintf(out, m, "-DOUTPUT=%s", to);
		char *args[] = { u->cmake, url_arg, out, "-P", script, NULL };
		child_end end;
		printf("downloading %s\n", url);
		fflush(stdout);
		rc = run_to_file(args, NULL, &end) == 0 ? 0 : -1;
		if (rc != 0) say("cannot download %s", url);
	}
	free(url);
	free(url_arg);
	free(out);
	free(script);
	step();
	return rc;
}

static int hex_sum(const char *s, char out[SHA256_TEXT_SIZE])
{
	size_t n = 0;
	for (; s[n]; n++) {
		if (n == SHA256_TEXT_SIZE - 1 || !isxdigit((unsigned char)s[n])) return -1;
		out[n] = (char)tolower((unsigned char)s[n]);
	}
	out[n] = '\0';
	return n == SHA256_TEXT_SIZE - 1 ? 0 : -1;
}

/* Sets the version and the names that follow from it: they are never taken from what was downloaded. */
static int set_version(update_ctx *u, const char *version)
{
	char *copy = str_dup(version);
	free(u->version);
	free(u->name);
	free(u->archive);
	u->version = copy;
	u->name = (char *)malloc(NAME_MAX_SIZE);
	u->archive = (char *)malloc(NAME_MAX_SIZE);
	if (!copy || !u->name || !u->archive) return -1;
	snprintf(u->name, NAME_MAX_SIZE, "janus-%s-%s", version, u->here.platform);
	snprintf(u->archive, NAME_MAX_SIZE, "%s%s", u->name, u->here.ext);
	return 0;
}

static int file_is(const char *path, const char *sum, unsigned long long size)
{
	char got[SHA256_TEXT_SIZE];
	unsigned long long got_size;
	return sha256_file(path, got, &got_size) == 0 && strcmp(got, sum) == 0 && (size == 0 || size == got_size);
}

/* An entry of janus-release.json: its SHA-256, and its size. */
static int read_sum(const cJSON *entry, char sum[SHA256_TEXT_SIZE], unsigned long long *size)
{
	const char *text = json_text(entry, "sha256");
	const cJSON *number = cJSON_GetObjectItemCaseSensitive(entry, "size");
	/* 2^53: over it a JSON number isn't exact. */
	if (!text || hex_sum(text, sum) != 0 || !cJSON_IsNumber(number) || number->valuedouble < 1
			|| number->valuedouble > 9007199254740992.0) return -1;
	*size = (unsigned long long)number->valuedouble;
	return 0;
}

/* The release's janus-release.json: its version, this computer's package, and its changelog's sum ("" when it has
   none). 0, or -1 with the reason said. */
static int read_release(update_ctx *u, const char *path, char log_sum[SHA256_TEXT_SIZE], unsigned long long *log_size)
{
	cJSON *info = read_json(path, INFO_LIMIT);
	const char *version = info ? json_text(info, "version") : NULL;
	const cJSON *packages = info ? cJSON_GetObjectItemCaseSensitive(info, "packages") : NULL, *p;
	release_version v;
	int rc = -1;
	log_sum[0] = '\0';
	if (!version || version_parse(version, &v) != 0 || !cJSON_IsArray(packages)) {
		say("%s isn't a release's " RELEASE_INFO, path);
	} else if (u->version && strcmp(u->version, version) != 0) {
		say(RELEASE_INFO " is Janus %s's, not %s's", version, u->version);
	} else if (set_version(u, version) == 0) {
		cJSON_ArrayForEach(p, packages) {
			const char *platform = json_text(p, "platform"), *file = json_text(p, "file");
			if (!platform || strcmp(platform, u->here.platform) != 0) continue;
			if (file && strcmp(file, u->archive) == 0 && read_sum(p, u->sum, &u->size) == 0) rc = 0;
			break;
		}
		if (rc != 0) say("Janus %s's " RELEASE_INFO " has no package for %s", version, u->here.platform);
		const cJSON *log = cJSON_GetObjectItemCaseSensitive(info, "changelog");
		if (!log || read_sum(log, log_sum, log_size) != 0) log_sum[0] = '\0';
	}
	cJSON_Delete(info);
	return rc;
}

static int run_cmake(const update_ctx *u, const char *folder, const char *mode, const char *archive, const char *out)
{
	char *args[] = { u->cmake, "-E", "chdir", (char *)folder, u->cmake, "-E", "tar", (char *)mode, (char *)archive, NULL };
	child_end end;
	return run_to_file(args, out, &end) == 0 && end.started ? 0 : -1;
}

/* Unpacks the checked archive into part/x and checks it. The folder's path (malloc'd), or NULL with the reason said. */
static char *unpack(const update_ctx *u, const char *archive)
{
	char *part = str_join(u->home, PART_DIR), *into = str_join(u->home, UNPACK_DIR);
	char *names_file = str_join(u->home, PART_DIR "/names.txt"), *details_file = str_join(u->home, PART_DIR "/details.txt");
	char *names = NULL, *details = NULL, *tree = NULL, *result = NULL;
	size_t size;
	if (!part || !into || !names_file || !details_file) goto out;
	step();
	if (run_cmake(u, part, "tf", archive, names_file) != 0 || run_cmake(u, part, "tvf", archive, details_file) != 0
			|| !(names = read_text(names_file, TEXT_LIMIT, &size)) || strlen(names) != size
			|| !(details = read_text(details_file, TEXT_LIMIT, &size)) || strlen(details) != size) {
		say("%s can't be read", archive);
		goto out;
	}
	span bad;
	const char *why = check_entries(names, details, u->name, u->here.links, &bad);
	if (why) {
		/* Without its control characters: it goes to a terminal. */
		char text[200];
		size_t n = 0;
		for (; n < bad.size && n < sizeof(text) - 1; n++)
			text[n] = ((unsigned char)bad.text[n] < 0x20 || (unsigned char)bad.text[n] >= 0x7F) ? '?' : bad.text[n];
		text[n] = '\0';
		say("%s refused: %s (%s)", u->archive, why, text);
		goto out;
	}
	step();
	if (make_dir(into) != 0) { say("cannot create %s", into); goto out; }
	step();
	printf("unpacking %s\n", u->archive);
	fflush(stdout);
	if (run_cmake(u, into, "xf", archive, NULL) != 0) { say("%s can't be unpacked", archive); goto out; }
	step();
	tree = str_join(into, u->name);
	printf("checking its files\n");
	fflush(stdout);
	if (!tree || check_tree(tree, u->version, u->here.platform, 1) != 0) goto out;
	step();
	result = tree;
	tree = NULL;
out:
	free(part);
	free(into);
	free(names_file);
	free(details_file);
	free(names);
	free(details);
	free(tree);
	return result;
}

/* Runs the new version's janus: one this computer can't run (a Linux older than the package's) never becomes the
   current one. */
static int answers(const char *tree)
{
	char *janus = str_join(tree, "bin/janus" PROGRAM_SUFFIX);
	child_end end;
	char *args[] = { janus, "--version", NULL };
	int rc = janus ? run_to_file(args, NULL, &end) : -1;
	if (rc != 0) say("%s doesn't run on this computer", janus ? janus : tree);
	free(janus);
	return rc;
}

/* The settings the user keeps in the current install's share/janus go into the new one, which has none. */
static int bring_settings(const update_ctx *u, const char *current, const char *tree)
{
	char *old = str_join(u->home, current), *from = old ? str_join(old, USER_INI) : NULL, *to = str_join(tree, USER_INI);
	int rc = 0;
	if (from && to && path_exists(from) && !path_exists(to)) {
		step();
		rc = copy_file(from, to);
		if (rc != 0) say("cannot copy %s", from);
	}
	free(old);
	free(from);
	free(to);
	return rc;
}

/* ---- the commands ---- */

/* What every command here starts from. 0, or -1 with the reason said. */
static int start(const char *root, update_ctx *u)
{
	memset(u, 0, sizeof(*u));
	u->root = root;
	if (read_install(root, &u->here) != 0) {
		say("%s isn't a package unpacked (no MANIFEST.json of one): a Janus installed from the repository is updated by "
			"building and installing it again", root);
		return -1;
	}
	u->home = parent_of(root);
	u->folder = last_component(root);
	return u->home && u->folder ? 0 : -1;
}

int cmd_update(const char *root, int argc, char **argv)
{
	const char *from = NULL, *sum = NULL, *asked = NULL, *url = NULL;
	int check = 0;
	for (int i = 2; i < argc; i++) {
		const char *a = argv[i], **value = NULL;
		if (strcmp(a, "--check") == 0) { check = 1; continue; }
		if (strcmp(a, "--from") == 0) value = &from;
		else if (strcmp(a, "--sha256") == 0) value = &sum;
		else if (strcmp(a, "--version") == 0) value = &asked;
		else if (strcmp(a, "--url") == 0) value = &url;
		if (!value) { say("unknown option %s", a); return 2; }
		if (i + 1 >= argc) { say("%s requires a value", a); return 2; }
		*value = argv[++i];
	}
	release_version v, now;
	if (asked && version_parse(asked, &v) != 0) { say("--version %s: a release's is x.y.z", asked); return 2; }
	char given_sum[SHA256_TEXT_SIZE];
	if (sum && hex_sum(sum, given_sum) != 0) { say("--sha256 %s: it is 64 hexadecimal digits", sum); return 2; }
	if (sum && !from) { say("--sha256 is for the package --from names"); return 2; }
	if (from && (url || asked)) { say("--from takes neither --url nor --version: the package says them"); return 2; }

	update_ctx u;
	current_state s = { NULL, NULL };
	char *part = NULL, *info = NULL, *log = NULL, *archive = NULL, *tree = NULL, *target = NULL, *current_version = NULL;
	char *offline = NULL, *current_root = NULL;
	char log_sum[SHA256_TEXT_SIZE] = "";
	unsigned long long log_size = 0;
	int rc = 1, shown = 0;
	if (start(root, &u) != 0) goto out;

	const char *env = getenv(RELEASES_ENV);
	u.url = url ? url : env && *env ? env : RELEASES_URL;
	if (from) {
		offline = absolute_path(from);
		if (!offline || !path_exists(offline)) { say("%s: no such file", from); goto out; }
		u.from_dir = parent_of(offline);
		char *name = last_component(offline);
		/* janus-<version>-<platform><ext>, for this computer. */
		char version[3 * (VERSION_PART_MAX + 1)] = "";
		size_t n = name && strncmp(name, "janus-", 6) == 0 ? strspn(name + 6, "0123456789.") : 0;
		if (n && n < sizeof(version)) { memcpy(version, name + 6, n); version[n] = '\0'; }
		int ours = version_parse(version, &v) == 0 && set_version(&u, version) == 0 && strcmp(name, u.archive) == 0;
		free(name);
		if (!ours) { say("%s isn't a package for this computer: janus-<version>-%s%s", from, u.here.platform, u.here.ext); goto out; }
	} else {
		if (!allowed_url(u.url)) { say("%s: an address must be https:// or file://", u.url); goto out; }
		if (asked && set_version(&u, asked) != 0) goto out;
	}
	u.cmake = str_join(root, "bin/cmake" PROGRAM_SUFFIX);
	if (u.cmake && !path_exists(u.cmake)) {
		free(u.cmake);
		u.cmake = find_program("cmake" PROGRAM_SUFFIX);
	}
	if (!u.cmake) { say("no cmake in %s/bin nor on PATH", root); goto out; }

	if (take_lock(u.home) != 0) goto out;
	part = str_join(u.home, PART_DIR);
	info = str_join(u.home, PART_DIR "/" RELEASE_INFO);
	log = str_join(u.home, PART_DIR "/" CHANGELOG);
	if (!part || !info || !log) goto out;
	step();
	if (remove_tree(part) != 0 || make_dir(part) != 0) { say("cannot empty %s", part); goto out; }
	step();

	/* What the release is, and the SHA-256 its package must have. */
	if (sum) {
		memcpy(u.sum, given_sum, sizeof(u.sum));
	} else {
		char *beside = u.from_dir ? str_join(u.from_dir, RELEASE_INFO) : NULL;
		if (beside && !path_exists(beside)) {
			say("no " RELEASE_INFO " beside %s to check it by: download it from the release's page too, or give the SHA-256 "
				"that page has with --sha256", from);
			free(beside);
			goto out;
		}
		free(beside);
		if (fetch(&u, RELEASE_INFO, info) != 0 || read_release(&u, info, log_sum, &log_size) != 0) goto out;
	}

	/* From the version that is current, which this janus may not be. */
	read_state(u.home, &s);
	const char *current = s.current ? s.current : u.folder;
	current_root = str_join(u.home, current);
	current_version = current_root && path_is_dir(current_root) ? installed_version(current_root) : NULL;
	if (!current_version) {
		current = u.folder;
		current_version = str_dup(u.here.version);
	}
	if (!current_version || version_parse(current_version, &now) != 0 || version_parse(u.version, &v) != 0) goto out;
	int order = version_compare(&v, &now);
	if (order == 0 || (order < 0 && !asked && !from)) {
		printf("Janus %s is the current version", current_version);
		if (order == 0) printf("%s.\n", asked || from ? "" : " and the newest release");
		else printf("; the newest release is %s.\n", u.version);
		rc = 0;
		goto out;
	}
	printf("Janus %s -> %s\n", current_version, u.version);

	/* The jump's changelog, before anything is changed; one that can't be had is no reason to stop here. */
	char *log_beside = u.from_dir ? str_join(u.from_dir, CHANGELOG) : NULL;
	if (log_sum[0] && order > 0 && (!u.from_dir || (log_beside && path_exists(log_beside))) && fetch(&u, CHANGELOG, log) == 0) {
		if (file_is(log, log_sum, log_size)) {
			print_changes(log, current_version, u.version);
			shown = 1;
		} else {
			say(CHANGELOG " isn't the one " RELEASE_INFO " names: not shown");
		}
	}
	free(log_beside);
	if (check) {
		printf("\nNothing was changed. janus update%s%s installs it.\n", asked ? " --version " : from ? " --from " : "",
			asked ? asked : from ? from : "");
		rc = 0;
		goto out;
	}

	target = str_join(u.home, u.name);
	if (!target) goto out;
	char *there = installed_folder(u.home, u.here.platform, u.version);
	if (there) {
		/* Its folder may have another name; the package's own is the usual one. */
		free(target);
		target = str_join(u.home, there);
		free(u.name);
		u.name = there;
		if (!target) goto out;
	}
	if (path_type(target) != 0) {
		/* Unpacked before: by an update cut after it, by hand, or gone back from. */
		printf("%s is there already: checking its files\n", u.name);
		fflush(stdout);
		if (check_tree(target, u.version, u.here.platform, 0) != 0) {
			say("nothing was changed. Move %s away and update again", target);
			goto out;
		}
	} else {
		if (offline) {
			archive = str_dup(offline);
		} else {
			archive = str_join(part, u.archive);
			if (!archive || fetch(&u, u.archive, archive) != 0) goto out;
		}
		if (!archive) goto out;
		if (!file_is(archive, u.sum, u.size)) {
			say("%s isn't the package its release names (another size or SHA-256): nothing was changed", u.archive);
			goto out;
		}
		tree = unpack(&u, archive);
		if (!tree) { say("nothing was changed"); goto out; }
		if (!shown && order > 0) {
			char *inside = str_join(tree, "share/janus/" CHANGELOG);
			if (inside && path_exists(inside)) print_changes(inside, current_version, u.version);
			free(inside);
		}
		step();
		if (answers(tree) != 0 || bring_settings(&u, current, tree) != 0) { say("nothing was changed"); goto out; }
		step();
		if (rename_folder(tree, target) != 0) { say("cannot move %s to %s: nothing was changed", tree, target); goto out; }
		step();
	}
	if (answers(target) != 0 || make_current(u.home, u.name, root) != 0) { say("Janus %s is still the current version", current_version); goto out; }
	printf("\nJanus %s is the current version. janus rollback goes back to %s.\n", u.version, current_version);
	printf("A project keeps the version it was made with until janus migrate, run in it, moves it to this one.\n");
	say_path(u.home);
	rc = 0;
out:
	if (part) {
		step();
		remove_tree(part);
	}
	free(part); free(info); free(log); free(archive); free(tree); free(target); free(current_version);
	free(offline); free(current_root);
	free_state(&s);
	free_update(&u);
	return rc;
}

/* Makes an installed folder current, for rollback and use. */
static int switch_to(update_ctx *u, const char *folder)
{
	char *path = str_join(u->home, folder);
	install in = { 0 };
	int rc = 1;
	if (!path || read_install(path, &in) != 0) {
		say("%s isn't there any more: nothing was changed", path ? path : folder);
	} else if (answers(path) == 0 && make_current(u->home, folder, u->root) == 0) {
		printf("Janus %s is the current version.\n", in.version);
		say_path(u->home);
		rc = 0;
	}
	free(in.version);
	free(path);
	return rc;
}

int cmd_rollback(const char *root, int argc, char **argv)
{
	update_ctx u;
	current_state s = { NULL, NULL };
	int rc = 1;
	if (argc > 2) { say("rollback takes no %s: janus use <version> goes to any installed version", argv[2]); return 2; }
	if (start(root, &u) == 0 && take_lock(u.home) == 0) {
		read_state(u.home, &s);
		if (!s.previous) say("no version before this one to go back to (janus versions lists the installed ones)");
		else rc = switch_to(&u, s.previous);
	}
	free_state(&s);
	free_update(&u);
	return rc;
}

int cmd_use(const char *root, int argc, char **argv)
{
	update_ctx u;
	release_version v;
	int rc = 1;
	if (argc != 3 || version_parse(argv[2], &v) != 0) { say("use takes a version, x.y.z"); return 2; }
	if (start(root, &u) == 0 && take_lock(u.home) == 0) {
		char *folder = installed_folder(u.home, u.here.platform, argv[2]);
		if (folder) rc = switch_to(&u, folder);
		else say("Janus %s isn't installed: janus update --version %s", argv[2], argv[2]);
		free(folder);
	}
	free_update(&u);
	return rc;
}

int cmd_versions(const char *root, int argc, char **argv)
{
	update_ctx u;
	current_state s = { NULL, NULL };
	install_list l;
	int rc = 1;
	if (argc > 2) { say("versions takes no %s", argv[2]); return 2; }
	memset(&l, 0, sizeof(l));
	if (start(root, &u) == 0) {
		read_state(u.home, &s);
		if (list_installs(u.home, u.here.platform, &l) == 0) {
			const char *current = s.current ? s.current : u.folder;
			for (size_t i = 0; i < l.count; i++) {
				int is_current = strcmp(l.item[i].folder, current) == 0;
				int is_previous = !is_current && s.previous && strcmp(l.item[i].folder, s.previous) == 0;
				printf("%s %-8s %s/%s%s\n", is_current ? "*" : " ", l.item[i].version, u.home, l.item[i].folder,
					is_current ? "  (current)" : is_previous ? "  (janus rollback)" : "");
			}
			rc = 0;
		} else {
			say("cannot read %s", *u.home ? u.home : "/");
		}
	}
	free_installs(&l);
	free_state(&s);
	free_update(&u);
	return rc;
}
