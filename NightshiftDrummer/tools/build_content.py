#!/usr/bin/env python3
"""
Nightshift 84 Drummer - content builder.

Converts drum material from the Open Samples library into the compact
FLAC set + library.json that the plugin embeds.

    python3 NightshiftDrummer/tools/build_content.py

Requirements: python3 + numpy, ffmpeg on PATH (for resampling + FLAC).

Every articulation is trimmed with ONE start/end point shared by all of its
mic channels, so the timing between close mics and overheads is preserved.
Levels are never normalised per file (that would wreck the mic balance);
instead each source gets a `gain_db` trim in library.json.
"""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]           # repo root
OUT = Path(__file__).resolve().parents[1] / "Content"
SMP = OUT / "samples"
SR = 48000

GRETSCH = ROOT / "PercussionInstruments/Drumsets/Pumodi_Gretsch_CatalinaMaple/Samples/individualMics"
LINN_NBKT = ROOT / "Synthesizers/Linn/LinnDrum/LinnDrum.nbkt"
BUCKET = ROOT / "PercussionInstruments/ABS Bucket/Samples"
SWELLS = ROOT / "PercussionInstruments/CymbalSwells/2sec"
ROTO = ROOT / "PercussionInstruments/Concert Percussion/Samples/Drums/Rototoms"
ADUFE = ROOT / "PercussionInstruments/World Percussion/Portugal/Adufe/Samples"

# Gretsch mic file suffix -> plugin bus. OHL/OHR are merged into one stereo OH file.
GRETSCH_MICS = {
    "KickMic": "KICK", "SnareMic": "SNARE", "Tom1Mic": "TOM1", "Tom2Mic": "TOM2",
    "Tom3Mic": "TOM3", "HiHatMic": "HAT",
}

# --------------------------------------------------------------------------- audio io

def read_wav_bytes(data: bytes):
    """Returns float32 array (frames, channels), samplerate. Handles 16/24/32-bit PCM."""
    import io
    w = wave.open(io.BytesIO(data))
    ch, sw, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
    raw = w.readframes(n)
    if sw == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
    elif sw == 3:
        a = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        v = a[:, 0] | (a[:, 1] << 8) | (a[:, 2] << 16)
        v = np.where(v >= 1 << 23, v - (1 << 24), v)
        x = v.astype(np.float32) / float(1 << 23)
    elif sw == 4:
        x = np.frombuffer(raw, dtype="<i4").astype(np.float32) / float(1 << 31)
    else:
        raise ValueError(f"unsupported sample width {sw}")
    return x.reshape(-1, ch), sr


def read_wav(path: Path):
    return read_wav_bytes(path.read_bytes())


def resample(x, sr):
    """Resample with ffmpeg (soxr if available) when the source isn't 48k."""
    if sr == SR:
        return x
    with tempfile.TemporaryDirectory() as td:
        src, dst = Path(td) / "in.wav", Path(td) / "out.f32"
        write_wav24(src, x, sr)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(src), "-ar", str(SR),
                        "-f", "f32le", "-acodec", "pcm_f32le", str(dst)], check=True)
        y = np.fromfile(dst, dtype="<f4").reshape(-1, x.shape[1])
    return y


def write_wav24(path: Path, x, sr):
    x = np.clip(x, -1.0, 1.0 - 1.0 / (1 << 23))
    v = np.round(x * (1 << 23)).astype(np.int32).reshape(-1)
    b = np.stack([(v & 0xFF), (v >> 8) & 0xFF, (v >> 16) & 0xFF], axis=1).astype(np.uint8).tobytes()
    with wave.open(str(path), "wb") as w:
        w.setnchannels(x.shape[1] if x.ndim > 1 else 1)
        w.setsampwidth(3)
        w.setframerate(sr)
        w.writeframes(b)


def write_flac(name: str, x):
    """x: (frames, ch) float. Writes samples/<name>.flac (24-bit) and returns the file name."""
    SMP.mkdir(parents=True, exist_ok=True)
    dst = SMP / f"{name}.flac"
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td) / "t.wav"
        write_wav24(tmp, x, SR)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(tmp), "-c:a", "flac",
                        "-compression_level", "8", str(dst)], check=True)
    return dst.name

# --------------------------------------------------------------------------- trimming

def trim_group(chans, rel_db=-62.0, abs_floor_db=-84.0, pre_ms=1.5, fade_ms=40.0, max_s=None):
    """chans: list of (frames, ch) arrays of equal length recorded simultaneously.
    Cuts all of them with one start/end so inter-mic timing is preserved."""
    n = min(len(c) for c in chans)
    chans = [c[:n] for c in chans]
    env = np.max(np.stack([np.max(np.abs(c), axis=1) for c in chans]), axis=0)
    peak = float(env.max()) + 1e-12
    thr_on = peak * 10 ** (-40 / 20)
    on = int(np.argmax(env > thr_on))
    start = max(0, on - int(pre_ms * SR / 1000))
    thr_off = max(peak * 10 ** (rel_db / 20), 10 ** (abs_floor_db / 20))
    # smoothed envelope (10 ms windows) so a single quiet sample doesn't end the tail
    win = int(0.01 * SR)
    m = len(env) // win
    blocks = env[: m * win].reshape(m, win).max(axis=1)
    loud = np.where(blocks > thr_off)[0]
    end = (loud[-1] + 2) * win if len(loud) else n
    end = min(n, max(end, start + int(0.05 * SR)))
    if max_s:
        end = min(end, start + int(max_s * SR))
    fade = min(int(fade_ms * SR / 1000), (end - start) // 2)
    ramp = np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
    out = []
    for c in chans:
        y = c[start:end].copy()
        y[-fade:] *= ramp[:, None]
        out.append(y.astype(np.float32))
    return out


def peak_db(arrs):
    p = max(float(np.max(np.abs(a))) for a in arrs)
    return 20 * np.log10(p + 1e-12)

# --------------------------------------------------------------------------- library

library = {"version": 1, "samplerate": SR, "sources": []}


def add_source(sid, name, family, kit, layers, gain_db=0.0, tune=0.0, multimic=False, desc=""):
    """layers: list of dicts {"vel": upper_velocity, "rr": [ {bus: file, ...}, ... ]}"""
    library["sources"].append({
        "id": sid, "name": name, "family": family, "kit": kit, "multimic": multimic,
        "gain_db": round(float(gain_db), 2), "tune": float(tune), "layers": layers, "desc": desc,
    })
    print(f"  + {sid:28s} {name:18s} layers={len(layers)} rr={[len(l['rr']) for l in layers]}")


def target_gain(arrs, target=-3.0):
    return target - peak_db(arrs)


# Peak level (dBFS, full velocity, before bus faders) each kind of hit is trimmed to,
# so pads are playable side by side. First matching key wins.
LEVEL_TARGETS = [
    ("hat_pd", -15), ("chick", -14), ("hat_cl", -10), ("hat_op", -10), ("cabasa", -14),
    ("cowbell", -12), ("conga", -10), ("xstick", -10), ("side", -11), ("clap", -9),
    ("sticks", -14), ("rim", -5), ("ride", -10), ("bell", -10), ("crash", -7), ("china", -7),
    ("splash", -9), ("swell", -9), ("kick", -6), ("snare", -5), ("tom", -7), ("roto", -7),
    ("open", -6), ("slap", -6), ("mute", -8),
]


def level_target(sid):
    for key, t in LEVEL_TARGETS:
        if key in sid:
            return float(t)
    return -8.0


def mix_peak_db(hit):
    """Approximate peak of a multi-mic hit as heard: close mics summed + overhead pair."""
    close = sum(x[:, 0] for b, x in hit.items() if b != "OH")
    oh = hit["OH"]
    n = min(len(close), len(oh))
    l, r = close[:n] + oh[:n, 0], close[:n] + oh[:n, 1]
    return 20 * np.log10(max(np.abs(l).max(), np.abs(r).max()) + 1e-12)

# --------------------------------------------------------------------------- CATALINA (Gretsch, 8 mics)

def gretsch_hit(art, rr_suffix=""):
    """Returns dict bus->array for one articulation hit (mono close mics + stereo OH)."""
    files = {}
    for mic, bus in GRETSCH_MICS.items():
        files[bus] = GRETSCH / f"gretschDrumset_{art}_{mic}{rr_suffix}.wav"
    ohl = GRETSCH / f"gretschDrumset_{art}_OHLMic{rr_suffix}.wav"
    ohr = GRETSCH / f"gretschDrumset_{art}_OHRMic{rr_suffix}.wav"
    data = {bus: read_wav(p)[0] for bus, p in files.items()}
    l, r = read_wav(ohl)[0], read_wav(ohr)[0]
    n = min(len(l), len(r))
    data["OH"] = np.concatenate([l[:n, :1], r[:n, :1]], axis=1)
    buses = list(data.keys())
    trimmed = trim_group([data[b] for b in buses])
    return dict(zip(buses, trimmed))


def build_catalina():
    print("CATALINA (Gretsch Catalina Maple, 8 mics)")
    arts = [
        # id suffix, gretsch articulation, display name, family, rr suffixes
        ("kick", "kick", "CAT KICK", "kick", [""]),
        ("snare", "snare", "CAT SNARE", "snare", [""]),
        ("snare_off", "snare snares off", "CAT SN OFF", "snare", [""]),
        ("rim", "snare rim", "CAT RIM", "snare", [""]),
        ("rim_off", "snare snares off rim", "CAT RIM OFF", "snare", [""]),
        ("xstick", "snare sidestick", "CAT XSTICK", "snare", [""]),
        ("xstick_off", "snare snares off sidestick", "CAT XSTK OFF", "snare", [""]),
        ("clap", "hand clap", "CAT CLAP", "perc", [""]),
        ("sticks", "stick click", "CAT STICKS", "perc", [""]),
        ("hat_cl", "hh closed", "CAT HAT CL", "hat", [""]),
        ("hat_pd", "hh foot", "CAT HAT PD", "hat", [""]),
        ("hat_op", "hh open", "CAT HAT OP", "hat", ["-001", "-002"]),
        ("tom1", "tom 1", "CAT RACK", "tom", [""]),
        ("tom2", "tom 2", "CAT FLOOR 1", "tom", [""]),
        ("tom3", "tom 3", "CAT FLOOR 2", "tom", [""]),
        ("tom1_rim", "tom 1 rim", "CAT RACK RIM", "tom", [""]),
        ("tom2_rim", "tom 2 rim", "CAT FLR1 RIM", "tom", [""]),
        ("tom3_rim", "tom 3 rim", "CAT FLR2 RIM", "tom", [""]),
        ("crash1", "crash 1", "CAT CRASH 1", "cymbal", [""]),
        ("crash2", "crash 2", "CAT CRASH 2", "cymbal", [""]),
        ("crash3", "crash 3", "CAT CRASH 3", "cymbal", [""]),
        ("ride", "ride", "CAT RIDE", "cymbal", [""]),
        ("bell", "ride bell", "CAT BELL", "cymbal", [""]),
        ("china", "china", "CAT CHINA", "cymbal", [""]),
        ("splash", "splash", "CAT SPLASH", "cymbal", [""]),
    ]
    hits = {}
    for sid, art, _name, _fam, rr in arts:
        hits[sid] = [gretsch_hit(art, s) for s in rr]
    # the session wasn't level-matched between articulations, so each one gets its own
    # trim (applied equally to all 8 mics, which keeps the mic balance intact)
    kit_gain = 0.0
    for sid, art, name, fam, rr in arts:
        kit_gain = level_target(sid) - max(mix_peak_db(h) for h in hits[sid])
        rrs = []
        for i, h in enumerate(hits[sid]):
            entry = {}
            for bus, x in h.items():
                entry[bus] = write_flac(f"cat_{sid}_r{i}_{bus.lower()}", x)
            rrs.append(entry)
        add_source(f"cat_{sid}", name, fam, "CATALINA", [{"vel": 127, "rr": rrs}],
                   gain_db=kit_gain, multimic=True,
                   desc=f"Gretsch Catalina Maple - {art} (8 mics)")

    # "hh close from open" only exists as the stereo kit mix, so it is a single-bus source
    x, sr = read_wav(GRETSCH.parent / "stereo" / "gretschDrumset_hh close from open_stereo.wav")
    (x,) = trim_group([resample(x, sr)])
    add_source("cat_hat_chick", "CAT CHICK", "hat", "CATALINA",
               [{"vel": 127, "rr": [{"SELF": write_flac("cat_hat_chick", x)}]}],
               gain_db=target_gain([x], level_target("chick")), desc="Gretsch Catalina Maple - hi-hat close from open (stereo mix)")

# --------------------------------------------------------------------------- LINN

# Battery stores the LinnDrum hits as numbered files only. Labels below come
# from spectral analysis (duration, pitch, noise content) - not from metadata.
LINN_MAP = {
    "003": ("kick", "LINN KICK", "kick"),
    "002": ("snare", "LINN SNARE", "snare"),
    "001": ("rim", "LINN RIM", "snare"),
    "006": ("xstick", "LINN XSTICK", "snare"),
    "011": ("clap", "LINN CLAP", "perc"),
    "012": ("hat_cl", "LINN HAT CL", "hat"),
    "013": ("hat_op", "LINN HAT OP", "hat"),
    "016": ("tom_hi", "LINN TOM HI", "tom"),
    "014": ("tom_mid", "LINN TOM MID", "tom"),
    "015": ("tom_lo", "LINN TOM LO", "tom"),
    "017": ("tom_flr", "LINN TOM FLR", "tom"),
    "004": ("crash", "LINN CRASH", "cymbal"),
    "005": ("ride", "LINN RIDE", "cymbal"),
    "007": ("cowbell", "LINN COWBELL", "perc"),
    "010": ("cabasa", "LINN CABASA", "perc"),
    "009": ("conga_hi", "LINN CONGA H", "perc"),
    "008": ("conga_lo", "LINN CONGA L", "perc"),
}


def build_linn():
    print("LINN (LinnDrum, extracted from Battery kit)")
    d = LINN_NBKT.read_bytes()
    offs = [m.start() for m in re.finditer(b"RIFF", d)]
    order = ["005", "006", "007", "008", "009", "010", "011", "012", "013", "014",
             "015", "016", "017", "001", "002", "003", "004"]
    raw = {}
    for o, num in zip(offs, order):
        size = struct.unpack("<I", d[o + 4:o + 8])[0]
        x, sr = read_wav_bytes(d[o:o + 8 + size])
        raw[num] = resample(x, sr)
    for num, (sid, name, fam) in LINN_MAP.items():
        (x,) = trim_group([raw[num]], rel_db=-60)
        f = write_flac(f"linn_{sid}", x)
        add_source(f"linn_{sid}", name, fam, "LINN", [{"vel": 127, "rr": [{"SELF": f}]}],
                   gain_db=target_gain([x], level_target(sid)), desc=f"LinnDrum hit #{num}")

# --------------------------------------------------------------------------- BUCKET (velocity layers + RR)

def build_bucket():
    print("BUCKET (ABS bucket trash kit)")
    arts = {
        "openCenter": ("kick", "BUCKET BOOM", "kick", -7.0),
        "mutedCenter": ("snare", "BUCKET THUD", "snare", 0.0),
        "rim": ("rim", "BUCKET RIM", "snare", 0.0),
        "edge": ("tom", "BUCKET EDGE", "tom", 0.0),
        "side": ("side", "BUCKET SIDE", "perc", 0.0),
    }
    files = sorted(BUCKET.glob("*.wav"))
    all_arrays = []
    staged = {}
    for f in files:
        m = re.match(r"openSamples_bucket_(\w+?)_[A-G]#?\d__(p|mf|f)_.*_(\d+)\.wav", f.name)
        if not m:
            continue
        art, dyn, rr = m.group(1), m.group(2), int(m.group(3))
        x, sr = read_wav(f)
        (x,) = trim_group([resample(x, sr)], rel_db=-60)
        staged.setdefault(art, {}).setdefault(dyn, []).append((rr, x))
        all_arrays.append(x)
    for art, (sid, name, fam, tune) in arts.items():
        layers = []
        arrays = []
        for dyn, vel in (("p", 40), ("mf", 80), ("f", 127)):
            rrs = []
            for rr, x in sorted(staged[art][dyn], key=lambda t: t[0]):
                rrs.append({"SELF": write_flac(f"bucket_{sid}_{dyn}_r{rr}", x)})
                arrays.append(x)
            layers.append({"vel": vel, "rr": rrs})
        add_source(f"bucket_{sid}", name, fam, "BUCKET", layers, gain_db=target_gain(arrays, level_target("bucket_" + sid) + (2.0 if sid == "side" else 0.0)),
                   tune=tune, desc=f"ABS bucket - {art} (3 dynamics, round robin)")

# --------------------------------------------------------------------------- ADUFE (frame drum)

def build_adufe():
    print("ADUFE (Portuguese frame drum)")
    sizes = {"AG": ("Adufe Grande", "G", "tom"), "AM": ("Adufe Médio", "M", "tom"),
             "AF": ("Adufe Afinação", "F", "perc")}
    for pre, (folder, short, fam) in sizes.items():
        for art in ("Open", "Slap", "Mute"):
            layers, arrays = [], []
            for dyn, vel in (("pp", 25), ("p", 50), ("mf", 80), ("f", 105), ("ff", 127)):
                p = ADUFE / folder / f"{folder} {art}" / f"{pre}_{art}_{dyn}.wav"
                x, sr = read_wav(p)
                (x,) = trim_group([resample(x, sr)], rel_db=-54, fade_ms=80)
                arrays.append(x)
                layers.append({"vel": vel, "rr": [{"SELF": write_flac(f"adufe_{pre.lower()}_{art.lower()}_{dyn}", x)}]})
            fam_here = "snare" if art == "Slap" else fam
            add_source(f"adufe_{pre.lower()}_{art.lower()}", f"ADUFE {short} {art.upper()}", fam_here,
                       "ADUFE", layers, gain_db=target_gain(arrays, level_target(art.lower())),
                       desc=f"{folder} - {art} (5 dynamics)")

# --------------------------------------------------------------------------- ROTOTOMS

def build_roto():
    print("ROTO (concert rototoms)")
    for t in (1, 2, 3):
        rrs, arrays = [], []
        for f in sorted(ROTO.glob(f"rototom_{t}_*.wav")):
            x, sr = read_wav(f)
            (x,) = trim_group([resample(x, sr)], rel_db=-60)
            arrays.append(x)
            rrs.append({"SELF": write_flac(f"roto_{t}_{f.stem.split('_')[-1]}", x)})
        add_source(f"roto_{t}", f"ROTO TOM {t}", "tom", "ROTO", [{"vel": 127, "rr": rrs}],
                   gain_db=target_gain(arrays, level_target("roto")), desc=f"Rototom {t} ({len(rrs)} round robins)")

# --------------------------------------------------------------------------- SWELLS

def build_swells():
    print("SWELL (suspended cymbal swells)")
    layers, arrays = [], []
    for dyn, vel in (("pp", 22), ("p", 43), ("mp", 64), ("mf", 85), ("f", 106), ("ff", 127)):
        rrs = []
        for rr in (1, 2):
            x, sr = read_wav(SWELLS / f"2secsus_{dyn}{rr}.wav")
            (x,) = trim_group([resample(x, sr)], rel_db=-48, fade_ms=600, max_s=7.0)
            arrays.append(x)
            rrs.append({"SELF": write_flac(f"swell_{dyn}_r{rr}", x)})
        layers.append({"vel": vel, "rr": rrs})
    add_source("swell", "SWELL", "cymbal", "SWELL", layers, gain_db=target_gain(arrays, level_target("swell")),
               desc="Mallet cymbal swell, 2 s rise (6 dynamics x 2 rr)")

# --------------------------------------------------------------------------- main

def main():
    if subprocess.run(["ffmpeg", "-version"], capture_output=True).returncode != 0:
        sys.exit("ffmpeg is required")
    if SMP.exists():
        for f in SMP.glob("*.flac"):
            f.unlink()
    build_catalina()
    build_linn()
    build_bucket()
    build_adufe()
    build_roto()
    build_swells()
    (OUT / "library.json").write_text(json.dumps(library, indent=1, ensure_ascii=True))
    total = sum(f.stat().st_size for f in SMP.glob("*.flac"))
    print(f"\n{len(library['sources'])} sources, {len(list(SMP.glob('*.flac')))} files, {total/1e6:.1f} MB")


if __name__ == "__main__":
    main()
