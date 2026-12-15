"""Exercise the actual C decoder with Python-generated FAP1/FBK1 packages."""
import ctypes as c
import random
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "App/apps"))
from pack_banked_app import pack

class PackageTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        so = Path(cls.tmp.name)/"bank.so"
        wrapper = '''
#include "app_banked.h"
#include <string.h>
typedef struct { const unsigned char *p; unsigned size; } Src;
static bool read_src(void *p,uint16_t off,void *out,uint16_t n){
    Src *s=p;if(off>s->size || n>s->size-off)return false;
    memcpy(out,s->p+off,n);return true;
}
int decode(const unsigned char *data,unsigned len,unsigned limit,unsigned index,
           unsigned char *out,uint32_t *crc){
    Src s={data,len};AppBankPackage p;AppBankDescriptor d;
    if(!APP_BankOpen(&p,read_src,&s,len,limit))return -1;
    if(!APP_BankLoad(&p,index,out,&d))return -2;
    *crc=d.crc;return d.raw;
}
'''
        f = Path(cls.tmp.name)/"wrapper.c"
        f.write_text(wrapper)
        subprocess.run(["gcc","-shared","-fPIC","-std=c11","-Wall","-Wextra","-Werror",
                        "-I",str(ROOT/"App/apps"),str(f),
                        str(ROOT/"App/apps/app_banked.c"),"-o",str(so)],check=True)
        cls.lib=c.CDLL(str(so))
        cls.lib.decode.argtypes=[c.c_void_p,c.c_uint,c.c_uint,c.c_uint,c.c_void_p,c.POINTER(c.c_uint32)]
        cls.lib.decode.restype=c.c_int
    @classmethod
    def tearDownClass(cls):
        if sys.platform == 'win32':
            from _ctypes import FreeLibrary
            FreeLibrary(cls.lib._handle)
        cls.tmp.cleanup()
    def decode(self,logical,limit,index):
        guard=bytes([0x5a])*16
        out=c.create_string_buffer(guard+bytes(limit)+guard)
        crc=c.c_uint32()
        n=self.lib.decode(logical,len(logical),limit,index,c.byref(out,16),c.byref(crc))
        self.assertEqual(out.raw[:16],guard)
        self.assertEqual(out.raw[16+limit:32+limit],guard)
        if n<0:return n,None
        raw=out.raw[16:16+n]
        self.assertEqual(crc.value,zlib.crc32(raw)&0xffffffff)
        self.assertEqual(out.raw[16+n:16+limit],bytes(limit-n))
        return n,raw
    def test_raw_and_compressed_banks(self):
        rng=random.Random(17)
        banks=[rng.randbytes(4096),b"ABCD"*1024,bytes(range(256))*16]
        blob=pack(banks,"test","1")
        self.assertEqual(struct.unpack_from("<I",blob,56)[0],0x180)
        self.assertGreater(len(blob),4096+64)
        for i,b in enumerate(banks):
            self.assertEqual(self.decode(blob[64:],4096,i),(len(b),b))
    def test_8k_requires_larger_execution_window(self):
        b=bytes(range(256))*32
        blob=pack([b],"large","1")
        self.assertEqual(struct.unpack_from("<I",blob,56)[0],0x380)
        self.assertLess(self.decode(blob[64:],4096,0)[0],0)
        self.assertEqual(self.decode(blob[64:],8192,0),(8192,b))
    def test_reject_bad_directory_and_backref(self):
        blob=bytearray(pack([b"A"*4096],"bad","1")[64:])
        for off,val in [(0,0),(4,0),(5,1),(8,0),(14,1)]:
            broken=bytearray(blob);broken[off]=val
            self.assertLess(self.decode(bytes(broken),4096,0)[0],0)
        # first token has one literal; following little-endian offset is zero.
        offset=struct.unpack_from("<H",blob,8)[0]
        blob[offset+2:offset+4]=b"\0\0"
        self.assertLess(self.decode(bytes(blob),4096,0)[0],0)
    def test_incompressible_overflow(self):
        with self.assertRaises(ValueError):
            pack([random.Random(5).randbytes(8192)],"too large","1")

if __name__=="__main__":unittest.main()
