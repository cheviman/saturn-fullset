# recomp

Static recompilation of Saturn code (`docs/recomp.md`). For now, **sh2c**: the SH-2 to C++ translator (#56).

## License

**recomp/ is GPL v2 or later** (`LICENSE`), like `emu/`: the translated code runs on `emu/`'s core, and its
instructions are `emu/`'s own handlers.

## sh2c

```
sh2c <programs> <out.cpp> <table>
```

`<programs>` is text, one program a line: `name base word word ...` (hexadecimal, `#` starts a comment). Each
program becomes one block, a C++ function that runs its instructions as the interpreter's `step()` runs them:

- **Every instruction is the interpreter's own handler** (`emu/src/sh2/sh2-ops.h`), called with its code as a
  constant, so the compiler folds the register numbers, immediates and displacements away. There is one model
  of the SH-2, `emu/`'s, and a block can't disagree with the interpreter about an instruction
  (`docs/decisions.md`, #53 and #56).
- **What step() does around the instruction, the block does too** (`emu/src/sh2/sh2-block.h`): the timers, the
  address errors, NMI and the interrupts before it; the fetch through the instruction cache; the late address
  errors, the instruction's states from table 2.17 and the idle loop's detection after it. A fetch that brings
  another code than the one translated (the code was written over, or an interrupt was taken first) runs that
  code through `execute()`, as the interpreter would.
- **Delay slots** run inside the branch's handler, as in the interpreter: a block ends at BRA, BSR, BRAF, BSRF,
  JMP, JSR, RTS, RTE and TRAPA, and at undefined code. The conditional branches don't end it: when one is
  taken, the next instruction isn't the block's and the block returns.
- **Literal pools** (`MOV.L @(disp,PC)`, `MOV.W @(disp,PC)`) are read when the instruction runs, through the bus,
  as the interpreter reads them: a literal a CD load overwrites is read as the console reads it (#54).
- **Cycles:** each instruction charges its states as the interpreter does, and the translator writes each block's
  states by table 2.17 (no branch taken, no slot run) in its entry (`Sh2Block::states`), for the runtime (#55).

A block runs at most the steps it is given and returns how many it ran; the caller goes on with `step()` or with
the block at the new PC.

## Building and testing

The same three commands on every platform, from this folder (on Windows from a Visual Studio developer prompt,
with the CMake that comes with it):

```
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build
```

`test_sh2_translated` checks the translated code against the interpreter, with the programs and their blocks
made at build time (`gen_programs`, then `sh2c`; nothing generated is stored):

1. **The oracle's 6,770 cases** (`emu/tests/sh2/oracle-cases.txt`) through the translated blocks, as
   `emu/tests/sh2/oracle.cpp` runs them through `step()`.
2. **Every opcode**, the 65,536, on seeded random states, one step and two (the instruction, then the NOP behind
   it): the block against `step()`, every register, the cycles, the exception state, the caches and the on-chip
   modules, and every write to memory.
3. **1,024 sequences** of 12 instructions, random and straight (defined codes that don't branch): the block, then
   the interpreter where the block stops, against the interpreter alone.
