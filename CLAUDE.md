# saturn-fullset — rules

## MAIN RULE: THE HARDWARE IS THE SOURCE OF TRUTH

What the real circuit does wins: not what another emulator does, not what makes a game run, not what
a manual says when the console disagrees. Taken from htmlsaturn, where the hardware proved the
manuals and the emulators wrong seven times.

- **What isn't known isn't made up.** It is marked with `//?` at the exact spot, with what is known.
- **If two descriptions disagree, one is chosen and the comment says why.**
- **The emulator is LLE.** Nothing is replaced by a high-level version that "behaves the same": the
  emulator is the judge of the SDK, and a judge with shortcuts judges against an assumption.

## THE CLEAN ROOM IS NOT OPTIONAL

[`docs/cleanroom.md`](docs/cleanroom.md) is in force for everything under `spec/` and `sdk/`.

- **A session works on one side only, and says which at the start.** The spec session never writes
  in `sdk/`; the implementation session never reads Sega material, not even "to check". **One
  exception:** Sega's hardware manuals (SMPC ST-169-R1, VDP1 ST-013-R3, VDP2 ST-058-R2 and the
  peripheral bulletins, as htmlsaturn's `docs/` holds them) are read for hardware facts, so every
  constant names its manual, page and table (`docs/decisions.md`). Only the values, in our own words,
  enter the repo; SGL and SBL stay on the spec side.
- **The clean room is local.** Sega material (manuals, headers, `.a` files, disassembly) and the
  spec side's notes and record never enter the repo; only the reviewed `spec/` does.

## OUR LIBRARIES REPLACE SEGA'S; THEY DON'T COMPLEMENT THEM

This is the project's core: a complete alternative to Sega's libraries (SGL and SBL), that needs none of them.
Since 08-12-2026 (#484; Sebas: "quiero que lo grabes en fuego, quiero que nuestra librería sea un reemplazo, no un
complemento"; "el core del proyecto, una alternativa completa, que no necesite de las de Sega"). What follows says
SGL; it holds for SBL's names in libsgl the same way.

- **Everything SGL gives a program, our libraries give, with our names.** A game written on our libraries alone has
  every capability an SGL game has: every function, every table (sine, tangent, cells), every work area.
- **libsgl is the transition, nothing more** (Sebas: "necesitás transición, por eso la interfaz a nuestras
  librerías"): a project started on SGL builds unchanged against libsgl and already runs on our code, and moves to
  our names at its own pace. libsgl is SGL's face over ours: SGL's names, types and constants, each call going to
  ours. It does no work of its own.
- **Ours is right; SGL's choices are options, SGL's errors are exceptions in the interface** (Sebas, 08-12-2026: "si
  está mal libsgl, en la interfaz agregá esa excepción para que no rompa libsgl, y lo nuestro estaría correcto").
  Where SGL's result differs from ours, decide which it is:
  - **A choice** a program of ours could want for its own reasons (32768 steps a turn, a list in the caller's memory,
    one light by index): ours gains it as an option, stated by its arithmetic or by the hardware, never "because SGL
    does it", and libsgl passes the option's name and its raw values.
  - **An error** of SGL's (imprecise, past a field, against the manual, a count read past its capacity): ours stays
    right and doesn't learn it. libsgl calls ours and keeps SGL's exception on top, marked `SGL exception:` with what
    differs and how many cases (a list of SGL's values where they differ, or the step that makes SGL's result), so a
    program made for SGL doesn't break. The exceptions are the only thing of its own libsgl holds.
  When it isn't clear which one it is, it goes to Sebas.
- The build keeps SGL's names and headers out of every library but libsgl (`sdk/cmake/sgl_names_check.cmake`).

## NOTHING TWICE

Before writing something, look for whether it already exists: in Janus (libyaul renamed: the base,
not redone), in htmlsaturn, in the decompilation kit, in the open projects listed in
`docs/research.md`. What is reused is named in the commit.

## WHEN SOMETHING IS MISSING, IT BECOMES AN ISSUE

While developing (a port, a sample, the SDK itself), if a function, a library, a tool or an emulator
feature is missing, it is **not worked around in silence**:

- **If it is missing:** propose it as an issue in its milestone, with what was needed, where it came
  up (file, port, sample) and its **Done when**. The workaround, if one is needed meanwhile, names
  that issue in a `//?` comment.
- **If it exists but fails:** debug it with the emulator (breakpoints, alerts, dumps, the diag
  probes) until the cause is known, and the fix goes with its issue.

The real programs (OutRunners first) are what tell the SDK what it needs: every gap they hit is
written down.

## MEASUREMENT METHOD (from htmlsaturn, not optional)

- **No probe reports without a control**: run it also where the answer is already known.
- **Every optimization speeds up AND leaves the hash identical.** If the hash changes, it is
  different behavior.
- **A/B comparisons are interleaved and counterbalanced** (each branch takes every position), and
  what is read is the sign rep by rep.
- **A test written against observed behavior fossilizes the bug.** The reference is external: the
  hardware, the spec, or the oracle.

## THREE PLATFORMS

Windows, Linux and macOS build and pass the tests on every change. Nothing that only works on one:
paths with `/`, no names that differ only in case, line endings fixed by `.gitattributes`, no build
step that needs bash or PowerShell.

## THE HEAVY TESTS RUN ONCE, AT THE CLOSE OF THE WORK SESSION

Since 21-12-2026 (Sebas: "porque tarda mucho los test"; "hagamos que la prueba sea como cierre de la sesion de
trabajo"). In round emu-r16 three round sessions each ran every SDK disc against the same reference headless (about
two hours each, the reference run three times over) and held the heavy queue's three slots, so a fourth waited over
an hour. Before that, since 09-12-2026 (Sebas: "me metiste 24 horas de testing"), each round's join ran what the round
changed; the whole list, README's check plus every round's own tests, takes about 11.5 h per platform.

- **A round session writes, commits and runs only short controls**: the one control each fix needs before its
  commit, minutes long and without the heavy queue. It builds no SDK. Its report says what the close must check:
  the programs or games, the frames, and the result each must give.
- **A round's join merges, builds and runs the C++ checks (ctest)**, and stays local.
- **The close of the work session runs the heavy tests once**, over everything the session joined: the build on
  every platform, every program's hashes against the reference (the reference run once), the games A/B, and each
  check the rounds asked for. Linux runs the build, the hashes and the self-building checks of what was touched.
  That is what "pass the tests on every change" (THREE PLATFORMS) means for a work session. What passes is pushed
  and its issues closed; what fails goes back to its issue.
- **What nothing touched isn't run** (30-12-2026, Sebas: "lo que no se tocó que no se pruebe"). A check runs when its script, its
  project, the host tool it runs or a library file its programs link changed since the last round tested, by comparing what was
  built and the linker's maps; what can't be told runs, and the report lists what was left out and why. The emulator's checks
  run on Windows: Linux and macOS build, compare every program with Windows's byte for byte, and run the PC side and a few
  checks on their own emulator. A program that isn't the same there runs there.
- **It ends with a review of its own effectiveness** (30-12-2026, Sebas): what each part cost, what it found, what ran for nothing,
  and what the next one does better, applied before the round is closed.
- **A failure whose cause is known is mended**, by its own session or issue at once; it isn't carried from round to round as
  "known". Until it is mended, the test compares it with its written result, so that another failure in the same check shows.
- **The whole list is not run by default.** It runs when Sebas asks for it, and it never holds up a push.
- **A run that takes over an hour is announced with its estimate** before it is launched.
- **What makes the whole list shorter is tracked in three issues:** #612 (threads), #621 (stop a run on the
  program's last line) and #622 (Janus built once per tree).

## WHERE THE STATE IS

- **The work and what is pending: GitHub issues** of the repository, grouped by milestone (one per
  front: hardware link, emulator, SDK, manuals, OutRunners). Every commit names its issue
  (`#12`), and the commit that finishes one closes it (`Closes #12`). Nothing pending lives in a
  file.
- **`docs/decisions.md`**: the decisions in force and the dead hypotheses with their measurement,
  so they aren't proposed again. They are the frame, not tasks.
- **`docs/research.md`**: what exists out there, with sources.

## COMMITS

**Commits and pushes don't wait for Sebas's go-ahead** (since 23-11-2026, he asked not to be asked in
this project): a change is committed and pushed once it is verified (build, tests and the measurements
its commit message states), one change at a time. A round's commits are pushed after the close of the work
session's tests (THE HEAVY TESTS RUN ONCE, AT THE CLOSE OF THE WORK SESSION). What wasn't measured is said in the
commit message.

## STYLE

The repository is in **English**: identifiers, comments and documentation. Conversation with Sebas
is in Spanish. Tabs. A file header with name, description, version, dates and author (Sebastian
Toyos). Markers `//ok, DD-MM-YYYY`, `//!wip, DD-MM-YYYY` and `//?` for open questions. Comments say
**why**, with the hardware fact or the measurement that backs it.

## THE LOCAL WORKER: THE BRIEF AND THE FIX ROUNDS

- **The worker's brief is [`.cranker/brief.md`](.cranker/brief.md)**, taken from STYLE: when STYLE
  changes, the brief changes with it.
- **Fix rounds go with `--check` compiling the chunk**, not by hand: `check_chunk.py` (beside the
  round's scripts, in the worker's `out/port-all`) puts the chunk in a copy of its assembled `.cpp`
  and compiles it with the command the project's build uses, and rejects a chunk that lost code
  against the one it was given (deleting code also compiles). The worker fixes the chunk until it
  compiles, and only what still fails comes back (`CHECK FAILED`, its errors in
  `<out>.check.txt`). A round is not compiled, read and prompted again by hand:
  `worker.py batch tasks_fix_rN.jsonl --check "py <CRANKER_HOME>/out/port-all/check_chunk.py {out}"`.
- **What passes is still read in the diff**: the check proves the chunk compiles, not that it is
  the JS line for line. A header change a chunk asks for (`// HEADER:`) is applied by Claude after
  the round: the check compiles the header as it is.
