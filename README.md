# One Off Stax

A falling-block puzzle game for the OO-2: a W65C816S at 10.23 MHz running OODOS 2.x, with a 640×480 direct-colour
screen, full-resolution sprites, two SIDs and an ES5503. Ten jobs, each with its own backdrop and song, getting
faster, then endless overtime. Tagline: STACK FAST. Written in C with the OO-2 SDK.

**Status:** B0–B8 built, but for gamepads (B1): the game plays from the keyboard, each job over its own picture and
to its own song, without sound effects. What is next is on the
[STAX board](https://git.tworivers:9443/jeffersonjhunt/-/projects/2).

Esc or P pauses; Q quits, from the title, pause or game over. The rest of the keys are in the spec ("Controls and input").

| Where | What |
| --- | --- |
| [spec.md](spec.md) | the specification |
| [PLAN.md](PLAN.md) | the units of work, B0–B11 (their state is on the board) |
| [CLAUDE.md](CLAUDE.md) | how to work here (for people and agents) |
| [mockups/](mockups/) | every screen, pixel for pixel, with coordinates and colours |
| [art/](art/) | the ten backdrops and the title's |
| [audio/](audio/) | the ten songs (reference renders) and the sixteen effects |
| [tools/](tools/) | the scripts that made all of it |
| [reference/](reference/) | the owner's answers and pointers into the OOCS repos |

Builds with the **OO-2 SDK 0.2.0** (`make OO2SDK=/path/to/oo2-sdk-0.2.0-<platform>`), whose card is OODOS 2.9.
