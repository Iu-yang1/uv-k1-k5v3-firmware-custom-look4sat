import struct
import unittest

from protocol import body, OPEN, HELLO, PROFILE, CW_OPTIONS, KEEPALIVE
from simulator import Firmware


class CwPersistenceTest(unittest.TestCase):
    OLD = bytes([20, 70, 3, 30, 1, 0])
    NEW = bytes([25, 80, 4, 45, 3, 12])

    def setUp(self):
        self.fw = Firmware()
        self.lib = self.fw.lib
        self.lib.Host_IoReset()
        self.seq, self.now = 0, 10
        self.open_profile()

    def send(self, command, payload=b""):
        self.seq += 1
        self.now += 1
        return self.fw.request(body(command, self.seq, 123, payload), self.now)

    def open_profile(self):
        self.assertEqual(0, self.send(OPEN)[5])
        identity = bytes(range(16))
        self.assertEqual(0, self.send(PROFILE, b"\0" + identity + identity + b"SAT".ljust(16, b"\0"))[5])

    def options(self):
        return self.send(CW_OPTIONS, b"\0")[13:19]

    def bases(self):
        return struct.unpack_from("<II", self.send(PROFILE, b"\2"), 12+56)

    def save_bases(self, rx=435100000, tx=145900000):
        profile = self.send(PROFILE, b"\2")
        generation = struct.unpack_from("<I", profile, 12+74)[0]
        step = struct.unpack_from("<H", profile, 12+72)[0]
        return self.send(PROFILE, struct.pack("<BIIHI", 3, rx, tx, step, generation))

    def test_reference_commit_preserves_cw_and_survives_restart_without_confirmation(self):
        features = struct.unpack_from("<I", self.send(HELLO)[12:], 5)[0]
        self.assertTrue(features & 524288)
        before = self.bases()
        cw = self.options()
        receipt = self.save_bases()
        self.assertEqual((1, 23), (receipt[5], len(receipt)-12))
        self.assertEqual(before, self.bases(), "uncommitted references must not be applied")
        self.finish()
        self.assertEqual((435100000, 145900000), self.bases())
        self.assertEqual(cw, self.options())
        self.lib.Host_StoreRestart()
        self.lib.Host_Reset()
        self.open_profile()
        self.assertEqual((435100000, 145900000), self.bases())
        writes = self.lib.Host_StoreWrites()
        self.assertEqual(0, self.save_bases()[5])
        self.assertEqual(writes, self.lib.Host_StoreWrites())

    def test_reference_power_loss_retains_a_complete_pair(self):
        for interruption in range(65):
            self.setUp()
            self.save_bases()
            self.finish()
            self.assertEqual(1, self.save_bases(435101000, 145901000)[5])
            for _ in range(interruption):
                self.now += 5
                self.lib.Host_Tick(self.now)
            self.lib.Host_StoreRestart()
            self.lib.Host_Reset()
            self.open_profile()
            self.assertIn(self.bases(), ((435100000, 145900000), (435101000, 145901000)), interruption)

    def test_reference_flash_failure_preserves_old_runtime_and_slot(self):
        self.save_bases()
        self.finish()
        self.lib.Host_StoreCut(7)
        self.assertEqual(1, self.save_bases(435101000, 0)[5])
        self.finish(11)
        self.assertEqual((435100000, 145900000), self.bases())
        self.lib.Host_StoreCut(-1)
        self.lib.Host_StoreRestart()
        self.lib.Host_Reset()
        self.open_profile()
        self.assertEqual((435100000, 145900000), self.bases())

    def test_live_doppler_reference_updates_do_not_write_flash(self):
        self.save_bases()
        self.finish()
        writes = self.lib.Host_StoreWrites()
        for index in range(10):
            profile = self.send(PROFILE, b"\2")
            generation = struct.unpack_from("<I", profile, 12+74)[0]
            self.assertEqual(0, self.send(PROFILE, struct.pack("<BIIHI", 1,
                435100000+index*10, 145900000+index*10, 100, generation))[5])
        self.assertEqual(writes, self.lib.Host_StoreWrites())

    def test_reference_saves_are_isolated_by_satellite_and_support_receive_only(self):
        self.save_bases()
        self.finish()
        identity = bytes(reversed(range(16)))
        self.assertEqual(0, self.send(PROFILE, b"\0"+identity+identity+b"OTHER".ljust(16,b"\0"))[5])
        self.save_bases(145800000, 0)
        self.finish()
        self.assertEqual((145800000, 0), self.bases())
        self.lib.Host_StoreRestart()
        self.lib.Host_Reset()
        self.open_profile()
        self.assertEqual((435100000, 145900000), self.bases())

    def test_stale_reference_save_is_rejected_before_starting_flash(self):
        profile = self.send(PROFILE, b"\2")
        generation = struct.unpack_from("<I", profile, 12+74)[0]
        writes = self.lib.Host_StoreWrites()
        before = self.bases()
        self.assertEqual(9, self.send(PROFILE, struct.pack("<BIIHI", 3,
            435100000, 145900000, 100, (generation+1) & 0xffffffff))[5])
        self.assertEqual(writes, self.lib.Host_StoreWrites())
        self.assertEqual(before, self.bases())

    def finish(self, expected=9):
        for _ in range(200):
            self.now += 5
            self.lib.Host_Tick(self.now)
            phase = self.lib.Host_StorePhase()
            self.assertNotEqual(6, phase, "CW save must never wait for handset confirmation")
            if phase == expected:
                return
        self.fail(f"store phase {self.lib.Host_StorePhase()}, expected {expected}")

    def save(self, values):
        self.assertEqual(1, self.send(CW_OPTIONS, b"\2" + values)[5])
        self.finish()
        self.assertEqual(values, self.options())

    def test_capability_and_commit_before_applying_then_restart(self):
        features = struct.unpack_from("<I", self.send(HELLO)[12:], 5)[0]
        self.assertTrue(features & 262144)
        before = self.options()
        receipt = self.send(CW_OPTIONS, b"\2" + self.NEW)
        self.assertEqual((1, 23), (receipt[5], len(receipt) - 12))
        self.assertEqual(before, self.options(), "do not apply uncommitted CW settings")
        self.finish()
        self.assertEqual(self.NEW, self.options())
        self.lib.Host_StoreRestart()
        self.lib.Host_Reset()
        self.open_profile()
        self.assertEqual(self.NEW, self.options())
        writes = self.lib.Host_StoreWrites()
        self.assertEqual(0, self.send(CW_OPTIONS, b"\2" + self.NEW)[5])
        self.assertEqual(writes, self.lib.Host_StoreWrites(), "identical save must not wear flash")

    def test_power_loss_retains_complete_old_or_new_options(self):
        for interruption in range(65):
            self.setUp()
            self.save(self.OLD)
            self.assertEqual(1, self.send(CW_OPTIONS, b"\2" + self.NEW)[5])
            for _ in range(interruption):
                self.now += 5
                self.lib.Host_Tick(self.now)
            self.lib.Host_StoreRestart()
            self.lib.Host_Reset()
            self.open_profile()
            self.assertIn(self.options(), (self.OLD, self.NEW), interruption)

    def test_flash_failure_does_not_apply_new_options(self):
        self.save(self.OLD)
        self.lib.Host_StoreCut(7)
        self.assertEqual(1, self.send(CW_OPTIONS, b"\2" + self.NEW)[5])
        self.finish(11)
        self.assertEqual(self.OLD, self.options())
        self.lib.Host_StoreCut(-1)
        self.lib.Host_StoreRestart()
        self.lib.Host_Reset()
        self.open_profile()
        self.assertEqual(self.OLD, self.options())

    def test_duplicate_save_does_not_start_another_transaction(self):
        self.seq += 1
        request = body(CW_OPTIONS, self.seq, 123, b"\2" + self.NEW)
        first = self.fw.request(request, self.now + 1)
        second = self.fw.request(request, self.now + 2)
        self.assertEqual(1, first[5])
        self.assertEqual(1, second[5])
        self.assertEqual(first[24:28], second[24:28])
        self.finish()
        self.assertEqual(1, self.lib.Host_StoreErases())

    def test_watchdog_cancels_uncommitted_save_without_applying(self):
        self.save(self.OLD)
        self.assertEqual(1, self.send(CW_OPTIONS, b"\2" + self.NEW)[5])
        self.now += 1500
        self.lib.Host_Tick(self.now)
        self.assertEqual(3, self.send(KEEPALIVE)[5])
        self.lib.Host_StoreRestart()
        self.lib.Host_Reset()
        self.open_profile()
        self.assertEqual(self.OLD, self.options())


if __name__ == "__main__":
    unittest.main()
