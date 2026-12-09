/**
 *    Name:         event.c
 *    Description:  SGL's events and work memory (#16): the event list, the free stacks of EventBuf and WorkBuf and
 *                  the functions that use them, from spec/sgl/event.md (#306, #331), handed to libtask's list over
 *                  the caller's memory (#578)
 *    Version:      0.4.1
 *    Created:      29-11-2026
 *    Modified:     02-12-2026 (0.2.0: #331's answers: the counts' sign and low byte, what each call writes, #402)
 *                  05-12-2026 (0.3.0: slCloseEvent's link writes, each the last write before its error is taken, #364)
 *                  08-12-2026 (0.4.0: every list and free-stack operation is libtask's, SGL's structures and
 *                  choices handed to it, #578, #484)
 *                  09-12-2026 (0.4.1: SGL's reads and writes past the stacks' capacity, SGL exceptions over
 *                  libtask's refusals, #578)
 *    Author:       Sebastian Toyos
 *
 *    The lists live in the program's work area (EventBuf, WorkBuf, RemainEvent, RemainWork, MaxEvents and
 *    MaxWorks: workarea.c when the program defines none) and in the five variables below. Nothing starts them but
 *    slInitEvent: slInitSystem leaves them as memory held them (event.md, "What slInitSystem and the frames leave
 *    in the lists"), and nothing runs the list but slExecuteEvent, at whatever point of the frame the program
 *    calls it: neither slSynch nor libsgl's V-blank handlers touch it (event.md, "Who runs the list, and when").
 *
 *    What does the work is libtask's list over the caller's memory (task_list.h, "A LIST OVER THE CALLER'S
 *    MEMORY", #578). What stays here is SGL's: its variables, its EVENT and WORK with the links where SGL has them,
 *    its two stacks with MaxEvents and MaxWorks their capacities, its options, which of libtask's calls each function
 *    is, and SGL's exceptions. event.md's rules map onto task_list.h's:
 *    - no function checks what it is given (event.md): libtask's list over the caller's memory checks nothing but
 *      its stacks' capacity;
 *    - the stacks within their capacity (event.md, EventCount and WorkCount, #331): a take refuses a count of 0 and
 *      reads the count less one, a give writes at the count: task_list.h's THE FREE STACK;
 *    - the run goes on from the running event's next as it is when its function returns, EventNow keeps the last
 *      event that ran, an empty run writes nothing: task_list.h's THE RUN, with EventNow the running place;
 *    - an event's function takes nothing and reads EventNow: TASK_LIST_FUNC_NO_ARGUMENT;
 *    - slCloseEvent's link writes, each the last write before an address error is taken (#364, s9):
 *      TASK_LIST_LINK_WRITES_ALONE.
 *    SGL checks no capacity: with a count past MaxEvents or MaxWorks it reads and writes past RemainEvent and
 *    RemainWork, where libtask's stacks refuse. That is SGL's error (a count read past its capacity), kept by the five
 *    SGL exceptions below over libtask's refusals, each SGL_EXCEPTION, with its cases in event_open.txt (libsgl's
 *    README lists them by part).
 *    The description is a constant and libtask's functions are inline, so each call folds SGL's offsets and
 *    options in.
 *    //? A work area with MaxEvents above 256, and a take with a count above 7FFF other than FFFF, weren't run
 *    (event.md). With MaxEvents above 256 an event given back at a count from 256 to MaxEvents - 1 goes at that
 *    count here, libtask's give, where event.md's rule puts it at the low byte.
 */

#include <stddef.h>
#include <stdint.h>

#include "../libtask/task_list.h"

#include "include/sl_def.h"

/* An SGL exception's condition (CLAUDE.md, "OUR LIBRARIES REPLACE SEGA'S"): where libtask refuses and SGL goes on.
 * sgl_events_open_control makes every one false, and event_open.txt's cases of them must differ. */
#define SGL_EXCEPTION(condition)	(condition)

/* The low byte of EventCount SGL gives an event back at past MaxEvents (event.md, EventCount, #331). */
#define SGL_EVENT_GIVE_LOW_BYTE		0x00FF

/* The event list's own variables (event.md, #306). SGL's sit at 0x060FFC00 to 0x060FFC0F (interface.json's
 * library_address); libsgl's start puts the master's thread-local block there (start.sx, preload.c), so they are
 * libsgl's own objects, as SynchConst is (system.c). A program reaches them by name: no header declares them,
 * interface.json gives their type. */
EVENT *EventTop;
EVENT *EventLast;
EVENT *EventNow;
uint16_t EventCount;
uint16_t WorkCount;

/* SGL's events as libtask's list: EVENT's work, next, before and exad, WORK's next; EventTop, EventLast and EventNow
 * its heads and running place; RemainEvent and RemainWork its stacks, with EventCount and WorkCount their counts and
 * MaxEvents and MaxWorks their capacities. */
static const task_list_memory_t _sgl_events = {
	.entries = EventBuf,
	.entry_size = sizeof(EVENT),
	.blocks = WorkBuf,
	.block_size = sizeof(WORK),
	.entry_stack = { (void **)RemainEvent, &EventCount, &MaxEvents },
	.block_stack = { (void **)RemainWork, &WorkCount, &MaxWorks },
	.first = (void **)&EventTop,
	.last = (void **)&EventLast,
	.running = (void **)&EventNow,
	.layout = {
		.next_at = offsetof(EVENT, next),
		.prev_at = offsetof(EVENT, before),
		.func_at = offsetof(EVENT, exad),
		.blocks_at = offsetof(EVENT, work),
		.block_next_at = offsetof(WORK, next)
	},
	.options = TASK_LIST_FUNC_NO_ARGUMENT | TASK_LIST_LINK_WRITES_ALONE
};

/* SGL exception, an event taken past MaxEvents (slSetEvent, slSetEventNext, slGetEvent): where libtask's take
 * refuses a count above the capacity, SGL takes RemainEvent[EventCount - 1] read as a signed 16-bit index, and
 * leaves EventCount - 1 (event.md, EventCount: with FFFF, RemainEvent[-2] and FFFE). event_open.txt: 3 parts. */
static inline EVENT * __always_inline
_sgl_event_take_past(void)
{
	const uint16_t count = (uint16_t)(EventCount - 1);

	EventCount = count;

	return RemainEvent[(int16_t)count];
}

/* An event back to RemainEvent (slReturnEvent, slCloseEvent).
 * SGL exception, an event given back past MaxEvents: where libtask's give refuses a full stack, SGL writes
 * RemainEvent[EventCount & FF] and adds one to EventCount, in 16 bits (event.md, EventCount, #331).
 * event_open.txt: 3 parts and 22 push lines. */
static inline void __always_inline
_sgl_event_give(EVENT *event)
{
	if (SGL_EXCEPTION(!task_list_memory_entry_give(&_sgl_events, event))) {
		const uint16_t count = EventCount;

		RemainEvent[count & SGL_EVENT_GIVE_LOW_BYTE] = event;
		EventCount = (uint16_t)(count + 1);
	}
}

void
slInitEvent(void)
{
	/* event.md, slInitEvent (s1): both lists empty, both stacks full with entry i at place i. EventNow is not
	 * written, nor any byte of EventBuf or WorkBuf (#331). */
	task_list_memory_start(&_sgl_events, MaxEvents, MaxWorks);
}

EVENT *
slGetEvent(void)
{
	/* event.md, slGetEvent (s6, s7): taken and returned unlinked; nothing is written in the entry. */
	EVENT *event = task_list_memory_entry_take(&_sgl_events);

	if (SGL_EXCEPTION((event == NULL) && (EventCount != 0))) {
		event = _sgl_event_take_past();
	}

	return event;
}

void
slReturnEvent(EVENT *event)
{
	/* event.md, slReturnEvent (s6, #331): written at the count's place and nothing else, its works not given
	 * back; an entry still in the list stays linked, and one given back twice is written past MaxEvents. */
	_sgl_event_give(event);
}

EVENT *
slSetEvent(void (*func)(void))
{
	/* event.md, slSetEvent (s2, s7): appended at the end of the list with work NULL; user is left as it is. */
	EVENT *event = task_list_memory_add(&_sgl_events, func);

	if (SGL_EXCEPTION((event == NULL) && (EventCount != 0))) {
		event = _sgl_event_take_past();
		task_list_memory_link(&_sgl_events, event, func);
	}

	return event;
}

EVENT *
slSetEventNext(EVENT *after, void (*func)(void))
{
	/* event.md, slSetEventNext (s3, s15, #331): linked right after the given event through that event's own next,
	 * whether it is in the list or not; after the last (a next of NULL) it becomes EventLast. Its four fields are
	 * written as slSetEvent writes them, work NULL included, and its user bytes are left. With no entry free it
	 * returns NULL and changes nothing. */
	EVENT *event = task_list_memory_add_after(&_sgl_events, after, func);

	if (SGL_EXCEPTION((event == NULL) && (EventCount != 0))) {
		event = _sgl_event_take_past();
		task_list_memory_link_after(&_sgl_events, after, event, func);
	}

	return event;
}

void
slCloseEvent(EVENT *event)
{
	/* event.md, slCloseEvent (s4, s9, s10): unlinked through its own links, unchecked, the event before's link
	 * first; an entry never linked (its links the probe's A5 pattern) made the master take its address error on
	 * that write, and nothing after it was written (s9, #364). The closed entry's own links and user bytes are not
	 * cleared (s13, s4). The entry goes back first, then its works in the chain's order (#331: with
	 * RemainWork[WorkCount] the same longword as RemainEvent[EventCount], it held the first work after the call). */
	task_list_memory_unlink(&_sgl_events, event);
	_sgl_event_give(event);

	WORK *rest = task_list_memory_block_chain_give(&_sgl_events, event->work);

	/* SGL exception, works given back past MaxWorks: where libtask's give refuses a full stack and its chain give
	 * stops, SGL gives the rest of the chain at RemainWork[WorkCount] read with no sign, adding one to WorkCount in
	 * 16 bits, each next read after its work is written (event.md, WorkCount). event_open.txt: 2 parts and 8 push
	 * lines. */
	while (SGL_EXCEPTION(rest != NULL)) {
		const uint16_t count = WorkCount;

		RemainWork[count] = rest;
		WorkCount = (uint16_t)(count + 1);
		rest = rest->next;
	}
}

void
slExecuteEvent(void)
{
	/* event.md, slExecuteEvent (s2, s12 to s16): from EventTop along next, EventNow the running event, and the
	 * walk goes on from that event's next as it is when its function returns: an event set or inserted after it
	 * runs in the same run, one closed after it does not. EventNow keeps the last event that ran. With an empty
	 * list nothing is called and EventNow is not written (#331). */
	task_list_memory_run(&_sgl_events);
}

WORK *
slGetWork(void)
{
	/* event.md, slGetWork (s5, s8, #331): RemainWork[WorkCount - 1], or NULL with WorkCount left at 0. The work's
	 * next is set to NULL and nothing else is written; RemainWork isn't. */
	WORK *work = task_list_memory_block_take(&_sgl_events);

	/* SGL exception, a work taken past MaxWorks: where libtask's take refuses a count above the capacity, SGL takes
	 * RemainWork[WorkCount - 1] read as a signed 16-bit index, leaves WorkCount - 1 and sets the work's next to NULL
	 * (event.md, WorkCount: with FFFF, RemainWork[-2] and FFFE). event_open.txt: 1 part. */
	if (SGL_EXCEPTION((work == NULL) && (WorkCount != 0))) {
		const uint16_t count = (uint16_t)(WorkCount - 1);

		WorkCount = count;
		work = RemainWork[(int16_t)count];
		work->next = NULL;
	}

	return work;
}

void
slReturnWork(WORK *work)
{
	/* event.md, slReturnWork (s5, s11, #331): written at the count's place and nothing else. */
	if (SGL_EXCEPTION(!task_list_memory_block_give(&_sgl_events, work))) {
		/* SGL exception, a work given back past MaxWorks: where libtask's give refuses a full stack, SGL writes
		 * RemainWork[WorkCount] read as a signed 16-bit index, past the program's RemainWork, and adds one to
		 * WorkCount in 16 bits (event.md, WorkCount: a work given back twice, and RemainWork[-1] with FFFF).
		 * event_open.txt: 2 parts and 8 push lines. */
		const uint16_t count = WorkCount;

		RemainWork[(int16_t)count] = work;
		WorkCount = (uint16_t)(count + 1);
	}
}
