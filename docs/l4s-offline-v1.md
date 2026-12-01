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
A proposed record header is 64 B, bank header 256 B; the complete on-flash ABI and CRC transaction
must be finalized together with Android before advertising the capability.
Clock starts invalid after reset; synchronize UTC, accumulate unsigned TIM2 deltas, poll before each wrap.
No persistent clock validity or unconditional extrapolation beyond the pass.

## Integration order

P0: measure actual linker symbols, extract shared RF pair path, remove duplication without disabling existing features.
P1: clock and fixed-point interpolation, shared UI state; compare both encoding sizes on ARM.
P2: bank transaction and Android predictor/export, source lifecycle separate from USB session, local PTT with TX HOLD.
P3: real orbit reference vectors, timing/power-loss and regression validation; UV Studio compatibility.
Existing USB timeout, TX ownership, CTCSS, CW, correction, and 10 Hz alignment remain unchanged.
