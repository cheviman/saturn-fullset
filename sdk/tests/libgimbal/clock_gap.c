/**
 *    Name:         clock_gap.c
 *    Description:  The two calls picolibc's clocks make and Janus doesn't give (#95): each says it has no
 *                  clock, so libGimbal's tests link and run without one
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
 *
 *    picolibc's time() calls gettimeofday and its timespec_get() calls clock_gettime (time.c and
 *    timespec_get.c in picolibc 1.8.12), and Janus defines neither, so every program that asks the time fails
 *    to link. libGimbal asks it for its timers and its date and time (GblTimer, GblDateTime, the test scenario's
 *    milliseconds).
 */

#include <errno.h>
#include <sys/time.h>
#include <time.h>

//? A workaround, not the clock: Janus has no clock for the C library (the issue proposed in #95's report). The
//  console has two sources for one, the SMPC's RTC for the date and time (smpc/rtc.h, a second at a time) and
//  the SH-2's free-running timer for the time between two calls; which one each call reads is that issue's to
//  decide. Until then both calls fail as POSIX says a missing clock fails (ENOSYS), and time() and timespec_get()
//  pass the failure on: time() gives (time_t)-1 and timespec_get() 0.
// __used, as libjanus's stdio.c says of stdout: only picolibc's libc.a asks for these, and it is linked after LTO
// has dropped what no LTO object named (both were "undefined reference" without it, 05-12-2026).
__attribute__((used)) int
gettimeofday(struct timeval *tv, void *tz)
{
	(void)tv;
	(void)tz;
	errno = ENOSYS;
	return -1;
}

__attribute__((used)) int
clock_gettime(clockid_t clock_id, struct timespec *tp)
{
	(void)clock_id;
	(void)tp;
	errno = ENOSYS;
	return -1;
}
