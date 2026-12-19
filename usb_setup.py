"""Interactive USB setup for WeighMyBru XIAO (requires pyserial)."""

import getpass
import sys
import time

import serial
from serial.tools.list_ports import comports


def send(port, command):
    port.reset_input_buffer()
    port.write((command + "\n").encode())
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        line = port.readline().decode(errors="replace").strip()
        if line.startswith(("OK ", "ERR ", "Commands:")):
            print(line)
            return
    print("No reply. Check that the scale is awake and close other serial monitors.")


def main():
    devices = [p.device for p in comports() if (p.vid, p.pid) == (0x303A, 0x1001)]
    if len(sys.argv) == 2:
        device = sys.argv[1]
    elif len(devices) == 1:
        device = devices[0]
    else:
        sys.exit("Wake the XIAO and specify its serial port as an argument.")
    with serial.Serial(device, 115200, timeout=0.5, write_timeout=3) as port:
        print("Commands: status, wifi on, wifi off, wifi scan, wifi channel <1|6|11>, join, tare, calibrate <grams>, quit")
        send(port, "status")
        while True:
            command = input("scale> ").strip()
            if command == "quit":
                return
            if not command:
                continue
            if command == "join":
                ssid = input("2.4 GHz network name: ")
                password = getpass.getpass("Password (blank for open): ")
                if "\t" in ssid:
                    print("Tabs in network names are unsupported.")
                    continue
                command = f"join {ssid}\t{password}"
            send(port, command)


if __name__ == "__main__":
    try:
        main()
    except (EOFError, KeyboardInterrupt):
        print()
    except serial.SerialException as exc:
        sys.exit(str(exc))
