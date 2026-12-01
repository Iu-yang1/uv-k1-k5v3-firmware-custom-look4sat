# Offline tracking V1 — development contract

Base: cc6a716, CI flash 120192 / 120832 B; RAM 12216 / 16384 B.
The earlier d303305 build had 1012 B free. No feature is removed to obtain space.
This commit establishes the shared PAIR application and portable clock/point primitives.
It does not advertise an offline capability or start offline RF control yet.

## Storage proposal

Physical banks A 0x1AA000 and B 0x1BA000, size 64 KiB each; current 64 overlay slots unchanged.
Future overlay ceiling becomes 84 only when the allocation is activated in firmware and host tools.
Until then these constants are proposed, not a reservation or permission to write physical flash.
Do not write these banks with a legacy raw restore workflow. Reuse page program and asynchronous WIP polling;
commit only after verifying the full payload, keep the old bank on interruption.

## Point wire encoding

Little endian. Encoding 1: signed half-m/s range rate, u16 azimuth tenths, i16 elevation tenths (6 B).
Encoding 2: i16 RX Doppler Hz, i16 TX Doppler Hz, then the same angles (8 B).
Positive range rate means receding; RX correction is negative and TX correction positive.
Offset encoding is tied to the nominal pair used by the predictor; reject a changed pair or regenerate.
Use endpoint-inclusive samples. The final record end is start + (count-1)*interval.
The bank header is 256 B: magic L4E1 (0), version u16 (4), header size u16 (6),
used u32 (8), generation u32 (12), record count u16 (16), reserved u16 (18),
payload CRC32 (20), created UTC ms u64 (24), valid-until UTC ms u64 (32),
station latitude/longitude in 1e-7 degrees i32 (40/44), altitude m i32 (48),
header CRC32 over bytes 0..51 (52), commit word CMIT (56), zero padding.
All integers little endian; CRC is zlib CRC32. The transport must leave the commit word erased until final verification.
Each 64 B pass header contains NORAD u32 (0), start UTC ms u64 (4), count u16 (12),
interval ms u16 (14), encoding u8 (16), three reserved bytes, nominal RX/TX u32 (20/24),
profile key 16 bytes (28), ASCII name 16 bytes (44), actual duration ms u32 (60).
The final sample may extend past LOS to cover the fractional final interval; it must not extend
past bank validity. No interpolation outside the actual duration. The reader validates CRC and
record geometry before selection; point angles are validated when read.
The physical bank upload/commit state machine is not yet implemented.
Clock starts invalid after reset; synchronize UTC, accumulate unsigned TIM2 deltas, poll before each wrap.
No persistent clock validity or unconditional extrapolation beyond the pass.

## Integration order

P0: measure actual linker symbols, extract shared RF pair path, remove duplication without disabling existing features.
P1: clock and fixed-point interpolation, shared UI state; compare both encoding sizes on ARM.
P2: bank transaction and Android predictor/export, source lifecycle separate from USB session, local PTT with TX HOLD.
P3: real orbit reference vectors, timing/power-loss and regression validation; UV Studio compatibility.
Existing USB timeout, TX ownership, CTCSS, CW, correction, and 10 Hz alignment remain unchanged.

## Integrated experimental path
Build with `./compile-firmware.sh L4S -DENABLE_L4S_OFFLINE=ON`. The normal
preset remains unchanged pending an actual link-size result.
Command 0x0713 (feature bit 0x8000) uses the existing USB session and sequence.
Operations: 0 status; 1 UTC milliseconds u64; 2 begin (transaction u32, used u32,
expected active generation u32); 3 put (transaction u32, offset u32, 64 B or final
short chunk); 4 finish (transaction u32); 5 cancel (transaction u32). Reply 18 bytes: version,
phase, pending, clock-valid, active generation u32, transaction u32,
next verified offset u32, active pass count u16. Wait for pending=0 and phase=UPLOAD
before PUT; wait for DONE before CLOSE. No automatic transmission. Explicit local
MENU in the idle L4S page starts the earliest unexpired pass, after USB CLOSE.
The radio preserves the commit word until readback, CRC and geometry verification.
Offline control uses a distinct lifecycle flag; USB loss only aborts a USB session.
The active data set survives a reboot but its clock anchor does not.
The candidate allocates 128 KiB previously reserved for future overlay slots;
current 64 slots remain intact. UV Studio raw full-chip restore compatibility
still needs verification. No release is implied by this development option.

The inactive bank must be blank or have L4E1 ownership. Erase all 16 sectors, header last. Host NOR tests exercise staged commit, interrupted erase/upload, readback corruption, cancellation and foreign data.

## Space optimization experiment
The L4S ephemeris and display modules are linked at the existing 4 KiB overlay VMA.
Their sections are stripped from the internal image and appended to the matching FWA1 asset payload.
The loader reloads the selected module immediately before its bounded main-loop call,
with a validated asset pack, no active modal overlay, and NOR WIP clear. The modules
must not call ordinary cached flash writes or each other. Resident clock, busy/cancel,
RF ownership, PTT and watchdog functions do not depend on the overlay. Linker assertions
cover both module sizes and total asset payload size. The first integrated build overflowed
by 3980 B; the second by 3684 B. This change requires a new actual ARM link and pack validation.
