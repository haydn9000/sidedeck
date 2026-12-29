"""Packs the recordings behind the city sounds into art/scape.bin.

  pip install numpy==2.3.5 scipy==1.18.1, and ffmpeg on the PATH
  python tools/sound/nature.py FOLDER [WAV_DIR]

FOLDER holds the recordings of Joseph Sardin, CC0 1.0, from https://bigsoundbank.com/UPLOAD/ogg/NUMBER.ogg:
1019 rain on a terrace, 0266 sea waves, 0147 whistling wind, 1452 strong wind and trees, 2857 and 2856 fireplaces.
WAV_DIR gets a copy to listen to.

Packed: the number of blocks of each sound (uint32, in the order of core::Scape::Kind), then the blocks. 22050 Hz, one
channel, IMA ADPCM. A block has 256 bytes and starts anywhere: its first value (int16), its step (uint8), a zero, 504 values.
"""
import pathlib
import struct
import subprocess
import sys
import wave

import numpy as np
from scipy import signal

from voice import MOVE, RATE, STEP


def load(folder, number, start, seconds, low=60):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", str(start), "-t", str(seconds), "-i", str(folder / f"{number}.ogg"), "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return signal.sosfiltfilt(signal.butter(2, low, "highpass", fs=RATE, output="sos"), np.frombuffer(raw, "f4").astype(float)[:int((seconds - .1) * RATE)])


def even(x, loud, seconds=None):  # to one loudness; with seconds, slow changes are halved as well
    if seconds:
        n = int(seconds * RATE) | 1
        slow = np.sqrt(signal.fftconvolve(np.pad(x ** 2, n // 2, "reflect"), np.hanning(n) / np.hanning(n).sum(), "valid"))
        x = x / slow ** .5
    x = x / np.sqrt(np.mean(x ** 2)) * loud
    return np.where(np.abs(x) < .5, x, np.sign(x) * (.5 + .4 * np.tanh((np.abs(x) - .5) / .4)))  # only the highest peaks bend


def crackle(x):  # the pops of a fire are a hundred times its bed: bring them together, or a small speaker plays only pops
    env = np.maximum(signal.sosfiltfilt(signal.butter(1, 60, fs=RATE, output="sos"), np.abs(x)), 1e-5)
    return x / env ** .4


def sounds(folder):
    yield "rain", even(load(folder, "1019", 4, 12), .13)
    yield "waves", even(load(folder, "0266", 6, 26), .16)
    yield "wind", even(even(load(folder, "0147", 45, 18, 120), .1) + even(load(folder, "1452", 20, 18, 120), .07), .14, 6)
    yield "fire", even(even(crackle(load(folder, "2857", 2, 20)), .1) + even(load(folder, "2856", 10, 20, 80), .035), .11)


def pack(x):
    out, back = bytearray(), []
    p = i = 0
    x = np.round(x[:len(x) // 504 * 504] * 32767).astype(int).tolist()
    for at in range(0, len(x), 504):
        out += struct.pack("<hBx", p, i)
        codes = []
        for v in x[at:at + 504]:
            s, d = STEP[i], v - p
            c, d, q = 8 if d < 0 else 0, abs(d), s >> 3
            for bit, part in ((4, s), (2, s >> 1), (1, s >> 2)):
                if d >= part:
                    c, d, q = c | bit, d - part, q + part
            p = max(-32768, min(32767, p - q if c & 8 else p + q))
            i = max(0, min(88, i + MOVE[c & 7]))
            codes.append(c)
            back.append(p)
        out += bytes(a | b << 4 for a, b in zip(codes[::2], codes[1::2]))
    return bytes(out), np.array(back, "<i2")


def main():
    names, clips = zip(*sounds(pathlib.Path(sys.argv[1])))
    packed = [pack(c) for c in clips]
    data = struct.pack("<4I", *(len(b) // 256 for b, _ in packed)) + b"".join(b for b, _ in packed)
    (pathlib.Path(__file__).parents[2] / "art" / "scape.bin").write_bytes(data)
    for name, (b, back) in zip(names, packed):
        print(f"{name}: {len(back) / RATE:.1f} s, {len(b)} bytes, peak {np.abs(back).max() / 32768:.2f}, level {np.sqrt(np.mean((back / 32768.) ** 2)):.3f}")
        if len(sys.argv) > 2:
            with wave.open(str(pathlib.Path(sys.argv[2]) / f"{name}.wav"), "wb") as w:
                w.setparams((1, 2, RATE, 0, "NONE", ""))
                w.writeframes(back.tobytes())


if __name__ == "__main__":
    main()
