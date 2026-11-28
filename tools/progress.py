#!/usr/bin/env python3
"""
Report 1:1 decompilation progress from build/SLES_512.27.map.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAP_FILE = ROOT / "build" / "SLES_512.27.map"

# Matches lines like:
#  .text          0x0000000000104150       0x10 build/src/stub_test.o
TEXT_OBJ_RE = re.compile(
    r"^\s*\.text\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)\s+(build/\S+\.o)\s*$"
)


def main() -> int:
    if not MAP_FILE.exists():
        print(f"Error: {MAP_FILE} not found. Run `make build` first.", file=sys.stderr)
        return 1

    src_bytes = 0
    asm_bytes = 0

    for line in MAP_FILE.read_text(errors="replace").splitlines():
        m = TEXT_OBJ_RE.match(line)
        if not m:
            continue
        size = int(m.group(1), 16)
        obj = m.group(2)
        if size == 0:
            continue
        if obj.startswith("build/src/"):
            src_bytes += size
        elif obj.startswith("build/asm/"):
            asm_bytes += size

    total = src_bytes + asm_bytes
    pct = (src_bytes / total * 100.0) if total else 0.0
    print(f"Code (.text) progress: {src_bytes:,} / {total:,} bytes ({pct:.4f}%)")
    print(f"  Decompiled (src/): {src_bytes:,} bytes")
    print(f"  Remaining  (asm/): {asm_bytes:,} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
