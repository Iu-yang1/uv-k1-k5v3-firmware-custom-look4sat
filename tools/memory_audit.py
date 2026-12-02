#!/usr/bin/env python3
"""Inspect linked ELF32 images without a host ARM toolchain or third-party dependencies."""
import argparse
import json
import struct
from pathlib import Path

FLASH_LIMIT = 118 * 1024
RAM_LIMIT = 16 * 1024
ASSET_LIMIT = 40 * 1024
BASELINE = {"flash": 120192, "ram": 12216, "assets": 8554}
TARGET_FREE = {"flash": 8192, "ram": 5120}


def audit(elf):
    data = elf.read_bytes()
    if data[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError(f"{elf}: expected little-endian ELF32")
    eh = struct.unpack_from("<16sHHIIIIIHHHHHH", data)
    shoff, shentsize, shnum, shstrndx = eh[6], eh[11], eh[12], eh[13]
    sections = [struct.unpack_from("<10I", data, shoff + i * shentsize)
                for i in range(shnum)]

    def contents(s):
        return data[s[4]:s[4]+s[5]]

    def cstr(buf, offset):
        return buf[offset:buf.index(b"\0", offset)].decode("utf-8", "replace")

    names = contents(sections[shstrndx])
    section_names = [cstr(names, s[0]) for s in sections]
    allocated = {name: {"address": s[3], "size": s[5], "noload": s[1] == 8}
                 for name, s in zip(section_names, sections) if s[2] & 2 and s[5]}
    symbols = []
    for sec in sections:
        if sec[1] != 2:
            continue
        strings = contents(sections[sec[6]])
        for off in range(sec[4], sec[4] + sec[5], sec[9]):
            name, value, size, info, _, idx = struct.unpack_from("<IIIBBH", data, off)
            if size and idx < len(sections) and sections[idx][2] & 2:
                symbols.append({"name": cstr(strings, name), "section": section_names[idx],
                                "address": value, "size": size, "type": info & 15})
    symbols.sort(key=lambda x: (-x["size"], x["name"]))
    image = elf.with_suffix(".image.bin")
    flash = (image if image.exists() else elf.with_suffix(".bin")).stat().st_size
    ram_end = max(s["address"] + s["size"] for s in allocated.values()
                  if 0x20000000 <= s["address"] < 0x20004000)
    ram = ram_end - 0x20000000
    pack = elf.with_suffix(".assets.bin")
    assets = pack.stat().st_size if pack.exists() else 0
    usage = {"flash": flash, "ram": ram, "assets": assets}
    free = {k: limit - usage[k] for k, limit in
            (("flash", FLASH_LIMIT), ("ram", RAM_LIMIT), ("assets", ASSET_LIMIT))}
    if min(free.values()) < 0:
        raise ValueError(f"{elf}: memory budget exceeded: {free}")
    result = {"elf": str(elf), "usage_bytes": usage, "free_bytes": free,
              "sections": allocated, "symbols": symbols,
              "note": "Symbol aliases and LTO inlining mean symbol sizes must not be summed as exclusive module costs. RAM includes linker stack/heap reserve, not measured stack peak."}
    if elf.parent.name == "L4S":
        result["delta_from_cc6a7166_bytes"] = {k: usage[k] - v for k, v in BASELINE.items()}
        result["target_free_bytes"] = TARGET_FREE
        result["target_met"] = {k: free[k] >= v for k, v in TARGET_FREE.items()}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    reports = [audit(p) for p in sorted(args.build.glob("*/*.elf"))]
    if not reports or not any("target_met" in r for r in reports):
        parser.error("L4S ELF and build output required")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(reports, indent=2) + "\n", encoding="utf-8")
    for report in reports:
        print(report["elf"], report["usage_bytes"], "free", report["free_bytes"],
              report.get("target_met", ""))


if __name__ == "__main__":
    main()
