#!/usr/bin/env python3
"""
Phase 1 ELF & ISO Inspector for Tomb Raider: The Angel of Darkness (PS2 PAL).

Extracts the main PS2 executable from an untouched ISO-9660 disc image (optional)
and inspects ELF headers, segments, sections, SHA-256 checksum, compiler
fingerprints, C++ ABI indicators, and Sony PS2 SDK library strings.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import struct
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

ISO_SECTOR_SIZE = 2048

ELF_MAGIC = b"\x7fELF"
EM_MIPS = 8

SHT_NAMES = {
    0: "NULL",
    1: "PROGBITS",
    2: "SYMTAB",
    3: "STRTAB",
    4: "RELA",
    5: "HASH",
    6: "DYNAMIC",
    7: "NOTE",
    8: "NOBITS",
    9: "REL",
    11: "DYNSYM",
    0x70000006: "MIPS_REGINFO",
}

COMPILER_PATTERNS = [
    ("GCC / ee-gcc", re.compile(rb"GCC:\s*\([^)]+\)\s*[^\x00\r\n]+")),
    ("SN Systems / ProDG", re.compile(rb"(?:ProDG|SN Systems|ps2cc)[^\x00\r\n]{0,80}", re.I)),
    ("Metrowerks CodeWarrior", re.compile(rb"(?:Metrowerks|CodeWarrior)[^\x00\r\n]{0,80}", re.I)),
]

SDK_MARKERS = [
    b"sceCd",
    b"sceSif",
    b"sceGs",
    b"sceDma",
    b"scePad",
    b"sceMc",
    b"sceVif",
    b"sceVu0",
    b"sceMpeg",
    b"sceIpu",
    b"sceSd",
    b"libcdvd",
    b"libpad",
    b"libgraph",
    b"libdma",
    b"libvu0",
    b"libsdr",
    b"libmc",
    b"libmpeg",
    b"libipu",
    b"ioprp",
]

CPP_MARKERS = [
    b"__pure_virtual",
    b"__builtin_new",
    b"__builtin_delete",
    b"__builtin_vec_new",
    b"__throw",
    b"type_info",
    b"__ti",
    b"__vt_",
]


def read_iso_root_entries(iso_path: Path) -> List[Tuple[str, int, int, bool]]:
    """Return (name, extent_lba, size, is_dir) entries from an ISO-9660 root dir."""
    with iso_path.open("rb") as f:
        f.seek(16 * ISO_SECTOR_SIZE)
        pvd = f.read(ISO_SECTOR_SIZE)
        if len(pvd) < ISO_SECTOR_SIZE or pvd[0:6] != b"\x01CD001":
            raise ValueError(f"{iso_path} is not a valid ISO-9660 image (missing CD001 PVD)")

        # Root directory record starts at byte 156 of the Primary Volume Descriptor
        root_rec = pvd[156 : 156 + 34]
        root_lba = struct.unpack_from("<I", root_rec, 2)[0]
        root_size = struct.unpack_from("<I", root_rec, 10)[0]

        f.seek(root_lba * ISO_SECTOR_SIZE)
        dir_data = f.read(root_size)

    entries: List[Tuple[str, int, int, bool]] = []
    offset = 0
    while offset < len(dir_data):
        rec_len = dir_data[offset]
        if rec_len == 0:
            # Advance to next 2048-byte sector boundary
            next_sector = ((offset // ISO_SECTOR_SIZE) + 1) * ISO_SECTOR_SIZE
            if next_sector >= len(dir_data):
                break
            offset = next_sector
            continue

        lba = struct.unpack_from("<I", dir_data, offset + 2)[0]
        size = struct.unpack_from("<I", dir_data, offset + 10)[0]
        flags = dir_data[offset + 25]
        name_len = dir_data[offset + 32]
        raw_name = dir_data[offset + 33 : offset + 33 + name_len]

        if raw_name not in (b"\x00", b"\x01"):
            name = raw_name.decode("ascii", errors="replace").split(";")[0]
            entries.append((name, lba, size, bool(flags & 0x02)))

        offset += rec_len

    return entries


def extract_from_iso(iso_path: Path, filename: str, out_path: Path) -> Path:
    """Extract a root-level file from an ISO-9660 image."""
    entries = read_iso_root_entries(iso_path)
    target = next((e for e in entries if e[0].upper() == filename.upper() and not e[3]), None)
    if target is None:
        available = ", ".join(e[0] for e in entries)
        raise FileNotFoundError(
            f"Could not find '{filename}' in ISO root. Found: {available}"
        )

    name, lba, size, _ = target
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with iso_path.open("rb") as src, out_path.open("wb") as dst:
        src.seek(lba * ISO_SECTOR_SIZE)
        remaining = size
        while remaining > 0:
            chunk = src.read(min(65536, remaining))
            if not chunk:
                break
            dst.write(chunk)
            remaining -= len(chunk)
    return out_path


def find_boot_elf_name(iso_path: Path) -> Optional[str]:
    """Read SYSTEM.CNF from the ISO root to locate the BOOT2 ELF filename."""
    entries = read_iso_root_entries(iso_path)
    sys_cnf = next((e for e in entries if e[0].upper() == "SYSTEM.CNF"), None)
    if sys_cnf is None:
        return None
    _, lba, size, _ = sys_cnf
    with iso_path.open("rb") as f:
        f.seek(lba * ISO_SECTOR_SIZE)
        text = f.read(size).decode("ascii", errors="replace")
    match = re.search(r"BOOT2\s*=\s*cdrom0:\\([^;\s]+)", text, re.I)
    return match.group(1) if match else None


def inspect_elf(elf_path: Path) -> None:
    """Parse ELF32 MIPS headers and fingerprint compiler/SDK markers."""
    data = elf_path.read_bytes()
    if data[:4] != ELF_MAGIC:
        raise ValueError(f"{elf_path} is not a valid ELF file")

    ei_class, ei_data = data[4], data[5]
    if ei_class != 1 or ei_data != 1:
        raise ValueError(f"Expected 32-bit little-endian ELF, got class={ei_class}, data={ei_data}")

    (
        e_type,
        e_machine,
        e_version,
        e_entry,
        e_phoff,
        e_shoff,
        e_flags,
        e_ehsize,
        e_phentsize,
        e_phnum,
        e_shentsize,
        e_shnum,
        e_shstrndx,
    ) = struct.unpack_from("<HHIIIIIHHHHHH", data, 16)

    sha256 = hashlib.sha256(data).hexdigest()

    print(f"=== ELF Summary: {elf_path.name} ===")
    print(f"Size       : {len(data):,} bytes")
    print(f"SHA-256    : {sha256}")
    print(f"Machine    : {e_machine} ({'MIPS' if e_machine == EM_MIPS else 'OTHER'})")
    print(f"Entrypoint : 0x{e_entry:08X}")
    print(f"e_flags    : 0x{e_flags:08X}")
    print(f"PHdrs      : {e_phnum} @ 0x{e_phoff:X}")
    print(f"SHdrs      : {e_shnum} @ 0x{e_shoff:X}")

    print("\n--- Program Headers (PT_LOAD) ---")
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align = (
            struct.unpack_from("<IIIIIIII", data, off)
        )
        if p_type == 1:  # PT_LOAD
            perms = (
                ("R" if p_flags & 4 else "-")
                + ("W" if p_flags & 2 else "-")
                + ("X" if p_flags & 1 else "-")
            )
            print(
                f"  [{i}] {perms}  vaddr=0x{p_vaddr:08X}  off=0x{p_offset:06X}  "
                f"filesz=0x{p_filesz:06X}  memsz=0x{p_memsz:06X}  align=0x{p_align:X}"
            )

    if e_shnum > 0 and e_shoff > 0:
        shstr_off = e_shoff + e_shstrndx * e_shentsize
        shstr_data_off, shstr_size = struct.unpack_from("<II", data, shstr_off + 16)
        shstrtab = data[shstr_data_off : shstr_data_off + shstr_size]

        print("\n--- Section Headers ---")
        for i in range(e_shnum):
            off = e_shoff + i * e_shentsize
            (
                sh_name,
                sh_type,
                sh_flags,
                sh_addr,
                sh_offset,
                sh_size,
                sh_link,
                sh_info,
                sh_addralign,
                sh_entsize,
            ) = struct.unpack_from("<IIIIIIIIII", data, off)
            end = shstrtab.find(b"\x00", sh_name)
            sec_name = shstrtab[sh_name:end].decode("ascii", errors="replace") if end != -1 else ""
            type_name = SHT_NAMES.get(sh_type, f"0x{sh_type:X}")
            print(
                f"  [{i:2d}] {sec_name:<16s} {type_name:<12s} addr=0x{sh_addr:08X} "
                f"off=0x{sh_offset:06X} size=0x{sh_size:06X}"
            )
    else:
        print("\n--- Section Headers ---")
        print("  (Stripped: no section headers present — splat will use PT_LOAD + manual splits)")

    print("\n--- Compiler Fingerprints ---")
    found_compiler = False
    for label, pattern in COMPILER_PATTERNS:
        matches = sorted({m.decode("ascii", errors="replace") for m in pattern.findall(data)})
        if matches:
            found_compiler = True
            print(f"  {label}:")
            for m in matches[:10]:
                print(f"    - {m}")
    if not found_compiler:
        print("  No explicit compiler version strings found (.comment likely stripped).")

    print("\n--- Sony PS2 SDK Markers ---")
    sdk_hits = [m.decode("ascii") for m in SDK_MARKERS if m in data]
    print("  " + (", ".join(sdk_hits) if sdk_hits else "None detected"))

    print("\n--- C++ ABI / RTTI Indicators ---")
    cpp_hits = [m.decode("ascii") for m in CPP_MARKERS if m in data]
    print("  " + (", ".join(cpp_hits) if cpp_hits else "None detected (likely C or stripped C++)"))


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspect TRAOD PS2 PAL ISO / ELF")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--iso", type=Path, help="Path to untouched PAL PS2 .iso")
    group.add_argument("--elf", type=Path, help="Path to extracted SLES_512.27 ELF")
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=Path("expected"),
        help="Directory to store extracted ELF when using --iso (default: expected/)",
    )
    args = parser.parse_args()

    if args.iso:
        boot_name = find_boot_elf_name(args.iso) or "SLES_512.27"
        print(f"Detected BOOT2 executable in ISO: {boot_name}")
        elf_path = extract_from_iso(args.iso, boot_name, args.out_dir / boot_name)
        print(f"Extracted to: {elf_path}\n")
    else:
        elf_path = args.elf

    inspect_elf(elf_path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
