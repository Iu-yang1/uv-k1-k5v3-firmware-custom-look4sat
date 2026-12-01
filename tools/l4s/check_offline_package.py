#!/usr/bin/env python3
"""Validate linked overlay VMA, packed bytes, partition/size limits and build identity."""
import struct
import sys
import zlib
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"cmake"))
from pack_fw_assets import read_sections,build_id

def verify(elf):
    sections=read_sections(elf.read_bytes())
    payload=sections[".fw_assets"]
    for name in (".l4s_eph_code",".l4s_ui_code"):
        code=sections[name]
        assert 0<len(code)<=4096 and len(code)%4==0,(name,len(code))
        payload+=code
    base=elf.with_suffix("")
    image=Path(str(base)+".image.bin").read_bytes()
    pack=Path(str(base)+".assets.bin").read_bytes()
    binary=Path(str(base)+".bin").read_bytes()
    assert len(image)<=118*1024-512,len(image)
    assert len(pack)<=16384,len(pack)
    magic,version,header,length,crc,identity=struct.unpack_from("<IHHII16s",pack)
    assert (magic,version,header,length)==(0x31415746,1,32,len(payload))
    assert crc==zlib.crc32(payload) and pack[32:]==payload
    assert identity==build_id(sections[".note.gnu.build-id"])
    assert binary[:-16]==image+pack
    assert struct.unpack_from("<IIII",binary,len(binary)-16)==(0x54415746,len(image),len(pack),zlib.crc32(image+pack))
    map_text=Path(str(base)+".map").read_text()
    for name in (".l4s_eph_code",".l4s_ui_code"):
        assert any(line.startswith(name) and "0x20000280" in line for line in map_text.splitlines()),name
    print(f"Offline package: image {len(image)}, assets {len(pack)}, eph {len(sections['.l4s_eph_code'])}, UI {len(sections['.l4s_ui_code'])}; PASS")

if __name__=="__main__":
    verify(Path(sys.argv[1]))
