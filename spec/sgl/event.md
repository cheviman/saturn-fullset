<!--
	Name:         event.md
	Description:  The behavior of SGL and SBL functions, module event (#22)
	Version:      0.2.1
	Created:      29-11-2026
	Modified:     25-12-2026
	Author:       Sebastian Toyos
-->
# Events and work memory

Each section: what the call changes that a program or the hardware sees, and the measurement behind it
([`README.md`](../README.md), "How it is made"). Types, constants and macros are in
[`interface.json`](interface.json).

## How these were measured (#306)

SaturnRingLib's code calls none of these functions, so their witness is the spec side's own probe: one program per scenario, each a build of the same case (`M306_S`), with the records' control program around it (slInitSystem(TV_320x224, NULL, 1), 8 frames, the case, more frames). Before slInitSystem the probe writes A5 in every byte of `EventBuf`, `WorkBuf` and the 16 bytes at 0x060FFC00 (`EventTop` to `WorkCount`), and A5A5A5A5 in every entry of `RemainEvent` and `RemainWork`, so what a call writes shows. The probe reads the lists and prints them on the SCI line: each pointer as the index of the entry it points to in `EventBuf` or `WorkBuf`. The event functions it passes log, each time they run, their own id, `EventNow` and `EventNow->next` as indices, and `EventCount`.

The control: scenario 2 built the same way and run with the case switched off by one data byte (the same binary but that byte) prints nothing of the case, and its dump equals scenario 2's in every memory (VDP1 VRAM, VDP2 VRAM and registers, color RAM, sound RAM, the SCSP and the backup RAM): scenario 2's calls (slInitEvent, three slSetEvent, two slExecuteEvent) write no chip.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400.

What #306 left open was measured on 30-11-2026 (#331): [`records/event_open.txt`](records/event_open.txt), the native emulator of commit 31809f2a (SHA-256 68fe5cf8d5da0db5), where #306's s2 and s13 print the same text as before. One program runs its 22 parts, each one after the fill of #306, with every byte of `EventBuf` and `WorkBuf` and every entry of the two stacks read for changes. With 3C in place of A5 it prints the same text, 3C for A5, and the control, the same binary with the calls off, prints none of it. A second program looks for where an entry given back is written, for 12 values of each count, in the whole of high work RAM. A model written from this file's text alone gives all 70 lines of the record. It misses when the entry is given back after its works, when the event stack's index is the whole count, when `slReturnWork`'s index has no sign, when a take refuses a count below 0, when `slGetWork` leaves `next`, and when an empty run writes `EventNow`.

## What slInitSystem and the frames leave in the lists (#306)

slInitSystem does not start the lists. Right after it, and again after 8 frames, `EventTop`, `EventLast` and `EventNow` still hold A5A5A5A5, `EventCount` and `WorkCount` A5A5, every entry of `RemainEvent` and `RemainWork` A5A5A5A5, and the first 16 bytes of `EventBuf[0]`, `EventBuf[63]`, `WorkBuf[0]` and `WorkBuf[255]` A5 (in all 18 scenarios). Without the pattern (s0_nofill) the same places hold 0, what the memory held when the program started. So a program calls `slInitEvent` before any other function of this file; until it does, the lists hold whatever was in memory.

## Who runs the list, and when (#306)

Only `slExecuteEvent`, when the program calls it. With two events set (s17): while the program polled for about four frames without calling anything, and through three slSynch calls, no event ran (the log stayed empty, and in the native's --events trace no event's mark falls between the marks around each slSynch); then one `slExecuteEvent` ran both, inside the call: the events' marks fall 79 and 1256 master cycles after the mark before the call, the call took 1819 cycles in all, and no interrupt came in between. That call was made 273310 master cycles after a V-blank-in, where the program happened to call it: the list runs at whatever point of the frame the program calls `slExecuteEvent`. Neither slSynch nor SGL's interrupt handlers run it.

## `EventTop`

`EVENT *`, at 0x060FFC00 (LIBSGL.A's absolute symbol, 4 bytes to the next; no header declares it). The first event of the list, `NULL` when the list is empty. `slInitEvent` sets it to `NULL`; `slSetEvent` sets it when the list was empty; `slCloseEvent` of the first event sets it to that event's next.

## `EventLast`

`EVENT *`, at 0x060FFC04 (4 bytes). The last event of the list, `NULL` when it is empty. `slSetEvent` sets it to the new event; `slSetEventNext` sets it when it inserts after the last; `slCloseEvent` of the last sets it to that event's `before`.

## `EventNow`

`EVENT *`, at 0x060FFC08 (4 bytes). While `slExecuteEvent` runs, the event whose function is running: event functions take no argument (`void (*)(void)`), so this is how one finds its own `EVENT`. After the run it keeps the last event that ran. `slInitEvent` does not write it (it kept A5A5A5A5), and neither does any other function of this file outside the run.

## `EventCount`

At 0x060FFC0C (2 bytes to `WorkCount`), read as `uint16_t`. How many entries of `EventBuf` are free: `slInitEvent` sets it to `MaxEvents` (64 here); taking an entry (`slSetEvent`, `slSetEventNext`, `slGetEvent`) subtracts one, giving one back (`slCloseEvent`, `slReturnEvent`) adds one. It is the depth of the free stack `RemainEvent`: the next entry taken is `RemainEvent[EventCount - 1]`, an entry given back is written at `RemainEvent[EventCount]`.

Past the range a program reaches on its own (#331, [`records/event_open.txt`](records/event_open.txt)):

- Taking an entry refuses only a count of exactly 0. With FFFF it takes one: the count is a signed 16-bit number there, so it reads `RemainEvent[-2]`, not `[65534]`, and leaves FFFE (`slSetEvent`, `slSetEventNext` and `slGetEvent`).
- Giving one back (`slReturnEvent`, `slCloseEvent`) writes it at `RemainEvent[EventCount & 255]`: only the count's low byte is used, and it has no sign. With 255 it is the entry 255, with 256 the entry 0 again, with 13F the entry 3F, and with FFFF the entry 255. Then the whole 16-bit count goes up by one (FFFF to 0). So with 256 or more free, an entry given back goes on top of another one.

//? A work area with `MaxEvents` above 256 wasn't run (the counts above 64 were written by the program), nor a take with any other count above 7FFF.

## `WorkCount`

At 0x060FFC0E (2 bytes to the next symbol), read as `uint16_t`. How many entries of `WorkBuf` are free: `slInitEvent` sets it to `MaxWorks` (256 here), `slGetWork` subtracts one, `slReturnWork` adds one, `slCloseEvent` adds one for each work it gives back. It is the depth of the free stack `RemainWork`, as `EventCount` is of `RemainEvent`.

A work returned twice took it to 257, past `MaxWorks` (s11). The index into `RemainWork` has the whole 16 bits, and its sign depends on the function (#331, [`records/event_open.txt`](records/event_open.txt)): `slGetWork` refuses only a count of exactly 0, and with FFFF it reads `RemainWork[-2]` and leaves FFFE. With FFFF `slReturnWork` writes at `RemainWork[-1]`, and `slCloseEvent` gives an event's works back at `RemainWork[65535]`. The count goes from FFFF to 0.

## `slCloseEvent`

`void slCloseEvent(EVENT *)`

Unlinks the event from the list and gives its entry back: writes it at `RemainEvent[EventCount]` and adds one to `EventCount`. Closing the middle one of four (s4) linked its neighbours to each other; closing the first set `EventTop` to its next (and that one's `before` to `NULL`); closing the last set `EventLast` to its `before`. Each close pushed the entry: with `EventCount` 60, 61, 62 before the three closes, `RemainEvent[60]`, `[61]`, `[62]` then held the three closed entries in the order they were closed. The closed entry's `user` bytes were left as they were.

It also gives back the event's works: with `work` pointing to a work whose `next` pointed to a second one (and that one's `next` `NULL`), closing the event added two to `WorkCount` and wrote the two works at `RemainWork[WorkCount]` and the next index, in the chain's order (s5). The entry is given back first and its works after it (#331): with `WorkCount` set so that `RemainWork[WorkCount]` was the same longword as `RemainEvent[EventCount]`, that longword held the event's first work after the call, and the next one its second. The index of each stack for a large count is in `EventCount` and `WorkCount` above.

During the run (s13, s14, s16), the run goes on from the `next` of the event that just ran, as that `next` is when its function returns: an event that closes itself is followed by its old next (f_a, f_selfclose, f_c; the closed entry's own `next` is not cleared); an event that closes the one after it ends the run there when that one was the last (f_a, f_closenext, and f_c did not run); closing the one before (already run) changes nothing in the rest of that run. The next run calls only what is left.

It does not check that the event is in the list:
- An entry from `slGetEvent`, never set (its links held the A5 pattern), made the master SH-2 take an address error inside slCloseEvent: a longword write at 0xa5a5a5a9, four bytes past the pattern's pointer, where the `next` of the event `before` points to would be (s9). The program stopped there, and the write to the `before` of the event `next` points to (0xa5a5a5ad) was never made: on an older native, which let misaligned writes reach memory, the first one was at 0x5A5A8 and nothing was at 0x5A5AC, where the second would land (01-12-2026, #364). **The write reaches no memory that was read.** 0xa5a5a5a9 is in the 101 partition (0xA0000000-0xBFFFFFFF, reserved in SH7604 table 7.3, p. 135), and the console drops a write there: `sdk/tests/sh2_write_error` 0.1.0 and 0.2.0 on Sebas's console (#364, 08-12-2026, folders `C-364 wrerr 904837a` and `C-364 wrerr2 cf1adab`), which write a longword at this same address. Nothing was in sound RAM at 0x5A5A8-0x5A5AF, where the address's low bits point (row 13), where the same code and timing through the cache-through partition leaves both of its writes (row 12, the control); nothing two frames later (row 15); nothing from an aligned write there either, aimed at sound RAM and at high work RAM (rows 16 and 17); and the scan of sound RAM, VDP1 VRAM, VDP2 VRAM and low work RAM found the same 2 matches before the rows and after them. The native drops it too (cad81ca2, s9 linked with SGL: 0x5A5A0-0x5A5B3 of sound RAM all 0 at frame 1500, and A5A5A5A5 nowhere in sound RAM, VDP1 VRAM, VDP2 VRAM or color RAM). `//?` High work RAM away from the address's low bits and the A-bus weren't read on the console.
- Closed twice (s10), the second close pushed the entry again: `EventCount` went from 63 to 64 with one event still in the list, and `RemainEvent[62]` and `[63]` both held the closed entry, so the next two entries taken would be the same one. The list itself was the same after the second close as after the first.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s4, s5, s9, s10, s13, s14, s16.

## `slExecuteEvent`

`void slExecuteEvent(void)`

Calls the function of every event in the list, from `EventTop` along `next`, with `EventNow` set to the event whose function is running. With three events set, it called them in the order they were set, `EventNow` being each one in turn, and left `EventNow` at the last one (s2). The events stay in the list: a second call ran the same three in the same order. `EventCount` is not changed by the run.

Changes during the run (s12 to s16): an event set by a running function with `slSetEvent` (at the end of the list) runs in the same run, after the others (f_a, f_add, f_c, then the new f_x); one inserted with `slSetEventNext` after the running event runs right after it; for closes, see `slCloseEvent`: the run goes on from the running event's `next` as it is when its function returns.

Only this function runs the list, at the point of the frame where the program calls it (the head of this file).

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s2, s4, s7 (64 events, all run), s12 to s17.

With an empty list it calls nothing and writes nothing (#331, [`records/event_open.txt`](records/event_open.txt)): `EventNow` kept the pattern after slInitEvent, the last event that had run once the two events of the list were closed, and 12345678 when the program had written that.

## `slGetEvent`

`EVENT *slGetEvent(void)`

Takes an entry as `slSetEvent` does (`RemainEvent[EventCount - 1]`, `EventCount` minus one) and returns it without linking it: the list stayed empty (s6). It writes nothing in the entry: its first 16 bytes (`work`, `next`, `before`, `exad`) and the first 16 of `user` kept the A5 pattern. With no entry free it returns `NULL` (s7, after 64 events set).

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s6, s7.

## `slGetWork`

`WORK *slGetWork(void)`

Takes the entry `RemainWork[WorkCount - 1]` and subtracts one from `WorkCount`; returns it. From slInitEvent's stack: `&WorkBuf[255]`, `[254]`, `[253]` (s5), and on to `[0]`; the 257th and 258th calls returned `NULL` and `WorkCount` stayed 0 (s8). The first 16 bytes of the work's `user` kept the A5 pattern.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s5, s8.

It sets the work's `next` to `NULL` and writes nothing else (#331, [`records/event_open.txt`](records/event_open.txt)): two calls changed 8 bytes of `WorkBuf`, each work's first 4. `RemainWork` isn't written: the entry taken stays in its place.

## `slInitEvent`

`void slInitEvent(void)`

Starts both lists. After it (s1, and the same in every scenario that calls it first, s2 to s17): `EventTop` and `EventLast` `NULL`, `EventCount` = `MaxEvents` (64), `WorkCount` = `MaxWorks` (256), `RemainEvent[i]` = `&EventBuf[i]` for every i, `RemainWork[i]` = `&WorkBuf[i]` for every i. `EventNow` is not written (it kept A5A5A5A5). slInitSystem does not call it (the head of this file).

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s1 (and the 16 scenarios after it).

It writes no byte of `EventBuf` or of `WorkBuf` (#331, [`records/event_open.txt`](records/event_open.txt)): all 8192 and 16384 bytes kept the pattern, A5 in one program and 3C in another.

## `slReturnEvent`

`void slReturnEvent(EVENT *)`

Gives an entry back without touching the list: after `slGetEvent` had taken `&EventBuf[63]`, `slReturnEvent` of it brought `EventCount` back to 64, and `RemainEvent` was as slInitEvent had left it (s6).

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s6.

It writes the entry at `RemainEvent[EventCount & 255]` and adds one to `EventCount` (`EventCount` above), and nothing else (#331, [`records/event_open.txt`](records/event_open.txt)):

- With `RemainEvent[63]` filled with the pattern after `slGetEvent`, it held the entry again after the call, and no byte of `EventBuf` changed.
- It gives back no works: with two works on the entry's `work`, `WorkCount` stayed 254, the two places of `RemainWork` kept the pattern and `work` still pointed to the first one.
- It checks nothing. The same entry given back twice took `EventCount` to 65, past `MaxEvents`, and the second one was written at `RemainEvent[64]`, past the array (in the probe's link that was `EventBuf[0]`'s `work`).
- An entry still in the list stays there: after `slReturnEvent` of the middle one of three, the list and its links were the same and a run called the three. But the entry is free again, so the next `slSetEvent` took it and linked it after the last: the list then went from the first event to that one and ended, and the third was no longer in it.

## `slReturnWork`

`void slReturnWork(WORK *)`

Gives a work back: writes it at `RemainWork[WorkCount]` and adds one to `WorkCount`. After three taken (`WorkCount` 253), returning `&WorkBuf[254]` wrote it at `RemainWork[253]` and `WorkCount` became 254 (s5). It does not check: returning the same work twice (s11) took `WorkCount` from 256 to 257, past `MaxWorks`, so the second one was written at `RemainWork[256]`, past the program's array.

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s5, s11.

The second work is in `RemainWork[256]` after the second return, over whatever the program's link has after the array: in the probe's, where `WorkBuf` follows it, that was `WorkBuf[0]`'s `next` (#331, [`records/event_open.txt`](records/event_open.txt)). The 4 bytes after that longword kept the pattern.

## `slSetEvent`

`EVENT *slSetEvent(void (*)(void))`

Takes the entry `RemainEvent[EventCount - 1]`, subtracts one from `EventCount` and appends the entry at the end of the list with the given function; returns it. With the stack as slInitEvent leaves it, three calls returned `&EventBuf[63]`, `[62]`, `[61]` (s2). The entry gets `work` = `NULL`, `before` = the old `EventLast` (`NULL` for the first), `exad` = the function, and `next` = `NULL` (the walk from `EventTop` ends at it); the old last's `next` points to it, `EventLast` is set to it, and `EventTop` too when the list was empty. Its `user` bytes are left as they were (the A5 pattern stayed, s2). `RemainEvent` itself is not written: taking only moves `EventCount`.

With no entry free (`EventCount` 0) it returns `NULL` and changes nothing: the 65th and 66th calls of s7 returned `NULL` and `EventCount` stayed 0, with the 64 events in the list in the order they were set (`EventBuf[63]` down to `[0]`).

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s2, s7.

## `slSetEventNext`

`EVENT *slSetEventNext(EVENT *, void (*)(void))`

Takes an entry as `slSetEvent` does (`RemainEvent[EventCount - 1]`) and links it right after the given event, with the given function; returns it. After `slSetEvent` twice (`EventBuf[63]`, `[62]`), `slSetEventNext(&EventBuf[63], f)` returned `&EventBuf[61]` and the list became 63, 61, 62, with the `before` links following, and `EventLast` stayed 62 (s3). Inserted after the last event, it becomes the last: `slSetEventNext(&EventBuf[62], g)` returned `[60]` and `EventLast` became 60. The run then called the functions in the list's order. Called during the run with `EventNow`, the new event runs in the same run, right after the one that set it (s15: f_a, f_setnext, then the new f_y, then f_c).

Measured: native emulator, Sega's SGL 3.02j linked, BIOS 1.01a (U); case m306_events (the probe's work area: MaxEvents 64, MaxWorks 256), one disc per scenario, each run to frame 2400: s3, s15.

The new entry's four fields are written as `slSetEvent` writes them, `work` `NULL` included, and its `user` bytes are left (#331, [`records/event_open.txt`](records/event_open.txt): 16 of its 128 bytes changed, none in `user`). With no entry free it returns `NULL` and changes nothing: `EventBuf`, the two counts, `EventTop` and `EventLast` were the same.

It doesn't look for the event in the list (#331): it uses that event's own `next`, whatever it is.
- With `next` `NULL` in an entry from `slGetEvent`, the new entry went after it (`next` `NULL`, `before` the entry) and `EventLast` became the new entry, while the list, from `EventTop` on, stayed as it was. By `slSetEvent`'s rule, which links after `EventLast`, the next event set would go after the new entry, out of the list; that wasn't run.
- With `next` pointing to a second entry out of the list, the new one went between the two, with their links following, and the list and `EventLast` were the same.
