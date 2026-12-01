# L4S cached pass tracking (L4E1)

The phone propagates TLE/OEM data for the selected observer and transponder. The handset does not run SGP4: it interpolates azimuth/elevation/range rate and calculates RX/TX Doppler from nominal frequencies. The 1 kHz TIM2 counter is anchored by phone UTC; it is not a battery-backed RTC. Reset loses UTC, not the cache. Resync UTC after reset; the anchor expires after 24 hours. No automatic PTT.

## Storage and transport

0x016000 and 0x017000 are 4096-byte A/B sectors holding one logical pass, not two independently selectable passes. Header 80 bytes, then up to 669 six-byte points: unsigned azimuth tenths of a degree, signed elevation tenths, signed range rate m/s, little endian. Header generation and CRC written last; validate both CRCs when loading and select newest valid generation. Previous committed pass survives incomplete upload. A 2-second interval spans at most 22m16s.

HELLO bit 32768 indicates command 0x0713, existing L4S session and framing. Subcommands: CLOCK (0 + uint32 UTC seconds + uint16 milliseconds), BEGIN (1 + header with zero generation/header CRC), DATA (2 + uint16 contiguous offset + <=105 bytes not crossing a NOR page), COMMIT (3), STATUS (4), CANCEL (5). BEGIN/DATA/COMMIT ACCEPTED, CLOCK/verified STATUS APPLIED; retry BUSY with a new sequence. No wire changes to old commands.

Header: magic L4E1 (0), start UTC seconds (4), count (8), step ms (10), RX/TX bases (12/16), signed RX/TX correction Hz (20/24), generation (28), tuning step Hz (32), payload CRC16-XMODEM (34), header CRC16-XMODEM with this field zeroed (36), mode pair (38/39), narrow (40), tone choices (41/42), zero reserved (43), profile key (44), ASCII name (60), exact LOS offset ms (76; zero means last sample). All multibyte fields little endian.

On phone choose pass/transponder, save offline, disconnect USB, open handset Look4Sat and press 8. Press 5 for live/polar/details. Before AOS, wait; at LOS stop TX and invalidate pair; EXIT leaves. Retuning is frozen while transmitting, including CW gaps. Phone control and cached control are mutually exclusive. Resync UTC alone if restarting with a still-valid cache.

Accuracy depends on phone orbit/observer solution, sample interval, handset oscillator drift, and USB clock transfer latency. No measured oscillator accuracy or on-air validation is claimed.
