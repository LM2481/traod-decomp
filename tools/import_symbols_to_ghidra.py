#!/usr/bin/env python3
"""
Ghidra Script: Import symbols from config/pal/symbol_addrs.txt into the active program.

Usage in Ghidra GUI:
  Window -> Script Manager -> Manage Script Directories -> add <repo>/tools
  Run import_symbols_to_ghidra.py
"""

import re
from pathlib import Path

SYM_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*0x([0-9A-Fa-f]+)\s*;")


def main():
    sym_file = Path(__file__).resolve().parent.parent / "config" / "pal" / "symbol_addrs.txt"
    if not sym_file.exists():
        print("symbol_addrs.txt not found:", sym_file)
        return

    # currentProgram and SourceType are injected by Ghidra's script runner
    from ghidra.program.model.symbol import SourceType

    listing = currentProgram.getListing()
    sym_table = currentProgram.getSymbolTable()
    addr_factory = currentProgram.getAddressFactory()

    count = 0
    for line in sym_file.read_text().splitlines():
        m = SYM_RE.match(line.strip())
        if not m:
            continue
        name, hex_addr = m.group(1), m.group(2)
        addr = addr_factory.getDefaultAddressSpace().getAddress(int(hex_addr, 16))
        func = listing.getFunctionAt(addr)
        if func is not None:
            func.setName(name, SourceType.USER_DEFINED)
        else:
            sym_table.createLabel(addr, name, SourceType.USER_DEFINED)
        count += 1

    print(f"Imported {count} symbols from {sym_file}")


if __name__ == "__main__":
    main()
