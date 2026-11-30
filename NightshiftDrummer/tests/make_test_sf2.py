#!/usr/bin/env python3
"""
Writes a tiny SoundFont 2 drum kit with known contents for NsRenderTest:

  bank 128 / prog 0  "NS TEST KIT"
    35-36  kick   2 velocity layers (0-63 soft sample, 64-127 hard sample)
    38     snare  stereo pair (left zone pan -500, right zone pan +500)
    42     hat    closed  exclusive class 1
    46     hat    open    exclusive class 1
    49     crash  looped sample, release envelope ~2 s
    75     claves (no pad uses 75 -> tests SF2 THRU)
  bank 0 / prog 5    "NS TEST MELODIC" (checks drum banks sort first)

16-bit smpl + sm24 chunk (24-bit). Usage: make_test_sf2.py out.sf2
"""
import struct
import sys

import numpy as np

SR = 44100
rng = np.random.default_rng(84)


def env(n, tau):
    return np.exp(-np.arange(n) / (tau * SR))


def kick(amp):
    n = int(0.45 * SR)
    t = np.arange(n) / SR
    f = 50 + 90 * np.exp(-t * 25)
    return amp * np.sin(2 * np.pi * np.cumsum(f) / SR) * env(n, 0.12)


def noise(sec, tau, amp, hp=False):
    n = int(sec * SR)
    x = rng.standard_normal(n)
    if hp:
        x = np.diff(np.concatenate([[0], x]))
    return amp * x / np.abs(x).max() * env(n, tau)


samples = {
    "kick_soft": kick(0.3),
    "kick_hard": kick(0.95),
    "snare_L": noise(0.3, 0.07, 0.8) + 0.3 * np.sin(2 * np.pi * 190 * np.arange(int(0.3 * SR)) / SR) * env(int(0.3 * SR), 0.05),
    "snare_R": noise(0.3, 0.07, 0.8),
    "hat_cl": noise(0.08, 0.02, 0.6, hp=True),
    "hat_op": noise(0.7, 0.25, 0.6, hp=True),
    "crash": noise(0.6, 10.0, 0.5, hp=True),     # sustained noise, looped
    "clave": np.sin(2 * np.pi * 2500 * np.arange(int(0.1 * SR)) / SR) * env(int(0.1 * SR), 0.015),
}
order = list(samples)

# ---- sdta
smpl16 = bytearray()
sm24 = bytearray()
headers = []
pos = 0
for name in order:
    x = np.clip(samples[name], -1, 1 - 1 / 8388608)
    v24 = np.round(x * 8388607).astype(np.int64)
    hi16 = (v24 >> 8).astype("<i2")
    lo8 = (v24 & 0xFF).astype(np.uint8)
    smpl16 += hi16.tobytes() + b"\0\0" * 46
    sm24 += lo8.tobytes() + b"\0" * 46
    start, end = pos, pos + len(x)
    loop = (start + int(0.2 * SR), end - 100) if name == "crash" else (start, end)
    stype, link = 1, 0
    if name == "snare_L":
        stype, link = 4, order.index("snare_R")
    if name == "snare_R":
        stype, link = 2, order.index("snare_L")
    headers.append((name, start, end, loop[0], loop[1], SR, 60, 0, link, stype))
    pos = end + 46
if len(sm24) % 2:
    sm24 += b"\0"

# ---- instruments: list of zones, each zone = list of (oper, amount); amount may be (lo, hi)
KEY, VEL, PAN, RELEASE, ATTEN, MODES, EXCL, ROOT, SAMPLE, INSTR = 43, 44, 17, 38, 48, 54, 57, 58, 53, 41
S = order.index
instruments = [
    ("Kick", [[(KEY, (35, 36)), (VEL, (0, 63)), (ROOT, 36), (SAMPLE, S("kick_soft"))],
              [(KEY, (35, 36)), (VEL, (64, 127)), (ROOT, 36), (SAMPLE, S("kick_hard"))]]),
    ("Snare", [[(KEY, (38, 38)), (PAN, -500), (ROOT, 38), (SAMPLE, S("snare_L"))],
               [(KEY, (38, 38)), (PAN, 500), (ROOT, 38), (SAMPLE, S("snare_R"))]]),
    ("Hats", [[(KEY, (42, 42)), (EXCL, 1), (ROOT, 42), (SAMPLE, S("hat_cl"))],
              [(KEY, (46, 46)), (EXCL, 1), (ROOT, 46), (SAMPLE, S("hat_op"))]]),
    ("Crash", [[(RELEASE, 1200), (MODES, 1)],                         # global zone
               [(KEY, (49, 49)), (ROOT, 49), (SAMPLE, S("crash"))]]),
    ("Clave", [[(KEY, (75, 75)), (ROOT, 75), (SAMPLE, S("clave"))]]),
]
presets = [
    ("NS TEST MELODIC", 5, 0, [[(KEY, (0, 127)), (INSTR, 0)]]),
    ("NS TEST KIT", 0, 128, [[(ATTEN, 20)],                              # global zone
                             [(INSTR, 0)], [(INSTR, 1)], [(INSTR, 2)], [(INSTR, 3)], [(INSTR, 4)]]),
]


def gen_bytes(oper, amount):
    if isinstance(amount, tuple):
        return struct.pack("<HBB", oper, amount[0], amount[1])
    return struct.pack("<Hh", oper, amount)


def name20(s):
    return s.encode("ascii")[:19].ljust(20, b"\0")


inst_b, ibag_b, igen_b = bytearray(), bytearray(), bytearray()
bag_i = gen_i = 0
for name, zones in instruments:
    inst_b += name20(name) + struct.pack("<H", bag_i)
    for z in zones:
        ibag_b += struct.pack("<HH", gen_i, 0)
        bag_i += 1
        for oper, amount in z:
            igen_b += gen_bytes(oper, amount)
            gen_i += 1
inst_b += name20("EOI") + struct.pack("<H", bag_i)
ibag_b += struct.pack("<HH", gen_i, 0)
igen_b += struct.pack("<HH", 0, 0)

phdr_b, pbag_b, pgen_b = bytearray(), bytearray(), bytearray()
bag_p = gen_p = 0
for name, prog, bank, zones in presets:
    phdr_b += name20(name) + struct.pack("<HHHIII", prog, bank, bag_p, 0, 0, 0)
    for z in zones:
        pbag_b += struct.pack("<HH", gen_p, 0)
        bag_p += 1
        for oper, amount in z:
            pgen_b += gen_bytes(oper, amount)
            gen_p += 1
phdr_b += name20("EOP") + struct.pack("<HHHIII", 0, 0, bag_p, 0, 0, 0)
pbag_b += struct.pack("<HH", gen_p, 0)
pgen_b += struct.pack("<HH", 0, 0)

shdr_b = bytearray()
for (name, start, end, ls, le, rate, pitch, corr, link, stype) in headers:
    shdr_b += name20(name) + struct.pack("<IIIIIBbHH", start, end, ls, le, rate, pitch, corr, link, stype)
shdr_b += name20("EOS") + struct.pack("<IIIIIBbHH", 0, 0, 0, 0, 0, 0, 0, 0, 0)


def chunk(cid, data):
    data = bytes(data)
    return cid + struct.pack("<I", len(data)) + data + (b"\0" if len(data) % 2 else b"")


def lst(kind, body):
    return chunk(b"LIST", kind + body)


info = lst(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 4)) + chunk(b"isng", b"EMU8000\0") + chunk(b"INAM", b"NS TEST\0"))
sdta = lst(b"sdta", chunk(b"smpl", smpl16) + chunk(b"sm24", sm24))
pdta = lst(b"pdta", chunk(b"phdr", phdr_b) + chunk(b"pbag", pbag_b) + chunk(b"pmod", b"\0" * 10) + chunk(b"pgen", pgen_b)
           + chunk(b"inst", inst_b) + chunk(b"ibag", ibag_b) + chunk(b"imod", b"\0" * 10) + chunk(b"igen", igen_b)
           + chunk(b"shdr", shdr_b))
body = b"sfbk" + info + sdta + pdta
open(sys.argv[1] if len(sys.argv) > 1 else "ns_test.sf2", "wb").write(b"RIFF" + struct.pack("<I", len(body)) + body)
