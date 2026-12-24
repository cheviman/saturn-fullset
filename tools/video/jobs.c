/**
 *    Name:         jobs.c
 *    Description:  satvideo's threads (#987): see jobs.h. Windows' threads there, POSIX's on Linux and macOS (C11's
 *                  threads.h isn't on macOS).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _WIN32
// sysconf's _SC_NPROCESSORS_ONLN, which -std=c11 alone hides.
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#endif

#include "jobs.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef HANDLE Thread;
typedef CRITICAL_SECTION Mutex;
typedef CONDITION_VARIABLE Condition;

#define mutex_init(m)		InitializeCriticalSection(m)
#define mutex_lock(m)		EnterCriticalSection(m)
#define mutex_unlock(m)		LeaveCriticalSection(m)
#define condition_init(c)	InitializeConditionVariable(c)
#define condition_wait(c, m)	SleepConditionVariableCS(c, m, INFINITE)
#define condition_wake_all(c)	WakeAllConditionVariable(c)
#else
#include <pthread.h>
#include <unistd.h>

typedef pthread_t Thread;
typedef pthread_mutex_t Mutex;
typedef pthread_cond_t Condition;

#define mutex_init(m)		pthread_mutex_init(m, 0)
#define mutex_lock(m)		pthread_mutex_lock(m)
#define mutex_unlock(m)		pthread_mutex_unlock(m)
#define condition_init(c)	pthread_cond_init(c, 0)
#define condition_wait(c, m)	pthread_cond_wait(c, m)
#define condition_wake_all(c)	pthread_cond_broadcast(c)
#endif

static struct {
	Thread threads[JOBS_MAX];
	unsigned started;		// besides the caller's
	Mutex lock;			// of what follows
	Condition work_there, part_done;
	int ending;
	unsigned long count, grain, next;	// the loop's items, and the first nobody has taken
	unsigned long left;		// items not done yet
	JobsPart part;
	void *work;
} jobs;

// Takes parts of the loop there is until none is left. The lock is held on entry and on return, not while a part runs.
static void
parts_take(void)
{
	while (jobs.next < jobs.count) {
		const unsigned long first = jobs.next;
		const unsigned long end = (jobs.count - first > jobs.grain) ? first + jobs.grain : jobs.count;
		const JobsPart part = jobs.part;
		void * const work = jobs.work;

		jobs.next = end;
		mutex_unlock(&jobs.lock);
		part(work, first, end);
		mutex_lock(&jobs.lock);
		jobs.left -= end - first;
		if (jobs.left == 0) {
			condition_wake_all(&jobs.part_done);
		}
	}
}

#ifdef _WIN32
static DWORD WINAPI
#else
static void *
#endif
thread_main(void *unused)
{
	(void)unused;
	mutex_lock(&jobs.lock);
	while (!jobs.ending) {
		parts_take();
		if (!jobs.ending) {
			condition_wait(&jobs.work_there, &jobs.lock);
		}
	}
	mutex_unlock(&jobs.lock);
	return 0;
}

unsigned
jobs_cores(void)
{
#ifdef _WIN32
	SYSTEM_INFO info;

	GetSystemInfo(&info);

	const long cores = (long)info.dwNumberOfProcessors;
#else
	const long cores = sysconf(_SC_NPROCESSORS_ONLN);
#endif
	return (cores < 1) ? 1 : (cores > JOBS_MAX) ? JOBS_MAX : (unsigned)cores;
}

void
jobs_start(unsigned threads)
{
	mutex_init(&jobs.lock);
	condition_init(&jobs.work_there);
	condition_init(&jobs.part_done);
	while (jobs.started + 1 < threads && jobs.started < JOBS_MAX - 1) {
		Thread * const thread = &jobs.threads[jobs.started];
#ifdef _WIN32
		*thread = CreateThread(0, 0, thread_main, 0, 0, 0);
		if (!*thread) {
#else
		if (pthread_create(thread, 0, thread_main, 0) != 0) {
#endif
			break;
		}
		jobs.started++;
	}
}

unsigned
jobs_count(void)
{
	return jobs.started + 1;
}

void
jobs_run(unsigned long count, unsigned long grain, JobsPart part, void *work)
{
	if (count == 0) {
		return;
	}
	if (jobs.started == 0 || count <= grain) {
		part(work, 0, count);
		return;
	}
	mutex_lock(&jobs.lock);
	jobs.count = count;
	jobs.grain = grain;
	jobs.next = 0;
	jobs.left = count;
	jobs.part = part;
	jobs.work = work;
	condition_wake_all(&jobs.work_there);
	parts_take();
	while (jobs.left != 0) {
		condition_wait(&jobs.part_done, &jobs.lock);
	}
	mutex_unlock(&jobs.lock);
}

void
jobs_stop(void)
{
	mutex_lock(&jobs.lock);
	jobs.ending = 1;
	condition_wake_all(&jobs.work_there);
	mutex_unlock(&jobs.lock);
	while (jobs.started != 0) {
		const Thread thread = jobs.threads[--jobs.started];
#ifdef _WIN32
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
#else
		pthread_join(thread, 0);
#endif
	}
}
