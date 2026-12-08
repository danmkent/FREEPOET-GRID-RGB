#!/usr/bin/env python3
"""Test the RGB fork's commands on a FreePoet grid (Python standard library only).

Quit anything else using the grid first (the sequencer app, serialosc).

  tools/rgb_test.py PORT query         firmware RGB version, estimated LED current, the limit
  tools/rgb_test.py PORT rainbow       a colour sweep across the grid (8x8 RGB blocks)
  tools/rgb_test.py PORT keys          press keys: each lights a random colour (Ctrl-C ends)
  tools/rgb_test.py PORT white|amber|red|green|blue|off
                                       every key one colour (for the USB power meter); prints
                                       the firmware's current estimate
  tools/rgb_test.py PORT levels        the standard monome level commands still work (0-15)

PORT: e.g. /dev/cu.usbmodemm10905331 (left grid) or /dev/cu.usbmodemm16112371 (right).
"""

import colorsys
import os
import random
import select
import sys
import termios
import time

RGB_QUERY, LED_RGB, LED_RGB_MAP, LED_RGB_ALL = 0xE0, 0xE1, 0xE2, 0xE3
COLOURS = {"white": (255, 255, 255), "amber": (255, 150, 16), "red": (255, 0, 0),
           "green": (0, 255, 0), "blue": (0, 0, 255), "off": (0, 0, 0)}


def open_port(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
    attrs = termios.tcgetattr(fd)
    attrs[0] = 0                                     # iflag: raw
    attrs[1] = 0                                     # oflag
    attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[3] = 0                                     # lflag
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    termios.tcflush(fd, termios.TCIOFLUSH)
    return fd


def read_for(fd, seconds):
    data, end = b"", time.time() + seconds
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], max(0.0, end - time.time()))
        if r:
            data += os.read(fd, 256)
    return data


def query(fd):
    os.write(fd, bytes([RGB_QUERY]))
    reply = read_for(fd, 0.3)
    i = reply.find(bytes([RGB_QUERY]))
    if i < 0 or len(reply) < i + 6:
        print("no RGB reply: stock firmware, or the port is busy")
        return
    v, req, lim = reply[i + 1], reply[i + 2] << 8 | reply[i + 3], reply[i + 4] << 8 | reply[i + 5]
    print(f"RGB protocol v{v}: last frame wanted ~{req} mA for the LEDs, limit {lim} mA "
          f"({'dimmed to the limit' if req > lim else 'under the limit'}; estimate, not a measurement)")


def rgb_map(fd, xoff, colour_at):
    data = bytearray([LED_RGB_MAP, xoff, 0])
    for y in range(8):
        for x in range(8):
            data += bytes(colour_at(xoff + x, y))
    os.write(fd, data)


def rainbow(fd):
    def at(x, y):
        r, g, b = colorsys.hsv_to_rgb(x / 16.0, 1.0, 0.25 + 0.75 * (7 - y) / 7)
        return int(r * 255), int(g * 255), int(b * 255)
    rgb_map(fd, 0, at)
    rgb_map(fd, 8, at)


def keys(fd):
    print("press keys (Ctrl-C ends)")
    buf = b""
    try:
        while True:
            buf += read_for(fd, 0.05)
            while len(buf) >= 3:
                if buf[0] in (0x20, 0x21):
                    if buf[0] == 0x21:
                        r, g, b = colorsys.hsv_to_rgb(random.random(), 1.0, 1.0)
                        os.write(fd, bytes([LED_RGB, buf[1], buf[2], int(r * 255), int(g * 255), int(b * 255)]))
                    buf = buf[3:]
                else:
                    buf = buf[1:]
    except KeyboardInterrupt:
        pass


def levels(fd):
    os.write(fd, bytes([0x12]))  # all off
    for y in range(8):
        for x in range(16):
            os.write(fd, bytes([0x18, x, y, x]))  # level = column


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    fd = open_port(sys.argv[1])
    cmd = sys.argv[2]
    if cmd == "query":
        query(fd)
    elif cmd == "rainbow":
        rainbow(fd)
    elif cmd == "keys":
        keys(fd)
    elif cmd == "levels":
        levels(fd)
    elif cmd in COLOURS:
        os.write(fd, bytes([LED_RGB_ALL, *COLOURS[cmd]]))
        time.sleep(0.1)  # a frame or two
        query(fd)
    else:
        print(__doc__)
        sys.exit(1)
    # Let everything written reach the grid before closing: macOS discards
    # output still queued when a serial port is closed.
    termios.tcdrain(fd)
    time.sleep(0.05)
    os.close(fd)


if __name__ == "__main__":
    main()
