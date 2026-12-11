#!/usr/bin/env python3
"""
Build configurator for Tomb Raider: The Angel of Darkness (PS2 PAL) 1:1 decomp.

Extracts the retail ELF from an untouched ISO (if provided), verifies checksums,
runs splat to split the binary, and emits build.ninja for 1:1 matching builds.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import subprocess
import sys
from pathlib import Path
from typing import List, Set

from tools.inspect_elf import extract_from_iso, find_boot_elf_name

ROOT = Path(__file__).resolve().parent
EXPECTED_ELF = ROOT / "expected" / "SLES_512.27"
CHECKSUMS_FILE = ROOT / "config" / "pal" / "checksums.sha256"
SPLAT_YAML = ROOT / "config" / "pal" / "splat.yaml"


def verify_checksum(elf_path: Path, checksums_file: Path) -> None:
    """Verify elf_path against pinned SHA-256 entries if any are configured."""
    if not checksums_file.exists():
        return
    lines = [
        line.strip()
        for line in checksums_file.read_text().splitlines()
        if line.strip() and not line.strip().startswith("#")
    ]
    if not lines:
        print("Note: config/pal/checksums.sha256 has no pinned hashes yet; skipping check.")
        return

    actual = hashlib.sha256(elf_path.read_bytes()).hexdigest()
    expected_hashes = {line.split()[0].lower() for line in lines}
    if actual.lower() not in expected_hashes:
        raise RuntimeError(
            f"SHA-256 mismatch for {elf_path}!\n"
            f"  Actual:   {actual}\n"
            f"  Expected: {', '.join(sorted(expected_hashes))}"
        )
    print(f"Verified SHA-256: {actual}")


def run_splat(splat_yaml: Path) -> None:
    """Invoke splat to split the target binary into asm/, assets/, and linker.ld."""
    cmd = [sys.executable, "-m", "splat", "split", str(splat_yaml)]
    print("Running:", " ".join(cmd))
    subprocess.run(cmd, check=True)


def generate_undef_syms_ld(asm_files: List[Path], out_path: Path) -> None:
    """Emit PROVIDE(D_HEX = 0xHEX); for hardware/constant D_* symbols."""
    d_sym_re = re.compile(r"\bD_([0-9A-Fa-f]{1,8})\b")
    syms: Set[str] = set()
    for path in asm_files:
        syms.update(d_sym_re.findall(path.read_text(errors="replace")))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    lines = [f"PROVIDE(D_{h} = 0x{h});" for h in sorted(syms)]
    out_path.write_text("\n".join(lines) + "\n")
    print(f"Generated {out_path} ({len(lines)} PROVIDE entries).")


def write_ninja(
    asm_files: List[Path],
    c_files: List[Path],
    cpp_files: List[Path],
    bin_files: List[Path],
) -> None:
    """Generate build.ninja for assembling asm/, compiling src/, and linking."""
    # Default to mipsel-linux-gnu-as/gcc until Phase 1 pins the exact ee-gcc/ps2cc
    lines = [
        "ninja_required_version = 1.5",
        "",
        "AS = mipsel-linux-gnu-as",
        "CC = /opt/ee-gcc2.9-991111/compilers/ps2/ee-gcc2.9-991111/bin/ee-gcc",
        "CXX = ee-g++",
        "LD = mipsel-linux-gnu-ld",
        "OBJCOPY = mipsel-linux-gnu-objcopy",
        "ASFLAGS = -EL -march=r5900 -mabi=eabi -Iinclude",
        "CFLAGS = -O2 -G0 -Iinclude",
        "CXXFLAGS = -O2 -G0 -fno-exceptions -fno-rtti -Iinclude",
        "LDFLAGS = -EL -T build/linker.ld -T build/undef_syms.ld -Map build/SLES_512.27.map",
        "",
        "rule as",
        "  command = $AS $ASFLAGS -o $out $in",
        "  description = AS $in",
        "",
        "rule bin",
        "  command = printf '.section .data\\n.incbin \"%s\"\\n' '$in' | $AS $ASFLAGS -o $out -",
        "  description = BIN $in",
        "",
        "rule cc",
        "  command = $CC $CFLAGS -c -o $out $in && $OBJCOPY -R .mdebug $out",
        "  description = CC $in",
        "",
        "rule cxx",
        "  command = $CXX $CXXFLAGS -c -o $out $in && $OBJCOPY -R .mdebug $out",
        "  description = CXX $in",
        "",
        "rule ld",
        "  command = $LD $LDFLAGS -o $out",
        "  description = LD $out",
        "",
        "rule objcopy_bin",
        "  command = $OBJCOPY -O binary $in $out && truncate -s 3459076 $out",
        "  description = OBJCOPY $out",
        "",
    ]

    obj_files: List[str] = []

    for src in sorted(asm_files):
        rel = src.relative_to(ROOT)
        obj = Path("build") / rel.with_suffix(".o")
        obj_files.append(str(obj))
        lines.append(f"build {obj}: as {rel}")

    for src in sorted(bin_files):
        rel = src.relative_to(ROOT)
        obj = Path("build") / rel.with_suffix(".o")
        obj_files.append(str(obj))
        lines.append(f"build {obj}: bin {rel}")

    for src in sorted(c_files):
        rel = src.relative_to(ROOT)
        obj = Path("build") / rel.with_suffix(".o")
        obj_files.append(str(obj))
        lines.append(f"build {obj}: cc {rel}")

    for src in sorted(cpp_files):
        rel = src.relative_to(ROOT)
        obj = Path("build") / rel.with_suffix(".o")
        obj_files.append(str(obj))
        lines.append(f"build {obj}: cxx {rel}")

    if obj_files:
        joined = " ".join(obj_files)
        lines.append("")
        lines.append(
            f"build build/SLES_512.27.elf: ld | {joined} build/linker.ld build/undef_syms.ld"
        )
        lines.append("build build/SLES_512.27: objcopy_bin build/SLES_512.27.elf")
        lines.append("default build/SLES_512.27")

    (ROOT / "build.ninja").write_text("\n".join(lines) + "\n")
    print(f"Generated build.ninja ({len(obj_files)} object targets).")


def main() -> int:
    parser = argparse.ArgumentParser(description="Configure TRAOD PAL 1:1 decomp build")
    parser.add_argument("--iso", type=Path, help="Path to untouched PAL PS2 .iso")
    parser.add_argument(
        "--skip-splat",
        action="store_true",
        help="Skip running splat (only regenerate build.ninja)",
    )
    args = parser.parse_args()

    if args.iso:
        boot_name = find_boot_elf_name(args.iso) or "SLES_512.27"
        extract_from_iso(args.iso, boot_name, EXPECTED_ELF)
        print(f"Extracted {boot_name} -> {EXPECTED_ELF}")

    if not EXPECTED_ELF.exists():
        print(
            f"Error: {EXPECTED_ELF} not found. Pass --iso /path/to/traod_pal.iso first.",
            file=sys.stderr,
        )
        return 1

    verify_checksum(EXPECTED_ELF, CHECKSUMS_FILE)

    if not args.skip_splat:
        run_splat(SPLAT_YAML)

    asm_dir = ROOT / "asm"
    src_dir = ROOT / "src"
    assets_dir = ROOT / "assets"
    asm_files = list(asm_dir.rglob("*.s")) if asm_dir.exists() else []
    c_files = list(src_dir.rglob("*.c")) if src_dir.exists() else []
    cpp_files = list(src_dir.rglob("*.cpp")) if src_dir.exists() else []
    bin_files = list(assets_dir.rglob("*.bin")) if assets_dir.exists() else []

    generate_undef_syms_ld(asm_files + c_files + cpp_files, ROOT / "build" / "undef_syms.ld")
    write_ninja(asm_files, c_files, cpp_files, bin_files)
    return 0


if __name__ == "__main__":
    sys.exit(main())
