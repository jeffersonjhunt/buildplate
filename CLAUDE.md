# One Off Stax — working here

A falling-block game for the OO-2 under OODOS 2.x, `STAX`, written in C with the OO-2 SDK. The spec is
[spec.md](spec.md), the units of work are [PLAN.md](PLAN.md), the screens are [mockups/](mockups/). The work itself is
tracked in Gitea (below). Start with the spec, then oocs's `docs/oo2-development.md` and the OODOS 2.x Programmer's Guide.

## Where things are

- **This repo:** `stax` in the workspace (`/home/codemonkey/workspace/stax` in the container,
  `/Users/jhunt/Source/Edda/games/stax` on the Mac). Origin: the Gitea server,
  `ssh://git@git.tworivers:2222/jeffersonjhunt/stax.git` (web <https://git.tworivers:9443>). GitHub and
  CodeCommit are only ever mirrors, never the origin.
- **The OO-2 SDK** is the toolchain: oocc (`cl65 -t oodos`), `os.h` and `os.lib`, the emulator and the
  `oo2-mkcard`, `oo2-run` and `oo2-test` tools, in one download (oocs `docs/oo2-development.md`). The Makefile names
  it by `OO2SDK` and calls its tools by full path; the version is pinned in the README. Build nothing from the OOCS
  repos' sources. Where it is, how to get it, and the `OO2SDK` convention: [docs/BUILD.md](docs/BUILD.md).
- **The OOCS repos** beside this one in the workspace (`../oocs`, `../oodos`, `../oo-2`, `../oocc`, `../ooe-6502`)
  are for reading: oodos's `docs/oodos2-programmers-guide/` and `test/oo2/progs/`, oo-2's `hw/design.md` ("Video",
  "Sound"), oocc's `doc/oodos.md`, oocs's `examples/starter`. Read them at their `main` (fetch first). Never commit
  to them from here.
- **The model to copy:** oocs's `examples/starter` (its Makefile and `oo2-test` script).
- **If the game needs something OODOS doesn't have,** write a request (what, why, what the game does without it),
  put it in `reference/`, and stop for the owner. Don't patch an OOCS repo from this one.

## Where work is tracked

- **In Gitea, not in this repo,** by the process in oocs's `AGENTS.md` ("Where work is tracked"): plans, the owner's
  decisions (quoted, with the date), reviews and the backlog are issues in
  [stax](https://git.tworivers:9443/jeffersonjhunt/stax/issues), on the
  [STAX board](https://git.tworivers:9443/jeffersonjhunt/-/projects/2): Backlog, Next, In progress, Waiting on owner,
  Ready to merge, Done. An issue names what it waits on (its dependencies) and its milestone.
- Each unit of [PLAN.md](PLAN.md) has an issue. PLAN.md says what a unit is; the issue says where it stands.
- A pull request says `Closes #<issue>`. The owner merges it.
- Agents push and comment as their own Gitea accounts, never with the owner's key.

## How to work

- **One worktree a unit:** `stax.worktrees/<unit>` (a sibling of this repo, at
  `/home/codemonkey/workspace/stax.worktrees/<unit>`) on a branch `feat/<unit>` (`feat/b0-scaffold`, ...).
  Never work on `main`. The owner merges.
- **Generated assets are made by `tools/`,** never edited by hand: change the script and run it again. The mockups
  are generated too (`tools/ooe_mock640.py`); the game's drawing must stay the same design, so draw the UI sheet
  from the same code.
- **Large files:** the songs' reference renders are MP3s; don't commit WAV renders of the songs, `.SCR` screens or
  build output (they are rebuilt). Effect WAVs are small and stay.
- **Python** for tools: run as `python3 -I`; their requirements are in `tools/requirements.txt`.
- **No Digital Research text or code**, no trademarked names or art, and every tune, picture and sound original.

## SDLC

The lifecycle is the **`sdlc` skill** (`code-monkeys/007/skills/sdlc`). Each unit of [PLAN.md](PLAN.md) is tier
`undeployed`: it builds files verified in the emulator and ships nothing to a runtime.
The campaign's own state (its survey) is in `.sdlc/campaign.json`; a unit's state is `.sdlc-state.json` at its
worktree's root (gitignored).

<!-- sdlc:begin -->
release.merge_by: host
verify.require_negative: true
<!-- sdlc:end -->

Both are the skill's defaults, pinned so a change to the defaults can't move this project.

### What `verify` means here

- **The emulator is the target.** A test that doesn't boot OODOS in the emulator and run the game proves the
  engine, not the game. Both are needed.
- **Prove each check can fail** while verifying: plant the fault (a wrong pixel in the sheet, a changed note, a
  broken kick entry), see the test catch it, then take the fault out. Don't commit must-fail cases or pinned
  sizes, counts or times (the OOCS testing rules); a measurement is reported.
- **A pixel test that compares nothing fails.** Check the region's size and that it isn't all one colour.
- **Build from clean** (`make clean test`) before claiming a unit: the tools' outputs and the card are in
  `build/`, and a stale file passes tests it shouldn't.
- **Worktrees omit gitignored files.** If a test skips there for want of one, that is a failure to report, not a
  pass.
- **On any test failure: stop,** write down what failed and the fix you propose, and ask before changing code or
  tests.
