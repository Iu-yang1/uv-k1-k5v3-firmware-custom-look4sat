#!/usr/bin/env python3
"""Discover and list Overlay app slots over the existing read-only 0x0730 protocol."""
import argparse
import json
import struct
import time

import msg

HEADER = struct.Struct("<4sHBBIIHH16s16sIIHH")
ERR_SLOT = 1
INFO = 0x0730
INFO_REPLY = 0x0731


def scan_slots(request):
    """Stop on the first explicit out-of-range reply, not an empty slot."""
    records = []
    for slot in range(255):
        status, raw = request(slot)
        if status == ERR_SLOT:
            return records
        record = {"slot": slot, "status": status}
        if len(raw) != HEADER.size:
            raise ValueError("incorrect slot header size")
        values = HEADER.unpack(raw)
        if values[0] == b"FAP1":
            record.update(name=values[8].split(b"\0", 1)[0].decode("ascii", "replace"),
                          version=values[9].split(b"\0", 1)[0].decode("ascii", "replace"),
                          code_size=values[4], asset_size=values[12],
                          committed=bool(values[7] & 1))
        records.append(record)
    raise ValueError("no explicit slot boundary returned")


def exchange(port, slot, timeout):
    message = msg.Msg.make(INFO, 2)
    message.buf[4] = slot
    port.write(msg.make_packet(message.buf))
    port.flush()
    buf = bytearray()
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        buf.extend(port.read(128))
        while len(buf) >= 4:
            start = buf.find(b"\xab\xcd")
            if start < 0:
                buf[:] = buf[-1:] if buf[-1:] == b"\xab" else b""
                break
            if start:
                del buf[:start]
            if len(buf) < 4:
                break
            length = int.from_bytes(buf[2:4], "little")
            if length < 4 or length > 252:
                del buf[:2]
                continue
            if len(buf) < length + 8:
                break
            reply = msg.fetch(buf)
            if reply is None:
                continue
            if (reply.get_msg_type() == INFO_REPLY and len(reply.buf) == 70
                    and reply.buf[4] == slot):
                return reply.buf[5], bytes(reply.buf[6:])
    raise TimeoutError(f"slot {slot}: no matching INFO response")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--baud", type=int, default=38400)
    parser.add_argument("--timeout", type=float, default=2)
    args = parser.parse_args()
    import serial
    with serial.Serial(args.port, args.baud, timeout=0.05) as port:
        records = scan_slots(lambda slot: exchange(port, slot, args.timeout))
    print(json.dumps({"slot_count": len(records), "slots": records}, indent=2))


if __name__ == "__main__":
    main()
