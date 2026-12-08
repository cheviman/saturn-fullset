/**
 *    Name:         event.c
 *    Description:  SGL's events and work memory (#16): the event list, the free stacks of EventBuf and WorkBuf and
 *                  the functions that use them, from spec/sgl/event.md (#306, #331), handed to libtask's list over
 *                  the caller's memory (#578)
 *    Version:      0.4.0
 *    Created:      29-11-2026
 *    Modified:     02-12-2026 (0.2.0: #331's answers: the counts' sign and low byte, what each call writes, #402)
 *                  05-12-2026 (0.3.0: slCloseEvent's link writes, each the last write before its error is taken, #364)
 *                  08-12-2026 (0.4.0: every list and free-stack operation is libtask's, SGL's structures and
 *                  choices handed to it, #578, #484)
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
 *    its two stacks with the way each reads its count, its options, and which of libtask's calls each function is.
 *    event.md's rules map onto task_list.h's:
 *    - no function checks what it is given (event.md): libtask's list over the caller's memory checks nothing;
 *    - the stacks (event.md, EventCount and WorkCount, #331): a take refuses only a count of exactly 0 and reads the
 *      count less one as a signed 16-bit index; an event given back goes at RemainEvent[EventCount & 255]; a work
 *      given back by slReturnWork at the signed RemainWork[WorkCount], and by slCloseEvent at the unsigned one.
 *      Each is a task_stack_t whose index rules are those (TASK_STACK_INDEX_*), and RemainWork has two descriptors,
 *      the list's for slCloseEvent and _sgl_work_return for slReturnWork. Every count goes up or down in 16 bits;
 *    - the run goes on from the running event's next as it is when its function returns, EventNow keeps the last
 *      event that ran, an empty run writes nothing: task_list.h's THE RUN, with EventNow the running place;
 *    - an event's function takes nothing and reads EventNow: TASK_LIST_FUNC_NO_ARGUMENT;
 *    - slCloseEvent's link writes, each the last write before an address error is taken (#364, s9):
 *      TASK_LIST_LINK_WRITES_ALONE.
 *    The description is a constant and libtask's functions are inline, so each call folds SGL's offsets and
 *    options in.
 *    //? A work area with MaxEvents above 256, and a take with a count above 7FFF other than FFFF, weren't run
 *    (event.md): they follow the same rules here.
 */

#include <stddef.h>
#include <stdint.h>

#include "../libtask/task_list.h"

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

/* SGL's events as libtask's list: EVENT's work, next, before and exad, WORK's next; EventTop, EventLast and EventNow
 * its heads and running place; RemainEvent and RemainWork its stacks, read as event.md says (the head of this
 * file). */
static const task_list_memory_t _sgl_events = {
	.entries = EventBuf,
	.entry_size = sizeof(EVENT),
	.blocks = WorkBuf,
	.block_size = sizeof(WORK),
	.entry_stack = {
		(void **)RemainEvent, &EventCount, TASK_STACK_INDEX_SIGNED_16, TASK_STACK_INDEX_LOW_8
	},
	.block_stack = {
		(void **)RemainWork, &WorkCount, TASK_STACK_INDEX_SIGNED_16, TASK_STACK_INDEX_UNSIGNED_16
	},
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

/* slReturnWork's own reading of RemainWork: a give at the signed count (event.md, WorkCount). */
static const task_stack_t _sgl_work_return = {
	(void **)RemainWork, &WorkCount, TASK_STACK_INDEX_SIGNED_16, TASK_STACK_INDEX_SIGNED_16
};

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
	return task_list_memory_entry_take(&_sgl_events);
}

void
slReturnEvent(EVENT *event)
{
	/* event.md, slReturnEvent (s6, #331): written at the low byte's place and nothing else, its works not given
	 * back; an entry still in the list stays linked, and one given back twice is written past MaxEvents. */
	task_list_memory_entry_give(&_sgl_events, event);
}

EVENT *
slSetEvent(void (*func)(void))
{
	/* event.md, slSetEvent (s2, s7): appended at the end of the list with work NULL; user is left as it is. */
	return task_list_memory_add(&_sgl_events, func);
}

EVENT *
slSetEventNext(EVENT *after, void (*func)(void))
{
	/* event.md, slSetEventNext (s3, s15, #331): linked right after the given event through that event's own next,
	 * whether it is in the list or not; after the last (a next of NULL) it becomes EventLast. Its four fields are
	 * written as slSetEvent writes them, work NULL included, and its user bytes are left. With no entry free it
	 * returns NULL and changes nothing. */
	return task_list_memory_add_after(&_sgl_events, after, func);
}

void
slCloseEvent(EVENT *event)
{
	/* event.md, slCloseEvent (s4, s9, s10): unlinked through its own links, unchecked, the event before's link
	 * first; an entry never linked (its links the probe's A5 pattern) made the master take its address error on
	 * that write, and nothing after it was written (s9, #364). The closed entry's own links and user bytes are not
	 * cleared (s13, s4). The entry goes back first, then its works in the chain's order (#331: with
	 * RemainWork[WorkCount] the same longword as RemainEvent[EventCount], it held the first work after the call),
	 * at the unsigned RemainWork[WorkCount] (event.md, WorkCount). */
	task_list_memory_unlink(&_sgl_events, event);
	task_list_memory_entry_give(&_sgl_events, event);
	task_list_memory_block_chain_give(&_sgl_events, event->work);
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
	/* event.md, slGetWork (s5, s8, #331): RemainWork[WorkCount - 1], or NULL with WorkCount left at 0. Only 0
	 * refuses and the index is signed: with FFFF it reads RemainWork[-2] and leaves FFFE. The work's next is set to
	 * NULL and nothing else is written; RemainWork isn't. */
	return task_list_memory_block_take(&_sgl_events);
}

void
slReturnWork(WORK *work)
{
	/* event.md, slReturnWork (s5, s11, #331): unchecked, so a work given back twice goes past MaxWorks and is
	 * written past the program's RemainWork, over whatever its link puts there. The index has a sign: with FFFF
	 * it is RemainWork[-1]. */
	task_stack_give(&_sgl_work_return, work);
}
