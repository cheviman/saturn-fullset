# Force feedback for a wheel through the controller port: the protocol, version 1

- **Name:** wheel-force.md
- **Description:** what a program on the Saturn sends to our wheel adapter, what the adapter answers, and when (#1071).
- **Version:** 0.1.0
- **Created:** 26-12-2026. **Modified:** 26-12-2026
- **Author:** Sebastian Toyos

The adapter goes on a controller port, with a USB wheel on its other side. To the SMPC it is an Arcade Racer, so every
game that reads that wheel works with it. A program that knows this protocol can also send it forces, on the same port.

This document is the only reference for three pieces: the console's side (Janus's `smpc/wheel_force.h`), the emulator's
adapter (cheviman/saturn-chevoz#345) and the adapter's firmware (#1072). Where it and one of them disagree, this
document is right. The console's side is tested against a model of the adapter written from this text alone
(`sdk/tests/wheel_force`). **No adapter exists yet: nothing here has run on a console.** A `//?` marks what only the
console can say.

Manual page numbers are the ones printed in Sega's SMPC User's Manual, ST-169-R1.

## 1. The lines

The port has seven lines (table 3.22, p. 86). While a message is being sent the program drives two of them itself, in
the SMPC's SH-2 direct mode (IOSEL 1, table 1.4, p. 8), and the adapter drives the other five:

| PDR bit | line | driven by | in a message |
|---|---|---|---|
| 6 | TH | the console, always | the data: one bit of the order |
| 5 | TR | the console, always | the clock: each of its edges asks for something |
| 4 | TL | the adapter, always | the answer: it takes TR's level when the adapter has done what the edge asked |
| 3 to 0 | R, L, D, U | the adapter, always | a number of 4 bits, R its bit 3 and U its bit 0 |

Neither side ever drives a line of the other's. The adapter never drives TH or TR, in any state. Below, a **nibble** is
written as R L D U: `1010` is R 1, L 0, D 1, U 0.

This document doesn't give voltages, drive strength or the connector's pins: ST-169-R1 has none of them. They belong to
the board (#1072), measured on the console.

## 2. What the adapter is to the SMPC

A SATURN peripheral of Mega Drive ID 5H read with the 3-line handshake (pp. 87 to 89), with SATURN peripheral ID 13H, the
Arcade Racer's. The handshake is the one of the analog joystick (table 3.37, p. 98) with 3 bytes of data. The SMPC lowers
TH to select it and changes TR for each nibble; the adapter puts the nibble, then gives TL the level TR has:

| TH | TR | the adapter's TL | the adapter's R L D U |
|---|---|---|---|
| 1 | 1 | 1 | `0001`, **the idle answer** |
| 0 | 1 | 1 | `0001` |
| 0 | 0 | 0 | `0001`, the ID's type, 1 |
| 0 | 1 | 1 | `0011`, the ID's size, 3 |
| 0 | 0 | 0 | Right Left Down Up |
| 0 | 1 | 1 | Start A C B |
| 0 | 0 | 0 | 1 X Y Z |
| 0 | 1 | 1 | `1111` |
| 0 | 0 | 0 | the wheel's bits 7 to 4 |
| 0 | 1 | 1 | the wheel's bits 3 to 0 |
| 0 | 0 | 0 | `0000` |
| 0 | 1 | 1 | `0001` |
| 1 | 1 | 1 | `0001`, idle again |

A button is 0 while it is pressed. The wheel is 0 at the left, 127 at the centre and 255 at the right. The three bytes are
the Arcade Racer's (its bulletin, table 1). TH going up ends the reading wherever it is.

- After TH falls the first answer has to be there in 2 us (p. 97: that is when a program reads it).
- //? How long the SMPC waits for each TL, and how long an Arcade Racer takes, aren't in the manual. The adapter answers as
  soon as it can, within the 10 us of T3 (section 6).
- The bytes are taken together when TH falls, so a reading is never half of one position and half of another.
- With no wheel on its USB side, or while it starts, the adapter **leaves all five lines undriven**, as an empty port.
  //? What an empty port reads is to be measured; the emulator has 1 on every line.

**The buttons and the wheel are always read by the SMPC.** There is no way to read them in direct mode: a program reads the
adapter as it reads any other peripheral.

## 3. Which ports get a message

The console sends a greeting to a port only when all of these hold. The first two cost nothing to an ordinary peripheral,
as they are what the SMPC already read:

1. The INTBACK that just ended says the port has **one peripheral, directly on it** (port status F1H, figure 3.14 and
   tables 3.5 to 3.7, pp. 67 and 68), with ID **13H**. It is the INTBACK of this same field, not one from before: a peripheral
   could have been changed for another one since.
2. The program isn't using the port in direct mode for its own ends.
3. With the port in direct mode and TH and TR both at 1, the lines read **TL 1 and `0001`**, the idle answer.

So these never see a line driven by the program:

| peripheral | why it isn't greeted | what the greeting would have meant to it |
|---|---|---|
| Mega Drive pads (ID E1H, E2H) | not 13H | TR is their output, C or Start (tables 3.25 and 3.26, p. 90): two outputs on one line |
| Stunner (port status A0H) | not F1H | TR and TH are its outputs (its bulletin) |
| SATURN mouse (E3H, 23H) | not 13H | TR down with TH at 1 is its reset (table 3.28, p. 92) |
| SATURN standard pad (02H), and the 3D pad in digital mode | not 13H | TH and TR choose which buttons it shows (table 3.36, p. 97) |
| 3D pad in analog mode (16H), Mission Stick (15H, 19H), keyboard (34H) | not 13H | none: not selected while TH is 1 (p. 87) |
| multitaps, whatever is behind them | not F1H | none in the manual for TH at 1, but a wheel behind one can't be reached |

What is left is an original Arcade Racer, or another maker's wheel with its ID. For it the greeting is one pulse of TR
**with TH at 1**. The 3-line handshake selects the peripheral with TH at 0 (p. 87), so by the manual a pulse with TH at 1 asks
it for nothing.

- //? What an original Arcade Racer does with that pulse is not known. It has to be tried on the console, and read as before
  after it. The emulator has no direct mode for that wheel (its lines read 1), so it says nothing about this.
- A wheel that doesn't answer is greeted 3 times at most, in 3 fields, and then not again until an INTBACK shows its port
  without it.

## 4. A message

A message is a greeting, an order of 40 bits and a result. TR changes 48 times in it, and the console **waits for the answer
to each change before it makes the next one**. The answer is always the same act: the adapter sets its nibble, and then
gives TL the level that TR has now. So neither side has to keep a pace, and an interrupt on either only makes the message
longer.

### 4.1 The start

The console takes the port in the order of figure 3.22 (p. 75): PDR with TH and TR at 1, DDR with those two as outputs, IOSEL to
direct mode. It holds both at 1 for T1, and reads the idle answer of section 3.

### 4.2 The greeting: edges 1 to 6, with TH at 1

| edge | TR | TL | R L D U |
|---|---|---|---|
| 1 | 0 | 0 | `1010` |
| 2 | 1 | 1 | `0101` |
| 3 | 0 | 0 | **version**: the highest one the adapter knows, 1 to 14. This document's is 1 |
| 4 | 1 | 1 | the version's four bits inverted |
| 5 | 0 | 0 | **state** |
| 6 | 1 | 1 | the state's four bits inverted |

The state's bits:

| bit | name | at 1 |
|---|---|---|
| 0 | READY | there is a wheel with a motor, and orders act on it |
| 1 | ACTIVE | a force is being made: a spring, a constant force or a shake |
| 2 | CUT | since the last order it took, a message was cut short or its checksum was wrong. For diagnosis |
| 3 | | 0. The console ignores it |

A wrong nibble, or an inverted half that doesn't match, ends the message: the console gives the port back. No answer that
an ordinary peripheral can give is the greeting's. The manual has TL at 1 all the time for the standard pad (table 3.36),
and each pair of halves differs in every bit, so a stuck line or an empty port can't pass.

### 4.3 The order: edges 7 to 46

40 bits, 5 bytes, each byte's bit 7 first. For each bit the console sets **TH to the bit first**, in a write of its own, and
**then changes TR**. The adapter reads TH T2 after the edge, keeps the bit and answers. TH doesn't change until the answer.
In this part the nibble means nothing and is `0000`.

| byte | contents |
|---|---|
| 0 | bits 7 to 4: the version the message is written in, 1. Bits 3 to 0: the order |
| 1, 2, 3 | the order's numbers (section 5). One an order doesn't use is sent as 0 and the adapter doesn't look at it |
| 4 | the checksum of bytes 0 to 3 |

**The checksum** is a CRC-8: polynomial 07H (x^8 + x^2 + x + 1), starting from FFH, each byte's bit 7 first, nothing
inverted or added at the end. The nine characters `123456789` give FBH. It sees every change of one or two bits of the
message, and every run of up to 8 wrong ones. It starts from FFH so that forty zeros, which is what TH stuck low gives,
aren't a message: their checksum would be D1H.

TL's answer says that a bit was taken, not that it was read right; the checksum is what says that.

### 4.4 The result: edges 47 and 48

After edge 46 TR is at 1. The console sets TH to 1, without an edge, and then:

| edge | TR | TL | R L D U |
|---|---|---|---|
| 47 | 0 | 0 | **result** |
| 48 | 1 | 1 | the result's four bits inverted |

| result | name | meaning |
|---|---|---|
| `1001` | TAKEN | the order was right, and it is in force |
| `0110` | WRONG | the checksum didn't match: nothing changed |
| `0011` | UNKNOWN | the checksum matched, but the adapter doesn't know that version or that order: nothing changed |

The order is in force from edge 47's answer on. After edge 48 the adapter keeps the inverted result for 100 us, or until TH
falls if that is sooner, and goes back to the idle answer. The console gives the port back in the order IOSEL, DDR, PDR: IOSEL to
the SMPC, both lines to inputs, and PDR to 0 last, so that TH is never driven low.

### 4.5 Three orders, bit by bit

The host test reads these lines out of this document and compares them with what the library sends.

| order | bytes |
|---|---|
| stop | `10 00 00 00 B6` |
| spring, centre 127, strength 200 | `11 7F C8 00 C5` |
| constant, to the left, strength 255 | `12 00 FF 00 4D` |
| constant, to the right, strength 96 | `12 01 60 00 04` |
| shake, strength 180, 20 Hz, half a second | `13 B4 14 32 50` |

The stop's first byte, 10H, is `0 0 0 1 0 0 0 0`: TH 0 and TR falls (edge 7), TR rises (8), TR falls (9), TH 1 and TR rises (10),
TH 0 and TR falls (11), TR rises (12), TR falls (13), TR rises (14). Its last byte, B6H, ends at edge 46 with TR at 1.

## 5. The orders

A strength goes from 0 to 255, and 255 is the adapter's own limit (section 7), not the motor's.

| number | order | byte 1 | byte 2 | byte 3 |
|---|---|---|---|---|
| 0 | **stop** | 0 | 0 | 0 |
| 1 | **spring** | centre: a position as the wheel's own byte has it, 0 to 255 | strength | 0 |
| 2 | **constant** | direction: 0 to the left, 1 to the right. Any other number is as 1 | strength | 0 |
| 3 | **shake** | strength | frequency, in Hz, 1 to 255 | length, in hundredths of a second |

- **Stop** ends the three forces.
- **Spring**: a force towards the centre, for as long as nothing changes it. With the wheel at `x`, its size is
  `strength * min(|x - centre|, 64) / 64`: it grows with the distance and is whole from 64 steps on, a quarter of the
  wheel's travel. Strength 0 ends it. //? The 64 is a choice to try with the first wheel in hand.
- **Constant**: a force of that size that way, for as long as nothing changes it. To the left is the way that takes the
  wheel's byte towards 0. Strength 0 ends it.
- **Shake**: a sine of that amplitude and frequency, added to the others, which ends by itself after its length. Strength 0,
  frequency 0 or length 0 ends the one there is. A motor that can't follow the frequency uses the nearest one it can.

There is one force of each kind. A new order of a kind takes the place of the one before at once, and doesn't touch the other
two. The wheel's force is the sum of the three, cut at the limit.

**An order may come twice**, because the console sends again one whose result it didn't see. A spring, a constant or a stop sent
again changes nothing. A shake sent again starts again from its beginning.

An order taken with READY at 0 is answered TAKEN and forgotten.

## 6. The times

| | what | value |
|---|---|---|
| T1 | the console holds TH and TR at 1 before edge 1 | 4 us or more |
| T2 | the adapter reads TH after a TR edge | from 1 us to 5 us after it |
| T3 | from a TR edge to the adapter's TL | 2 us to aim for, **10 us at most** |
| T4 | the nibble is on its lines before TL changes | 0.5 us or more, and it stays until the next TR edge |
| T5 | the console gives up on an answer | not before 100 us |
| T6 | the console gives up on a whole message | 1 ms |
| T7 | with a message begun, the adapter gives up when no TR edge comes | 2 ms, 10% more or less |
| T8 | the adapter lets go of the wheel when it takes no order | 250 ms, 10% more or less |
| T9 | the console sends an order again while a force is on | every 4 fields: 67 ms at 60 Hz, 80 ms at 50 Hz |

- T2 is there because the two lines don't change at the same instant and the cable rounds them: TH is written before TR, and
  the adapter still waits. The manual waits 2 us after a change of TH before it reads a peripheral (p. 87), a time of the
  same order.
- 48 answers of 10 us are 480 us, which leaves T6 room for the console's own time.
- T7 is longer than T6, so once the console gives up, the adapter does too, long before the next INTBACK reads it.
- The console's times are minimums: its interrupts may make any of them longer. So the adapter measures only T7 and T8.

**When.** One message a field at most on each port, right after the INTBACK's collection ends: the SMPC has finished with the port
and won't touch it until the next V-blank-in. The port is the SMPC's again before the message's interrupt returns, so every
INTBACK reads the wheel and no field is lost.

- //? That the SMPC really leaves the port alone from its last interrupt on isn't said in so many words. The console waits
  until SF reads 0, for 100 us at most, and leaves the message for the next field if it doesn't.

## 7. Safety

- **Letting go.** T8 after the last order the adapter took, it ends the three forces, whatever they were. A program that stops or
  a cable that comes out leaves the wheel loose. The console sends orders again only while the program keeps reading its
  peripherals, and stops 15 fields after the last reading. So a program that hangs with its interrupts still running lets go
  of the wheel in less than 0.6 s (15 fields at 50 Hz, and T8's 275 ms).
- **Coming back.** When ACTIVE is 0 in a greeting and the console has a spring or a constant on, it sends them again: a program that
  stops reading for a long load finds its forces back.
- **The limit.** The adapter cuts the sum of the forces at its own limit, half of the most the motor can do unless who owns it
  changes that on the adapter. No order changes it or says what it is.
- **Only what was asked.** A message whose checksum is wrong, that is cut short or that isn't known changes nothing, and doesn't
  count for T8.

## 8. The adapter, state by state

This table is the whole of the adapter's behaviour on the port. An event that isn't in a state's rows changes nothing.

| state | event | what it does |
|---|---|---|
| **idle**: TL 1, `0001` | TH falls | to **reading** (section 2) |
| | TR falls, with TH at 1 | answers edge 1; to **greeting** |
| **reading** | TR changes, with TH at 0 | the next nibble of section 2, and past the last one, the last two in turn |
| | TH rises | to **idle**. A TR still at 0 may rise afterwards: that isn't a fall |
| **greeting** | TR changes, with TH at 1 | answers the next edge; after edge 6, to **order** |
| | TH falls | it was the SMPC: to **reading**, as from idle. It counts as CUT |
| | T7 with no TR edge | to **idle**. It counts as CUT |
| **order** | TR changes | reads TH, keeps the bit, answers; after the 40th, to **result** |
| | TH changes, with no TR edge | nothing: it is the next bit |
| | T7 with no TR edge | to **idle**. It counts as CUT |
| **result** | TR falls | checks the order, does it, answers with the result |
| | TR rises | answers with the inverted result; to **idle**, as section 4.4 says |
| | T7 with no TR edge | to **idle**, with the order undone. It counts as CUT |
| any | T8 since the last order taken | the three forces end. The port's state doesn't change |
| any | the wheel leaves the USB side | the three forces end, and at the next idle the lines are left undriven |

Garbage, then, always ends in idle within T7 of the last edge, or at once if TH falls in a greeting. In idle, TR has to fall with
TH at 1 to begin anything but a reading, so noise on TH alone is at most a reading nobody looks at.

## 9. Other versions

- The start, the greeting and the result never change, in any version. An order is always 5 bytes with its version in the first
  four bits and the checksum in the last byte.
- An adapter of version V takes messages of every version from 1 to V. The console writes its messages in the lower of its own version and
  the adapter's.
- A new version may add orders, give a use to a byte that is 0 today, and give a meaning to the state's bit 3.
- Versions 0 and 15 aren't used.

## 10. What isn't known

Each needs the console, or the board:

- what an original Arcade Racer does with one TR pulse with TH at 1 (section 3), and whether it is read the same after it;
- that the SMPC leaves the port's lines alone between its last interrupt of an INTBACK and the next V-blank-in (section 6);
- what level the SMPC leaves TR and TH at while it isn't reading, and whether giving the port back makes a glitch on them. The
  adapter takes any of it: it only answers changes, and gives up by T7;
- how long the SMPC waits for the 3-line handshake's TL (section 2);
- whether 64 steps is a good slope for the spring, and half the motor a good limit (sections 5 and 7).
