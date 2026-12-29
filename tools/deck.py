"""Drive a Sidedeck running the `dev` build over USB: take screenshots and send taps.

  python tools/deck.py PORT "hour 20.7" "shot city.png" "tap 360 120" "wait 0.5" "shot radio.png" stat

Needs pyserial (PlatformIO's own Python has it).
"""
import struct
import sys
import time
import zlib

import serial

W, H = 480, 320


def png(path, raw):
    rows = bytearray()
    for y in range(H):
        rows.append(0)
        for v in struct.unpack_from(f">{W}H", raw, y * W * 2):
            rows += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))


def connect(port, seconds=15):
    end = time.time() + seconds
    while True:
        try:
            s = serial.Serial()
            s.port, s.baudrate, s.timeout = port, 115200, 3
            s.dtr = s.rts = False  # do not reset the board
            s.open()
            return s
        except serial.SerialException:
            if time.time() > end:
                raise
            time.sleep(0.3)


def reply(s, starts=("OK", "ERR", "SHOT")):
    end, line = time.time() + 3, b""
    s.timeout = 1
    try:
        while time.time() < end:
            line += s.readline()
            if not line.endswith(b"\n"):
                s.write(b"\n")  # the chip's USB sometimes holds a reply until something else happens
                continue
            text, line = line.decode("utf-8", "replace").strip(), b""
            at = max(text.rfind(k + " ") for k in starts)  # stray bytes may come right before it
            if text.startswith(starts) or at > 0:
                return text[max(at, 0):] if at > 0 and not text.startswith(starts) else text
            if text.isprintable() and text.isascii() and len(text) > 3:  # not a stray piece of a file
                print("  |", text)
        return "ERR no reply"
    finally:
        s.timeout = 3


def fetch(s, command):
    """Ask for a screenshot or file. Returns its bytes (None if it failed) and a message."""
    r = ""
    for _ in range(4):  # USB sometimes drops part of it
        s.write(command.encode() + b"\n")
        r = reply(s, ("SHOT", "FILE", "ERR"))
        if r == "ERR no reply":
            continue
        if r.startswith("ERR"):
            return None, r
        n, crc, data, quiet = int(r.split()[1]), int(r.split()[2]), b"", 0
        s.timeout = 1
        while len(data) < n and quiet < 3:
            part = s.read(min(16384, n - len(data)))
            data += part
            quiet = 0 if part else quiet + 1
            if not part:
                s.write(b"\n")
        s.timeout = 3
        if zlib.crc32(data) == crc:
            return data, "saved"
        r = f"ERR damaged, {len(data)}/{n} bytes"
        s.timeout = 0.5
        while s.read(65536):
            pass
    return None, r


def main():
    s = connect(sys.argv[1])
    time.sleep(0.2)
    s.timeout = 0.3
    while s.read(65536):  # the rest of an interrupted reply
        pass
    s.timeout = 3
    for c in sys.argv[2:]:
        if c.startswith("wait "):
            time.sleep(float(c[5:]))
            continue
        if c.startswith("listen "):
            end = time.time() + float(c[7:])
            while time.time() < end:
                line = s.readline().decode("utf-8", "replace").strip()
                if line:
                    print("  |", line)
            continue
        if c.startswith("put "):  # put FILE /music/name.mp3
            local, remote = c[4:].rsplit(" /", 1)
            data = open(local, "rb").read()
            s.write(f"put {len(data)} /{remote}\n".encode())
            r = reply(s)
            for i in range(0, len(data), 2048):
                if not r.startswith("OK"):
                    break
                s.write(data[i:i + 2048])
                r = reply(s)
            print(f"{c}: {r}")
            continue
        if c.startswith("get "):  # get /notes/name.wav > FILE
            remote, local = c[4:].rsplit(" > ", 1)
            data, r = fetch(s, "get " + remote)
            if data is not None:
                open(local, "wb").write(data)
            print(f"{c}: {r}")
            continue
        if c.startswith("shot "):
            data, r = fetch(s, "shot")
            if data is not None:
                png(c[5:], data)
        else:
            s.write(c.encode() + b"\n")
            r = reply(s)
        print(f"{c}: {r}")


if __name__ == "__main__":
    main()
