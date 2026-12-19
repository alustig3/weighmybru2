"""Check the connected XIAO's USB configuration protocol without changing settings."""

import json
import sys
import time

import serial


def request(port, seq, command):
    prefix = f"#{seq}:"
    port.write(f"@{seq}:{command}\n".encode())
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        line = port.readline().decode(errors="replace").strip()
        if line.startswith(prefix):
            return line[len(prefix):]
    raise TimeoutError("No configurator reply")


with serial.Serial(sys.argv[1], 115200, timeout=0.5) as port:
    before = json.loads(request(port, 1, "read"))
    assert before["stream"] == 1
    assert "password" not in before
    assert request(port, 2, "s2,300,10") == "Invalid setting."
    assert request(port, 3, "f4,500,1,1") == "Invalid setting."
    assert request(port, 4, "f10,500,1,11") == "Invalid setting."
    assert request(port, 5, "v0") in ("Invalid voltage.", "Invalid setting.")
    assert 0.1 <= before["timerStart"] <= 1000
    assert request(port, 6, "start0").startswith("Use ")
    assert request(port, 7, "start10001").startswith("Use ")
    after = json.loads(request(port, 8, "read"))
    for key in ("timerStart", "sleep", "seconds", "drift", "threshold", "timeout", "median", "average", "factor"):
        assert before[key] == after[key], key
    print("Configurator readback and range checks passed")
