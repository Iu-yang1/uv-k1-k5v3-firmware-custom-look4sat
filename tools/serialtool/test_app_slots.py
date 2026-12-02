import unittest

from app_slots import HEADER, ERR_SLOT, scan_slots


class SlotDiscoveryTest(unittest.TestCase):
    def test_old_and_new_capacity_with_holes(self):
        for count in (64, 71, 81, 84, 100):
            def request(slot):
                if slot >= count:
                    return ERR_SLOT, bytes(64)
                if slot == count - 1:
                    return 0, HEADER.pack(b"FAP1", 1, 1, 2, 60, 0, 0, 1,
                                          b"Last", b"1.0", 0x20000280, 0, 0, 0)
                return 2, bytes(64)
            slots = scan_slots(request)
            self.assertEqual(len(slots), count)
            self.assertEqual(slots[-1]["name"], "Last")
            self.assertTrue(slots[-1]["committed"])

    def test_missing_explicit_boundary(self):
        with self.assertRaises(ValueError):
            scan_slots(lambda slot: (2, bytes(64)))


if __name__ == "__main__":
    unittest.main()
