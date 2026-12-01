# L4S cached pass tracking (L4E2)

The phone propagates TLE/OEM orbits for the selected observer and transponder, packages multiple upcoming passes, and uploads them over USB. The radio interpolates cached samples and calculates Doppler locally; it does not run SGP4. UTC is anchored to the 1 kHz TIM2 counter and expires after 24 hours. Reset requires a new time synchronization. No automatic PTT.

## Partition migration

The first 84 app slots retain their existing addresses. The final 16 former slots become two 64 KiB banks at 0x1AA000 and 0x1BA000. The firmware asset region begins at 0x1CA000 unchanged. Before upgrading from the experimental 100-slot build, export any apps in retired slots and clear those slots using that build, then reinstall them into available slots 1–84. Upload refuses an inactive bank containing unrecognized data. Do not use the old 100-slot installer against the new partition map. Earlier L4E1 cached passes must be regenerated on the phone.

## Protocol

HELLO capability 0x10000 advertises command 0x0714. The conflicting experimental 0x0713 interfaces are not advertised or accepted. All integers are little endian. Payload subcommands: STATUS 0; CLOCK 1 + uint64 UTC milliseconds; BEGIN 2 + uint32 transaction, size, expected generation; DATA 3 + uint32 transaction, offset, 1–64 bytes; COMMIT 4 + uint32 transaction; CANCEL 5 + uint32 transaction. Poll STATUS for phase and progress. The 18-byte status starts with version 1, phase, pending, clock-valid, then generation, transaction and offset (uint32 each), and pass count (uint16). CRC32 and the last-written commit marker protect the active generation from interrupted updates. Storage and sample execution banks share a bounded RAM execution workspace, not a cross-bank call stack.

L4E2 has a 256-byte bank header, 80-byte pass headers, and either six-byte velocity samples (signed half-m/s, unsigned azimuth tenths, signed elevation tenths) or eight-byte frequency-offset samples. Per-pass radio metadata includes RX/TX base, mode, bandwidth, CTCSS, correction, and tuning step. The normal phone producer samples at 1 second. The endpoint at LOS is excluded from tuning.

## Operation

Upload upcoming passes from Look4Sat. Disconnect USB, open the handset Look4Sat screen, use UP/DOWN to choose a cached pass and press 8 to start. Press 5 to switch tracking view. Before AOS the radio waits; at LOS it invalidates the pair and stops transmission. EXIT leaves. Phone control and cached control are mutually exclusive. Frequency changes are held during transmission and CW gaps. Resync the clock after reboot.

## Validation boundary

Host simulation tests cover the transaction, interpolation and state machine. ARM link, asset-bank sizes, physical flash timing, oscillator accuracy, USB transfer and on-air performance must be verified separately. Do not infer hardware validation from simulation.
