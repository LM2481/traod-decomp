#!/usr/bin/env python3
"""
Extract Core Design's AMX / script native function table from .data
and merge unique symbols into config/pal/symbol_addrs.txt.
"""

from __future__ import annotations

import re
import struct
from pathlib import Path
from typing import Dict, List, Tuple

ROOT = Path(__file__).resolve().parent.parent
EXPECTED_ELF = ROOT / "expected" / "SLES_512.27"
SYM_FILE = ROOT / "config" / "pal" / "symbol_addrs.txt"

SYM_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*0x([0-9A-Fa-f]+)\s*;")
IDENT_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


def vram_to_off(v: int) -> int | None:
    if 0x003A3C00 <= v < 0x004094F0:
        return v - 0x003A3C00 + 0x2A4C00
    if 0x00409500 <= v < 0x004146B8:
        return v - 0x00409500 + 0x30A500
    if 0x00414880 <= v < 0x00418328:
        return v - 0x00414880 + 0x315880
    return None


def get_str(data: bytes, v: int) -> str | None:
    off = vram_to_off(v)
    if off is None:
        return None
    end = data.find(b"\x00", off, off + 64)
    if end == -1 or end == off:
        return None
    raw = data[off:end]
    if all(0x20 <= b <= 0x7E for b in raw):
        return raw.decode("ascii")
    return None


def main() -> None:
    data = EXPECTED_ELF.read_bytes()

    existing_by_addr: Dict[int, str] = {}
    existing_names: set[str] = set()
    for line in SYM_FILE.read_text().splitlines():
        m = SYM_RE.match(line.strip())
        if m:
            name, addr = m.group(1), int(m.group(2), 16)
            existing_by_addr[addr] = name
            existing_names.add(name)

    amx_entries: List[Tuple[int, str]] = []
    for off in range(0x2A4C00, 0x30A4F0 - 8, 4):
        w0, w1 = struct.unpack_from("<II", data, off)
        if 0x00100000 <= w1 < 0x002321AC and (w1 & 3) == 0:
            s = get_str(data, w0)
            if s and len(s) >= 4 and IDENT_RE.match(s):
                if w1 not in existing_by_addr and s not in existing_names:
                    existing_by_addr[w1] = s
                    existing_names.add(s)
                    amx_entries.append((w1, s))

    amx_entries.sort()
    with SYM_FILE.open("a") as f:
        f.write("\n// Core Design AMX / script native functions (from .data binding table)\n")
        for addr, name in amx_entries:
            f.write(f"amx_{name} = 0x{addr:08X}; // type:func\n" if name in {"main", "abort"} else f"{name} = 0x{addr:08X}; // type:func\n")

    print(f"Added {len(amx_entries)} new Core Design AMX/script symbols (total: {len(existing_by_addr)}).")


if __name__ == "__main__":
    main()
