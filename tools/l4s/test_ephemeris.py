"""Compile and exercise the same portable C primitives intended for firmware."""
import ctypes as c
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class Clock(c.Structure):
    _fields_ = [("utc", c.c_uint64), ("tick", c.c_uint32), ("valid", c.c_bool)]


class Point(c.Structure):
    _fields_ = [(n, c.c_int16) for n in ("velocity", "rx", "tx")] + [
        ("az", c.c_uint16), ("el", c.c_int16)
    ]


class EphemerisTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        lib = Path(cls.temp.name) / "eph.so"
        subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-shared", "-fPIC", "-Os", str(ROOT / "App/app/l4s_ephemeris.c"),
                        "-o", str(lib)], check=True)
        cls.lib = c.CDLL(str(lib))
        signatures = {
            "ClockSync": ([c.POINTER(Clock), c.c_uint64, c.c_uint32], None),
            "ClockRead": ([c.POINTER(Clock), c.c_uint32, c.POINTER(c.c_uint64)], c.c_bool),
            "Interpolate": ([c.POINTER(Point), c.POINTER(Point), c.c_uint32,
                             c.c_uint32, c.POINTER(Point)], c.c_bool),
            "DecodePoint": ([c.c_uint8, c.c_char_p, c.c_uint, c.POINTER(Point)], c.c_bool),
            "Doppler": ([c.c_uint32, c.c_int16, c.c_bool, c.POINTER(c.c_int32)], c.c_bool),
            "Target": ([c.c_uint32, c.c_int32, c.c_int32, c.c_uint16,
                        c.POINTER(c.c_uint32)], c.c_bool),
        }
        for name, (args, result) in signatures.items():
            function = getattr(cls.lib, "L4S_Eph" + name)
            function.argtypes, function.restype = args, result

    def test_clock_wrap_and_invalid_boot(self):
        clock, utc = Clock(), c.c_uint64()
        self.assertFalse(self.lib.L4S_EphClockRead(c.byref(clock), 5, c.byref(utc)))
        self.lib.L4S_EphClockSync(c.byref(clock), 1800000000000, 0xfffffff0)
        self.assertTrue(self.lib.L4S_EphClockRead(c.byref(clock), 0x10, c.byref(utc)))
        self.assertEqual(utc.value, 1800000000032)
        self.assertTrue(self.lib.L4S_EphClockRead(c.byref(clock), 0x20, c.byref(utc)))
        self.assertEqual(utc.value, 1800000000048)

    def test_angles_and_signed_interpolation(self):
        a, b, out = Point(-200, 100, -100, 3590, 0), Point(200, -100, 100, 10, 100), Point()
        interp = self.lib.L4S_EphInterpolate
        self.assertTrue(interp(c.byref(a), c.byref(b), 2500, 5000, c.byref(out)))
        self.assertEqual((out.velocity, out.rx, out.tx, out.az, out.el), (0, 0, 0, 0, 50))
        self.assertTrue(interp(c.byref(b), c.byref(a), 2500, 5000, c.byref(out)))
        self.assertEqual(out.az, 0)
        self.assertTrue(interp(c.byref(a), c.byref(b), 5000, 5000, c.byref(out)))
        self.assertEqual(out.az, 10)
        self.assertFalse(interp(c.byref(a), c.byref(b), 5001, 5000, c.byref(out)))
        self.assertFalse(interp(c.byref(a), c.byref(b), 0, 0, c.byref(out)))

    def test_wire_encodings(self):
        import struct
        point = Point()
        data = struct.pack("<hHh", -14000, 3599, 900)
        self.assertTrue(self.lib.L4S_EphDecodePoint(1, data, len(data), c.byref(point)))
        self.assertEqual((point.velocity, point.az, point.el), (-14000, 3599, 900))
        data = struct.pack("<hhHh", 10000, -3500, 0, -900)
        self.assertTrue(self.lib.L4S_EphDecodePoint(2, data, len(data), c.byref(point)))
        self.assertEqual((point.rx, point.tx, point.az, point.el), (10000, -3500, 0, -900))
        self.assertFalse(self.lib.L4S_EphDecodePoint(1, data, len(data), c.byref(point)))
        invalid = struct.pack("<hHh", 0, 3600, 0)
        self.assertFalse(self.lib.L4S_EphDecodePoint(1, invalid, len(invalid), c.byref(point)))

    def test_doppler_against_float_reference(self):
        offset = c.c_int32()
        for base in (145850000, 436795000, 1296000000):
            for velocity in range(-16000, 16001, 137):
                for uplink in (False, True):
                    self.assertTrue(self.lib.L4S_EphDoppler(base, velocity, uplink, c.byref(offset)))
                    expected = base * velocity / 599584916 * (1 if uplink else -1)
                    self.assertLessEqual(abs(expected - offset.value), 0.5)

    def test_target_quantization_before_correction(self):
        target = c.c_uint32()
        f = self.lib.L4S_EphTarget
        self.assertTrue(f(436795000, 122, 10, 250, c.byref(target)))
        self.assertEqual(target.value, 436795010)
        self.assertTrue(f(436795000, 128, -10, 250, c.byref(target)))
        self.assertEqual(target.value, 436795240)
        self.assertFalse(f(436795000, 0, 0, 0, c.byref(target)))

    def test_bank_reader_contract(self):
        import struct
        import zlib
        start = 1800000000000

        class Bank(c.Structure):
            _fields_ = [("used", c.c_uint32), ("generation", c.c_uint32),
                        ("count", c.c_uint16), ("created", c.c_uint64),
                        ("valid_until", c.c_uint64), ("lat", c.c_int32),
                        ("lon", c.c_int32), ("alt", c.c_int32)]

        class Pass(c.Structure):
            _fields_ = [(name, c.c_uint32) for name in
                        ("norad", "rx", "tx", "duration", "points")] + [
                            ("start", c.c_uint64), ("count", c.c_uint16),
                            ("interval", c.c_uint16), ("encoding", c.c_uint8),
                            ("key", c.c_uint8 * 16), ("name", c.c_char * 17)]

        image = bytearray(332)
        struct.pack_into("<IQHHB3xII16s16sI", image, 256, 27607, start, 2, 5000,
                         1, 436795000, 145850000, bytes(range(16)), b"SO-50", 5000)
        struct.pack_into("<hHhhHh", image, 320, -2000, 3590, 100, 2000, 10, 200)
        struct.pack_into("<IHHIIHHIQQiii", image, 0, 0x3145344c, 1, 256, len(image),
                         7, 1, 0, zlib.crc32(image[256:]), start, start + 10000,
                         280000000, 1150000000, 50)
        struct.pack_into("<II", image, 52, zlib.crc32(image[:52]), 0x54494d43)
        callback_type = c.CFUNCTYPE(c.c_bool, c.c_void_p, c.c_uint32, c.c_void_p, c.c_uint)

        @callback_type
        def read(_ctx, offset, dest, length):
            if offset + length > len(image):
                return False
            c.memmove(dest, bytes(image[offset:offset + length]), length)
            return True

        bank, record, point = Bank(), Pass(), Point()
        load = self.lib.L4S_EphReadBank
        load.argtypes = [callback_type, c.c_void_p, c.POINTER(Bank)]
        load.restype = c.c_bool
        select = self.lib.L4S_EphReadPass
        select.argtypes = [callback_type, c.c_void_p, c.POINTER(Bank),
                           c.c_uint16, c.POINTER(Pass)]
        select.restype = c.c_bool
        sample = self.lib.L4S_EphAtTime
        sample.argtypes = [callback_type, c.c_void_p, c.POINTER(Pass),
                           c.c_uint64, c.POINTER(Point)]
        sample.restype = c.c_bool
        self.assertTrue(load(read, None, c.byref(bank)))
        self.assertEqual((bank.generation, bank.count, bank.used), (7, 1, 332))
        self.assertTrue(select(read, None, c.byref(bank), 0, c.byref(record)))
        self.assertEqual((record.norad, record.name), (27607, b"SO-50"))
        self.assertTrue(sample(read, None, c.byref(record), start + 2500, c.byref(point)))
        self.assertEqual((point.velocity, point.az, point.el), (0, 0, 150))
        self.assertTrue(sample(read, None, c.byref(record), start + 5000, c.byref(point)))
        self.assertFalse(sample(read, None, c.byref(record), start + 5001, c.byref(point)))
        image[56] ^= 1
        self.assertFalse(load(read, None, c.byref(bank)))
        image[56] ^= 1
        image[330] ^= 1
        self.assertFalse(load(read, None, c.byref(bank)))
