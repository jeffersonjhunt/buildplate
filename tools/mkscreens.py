#!/usr/bin/env python3
"""Make the game's full screens, in build/scr/, from the masters in art/backdrops/ and the mockups' own code:

  TITLE.SCR              the title's picture at full brightness, with its plate, its stamp and the menu's empty panel
  CARD01.SCR-CARD10.SCR  each job's picture at full brightness, with the job card's band
  BG01.SCR-BG10.SCR      each job's picture at play brightness (75%), for behind the play screen

Each is 640x480 RGB444 words, little-endian, row after row with no header, as vid_fload puts them into a surface.

    python3 -I tools/mkscreens.py
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import mkreference as ref  # noqa: E402
import ooe_mock640 as m  # noqa: E402

ROOT = HERE.parent
OUT = ROOT / "build" / "scr"


def write(name, img):
    """An RGB444 picture (every channel a multiple of 17) as $0RGB words."""
    a = np.asarray(img.convert("RGB"), dtype=np.uint16)
    if a.shape != (480, 640, 3) or (a % 17).any():
        raise SystemExit(f"mkscreens: {name}: not a 640x480 RGB444 picture")
    a = a // 17
    words = (a[..., 0] << 8 | a[..., 1] << 4 | a[..., 2]).astype("<u2")
    if len(np.unique(words)) < 4:
        raise SystemExit(f"mkscreens: {name}: hardly a picture: {len(np.unique(words))} colours")
    (OUT / name).write_bytes(words.tobytes())


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.SCR"):       # a screen no longer made must not stay: the bundle takes them all
        old.unlink()
    art = ROOT / "art" / "backdrops"
    title = Image.open(art / "title-grid-horizon.png").convert("RGB")
    write("TITLE.SCR", m.to444(m.title_plate(title)))
    for job, (name, _) in enumerate(ref.JOBS, 1):
        master = Image.open(art / f"job{job:02d}-{name}.png").convert("RGB")
        write(f"CARD{job:02d}.SCR", ref.job_card(master, job))
        write(f"BG{job:02d}.SCR", m.to444(m.dim(master)))
    print(f"build/scr/: the title and {len(ref.JOBS)} jobs' cards and backdrops")


if __name__ == "__main__":
    main()
