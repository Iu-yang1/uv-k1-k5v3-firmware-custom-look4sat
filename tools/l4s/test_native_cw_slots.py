"""Run the production NR7Y slot codec and all eight side-key message actions without RF."""
import ctypes
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

from test_cw_start import function

ROOT = Path(__file__).resolve().parents[2]


class NativeCwSlotsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="cw-slots-")
        folder = Path(cls.temp.name)
        codec = (ROOT / "App/app/cwmacro.c").read_text(encoding="utf-8")
        keyer = (ROOT / "App/app/cwkeyer.c").read_text(encoding="utf-8")
        actions = (ROOT / "App/app/action.c").read_text(encoding="utf-8")
        menu = (ROOT / "App/app/menu.c").read_text(encoding="utf-8")
        harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define ENABLE_CW_MODULATOR 1
#include "cwmacro.h"
#define CW_MACRO_DEBUG 0
#define CW_KEYER_DEBUG 0
#define MODULATION_CW 3
static uint8_t memory[2][CW_MACRO_BLOCK_SIZE*4];
static unsigned bank,writes,starts;
static bool fail_write,editing,gIsInSubMenu;
static struct {int Modulation;} tx,rx,*gTxVfo=&tx,*gCurrentVfo=&rx;
bool gCW_PlaybackActive,gCW_PlaybackRepeat;
uint8_t gCW_PlaybackMacroIndex;
static bool s_play_long_dah;
static char s_playback_buf[CW_MACRO_MAX_LEN*2+1];
static void PY25Q16_ReadBuffer(unsigned address,void *out,unsigned n) {
    assert(address>=CW_MACRO1_EEPROM_ADDR && address+n<=CW_MACRO1_EEPROM_ADDR+sizeof(memory[0]));
    memcpy(out,memory[bank]+address-CW_MACRO1_EEPROM_ADDR,n);
}
static void PY25Q16_WriteBuffer(unsigned address,const void *in,unsigned n,bool ignored) {
    (void)ignored;writes++;
    if(!fail_write)memcpy(memory[bank]+address-CW_MACRO1_EEPROM_ADDR,in,n);
}
static bool MENU_IsEditingCwMessage(void){return editing||gIsInSubMenu;}
void CW_ClearTxDisplay(void){}
void CW_StopPlayback(void){gCW_PlaybackActive=gCW_PlaybackRepeat=false;}
static void CW_BeginPlayback(bool repeat,unsigned speed){
    (void)speed;starts++;gCW_PlaybackActive=s_playback_buf[0]!=0;gCW_PlaybackRepeat=repeat;
}
'''
        harness += re.search(r"static const uint16_t MACRO_ADDRS\[.*?\n};", codec, re.S)[0]
        for signature in (
            "bool CW_ValidateChar(", "uint8_t compute_macro_checksum(",
            "static uint8_t ReadMacro(", "uint8_t CW_GetMacroLength(", "uint8_t CW_LoadMacro(", "void CW_SaveMacro(",
            "static bool MacroMatches(", "bool CW_SaveMacroText(",
        ):
            harness += "\n" + function(codec, signature)
        harness += "\n" + function(keyer, "void CW_StartMacroPlayback(")
        for kind in ("Play", "Repeat"):
            for slot in range(1, 5):
                harness += "\n" + function(actions, f"static void ACTION_{kind}CWMsg{slot}(void)\n{{")
        harness += r'''
#define MENU_EDIT_CAPACITY 92
#define MENU_CW_MSG1 0
#define MENU_CW_MSG4 3
#define DISPLAY_MENU 1
#define KEY_0 0
#define BEEP_500HZ_60MS_DOUBLE_BEEP_OPTIONAL 2
#define BEEP_1KHZ_60MS_OPTIONAL 1
typedef unsigned KEY_Code_t;
static char edit[93];
static int edit_index,edit_char_index,gRequestDisplayScreen,gSubMenuSelection,gBeepToPlay;
static KEY_Code_t edit_last_key;
static bool edit_is_uppercase;
static unsigned selected_slot;
static bool MENU_IsEditingText(void){return true;}
static bool MENU_IsCwMessage(void){return true;}
static unsigned MENU_TextLimit(void){return 92;}
static int UI_MENU_GetCurrentMenuId(void){return (int)selected_slot;}
static bool GPIO_IsPttPressed(void){return false;}
#define CW_INACTIVE 0
#define FUNCTION_TRANSMIT 1
static unsigned gCW_State;
static unsigned gCurrentFunction;
static bool gAskForConfirmation,gFlagRefreshSetting,gCwKeyInputCheckFailed,gCwNoKeyerError;
static unsigned gInputBoxIndex;
static void BACKLIGHT_TurnOn(void){}
'''
        harness += re.search(r"static const char\* const char_map\[10\] = \{.*?\n};", menu, re.S)[0]
        harness += "\n" + function(menu, "static bool MENU_CwMessageBusy(")
        input_source = menu[menu.index("static void MENU_Key_0_to_9("):]
        save_source = menu[menu.index("static void MENU_Key_MENU("):]
        exit_source = menu[menu.index("static void MENU_Key_EXIT("):]
        harness += "\nvoid input(KEY_Code_t Key,bool bKeyHeld){\n" + function(input_source, "if (MENU_IsEditingText())") + "\n}\n"
        harness += "\nvoid accept(bool bKeyHeld){\n" + function(save_source, "if (MENU_IsEditingCwMessage())") + "\n}\n"
        harness += "\nstatic void begin_edit(void){\n" + function(save_source, "if ((UI_MENU_GetCurrentMenuId() >= MENU_CW_MSG1") + "\n}\n"
        harness += "\nvoid exit_edit(bool bKeyPressed,bool bKeyHeld){\n" + function(exit_source, "if (MENU_IsEditingText())") + "\n}\n"
        harness += r'''
void reset(void){
    memset(memory,255,sizeof(memory));bank=writes=starts=gCurrentFunction=0;fail_write=editing=gIsInSubMenu=false;
    tx.Modulation=rx.Modulation=MODULATION_CW;CW_StopPlayback();
}
void select_bank(unsigned value){assert(value<2);bank=value;}
void failure(bool value){fail_write=value;}
void mode(unsigned value){tx.Modulation=rx.Modulation=value;}
void edit_mode(bool value){editing=value;}
void action(unsigned slot,bool repeat){
    void (*play[])(void)={ACTION_PlayCWMsg1,ACTION_PlayCWMsg2,ACTION_PlayCWMsg3,ACTION_PlayCWMsg4};
    void (*loop[])(void)={ACTION_RepeatCWMsg1,ACTION_RepeatCWMsg2,ACTION_RepeatCWMsg3,ACTION_RepeatCWMsg4};
    assert(slot<4);(repeat?loop:play)[slot]();
}
const char *playing(void){return s_playback_buf;}
unsigned write_count(void){return writes;}
unsigned start_count(void){return starts;}
bool active(void){return gCW_PlaybackActive;}
bool repeat(void){return gCW_PlaybackRepeat;}
void corrupt(unsigned slot){memory[bank][slot*48+47]^=1;}
void editor(unsigned slot){selected_slot=slot;gSubMenuSelection=1;gIsInSubMenu=true;edit_index=-1;begin_edit();}
int cursor(void){return edit_index;}
bool editor_open(void){return gIsInSubMenu;}
const char *draft(void){return edit;}
void fill(char value){memset(edit,value,92);edit[92]=0;}
void radio_tx(bool value){gCurrentFunction=value?FUNCTION_TRANSMIT:0;}
'''
        source = folder / "slots.c"
        source.write_text(harness, encoding="utf-8")
        library = folder / ("slots.dll" if os.name == "nt" else "slots.so")
        compiler = os.environ.get("L4S_HOST_CC", "gcc")
        subprocess.run([compiler, "-std=c11", "-Wall", "-Wextra", "-Werror", "-shared",
                        "-fPIC", "-I", str(ROOT / "App/app"), str(source), "-o", str(library)], check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.CW_SaveMacroText.argtypes = [ctypes.c_uint8, ctypes.c_char_p]
        cls.lib.CW_SaveMacroText.restype = ctypes.c_bool
        cls.lib.CW_LoadMacro.argtypes = [ctypes.c_uint8, ctypes.c_void_p, ctypes.c_uint8]
        cls.lib.playing.restype = ctypes.c_char_p
        cls.lib.draft.restype = ctypes.c_char_p

    @classmethod
    def tearDownClass(cls):
        if os.name == "nt":
            import _ctypes
            _ctypes.FreeLibrary(cls.lib._handle)
        del cls.lib
        cls.temp.cleanup()

    def setUp(self):
        self.lib.reset()

    def load(self, slot):
        buffer = ctypes.create_string_buffer(93)
        self.lib.CW_LoadMacro(slot, buffer, len(buffer))
        return buffer.value

    def test_text_is_saved_in_each_original_slot_and_side_keys_read_that_slot(self):
        for slot in range(4):
            text = f"CQ DE BA7OPF {slot}".encode()
            self.assertTrue(self.lib.CW_SaveMacroText(slot, text))
            for repeat in (False, True):
                self.lib.CW_StopPlayback()
                self.lib.action(slot, repeat)
                self.assertTrue(self.lib.active())
                self.assertEqual(text, self.lib.playing())
                self.assertEqual(repeat, bool(self.lib.repeat()))

    def test_original_encoded_slots_prosigns_and_spacing_remain_compatible(self):
        text = b"  CQ   DE A/B  " + bytes(range(1, 7)) + b" "
        self.assertTrue(self.lib.CW_SaveMacroText(0, text))
        self.assertEqual(b"CQ DE A/B " + bytes(range(1, 7)), self.load(0))
        writes = self.lib.write_count()
        self.assertTrue(self.lib.CW_SaveMacroText(0, text))
        self.assertEqual(writes, self.lib.write_count())

    def test_limit_counts_symbols_and_never_truncates_or_writes_invalid_input(self):
        text = b" ".join([b"A"] * 46)
        self.assertTrue(self.lib.CW_SaveMacroText(0, text))
        for bad in (text + b"A", b"CALL!", b"abc", b"\x07", b"\xff"):
            writes = self.lib.write_count()
            self.assertFalse(self.lib.CW_SaveMacroText(0, bad))
            self.assertEqual(writes, self.lib.write_count())
            self.assertEqual(text, self.load(0))
        self.assertFalse(self.lib.CW_SaveMacroText(4, b"CQ"))

    def test_write_failure_is_reported_and_corrupt_slots_never_play(self):
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"OLD"))
        self.lib.failure(True)
        self.assertFalse(self.lib.CW_SaveMacroText(0, b"NEW"))
        self.assertFalse(self.lib.CW_SaveMacroText(0, b""))
        self.assertEqual(b"OLD", self.load(0))
        self.lib.corrupt(0)
        self.lib.action(0, True)
        self.assertFalse(self.lib.active())
        self.assertFalse(self.lib.repeat())

    def test_empty_slot_and_non_cw_never_leave_playback_or_repeat_queued(self):
        self.lib.action(0, True)
        self.assertFalse(self.lib.active())
        self.assertFalse(self.lib.repeat())
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"CQ"))
        for mode in (0, 1, 2):
            self.lib.mode(mode)
            self.lib.action(0, True)
            self.assertFalse(self.lib.active())
            self.assertFalse(self.lib.repeat())
        self.assertEqual(0, self.lib.start_count())

    def test_editing_cannot_play_and_configuration_banks_keep_separate_messages(self):
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"BANK A"))
        self.lib.select_bank(1)
        self.assertEqual(b"", self.load(0))
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"BANK B"))
        self.lib.select_bank(0)
        self.assertEqual(b"BANK A", self.load(0))
        self.lib.edit_mode(True)
        self.lib.action(0, False)
        self.assertFalse(self.lib.active())
        self.assertEqual(0, self.lib.start_count())
        self.lib.edit_mode(False)
        self.lib.action(0, False)
        self.assertEqual(b"BANK A", self.lib.playing())

    def test_keypad_editor_can_create_a_message_without_keying_it(self):
        self.lib.editor(2)
        self.lib.input(2, False)  # A
        self.lib.accept(False)   # Next position, no write.
        self.lib.input(7, True)   # Long press: 7.
        self.lib.accept(False)
        self.lib.input(0, False)  # Word space.
        self.lib.accept(False)
        self.lib.input(6, False)  # M
        self.lib.accept(True)    # Hold MENU: save.
        self.assertEqual(b"A7 M", self.load(2))
        self.assertFalse(self.lib.editor_open())
        self.assertEqual(0, self.lib.start_count())
        self.lib.action(2, False)
        self.assertEqual(b"A7 M", self.lib.playing())

    def test_multitap_filters_unsupported_punctuation_and_opens_existing_text(self):
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"OLD " + bytes([1])))
        self.lib.editor(0)
        self.assertTrue(self.lib.draft().startswith(b"OLD \x01"))
        writes = self.lib.write_count()
        for _ in range(35):
            self.lib.input(1, False)
            self.assertIn(self.lib.draft()[0], b".,-(/+=1")
        self.assertEqual(writes, self.lib.write_count())  # Editing never writes.

    def test_overlength_save_keeps_editor_open_and_the_previous_slot(self):
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"OLD"))
        self.lib.editor(0)
        self.lib.fill(ord("A"))
        writes = self.lib.write_count()
        self.lib.accept(True)
        self.assertTrue(self.lib.editor_open())
        self.assertEqual(b"OLD", self.load(0))
        self.assertEqual(writes, self.lib.write_count())

    def test_exit_moves_cursor_back_or_discards_draft_without_writing(self):
        self.assertTrue(self.lib.CW_SaveMacroText(0, b"OLD"))
        self.lib.editor(0)
        self.lib.input(2, False)
        self.lib.accept(False)
        self.lib.exit_edit(False, False)
        self.assertEqual(0, self.lib.cursor())
        writes = self.lib.write_count()
        self.lib.exit_edit(False, False)
        self.assertFalse(self.lib.editor_open())
        self.assertEqual(b"OLD", self.load(0))
        self.assertEqual(writes, self.lib.write_count())
        self.lib.accept(True)
        self.assertEqual(b"OLD", self.load(0))
        self.assertEqual(writes, self.lib.write_count())

    def test_radio_tx_blocks_both_opening_and_saving_the_editor(self):
        self.lib.radio_tx(True)
        self.lib.editor(0)
        self.assertEqual(-1, self.lib.cursor())
        self.assertEqual(0, self.lib.write_count())
        self.lib.radio_tx(False)
        self.lib.editor(0)
        self.lib.input(2, False)
        self.lib.radio_tx(True)
        self.lib.accept(True)
        self.assertTrue(self.lib.editor_open())
        self.assertEqual(0, self.lib.write_count())
        self.lib.radio_tx(False)
        self.lib.accept(True)
        self.assertEqual(b"A", self.load(0))


if __name__ == "__main__":
    unittest.main()
