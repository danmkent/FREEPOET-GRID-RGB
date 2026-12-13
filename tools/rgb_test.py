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
  tools/rgb_test.py PORT R,G,B         every key that colour (0-255 each, e.g. 79,0,0), then the estimate
  tools/rgb_test.py PORT sweep         power measurement: steps through colours, asks for the USB
                                       meter's current at each, then fits mA per channel
                                       (results also saved to power_sweep.csv)

PORT: e.g. /dev/cu.usbmodemm10905331 (left grid) or /dev/cu.usbmodemm16112371 (right).
"""

import colorsys
import os
import random
import select
import sys
import termios
import time

import csv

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


INTENSITY, DEFAULT_INTENSITY = 0x17, 8  # monome intensity command; the firmware's start value
LEDS = 128  # one 16x8 grid
# Firmware dims a frame whose channel sum exceeds budget * 255 / channel mA
# (700 * 255 / 11 = 16227 now; 10200 before), i.e. about 126 (80) a key in total.
# Single channels and white stay under that, so they measure true draw; the
# full colours at the end show what the limiter actually lets through.
SWEEP = [("off", (0, 0, 0))] + \
    [(f"{n} {v}", tuple(v if i == c else 0 for i in range(3)))
     for c, n in enumerate(("red", "green", "blue")) for v in (20, 40, 79)] + \
    [("white 26", (26, 26, 26)),
     ("white full (dimmed by the firmware)", (255, 255, 255)),
     ("red full (dimmed by the firmware)", (255, 0, 0))]


def estimate(fd):
    os.write(fd, bytes([RGB_QUERY]))
    reply = read_for(fd, 0.3)
    i = reply.find(bytes([RGB_QUERY]))
    if i < 0 or len(reply) < i + 6:
        return None
    return reply[i + 2] << 8 | reply[i + 3]


def ask_amps(prompt):
    while True:
        text = input(prompt).strip().lower().rstrip("a")
        if text in ("q", "quit"):
            return "quit"
        if text in ("", "s", "skip"):
            return None
        try:
            return float(text)
        except ValueError:
            print("  type the current in amps (e.g. 0.245), Enter to skip, q to stop")


def sweep(fd):
    print(f"Power sweep: {len(SWEEP)} steps. At each, wait for the meter to settle and type the")
    print("current in amps (e.g. 0.245). Enter skips a step, q stops.\n")
    # The firmware scales every colour by its intensity, (level + 1) / 16,
    # default 8: measure at full intensity so the values sent are the values
    # asked for, then put the default back.
    os.write(fd, bytes([INTENSITY, 15]))
    rows = []
    for name, rgb in SWEEP:
        os.write(fd, bytes([LED_RGB_ALL, *rgb]))
        termios.tcdrain(fd)
        time.sleep(0.3)
        est = estimate(fd)
        amps = ask_amps(f"{name:<38} firmware estimate {est if est is not None else '?':>5} mA  -> meter A: ")
        if amps == "quit":
            break
        rows.append((name, *rgb, est, amps))
    os.write(fd, bytes([LED_RGB_ALL, 0, 0, 0]))
    os.write(fd, bytes([INTENSITY, DEFAULT_INTENSITY]))
    with open("power_sweep.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["step", "r", "g", "b", "firmware_estimate_mA", "measured_A"])
        w.writerows(rows)
    print("\nsaved power_sweep.csv")

    base = next((r[5] for r in rows if r[0] == "off" and r[5] is not None), None)
    if base is None:
        print("no 'off' reading: can't fit")
        return
    print(f"\nidle (LEDs off): {base * 1000:.0f} mA")
    per = {}
    for c, n in enumerate(("red", "green", "blue")):
        xs, ys = [], []
        for r in rows:
            v = r[1 + c]
            if r[0].startswith(n + " ") and "full" not in r[0] and r[5] is not None and v > 0:
                xs.append(LEDS * v / 255)          # full-channel LED equivalents
                ys.append((r[5] - base) * 1000)    # mA above idle
        if xs:
            per[n] = sum(x * y for x, y in zip(xs, ys)) / sum(x * x for x in xs)  # fit through zero
            pts = ", ".join(f"{y:.0f} mA @ {x * 255 / LEDS:.0f}" for x, y in zip(xs, ys))
            print(f"{n:>5}: {per[n]:.1f} mA per LED channel at full  ({pts})")
    if len(per) == 3:
        mean = sum(per.values()) / 3
        print(f"\nmean {mean:.1f} mA per full channel (firmware assumes 20)")
        for r in rows:
            if r[0] == "white 26" and r[5] is not None:
                pred = base * 1000 + LEDS * 26 / 255 * sum(per.values())
                print(f"white 26 check: measured {r[5] * 1000:.0f} mA, predicted {pred:.0f} mA")
        worst = base * 1000 + LEDS * sum(per.values())
        print(f"every key full white, no limit, would draw about {worst:.0f} mA")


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
    elif cmd == "sweep":
        sweep(fd)
    elif cmd in COLOURS or (cmd.count(",") == 2 and all(p.strip().isdigit() and int(p) < 256 for p in cmd.split(","))):
        rgb = COLOURS[cmd] if cmd in COLOURS else tuple(int(p) for p in cmd.split(","))
        os.write(fd, bytes([LED_RGB_ALL, *rgb]))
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
