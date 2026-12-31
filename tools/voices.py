"""Makes the spoken lines: dist/Signal21/voice/*.mp3 and src/voice.inc (what is said, for the subtitles).
Needs the Kokoro voice model (Apache-2.0). Also src/chatter.inc: the other officers, from chatter.py.
Usage: python voices.py <folder with kokoro-v1.0.onnx and voices-v1.0.bin> [part/parts] [only these ids ...]"""
import pathlib
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from chatter import REPLIES, TALKS, UNITS  # noqa: E402
from stores import areas  # noqa: E402

here = pathlib.Path(__file__).resolve().parent.parent
out = here / "dist/Signal21/voice"
RATE = 24000

# who: (Kokoro voice, speed, over the radio)
WHO = {"d": ("af_sarah", 1.06, True)} | {u: (v, s, u) for u, (v, s) in UNITS.items()}

CALL = ["Unit twenty-one, armed robbery at a store {in}. The suspect is still on scene. Respond code three.",
        "Twenty-one, a clerk {in} just hit the panic button. The caller says the suspect may have a gun. Respond code three.",
        "Robbery in progress, a store {in}. Twenty-one, you're the closest unit. Please respond."]
DISPATCH = {
    "on": ["Good to have you, twenty-one. You're in service.", "Copy, twenty-one. Showing you on duty.", "Welcome back, twenty-one. The board is all yours."],
    "off": ["Copy, twenty-one. Showing you off duty. Get home safe.", "Ten-four, twenty-one. Good work out there."],
    "ack": ["Ten-four, twenty-one.", "Copy that. Showing you en route.", "Copy, twenty-one. Use caution."],
    "scene": ["Copy, twenty-one. On scene. Watch yourself.", "Ten-four, showing you on scene."],
    "run": ["Copy, foot pursuit. Units are heading your way.", "Ten-four, twenty-one. Keep us updated on that direction."],
    "shots": ["All units, shots fired. Officer needs assistance.", "Copy, shots fired. Stay in cover, twenty-one."],
    "cuffed": ["Copy, one in custody. Nice work.", "Ten-four, twenty-one. One in custody."],
    "booked": ["Copy, twenty-one. Suspect is booked. You're clear.", "Ten-four. Good arrest, twenty-one. Show yourself available."],
    "van": ["Copy, twenty-one. A transport unit will take it from there.", "Ten-four, transport is on the way to you."],
    "down": ["Copy, suspect down. Medical is en route.", "Ten-four. Hold the scene, twenty-one. Medics are coming."],
    "lost": ["Copy, twenty-one. We'll put out a description.", "Ten-four. Good try, twenty-one. Go available."],
    "late": ["Twenty-one, another unit has that robbery. Go available.", "Disregard, twenty-one. The suspect is gone on arrival."],
    "cancel": ["Copy, twenty-one. I'll send someone else.", "Ten-four. Reassigning that call."],
    "gun": ["Unit twenty-one, caller reports a person waving a gun. Use caution. Respond code three.", "Twenty-one, person with a firearm near a store. Several calls on this one."],
    "brawl": ["Twenty-one, fight in progress on the street. Two people involved.", "Unit twenty-one, caller says two people are throwing punches outside a store."],
    "odd": ["Twenty-one, suspicious person hanging around a store. Check them out when you get there.", "Unit twenty-one, owner wants somebody moved along. No weapons seen."],
    "wanted": ["Twenty-one, possible sighting of a wanted person. Confirm their ID before you take them in.", "Unit twenty-one, a tip says someone with an active warrant is in your area."],
    "rowdy": ["Twenty-one, someone's drunk and shouting at customers. Go have a word.", "Unit twenty-one, intoxicated person outside a store. Please respond."],
    "stolen": ["Twenty-one, we have a tracker on a stolen vehicle. It's on your map. Get behind it and light it up.", "Unit twenty-one, stolen car on the move near you. Owner is not inside."],
    "reckless": ["Twenty-one, reckless driver, all over the road. Find them and pull them over.", "Unit twenty-one, several callers report a possible drunk driver near you."],
    "help": ["All units, officer needs assistance, shots fired. Twenty-one, you're the closest.", "Officers under fire! Twenty-one, get there now, code three."],
    "hurt": ["Twenty-one, person down on the sidewalk, not getting up. Check on them and call for medics.", "Unit twenty-one, welfare check. Caller says somebody collapsed outside a store."],
    "shoplift": ["Twenty-one, shoplifter leaving a store with a bag full of goods. Staff are pointing them out.", "Unit twenty-one, theft at a store. The suspect is still outside."],
    "carbreak": ["Twenty-one, someone's breaking into parked cars. The caller is watching them now.", "Unit twenty-one, auto burglary in progress. One suspect on foot."],
    "chase": ["Copy, vehicle pursuit. All units, clear the channel for twenty-one.", "Ten-four, twenty-one is in pursuit. Call out your backup if you need it."],
    "bail": ["Copy, suspect is out of the car. Watch your crossfire."],
    "stop": ["Copy, twenty-one. Showing you on a traffic stop.", "Ten-four, traffic stop. Check in when you're clear."],
    "clear": ["Copy, twenty-one. Showing you clear.", "Ten-four, back in service."],
    "handled": ["Copy, twenty-one. Thanks for sorting that out.", "Ten-four, I'll close that call."],
    "backup": ["Copy, twenty-one. Backup is on the way, code three.", "Ten-four, sending you another unit."],
    "medics": ["Copy, medics are rolling to you.", "Ten-four, ambulance is on the way."],
    "tow": ["Copy, sending a unit to pick up that vehicle."],
    "loaded": ["Copy, transport has the prisoner. You're clear, twenty-one.", "Ten-four, one on board. Good work out there."],
    "nograce": ["Twenty-one, the station had nothing to hold them on. They were let go."],
    "lostcar": ["Copy, visual lost. I'll put the car out to all units."],
    "saved": ["Copy, patient is with the medics. Good job, twenty-one."],
    "dispute": ["Twenty-one, two people arguing in the street. The caller thinks one of them got hit.", "Unit twenty-one, disturbance, two parties. Sort out who started it."],
    "hunt": ["Twenty-one, robbery a few minutes ago. The suspect left on foot and is still in the area.", "Unit twenty-one, help us find a robbery suspect. Last seen walking near a store."],
    "alarm": ["Twenty-one, burglar alarm at a store. No answer from the owner.", "Unit twenty-one, silent alarm. It may be nothing. Check the outside."],
    "sighting": ["Twenty-one, another caller just saw them. I moved the search area on your map.", "Unit twenty-one, new sighting. Check your map."],
    "air": ["Copy, air one is lifting off.", "Ten-four, the helicopter is on its way to you."],
    "airspot": ["Air one has eyes on your suspect.", "Twenty-one, air one is overhead and has them in sight."],
    "airfuel": ["Air one is low on fuel and heading back."],
    "block": ["Copy, units are blocking the road ahead. Spikes are out.", "Ten-four, setting up a roadblock in front of them."],
    "spiked": ["They hit the spikes! Tires are gone."],
    "officerdown": ["Officer down! All units, respond."],
    "crew": ["Twenty-one, armed robbery in progress, three suspects. A car is waiting for them out front.", "Unit twenty-one, silent alarm at a store. Several people with guns, engine running outside."],
    "armed": ["Twenty-one, tracker on a car used in an armed robbery. More than one inside. Stop them at gunpoint.", "Unit twenty-one, robbery suspects on the move near you. Armed. Do not walk up to that car."],
    "hostage": ["Twenty-one, someone is holding a person at gunpoint. Go in quiet, and keep them talking.", "Unit twenty-one, hostage situation in the street. SWAT is standing by if you want them."],
    "s_mug": ["Twenty-one, we're getting calls about a robbery right where you are."],
    "s_brawl": ["Copy, twenty-one, showing you with a fight in the street."],
    "s_snatch": ["Copy, twenty-one, foot pursuit, stolen purse."],
    "s_thief": ["Twenty-one, that plate belongs to a parked car. The owner has no idea."],
    "s_racer": ["Copy, twenty-one, go ahead and stop them."],
    "s_hurt": ["Copy, twenty-one. Tell me if you need medics."],
    "swat": ["Copy, SWAT is rolling to you now.", "Ten-four, the team is loaded up and on the way."],
    "breach": ["All units, SWAT is going in."],
    "k9": ["Copy, sending you a dog and a handler.", "Ten-four, K-9 is on the way."],
    "scent": ["K-9 is tracking. Stay behind the dog."],
    "dogspot": ["K-9 found your suspect."],
    "shotscar": ["Shots fired from the vehicle! All units, use caution."],
    "freed": ["Copy, the hostage is safe. Good work, twenty-one."],
}

def lines():
    for key, name in areas:
        for i, t in enumerate(CALL):
            yield f"d_call_{key}_{i + 1}", "d", t.replace("{in}", f"in {name}" if name else "close to you")
    for who, table in (("d", DISPATCH),):
        for key, texts in table.items():
            for i, t in enumerate(texts):
                yield f"{who}_{key}_{i + 1}", who, t


def chatter():  # id, who, text, the talk it's part of, whether that follows up on the one before
    for n, talk in enumerate(TALKS):
        for i, t in enumerate(talk):
            who, text = t.lstrip(">").split(": ", 1)
            yield f"c_{n + 1}_{i + 1}", who, text, n, talk[0].startswith(">")


def replies():  # id, who, text, the name in the subtitle
    for key, (name, unit, texts) in REPLIES.items():
        for i, t in enumerate(texts):
            who, text = (unit, t) if unit else t.split(": ", 1)
            yield f"r_{key}_{i + 1}", who, text, name


def trim(a, level=0.012):
    on = np.flatnonzero(np.abs(a) > level)
    return a[max(0, on[0] - 480):on[-1] + 1400] if len(on) else a


def band(a, lo, hi):  # smooth edges, so nothing rings
    n = len(a) + 4800
    f = np.fft.rfftfreq(n, 1 / RATE)
    g = 1 / (1 + (lo / np.maximum(f, 1)) ** 6) / (1 + (f / hi) ** 8)
    return np.fft.irfft(np.fft.rfft(a, n) * g, n)[:len(a)]


def level(a, target, amount):  # evens out loud and quiet words
    w = np.hanning(1200)
    rms = np.sqrt(np.convolve(a * a, w / w.sum(), "same") + 1e-6)
    return a * (target / np.maximum(rms, target * 0.25)) ** amount


def radio(a, rng):
    """Like a good police radio: a short key-up click, clear speech in a narrow band, a soft hiss under it, a short squelch tail."""
    v = level(band(a, 330, 3500), 0.16, 0.7)
    v = np.tanh(v * 2.0) / 2.0
    lead, tail = int(0.11 * RATE), int(0.15 * RATE)
    total = np.concatenate([np.zeros(lead), v, np.zeros(tail)])
    hiss = band(rng.standard_normal(len(total)), 600, 3200)
    hiss /= np.sqrt(np.mean(hiss ** 2))
    amp = np.full(len(total), 0.006)
    t = np.arange(tail) / RATE
    amp[-tail:] = 0.055 * np.minimum(1, t / 0.004) * np.exp(-t / 0.045)
    t = np.arange(lead) / RATE
    amp[:lead] = 0.006 + 0.03 * np.exp(-((t - 0.02) / 0.008) ** 2)
    return band(total + hiss * amp, 250, 4200)


def unit(a, rng, who):
    """Another officer: a microphone in a car, on a boat or in a helicopter. Any narrower, dirtier or noisier than this and Windows'
    speech recognition loses the words, the deep voices first (4 % understood at 420 to 2900 Hz, about 50 % like this, 65 % clean)."""
    v = level(band(a, 180, 4300), 0.16, 0.7)
    v = np.tanh(v * 1.35) / 1.35
    lead, tail = int(0.13 * RATE), int(0.19 * RATE)
    total = np.concatenate([np.zeros(lead), v, np.zeros(tail)])
    n = len(total)
    t = np.arange(n) / RATE
    bed = band(rng.standard_normal(n), 300, 1500 if who != "marine two" else 2400)
    bed /= np.sqrt(np.mean(bed ** 2))
    if who == "air":
        bed *= 0.35 + 1.1 * np.maximum(0, np.sin(2 * np.pi * 11.5 * t)) ** 3
    if who == "marine two":
        bed *= 1 + 0.5 * np.sin(2 * np.pi * 0.7 * t + rng.random() * 6)
    amp = np.full(n, {"air": 0.009, "marine two": 0.005, "transport": 0.003, "swat": 0.003}.get(who, 0.0015 + 0.0015 * rng.random()))
    amp[-tail:] = 0
    hiss = band(rng.standard_normal(n), 700, 3000)
    hiss /= np.sqrt(np.mean(hiss ** 2))
    click = np.full(n, 0.0025)
    e = np.arange(tail) / RATE
    click[-tail:] = 0.075 * np.minimum(1, e / 0.004) * np.exp(-e / 0.06)
    e = np.arange(lead) / RATE
    click[:lead] = 0.0025 + 0.035 * np.exp(-((e - 0.03) / 0.01) ** 2)
    return band(total + bed * amp + hiss * click, 140, 4800)


def finish(a, peak):
    a = a * (peak / max(1e-6, float(np.max(np.abs(a)))))
    n = 120
    a[:n] *= np.linspace(0, 1, n)
    a[-n:] *= np.linspace(1, 0, n)
    return a


def main():
    from kokoro_onnx import Kokoro
    model = pathlib.Path(sys.argv[1])
    only = sys.argv[2:]
    part, parts = 0, 1
    if only and "/" in only[0]:
        part, parts = map(int, only.pop(0).split("/"))
    k = Kokoro(str(model / "kokoro-v1.0.onnx"), str(model / "voices-v1.0.bin"))
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    talks, answers = list(chatter()), list(replies())
    for number, (name, who, text) in enumerate(list(lines()) + [t[:3] for t in talks] + [r[:3] for r in answers]):
        voice, speed, over = WHO[who]
        f = out / f"{name}.mp3"
        if name[0] == "d":
            rows.append((name, text))
        if number % parts != part:
            continue
        if (only and not any(name.startswith(o) for o in only)) or (not only and f.exists()):
            continue
        a, rate = k.create(text.replace("K-9", "K nine"), voice=voice, speed=speed, lang="en-us")
        assert rate == RATE
        a = trim(np.asarray(a, dtype=np.float64))
        a = finish(radio(a, np.random.default_rng(number)) if over is True else unit(a, np.random.default_rng(number), over), 0.80) if over else finish(level(band(a, 90, 11000), 0.14, 0.4), 0.85)
        with tempfile.TemporaryDirectory() as d:
            raw = pathlib.Path(d) / "a.raw"
            raw.write_bytes((a * 32767).astype("<i2").tobytes())
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", str(raw), "-c:a", "libmp3lame",
                            "-b:a", "64k", "-map_metadata", "-1", str(f)], check=True)
        print(f"{len(a) / RATE:5.2f} s  {name}", flush=True)
    inc = ["// What each voice file says. Made by tools/voices.py."] + [f'{{"{n}", "{t}"}},' for n, t in rows]
    (here / "src/voice.inc").write_text("\n".join(inc) + "\n", encoding="ascii")
    inc = ["// The other officers on the radio. Made by tools/voices.py out of tools/chatter.py. {talk, follows up on the one before, id, words}"]
    inc += [f'{{{n}, {str(after).lower()}, {{"{name}", "{text}"}}}},' for name, _, text, n, after in talks]
    (here / "src/chatter.inc").write_text("\n".join(inc) + "\n", encoding="ascii")
    inc = ["// What they say about the player's own work. Made by tools/voices.py out of tools/chatter.py. {id, words, who}"]
    inc += [f'{{"{name}", "{text}", {chr(34) + who + chr(34) if who else "nullptr"}}},' for name, _, text, who in answers]
    (here / "src/replies.inc").write_text("\n".join(inc) + "\n", encoding="ascii")
    print(len(rows), "lines of dispatch,", len(talks), "of chatter,", len(answers), "replies")


if __name__ == "__main__":
    main()
