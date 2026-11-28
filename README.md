# Tomb Raider: The Angel of Darkness (PS2 PAL) Decompilation

Work-in-progress **1:1 byte-matching decompilation** of the European (PAL) PlayStation 2 release of *Tomb Raider: The Angel of Darkness* (`SLES_512.27`), modeled after [OpenRAC](https://openrac.dev) (`rac1-decomp`) and [TheMoonPeople/Chronicle](https://github.com/TheMoonPeople/Chronicle).

## Prerequisites

- An untouched, legally dumped European (PAL) PS2 `.iso` of *Tomb Raider: The Angel of Darkness*
- Python 3.10+
- Docker (for pinned `ee-gcc` / PS2 toolchain containers)
- Ninja (`ninja`)

## Phase 1: Inspect & Fingerprint Your PAL Binary

Run the inspection script against your untouched PAL `.iso` (or an already-extracted `SLES_512.27` ELF):

```bash
python3 tools/inspect_elf.py --iso /path/to/traod_pal.iso
```

This extracts the boot ELF into `expected/` (gitignored), prints its SHA-256 checksum, `PT_LOAD` / section layout, compiler fingerprints, and Sony PS2 SDK markers.
