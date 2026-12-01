#!/usr/bin/env python3
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from app_assets import Assets

a = Assets("FLASHMAP")
a.text("T_TITLE", "FLASH MAP")
a.table(
    "T_ZONE",
    [
        "CONFIG 0",
        "CALIBRATION",
        "CAL RESERVE",
        "BOOT LOGO",
        "SHARED EXT",
        "RX/TX LOG",
        "CONFIG 1",
        "CONFIG 2",
        "CONFIG 3",
        "CONFIG 4",
        "STATE A",
        "STATE B",
        "EXTRA ASSETS",
        "EPHEMERIS A",
        "EPHEMERIS B",
        "FW0 ASSETS",
        "FW1 ASSETS",
        "FW2 ASSETS",
        "FW3 ASSETS",
        "FW4 ASSETS",
        "SONIC 4K",
        "SECURITY 1",
        "SECURITY 2",
        "SECURITY 3",
    ],
)
a.table(
    "T_DESC",
    [
        "Main channels + settings",
        "Shared radio calibration",
        "Unused calibration space",
        "128 x 64 startup bitmap",
        "L4S banks / shared reserve",
        "RX/TX log, 1024 records",
        "Multiboot slot, 128 KB",
        "Private channels + settings",
        "Overlay app slot",
        "Firmware fonts + UI data",
        "Sonic 4K interop area",
        "Blank, all bytes FF",
        "L4E2 cached passes, 64 KB",
        "5 asset sectors + 4 KB reserve",
    ],
)
a.table("T_HEADER_STATE", ["EMPTY", "BAD HEADER", "UNNAMED"])
a.table(
    "T_TYPE",
    [
        "CONF",
        "CAL",
        "LOGO",
        "FREE",
        "LOG",
        "FW",
        "MB",
        "APP",
        "4K",
        "ASSET",
        "LIVE",
        "SEC",
        "LOCK",
        "EPH",
    ],
)

# Multiboot state sector verdicts, indexed by MARK_* in flashmap_app.c.
a.table("T_STATE", ["Erased", "Corrupt record", "Legacy", "Gen "])
pair = "FW0, CONFIG 0"
a.text("T_LIVE_PAIR", pair)
a.const("LIVE_PAIR_FW", pair.index("FW") + 2)
a.const("LIVE_PAIR_CFG", pair.index("CONFIG ") + 7)

a.text("T_FW_MAX", "/118 KB")
a.table("T_UNIT", [" code", " assets"])
a.text("T_SEC_USED", " bytes written")
# The break before them; the note is the longer: its length sizes the buffer.
a.text("T_BREAK_TITLE", "SECURITY REGISTERS")
a.text("T_BREAK_NOTE", "OWN 3 KB SPACE, NOT IN THE MAP")

a.table("T_DUMP_MODE", ["HEX", "TEXT"])
a.u8("BMP_F", [0x3E, 0x7F, 0x41, 0x75, 0x75, 0x75, 0x7D, 0x7F, 0x3E])
a.main()
