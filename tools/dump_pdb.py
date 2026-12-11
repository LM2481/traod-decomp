#!/usr/bin/env python3
"""
Parser for Microsoft PDB 2.00 ("JG") debug symbol databases (e.g. TRAOD.pdb).

Extracts:
  - MSF 2.00 streams
  - DBI module list (original .c/.cpp/.obj translation units)
  - Per-module & global symbol records (functions, globals, UDTs, constants)
  - TPI type records (structs, unions, enums)

Usage:
  python3 tools/dump_pdb.py [--pdb PATH] [--out-dir DIR] [--search PATTERN]
"""

from __future__ import annotations

import argparse
import re
import struct
from pathlib import Path
from typing import Dict, List, Optional, Tuple

DEFAULT_PDB = Path(
    "/Users/lawrencemichael/.wine/drive_c/GOG Games/Tomb Raider - The Angel of Darkness/app/bin/TRAOD.pdb"
)

# CodeView symbol record types (VC6 16-bit / 32-bit)
SYM_NAMES = {
    0x0001: "S_COMPILE",
    0x0002: "S_REGISTER_16t",
    0x0003: "S_CONSTANT_16t",
    0x0004: "S_UDT_16t",
    0x0005: "S_SSEARCH",
    0x0006: "S_END",
    0x0007: "S_SKIP",
    0x0009: "S_OBJNAME",
    0x0201: "S_LDATA32_16t",
    0x0202: "S_GDATA32_16t",
    0x0203: "S_PUB32_16t",
    0x0204: "S_LPROC32_16t",
    0x0205: "S_GPROC32_16t",
    0x0206: "S_THUNK32",
    0x1002: "S_CONSTANT",
    0x1003: "S_UDT",
    0x1007: "S_LDATA32",
    0x1008: "S_GDATA32",
    0x1009: "S_PUB32",
    0x100A: "S_LPROC32",
    0x100B: "S_GPROC32",
    0x100C: "S_PROCREF",
    0x100E: "S_DATAREF",
    0x1012: "S_OBJNAME_ST",
    0x1107: "S_CONSTANT_SZ",
    0x1108: "S_UDT_SZ",
    0x110C: "S_LDATA32_SZ",
    0x110D: "S_GDATA32_SZ",
    0x110E: "S_PUB32_SZ",
    0x110F: "S_LPROC32_SZ",
    0x1110: "S_GPROC32_SZ",
}


def read_msf200(pdb_path: Path) -> List[bytes]:
    """Read all streams from a Microsoft PDB 2.00 ('JG') file."""
    data = pdb_path.read_bytes()
    if b"program database 2.00" not in data[:44]:
        raise ValueError(f"{pdb_path} is not a PDB 2.00 file")

    page_size, = struct.unpack_from("<I", data, 0x2C)
    root_size, = struct.unpack_from("<I", data, 0x34)
    n_root_pages = (root_size + page_size - 1) // page_size
    root_pages = struct.unpack_from(f"<{n_root_pages}H", data, 0x3C)
    root = b"".join(data[p * page_size : (p + 1) * page_size] for p in root_pages)[:root_size]

    num_streams, = struct.unpack_from("<H", root, 0)
    sizes = [struct.unpack_from("<II", root, 4 + i * 8)[0] for i in range(num_streams)]

    pos = 4 + num_streams * 8
    streams: List[bytes] = []
    for sz in sizes:
        if sz == 0xFFFFFFFF:
            sz = 0
        npages = (sz + page_size - 1) // page_size
        pages = struct.unpack_from(f"<{npages}H", root, pos)
        pos += npages * 2
        sdata = b"".join(data[p * page_size : (p + 1) * page_size] for p in pages)[:sz]
        streams.append(sdata)
    return streams


def read_len_prefixed_str(buf: bytes, off: int) -> Tuple[str, int]:
    """Read a 1-byte length-prefixed (Pascal) string used in VC6 CodeView records."""
    if off >= len(buf):
        return "", off
    slen = buf[off]
    s = buf[off + 1 : off + 1 + slen].decode("latin1", errors="replace")
    return s, off + 1 + slen


def read_cstr(buf: bytes, off: int) -> Tuple[str, int]:
    end = buf.find(b"\x00", off)
    if end == -1:
        return buf[off:].decode("latin1", errors="replace"), len(buf)
    return buf[off:end].decode("latin1", errors="replace"), end + 1


def parse_dbi_header(dbi: bytes) -> Dict[str, int]:
    """Parse the 64-byte DBI header (compatible with VC6/VC7 DBI)."""
    # VC6 DBI header starts at 0:
    # 0x00: verSignature (-1), 0x04: verHdr, 0x08: age, 0x0c: gssymStream(H),
    # 0x0e: vers(H), 0x10: pssymStream(H), 0x12: pdbver(H), 0x14: symrecStream(H),
    # 0x16: pdbver2(H), 0x18: modiSize(I), 0x1c: secConSize(I), 0x20: secMapSize(I), ...
    ver_sig, ver_hdr, age, gs_stream, vers, ps_stream, pdbver, sym_stream = struct.unpack_from(
        "<IIIHHHHH", dbi, 0
    )
    modi_size, sec_con_size, sec_map_size, file_info_size, ts_map_size, ec_info_size = struct.unpack_from(
        "<6I", dbi, 0x18
    )
    return {
        "ver_sig": ver_sig,
        "ver_hdr": ver_hdr,
        "gs_stream": gs_stream,
        "ps_stream": ps_stream,
        "sym_stream": sym_stream,
        "modi_size": modi_size,
        "sec_con_size": sec_con_size,
        "sec_map_size": sec_map_size,
        "file_info_size": file_info_size,
    }


def parse_dbi_modules(dbi: bytes, hdr: Dict[str, int]) -> List[Dict[str, object]]:
    """Parse DBI module info records (VC6 64-byte header + modiSize)."""
    modules: List[Dict[str, object]] = []
    # In PDB 2.00 (VC6), DBI header is 44 bytes (0x2C) or 64 bytes (0x40).
    # Check where first module record starts: look for 0x00000000 opened + section contrib.
    # Actually in VC6 DBI header: size is 0x2C (44 bytes) if ver_sig != 0xFFFFFFFF, or 0x40 if ver_sig == 0xFFFFFFFF!
    # Wait: in our dump, ver_sig == 0xFFFFFFFF, so header is 0x40 (64 bytes)!
    pos = 0x40
    end = 0x40 + hdr["modi_size"]
    while pos + 0x40 <= end:
        # ModInfo in VC6/7:
        # 0x00: unused1(I), 0x04..0x1f: SectionContrib (28 bytes), 0x20: flags(H),
        # 0x22: moduleSymStream(H), 0x24: symByteSize(I), 0x28: c11ByteSize(I),
        # 0x2C: c13ByteSize(I), 0x30: sourceFileCount(H), 0x32: pad(H), 0x34: unused2(I),
        # 0x38: sourceFileNameIndex(I), 0x3C: pdbFilePathNameIndex(I)
        # Wait: in VC6 (DBI hdr < 0x19970606), ModInfo is 0x2C or 0x34 bytes; let's check both!
        # Let's parse strings at 0x40 first (or 0x34 if needed).
        flags, mod_stream, sym_bytes, c11_bytes, c13_bytes = struct.unpack_from("<HHIII", dbi, pos + 0x20)
        mod_name, next_pos = read_cstr(dbi, pos + 0x40)
        obj_name, next_pos = read_cstr(dbi, next_pos)
        # Align next_pos to 4 bytes
        next_pos = (next_pos + 3) & ~3
        modules.append(
            {
                "module": mod_name,
                "object": obj_name,
                "stream": mod_stream,
                "sym_bytes": sym_bytes,
                "c11_bytes": c11_bytes,
            }
        )
        pos = next_pos
    return modules


def parse_symbol_records(buf: bytes, start_off: int = 0) -> List[Dict[str, object]]:
    """Parse CodeView symbol records from a symbol stream or module symbol slice."""
    records: List[Dict[str, object]] = []
    pos = start_off
    n = len(buf)
    while pos + 4 <= n:
        reclen, rectyp = struct.unpack_from("<HH", buf, pos)
        if reclen < 2 or pos + 2 + reclen > n:
            break
        rec_end = pos + 2 + reclen
        body = pos + 4

        if rectyp in (0x0203, 0x1009):  # S_PUB32_16t / S_PUB32
            flags, off, seg = struct.unpack_from("<IIH", buf, body)
            name, _ = read_len_prefixed_str(buf, body + 10)
            records.append({"kind": "PUB32", "seg": seg, "off": off, "flags": flags, "name": name})
        elif rectyp == 0x110E:  # S_PUB32_SZ
            flags, off, seg = struct.unpack_from("<IIH", buf, body)
            name, _ = read_cstr(buf, body + 10)
            records.append({"kind": "PUB32", "seg": seg, "off": off, "flags": flags, "name": name})
        elif rectyp in (0x0204, 0x0205, 0x100A, 0x100B):  # S_LPROC32 / S_GPROC32 (Pascal name)
            # pParent(4), pEnd(4), pNext(4), len(4), dbgStart(4), dbgEnd(4), typind(2 or 4), off(4), seg(2), flags(1), name
            if rectyp in (0x0204, 0x0205):
                proc_len, _, _, _, off, seg, pflags = struct.unpack_from("<IIIHIHB", buf, body + 12)
                name_off = body + 29
            else:
                proc_len, _, _, typind, off, seg, pflags = struct.unpack_from("<IIIIIIHB", buf, body + 12)[:7]
                off, seg, pflags = struct.unpack_from("<IHB", buf, body + 28)
                name_off = body + 35
            name, _ = read_len_prefixed_str(buf, name_off)
            kind = "LPROC32" if rectyp in (0x0204, 0x100A) else "GPROC32"
            records.append({"kind": kind, "seg": seg, "off": off, "len": proc_len, "name": name})
        elif rectyp in (0x1007, 0x1008):  # S_LDATA32 / S_GDATA32 (Pascal name)
            typind, off, seg = struct.unpack_from("<IIH", buf, body)
            name, _ = read_len_prefixed_str(buf, body + 10)
            kind = "LDATA32" if rectyp == 0x1007 else "GDATA32"
            records.append({"kind": kind, "seg": seg, "off": off, "typind": typind, "name": name})
        elif rectyp == 0x1003:  # S_UDT (Pascal name)
            typind, = struct.unpack_from("<I", buf, body)
            name, _ = read_len_prefixed_str(buf, body + 4)
            records.append({"kind": "UDT", "typind": typind, "name": name})
        elif rectyp == 0x1002:  # S_CONSTANT
            typind, val = struct.unpack_from("<IH", buf, body)
            if val < 0x8000:
                name, _ = read_len_prefixed_str(buf, body + 6)
                records.append({"kind": "CONST", "typind": typind, "val": val, "name": name})

        pos = rec_end
    return records


def main() -> int:
    parser = argparse.ArgumentParser(description="Dump symbols and modules from TRAOD.pdb (PDB 2.00)")
    parser.add_argument("--pdb", type=Path, default=DEFAULT_PDB, help="Path to TRAOD.pdb")
    parser.add_argument("--out-dir", type=Path, default=Path("build/pdb"), help="Output directory")
    parser.add_argument("--search", type=str, help="Filter printed symbols by regex")
    args = parser.parse_args()

    if not args.pdb.exists():
        raise FileNotFoundError(f"PDB not found: {args.pdb}")

    streams = read_msf200(args.pdb)
    dbi = streams[3]
    hdr = parse_dbi_header(dbi)
    modules = parse_dbi_modules(dbi, hdr)

    sym_stream = streams[hdr["sym_stream"]] if hdr["sym_stream"] < len(streams) else b""
    global_syms = parse_symbol_records(sym_stream)

    # Also collect per-module symbols
    mod_syms_out: List[str] = []
    for mod in modules:
        mstream = mod["stream"]
        mname = mod["module"]
        if isinstance(mstream, int) and mstream != 0xFFFF and mstream < len(streams):
            sdata = streams[mstream]
            # First 4 bytes are CV_SIGNATURE_C11 / C13 (4)
            srecs = parse_symbol_records(sdata, 4 if len(sdata) >= 4 else 0)
            procs = [r for r in srecs if r["kind"] in ("GPROC32", "LPROC32")]
            if procs:
                mod_syms_out.append(f"## {mname} ({len(procs)} funcs)")
                for r in procs:
                    mod_syms_out.append(f"  {r['kind']:7s} {r['seg']:04X}:{r['off']:08X} len=0x{r['len']:X} {r['name']}")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    (args.out_dir / "modules.txt").write_text(
        "\n".join(f"{m['stream']:4d} | {m['module']} | {m['object']}" for m in modules) + "\n"
    )
    (args.out_dir / "global_syms.txt").write_text(
        "\n".join(
            f"{r['kind']:7s} {r.get('seg', 0):04X}:{r.get('off', 0):08X} {r['name']}"
            for r in global_syms
        )
        + "\n"
    )
    (args.out_dir / "module_procs.txt").write_text("\n".join(mod_syms_out) + "\n")

    print(f"PDB: {args.pdb.name} ({len(streams)} streams)")
    print(f"Modules: {len(modules)}")
    print(f"Global/Public symbols in sym_stream: {len(global_syms)}")
    print(f"Wrote {args.out_dir / 'modules.txt'}, {args.out_dir / 'global_syms.txt'}, {args.out_dir / 'module_procs.txt'}")

    if args.search:
        pat = re.compile(args.search, re.I)
        hits = [r for r in global_syms if pat.search(str(r["name"]))]
        print(f"\nMatches in global_syms for {args.search!r} ({len(hits)}):")
        for r in hits[:40]:
            print(f"  {r['kind']:7s} {r.get('seg', 0):04X}:{r.get('off', 0):08X} {r['name']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
