#!/usr/bin/env python3
"""
Identify Sony PS2 EE SDK syscalls and SDK string-bearing functions in asm/.
"""

from __future__ import annotations

import re
from pathlib import Path
from typing import Dict, List

ROOT = Path(__file__).resolve().parent.parent
EXPECTED_ELF = ROOT / "expected" / "SLES_512.27"

# Standard Sony PS2 Emotion Engine kernel syscall numbers ($v1)
EE_SYSCALLS: Dict[int, str] = {
    0x01: "ResetEE",
    0x02: "SetGsCrt",
    0x04: "Exit",
    0x06: "LoadExecPS2",
    0x07: "ExecPS2",
    0x10: "AddIntcHandler",
    0x11: "RemoveIntcHandler",
    0x12: "AddDmacHandler",
    0x13: "RemoveDmacHandler",
    0x14: "_EnableIntc",
    0x15: "_DisableIntc",
    0x16: "_EnableDmac",
    0x17: "_DisableDmac",
    0x1A: "iEnableIntc",
    0x1B: "iDisableIntc",
    0x1C: "iEnableDmac",
    0x1D: "iDisableDmac",
    0x20: "CreateThread",
    0x21: "DeleteThread",
    0x22: "StartThread",
    0x23: "ExitThread",
    0x24: "ExitDeleteThread",
    0x25: "TerminateThread",
    0x29: "ChangeThreadPriority",
    0x2B: "RotateThreadReadyQueue",
    0x2D: "ReleaseWaitThread",
    0x2F: "GetThreadId",
    0x30: "ReferThreadStatus",
    0x32: "SleepThread",
    0x33: "WakeupThread",
    0x34: "iWakeupThread",
    0x35: "CancelWakeupThread",
    0x37: "SuspendThread",
    0x39: "ResumeThread",
    0x3C: "SetupThread",
    0x3D: "SetupHeap",
    0x3E: "EndOfHeap",
    0x40: "CreateSema",
    0x41: "DeleteSema",
    0x42: "SignalSema",
    0x43: "iSignalSema",
    0x44: "WaitSema",
    0x45: "PollSema",
    0x47: "ReferSemaStatus",
    0x5A: "kCopy",
    0x64: "FlushCache",
    0x70: "GsGetIMR",
    0x71: "GsPutIMR",
    0x73: "SetVSyncFlag",
    0x74: "SetSyscall",
    0x76: "SifDmaStat",
    0x77: "SifSetDma",
    0x78: "SifSetDChain",
    0x79: "SifSetReg",
    0x7A: "SifGetReg",
    0x7C: "Deci2Call",
    0x7E: "MachineType",
    0x7F: "GetMemorySize",
}

GLABEL_RE = re.compile(r"^glabel\s+(func_[0-9A-Fa-f]+)")
ADDIU_V1_RE = re.compile(r"addiu\s+\$v1,\s*\$zero,\s*(-?0x[0-9A-Fa-f]+|-?\d+)")
SYSCALL_RE = re.compile(r"\bsyscall\b")
SYM_REF_RE = re.compile(r"%lo\((D_[0-9A-Fa-f]+)\)")


def vram_to_offset(vram: int) -> int | None:
    if 0x003A3C00 <= vram < 0x004094F0:
        return vram - 0x003A3C00 + 0x2A4C00
    if 0x00409500 <= vram < 0x004146B8:
        return vram - 0x00409500 + 0x30A500
    if 0x00414880 <= vram < 0x00418328:
        return vram - 0x00414880 + 0x315880
    return None


def read_cstring(data: bytes, vram: int) -> str | None:
    off = vram_to_offset(vram)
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
    asm_files = sorted((ROOT / "asm").glob("*.s"))

    cur_func = None
    cur_vram = 0
    last_v1: int | None = None
    syscalls_found: List[tuple[int, str, str]] = []
    sdk_strings: List[tuple[int, str, str]] = []

    for asm_path in asm_files:
        for line in asm_path.read_text(errors="replace").splitlines():
            m = GLABEL_RE.match(line)
            if m:
                cur_func = m.group(1)
                cur_vram = int(cur_func.split("_")[1], 16)
                last_v1 = None
                continue

            if not cur_func:
                continue

            m_v1 = ADDIU_V1_RE.search(line)
            if m_v1:
                val = int(m_v1.group(1), 0)
                last_v1 = val & 0xFF if val >= 0 else (-val) & 0xFF

            if SYSCALL_RE.search(line) and last_v1 is not None:
                name = EE_SYSCALLS.get(last_v1, f"syscall_0x{last_v1:02X}")
                syscalls_found.append((cur_vram, cur_func, name))
                last_v1 = None

            if cur_vram >= 0x00205000:
                for sym in SYM_REF_RE.findall(line):
                    s = read_cstring(elf_data, int(sym[2:], 16))
                    if s and len(s) >= 4:
                        sdk_strings.append((cur_vram, cur_func, s))

    print(f"=== EE Kernel Syscall Stubs Found ({len(syscalls_found)}) ===")
    for vram, fn, name in syscalls_found:
        print(f"  0x{vram:08X}  {fn} -> {name}")

    print(f"\n=== SDK Region (>= 0x00205000) String References ===")
    seen = set()
    for vram, fn, s in sdk_strings:
        if (fn, s) not in seen:
            seen.add((fn, s))
            print(f"  0x{vram:08X}  {fn}: {s!r}")


if __name__ == "__main__":
    main()
