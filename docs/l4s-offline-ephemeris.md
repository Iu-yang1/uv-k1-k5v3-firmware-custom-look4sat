# L4S cached pass tracking (L4E2)

The phone propagates TLE/OEM orbits for the selected observer and transponder, packages multiple upcoming passes, and uploads them over USB. The radio interpolates cached samples and calculates Doppler locally; it does not run SGP4. UTC is anchored to the 1 kHz TIM2 counter and expires after 24 hours. Every newly opened L4S USB session automatically synchronizes the resident clock from the phone's disciplined UTC clock, independently of cached ephemeris, and retries if the clock acknowledgment fails. Reset requires a new connection or explicit time synchronization. No automatic PTT.

## Partition migration

The first 81 app slots retain their existing addresses. At 0x1A4000–0x1A8FFF are five 4 KiB firmware asset extension sectors; 0x1A9000–0x1A9FFF is a never-erased ownership sector. Before a bank is erased, the firmware claims it with a verified monotonic token; even interrupted header erases or writes can then be retried. Two 64 KiB ephemeris banks remain at 0x1AA000 and 0x1BA000. The original firmware asset region begins at 0x1CA000 unchanged; each pack has 24 KiB logical capacity (16 KiB main, 4 KiB firmware-slot tail, 4 KiB extension). Before upgrading from any 84/100-slot build, export apps in retired slots 82–100 and clear those slots using the old firmware, then reinstall them into available slots 1–81. Recognizable old FAP1 headers block overlapping asset-sector erases/writes. Do not boot or install apps using firmware that still exposes retired slots after installing the new layout. Use the patched UV Studio; a 24 KiB-capable installer firmware is required for writing oversized packs to other multiboot slots. Upload refuses an inactive bank containing unrecognized data. Do not use the old 100-slot installer against the new partition map. Earlier L4E1 cached passes must be regenerated on the phone.

## Protocol

HELLO capability 0x10000 advertises command 0x0714. The conflicting experimental 0x0713 interfaces are not advertised or accepted. All integers are little endian. Payload subcommands: STATUS 0; CLOCK 1 + uint64 UTC milliseconds; BEGIN 2 + uint32 transaction, size, expected generation; DATA 3 + uint32 transaction, offset, 1–64 bytes; COMMIT 4 + uint32 transaction; CANCEL 5 + uint32 transaction. Poll STATUS for phase and progress. The 18-byte status starts with version 1, phase, pending, clock-valid, then generation, transaction and offset (uint32 each), and pass count (uint16). CRC32 and the last-written commit marker protect the active generation from interrupted updates. Storage and sample execution banks share a bounded RAM execution workspace, not a cross-bank call stack.

L4E2 has a 256-byte bank header, 80-byte pass headers, and either six-byte velocity samples (signed half-m/s, unsigned azimuth tenths, signed elevation tenths) or eight-byte frequency-offset samples. Per-pass radio metadata includes RX/TX base, mode, bandwidth, CTCSS, correction, and tuning step. The normal phone producer samples at 1 second. The endpoint at LOS is excluded from tuning.

## Operation

Upload upcoming passes from Look4Sat. Disconnect USB, open the handset Look4Sat screen, use UP/DOWN to choose a cached pass and press 8 to start. Press 5 to switch tracking view. Before AOS the radio waits; at LOS it invalidates the pair and stops transmission. EXIT leaves. Phone control and cached control are mutually exclusive. Frequency changes are held during transmission and CW gaps. Resync the clock after reboot.

## Validation boundary

Host simulation tests cover the transaction, interpolation and state machine. ARM link, asset-bank sizes, physical flash timing, oscillator accuracy, USB transfer and on-air performance must be verified separately. Do not infer hardware validation from simulation.

## Operator workspace V2.1

The app landing page exposes OFFLINE TRACK, cached pass selection with UP/DOWN, 8:GO, and synchronized UTC (Z; --:--Z when invalid). Online tracking still begins on USB OPEN. In local tracking, 6 opens the tuning/details page, UP/DOWN tunes by the configured step, F cycles PARK (RX changes while TX reference remains fixed), INV (opposite RX/TX offsets), NORM (same-sign offsets). 7 returns to VFO, 5 opens polar, 8 opens CW settings in either provider, and keys 1–4 retain CW macro playback. Tuning is session-only, not a persistent profile mutation; Doppler stays active. No automatic CQ transmission or blind passband scan. L4E2 does not yet encode transponder edges or inversion; the operator selects the coupling mode explicitly. Velocity samples recompute Doppler on the tuned reference; frequency-offset samples reuse the cached offset as a narrowband approximation. No tuning during PTT or CW hold. Physical tests remain outstanding.

The CW shortcut now opens a dedicated subset with WPM, tone, volume, hang, keyer, spacing, RX CW/USB and explicit profile save. Confirming a live CW parameter applies it without writing flash; EXIT leaves the editor. Confirmed changes remain in the current session. The home pass countdown refreshes while the clock is valid.
