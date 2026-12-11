#!/usr/bin/env python3
"""
Cross-match PC functions from TRAOD.exe + TRAOD.pdb against PS2 functions in asm/*.s
using unique shared string literals in asm/data/rodata.rodata.s.
"""

from __future__ import annotations

import argparse
import bisect
import re
import struct
from collections import defaultdict
from pathlib import Path
from typing import Dict, List, Set, Tuple

DEFAULT_EXE = Path(
    "/Users/lawrencemichael/.wine/drive_c/GOG Games/Tomb Raider - The Angel of Darkness/app/bin/TRAOD.exe"
)
DEFAULT_SYMS = Path("build/pdb/global_syms.txt")
RODATA_S = Path("asm/data/rodata.rodata.s")
SYMBOL_ADDRS = Path("config/pal/symbol_addrs.txt")


def parse_pe_sections(exe_data: bytes) -> Tuple[int, List[Dict[str, int]]]:
    pe_off, = struct.unpack_from("<I", exe_data, 0x3C)
    if exe_data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError("Invalid PE header")
    num_sec, = struct.unpack_from("<H", exe_data, pe_off + 6)
    opt_size, = struct.unpack_from("<H", exe_data, pe_off + 20)
    image_base, = struct.unpack_from("<I", exe_data, pe_off + 24 + 28)
    sec_off = pe_off + 24 + opt_size
    sections = []
    for i in range(num_sec):
        off = sec_off + i * 40
        name = exe_data[off : off + 8].rstrip(b"\x00").decode("latin1")
        vsize, rva, rsize, roff = struct.unpack_from("<IIII", exe_data, off + 8)
        sections.append(
            {
                "name": name,
                "va": image_base + rva,
                "vsize": vsize,
                "rsize": rsize,
                "roff": roff,
            }
        )
    return image_base, sections


def clean_pc_name(raw: str) -> str:
    # Strip MSVC C decoration (_foo -> foo) or leave C++ mangled names readable
    if raw.startswith("_") and "@" not in raw and not raw.startswith("__"):
        return raw[1:]
    if raw.startswith("?") and "@@" in raw:
        # ?Func@Class@@... -> Class__Func
        m = re.match(r"^\?([^@]+)@@?([^@]+)?", raw)
        if m:
            fn = m.group(1)
            cls = m.group(2)
            if cls and not cls.startswith("Y") and not cls.startswith("Q"):
                return f"{cls}__{fn}"
            return fn
    return raw


def load_pc_functions(syms_path: Path, text_va: int, text_size: int) -> Tuple[List[int], List[str]]:
    funcs: Dict[int, str] = {}
    for line in syms_path.read_text().splitlines():
        parts = line.split(None, 2)
        if len(parts) < 3 or parts[0] != "PUB32":
            continue
        seg_off, name = parts[1], parts[2]
        seg_s, off_s = seg_off.split(":")
        if seg_s != "0001":
            continue
        va = text_va + int(off_s, 16)
        if text_va <= va < text_va + text_size:
            funcs.setdefault(va, clean_pc_name(name))
    starts = sorted(funcs.keys())
    names = [funcs[s] for s in starts]
    return starts, names


def load_ps2_rodata_strings(rodata_path: Path) -> Dict[str, str]:
    """Return {string_text: D_XXXXXXXX} for unique ASCII strings len >= 8."""
    text = rodata_path.read_text(errors="replace")
    cur_label = None
    str_to_labels: Dict[str, List[str]] = defaultdict(list)
    label_re = re.compile(r"^dlabel (D_[0-9A-Fa-f]+)")
    asciz_re = re.compile(r'\.asciz "(.*)"')
    for line in text.splitlines():
        m = label_re.match(line)
        if m:
            cur_label = m.group(1)
            continue
        if cur_label:
            m2 = asciz_re.search(line)
            if m2:
                s = m2.group(1)
                if len(s) >= 8 and "\\" not in s:
                    str_to_labels[s].append(cur_label)
                cur_label = None
            elif line.startswith("enddlabel"):
                cur_label = None
    return {s: lbls[0] for s, lbls in str_to_labels.items() if len(lbls) == 1}


def load_ps2_func_string_refs(asm_files: List[Path], target_labels: Set[str]) -> Dict[str, Set[Tuple[str, str]]]:
    """Map D_XXXXXXXX -> set of (func_name, func_addr_hex) in asm/*.s."""
    refs: Dict[str, Set[Tuple[str, str]]] = defaultdict(set)
    glabel_re = re.compile(r"^glabel (\S+)")
    d_re = re.compile(r"%(?:hi|lo)\((D_[0-9A-Fa-f]+)\)")
    addr_re = re.compile(r"/\* [0-9A-Fa-f]+ ([0-9A-Fa-f]{8}) ")
    for path in asm_files:
        cur_func = None
        cur_addr = None
        for line in path.read_text(errors="replace").splitlines():
            m = glabel_re.match(line)
            if m:
                cur_func = m.group(1)
                cur_addr = None
                continue
            if cur_func:
                if cur_addr is None:
                    am = addr_re.search(line)
                    if am:
                        cur_addr = am.group(1)
                for dm in d_re.findall(line):
                    if dm in target_labels:
                        refs[dm].add((cur_func, cur_addr or "00000000"))
    return refs


def main() -> int:
    parser = argparse.ArgumentParser(description="Match PDB symbols to PS2 addresses via unique strings")
    parser.add_argument("--apply", action="store_true", help="Append matched symbols to config/pal/symbol_addrs.txt")
    args = parser.parse_args()

    exe_data = DEFAULT_EXE.read_bytes()
    _, sections = parse_pe_sections(exe_data)
    sec_by_name = {s["name"]: s for s in sections}
    text_sec = sec_by_name[".text"]
    pc_starts, pc_names = load_pc_functions(DEFAULT_SYMS, text_sec["va"], text_sec["vsize"])
    print(f"Loaded {len(pc_starts)} PC functions in .text (0x{text_sec['va']:08X}..0x{text_sec['va']+text_sec['vsize']:08X})")

    ps2_strings = load_ps2_rodata_strings(RODATA_S)
    print(f"Loaded {len(ps2_strings)} unique PS2 rodata strings (len >= 8)")

    # Index PS2 string label -> asm function references
    asm_files = sorted(Path("asm").glob("main_*.s"))
    ps2_refs = load_ps2_func_string_refs(asm_files, set(ps2_strings.values()))

    # Search for each PS2 string in PC .rdata/.data and map to PC functions
    text_bytes = exe_data[text_sec["roff"] : text_sec["roff"] + text_sec["rsize"]]
    data_secs = [sec_by_name[n] for n in (".rdata", ".data") if n in sec_by_name]

    existing_addrs: Set[str] = set()
    existing_names: Set[str] = set()
    for line in SYMBOL_ADDRS.read_text().splitlines():
        m = re.match(r"^(\S+)\s*=\s*(0x[0-9A-Fa-f]+);", line)
        if m:
            existing_names.add(m.group(1))
            existing_addrs.add(m.group(2).lower())

    matches: List[Tuple[str, str, str, str]] = []
    for s, ps2_lbl in ps2_strings.items():
        ps2_callers = ps2_refs.get(ps2_lbl)
        if not ps2_callers or len(ps2_callers) != 1:
            continue
        ps2_func, ps2_addr = next(iter(ps2_callers))
        if not ps2_func.startswith("func_"):
            continue
        if f"0x{ps2_addr.lower()}" in existing_addrs:
            continue

        needle = s.encode("latin1") + b"\x00"
        pc_str_vas = []
        for ds in data_secs:
            chunk = exe_data[ds["roff"] : ds["roff"] + ds["rsize"]]
            start = 0
            while True:
                idx = chunk.find(needle, start)
                if idx == -1:
                    break
                # Ensure it's a null-terminated boundary (start of string or preceded by \0)
                if idx == 0 or chunk[idx - 1] == 0:
                    pc_str_vas.append(ds["va"] + idx)
                start = idx + 1
        if len(pc_str_vas) != 1:
            continue

        va_bytes = struct.pack("<I", pc_str_vas[0])
        pc_callers: Set[str] = set()
        start = 0
        while True:
            idx = text_bytes.find(va_bytes, start)
            if idx == -1:
                break
            ref_va = text_sec["va"] + idx
            fi = bisect.bisect_right(pc_starts, ref_va) - 1
            if fi >= 0:
                pc_callers.add(pc_names[fi])
            start = idx + 1

        if len(pc_callers) == 1:
            pc_name = next(iter(pc_callers))
            # Filter out compiler-generated or invalid C identifiers
            if re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", pc_name) and pc_name not in existing_names:
                matches.append((ps2_addr, ps2_func, pc_name, s))

    addr_to_names: Dict[str, Set[str]] = defaultdict(set)
    name_to_addrs: Dict[str, Set[str]] = defaultdict(set)
    sample_str: Dict[Tuple[str, str], str] = {}
    for ps2_addr, _ps2_func, pc_name, s in matches:
        addr_to_names[ps2_addr].add(pc_name)
        name_to_addrs[pc_name].add(ps2_addr)
        sample_str.setdefault((ps2_addr, pc_name), s)

    unique_matches = [
        (addr, next(iter(names)), sample_str[(addr, next(iter(names)))])
        for addr, names in sorted(addr_to_names.items())
        if len(names) == 1 and len(name_to_addrs[next(iter(names))]) == 1
    ]

    print(f"\nFound {len(unique_matches)} unambiguous 1:1 function matches:")
    for ps2_addr, pc_name, s in unique_matches:
        print(f"  0x{ps2_addr} -> {pc_name}   [{s[:45]}]")

    if args.apply and unique_matches:
        cur = SYMBOL_ADDRS.read_text()
        if not cur.endswith("\n"):
            cur += "\n"
        added = [f"{pc_name} = 0x{ps2_addr}; // type:func" for ps2_addr, pc_name, _ in unique_matches]
        SYMBOL_ADDRS.write_text(cur + "\n" + "\n".join(added) + "\n")
        print(f"\nAppended {len(added)} symbols to {SYMBOL_ADDRS}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
