"""Exercise the production CDC completion callback without USB hardware."""
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class UsbCompletionTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        source = (ROOT / 'App/usb/usbd_cdc_if.c').read_text(encoding='utf-8')
        begin = source.index('void usbd_cdc_acm_bulk_in(')
        end = source.index('\n}', begin) + 2
        harness = Path(cls.temp.name) / 'completion.c'
        harness.write_text('''
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define CDC_MAX_MPS 64
#define CDC_IN_EP 0x81
#define ENABLE_L4S_CONTROL
static bool ep_tx_busy_flag, l4s_reply;
static int submit_result, submits;
static void L4S_ReplyComplete(bool *reply) { *reply = false; }
static int usbd_ep_start_write(uint8_t ep, const void *p, uint32_t n) {
    (void)ep; (void)p; (void)n; submits++; return submit_result;
}
''' + source[begin:end] + '''
void Host_Reset(int result) {
    submit_result=result; submits=0; ep_tx_busy_flag=l4s_reply=true;
}
int Host_Busy(void) { return ep_tx_busy_flag || l4s_reply; }
int Host_Submits(void) { return submits; }
''', encoding='utf-8')
        library = Path(cls.temp.name) / ('completion.dll' if os.name == 'nt' else 'completion.so')
        result = subprocess.run([shutil.which('gcc') or 'gcc', '-std=c11', '-Wall', '-Wextra',
                                 '-Werror', '-Wno-unused-parameter', '-shared', '-fPIC',
                                 str(harness), '-o', str(library)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.usbd_cdc_acm_bulk_in.argtypes = [ctypes.c_uint8, ctypes.c_uint32]

    @classmethod
    def tearDownClass(cls):
        if os.name == 'nt':
            import _ctypes
            _ctypes.FreeLibrary(cls.lib._handle)
        del cls.lib
        cls.temp.cleanup()

    def test_short_reply_completes_without_zlp(self):
        self.lib.Host_Reset(0)
        self.lib.usbd_cdc_acm_bulk_in(0x81, 63)
        self.assertEqual(0, self.lib.Host_Busy())
        self.assertEqual(0, self.lib.Host_Submits())

    def test_full_packet_keeps_buffer_until_zlp_completion(self):
        self.lib.Host_Reset(0)
        self.lib.usbd_cdc_acm_bulk_in(0x81, 64)
        self.assertEqual(1, self.lib.Host_Busy())
        self.lib.usbd_cdc_acm_bulk_in(0x81, 0)
        self.assertEqual(0, self.lib.Host_Busy())
        self.assertEqual(1, self.lib.Host_Submits())

    def test_failed_zlp_does_not_latch_endpoint_busy(self):
        self.lib.Host_Reset(-1)
        self.lib.usbd_cdc_acm_bulk_in(0x81, 128)
        self.assertEqual(0, self.lib.Host_Busy())
        self.assertEqual(1, self.lib.Host_Submits())
