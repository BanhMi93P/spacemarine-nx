#!/usr/bin/env python3
"""Patch Switch NACP title and author fields to valid UTF-8 from a UTF-8 metadata file."""
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <nacp_path> <meta_utf8_txt_path>", file=sys.stderr)
        return 2

    nacp_path = Path(sys.argv[1])
    meta_path = Path(sys.argv[2])

    lines = meta_path.read_text(encoding="utf-8").splitlines()
    if len(lines) < 2:
        raise ValueError(f"Expected 2 lines (title, author) in {meta_path}, got {len(lines)}")
    title, author = lines[0], lines[1]

    title_utf8 = title.encode("utf-8")
    author_utf8 = author.encode("utf-8")
    if len(title_utf8) > 511:
        raise ValueError(f"UTF-8 title exceeds 511 bytes: {len(title_utf8)}")
    if len(author_utf8) > 255:
        raise ValueError(f"UTF-8 author exceeds 255 bytes: {len(author_utf8)}")

    title_field = title_utf8.ljust(0x200, b"\x00")
    author_field = author_utf8.ljust(0x100, b"\x00")

    data = bytearray(nacp_path.read_bytes())
    if len(data) != 16384:
        raise ValueError(f"Expected 16384-byte NACP at {nacp_path}, got {len(data)}")

    patched = 0
    for i in range(16):
        base = i * 0x300
        if i == 0 or any(data[base : base + 0x300]):
            data[base : base + 0x200] = title_field
            data[base + 0x200 : base + 0x300] = author_field
            patched += 1

    nacp_path.write_bytes(bytes(data))
    print(f"fix_nacp_utf8: patched {patched} entries in {nacp_path} (author={author_utf8.hex('-')})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
