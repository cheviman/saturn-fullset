/**
 *    Name:         event.c
 *    Description:  SGL's events and work memory (#16): the event list, the free stacks of EventBuf and WorkBuf and
 *                  the functions that use them, from spec/sgl/event.md (#306, #331)
 *    Version:      0.3.1
 *    Created:      29-11-2026
 *    Modified:     02-12-2026 (0.2.0: #331's answers: the counts' sign and low byte, what each call writes, #402)
 *                  05-12-2026 (0.3.0: slCloseEvent's link writes, each the last write before its error is taken, #364)
 *                  08-12-2026 (0.3.1: the guard's comment, after the console's answer, #364)
 *    Author:       Sebastian Toyos
 *
 *    The lists live in the program's work area (EventBuf, WorkBuf, RemainEvent, RemainWork, MaxEvents and
 *    MaxWorks: workarea.c when the program defines none) and in the five variables below. Nothing starts them but
 *    slInitEvent: slInitSystem leaves them as memory held them (event.md, "What slInitSystem and the frames leave
 *    in the lists"), and nothing runs the list but slExecuteEvent, at whatever point of the frame the program
 *    calls it: neither slSynch nor libsgl's V-blank handlers touch it (event.md, "Who runs the list, and when").
 *
 *    No function checks what it is given, as event.md measured SGL not to: an entry closed or given back twice is
 *    pushed again, an entry never linked is unlinked through whatever its links hold.
 *
 *    The counts are stored as uint16_t (interface.json) and each stack reads its own way (event.md, EventCount and
 *    WorkCount, #331): a take refuses only a count of exactly 0 and reads the count less one as a signed 16-bit
 *    index; an event given back goes at RemainEvent[EventCount & 255]; a work given back by slReturnWork at the
 *    signed RemainWork[WorkCount], and by slCloseEvent at the unsigned one. Every count goes up or down in 16 bits.
 *    //? A work area with MaxEvents above 256, and a take with a count above 7FFF other than FFFF, weren't run
 *    (event.md): they follow the same rules here.
 */

#include <stddef.h>
#include <stdint.h>

#include "include/sl_def.h"

/* The event list's own variables (event.md, #306). SGL's sit at 0x060FFC00 to 0x060FFC0F (interface.json's
 * library_address); libsgl's start puts the master's thread-local block there (start.sx, preload.c), so they are
 * libsgl's own objects, as SynchConst is (system.c). A program reaches them by name: no header declares them,
 * interface.json gives their type. */
EVENT *EventTop;
EVENT *EventLast;
EVENT *EventNow;
uint16_t EventCount;
uint16_t WorkCount;

/* An event given back uses only EventCount's low byte, with no sign (event.md, EventCount: 13F gives entry 3F). */
#define SGL_EVENT_GIVE_MASK	0x00FF

/* What follows a link write that takes an address error (#364). The SH-2 takes a CPU address error late: the
 * console completes one more instruction after a MOV's write, two after a word write at an odd address in the first
 * half of its fetch longword, one more when the write is in a delay slot (#162, #233; docs/decisions.md), and the
 * native does the same. s9's first link write errs (event.md, slCloseEvent), and with SGL nothing written after it
 * reached memory: with libsgl's plain C the compiler put that write in a branch's delay slot and the second link
 * write right after it, and both went out (#16's verdict, 29-11-2026). So each link write is its own asm statement,
 * which GCC never puts in a delay slot and can't move other memory accesses across (the "memory" clobber), followed
 * by SGL_LINK_GUARD instructions that write nothing. The console's answer (#364, sdk/tests/sh2_write_error 0.1.0,
 * 08-12-2026): a second write right after the one that errs goes out, in work RAM and in sound RAM, in a slot's
 * branch target too, so the guard is needed; a longword write lets one instruction complete, in a slot too, and one
 * more when a second write errs right after it. s9's own address is in the 101 partition, which reaches no memory on
 * the console; sgl_events.py checks the guard with s9_sound. //? 4 is more than any count measured (two). */
#define SGL_LINK_GUARD		4
#define SGL_STR(x)		#x
#define SGL_XSTR(x)		SGL_STR(x)

static inline void __attribute__((always_inline))
_sgl_link_write(EVENT **link, EVENT *value)
{
	__asm__ volatile (
		"mov.l	%1,@%0\n"
		"\t.rept	" SGL_XSTR(SGL_LINK_GUARD) "\n"
		"\tnop\n"
		"\t.endr"
		: : "r" (link), "r" (value) : "memory");
}

void
slInitEvent(void)
{
	/* event.md, slInitEvent (s1): both lists empty, both stacks full with entry i at place i. EventNow is not
	 * written, nor any byte of EventBuf or WorkBuf (#331). */
	EventTop = NULL;
	EventLast = NULL;

	for (uint32_t i = 0; i < MaxEvents; i++) {
		RemainEvent[i] = &EventBuf[i];
	}
	for (uint32_t i = 0; i < MaxWorks; i++) {
		RemainWork[i] = &WorkBuf[i];
	}

	EventCount = MaxEvents;
	WorkCount = MaxWorks;
}

/* The next free entry, RemainEvent[EventCount - 1], or NULL with EventCount left at 0 when none is free
 * (event.md, slSetEvent and slGetEvent: s7). Only a count of exactly 0 refuses, and the index is signed: with
 * FFFF it reads RemainEvent[-2] and leaves FFFE (#331). Taking only moves EventCount: RemainEvent is not written. */
static EVENT *
_sgl_take_event(void)
{
	if (EventCount == 0) {
		return NULL;
	}

	EventCount--;

	return RemainEvent[(int16_t)EventCount];
}

/* An entry given back: written at RemainEvent[EventCount & 255], then the whole count plus one, unchecked
 * (event.md, slCloseEvent and slReturnEvent: s4, s10, #331). With 256 or more free it goes on top of another one. */
static void
_sgl_give_event(EVENT *event)
{
	RemainEvent[EventCount & SGL_EVENT_GIVE_MASK] = event;
	EventCount++;
}

EVENT *
slGetEvent(void)
{
	/* event.md, slGetEvent (s6, s7): taken and returned unlinked; nothing is written in the entry. */
	return _sgl_take_event();
}

void
slReturnEvent(EVENT *event)
{
	/* event.md, slReturnEvent (s6, #331): written at the low byte's place and nothing else, its works not given
	 * back; an entry still in the list stays linked, and one given back twice is written past MaxEvents. */
	_sgl_give_event(event);
}

EVENT *
slSetEvent(void (*func)(void))
{
	/* event.md, slSetEvent (s2, s7): appended at the end of the list with work NULL; user is left as it is. */
	EVENT * const event = _sgl_take_event();

	if (event == NULL) {
		return NULL;
	}

	event->work = NULL;
	event->next = NULL;
	event->before = EventLast;
	event->exad = func;

	if (EventLast == NULL) {
		EventTop = event;
	} else {
		EventLast->next = event;
	}
	EventLast = event;

	return event;
}

EVENT *
slSetEventNext(EVENT *after, void (*func)(void))
{
	/* event.md, slSetEventNext (s3, s15, #331): linked right after the given event through that event's own next,
	 * whether it is in the list or not; after the last (a next of NULL) it becomes EventLast. Its four fields are
	 * written as slSetEvent writes them, work NULL included, and its user bytes are left. With no entry free it
	 * returns NULL and changes nothing. */
	EVENT * const event = _sgl_take_event();

	if (event == NULL) {
		return NULL;
	}

	event->work = NULL;
	event->exad = func;
	event->before = after;
	event->next = after->next;

	if (after->next == NULL) {
		EventLast = event;
	} else {
		after->next->before = event;
	}
	after->next = event;

	return event;
}

void
slCloseEvent(EVENT *event)
{
	/* event.md, slCloseEvent (s4, s9, s10): unlinked through its own links, unchecked. The link of the event
	 * before is written first: an entry never linked (its links the probe's A5 pattern) made the master take its
	 * address error on a longword write four bytes past that pointer, where that event's next would be (s9), and
	 * nothing after it was written: the link writes go through _sgl_link_write (#364). The closed entry's own links
	 * and user bytes are not cleared (s13, s4). */
	EVENT * const before = event->before;
	EVENT * const next = event->next;

	if (before == NULL) {
		EventTop = next;
	} else {
		_sgl_link_write(&before->next, next);
	}

	if (next == NULL) {
		EventLast = before;
	} else {
		_sgl_link_write(&next->before, before);
	}

	/* The entry goes back first, then its works in the chain's order (#331: with RemainWork[WorkCount] the same
	 * longword as RemainEvent[EventCount], it held the first work after the call). A work goes at the unsigned
	 * RemainWork[WorkCount], not slReturnWork's signed place: with FFFF, RemainWork[65535] (event.md, WorkCount). */
	_sgl_give_event(event);

	for (WORK *work = event->work; work != NULL; work = work->next) {
		RemainWork[WorkCount] = work;
		WorkCount++;
	}
}

void
slExecuteEvent(void)
{
	/* event.md, slExecuteEvent (s2, s12 to s16): from EventTop along next, EventNow the running event, and the
	 * walk goes on from that event's next as it is when its function returns: an event set or inserted after it
	 * runs in the same run, one closed after it does not. EventNow keeps the last event that ran. With an empty
	 * list nothing is called and EventNow is not written (#331). */
	for (EVENT *event = EventTop; event != NULL; event = event->next) {
		EventNow = event;
		event->exad();
	}
}

WORK *
slGetWork(void)
{
	/* event.md, slGetWork (s5, s8, #331): RemainWork[WorkCount - 1], or NULL with WorkCount left at 0. Only 0
	 * refuses and the index is signed: with FFFF it reads RemainWork[-2] and leaves FFFE. The work's next is set to
	 * NULL and nothing else is written; RemainWork isn't. */
	if (WorkCount == 0) {
		return NULL;
	}

	WorkCount--;

	WORK * const work = RemainWork[(int16_t)WorkCount];

	work->next = NULL;

	return work;
}

void
slReturnWork(WORK *work)
{
	/* event.md, slReturnWork (s5, s11, #331): unchecked, so a work given back twice goes past MaxWorks and is
	 * written past the program's RemainWork, over whatever its link puts there. The index has a sign: with FFFF
	 * it is RemainWork[-1]. */
	RemainWork[(int16_t)WorkCount] = work;
	WorkCount++;
}
