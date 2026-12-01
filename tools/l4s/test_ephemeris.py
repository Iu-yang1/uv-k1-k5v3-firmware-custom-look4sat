import struct
import unittest
from protocol import body, crc, OPEN, CLOSE
from simulator import Firmware

EPH = 0x0713
UTC = 1796000000

class EphemerisTest(unittest.TestCase):
    def setUp(self):
        self.fw=Firmware()
        self.lib=self.fw.lib
        self.lib.Host_EphClear()
        self.lib.Host_EphField.restype=__import__('ctypes').c_uint32
        self.seq=1
        self.session=1234
        self.now=100
        self.assertEqual(0,self.send(OPEN))

    def send(self,cmd,data=b''):
        result=self.fw.request(body(cmd,self.seq,self.session,data),self.now)[5]
        self.seq+=1
        return result

    def clock(self,ms=0):
        self.assertEqual(0,self.send(EPH,b'\x00'+struct.pack('<IH',UTC,ms)))

    def package(self,los=3500,rx=436795000):
        payload=struct.pack('<HhhHhhHhh',3590,100,-6000,10,300,0,30,100,6000)
        h=bytearray(80)
        struct.pack_into('<IIHHIIiiIHHH',h,0,0x3145344c,UTC,3,2000,rx,145850000,10,-20,0,10,crc(payload),0)
        h[44:60]=bytes(range(16));h[60:65]=b'SO-50'
        struct.pack_into('<I',h,76,los)
        return h,payload

    def upload(self,los=3500):
        h,p=self.package(los)
        self.assertEqual(1,self.send(EPH,b'\x01'+h))
        self.assertEqual(1,self.send(EPH,b'\x02\x00\x00'+p))
        self.assertEqual(1,self.send(EPH,b'\x03'))
        self.assertEqual(0,self.send(EPH,b'\x04'))

    def field(self,n):return self.lib.Host_EphField(n)

    def start(self):
        self.assertEqual(0,self.send(CLOSE))
        self.assertEqual(0,self.lib.Host_EphStart(self.now))

    def test_interpolation_and_exact_los_with_ptt_hold(self):
        self.upload();self.clock();self.start()
        self.assertEqual(3590,self.field(2))
        self.assertGreater(self.field(3),436795000)
        self.assertLess(self.field(4),145850000)
        self.lib.Host_Tick(self.now+1000)
        self.assertEqual(0,self.field(2))
        self.assertEqual(0,self.lib.Host_LocalPtt(1,self.now+1000))
        rx,tx,writes=self.field(3),self.field(4),self.lib.Host_Writes()
        self.lib.Host_Tick(self.now+3000)
        self.assertEqual((rx,tx,writes),(self.field(3),self.field(4),self.lib.Host_Writes()))
        self.assertEqual(1,self.field(0))
        self.lib.Host_Tick(self.now+3500)
        self.assertEqual((3,0,0),(self.field(1),self.field(5),self.field(6)))

    def test_power_cycle_and_cancel_preserve_previous_pass(self):
        self.upload()
        h,p=self.package(rx=437000000)
        self.assertEqual(1,self.send(EPH,b'\x01'+h))
        self.assertEqual(1,self.send(EPH,b'\x02\x00\x00'+p[:6]))
        self.lib.Host_Reset()
        self.assertEqual(10,self.lib.Host_EphStart(self.now))
        self.assertEqual(0,self.send(OPEN))
        self.clock();self.start()
        self.assertEqual(1,self.field(7))
        self.assertLess(self.field(3),436900000)

    def test_corrupt_payload_never_commits(self):
        self.upload()
        h,p=self.package()
        self.assertEqual(1,self.send(EPH,b'\x01'+h))
        p=bytearray(p);p[-1]^=1
        self.assertEqual(1,self.send(EPH,b'\x02\x00\x00'+p))
        self.assertEqual(5,self.send(EPH,b'\x03'))
        self.clock();self.start()
        self.assertEqual(1,self.field(7))

    def test_millisecond_wrap_and_independent_session(self):
        self.upload()
        self.lib.Host_Reset();self.now=0xfffffff0
        self.assertEqual(0,self.send(OPEN));self.clock();self.start()
        self.lib.Host_Tick((self.now+2000)&0xffffffff)
        self.assertEqual((1,2,10),(self.field(0),self.field(1),self.field(2)))
        self.now=(self.now+2100)&0xffffffff
        self.assertEqual(4,self.send(OPEN))

if __name__=='__main__':unittest.main()
