#!/usr/bin/env python3
"""Pack independent Thumb banks, or an 8 KiB image, in a FAP1 envelope."""
import argparse
import struct
import zlib
from pathlib import Path
from pack_app import ABI_MAJOR, MAGIC, HDR_VERSION, FLAG_COMMITTED, FLAG_EXIT_TO_MAIN, field

CAP_L4S = 0x80
CAP_BANKED = 0x100
CAP_8K = 0x200
VMA = 0x20000280
MAX_STORED = 4096 + 3840

def lz4_block(data):
    """Deterministic standard LZ4 block, with 5 final literals."""
    out = bytearray()
    last = {}
    anchor = pos = 0
    def extra(n):
        while n >= 255:
            out.append(255)
            n -= 255
        out.append(n)
    while pos + 12 <= len(data):
        key = data[pos:pos+4]
        prev = last.get(key)
        last[key] = pos
        if prev is None or pos - prev > 65535:
            pos += 1
            continue
        n = 4
        while pos + n < len(data) - 5 and data[prev+n] == data[pos+n]:
            n += 1
        literals = pos - anchor
        match = n - 4
        out.append((min(literals,15)<<4)|min(match,15))
        if literals >= 15: extra(literals-15)
        out.extend(data[anchor:pos])
        out.extend(struct.pack("<H", pos-prev))
        if match >= 15: extra(match-15)
        pos += n
        anchor = pos
    literals = len(data) - anchor
    out.append(min(literals,15)<<4)
    if literals >= 15: extra(literals-15)
    out.extend(data[anchor:])
    return bytes(out)

def pack(banks, name, version, exit_main=False):
    if not 1 <= len(banks) <= 8:
        raise ValueError("1..8 code banks required")
    if any(not 2 <= len(b) <= 8192 for b in banks):
        raise ValueError("each code bank must contain 2..8192 bytes")
    directory = bytearray(b"FBK1" + bytes([len(banks), 0, 0, 0]))
    payload = bytearray()
    offset = 8 + 12 * len(banks)
    for raw in banks:
        compressed = lz4_block(raw)
        stored = compressed if len(compressed) < len(raw) else raw
        directory.extend(struct.pack("<HHHHI", offset, len(stored), len(raw), 0,
                                     zlib.crc32(raw)&0xffffffff))
        offset += len(stored)
        payload.extend(stored)
    logical = bytes(directory+payload)
    if len(logical) > MAX_STORED:
        raise ValueError(f"packed banks require {len(logical)} B; one slot holds {MAX_STORED} B")
    code, assets = logical[:4096], logical[4096:]
    caps = CAP_L4S | CAP_BANKED | (CAP_8K if max(map(len,banks)) > 4096 else 0)
    header = struct.pack("<4sHBBIIHH16s16sIIHH", MAGIC,HDR_VERSION,ABI_MAJOR,6,
                         len(code),zlib.crc32(code)&0xffffffff,0,
                         FLAG_COMMITTED | (FLAG_EXIT_TO_MAIN if exit_main else 0),
                         field(name,16),field(version,16),VMA,caps,len(assets),
                         zlib.crc32(assets)&0xffff if assets else 0)
    return header+code+assets

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("output",type=Path)
    ap.add_argument("banks",type=Path,nargs="+")
    ap.add_argument("--name",required=True)
    ap.add_argument("--ver",default="1.0")
    ap.add_argument("--exit-main",action="store_true")
    args = ap.parse_args()
    args.output.write_bytes(pack([p.read_bytes() for p in args.banks],args.name,args.ver,args.exit_main))

if __name__ == "__main__":
    main()
