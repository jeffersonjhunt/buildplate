"""One Off Stax: the UI sheet, sprite images, font, and sheet.h.

Generates:
  build/STAX.UI    the UI sheet, raw RGB444 rows (640 x SHEET_H words)
  build/STAX.SPR   sixteen 16x16 4-bit sprite images (256 bytes each, 4096 total)
  build/STAX.FNT   the font, 256 characters x 16 bytes (4096 bytes)
  art/ui-sheet.png the sheet as a PNG, to look at
  src/sheet.h      the sheet's coordinates

Everything is drawn by ooe_mock640.py's code so the game and the mockups are one design.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ooe_mock640 as m640
from ooe_mock640 import (q444, hx, block_cells, PIECES, PANEL, WELL, GRIDDOT,
                         LINE, BONE, ORANGE, AMBER, WHITE, C)

OUT = Path("build")
ART = Path("art")
SRC = Path("src")

# ---------------------------------------------------------------- font: 256 glyphs, 8x16, 1-bit packed
def glyph_to_16x16(kind):
    """The 5x7 design at 2x, centred in a 16x16 cell: a list of 16 rows, each 16 bits."""
    g = m640.GLYPHS.get(kind, m640.GLYPHS[" "])
    cell = [[0] * 16 for _ in range(16)]
    ox, oy = 3, 1
    for gy, row in enumerate(g):
        for gx, ch in enumerate(row):
            if ch == "#":
                for dy in range(2):
                    for dx in range(2):
                        cell[oy + gy * 2 + dy][ox + gx * 2 + dx] = 1
    return cell


def row_to_byte(row16, half):
    """One 8-pixel half of a 16-pixel row, as a byte (bit 7 = leftmost)."""
    off = 0 if half == 0 else 8
    b = 0
    for i in range(8):
        if row16[off + i]:
            b |= 0x80 >> i
    return b


def make_font():
    """256 glyphs x 16 bytes. Left halves at codes 32-126, right halves at 160-254."""
    out = bytearray(256 * 16)
    for code in range(256):
        ch = chr(code - 128) if code >= 128 else chr(code)
        cell = glyph_to_16x16(ch)
        half = 0 if code < 128 else 1
        for row in range(16):
            out[code * 16 + row] = row_to_byte(cell[row], half)
    return bytes(out)


# ---------------------------------------------------------------- sprites: 16 x 16x16 4-bit
PIECE_ORDER = ["I", "O", "T", "S", "Z", "J", "L"]
GHOST_IDX = 7


def make_sprites():
    """16 images, each 128 bytes of 4-bit pixels on a 256-byte boundary (256 bytes total each).
    0-6: pieces, 7: ghost, 8-15: blank."""
    out = bytearray(16 * 256)
    for pi, kind in enumerate(PIECE_ORDER):
        cells = block_cells(kind)
        colmap = {}
        idx = 1
        for r in range(16):
            for c in range(16):
                px = cells[r][c]
                if px is None:
                    continue
                if px not in colmap:
                    colmap[px] = idx
                    idx += 1
                v = colmap[px]
                byte_off = pi * 256 + r * 8 + (c // 2)
                bit_off = 4 if c % 2 == 0 else 0
                out[byte_off] |= v << bit_off
    ghost = block_cells("T", ghost=True)
    for r in range(16):
        for c in range(16):
            px = ghost[r][c]
            if px is not None:
                byte_off = GHOST_IDX * 256 + r * 8 + (c // 2)
                bit_off = 4 if c % 2 == 0 else 0
                out[byte_off] |= 1 << bit_off
    return bytes(out)


def sprite_palette(kind):
    """The 16-colour palette group for a piece: 0 transparent, 1-7 the block's colours."""
    cells = block_cells(kind)
    cols = []
    for r in range(16):
        for c in range(16):
            px = cells[r][c]
            if px is not None and px not in cols:
                cols.append(px)
    pal = [0] * 16
    for i, c in enumerate(cols[:15]):
        pal[i + 1] = c
    return pal


# ---------------------------------------------------------------- UI sheet: 640 x H RGB444
SHEET_H = 180


def make_sheet():
    """The UI sheet as a list of rows, each 640 RGB444 words."""
    from PIL import Image, ImageDraw
    img = Image.new("RGB", (640, SHEET_H), (0, 0, 0))
    d = ImageDraw.Draw(img)

    # row 0: 12 block cells, 16x16 each (I, O, T, S, Z, J, L, grey, flash, empty, sliver, blank)
    for i, kind in enumerate(PIECE_ORDER):
        m640.block(img, i * 16, 0, kind)
    # grey block (game over)
    grey_cells = block_cells("T")
    for r in range(16):
        for c in range(16):
            px = grey_cells[r][c]
            if px:
                g = int(px[0] * 0.3 + px[1] * 0.59 + px[2] * 0.11) * 0.55
                img.putpixel((7 * 16 + c, r), (int(g), int(g), int(g)))
    # flash cell
    d.rectangle([8 * 16, 0, 8 * 16 + 15, 15], fill=WHITE)
    # empty well cell
    m640.well_cell(img, 9 * 16, 0)
    # hidden-sliver cell (top of well: panel colour)
    m640.well_cell(img, 10 * 16, 0, top=True)
    # 11th: blank (used for padding)

    # row 1: empty well row (160x16)
    for c in range(10):
        m640.well_cell(img, c * 16, 16)

    # row 2-3: panel corners (8x8), four of each colour used
    # the panel uses LINE for its outline, PANEL for its fill
    for i, col in enumerate([LINE, PANEL]):
        d.rectangle([i * 8, 32, i * 8 + 7, 39], fill=col)

    # row 4: the OO-2 plate, 24 px (header size)
    m640.plate(img, 0, 48, 24)

    # row 4 (continued): ONE OFF STAX at 2x (header name)
    m640.text(img, 32, 48, m640.NAME, BONE)

    # row 5: the OO-2 plate, 48 px (title size)
    m640.plate(img, 0, 64, 48)

    # row 5-6: ONE OFF at 3x, STAX at 8x with shadow (title)
    m640.text(img, 56, 64, "ONE OFF", BONE, scale=3)
    m640.text(img, 56, 96, "STAX", AMBER, scale=8, shadow=ORANGE)

    # row 7: the two stamps
    m640.stamp(img, 0, 160, "STACK FAST")
    m640.stamp(img, 200, 160, "NEW HI SHIFT")

    # save the PNG
    ART.mkdir(exist_ok=True)
    img.save(ART / "ui-sheet.png")

    # convert to RGB444 rows
    px = img.load()
    rows = []
    for y in range(SHEET_H):
        row = []
        for x in range(640):
            r, g, b = px[x, y]
            w = ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4)
            row.append(w)
        rows.append(row)
    return rows


def write_ui(rows):
    """Raw RGB444 rows, each pixel a little-endian 16-bit word."""
    out = OUT / "STAX.UI"
    with open(out, "wb") as f:
        for row in rows:
            for w in row:
                f.write(struct.pack("<H", w))


# ---------------------------------------------------------------- sheet.h
def write_sheet_h():
    lines = [
        "/* sheet.h: the UI sheet's coordinates, generated by tools/mkuisheet.py. */",
        "#ifndef STAX_SHEET_H",
        "#define STAX_SHEET_H",
        "",
        "#define SHEET_W  640u",
        "#define SHEET_H  %du" % SHEET_H,
        "",
        "/* block cells, row 0, 16x16 each */",
    ]
    for i, kind in enumerate(PIECE_ORDER):
        lines.append("#define CELL_%s  %du" % (kind, i * 16))
    lines.append("#define CELL_GREY   %du" % (7 * 16))
    lines.append("#define CELL_FLASH  %du" % (8 * 16))
    lines.append("#define CELL_EMPTY  %du" % (9 * 16))
    lines.append("#define CELL_SLIVER %du" % (10 * 16))
    lines.append("")
    lines.append("/* empty well row, row 1 */")
    lines.append("#define WELL_ROW_X  0u")
    lines.append("#define WELL_ROW_Y  16u")
    lines.append("#define WELL_ROW_W  160u")
    lines.append("#define WELL_ROW_H  16u")
    lines.append("")
    lines.append("/* panel corners, row 2 */")
    lines.append("#define CORNER_LINE_X 0u")
    lines.append("#define CORNER_LINE_Y 32u")
    lines.append("#define CORNER_PAN_X  8u")
    lines.append("#define CORNER_PAN_Y  32u")
    lines.append("")
    lines.append("/* OO-2 plate, 24 px (header) */")
    lines.append("#define PLATE24_X  0u")
    lines.append("#define PLATE24_Y  48u")
    lines.append("#define PLATE24_W  24u")
    lines.append("#define PLATE24_H  24u")
    lines.append("")
    lines.append("/* ONE OFF STAX at 2x (header name) */")
    lines.append("#define NAME_X  32u")
    lines.append("#define NAME_Y  48u")
    lines.append("#define NAME_W  %du" % (len(m640.NAME) * 8 * 2))
    lines.append("#define NAME_H  16u")
    lines.append("")
    lines.append("/* OO-2 plate, 48 px (title) */")
    lines.append("#define PLATE48_X  0u")
    lines.append("#define PLATE48_Y  64u")
    lines.append("#define PLATE48_W  48u")
    lines.append("#define PLATE48_H  48u")
    lines.append("")
    lines.append("/* ONE OFF at 3x (title) */")
    lines.append("#define TITLE_ONEOFF_X  56u")
    lines.append("#define TITLE_ONEOFF_Y  64u")
    lines.append("#define TITLE_ONEOFF_W  %du" % (len("ONE OFF") * 8 * 3))
    lines.append("#define TITLE_ONEOFF_H  %du" % (7 * 3))
    lines.append("")
    lines.append("/* STAX at 8x with shadow (title) */")
    lines.append("#define TITLE_STAX_X  56u")
    lines.append("#define TITLE_STAX_Y  96u")
    lines.append("#define TITLE_STAX_W  %du" % (len("STAX") * 8 * 8))
    lines.append("#define TITLE_STAX_H  %du" % (7 * 8))
    lines.append("")
    lines.append("/* stamps */")
    lines.append("#define STAMP_FAST_X  0u")
    lines.append("#define STAMP_FAST_Y  160u")
    lines.append("#define STAMP_FAST_W  200u")
    lines.append("#define STAMP_FAST_H  20u")
    lines.append("")
    lines.append("#define STAMP_HI_X  200u")
    lines.append("#define STAMP_HI_Y  160u")
    lines.append("#define STAMP_HI_W  200u")
    lines.append("#define STAMP_HI_H  20u")
    lines.append("")
    lines.append("#endif")
    lines.append("")
    SRC.mkdir(exist_ok=True)
    (SRC / "sheet.h").write_text("\n".join(lines))


# ---------------------------------------------------------------- main
def main():
    OUT.mkdir(exist_ok=True)

    print("font...")
    fnt = make_font()
    (OUT / "STAX.FNT").write_bytes(fnt)
    print("  %d bytes" % len(fnt))

    print("sprites...")
    spr = make_sprites()
    (OUT / "STAX.SPR").write_bytes(spr)
    print("  %d bytes" % len(spr))

    print("sheet...")
    rows = make_sheet()
    write_ui(rows)
    print("  %d x %d" % (640, SHEET_H))

    print("sheet.h...")
    write_sheet_h()
    print("done")


if __name__ == "__main__":
    main()
