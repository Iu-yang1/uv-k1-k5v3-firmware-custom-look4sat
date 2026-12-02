"""Export 128x56 content-frame PNGs using the same renderer and font tables as firmware.
The separately owned system status bar is intentionally not fabricated."""
import ctypes
from pathlib import Path
import struct
import sys
import zlib

from protocol import body, OPEN, MODE, PAIR, PTT, CW, CONTEXT, TONE, PROFILE, PASS_INFO
from simulator import Firmware


def png(path, frame):
    def chunk(kind, data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
    raw=bytearray()
    for y in range(56):
        raw.append(0)
        for x in range(128):
            raw.extend((24,36,20) if frame[y//8*128+x] & (1<<(y%8)) else (199,217,164))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+
        chunk(b"IHDR",struct.pack(">IIBBBBB",128,56,8,2,0,0,0))+
        chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b""))


def main(root):
    root.mkdir(parents=True,exist_ok=True)
    for name in ("disconnected","fm","cw","tx_hold","rx_only","polar","delta","ghz","seven_segment","cw_settings"):
        fw=Firmware()
        lib=fw.lib
        lib.Host_Render.argtypes=[ctypes.c_void_p]
        lib.Host_Key.argtypes=[ctypes.c_uint,ctypes.c_bool]
        lib.Host_DisplayFont.argtypes=[ctypes.c_uint8]
        seq=0
        def send(cmd,data=b""):
            nonlocal seq
            seq+=1
            reply=fw.request(body(cmd,seq,123,data),10)
            assert reply[5] <= 1,(name,cmd,reply[5])
        if name!="disconnected":
            send(OPEN)
            send(0x0714,b"\x01"+struct.pack("<Q",1796000000000))
            send(PROFILE,b"\x01"+struct.pack("<IIHI",436795000,145850000,100,0))
            send(MODE,bytes([3,3,0]) if name=="cw" else bytes(3))
            send(CONTEXT,struct.pack("<Hh16s",1370,340,b"SO-50"))
            rx=1300000000 if name=="ghz" else 436796230
            tx=0 if name=="rx_only" else 145849980
            send(PAIR,struct.pack("<IIBI",rx,tx,bool(tx),1))
            if name!="cw":send(TONE,struct.pack("<H",670))
            send(PASS_INFO,b"\x02"+struct.pack("<I",266))
            lib.Host_SampleRssi.argtypes=[ctypes.c_uint32,ctypes.c_uint16,ctypes.c_int16]
            lib.Host_SampleRssi(10,130,0)
            if name=="tx_hold":send(PTT,b"\x01"+struct.pack("<I",1))
            if name=="cw":send(CW,b"\x14\x04TEST")
            if name in ("polar","delta"):
                key=5 if name=="polar" else 6
                lib.Host_Key(key,True);lib.Host_Key(key,False)
            if name=="seven_segment":lib.Host_DisplayFont(2)
            if name=="cw_settings":lib.Host_CwMenuOpen()
        frame=ctypes.create_string_buffer(896)
        assert lib.Host_Render(frame)==0,name
        png(root/(name+".png"),frame.raw)


if __name__=="__main__":
    main(Path(sys.argv[1]))
