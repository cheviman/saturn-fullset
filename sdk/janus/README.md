# Janus: the library

libjanus, the SDK's library, and the libraries and tools that came with it. It is
[libyaul](https://github.com/yaul-org/libyaul) by Israel Jacquez and its contributors, at commit
6012f79 (0.3.1-4), renamed: every "yaul" became "janus", in file names and in the text
([`../../docs/decisions.md`](../../docs/decisions.md) says why). libyaul's license is MIT, and
[`LICENSE`](LICENSE), [`AUTHORS`](AUTHORS) and [`CONTRIBUTORS`](CONTRIBUTORS) are libyaul's, byte
for byte.

## What was renamed and what was not copied

[`../rebrand.py`](../rebrand.py) writes this folder from libyaul's committed tree:

- "yaul" becomes "janus" in every path and line: `libyaul/yaul.h` is `libjanus/janus.h`, `YAUL_` is
  `JANUS_`.
- Copyright lines and URLs stay as they were: the credit stays with its authors, and links to
  github.com/yaul-org keep working.
- Not copied: `libyaul/ip/blobs` (the IP.BIN's security and area codes, Sega's: this repository
  never copies them, and the build takes them from the libyaul submodule), `tools/satconv` (GPLv3,
  and the SDK is MIT), libyaul's own README and logo, and the editor file `.projectile`.
- `.rebrand` names the libyaul commit it came from.

## Regenerating it

```
python sdk/rebrand.py sdk/libyaul sdk/janus --force
```

`--force` empties the folder first, and only if it has the `.rebrand` marker; this README is the one
file it keeps. Regenerating throws away any other change made here since, so it is only for starting
over.

A program's CD files are the exception (#495): the files in a `cd/` folder beside a program's `Makefile`
(libyaul-examples' discs) keep their names and bytes, and so do the string literals that name them, since a
name like `yaul_p10.adp` renamed would no longer fit ISO 9660 level 1 and the program asks the disc for those
names. A `cd/` with no `Makefile` beside it, as libyaul's `kernel/fs/cd`, is renamed as everything else.
[`../tests/rebrand_cd.py`](../tests/rebrand_cd.py) checks it.

## What was taken out since

libjanus's page pool (`kernel/mm/pagep`, `mm/pagep.h`) is not here (#783): nothing called it, and memb gives
what it gave: a pool of equal blocks, over the caller's memory or the heap, and contiguous runs of them. A
libyaul program's `pagep_pool_init`, `pagep_pool_hwram_alloc`, `pagep_page_alloc` and `pagep_free` are
`memb_memb_init`, `memb_memb_alloc`, `memb_contiguous_alloc` and `memb_free`; the number of blocks a size
takes is the program's to work out (memb asks nothing of the block's size).

## Bringing in an upstream fix

Run `rebrand.py` on the old and on the new libyaul commit into two folders under `build/`, diff the two
outputs, and apply that diff here, where our own changes may already be. First done in #496 (08-12-2026),
for the 19 commits from 6012f79 to 06cd7d07: each was applied, rewritten or noted, as
[`../../docs/decisions.md`](../../docs/decisions.md) lists, and the commit that took them names each one.
`.rebrand` still names 6012f79: the folder is no longer a pure rebrand of any one commit.

## The other libraries

libbcl, libfiber, libmenu, libmic3d and libtga came with libyaul and are renamed the same way;
`tools/` holds libyaul's host tools (bin2c, bin2o, make-ip, make-iso, make-cue, bcl, update-cdb),
which the SDK's CMake build doesn't use.
