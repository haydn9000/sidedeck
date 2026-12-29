"""Makes everything the device says, and the start-up track, and packs them into art/voice.bin.

  pip install kokoro-onnx==0.7.0 numpy==2.3.5 scipy==1.18.1
  python tools/sound/voice.py MODEL_DIR [WAV_DIR]

MODEL_DIR holds kokoro-v1.0.onnx and voices-v1.0.bin from
https://github.com/thewh1teagle/kokoro-onnx/releases/tag/model-files-v1.0
The model speaks on your PC only; the device just plays the result. WAV_DIR gets a copy to listen to.

Packed: the number of clips (uint16), their lengths in samples (uint32 each), then the clips: 22050 Hz, one channel,
IMA ADPCM with four bits per sample, the low half of a byte first, each clip starting from zero. Order: core::Line.
"""
import pathlib
import struct
import sys
import wave

import numpy as np
from scipy import signal

RATE = 22050
SPEAKER = "af_heart"
LINES = ["Time's up.", "Wake up.", "Get ready.", "Go!", "Rest.", "Last round.", "Workout complete.", "Three.", "Two.", "One.", "Focus.", "Take a break.", "Session complete.",
         "Breathe in.", "Hold.", "Breathe out.", "Well done.", "Battery low.", "Going dark.", "New record!", "Heads.", "Tails.", "Warning. Attack detected.", "Voice on.", "Connected.", "Disconnected."]


def filt(x, kind, f, rate=RATE, order=2):
    return signal.sosfilt(signal.butter(order, f, kind, fs=rate, output="sos"), x)


def speak(model, text):
    a, rate = model.create(text, voice=SPEAKER, speed=1.0, lang="en-us")
    a = signal.resample_poly(a, RATE // 150, rate // 150)
    loud = np.flatnonzero(np.abs(a) > .02 * np.abs(a).max())
    return a[max(0, loud[0] - 200):loud[-1] + 900]


def android(x):  # a clear voice in a metal body
    x = filt(x, "highpass", 180)
    out = x.copy()
    for ms, k in ((5.3, .42), (8.9, .3)):  # two short echoes that ring
        d = int(RATE * ms / 1000)
        for i in range(d, len(out), d):
            out[i:i + d] += k * out[i - d:i][:len(out[i:i + d])] * .8
    t = np.arange(len(x)) / RATE
    out = .62 * x / np.abs(x).max() + .38 * out / np.abs(out).max() * (1 + .5 * np.sin(2 * np.pi * 62 * t))
    out += .25 * filt(out, "highpass", 2500)  # consonants, for a small speaker
    return level(np.tanh(out / np.abs(out).max() * 2.2))


def level(x, peak=.92):
    n = min(len(x) // 2, 120)
    x = x / np.abs(x).max() * peak
    x[:n] *= np.linspace(0, 1, n)
    x[-n:] *= np.linspace(1, 0, n)
    return x


def saws(f, n, rate, voices=7, spread=.009, seed=1):  # f: a number, or one per sample
    r = np.random.default_rng(seed)
    f = np.broadcast_to(f, n)
    return sum(2 * ((np.cumsum(f * (1 + spread * k)) / rate + r.random()) % 1) - 1 for k in np.linspace(-1, 1, voices)) / voices


def sweep(x, cut, rate, res=1.2):  # a low-pass whose edge moves; two poles
    lo = bp = 0.0
    out = np.empty_like(x)
    g = 2 * np.sin(np.pi * np.minimum(cut, rate / 6.5) / rate)
    for i, v in enumerate(x):
        hi = v - lo - bp / res
        bp += g[i] * hi
        lo += g[i] * bp
        out[i] = lo
    return out


def vocoder(voice, carrier, rate):  # the chord speaks
    out = np.zeros(len(voice))
    edges = np.geomspace(150, 7500, 23)
    for a, b in zip(edges, edges[1:]):
        v = filt(voice, "bandpass", (a, b), rate)
        env = filt(np.abs(v), "lowpass", 45, rate)
        out += filt(carrier, "bandpass", (a, b), rate) * np.maximum(env, 0)
    return out / np.abs(out).max()


def intro(words=None):
    """Data streams in, a second of silence cut out of it, then the drop: a growling bass, a wide chord, and the city's voice."""
    rate, end, drop = 44100, 4.1, 1.15
    n = int(rate * end)
    t = np.arange(n) / rate
    r = np.random.default_rng(7)
    dry, wet = np.zeros(n), np.zeros(n)

    def at(s):
        return int(s * rate)

    # Before the drop: noise and a chord rise together, chopped faster and faster
    k = np.clip(t / drop, 0, 1)
    rise = saws(110 * 2 ** (k * 1.0), n, rate, 7, .012) * .8 + .35 * r.uniform(-1, 1, n)
    rise = sweep(rise, 250 + 6500 * k ** 2.2, rate, 2.2)
    chop = (np.cumsum(6 + 26 * k ** 2) / rate % 1) < .55
    chop = filt(chop.astype(float), "lowpass", 220, rate)
    dry += rise * chop * k ** 1.3 * .5 * (t < drop - .07)
    for i in range(26):  # packets of data, getting denser
        s, f = (drop - .1) * (i / 26) ** .75, r.choice([880, 1175, 1319, 1760, 2349, 2637])
        m = at(.028)
        u = np.arange(m) / rate
        blip = np.sign(np.sin(2 * np.pi * f * u)) * np.sign(np.sin(2 * np.pi * f * 1.51 * u)) * np.exp(-u * 70)
        dry[at(s):at(s) + m] += .07 * blip
        wet[at(s):at(s) + m] += .06 * blip

    # The drop
    u = np.maximum(0, t - drop)
    on = t >= drop
    kick = np.sin(2 * np.pi * (52 * u + 170 / 26 * (1 - np.exp(-26 * u)))) * np.exp(-u * 7)
    crack = filt(r.uniform(-1, 1, n), "bandpass", (900, 7000), rate) * np.exp(-u * 24)
    dry += on * (np.tanh(kick * 3) * .5 + crack * .35)
    wet += on * crack * .35
    wub = .5 + .5 * np.cos(2 * np.pi * np.cumsum(np.where(u < .92, 4.35, 8.7)) / rate + 2.2)
    note = np.where(u < .92, 55, np.where(u < 1.38, 43.65, 55.0))
    growl = saws(note * 2, n, rate, 5, .014, 3) + .6 * saws(note, n, rate, 3, .01, 4)
    growl = np.tanh(3.2 * sweep(growl, 160 + 2300 * wub ** 2, rate, 3))
    dry += on * growl * .34 * np.exp(-np.maximum(0, u - 1.5) * 2.4) * np.minimum(1, u * 200)
    chord = sum(saws(f, n, rate, 7, .008, 10 + i) for i, f in enumerate((220, 329.6, 392, 493.9, 587.3))) / 5  # A minor, wide open
    open_ = sweep(chord, 500 + 6500 * np.exp(-u * 1.7), rate, 1.1)
    stab = on * open_ * np.exp(-u * 1.15)
    pump = 1 - .55 * np.exp(-(u % .46) * 9)
    dry += stab * pump * .55
    wet += stab * .5

    # The voice, half human, half chord
    said = np.zeros(n)
    if words is not None:
        v = signal.resample_poly(words, 2, 1)
        s = at(drop + .5)
        v = v[:n - s] / np.abs(v).max()
        robot = vocoder(v, chord[s:s + len(v)] + .25 * r.uniform(-1, 1, len(v)), rate)
        said[s:s + len(v)] = .62 * v + .55 * robot
    duck = 1 - .72 * np.clip(filt((np.abs(said) > .04).astype(float), "lowpass", 5, rate), 0, 1)

    tail = r.normal(0, 1, at(1.6)) * np.exp(-np.arange(at(1.6)) / rate * 4.2)
    tail = filt(tail, "bandpass", (250, 6000), rate)
    room = signal.fftconvolve(wet + said * .28, tail)[:n]
    mix = (dry + room / np.abs(room).max() * .33) * duck + said * .95
    mix = filt(mix, "highpass", 110, rate)  # the small speaker has nothing below that, and would only rattle
    mix = np.tanh(mix / np.percentile(np.abs(mix), 99.7) * 1.25)
    mix *= np.clip((end - t) / .9, 0, 1) ** 1.5
    return level(signal.resample_poly(mix, 1, 2))


STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
        724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
        18500, 20350, 22385, 24623, 27086, 29794, 32767]
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]


def pack(x):  # returns the bytes, and what the device will make of them
    p = i = 0
    codes, back = [], []
    for v in np.round(np.asarray(x) * 32767).astype(int).tolist():
        s, d = STEP[i], v - p
        c = 8 if d < 0 else 0
        d = abs(d)
        q = s >> 3
        for bit, part in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= part:
                c |= bit
                d -= part
                q += part
        p = max(-32768, min(32767, p - q if c & 8 else p + q))
        i = max(0, min(88, i + MOVE[c & 7]))
        codes.append(c)
        back.append(p)
    codes += [0] * (len(codes) % 2)
    return bytes(a | b << 4 for a, b in zip(codes[::2], codes[1::2])), np.array(back, "<i2")


def main():
    from kokoro_onnx import Kokoro
    folder = pathlib.Path(sys.argv[1])
    model = Kokoro(str(folder / "kokoro-v1.0.onnx"), str(folder / "voices-v1.0.bin"))
    clips = [intro(speak(model, "Sidedeck, online.")), intro()] + [android(speak(model, s)) for s in LINES]
    packed = [pack(c) for c in clips]
    out = struct.pack("<H", len(clips)) + b"".join(struct.pack("<I", len(c)) for c in clips) + b"".join(p for p, _ in packed)
    (pathlib.Path(__file__).parents[2] / "art" / "voice.bin").write_bytes(out)
    print(len(clips), "clips,", len(out), "bytes")
    for i, ((_, back), c, name) in enumerate(zip(packed, clips, ["start-up", "start-up without words"] + LINES)):
        noise = 10 * np.log10(np.mean(c ** 2) / np.mean((back / 32767 - c) ** 2))
        print(f"{i:2} {len(c) / RATE:.2f} s, {noise:.0f} dB clean: {name}")
        if len(sys.argv) > 2:
            with wave.open(str(pathlib.Path(sys.argv[2]) / f"{i:02}.wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(RATE)
                w.writeframes(back.tobytes())


if __name__ == "__main__":
    main()
