# L4S memory architecture V2 — implementation ledger

Baseline: cc6a7166; L4S image 120192/120832 B, SRAM link budget 12216/16384 B, resource pack 8554/16384 B.

Acceptance goals (not yet achieved): at least 8192 B resident flash free, 5120 B linked SRAM free, 100 slots, backward-compatible 4–8 KiB overlays. Track targets in the CI ELF report, not by weakening features or changing the bootloader.

Implemented in this change:
- P0: ELF32 section and symbol audit (CI artifact), legacy ABI table built on demand only during synchronous legacy entry. Existing API-5 table and binary slot format preserved. Extra legacy call frame is 412 B plus call overhead; verify stack watermark on target.
- P1: a 384-byte transaction union shared by L4S Store and Macro, replacing 704 bytes of buffers with a union and two pointers. ARM link confirmed net static saving 312 B. UART/VCP decoded staging is also shared; the actual RX rings remain separate, with synchronous parse and dispatch. Existing dispatcher mutual exclusion and local-key path are retained. Host tests use explicit workspace parameters.

Remaining:
- P0: cold strings and menu dispatch optimization based on symbol report; measure each delta with ARM build.
- P1: 100 physical slots now defined in the firmware, original 64 slot addresses unchanged. RSJ1 extended codes preserve legacy records and reject higher slots in old readers. Launcher and rebuilt FlashMap account for slot 100. Existing 0x0730 queries discover the capacity using APP_ERR_SLOT; external upstream UV Studio may still cap its UI at 64. A local discovery tool is provided; verify hardware and third-party host compatibility before release.
- P2/P3 initial implementation: the L4S status, menu and storage pages are independently linked firmware-bound code banks; load one on demand through a CRC-checked synchronous service ABI in the existing 4 KiB cache. Host renderer runs the same source. CAT/PTT/timing remain resident. Actual ARM link and UI timing/stack validation required; this does not yet implement general third-party FAP2.
- P2/P3: design extended overlay format with contiguous extents, a preserved V1 header/slot map and explicit loader capability negotiation. 8 KiB must not alias live globals, SPI cache or the stack; measure stack high-water under USB IRQ, CW and overlay entry. Multi-segment code needs validated relocation/link addresses and immutable call gates, not arbitrary jumps into SPI NOR. Do not claim 8 KiB runtime support before those tests.

No physical erase map or bootloader changes in this commit. No runtime stack high-water or hardware tests performed.

## Convergence update: L4E2 and split asset extension

The 100-slot target was superseded by the approved app-slot reduction: 81 retained slots, five 4 KiB asset extensions and a 4 KiB reserve, two 64 KiB ephemeris banks. The 24 KiB logical asset pack retains the original 16 KiB and 4 KiB tail addressing. The previous ARM link exceeded 20 KiB by 1259 bytes; the resource extension addresses that specific failure, without dropping fonts, modes or banked UI functions. Legacy app headers in the retired slots are checked before overlapping writes. The final ARM link, physical SPI behavior and on-device stack watermark remain acceptance measurements, not inferred from the capacity change.

UTC synchronization is resident and invoked by every new phone L4S session, not conditional on downloading/uploading orbital data. No hardware RTC or GNSS is added; a power reset invalidates the clock until the phone reconnects.

## V2.1 resource extension (71 slots)
The new 80 KiB region 0x190000–0x1A3FFF is divided into five 16 KiB continuations. Per-firmware logical pack capacity grows from 24 to 40 KiB. The old prefix, both 64 KiB L4E2 banks, ownership tokens and Sonic reserve keep their addresses. Slots 1–71 remain compatible; export/erase retired slots before migration. A 24 KiB-compatible geometry bridge must precede installing larger packs. This changes external capacity only, not the 118 KiB MCU code or 4 KiB synchronous execution limit.
