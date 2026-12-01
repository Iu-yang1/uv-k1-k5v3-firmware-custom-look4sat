"""Exercise the actual ENABLE_L4S_OFFLINE protocol branch and LCD."""
import ctypes as c
import unittest
from pathlib import Path
from simulator import Firmware
from protocol import body,OPEN

class OfflineLifecycle(unittest.TestCase):
    def setUp(self):
        self.fw=Firmware(Path(__file__).resolve().parents[2]/"build/host/l4s_offline_host.dll")
        self.lib=self.fw.lib
        for name in ("Host_StartOffline","Host_OfflineActive"):
            getattr(self.lib,name).restype=c.c_bool
        self.lib.Host_OfflinePair.argtypes=[c.c_uint32,c.c_uint32]
        self.lib.Host_OfflinePair.restype=c.c_uint8
        self.lib.Host_Render.argtypes=[c.c_void_p]
        self.lib.Host_DisplayText.argtypes=[c.c_uint]
        self.lib.Host_DisplayText.restype=c.c_char_p

    def test_offline_has_no_usb_watchdog_and_blocks_usb_takeover(self):
        self.assertTrue(self.lib.Host_StartOffline())
        self.lib.Host_Tick(10000)
        self.assertTrue(self.lib.Host_OfflineActive())
        self.assertEqual(4,self.fw.request(body(OPEN,1,123),10001)[5])
        self.assertTrue(self.lib.Host_OfflineActive())
        self.lib.Host_LocalStop()
        self.assertFalse(self.lib.Host_OfflineActive())

    def test_offline_ptt_freezes_both_legs_and_release_retunes(self):
        self.assertTrue(self.lib.Host_StartOffline())
        self.assertEqual(0,self.lib.Host_LocalPtt(1,10))
        self.assertEqual(4,self.lib.Host_OfflinePair(436796000,145849000))
        self.lib.Host_Tick(9000)
        self.assertTrue(self.lib.Host_OfflineActive())
        self.assertEqual(0,self.lib.Host_LocalPtt(0,9001))
        self.assertEqual(0,self.lib.Host_OfflinePair(436796000,145849000))
        self.assertEqual(0,self.lib.Host_Render(c.create_string_buffer(896)))
        self.assertIn(b"INT",self.lib.Host_DisplayText(0))
        self.assertEqual(b"RX 436.796",self.lib.Host_DisplayText(1))
        self.assertEqual(b"FM 00",self.lib.Host_DisplayText(2))

    def test_usb_session_still_expires(self):
        self.assertEqual(0,self.fw.request(body(OPEN,1,123),10)[5])
        self.lib.Host_Tick(1510)
        self.assertEqual(1,self.lib.Host_Leaves())
