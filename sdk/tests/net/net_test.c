/**
 *    Name:         net_test.c
 *    Description:  The check of libnet on the PC (#47): two machines, each a module with its own libnet and lwIP, a clock of
 *                  the check's own and a line between them that loses, changes, repeats and swaps bytes
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *        net_test <module a> <module b>
 *
 *    A machine runs in a thread of its own, one at a time: it runs until it waits, then the other, and once both have
 *    waited a millisecond has gone by. So a run depends on nothing of the PC's and repeats itself.
 *
 *    THE LINE is a serial one of 112,000 bit/s, 11 bytes a millisecond, with a latency. Its faults come from a generator with
 *    a fixed seed: 20 bytes of each 100,000, which costs one of nine full packets. Each case with a fault also asks that
 *    frames were thrown away: with none, it would have proved nothing.
 *
 *    What is written is also read by the check itself, as RFC 1662 says a frame is, with its CRC taken a bit at a time: two
 *    ends of the same mistake would understand each other.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#endif

#include "end.h"
#include "isp.h"

#define MACHINES	2
#define LINE_SIZE	8192
// sci.c's buffer: what a write() finds full.
#define LINE_PENDING	512
#define BYTES_PER_MS	11
#define STUCK_MS	(5 * 60 * 1000)
// With one case alone, a control's: none of theirs takes this long when it goes well.
#define STUCK_ONE_MS	(30 * 1000)
#define FAILURES_MAX	50

typedef struct faults {
	// Of each 100,000 bytes.
	uint32_t lost;
	uint32_t changed;
	uint32_t repeated;
	uint32_t swapped;
} faults_t;

typedef struct line {
	uint8_t bytes[LINE_SIZE];
	uint32_t arrives[LINE_SIZE];
	uint32_t head;
	uint32_t tail;
	// When the last byte written has left, in 1/BYTES_PER_MS of a millisecond.
	uint32_t free_at;
	uint32_t hit;
	// The frame that is being written, for the check.
	uint32_t frame_size;
	uint16_t frame_crc;
	bool frame_escaped;
	// How much of PPP's password has gone by in clear, and whether all of it has.
	uint32_t clear_size;
	bool clear;
} line_t;

typedef struct machine {
	int number;
	end_run_t run;
	const char *part;
	end_host_t host;
	end_counts_t counts;
	int result;
	bool done;
	bool turn;
	// Something it checked, or lwIP's own checks.
	bool failed;
	uint32_t failures;
#ifdef _WIN32
	HANDLE thread;
	CONDITION_VARIABLE condition;
#else
	pthread_t thread;
	pthread_cond_t condition;
#endif
} machine_t;

static machine_t _machines[MACHINES];
// By the machine that writes.
static line_t _lines[MACHINES];
static faults_t _faults;
static uint32_t _latency_ms;
static bool _looped;
static uint32_t _now_ms;
static uint32_t _random = 1;
static const char *_case;
// With one case alone, the first failure ends it: a control has shown what it had to.
static bool _one;

#ifdef _WIN32
static CRITICAL_SECTION _lock;
static CONDITION_VARIABLE _main;
#define LOCK()			EnterCriticalSection(&_lock)
#define UNLOCK()		LeaveCriticalSection(&_lock)
#define SLEEP(condition)	SleepConditionVariableCS((condition), &_lock, INFINITE)
#define WAKE(condition)		WakeConditionVariable(condition)
#else
static pthread_mutex_t _lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t _main = PTHREAD_COND_INITIALIZER;
#define LOCK()			pthread_mutex_lock(&_lock)
#define UNLOCK()		pthread_mutex_unlock(&_lock)
#define SLEEP(condition)	pthread_cond_wait((condition), &_lock)
#define WAKE(condition)		pthread_cond_signal(condition)
#endif

static void
_failed(void)
{
	(void)fflush(stdout);
	if (_one) {
		_Exit(1);
	}
}

static bool
_happens(uint32_t of_100000)
{
	_random ^= _random << 13;
	_random ^= _random >> 17;
	_random ^= _random << 5;

	return ((_random % 100000) < of_100000);
}

static uint32_t
_host_ms(void *work)
{
	(void)work;

	return _now_ms;
}

static void
_line_put(line_t *line, uint8_t byte)
{
	line->bytes[line->head % LINE_SIZE] = byte;
	line->arrives[line->head % LINE_SIZE] = (line->free_at / BYTES_PER_MS) + _latency_ms;
	line->head++;
}

// RFC 1662, appendix C: x^16 + x^12 + x^5 + 1 with the low bit first, from FFFFH, and F0B8H over a whole frame.
static void
_line_check(line_t *line, uint8_t byte)
{
	if (byte == 0x7E) {
		if ((line->frame_size > 0) && ((line->frame_crc != 0xF0B8) || line->frame_escaped)) {
			printf("FAIL %s: a frame of %u bytes with a wrong CRC\n", _case, (unsigned int)line->frame_size);
			_failed();
		}
		line->frame_size = 0;
		line->frame_crc = 0xFFFF;
		line->frame_escaped = false;
		return;
	}
	if (byte == 0x7D) {
		line->frame_escaped = true;
		return;
	}
	if (line->frame_escaped) {
		line->frame_escaped = false;
		byte ^= 0x20;
	}

	line->clear_size = (byte == (uint8_t)ISP_PASSWORD[line->clear_size]) ? (line->clear_size + 1) :
	    ((byte == (uint8_t)ISP_PASSWORD[0]) ? 1 : 0);
	if (line->clear_size == (sizeof(ISP_PASSWORD) - 1)) {
		line->clear = true;
		line->clear_size = 0;
	}

	line->frame_size++;
	line->frame_crc ^= byte;
	for (int i = 0; i < 8; i++) {
		line->frame_crc = (uint16_t)((line->frame_crc >> 1) ^ (((line->frame_crc & 1) != 0) ? 0x8408 : 0));
	}
}

static uint32_t
_host_write(void *work, const uint8_t *bytes, uint32_t size)
{
	line_t * const line = &_lines[((const machine_t *)work)->number];
	const uint32_t now = _now_ms * BYTES_PER_MS;
	uint32_t taken = 0;

	if (line->free_at < now) {
		line->free_at = now;
	}

	while ((taken < size) && ((line->free_at - now) < LINE_PENDING)) {
		uint8_t byte = bytes[taken++];

		line->free_at++;
		_line_check(line, byte);
		if (_happens(_faults.lost)) {
			line->hit++;
			continue;
		}
		if (_happens(_faults.changed)) {
			line->hit++;
			byte ^= (uint8_t)(1U << (_random & 7));
		}
		_line_put(line, byte);
		if (_happens(_faults.repeated)) {
			line->hit++;
			_line_put(line, byte);
		}
		if (((line->head - line->tail) >= 2) && _happens(_faults.swapped)) {
			uint8_t * const last = &line->bytes[(line->head - 1) % LINE_SIZE];
			uint8_t * const before = &line->bytes[(line->head - 2) % LINE_SIZE];
			const uint8_t kept = *last;

			line->hit++;
			*last = *before;
			*before = kept;
		}
	}

	return taken;
}

static uint32_t
_host_read(void *work, uint8_t *bytes, uint32_t size)
{
	const int number = ((const machine_t *)work)->number;
	line_t * const line = &_lines[_looped ? number : (1 - number)];
	uint32_t count = 0;

	while ((count < size) && (line->tail != line->head) &&
	    ((int32_t)(_now_ms - line->arrives[line->tail % LINE_SIZE]) >= 0)) {
		bytes[count++] = line->bytes[line->tail % LINE_SIZE];
		line->tail++;
	}

	return count;
}

static void
_turn_wait(machine_t *m)
{
	while (!m->turn) {
		SLEEP(&m->condition);
	}
}

static void
_host_wait(void *work)
{
	machine_t * const m = work;

	LOCK();
	m->turn = false;
	WAKE(&_main);
	_turn_wait(m);
	UNLOCK();
}

static void
_host_failed(void *work, const char *text, const char *file, int line)
{
	machine_t * const m = work;

	// lwIP goes on after an assert, and may come to it again for ever.
	if (++m->failures > FAILURES_MAX) {
		printf("FAIL %s: too many\n", _case);
		(void)fflush(stdout);
		_Exit(1);
	}
	m->failed = true;
	printf("FAIL %s: machine %d: %s (%s:%d) at %u ms\n", _case, m->number, text, file, line,
	    (unsigned int)_now_ms);
	_failed();
}

#ifdef _WIN32
static DWORD WINAPI
_thread(void *work)
#else
static void *
_thread(void *work)
#endif
{
	machine_t * const m = work;

	LOCK();
	_turn_wait(m);
	UNLOCK();

	const int result = m->run(&m->host, m->part, &m->counts);

	LOCK();
	m->result = result;
	m->done = true;
	m->turn = false;
	WAKE(&_main);
	UNLOCK();

	return 0;
}

static end_run_t
_module_load(const char *path)
{
#ifdef _WIN32
	const HMODULE module = LoadLibraryA(path);

	return (module == NULL) ? NULL : (end_run_t)(void *)GetProcAddress(module, END_RUN_NAME);
#else
	void * const module = dlopen(path, RTLD_NOW | RTLD_LOCAL);

	return (module == NULL) ? NULL : (end_run_t)dlsym(module, END_RUN_NAME);
#endif
}

static void
_machine_start(machine_t *m, int number, const char *part, uint32_t seed, int end)
{
	m->number = number;
	m->part = part;
	m->done = false;
	m->turn = false;
	m->failed = false;
	m->failures = 0;
	m->result = 1;
	m->host.ms = _host_ms;
	m->host.read = _host_read;
	m->host.write = _host_write;
	m->host.wait = _host_wait;
	m->host.failed = _host_failed;
	m->host.work = m;
	m->host.seed = seed;
	m->host.end = end;
#ifdef _WIN32
	InitializeConditionVariable(&m->condition);
	m->thread = CreateThread(NULL, 0, _thread, m, 0, NULL);
#else
	pthread_cond_init(&m->condition, NULL);
	pthread_create(&m->thread, NULL, _thread, m);
#endif
}

static int
_machine_end(machine_t *m)
{
#ifdef _WIN32
	WaitForSingleObject(m->thread, INFINITE);
	CloseHandle(m->thread);
#else
	pthread_join(m->thread, NULL);
#endif

	return m->failed ? 1 : m->result;
}

typedef struct play {
	const char *name;
	// With no second one the first plays alone.
	const char *parts[MACHINES];
	int ends[MACHINES];
	uint32_t seeds[MACHINES];
	faults_t faults;
	uint32_t latency_ms;
	bool looped;
	// PPP's frames thrown away aren't counted: the faults are.
	bool ppp;
	// The password goes in clear.
	bool clear;
} play_t;

static const play_t _plays[] = {
	// The calls, over 127.0.0.1.
	{.name = "stream", .parts = {"stream"}},
	{.name = "datagram", .parts = {"datagram"}},
	{.name = "errors", .parts = {"errors"}},
	{.name = "waiting", .parts = {"waiting"}},
	{.name = "names", .parts = {"names"}},
	// The link's greeting: who is who, by the numbers drawn or as asked, with the numbers equal at the start too.
	{.name = "greeting", .parts = {"greeting", "greeting"}, .seeds = {1, 2}},
	{.name = "greeting asked", .parts = {"greeting", "greeting"}, .ends = {2, 1}},
	{.name = "greeting half asked", .parts = {"greeting", "greeting"}, .ends = {0, 2}},
	{.name = "greeting same end", .parts = {"never", "never"}, .ends = {1, 1}},
	{.name = "greeting echoed", .parts = {"never"}, .looped = true},
	// Whichever of the two numbers the one that comes back draws, the one that stayed keeps its address: tried with several.
	{.name = "restart", .parts = {"stays", "restarts"}, .seeds = {3, 4}},
	{.name = "restart second", .parts = {"stays", "restarts"}, .seeds = {4, 3}},
	{.name = "restart third", .parts = {"stays", "restarts"}, .seeds = {21, 57}},
	// The echo's two programs over the link.
	{.name = "echo", .parts = {"server", "client 60000"}, .seeds = {5, 6}},
	{.name = "echo latency", .parts = {"client 20000", "server"}, .seeds = {5, 6}, .latency_ms = 90},
	{.name = "echo lost", .parts = {"server", "client 30000"}, .seeds = {7, 8}, .faults = {.lost = 20}},
	{.name = "echo changed", .parts = {"server", "client 30000"}, .seeds = {9, 10}, .faults = {.changed = 20}},
	{.name = "echo repeated", .parts = {"server", "client 30000"}, .seeds = {11, 12}, .faults = {.repeated = 20}},
	{.name = "echo swapped", .parts = {"server", "client 30000"}, .seeds = {13, 14}, .faults = {.swapped = 20}},
	{.name = "echo all", .parts = {"client 30000", "server"}, .seeds = {15, 16}, .latency_ms = 20,
	    .faults = {.lost = 10, .changed = 10, .repeated = 10, .swapped = 10}},
	// PPP with a provider: the password, the address it gives, a name asked of its server, and the echo.
	{.name = "ppp", .parts = {"dials", "provides"}, .seeds = {17, 18}, .latency_ms = 90, .ppp = true},
	{.name = "ppp refused", .parts = {"dials wrong", "refuses"}, .seeds = {19, 20}, .latency_ms = 90, .ppp = true},
	{.name = "ppp all", .parts = {"dials", "provides"}, .seeds = {21, 22}, .latency_ms = 90, .ppp = true,
	    .faults = {.lost = 10, .changed = 10, .repeated = 10, .swapped = 10}},
	// One that asks for the password in clear: it gets it only when the program says so.
	{.name = "ppp pap", .parts = {"dials pap", "provides pap"}, .seeds = {23, 24}, .latency_ms = 90, .ppp = true, .clear = true},
	{.name = "ppp pap refused", .parts = {"dials chap only", "refuses pap"}, .seeds = {25, 26}, .latency_ms = 90, .ppp = true},
	// One that means harm.
	{.name = "ppp flood units", .parts = {"flooded", "floods units"}, .seeds = {27, 28}, .ppp = true},
	{.name = "ppp flood logins", .parts = {"flooded", "floods logins"}, .seeds = {29, 30}, .ppp = true},
	{.name = "ppp flood short", .parts = {"flooded", "floods short logins"}, .seeds = {31, 32}, .ppp = true},
	{.name = "ppp challenges", .parts = {"challenged", "challenges"}, .seeds = {33, 34}, .ppp = true},
	{.name = "ppp challenges unready", .parts = {"challenged unready", "challenges unready"}, .seeds = {35, 36}, .ppp = true}
};

static bool
_play(const play_t *play)
{
	const bool alone = (play->parts[1] == NULL);
	const uint32_t start = _now_ms;
	bool good = true;

	_case = play->name;
	_faults = play->faults;
	_latency_ms = play->latency_ms;
	_looped = play->looped;
	memset(_lines, 0, sizeof(_lines));

	for (int i = 0; i < (alone ? 1 : MACHINES); i++) {
		_machine_start(&_machines[i], i, play->parts[i], play->seeds[i], play->ends[i]);
	}

	LOCK();
	while (!_machines[0].done || (!alone && !_machines[1].done)) {
		for (int i = 0; i < (alone ? 1 : MACHINES); i++) {
			machine_t * const m = &_machines[i];

			if (!m->done) {
				m->turn = true;
				WAKE(&m->condition);
				while (m->turn) {
					SLEEP(&_main);
				}
			}
		}
		_now_ms++;
		if ((_now_ms - start) > (_one ? STUCK_ONE_MS : STUCK_MS)) {
			printf("FAIL %s: still going after %u ms\n", play->name, (unsigned int)(_now_ms - start));
			(void)fflush(stdout);
			_Exit(1);
		}
	}
	UNLOCK();

	for (int i = 0; i < (alone ? 1 : MACHINES); i++) {
		if (_machine_end(&_machines[i]) != 0) {
			printf("FAIL %s: machine %d, %s\n", play->name, i, play->parts[i]);
			good = false;
		}
	}

	if (play->ppp && ((_lines[0].clear || _lines[1].clear) != play->clear)) {
		printf("FAIL %s: the password %s in clear\n", play->name, play->clear ? "didn't go" : "went");
		good = false;
	}

	const uint32_t damaged = _machines[0].counts.damaged + (alone ? 0 : _machines[1].counts.damaged);
	const bool faulty = (play->faults.lost + play->faults.changed + play->faults.repeated + play->faults.swapped) != 0;

	if (faulty && ((play->ppp ? (_lines[0].hit + _lines[1].hit) : damaged) == 0)) {
		printf("FAIL %s: no frame was thrown away\n", play->name);
		good = false;
	}
	if (good) {
		printf("ok   %s: %u ms, %u frames sent, %u faults, %u thrown away\n", play->name,
		    (unsigned int)(_now_ms - start), (unsigned int)(_machines[0].counts.sent + (alone ? 0 : _machines[1].counts.sent)),
		    (unsigned int)(_lines[0].hit + _lines[1].hit), (unsigned int)damaged);
	}
	fflush(stdout);

	return good;
}

int
main(int argc, char **argv)
{
	int failed = 0;

	_one = (argc > 3);
	if (argc < 3) {
		fprintf(stderr, "net_test <module a> <module b> [case]\n");
		return 2;
	}

#ifdef _WIN32
	InitializeCriticalSection(&_lock);
	InitializeConditionVariable(&_main);
#endif

	for (int i = 0; i < MACHINES; i++) {
		_machines[i].run = _module_load(argv[1 + i]);
		if (_machines[i].run == NULL) {
			fprintf(stderr, "net_test: %s can't be loaded\n", argv[1 + i]);
			return 2;
		}
	}

	for (size_t i = 0; i < (sizeof(_plays) / sizeof(_plays[0])); i++) {
		if ((argc < 4) || (strcmp(argv[3], _plays[i].name) == 0)) {
			failed += _play(&_plays[i]) ? 0 : 1;
		}
	}

	if (failed != 0) {
		printf("%d failed\n", failed);
	} else {
		printf("all right\n");
	}

	return (failed == 0) ? 0 : 1;
}
