"""Power-loss and transaction tests against the portable firmware store."""
import ctypes as c
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[2]


def image(generation):
    start = 1800000000000
    data = bytearray(332)
    struct.pack_into("<IQHHB3xII16s16sI", data, 256, 27607, start, 2, 5000,
                     1, 436795000, 145850000, bytes(range(16)), b"SO-50", 5000)
    struct.pack_into("<hHhhHh", data, 320, -2000, 3590, 100, 2000, 10, 200)
    struct.pack_into("<IHHIIHHIQQiii", data, 0, 0x3145344c, 1, 256, len(data),
                     generation, 1, 0, zlib.crc32(data[256:]), start, start + 10000,
                     280000000, 1150000000, 50)
    struct.pack_into("<II", data, 52, zlib.crc32(data[:52]), 0x54494d43)
    return bytes(data)


class EphStoreTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        lib = Path(temp.name) / "store.so"
        subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-shared",
                        "-fPIC", "-Os", "-I", str(ROOT / "App/app"),
                        str(ROOT / "App/app/l4s_ephemeris.c"),
                        str(ROOT / "App/app/l4s_eph_store.c"),
                        str(ROOT / "tools/l4s/eph_store_host.c"), "-o", str(lib)], check=True)
        cls.lib = c.CDLL(str(lib))
        for name, args, result in [
            ("Reset", [], None), ("Reboot", [], None), ("Tick", [c.c_uint32], None),
            ("Begin", [c.c_uint32]*3, c.c_bool),
            ("Put", [c.c_uint32, c.c_uint32, c.c_char_p, c.c_uint], c.c_bool),
            ("Finish", [c.c_uint32], c.c_bool), ("Cancel", [], None),
            ("Generation", [], c.c_uint32), ("Offset", [], c.c_uint32),
            ("Phase", [], c.c_uint8), ("Busy", [], c.c_bool),
            ("CorruptNext", [], None), ("ForeignData", [], None),
        ]:
            function = getattr(cls.lib, "EphHost"+name)
            function.argtypes, function.restype = args, result

    def setUp(self):
        self.lib.EphHostReset()

    def begin(self, generation):
        data = image(generation)
        self.assertTrue(self.lib.EphHostBegin(9, len(data), generation-1))
        for tick in range(18):
            self.lib.EphHostTick(tick)
        self.assertEqual(2, self.lib.EphHostPhase())
        return data

    def upload(self, data):
        for offset in range(0, len(data), 64):
            part = data[offset:offset+64]
            self.assertTrue(self.lib.EphHostPut(9, offset, part, len(part)))
            self.lib.EphHostTick(0)
            self.assertEqual(offset+len(part), self.lib.EphHostOffset())

    def commit(self, generation):
        data = self.begin(generation)
        self.upload(data)
        self.assertTrue(self.lib.EphHostFinish(9))
        self.lib.EphHostTick(0)
        self.lib.EphHostTick(1)
        self.assertEqual(generation, self.lib.EphHostGeneration())
        self.assertEqual(5, self.lib.EphHostPhase())

    def test_two_generations_and_reboot(self):
        self.commit(1)
        self.commit(2)
        self.lib.EphHostReboot()
        self.assertEqual(2, self.lib.EphHostGeneration())

    def test_power_loss_before_commit_preserves_previous(self):
        self.commit(1)
        self.upload(self.begin(2))
        self.lib.EphHostReboot()
        self.assertEqual(1, self.lib.EphHostGeneration())
        self.commit(2)

    def test_cancel_pending_program_and_retry(self):
        self.commit(1)
        data = self.begin(2)
        self.assertTrue(self.lib.EphHostPut(9, 0, data[:64], 64))
        self.lib.EphHostCancel()
        self.assertTrue(self.lib.EphHostBusy())
        self.lib.EphHostTick(1)
        self.assertEqual(7, self.lib.EphHostPhase())
        self.lib.EphHostReboot()
        self.assertEqual(1, self.lib.EphHostGeneration())
        self.commit(2)

    def test_stale_transaction_and_readback_error(self):
        self.commit(1)
        data = self.begin(2)
        self.assertFalse(self.lib.EphHostPut(8, 0, data[:64], 64))
        self.assertFalse(self.lib.EphHostPut(9, 64, data[:64], 64))
        self.lib.EphHostCorruptNext()
        self.assertTrue(self.lib.EphHostPut(9, 0, data[:64], 64))
        self.lib.EphHostTick(0)
        self.assertEqual(6, self.lib.EphHostPhase())
        self.assertEqual(1, self.lib.EphHostGeneration())

    def test_foreign_data_is_not_erased(self):
        self.commit(1)
        self.lib.EphHostForeignData()
        self.assertFalse(self.lib.EphHostBegin(9, len(image(2)), 1))

    def test_interrupted_erase_of_owned_inactive_bank(self):
        self.commit(1)
        self.commit(2)
        self.assertTrue(self.lib.EphHostBegin(9, len(image(3)), 2))
        self.lib.EphHostTick(0)
        self.lib.EphHostReboot()
        self.assertEqual(2, self.lib.EphHostGeneration())
        self.commit(3)
