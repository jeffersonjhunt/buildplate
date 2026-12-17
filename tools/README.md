# tools

The scripts that make every picture and sound in this repo, and (from unit B2 on) those the build adds. Python 3,
run as `python3 -I`; `pip install -r tools/requirements.txt` (Pillow, NumPy, pyresidfp). Everything is seeded, so a
run rebuilds the same bytes.

```
python3 -I tools/mkreference.py           # art/backdrops/, mockups/png/, audio/sfx/
python3 -I tools/mkreference.py --songs   # and audio/songs/ (needs ffmpeg)
```

| Script | Makes |
| --- | --- |
| `mkreference.py` | runs the others into the repo's folders; the job card |
| `ooe_mock640.py` | the design: palette, the 5×7 face, the livery's plate (`plate`, from `art/livery/`), the blocks (`block_cells`, 16×16), panels, every screen, five backdrops, `to444` (RGB444 with 4×4 ordered dither) |
| `ooe_mock.py` | the first draft at 320×240; still the source of the glyphs, piece shapes, noise and dither helpers that `ooe_mock640.py` imports |
| `stax_backdrops.py` | the other five backdrops (shipyard, ice planet, twin suns, neon city, black hole) |
| `sidtrack.py` | the two-SID tracker: `play(song)` returns every 1/60 s frame's SID register writes; `render()` plays them through two reSIDfp 8580s |
| `stax_album.py` | the ten songs, as data for `sidtrack.py` |
| `stax_music.py` | job 1's theme melody (`MEL_A`, `MEL_B`), which `stax_album.py` uses; also the first draft's tracker |
| `stax_sfx.py` | the sixteen effects as samples for the sound card's bank |

The build runs these itself:

| Script | Makes |
| --- | --- |
| `mkuisheet.py` | the UI sheet, the font, the sprite images, and the headers that go with them |
| `mkscreens.py` | the `.SCR` screens: the title, the ten job cards, the ten backdrops behind play |
| `mksid.py` | `JOB01.SID` to `JOB10.SID`, from `stax_album.py`, with the play routine in `player/`; and what their tests compare them with |
| `mkbank.py` | `STAX.SFX`, the sound card's bank, from `audio/sfx/`, and `src/sfx.h`, the effects' numbers |
| `gentables.py` | `engine/gravity.h`, the jobs' speeds (run by hand; the header is committed) |
| `songlevels.py` | `src/songlevel.h`, the level each song is mixed at, so that they are as loud as each other (run by hand, with pyresidfp, when a song changes; the header is committed) |
| `jobplan.c` | `make jobplan`: the keys in `test/job.test` that clear job 1's ten lines, and the effects they should start |

`sidtrack.play()` is the golden reference for the music: the `.sid` files must produce the same SID registers, frame
for frame (`make sidtest`). Only a render needs `pyresidfp`; the build does not.
