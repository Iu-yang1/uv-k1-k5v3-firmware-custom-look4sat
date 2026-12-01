"""Exhaustively exercise the actual C journal encoding with a native compiler."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class JournalCodecTest(unittest.TestCase):
    def test_all_slots_and_backward_readers(self):
        source = r'''
#include "App/apps/app_journal_codec.h"
#include <assert.h>
int main(void) {
    bool seen[256] = {0};
    for (unsigned i = 0; i < APP_JOURNAL_SLOT_COUNT; ++i) {
        for (unsigned hand = 0; hand < 2; ++hand) {
            uint8_t code = app_journal_encode(i, hand);
            bool decoded_hand;
            assert(code != 0xfe && code != 0xff && !seen[code]);
            seen[code] = true;
            assert(app_journal_decode(code, &decoded_hand) == i);
            assert(decoded_hand == (bool)hand);
            if (i < 64)
                assert(code == (i | (hand ? 0x40 : 0)));
            else {
                assert((code & 0xc0) != 0x40);
                assert(code >= 64);
            }
        }
    }
    for (unsigned code = 200; code < 256; ++code) {
        bool hand;
        assert(app_journal_decode(code, &hand) >= APP_JOURNAL_SLOT_COUNT);
        assert(!hand);
    }
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "journal"
            subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT), "-x", "c", "-", "-o", str(exe)],
                           input=source, text=True, check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
