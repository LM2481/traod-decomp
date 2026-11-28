#!/usr/bin/env python3
"""
Phase 4 Function & String Cross-Reference Analyzer for SLES_512.27.

Scans asm/main.s and expected/SLES_512.27 to identify:
1. Smallest leaf functions (ideal first targets for 1:1 C/C++ matching).
2. Functions referencing source file paths, SDK strings, or engine names.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Set

ROOT = Path(__file__).resolve().parent.parent
ASM_MAIN = ROOT / "asm" / "main.s"
EXPECTED_ELF = ROOT / "expected" / "SLES_512.27"

GLABEL_RE = re.compile(r"^glabel\s+(func_[0-9A-Fa-f]+)")
JAL_RE = re.compile(r"\bjal\s+(\S+)")
SYM_REF_RE = re.compile(r"%lo\((D_[0-9A-Fa-f]+)\)")
ADDR_LINE_RE = re.compile(r"/\*\s+[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})\s+")


@dataclass
class FuncInfo:
    name: str
    vram: int
    size: int = 0
    calls: Set[str] = field(default_factory=set)
    sym_refs: Set[str] = field(default_factory=set)

    @property
    def is_leaf(self) -> bool:
        return len(self.calls) == 0


def vram_to_file_offset(vram: int) -> int | None:
    if 0x00100000 <= vram < 0x002321AC:
        return vram - 0x00100000 + 0x001000
    if 0x003A3C00 <= vram < 0x004094F0:
        return vram - 0x003A3C00 + 0x2A4C00
    if 0x00409500 <= vram < 0x004146B8:
        return vram - 0x00409500 + 0x30A500
    if 0x00414880 <= vram < 0x00418328:
        return vram - 0x00414880 + 0x315880
    return None


def read_cstring(data: bytes, vram: int) -> str | None:
    off = vram_to_file_offset(vram)
    if off is None or off < 0 or off >= len(data):
        return None
    end = data.find(b"\x00", off, off + 128)
    if end == -1 or end == off:
        return None
    raw = data[off:end]
    if all(0x20 <= b <= 0x7E for b in raw):
        return raw.decode("ascii")
    return None


def main() -> None:
    elf_data = EXPECTED_ELF.read_bytes()
    lines = ASM_MAIN.read_text(errors="replace").splitlines()

    funcs: List[FuncInfo] = []
    cur: FuncInfo | None = None
    last_vram = 0

    for line in lines:
        m_lbl = GLABEL_RE.match(line)
        if m_lbl:
            if cur is not None and last_vram >= cur.vram:
                cur.size = (last_vram - cur.vram) + 4
            name = m_lbl.group(1)
            vram = int(name.split("_")[1], 16)
            cur = FuncInfo(name=name, vram=vram)
            funcs.append(cur)
            last_vram = vram
            continue

        if cur is None:
            continue

        m_addr = ADDR_LINE_RE.search(line)
        if m_addr:
            last_vram = int(m_addr.group(1), 16)

        m_jal = JAL_RE.search(line)
        if m_jal:
            cur.calls.add(m_jal.group(1))

        for sym in SYM_REF_RE.findall(line):
            cur.sym_refs.add(sym)

    if cur is not None and last_vram >= cur.vram:
        cur.size = (last_vram - cur.vram) + 4

    leaf_funcs = [f for f in funcs if f.is_leaf and f.size >= 8]
    leaf_funcs.sort(key=lambda f: (f.size, f.vram))

    print(f"Total functions : {len(funcs)}")
    print(f"Leaf functions  : {len(leaf_funcs)}")

    print("\n=== Top 25 Smallest Leaf Functions (Best First Decomp Targets) ===")
    for f in leaf_funcs[:25]:
        print(f"  {f.name}  vram=0x{f.vram:08X}  size=0x{f.size:X} ({f.size} bytes)")

    print("\n=== Functions Referencing Source Files / SDK Markers ===")
    interesting_keywords = (".c", ".cpp", "lib", "sce", "math", "Camera", "sysMemory", "dbg_")
    shown = 0
    for f in funcs:
        strs: List[str] = []
        for sym in sorted(f.sym_refs):
            v = int(sym[2:], 16)
            s = read_cstring(elf_data, v)
            if s and len(s) >= 5 and any(k in s for k in interesting_keywords):
                strs.append(s)
        if strs:
            print(f"  {f.name} (size=0x{f.size:X}): {strs[:3]}")
            shown += 1
            if shown >= 30:
                break


if __name__ == "__main__":
    main()
