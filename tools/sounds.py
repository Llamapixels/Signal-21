"""Makes the menu sounds: dist/Signal21/sound/*.wav. Soft, short tones; nothing recorded."""
import pathlib
import wave

import numpy as np

R = 48000
out = pathlib.Path(__file__).resolve().parent.parent / "dist/Signal21/sound"
out.mkdir(parents=True, exist_ok=True)


def tone(freq, ms, vol=0.3, attack=3, decay=0.35, warm=0.18):
    t = np.arange(int(R * ms / 1000)) / R
    env = np.minimum(1, t / (attack / 1000)) * np.exp(-t / (ms / 1000 * decay))
    env[-240:] *= np.linspace(1, 0, 240)
    return vol * env * (np.sin(2 * np.pi * freq * t) + warm * np.sin(4 * np.pi * freq * t))


def at(*parts):  # (start in ms, sound) ...
    a = np.zeros(max(int(R * s / 1000) + len(p) for s, p in parts))
    for s, p in parts:
        i = int(R * s / 1000)
        a[i:i + len(p)] += p
    return a


sounds = {
    "tick": tone(1150, 34, 0.22, 1, 0.22),
    "ok": at((0, tone(740, 90, 0.24)), (55, tone(1110, 130, 0.24))),
    "back": at((0, tone(740, 80, 0.20)), (50, tone(554, 110, 0.20))),
    "no": at((0, tone(233, 110, 0.32, 3, 0.4, 0.4)), (110, tone(196, 170, 0.32, 3, 0.4, 0.4))),
    "offer": at((0, tone(880, 150, 0.30)), (150, tone(1175, 150, 0.30)), (420, tone(880, 150, 0.30)), (570, tone(1175, 230, 0.30))),
    "done": at((0, tone(587, 220, 0.24)), (95, tone(740, 240, 0.24)), (190, tone(880, 420, 0.28))),
}
for name, a in sounds.items():
    with wave.open(str(out / f"{name}.wav"), "wb") as f:
        f.setnchannels(1), f.setsampwidth(2), f.setframerate(R)
        f.writeframes((np.clip(a, -1, 1) * 32767).astype("<i2").tobytes())
    print(name, f"{len(a) / R:.2f} s, peak {np.abs(a).max():.2f}")
