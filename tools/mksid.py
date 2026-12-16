#!/usr/bin/env python3
"""Make the ten jobs' tunes, build/sid/JOB01.SID-JOB10.SID, from tools/stax_album.py: standard .sid files (PSID) for
two 8580s, the second at $D420, timed at 60 play calls a second.

A song's register writes come from sidtrack.play(), frame by frame. They are packed into the tokens player/player.s
reads (its head says what they are): each group of registers is a stream of frames, and a run of tokens that has been
written out before, by any group, is a copy of it. At its end a song goes on from the end of its intro.

Beside each tune goes JOBnn.REG, what the tune's test (test/sidtest.c) compares with: the same frames, not packed; and
regs/JOBnn.REG, the registers they leave, for the test on the card (test/staxsid.c).

    OO2SDK=... python3 -I tools/mksid.py
"""
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import sidtrack  # noqa: E402
import stax_album  # noqa: E402

ROOT = HERE.parent
OUT = ROOT / "build" / "sid"
LOAD = 0x1000
# The last address a tune may reach: above it a C64, and a player that is true to one, has its BASIC ROM.
TOP = 0x9FFF

# The register groups: the first register from $D400, and how many. A voice is one; a chip's filter and volume another.
GROUPS = [(chip + 7 * v, 7) for chip in (0, 0x20) for v in range(3)] + [(chip + 0x15, 4) for chip in (0, 0x20)]

# A voice's registers, from its first.
CTRL, AD, SR = 4, 5, 6
GATE = 1


def changes(song):
    """sidtrack's writes that change a register: a list a frame of (register from $D400, value), in its order."""
    now = {}
    out = []
    for writes in sidtrack.play(song):
        frame = []
        for chip, reg, val in writes:
            r = chip * 0x20 + reg
            if now.get(r, 0) != val:
                now[r] = val
                frame.append((r, val))
        out.append(frame)
    return out


def step_frame(song, step):
    """The frame a 16th starts at, as sidtrack's play() has it. (No section starts on a swung 16th.)"""
    return int(round(step * 900.0 / song.bpm)) + 3


def loop_frames(song):
    """(L, E): after frame E-1 comes frame L again. They are two frames before the intro's end and the song's, for a
    note's hard restart starts two frames before the note."""
    intro = 0
    for sec in song.sections:
        if not sec["name"].startswith("intro"):
            break
        intro += sec["bars"]
    total = sum(sec["bars"] for sec in song.sections)
    if not 0 < intro < total:
        raise SystemExit(f"mksid: {song.title}: no intro to loop after")
    return step_frame(song, intro * 16) - 2, step_frame(song, total * 16) - 2


def state_after(frames, n):
    """Every register after the first n frames."""
    now = {}
    for frame in frames[:n]:
        now.update(frame)
    return now


def back_to(frames, loop, end):
    """The writes that stand for frame `loop` when it comes after frame end-1."""
    was, to = state_after(frames, end), state_after(frames, loop + 1)
    out = []
    for r in sorted(set(was) | set(to)):
        val = to.get(r, 0)
        voice_reg = r % 0x20 % 7 if r % 0x20 < 21 else None
        if voice_reg == CTRL and val & GATE and not was.get(r, 0) & GATE:
            val &= ~GATE            # a note of the intro's, all but over: not struck again
        if was.get(r, 0) != val:
            out.append((r, val))
    return out


def token(writes):
    """A group's writes in one frame, the registers numbered from its first."""
    regs = [r for r, _ in writes]
    # Only the control's place among the envelope's matters: the rest may go in the registers' order.
    strict = [r for r in regs if r in (CTRL, AD, SR)]
    if len(set(regs)) == len(regs) and (CTRL not in strict or strict[0] == CTRL):
        writes = sorted(writes)
        return bytes([sum(1 << r for r, _ in writes)] + [v for _, v in writes])
    return bytes([0xFE, len(writes)] + [b for w in writes for b in w])


def tokens(frames):
    """A group's frames as tokens, the ones with no write run together."""
    out, idle = [], 0
    for writes in frames + [None]:
        if writes == []:
            idle += 1
            continue
        while idle:
            n = min(idle, 64)
            out.append(bytes([0x7F + n]))
            idle -= n
        if writes is not None:
            out.append(token(writes))
    return out


class Packer:
    """The streams' bytes, and where each token written out in full is."""
    LONGEST = 62

    def __init__(self, at):
        self.at = at                # the address of data[0]
        self.data = bytearray()
        self.full = []              # (token, address), in the order they lie; None where a run of them breaks
        self.where = {}             # token -> its places in full

    def address(self):
        return self.at + len(self.data)

    def put(self, toks):
        i = 0
        while i < len(toks):
            best, size, src = 0, 0, None
            for p in self.where.get(toks[i], ()):
                n = bytes_ = 0
                while n < self.LONGEST and i + n < len(toks) and p + n < len(self.full) and self.full[p + n] \
                        and self.full[p + n][0] == toks[i + n]:
                    bytes_ += len(toks[i + n])
                    n += 1
                if bytes_ > size:
                    best, size, src = n, bytes_, self.full[p][1]
            if size > 3:
                self.data += struct.pack("<BH", 0xBF + best, src)
                self.full.append(None)
                i += best
                continue
            self.where.setdefault(toks[i], []).append(len(self.full))
            self.full.append((toks[i], self.address()))
            self.data += toks[i]
            i += 1

    def jump(self, to):
        self.data += struct.pack("<BH", 0xFF, to)
        self.full.append(None)


def pack(frames, loop, end, at):
    """The song's data for player.s: the streams' starts, the groups' bases, the streams."""
    again = back_to(frames, loop, end)
    n = len(GROUPS)
    p = Packer(at + 3 * n)
    starts = []
    for base, size in GROUPS:
        mine = [[(r - base, v) for r, v in f if base <= r < base + size] for f in frames[:end] + [again]]
        starts.append(p.address())
        p.put(tokens(mine[:loop + 1]))
        p.full.append(None)
        loop_at = p.address()
        p.put(tokens(mine[loop + 1:end + 1]))
        p.jump(loop_at)
    return bytes([a & 255 for a in starts] + [a >> 8 for a in starts] + [b for b, _ in GROUPS]) + bytes(p.data)


def header(title):
    """A PSID's, version 3: the one that names a second SID."""
    text = [s.encode("latin-1").ljust(32, b"\0") for s in (title, "One Off Endeavors", "2026 One Off Stax")]
    ntsc, mos8580 = 2, 2
    flags = ntsc << 2 | mos8580 << 4 | mos8580 << 6
    return struct.pack(">4sHHHHHHHI", b"PSID", 3, 0x7C, 0, LOAD, LOAD + 3, 1, 1, 1) + b"".join(text) + \
        struct.pack(">HBBBB", flags, 0, 0, 0x42, 0)


def reg_file(frames, loop, end):
    """JOBnn.REG: "L E N", then a frame a line, "register value" in hex for each write that changes one. N frames: the
    last is the one that stands for frame L the second time."""
    lines = [f"{loop} {end} {end + 1}"]
    for f in frames[:end] + [back_to(frames, loop, end)]:
        lines.append(" ".join(f"{r:02X} {v:02X}" for r, v in f))
    return "\n".join(lines) + "\n"


def registers(frames, loop, end):
    """regs/JOBnn.REG, for the test on the card (test/staxsid.c): records of 50 bytes, as SOP_SIDREGS gives both SIDs'
    registers. First L and E as words; then the registers after each of reg_file's frames."""
    out = bytearray(struct.pack("<HH", loop, end).ljust(50, b"\0"))
    now = [0] * 0x40
    for f in frames[:end] + [back_to(frames, loop, end)]:
        for r, v in f:
            now[r] = v
        out += bytes(now[:25] + now[0x20:0x20 + 25])
    return bytes(out)


def assemble():
    sdk = os.environ.get("OO2SDK")
    if not sdk:
        raise SystemExit("mksid: set OO2SDK to the SDK's folder; docs/BUILD.md")
    obj, out = OUT / "player.o", OUT / "player.bin"
    subprocess.run([f"{sdk}/bin/ca65", "-D", f"NGROUPS={len(GROUPS)}", "-o", obj, ROOT / "player/player.s"], check=True)
    subprocess.run([f"{sdk}/bin/ld65", "-C", ROOT / "player/player.cfg", "-o", out, obj], check=True)
    return out.read_bytes()


def main():
    (OUT / "regs").mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.SID"):       # a song no longer made must not stay: the bundle takes them all
        old.unlink()
    player = assemble()
    for song in stax_album.SONGS:
        frames = changes(song)
        loop, end = loop_frames(song)
        body = player + pack(frames, loop, end, LOAD + len(player))
        if LOAD + len(body) - 1 > TOP:
            raise SystemExit(f"mksid: {song.title}: {len(body)} bytes is too long a tune")
        name = f"JOB{song.job:02d}"
        (OUT / f"{name}.SID").write_bytes(header(song.title) + struct.pack("<H", LOAD) + body)
        (OUT / f"{name}.REG").write_text(reg_file(frames, loop, end))
        (OUT / "regs" / f"{name}.REG").write_bytes(registers(frames, loop, end))
        print(f"build/sid/{name}.SID: {song.title}, {end / 60:.1f} s, then from {loop / 60:.1f} s; {len(body)} bytes")
    # A tune that goes wrong, for the game's test: its play routine jams the 6510 (opcode $02) at the first call.
    (OUT / "regs" / "JAM.SID").write_bytes(header("Jam") + struct.pack("<H", LOAD) + bytes([0x60, 0, 0, 0x02]))


if __name__ == "__main__":
    main()
