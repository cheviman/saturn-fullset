# The documentation site

The SDK's documentation as a site (#662): [getting started](../GETTING_STARTED.md) first, [the manual's
contents](MANUAL.md), a guide for each library, and the reference of every public header from its own comments (#44).
The same run is the check that every public symbol is documented.

## Building it

One command, the same on Windows, Linux and macOS (`py` on Windows, `python3` elsewhere):

```
git submodule update --init sdk/docs/doxygen-awesome-css
python3 sdk/docs/build.py
```

The site is `build/docs/html/index.html`, which opens from the disk. It takes about 15 s. `cmake --build
build/sdk --target janus_docs` runs the same command from the SDK's build, with `--check`, and leaves the site in
`build/sdk/docs/html`. It needs Python 3.8 or later and Doxygen; nothing else (no LaTeX, no Graphviz, no Python packages).

Doxygen: the site is made with **1.18.0**, the release the workflows install. On Windows and Linux, the release's
archive unpacked anywhere is enough (`doxygen-1.18.0.windows.x64.bin.zip`, `doxygen-1.18.0.linux.bin.tar.gz` from
https://github.com/doxygen/doxygen/releases); on macOS, `brew install doxygen`. build.py finds it as `--doxygen PATH`,
then `JANUS_DOXYGEN`, then `doxygen` on PATH, and prints its version first: another version may warn differently. The
oldest it takes is 1.10 (`MARKDOWN_ID_STYLE`).

```
python3 sdk/docs/build.py --check      the same, and exit 1 on any warning (CI's check, #44)
python3 sdk/docs/build.py --control    the check's control
python3 sdk/docs/build.py --headers-from <checkout> --as-if-files
                                       another checkout's headers with this one's pages and Doxyfile; each
                                       header with no @file is given one in its copy, so what its members lack
                                       shows too (the header still counts as a problem)
```

Every warning goes to `build/docs/warnings.txt`, one a line: kind, file and line in the repository, Doxygen's text.

## What is in it

| part | made from |
| --- | --- |
| getting started, the first page | [`sdk/GETTING_STARTED.md`](../GETTING_STARTED.md) |
| the manual's contents | [`MANUAL.md`](MANUAL.md) |
| the guides, one page per library or part | [`guides/`](guides), written to be read first; then the library's own README; then [`sdk/README.md`](../README.md)'s part of it, cut at [`guides.json`](guides.json)'s cuts: how it is checked, and the measurements |
| the samples, one page each | each `README.md` in [`sdk/samples`](../samples), found by the folder |
| layers, a game's structure, the hardware, traps, debugging, porting | the agent skill's [`reference/`](../template/.claude/skills/janus/reference), the same files |
| the reference, one page per library | the headers each library installs (`INSTALL_HEADER_FILES` in its `build-files.mk`), as a program includes them |
| libsgl's SGL exceptions | every comment that starts with `SGL exception` in libsgl's code, where it is and its first sentence |
| `llms.txt`, at the site's root | every page above and every header, one line each: its title, its address and what it holds, for a program that reads the site (https://llmstxt.org) |

A new guide is a file in `guides/`, a page of `guides.json` that names it (`guide`, with `about`, its line in `llms.txt`)
and a link in `MANUAL.md`: a page or a library the manual doesn't name is a warning, so the check fails.

A new sample is a folder of `sdk/samples` with a `CMakeLists.txt`, and its page is the folder's `README.md`: a title, a
paragraph whose first sentence says what it shows (its line in `llms.txt`), and the four sections the check asks for,
*On the screen*, *Building and running*, *What to read* and *On the console* (#1075). It goes in no list but
`MANUAL.md`'s table. The page says what was run and what wasn't: a console nobody ran it on is named so.

Every line of `sdk/README.md` goes to one page: a cut starts a slice at the line that starts with its text, and the
slice runs to the next cut. When the README changes so a cut's text is on no line, or on two, the build stops and says
which; move the cut. A link in a page to a file that is a page goes to that page, a link to a heading to its
section, and any other link to the file on GitHub; a link to a file that doesn't exist is a warning.

## The check (#44)

[`Doxyfile`](Doxyfile) is the site's configuration and the check's, so the site shows what the check passed. A
warning of any kind fails `--check`:

- **undocumented**: a function, macro, type, struct field or enum value of a public header with no comment
  (`WARN_IF_UNDOCUMENTED`, `WARN_IF_UNDOC_ENUM_VAL`);
- **parameters**: a documented function without each `@param`, or `@return` when it returns something
  (`WARN_NO_PARAMDOC`, `WARN_IF_INCOMPLETE_DOC`);
- **link**: a reference to a name Doxygen doesn't know, or a page's link to a file that doesn't exist;
- **no @file**: a public header without a `/** @file */` block. build.py's own rule: Doxygen documents none of the
  functions, macros and types of a header with no such block unless they are in a group, and says nothing about them
  (measured with 1.18.0: a header with a documented and an undocumented function and no @file gives no warning), so
  without this rule a header with no comments at all would pass;
- **manual**: a page of the guides or a library that [`MANUAL.md`](MANUAL.md) doesn't name;
- **sample**: a folder of `sdk/samples` with no page, a page without one of its four sections or with an empty one, a
  command of it that names a file of `sdk/` that doesn't exist, or a call in *What to read* that the sample's own code
  doesn't make;
- **llms.txt**: a page with no file in the site;
- **doxygen**: any other warning (a comment Doxygen can't parse, an unknown command).

Names that start with `_` are the implementation's (`EXCLUDE_SYMBOLS = _*`): neither shown nor checked. `static
inline` functions in a header are its API (`EXTRACT_STATIC`). Two aliases give #44's "the chip it touches and its
cost" a paragraph each: `@chip` and `@cost`.

The control (`--control`) runs the same Doxyfile and rules over four headers it writes, each alone: an undocumented
function, a reference to a name nobody declares and a header with no @file block must each fail, naming what failed;
their twin with everything documented must pass with no warning, or the configuration itself warns. Then the samples'
rule over five folders it writes: a whole page must pass, and no page, a missing section, a command on a file that isn't
there and a call the code doesn't make must each fail.

## The examples (#41)

[`sdk/tests/doc_examples.py`](../tests/doc_examples.py) compiles every C example of the documentation: each
`@code{.c}` block of a public header and each `c` block of `README.md`, `sdk/README.md`, `sdk/GETTING_STARTED.md`,
`sdk/ASSETS.md` and every file `guides.json` names. It needs `sh2eb-elf-gcc` and no build of the SDK, and takes under a minute:

```
python3 sdk/tests/doc_examples.py                   every example; exit 1 when one doesn't compile
python3 sdk/tests/doc_examples.py --only fix16.h    only those whose file:line matches
python3 sdk/tests/doc_examples.py --page FILE.md    that page's alone, while it is written
python3 sdk/tests/doc_examples.py --control         the check's control
```

Each example is one file, with the headers its reader would include, at file scope or as a function's body. It must
declare every name it uses, so it can be pasted: what a call reads gets a short value, and what only the program has
(a loaded picture, a function of the game) is `extern` with a comment that says so. An example that reads a variable
before anything sets it fails too. A block that isn't C (a memory
map, a listing) is a plain `@code`. The headers `satasset` writes for the examples' files have stand-ins in
[`sdk/tests/doc_examples`](../tests/doc_examples).

It proves that an example's names, types and arguments are the library's today. It links nothing and runs nothing:
an example that compiles and does the wrong thing passes. So does an unset object given to a function
that takes a plain pointer, which GCC takes for one that sets it. The control's six wrong examples (a function that
doesn't exist, an argument too many, an undeclared variable, a wrong field, an unset value, an unset object) must
fail and its three right ones pass.

## The front end, and why

Doxygen, because #44 writes Doxygen comments, which clangd shows on hover. On top of its HTML, the stylesheet
[doxygen-awesome-css](https://github.com/jothepro/doxygen-awesome-css) (MIT, a submodule at v2.5.0), and Doxygen's own
tree and search. What comparable SDKs use (looked at on 13-12-2026):

| SDK | generator and front end |
| --- | --- |
| libyaul (Janus's base) | none: a README and the examples |
| Jo Engine (Saturn) | Doxygen's HTML with a stylesheet, header and footer of its own |
| KallistiOS (Dreamcast) | Doxygen's HTML as it comes, with its tree, `WARN_IF_UNDOCUMENTED` on |
| butano (GBA) | Doxygen to XML, then m.css (Python, Jinja2 and Pygments) to HTML |
| libdragon (N64) | Doxygen (`doxygen-public.conf`) beside a site of its own |

Doxygen's HTML with a stylesheet over it, as Jo Engine and KallistiOS do, needs nothing but Doxygen on any platform,
and the search works from files, which GitHub Pages serves. doxygen-awesome-css is that stylesheet already made and
kept up for Doxygen's current versions, so ours is only the pages. m.css gives a nicer page but needs Python packages
installed and follows Doxygen's XML, which changes between versions; Sphinx with Breathe the same, and more. Pinned at a
tag, so a change of its look is a change of this repository.

## Publishing (#662)

[`.github/workflows/docs.yml`](../../.github/workflows/docs.yml) runs `build.py --check` with Doxygen 1.18.0 on every
push and pull request that changes the headers or the pages, and keeps the site as the run's artifact (`docs-site`,
three days). A warning fails the run; the site is still built and kept, and from main still published, so it goes up
while a branch's comments are still being written. It publishes to GitHub Pages from main only when the repository's
Pages source is "GitHub Actions": until the repository is public (#661) it has no Pages and the deploy job is
skipped. Then the source is set once, in Settings > Pages, and nothing in the workflow changes. The SDK's checks
(`sdk/tests/ci_checks.py`) run the same check.
