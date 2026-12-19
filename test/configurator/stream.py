"""Run against an awake XIAO with an HX711 attached. No settings are changed."""

import re
import sys
import time

import serial

with serial.Serial(sys.argv[1], 115200, timeout=0.25) as port:
    started = time.monotonic()
    ticks = []
    replies = set()
    for seq in range(1, 4):
        port.write(f"@{seq}:live\n".encode())
        while time.monotonic() - started < seq:
            line = port.readline().strip()
            if line.startswith(f"#{seq}:".encode()) and b'"stream":1' in line:
                replies.add(seq)
            sample = re.fullmatch(rb"~(\d+),(-?\d+\.\d\d);", line)
            if sample:
                tick = int(sample[1])
                if ticks:
                    assert 0 < (tick - ticks[-1]) % (2**32) < 3000, "Out-of-order reading"
                ticks.append(tick)
    assert replies, "No configuration frames received during stream"
    assert len(ticks) > 6, "Expected fresh weights faster than 2 Hz"
    print(f"Received {len(ticks)} timestamped readings and {len(replies)} settings replies")
    # Streaming must end automatically if the browser stops sending requests.
    while time.monotonic() - started < 11:
        port.readline()
    for _ in range(3):
        assert not port.readline().startswith(b"~"), "Stream did not expire"
    print("Stream expired without a disconnect command")
