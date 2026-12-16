#!/usr/bin/env python3
"""Convert the supplied 1536x1024 RGBA PNG to a 384x256 RGB888 asset.

Uses only Python's standard library. This is an offline asset preparation tool,
not a PNG decoder in the freestanding kernel. No artwork is synthesized.
"""
import struct
import sys
import zlib
from pathlib import Path


def decode(path):
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, compressed, header, ended = 8, bytearray(), None, False
    while pos + 12 <= len(data):
        length = struct.unpack_from(">I", data, pos)[0]
        if length > len(data) - pos - 12:
            raise ValueError("truncated PNG chunk")
        kind = data[pos + 4:pos + 8]
        payload = data[pos + 8:pos + 8 + length]
        checksum = struct.unpack_from(">I", data, pos + 8 + length)[0]
        if zlib.crc32(kind + payload) & 0xffffffff != checksum:
            raise ValueError("invalid PNG checksum")
        pos += 12 + length
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", payload)
        elif kind == b"IDAT":
            compressed.extend(payload)
        elif kind == b"IEND":
            ended = True
            break
    if header != (1536, 1024, 8, 6, 0, 0, 0) or not ended:
        raise ValueError("expected the supplied 1536x1024 non-interlaced RGBA PNG")
    width, height = header[:2]
    stride = width * 4
    raw = zlib.decompress(compressed)
    if len(raw) != height * (stride + 1):
        raise ValueError("invalid PNG data length")
    previous = bytearray(stride)
    rows = []
    for y in range(height):
        start = y * (stride + 1)
        filt = raw[start]
        current = bytearray(raw[start + 1:start + 1 + stride])
        if filt > 4:
            raise ValueError("unsupported PNG filter")
        for x in range(stride):
            a = current[x - 4] if x >= 4 else 0
            b = previous[x]
            c = previous[x - 4] if x >= 4 else 0
            if filt == 1:
                predictor = a
            elif filt == 2:
                predictor = b
            elif filt == 3:
                predictor = (a + b) // 2
            elif filt == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                predictor = a if pa <= pb and pa <= pc else b if pb <= pc else c
            else:
                predictor = 0
            current[x] = (current[x] + predictor) & 255
        rows.append(current)
        previous = current
    return rows


def prepare(rows):
    out = bytearray()
    for y in range(0, 1024, 4):
        for x in range(0, 1536, 4):
            totals = [0, 0, 0]
            for row in rows[y:y + 4]:
                for k in range(x * 4, (x + 4) * 4, 4):
                    for c in range(3):
                        totals[c] += row[k + c] * row[k + 3]
            # Composite against pure black and average the 4x4 pixels.
            out.extend((v + 2040) // 4080 for v in totals)
    return out


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: prepare_boot_logo.py INPUT.png OUTPUT.rgb")
    result = prepare(decode(sys.argv[1]))
    out = Path(sys.argv[2])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(result)


if __name__ == "__main__":
    main()
