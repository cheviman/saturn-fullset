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

## Bringing in an upstream fix

Not exercised yet on a real upstream change: run `rebrand.py` on the old and on the new libyaul
commit into two folders under `build/`, diff the two outputs, and apply that diff here, where our
own changes may already be.

## The other libraries

libbcl, libfiber, libmenu, libmic3d and libtga came with libyaul and are renamed the same way;
`tools/` holds libyaul's host tools (bin2c, bin2o, make-ip, make-iso, make-cue, bcl, update-cdb),
which the SDK's CMake build doesn't use.
