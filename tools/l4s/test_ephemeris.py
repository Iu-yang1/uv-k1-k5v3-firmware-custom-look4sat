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
