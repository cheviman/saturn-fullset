/**
 *    Name:         event.c
 *    Description:  SGL's events and work memory (#16): the event list, the free stacks of EventBuf and WorkBuf and
 *                  the functions that use them, from spec/sgl/event.md (#306)
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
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

/* //? EventCount and WorkCount are read as uint16_t; whether SGL treats them as signed is not measured (#331; event.md:
 * they never went below 0, and went past MaxEvents and MaxWorks only by an entry given back twice, s10, s11). */

void
slInitEvent(void)
{
	/* event.md, slInitEvent (s1): both lists empty, both stacks full with entry i at place i. EventNow is not
	 * written. //? Whether SGL writes the entries of EventBuf and WorkBuf themselves is not measured (#331): they
	 * are left as they are (#306's probe read only their first 16 bytes, before the call). */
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
 * (event.md, slSetEvent and slGetEvent: s7). Taking only moves EventCount: RemainEvent is not written. */
static EVENT *
_sgl_take_event(void)
{
	if (EventCount == 0) {
		return NULL;
	}

	EventCount--;

	return RemainEvent[EventCount];
}

/* An entry given back: written at RemainEvent[EventCount], EventCount plus one, unchecked (event.md,
 * slCloseEvent: s4, s10). */
static void
_sgl_give_event(EVENT *event)
{
	RemainEvent[EventCount] = event;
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
	/* event.md, slReturnEvent (s6): the list is not touched. //? Whether SGL writes the entry at
	 * RemainEvent[EventCount] (#331) is not told apart from leaving it (s6's place already held it), nor what it does
	 * with an entry still in the list or given back twice: written there, as slCloseEvent's push does. */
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
	/* event.md, slSetEventNext (s3, s15): linked right after the given event; after the last it becomes the
	 * last. //? With no entry free, and with an event that is not in the list, not measured (#331): NULL as slSetEvent
	 * gives, and the links are followed as they are. Its work is NULL as slSetEvent's: //? not measured either
	 * (#331; s3 printed the links and the run's order). */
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
	 * address error on a longword write four bytes past that pointer, where that event's next would be (s9). The
	 * closed entry's own links and user bytes are not cleared (s13, s4). */
	EVENT * const before = event->before;
	EVENT * const next = event->next;

	if (before == NULL) {
		EventTop = next;
	} else {
		before->next = next;
	}

	if (next == NULL) {
		EventLast = before;
	} else {
		next->before = before;
	}

	/* Its works go back first in the chain's order, each at RemainWork[WorkCount] (s5). //? The order of the
	 * two pushes, works or entry first, is not seen (#331): they are different stacks. */
	for (WORK *work = event->work; work != NULL; work = work->next) {
		slReturnWork(work);
	}

	_sgl_give_event(event);
}

void
slExecuteEvent(void)
{
	/* event.md, slExecuteEvent (s2, s12 to s16): from EventTop along next, EventNow the running event, and the
	 * walk goes on from that event's next as it is when its function returns: an event set or inserted after it
	 * runs in the same run, one closed after it does not. EventNow keeps the last event that ran. //? An empty
	 * list was not run in #306 (#331): nothing is called and EventNow is not written. */
	for (EVENT *event = EventTop; event != NULL; event = event->next) {
		EventNow = event;
		event->exad();
	}
}

WORK *
slGetWork(void)
{
	/* event.md, slGetWork (s5, s8): RemainWork[WorkCount - 1], or NULL with WorkCount left at 0. //? Whether SGL
	 * writes the work's next is not measured (#331): nothing is written in it. */
	if (WorkCount == 0) {
		return NULL;
	}

	WorkCount--;

	return RemainWork[WorkCount];
}

void
slReturnWork(WORK *work)
{
	/* event.md, slReturnWork (s5, s11): unchecked, so a work given back twice goes past MaxWorks and is written
	 * past the program's RemainWork. //? What that write overwrites is the program's link's (#331). */
	RemainWork[WorkCount] = work;
	WorkCount++;
}
