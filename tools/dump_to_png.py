# Convert "DUMP x y w h" ... "END" blocks (firmware serial command `dump`, RGB565 hex per row) from a serial log to PNGs.
# Usage: py tools\dump_to_png.py logs\run.log [outprefix]   -> <outprefix>_1.png, _2.png, ... (default: log path)
import struct
import sys
import zlib


def write_png(path, w, h, rows):
    raw = b"".join(b"\x00" + bytes(r) for r in rows)
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def main():
    log = sys.argv[1]
    prefix = sys.argv[2] if len(sys.argv) > 2 else log.rsplit(".", 1)[0]
    lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
    n = 0
    i = 0
    while i < len(lines):
        if lines[i].startswith("DUMP "):
            x, y, w, h = map(int, lines[i].split()[1:5])
            rows = []
            j = i + 1
            block = []
            while j < len(lines) and len(block) < h and not lines[j].startswith("END"):
                ln = lines[j].strip()
                if len(ln) == w * 4 and all(ch in "0123456789abcdef" for ch in ln):
                    block.append(ln)  # other lines are log output of other tasks printed in between
                j += 1
            for ln in block:
                row = bytearray()
                for c in range(w):
                    v = int(ln[c * 4:c * 4 + 4] or "0", 16) if len(ln) >= c * 4 + 4 else 0
                    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
                    row += bytes(((r * 255 + 15) // 31, (g * 255 + 31) // 63, (b * 255 + 15) // 31))
                rows.append(row)
            while len(rows) < h:
                rows.append(bytearray(w * 3))
            n += 1
            out = f"{prefix}_{n}.png"
            write_png(out, w, h, rows)
            print(f"{out}: {w}x{h} at ({x},{y})")
            i = j
        else:
            i += 1
    if not n:
        print("no DUMP block found")


if __name__ == "__main__":
    main()
