"""End-to-end L4E2 wire protocol against production C, with simulated NOR."""
import struct
import unittest
import zlib
from protocol import body, OPEN, CLOSE, HELLO
from simulator import Firmware

EPH = 0x0714
UTC = 1796000000000

def package(generation=1, rx=436795000, second=False):
    def record(start, name):
        header=bytearray(80)
        struct.pack_into('<IQHHB',header,0,27607,start,3,2000,1)
        struct.pack_into('<II',header,20,rx,145850000)
        header[28:44]=bytes(range(16))
        header[44:44+len(name)]=name
        struct.pack_into('<I',header,60,3500)
        struct.pack_into('<BBHHHii',header,64,0,0,10,670,0,10,-20)
        return bytes(header)+struct.pack('<hHhhHhhHh',-12000,3590,100,0,10,300,12000,30,100)
    payload=record(UTC,b'SO-50')+(record(UTC+10000,b'SO-50 next') if second else b'')
    h=bytearray(256)
    struct.pack_into('<IHHIIHHIQQiii',h,0,0x3245344c,2,256,len(payload)+256,generation,2 if second else 1,0,zlib.crc32(payload),UTC,UTC+20000,0,0,0)
    struct.pack_into('<II',h,52,zlib.crc32(h[:52]),0x54494d43)
    return bytes(h)+payload

class EphemerisTest(unittest.TestCase):
    def setUp(self):
        self.fw=Firmware();self.lib=self.fw.lib;self.lib.Host_EphClear()
        self.lib.Host_EphField.restype=__import__('ctypes').c_uint32
        self.seq=1;self.session=1234;self.now=100
        self.assertEqual(0,self.send(OPEN)[5])
    def send(self,cmd,data=b''):
        result=self.fw.request(body(cmd,self.seq,self.session,data),self.now)
        self.seq+=1
        if self.lib.Host_EphCut():raise InterruptedError('simulated torn NOR operation')
        return result
    def status(self):
        r=self.send(EPH,b'\0');self.assertEqual(0,r[5]);self.assertEqual(30,len(r));return r[12:]
    def clock(self,ms=0):
        self.assertEqual(0,self.send(EPH,b'\1'+struct.pack('<Q',UTC+ms))[5])
    def begin(self,image,gen=0,transaction=12):
        return self.send(EPH,b'\2'+struct.pack('<III',transaction,len(image),gen))[5]
    def ready(self,phase):
        for _ in range(30):
            s=self.status()
            if s[1]==phase and not s[2]:return s
        self.fail('phase did not reach '+str(phase))
    def upload(self,image=None,gen=0,transaction=12):
        image=package(gen+1) if image is None else image
        self.assertEqual(1,self.begin(image,gen,transaction));self.ready(2)
        for off in range(0,len(image),64):
            self.assertEqual(1,self.send(EPH,b'\3'+struct.pack('<II',transaction,off)+image[off:off+64])[5])
            self.assertEqual(min(off+64,len(image)),struct.unpack_from('<I',self.status(),12)[0])
        self.assertEqual(1,self.send(EPH,b'\4'+struct.pack('<I',transaction))[5])
        return self.ready(5)
    def field(self,n):return self.lib.Host_EphField(n)
    def start(self):
        self.assertEqual(0,self.send(CLOSE)[5]);self.assertEqual(0,self.lib.Host_EphStart(self.now))
    def test_clock_is_independent_of_storage_and_reanchors_on_reconnect(self):
        import ctypes
        self.lib.Host_EphUtc.restype=ctypes.c_uint64
        self.lib.Host_EphUtc.argtypes=[ctypes.c_uint32]
        self.lib.Host_EphForeign(0)
        self.lib.Host_EphForeign(1)
        self.clock()
        self.assertEqual(0,self.lib.Host_EphInitialized())
        self.assertEqual(UTC+123,self.lib.Host_EphUtc(self.now+123))
        self.assertEqual(0,self.send(CLOSE)[5])
        self.session+=1
        self.now+=600
        self.assertEqual(0,self.send(OPEN)[5])
        self.clock(20000)
        self.assertEqual(UTC+20123,self.lib.Host_EphUtc(self.now+123))
        self.assertEqual(5,self.send(EPH,b'\x01'+struct.pack('<Q',0))[5])
        self.assertEqual(UTC+20123,self.lib.Host_EphUtc(self.now+123))
        self.lib.Host_Reset()
        self.assertEqual(0,self.lib.Host_EphUtc(self.now))

    def test_legacy_protocol_is_not_advertised_or_dispatched(self):
        h=self.send(HELLO)
        bits=struct.unpack_from('<I',h,17)[0]
        self.assertTrue(bits&65536);self.assertFalse(bits&32768)
        self.assertEqual(6,self.send(0x0713,b'\0')[5])
    def test_interpolation_and_exact_los_with_ptt_hold(self):
        self.upload();self.clock();self.start()
        self.assertEqual(3590,self.field(2));self.assertGreater(self.field(3),436795000);self.assertLess(self.field(4),145850000)
        self.lib.Host_Tick(self.now+1000);self.assertEqual(0,self.field(2))
        self.assertEqual(0,self.lib.Host_LocalPtt(1,self.now+1000))
        rx,tx,writes=self.field(3),self.field(4),self.lib.Host_Writes()
        self.lib.Host_Tick(self.now+3000);self.assertEqual((rx,tx,writes),(self.field(3),self.field(4),self.lib.Host_Writes()))
        self.lib.Host_Tick(self.now+3500);self.assertEqual((3,0,0),(self.field(1),self.field(5),self.field(6)))
    def test_manual_linear_dial_park_inverting_and_noninverting(self):
        self.upload();self.clock();self.start()
        rx,tx=self.field(3),self.field(4)
        self.assertEqual(0,self.lib.Host_EphTune(1))
        self.assertEqual((rx+10,tx),(self.field(3),self.field(4)))
        self.assertEqual(0,self.lib.Host_EphTune(0))
        self.assertEqual(0,self.lib.Host_EphTune(1))
        self.assertEqual((rx+20,tx-10),(self.field(3),self.field(4)))
        self.assertEqual(0,self.lib.Host_EphTune(0))
        self.assertEqual(0,self.lib.Host_EphTune(1))
        self.assertEqual((rx+30,tx),(self.field(3),self.field(4)))
        self.assertEqual(0,self.lib.Host_EphTune(0))
        self.assertEqual(0,self.lib.Host_EphTune(1))
        self.assertEqual((rx+30,tx+10),(self.field(3),self.field(4)))
        self.assertEqual(0,self.lib.Host_LocalPtt(1,self.now))
        self.assertEqual(4,self.lib.Host_EphTune(1))
        self.assertEqual((rx+30,tx+10),(self.field(3),self.field(4)))
    def test_bounded_scan_wraps_and_stops_on_ptt(self):
        self.upload();self.clock();self.start()
        rx,tx=self.field(3),self.field(4)
        self.lib.Host_TrackingView(2)
        self.assertEqual(10,self.lib.Host_EphTune(4))
        self.assertEqual(0,self.lib.Host_EphTune(2))
        for _ in range(2):self.assertEqual(0,self.lib.Host_EphTune(1))
        self.assertEqual(0,self.lib.Host_EphTune(3))
        self.assertEqual(0,self.lib.Host_EphTune(4))
        self.assertEqual(7,self.field(10))
        self.assertEqual(0,self.lib.Host_EphTune(5))
        self.assertEqual((rx,tx),(self.field(3),self.field(4)))
        self.assertEqual(0,self.lib.Host_EphTune(5))
        self.assertEqual((rx+10,tx),(self.field(3),self.field(4)))
        self.assertEqual(0,self.lib.Host_LocalPtt(1,self.now))
        self.assertEqual(3,self.field(10))
        self.assertEqual(4,self.lib.Host_EphTune(5))
        self.assertEqual((rx+10,tx),(self.field(3),self.field(4)))
    def test_direct_reference_entry_and_independent_dial_step(self):
        self.upload();self.clock();self.start()
        self.lib.Host_TrackingView(2)
        self.lib.Host_OperatorKey(3,100)
        for digit in '43679525':self.lib.Host_OperatorKey(int(digit),100)
        self.assertEqual(0,self.lib.Host_OperatorKey(10,100))
        old=self.field(3)
        self.assertEqual(0,self.lib.Host_OperatorKey(4,100))
        self.assertEqual(0,self.lib.Host_OperatorKey(11,100))
        self.assertGreater(self.field(3),old)
    def test_multi_pass_selection_and_clock_reset(self):
        self.upload(package(second=True));self.clock()
        self.assertEqual(0,self.send(CLOSE)[5])
        self.assertEqual(0,self.lib.Host_EphSelect(1));self.assertEqual(0,self.field(8))
        self.assertEqual(0,self.lib.Host_EphSelect(1));self.assertEqual(1,self.field(8))
        self.assertEqual(0,self.lib.Host_EphStart(self.now));self.assertEqual(1,self.field(1))
        self.lib.Host_Reset();self.assertEqual(10,self.lib.Host_EphStart(self.now))
    def test_power_cycle_preserves_previous_pass(self):
        self.upload();new=package(2,437000000)
        self.assertEqual(1,self.begin(new,1));self.ready(2)
        self.assertEqual(1,self.send(EPH,b'\3'+struct.pack('<II',12,0)+new[:64])[5])
        self.lib.Host_Reset();self.assertEqual(10,self.lib.Host_EphStart(self.now))
        self.assertEqual(0,self.send(OPEN)[5]);self.clock();self.start()
        self.assertEqual(1,self.field(7));self.assertLess(self.field(3),436900000)
    def test_corrupt_payload_never_commits(self):
        self.upload();new=bytearray(package(2));new[-1]^=1
        self.assertEqual(1,self.begin(new,1));self.ready(2)
        for off in range(0,len(new),64):
            self.assertEqual(1,self.send(EPH,b'\3'+struct.pack('<II',12,off)+new[off:off+64])[5]);self.status()
        self.assertEqual(1,self.send(EPH,b'\4'+struct.pack('<I',12))[5])
        self.ready(6);self.clock();self.start();self.assertEqual(1,self.field(7))
    def test_foreign_slots_are_not_erased(self):
        self.lib.Host_EphForeign(0)
        self.assertEqual(4,self.begin(package()))
    def test_foreign_ownership_sector_blocks_claim(self):
        self.lib.Host_EphForeign(2)
        self.assertEqual(4,self.begin(package()))

    def test_torn_nor_operations_recover_old_or_new_and_allow_retry(self):
        # Claim, 16 sector erases, N page fragments, final commit marker.
        for previous in (1,2):
            candidate=package(previous+1,437000000)
            count=16+(len(candidate)+63)//64+1+(previous==1)
            for operation in range(1,count+1):
                for length in (1,0xffffffff):
                    with self.subTest(previous=previous,operation=operation,length=length):
                        self.lib.Host_Reset();self.lib.Host_EphClear()
                        self.session+=1;self.seq=1;self.now=100
                        self.assertEqual(0,self.send(OPEN)[5])
                        self.upload()
                        if previous==2:self.upload(package(2),gen=1)
                        self.lib.Host_EphFault(operation,length)
                        with self.assertRaises(InterruptedError):
                            self.upload(candidate,gen=previous)
                        self.lib.Host_Reset();self.session+=1;self.seq=1
                        self.assertEqual(0,self.send(OPEN)[5])
                        generation=struct.unpack_from('<I',self.status(),4)[0]
                        self.assertIn(generation,(previous,previous+1))
                        self.upload(package(generation+1),gen=generation)
                        self.assertEqual(generation+1,self.field(7))

    def test_millisecond_wrap_and_independent_session(self):
        self.upload();self.lib.Host_Reset();self.now=0xfffffff0
        self.assertEqual(0,self.send(OPEN)[5]);self.clock();self.start()
        self.lib.Host_Tick((self.now+2000)&0xffffffff)
        self.assertEqual((1,2,10),(self.field(0),self.field(1),self.field(2)))
        self.now=(self.now+2100)&0xffffffff;self.assertEqual(4,self.send(OPEN)[5])
if __name__=='__main__':unittest.main()
