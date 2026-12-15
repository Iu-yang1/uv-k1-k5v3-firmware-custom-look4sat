"""Compile the production native menu formatter and compare every legal value."""
import ctypes
import contextlib
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CASES = [
    ("SQL", 0, 9), ("ABR", 0, 61), ("AUTOLK", 0, 40), ("TOT", 5, 179),
    ("SAVE", 0, 5), ("SC_REV", 0, 104), ("RP_STE", 0, 10),
    ("D_PRE", 3, 99), ("D_HOLD", 5, 60), ("CW_FREQ", 0, 7),
    ("CW_SIDETONE_LEVEL", 0, 15), ("CW_KEY_WPM", 10, 45),
    ("CW_BKIN", 0, 1), ("CW_HANG", 1, 200), ("CW_MSG_REPEAT", 0, 127),
    ("CW_ROGER_DITS", 3, 20), ("SET_OFF", 0, 120),
]

def expected(name, v):
    gauge = (0, 0, 0)
    if name == "SQL":
        s = str(v)
    elif name in ("ABR", "AUTOLK", "TOT"):
        if name != "TOT" and v == 0:
            s = "OFF"
        elif name == "ABR" and v == 61:
            s = "ON"
        else:
            seconds = v * (15 if name == "AUTOLK" else 5) + (5 if name == "TOT" else 0)
            s = f"{seconds//60:02d}m:{seconds%60:02d}s"
            gauge = (4, 5 if name == "TOT" else 1,
                     {"ABR":60,"AUTOLK":40,"TOT":179}[name])
    elif name == "SC_REV":
        if not v:
            s = "STOP"
        elif v <= 80:
            s = f"CARRIER\n{v*250//1000:02d}s:{v*250%1000:03d}ms"
            gauge = (5, 1, 80)
        else:
            t = (v - 80) * 5
            s = f"TIMEOUT\n{t//60:02d}m:{t%60:02d}s"
            gauge = (5, 80, 104)
    elif name == "SET_OFF":
        s = "OFF" if not v else f"{v//60}h:{v%60:02d}m"
        if v:
            gauge = (4, 1, 120)
    else:
        s = {
            "SAVE": "OFF" if not v else f"1:{v}",
            "RP_STE": "OFF" if not v else f"{v}*100ms",
            "D_PRE": f"{v}*10ms", "D_HOLD": f"{v}s",
            "CW_FREQ": f"Tone\n{450+v*50} Hz",
            "CW_SIDETONE_LEVEL": f"Tone vol\n{v}" if v else "Tone vol\nOFF",
            "CW_KEY_WPM": f"{v} WPM",
            "CW_BKIN": "Break-In\nON" if v else "Break-In\nOFF",
            "CW_HANG": f"Hang\n{v*10} ms",
            "CW_MSG_REPEAT": f"{v} s", "CW_ROGER_DITS": f"Dah\n{v} dits",
        }[name]
    return s.encode(), gauge

class NativeMenuTest(unittest.TestCase):
    def test_all_values_and_gauges(self):
        with tempfile.TemporaryDirectory() as temp, contextlib.ExitStack() as cleanup:
            src = Path(temp)/"menu.c"
            so = Path(temp)/"menu.so"
            src.write_text('''
#include <stdio.h>
#include "menu_value.inc"
void run(unsigned k,int32_t v,char *text,uint8_t *gauge,const char *off){
    MenuValueContext c={v,k,text,gauge,gauge+1,gauge+2,off,snprintf};
    menu_value_render(&c);
}
''')
            subprocess.run(["gcc","-shared","-fPIC","-std=c11","-Wall","-Wextra","-Werror",
                            "-I",str(ROOT/"App/ui"),str(src),"-o",str(so)],check=True)
            lib=ctypes.CDLL(str(so))
            if os.name=='nt':
                from _ctypes import FreeLibrary
                cleanup.callback(FreeLibrary,lib._handle)
            lib.run.argtypes=[ctypes.c_uint,ctypes.c_int32,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_char_p]
            header=(ROOT/"App/ui/menu_value.h").read_text()
            for k,(name,lo,hi) in enumerate(CASES,1):
                self.assertIn("MV_"+name,header)
                for v in range(lo,hi+1):
                    text=ctypes.create_string_buffer(64)
                    gauge=(ctypes.c_uint8*3)()
                    lib.run(k,v,text,gauge,b"OFF")
                    self.assertEqual((text.value,tuple(gauge)),expected(name,v),(name,v))
            text=ctypes.create_string_buffer(64)
            gauge=(ctypes.c_uint8*3)()
            lib.run(2,0,text,gauge,b"")
            self.assertEqual(text.value,b"")

if __name__=="__main__":
    unittest.main()
