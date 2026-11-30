#!/usr/bin/env python3
"""
Nightshift 84 Drummer - groove library generator.

    python3 NightshiftDrummer/tools/generate_grooves.py

Writes General-MIDI drum files (channel 10, 480 PPQ) to Content/grooves/,
an index.json, and grooves.zip (what the plugin embeds).

How the library is made: every style below has hand-written core patterns
(verses, choruses, optional intro/bridge). The generator expands each style
into a song kit - intros, verses, variations, pre-choruses, choruses, bridges,
fills and endings - using rule-based variations (kick pushes, ghost notes,
hat->ride, open hats, crashes, tom grooves, half-time) and a fill vocabulary.
Everything is humanised (per-limb timing lag, jitter, velocity variation)
with fixed seeds, so the output is reproducible.

These are programmed grooves, not recordings of a drummer.
"""
import json
import random
import struct
import zipfile
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "Content"
GDIR = OUT / "grooves"
PPQ = 480

# General MIDI drum map (+31 sticks)
NOTE = dict(K=36, S=38, R=40, X=37, L=39, HC=42, HP=44, HO=46, T1=48, T2=45, T3=41,
            C=49, D=57, Y=51, YB=53, N=52, P=55, W=56, M=54, STK=31)
VEL = {"X": 120, "x": 100, "m": 80, "g": 40, "o": 98, "O": 118, "b": 96, "B": 118,
       "p": 76, "f": 108, "r": 104, "d": 96}
HIT_LANES = ["K", "S", "R", "X", "L", "H", "Y", "T1", "T2", "T3", "C", "D", "N", "P", "W", "M"]


def P(**lanes):
    return {k: v.replace(" ", "").replace("|", "") for k, v in lanes.items()}


# --------------------------------------------------------------------------- styles
# Strings are one bar on the style grid ('-' rest). Grid = 16ths unless spb says otherwise.
# Lanes: K kick, S snare, X sidestick, R rimshot, L clap, H hat (x/m/g closed, o/O open, p pedal),
# Y ride (x ride, b bell), T1/T2/T3 toms (rack, mid, floor), C crash1, D crash2, N china,
# P splash, W cowbell, M tambourine.

STYLES = [
    dict(id="grunge", name="GRUNGE", bpm=92, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=11, K=3, H=-2, Y=-2), jit=5.5, vj=7), fills=("down", "flam"),
         verse=[P(H="m-m-m-m-m-m-m-m-", K="x-----x-x-------", S="----x-------x---"),
                P(H="m-m-m-m-m-m-m-o-", K="x------xx-x-----", S="----x--g----x---"),
                P(Y="m-m-m-m-m-m-m-m-", K="x-----x---x-----", X="----x-------x---")],
         chorus=[P(H="o-o-o-o-o-o-o-o-", K="X-x----xX-x-----", S="----X-------X---"),
                 P(Y="X-x-X-x-X-x-X-x-", K="X-----xxX-x-----", S="----X-------X---"),
                 P(H="O-o-O-o-O-o-O-o-", K="x---x---x---x---", S="----X--x----X---")],
         intro=[P(T3="x-x-x-x-x-x-x-x-", K="x-------x-------")],
         bridge=[P(H="m-m-m-m-m-m-m-m-", K="x-----x---x-----", S="--------X-------")]),

    dict(id="altrock", name="ALT ROCK", bpm=118, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=5, K=1, H=-3), jit=4.5, vj=6), fills=("down", "linear"),
         verse=[P(H="x-m-x-m-x-m-x-m-", K="x-----x-x-------", S="----x-------x---"),
                P(H="x-m-x-m-x-m-x-m-", K="x-x-----x-x---x-", S="----x-------x-g-"),
                P(H="xgxgxgxgxgxgxgxg", K="x------xx-------", S="----x-------x---")],
         chorus=[P(Y="x-x-x-x-x-x-x-x-", K="x-x---x-x-x-----", S="----X-------X---"),
                 P(H="x-o-x-o-x-o-x-o-", K="x-------x-x-----", S="----X-------X---"),
                 P(D="x-x-x-x-x-x-x-x-", K="x-x---x-x-x---x-", S="----X-------X---")]),

    dict(id="indie", name="INDIE ROCK", bpm=126, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=3, K=0, H=-2), jit=4, vj=6), fills=("snare", "unison"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x---x---x---x---", S="----x-------x---"),
                P(H="--o---o---o---o-", K="x---x---x---x---", S="----x-------x---"),
                P(H="xgxgxgxgxgxgxgxg", K="x--x--x-x-------", S="----x-------x---")],
         chorus=[P(H="--O---O---O---O-", K="x---x---x---x---", S="----X-------X---", M="x-x-x-x-x-x-x-x-"),
                 P(Y="b-x-b-x-b-x-b-x-", K="x---x---x---x---", S="----X-------X---"),
                 P(T3="x-x-x-x-x-x-x-x-", K="x---x---x---x---", S="----X-------X---")]),

    dict(id="postpunk", name="POST-PUNK", bpm=148, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=2, K=0, H=-3), jit=4, vj=6), fills=("tribal", "down"),
         verse=[P(H="xgxgxgxgxgxgxgxg", K="x-------x-x-----", S="----x-------x---"),
                P(T3="x-x---x-x-x---x-", T1="-------x-------x", K="x-------x-------", S="----X-------X---"),
                P(H="x-x-x-x-x-x-x-x-", K="x-x-x-x-x-x-x-x-", S="----x-------x---")],
         chorus=[P(Y="x-x-x-x-x-x-x-x-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(S="m---X---m---X---", K="x---x---x---x---", H="--o---o---o---o-"),
                 P(T3="x-x-x-x-x-x-x-x-", T2="x-------x-------", K="x---x---x---x---", S="----X-------X---")]),

    dict(id="punk", name="PUNK", bpm=182, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=-3, K=0, H=-1), jit=3.5, vj=6), fills=("unison", "snare"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x-------x-x-----", S="----x-------x---"),
                P(H="x-x-x-x-x-x-x-x-", K="x---x---x---x---", S="--x---x---x---x-"),
                P(H="x---x---x---x---", K="x-x---x-x-x---x-", S="----x-------x---")],
         chorus=[P(Y="X-x-X-x-X-x-X-x-", K="x-x-----x-x-----", S="----X-------X---"),
                 P(D="x---x---x---x---", K="x---x---x---x---", S="--X---X---X---X-"),
                 P(D="x-x-x-x-x-x-x-x-", K="x-x---x-x-x---x-", S="----X-------X---")]),

    dict(id="garage", name="GARAGE", bpm=138, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=6, K=2, H=0, M=4), jit=7, vj=9), fills=("down", "snare"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x-----x-x-----x-", S="----x-------x---", M="----x-------x---"),
                P(H="x-x-x-x-x-x-x-o-", K="x--x--x-x-------", S="----x--g----x---"),
                P(Y="x-x-x-x-x-x-x-x-", K="x-------x-x-----", X="----x-------x---")],
         chorus=[P(D="x-x-x-x-x-x-x-x-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(H="o-o-o-o-o-o-o-o-", K="x-----x-x-------", S="----X-------X---", M="x-x-x-x-x-x-x-x-"),
                 P(T3="x-x-x-x-x-x-x-x-", K="x-------x-------", S="----X-------X---")]),

    dict(id="surf", name="SURF", bpm=160, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=2, K=0, T3=-2), jit=4, vj=7), fills=("tribal", "snare"),
         verse=[P(T3="XgxgXgxgXgxgXgxg", K="x-------x-------", S="----X-------X---"),
                P(Y="x-x-x-x-x-x-x-x-", K="x--x--x-x--x--x-", S="----x-------x---"),
                P(H="x-x-x-x-x-x-x-x-", K="x-x---x-x-x---x-", S="----x-------x---", M="x-x-x-x-x-x-x-x-")],
         chorus=[P(Y="X-x-X-x-X-x-X-x-", K="x-------x-x-----", S="----X-------X---"),
                 P(T3="X-xxX-xxX-xxX-xx", K="x-------x-------", S="----X-------X---"),
                 P(H="o-o-o-o-o-o-o-o-", K="x-x---x-x-x---x-", S="----X-------X---", M="----x-------x---")]),

    dict(id="dreampop", name="DREAM POP", bpm=84, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=8, K=3, X=6, Y=-1), jit=5, vj=6), fills=("triplet", "down"),
         verse=[P(Y="m-m-m-m-m-m-m-m-", K="x------x--x-----", X="--------x-------"),
                P(H="m-m-m-m-m-m-m-m-", K="x-----x---x-----", S="--------x-------"),
                P(H="gmgmgmgmgmgmgmgm", K="x-------x-------", X="----x-------x---")],
         chorus=[P(D="x---x---x---x---", K="x------x--x-----", S="--------X-------"),
                 P(D="x-m-x-m-x-m-x-m-", K="x-x-----x-x-----", S="----X-------X---"),
                 P(T3="x-x-x-x-x-x-x-x-", K="x-------x-------", S="--------X-------", D="x-------x-------")]),

    dict(id="shoegaze", name="SHOEGAZE", bpm=104, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=7, K=2, D=-2), jit=5.5, vj=6), fills=("down", "unison"),
         verse=[P(H="x-m-x-m-x-m-x-m-", K="x-------x-x-----", S="----x-------x---"),
                P(Y="x-x-x-x-x-x-x-x-", K="x-x-----x-x-----", S="----x-------x---"),
                P(Y="x---x---x---x---", K="x-------x-------", S="--------x-------")],
         chorus=[P(D="X-x-X-x-X-x-X-x-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(D="X---X---X---X---", H="--o---o---o---o-", K="x-----x-x-------", S="----X-------X---"),
                 P(T3="xgxgxgxgxgxgxgxg", D="X-------X-------", K="x-------x-------", S="----X-------X---")]),

    dict(id="psych", name="PSYCH ROCK", bpm=112, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=6, K=2, Y=-3), jit=6, vj=8), fills=("triplet", "linear"),
         verse=[P(Y="b-x-b-x-b-x-b-x-", K="x--x--x---x-----", S="----x-------x---"),
                P(T3="x--x--x-x--x--x-", K="x-------x-------", S="----x-------x---"),
                P(H="xgxgxgxgxgxgxgog", K="x--x--x---x-----", S="----x--g-g--x---")],
         chorus=[P(Y="X-x-X-x-X-x-X-x-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(H="o-o-o-o-o-o-o-o-", K="x---x---x---x---", S="----X-------X---"),
                 P(W="x-m-x-m-x-m-x-m-", K="x--x--x---x-----", S="----X-------X---", T3="------x-------x-")]),

    dict(id="stoner", name="STONER / DOOM", bpm=72, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=14, K=4, D=2), jit=6, vj=6), fills=("flam", "triplet"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x-----x-x-------", S="----X-------X---"),
                P(Y="x-x-x-x-x-x-x-x-", K="x--x----x-------", S="--------X-------"),
                P(D="X---X---X---X---", K="x-------x-x-----", S="----X-------X---")],
         chorus=[P(D="X-x-X-x-X-x-X-x-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(N="----X-------X---", H="o-o-o-o-o-o-o-o-", K="x-----x-x-------", S="----X-------X---"),
                 P(K="X-------X-------", S="--------X-------", D="X-------X-------")]),

    dict(id="motorik", name="MOTORIK", bpm=136, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=1, K=0, H=-1), jit=2.5, vj=4), fills=("snare", "down"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x-x-----x-x-----", S="----x-------x---"),
                P(H="xgxgxgxgxgxgxgxg", K="x-x-----x-x-----", S="----x-------x---"),
                P(H="x-o-x-o-x-o-x-o-", K="x-x-----x-x-----", S="----x-------x---", M="x-x-x-x-x-x-x-x-")],
         chorus=[P(Y="x-x-x-x-x-x-x-x-", K="x-x-----x-x-----", S="----X-------X---"),
                 P(H="o-o-o-o-o-o-o-o-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(T3="x-x-x-x-x-x-x-x-", K="x-x-----x-x-----", S="----X-------X---")]),

    dict(id="dancepunk", name="DANCE PUNK", bpm=124, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=2, K=0, H=-3, W=-2), jit=3, vj=5), fills=("snare", "unison"),
         verse=[P(H="x-o-x-o-x-o-x-o-", K="x---x---x---x---", S="----x-------x---"),
                P(W="x-x-x-x-x-x-x-x-", H="--o---o---o---o-", K="x---x---x---x---", S="----x-------x---"),
                P(H="xgxgxgxgxgxgxgxg", K="x---x---x---x---", S="----x-------x---", L="----x-------x---")],
         chorus=[P(H="--O---O---O---O-", K="x---x---x---x---", S="----X--g----X---", M="xgxgxgxgxgxgxgxg"),
                 P(Y="b-b-b-b-b-b-b-b-", K="x---x---x---x---", S="----X-------X---", L="----x-------x---"),
                 P(H="x-O-x-O-x-O-x-O-", K="x---x---x---x---", S="----X-------X---", T3="--x---x---x---x-")]),

    dict(id="funkrock", name="FUNK ROCK", bpm=100, sig=(4, 4), spb=4, swing=0.55,
         feel=dict(lag=dict(S=4, K=1, H=-2), jit=4, vj=6), fills=("linear", "drag"),
         verse=[P(H="xgxgxgxgxgxgxgxg", K="x-x----x--x-----", S="----X--g-g--X--g"),
                P(H="x-x-x-x-x-x-x-o-", K="x--x--x---xx----", S="----X-g--g--X-g-"),
                P(H="xgxgxgxgxgxgxgxg", K="x-----x-x-x----x", S="-g--X--g-g--X---")],
         chorus=[P(H="x-o-x-o-x-o-x-o-", K="x-x---x-x-x---x-", S="----X--g----X---"),
                 P(Y="b-x-b-x-b-x-b-x-", K="x--x--x-x--x----", S="----X--g-g--X---"),
                 P(H="xgxgxgxgxgxgxgxg", K="x-x----x--x--x--", S="----X-------X-g-")]),

    dict(id="math78", name="MATH ROCK 7/8", bpm=140, sig=(7, 8), spb=4, accents=(0, 4, 8),
         feel=dict(lag=dict(S=1, K=0), jit=3, vj=6), fills=("linear", "down"),
         verse=[P(H="x-x-x-x-x-x-x-", K="x-------x-x---", S="----x-------x-"),
                P(H="x-x-x-x-x-x-x-", K="x-----x-------", S="------x---x---"),
                P(Y="x-x-x-x-x-x-x-", K="x--x----x--x--", S="----x-------x-")],
         chorus=[P(Y="X-x-X-x-X-x-x-", K="x-x-----x-x---", S="----X-------X-"),
                 P(H="o-o-o-o-o-o-o-", K="x-----x-x-----", S="----X-----X---"),
                 P(D="x---x---x---x-", K="x-x---x-x-----", S="----X-------X-")]),

    dict(id="math54", name="MATH ROCK 5/4", bpm=120, sig=(5, 4), spb=4,
         feel=dict(lag=dict(S=2, K=0), jit=3.5, vj=6), fills=("linear", "triplet"),
         verse=[P(H="x-x-x-x-x-x-x-x-x-x-", K="x-----x-x-------x---", S="----x-------x-----x-"),
                P(Y="x-x-x-x-x-x-x-x-x-x-", K="x-------x---x-------", S="----x-------x---x---"),
                P(H="xgxgxgxgxgxgxgxgxgxg", K="x--x--x---x--x------", S="----x-------x---x---")],
         chorus=[P(Y="X-x-X-x-X-x-X-x-X-x-", K="x-x---x-x-x---x-x---", S="----X-------X-----X-"),
                 P(D="X---X---X---X---X---", K="x-------x-x-----x---", S="----X-------X---X---"),
                 P(H="o-o-o-o-o-o-o-o-o-o-", K="x-----x-x-----x-x---", S="----X-------X-----X-")]),

    dict(id="ballad68", name="6/8 BALLAD", bpm=114, sig=(6, 8), spb=4, accents=(0, 6),
         feel=dict(lag=dict(S=9, K=3, X=6), jit=5, vj=6), fills=("down", "flam"),
         verse=[P(H="x-m-m-x-m-m-", K="x---------x-", S="------x-----"),
                P(Y="x-m-m-x-m-m-", K="x-------x---", S="------x-----"),
                P(H="xgmgmgxgmgmg", K="x---x-----x-", X="------x-----")],
         chorus=[P(D="X-m-m-X-m-m-", K="x---x-----x-", S="------X-----"),
                 P(Y="X-x-x-X-x-x-", K="x-------x-x-", S="------X-----"),
                 P(T3="x-x-x-x-x-x-", K="x-----x-----", S="------X-----", D="X-----------")]),

    dict(id="shuffle", name="SHUFFLE ROCK", bpm=128, sig=(4, 4), spb=3,
         feel=dict(lag=dict(S=6, K=2, H=-1), jit=5, vj=7), fills=("triplet", "down"),
         verse=[P(H="x-xx-xx-xx-x", K="x-----x-----", S="---x-----x--"),
                P(H="x-xx-xx-xx-x", K="x----xx-----", S="---x-----x--"),
                P(Y="x-xx-xx-xx-x", K="x-----x-----", X="---x-----x--")],
         chorus=[P(D="X-xX-xX-xX-x", K="x----xx----x", S="---X-----X--"),
                 P(H="o-xo-xo-xo-x", K="x-----x-----", S="---X-----X-g"),
                 P(Y="b-xb-xb-xb-x", K="x-x---x-x---", S="---X-----X--")]),

    dict(id="hardcore", name="HARDCORE", bpm=176, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=-2, K=0), jit=3, vj=5), fills=("unison", "snare"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x-x---x-x-x---x-", S="----x-------x---"),
                P(D="x---x---x---x---", K="x---x---x---x---", S="--x---x---x---x-"),
                P(Y="x-x-x-x-x-x-x-x-", K="x-x-x-x-x-x-x-x-", S="-x-x-x-x-x-x-x-x")],
         chorus=[P(D="X-x-X-x-X-x-X-x-", K="x-x---x-x-x---x-", S="----X-------X---"),
                 P(N="x---x---x---x---", K="x--x--x---x--x--", S="--------X-------"),
                 P(D="x-x-x-x-x-x-x-x-", K="x---x---x---x---", S="--X---X---X---X-")]),

    dict(id="slowcore", name="SLOWCORE", bpm=70, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=12, K=4, X=10, Y=-2), jit=6, vj=5), fills=("flam", "triplet"),
         verse=[P(Y="m-m-m-m-m-m-m-m-", K="x---------x-----", X="----x-------x---"),
                P(H="m-g-m-g-m-g-m-g-", K="x-------x-x-----", S="----m-------m---"),
                P(H="gmgmgmgmgmgmgmgm", K="x-------x-------", X="----x-------x---")],
         chorus=[P(Y="X-x-X-x-X-x-X-x-", K="x-------x-x-----", S="----x-------x---"),
                 P(D="x---x---x---x---", K="x-------x-------", S="--------X-------"),
                 P(H="o-m-o-m-o-m-o-m-", K="x-----x-x-------", S="----X-------X---")]),

    dict(id="noiserock", name="NOISE ROCK", bpm=116, sig=(4, 4), spb=4,
         feel=dict(lag=dict(S=4, K=1), jit=7, vj=9), fills=("stop", "linear"),
         verse=[P(H="x-x-x-x-x-x-x-x-", K="x--x--x--x--x---", S="----x-----x---x-"),
                P(T3="x--x--x---x-x---", T1="-------x-------x", K="x-------x-------", S="------x-------x-"),
                P(H="x-x-x-x-x-x-x-x-", K="x-x--x--x-x--x--", S="---x---x---x---x")],
         chorus=[P(D="x-x-x-x-x-x-x-x-", K="x--x--x--x--x--x", S="----X-------X---"),
                 P(N="x-x-x-x-x-x-x-x-", K="x-x-x-x-x-x-x-x-", S="----X-------X---"),
                 P(H="x---x---x---x---", K="x--x--x--x--x--x", S="----X-------X---")]),
]

# --------------------------------------------------------------------------- helpers


class Style:
    def __init__(self, d):
        self.__dict__.update(d)
        num, den = self.sig
        self.bar_qn = num * 4.0 / den
        self.steps = int(round(self.bar_qn * self.spb))
        self.step_qn = 1.0 / self.spb
        self.accent_steps = set(getattr(self, "accents", range(0, self.steps, self.spb)))
        self.swing = d.get("swing", 0.0)


def copy_pat(p):
    return {k: v for k, v in p.items()}


def lane_len_ok(st, p):
    for k, v in p.items():
        if len(v) != st.steps:
            raise ValueError(f"{st.id}: lane {k} has {len(v)} steps, expected {st.steps}: {v}")


def setc(s, i, c):
    return s[:i] + c + s[i + 1:]


def empty(st):
    return "-" * st.steps


def pat_to_events(st, p, bar_offset_qn):
    """Grid pattern -> list of (t_qn, lane, note, vel, step)."""
    ev = []
    for lane, s in p.items():
        for i, c in enumerate(s):
            if c == "-":
                continue
            t = bar_offset_qn + i * st.step_qn
            if st.swing and st.spb == 4 and i % 2 == 1:
                t += (st.swing - 0.5) * 0.5
            vel = VEL.get(c, 100)
            if lane == "H":
                note = NOTE["HO"] if c in "oO" else NOTE["HP"] if c == "p" else NOTE["HC"]
            elif lane == "Y":
                note = NOTE["YB"] if c in "bB" else NOTE["Y"]
            else:
                note = NOTE[lane]
            if c == "f":                       # flam: grace note just ahead
                ev.append((t - 0.06, lane, note, 52, i))
            elif c == "r":                     # drag: two grace 32nds
                ev.append((t - st.step_qn, lane, note, 44, i))
                ev.append((t - st.step_qn / 2, lane, note, 50, i))
            elif c == "d":                     # double
                ev.append((t + st.step_qn / 2, lane, note, vel - 12, i))
            ev.append((t, lane, note, vel, i))
    return ev

# --------------------------------------------------------------------------- variations


def var_kick(st, p, rng):
    p = copy_pat(p)
    k, s = p.get("K", empty(st)), p.get("S", empty(st))
    if st.spb == 4:
        cands = [i for i in range(st.steps) if i % 2 == 1 or i % 4 == 2]
    else:
        cands = [i for i in range(st.steps) if i % st.spb != 0]
    cands = [i for i in cands if k[i] == "-" and s[i] == "-" and i not in (0,)]
    rng.shuffle(cands)
    for i in cands[: rng.choice([1, 1, 2])]:
        k = setc(k, i, "x")
    p["K"] = k
    return p


def var_ghosts(st, p, rng, n=2):
    if "S" not in p or st.spb != 4:
        return p
    p = copy_pat(p)
    s = p["S"]
    hits = [i for i, c in enumerate(s) if c in "xX"]
    cands = [i for i in range(st.steps) if i % 2 == 1 and s[i] == "-"
             and all(abs(i - h) > 1 for h in hits)]
    rng.shuffle(cands)
    for i in cands[:n]:
        s = setc(s, i, "g")
    p["S"] = s
    return p


def var_open_end(st, p):
    p = copy_pat(p)
    if "H" in p:
        h = p["H"]
        i = st.steps - (2 if st.spb == 4 else 1)
        if h[i] != "-":
            p["H"] = setc(h, i, "o")
    return p


def to_ride(st, p):
    p = copy_pat(p)
    if "H" in p:
        h = p.pop("H")
        y = "".join({"o": "X", "O": "X", "p": "-"}.get(c, c) for c in h)
        p["Y"] = y
        # pedal hat on the backbeats, like a real player riding
        pedal = empty(st)
        for i in sorted(st.accent_steps)[1::2]:
            pedal = setc(pedal, i, "p")
        p["H"] = pedal
    return p


def crash_one(st, p, lane="C"):
    p = copy_pat(p)
    c = p.get(lane, empty(st))
    p[lane] = setc(c, 0, "X")
    for l in ("H", "Y", "D"):
        if l in p and l != lane and p[l][0] != "-":
            p[l] = setc(p[l], 0, "-")
    if p.get("K", empty(st))[0] == "-":
        p["K"] = setc(p.get("K", empty(st)), 0, "x")
    return p


def tom_groove(st, p):
    p = copy_pat(p)
    src = p.pop("H", None) or p.pop("Y", None) or ("x-" * st.steps)[: st.steps]
    p["T3"] = "".join("x" if c in "xXoOb" else ("m" if c == "m" else "-") for c in src)
    return p


def half_time(st, p):
    p = copy_pat(p)
    mid = st.steps // 2
    s = empty(st)
    s = setc(s, mid, "X")
    p["S"] = s
    p.pop("X", None)
    k = p.get("K", empty(st))
    k = setc(k, mid, "-")
    p["K"] = k
    return p


def sidestick(st, p):
    p = copy_pat(p)
    if "S" in p:
        s = p.pop("S")
        p["X"] = "".join("x" if c in "xXm" else "-" for c in s)
    return p

# --------------------------------------------------------------------------- fills


def fill_events(st, kind, beats, rng):
    """Returns events (t_rel_qn, lane, vel) for a fill `beats` quarter notes long."""
    fast = st.bpm >= 165
    sub = 3 if (kind == "triplet" or st.spb == 3) else (2 if fast and beats >= 2 else 4)
    n = int(round(beats * sub))
    ramp = lambda i: int(80 + (120 - 80) * i / max(1, n - 1))
    ev = []
    if kind == "snare":
        for i in range(n):
            ev.append((i / sub, "S", ramp(i)))
    elif kind in ("down", "triplet"):
        voices = ["S", "T1", "T2", "T3"] if beats >= 2 else ["S", "T1", "T3"]
        if kind == "triplet":
            voices = ["S", "T1", "T3"] if beats <= 1 else ["S", "T1", "T2", "T3"]
        for i in range(n):
            v = voices[min(len(voices) - 1, i * len(voices) // n)]
            ev.append((i / sub, v, ramp(i)))
            if i % sub == 0 and i > 0:
                ev.append((i / sub, "K", 92))
    elif kind == "tribal":
        cyc = ["T3", "T3", "T1", "T3", "T3", "T2", "T3", "S"]
        for i in range(n):
            ev.append((i / sub, cyc[i % len(cyc)], ramp(i)))
            if i % sub == 0:
                ev.append((i / sub, "K", 96))
    elif kind == "linear":
        cyc = ["S", "T1", "K", "T2", "T3", "K"]
        for i in range(n):
            ev.append((i / sub, cyc[i % len(cyc)], ramp(i)))
    elif kind == "flam":
        sub2 = 2
        voices = ["S", "T1", "T2", "T3"]
        m = int(beats * sub2)
        for i in range(m):
            v = voices[min(len(voices) - 1, i * len(voices) // m)]
            t = i / sub2
            ev.append((t - 0.06, v, 54))
            ev.append((t, v, int(92 + 26 * i / max(1, m - 1))))
            ev.append((t, "K", 90))
    elif kind == "unison":
        sub2 = 2
        m = int(beats * sub2)
        for i in range(m):
            ev.append((i / sub2, "S", int(88 + 32 * i / max(1, m - 1))))
            ev.append((i / sub2, "K", 100))
            if i % 2 == 0:
                ev.append((i / sub2, "D", 96))
    elif kind == "drag":
        for i in range(n):
            if i % 4 == 0:
                ev.append((i / sub - 0.125, "S", 46))
                ev.append((i / sub - 0.0625, "S", 52))
            ev.append((i / sub, "S" if i % 4 in (0, 3) else ("T1" if i % 4 == 1 else "T3"), ramp(i)))
    elif kind == "build8":
        m = int(round(beats * 2))
        for i in range(m):
            ev.append((i / 2, "S", int(70 + 48 * i / max(1, m - 1))))
            if i % 2 == 0:
                ev.append((i / 2, "K", 96))
    elif kind == "stop":
        ev.append((0, "K", 118))
        ev.append((0, "C", 120))
        ev.append((beats - 0.5, "S", 100))
        ev.append((beats - 0.25, "S", 116))
    return [(t, lane, v) for (t, lane, v) in ev if t >= -0.2]


def apply_fill(st, events, bar_index, kind, beats, rng):
    """Replace the last `beats` quarter notes of bar `bar_index` with a fill."""
    beats = min(beats, st.bar_qn)
    bar_start = bar_index * st.bar_qn
    f0 = bar_start + st.bar_qn - beats
    f1 = bar_start + st.bar_qn
    keep = [e for e in events if not (f0 - 1e-6 <= e[0] < f1 - 1e-6)]
    # tidy the pre-fill groove: drop hats/ride right before a fill start (hand moves)
    for (t, lane, vel) in fill_events(st, kind, beats, rng):
        note = NOTE["HC"] if lane == "H" else NOTE[lane]
        keep.append((f0 + t, lane, note, vel, -1))
    return keep

# --------------------------------------------------------------------------- humanise + midi


def humanise(st, events, rng):
    out = []
    lag = st.feel.get("lag", {})
    jit, vj = st.feel.get("jit", 4), st.feel.get("vj", 6)
    ms_to_qn = st.bpm / 60000.0
    for (t, lane, note, vel, step) in events:
        ms = lag.get(lane, 0.0) + rng.gauss(0, jit)
        tq = t + ms * ms_to_qn
        v = vel + rng.gauss(0, vj)
        if step >= 0 and lane in ("H", "Y", "M", "W", "T3") and vel > 50:
            if step in st.accent_steps:
                v += 6
            elif st.spb == 4 and step % 2 == 1:
                v -= 8
        out.append((max(0.0, tq), note, int(max(8, min(127, round(v))))))
    return out


def vlq(n):
    b = [n & 0x7F]
    n >>= 7
    while n:
        b.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(b))


def write_midi(path, st, events, bars, name):
    total = int(round(bars * st.bar_qn * PPQ))
    msgs = []
    for (tq, note, vel) in events:
        t = min(int(round(tq * PPQ)), total - 2)
        off = min(t + PPQ // 8, total - 1)
        msgs.append((t, 1, bytes([0x99, note, vel])))
        msgs.append((off, 0, bytes([0x89, note, 0])))
    msgs.sort(key=lambda m: (m[0], m[1]))
    num, den = st.sig
    trk = bytearray()
    trk += b"\x00\xFF\x03" + vlq(len(name)) + name.encode("ascii")
    us = int(round(60_000_000 / st.bpm))
    trk += b"\x00\xFF\x51\x03" + us.to_bytes(3, "big")
    trk += b"\x00\xFF\x58\x04" + bytes([num, {2: 1, 4: 2, 8: 3, 16: 4}[den], 24, 8])
    last = 0
    for (t, _, data) in msgs:
        trk += vlq(t - last) + data
        last = t
    trk += vlq(total - last) + b"\xFF\x2F\x00"
    hdr = b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(hdr + b"MTrk" + struct.pack(">I", len(trk)) + bytes(trk))

# --------------------------------------------------------------------------- song-kit builder


def bars_to_events(st, bars):
    ev = []
    for i, p in enumerate(bars):
        ev += pat_to_events(st, p, i * st.bar_qn)
    return ev


def build_style(st):
    for p in st.verse + st.chorus + getattr(st, "intro", []) + getattr(st, "bridge", []):
        lane_len_ok(st, p)
    seed = sum(ord(c) for c in st.id) * 7919
    rng = random.Random(seed)
    items = []   # (section, name, events, bars)
    L = "ABCDEFGH"
    f1, f2 = st.fills
    v0, c0 = st.verse[0], st.chorus[0]

    def add(section, name, bars, fill=None, fill_bar=None):
        ev = bars_to_events(st, bars)
        if fill:
            kind, beats = fill
            ev = apply_fill(st, ev, len(bars) - 1 if fill_bar is None else fill_bar, kind, beats, rng)
        items.append((section, name, ev, len(bars)))

    # INTRO
    for i, p in enumerate(getattr(st, "intro", [])):
        add("INTRO", f"INTRO {L[i]}", [p, p])
    sticks = P(STK="".join("x" if i in st.accent_steps else "-" for i in range(st.steps)))
    ev = pat_to_events(st, sticks, 0.0) + pat_to_events(st, crash_one(st, v0), st.bar_qn)
    items.append(("INTRO", "INTRO COUNT-IN", ev, 2))
    add("INTRO", "INTRO TOMS", [tom_groove(st, v0), tom_groove(st, v0)], fill=(f1, 1))
    hats_only = {k: v for k, v in v0.items() if k in ("H", "Y", "M", "W")}
    add("INTRO", "INTRO BUILD", [hats_only, v0], fill=("snare", 1))

    # VERSES
    for i, v in enumerate(st.verse):
        tag = f"VERSE {L[i]}"
        add("VERSE", tag, [v, var_open_end(st, v)])
        add("VERSE", f"{tag} VAR", [var_ghosts(st, var_kick(st, v, rng), rng), var_kick(st, v, rng)])
        add("VERSE", f"{tag} + FILL", [v, v, var_kick(st, v, rng), v], fill=(f1 if i % 2 == 0 else f2, 1 if i == 0 else 2))
    add("VERSE", "VERSE XSTICK", [sidestick(st, v0), sidestick(st, var_kick(st, v0, rng))])

    # PRE-CHORUS
    add("PRE", "PRE BUILD", [to_ride(st, v0), to_ride(st, v0)], fill=("build8", st.bar_qn))
    add("PRE", "PRE TOMS", [tom_groove(st, st.verse[-1]), tom_groove(st, st.verse[-1])], fill=(f2, 2))

    # CHORUSES
    for i, c in enumerate(st.chorus):
        tag = f"CHORUS {L[i]}"
        add("CHORUS", tag, [crash_one(st, c), c])
        add("CHORUS", f"{tag} VAR", [crash_one(st, var_kick(st, c, rng), "D"), var_ghosts(st, var_kick(st, c, rng), rng, 1)])
        add("CHORUS", f"{tag} + FILL", [crash_one(st, c), c, c, c], fill=(f2 if i % 2 == 0 else f1, 2))

    # BRIDGE
    bridges = list(getattr(st, "bridge", []))
    for i, b in enumerate(bridges):
        add("BRIDGE", f"BRIDGE {L[i]}", [b, b])
    add("BRIDGE", "BRIDGE HALF-TIME", [crash_one(st, half_time(st, c0)), half_time(st, c0)])
    add("BRIDGE", "BRIDGE TOMS", [tom_groove(st, st.chorus[-1]), tom_groove(st, st.chorus[-1])], fill=(f1, 2))

    # FILLS (one bar: groove then fill)
    extra = next(k for k in ("triplet", "down", "linear", "snare") if k not in (f1, f2))
    for kind, beats in (("snare", 1), (f1, 2), (f1, 4), (f2, 4), (extra, 4)):
        label = f"FILL {kind.upper()} {beats}B" if beats < st.bar_qn else f"FILL {kind.upper()} BAR"
        add("FILL", label, [v0], fill=(kind, beats))

    # ENDINGS
    hit = {"K": setc(empty(st), 0, "X"), "C": setc(empty(st), 0, "X"), "D": setc(empty(st), 0, "X")}
    add("ENDING", "END HIT", [c0, hit], fill=(f1, 2), fill_bar=0)
    add("ENDING", "END ROLL", [v0, hit], fill=("snare", st.bar_qn), fill_bar=0)
    return items


def slug(s):
    import re
    return re.sub(r"_+", "_", "".join(ch.lower() if ch.isalnum() else "_" for ch in s)).strip("_")


def main():
    if GDIR.exists():
        for f in GDIR.rglob("*.mid"):
            f.unlink()
    index = {"version": 1, "ppq": PPQ, "styles": [], "grooves": []}
    zf_path = OUT / "grooves.zip"
    with zipfile.ZipFile(zf_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for si, d in enumerate(STYLES):
            st = Style(d)
            items = build_style(st)
            folder = f"{si + 1:02d}_{slug(st.name)}"
            index["styles"].append({"id": st.id, "name": st.name, "bpm": st.bpm,
                                    "sig": list(st.sig), "count": len(items)})
            hr = random.Random(si * 104729 + 17)
            for gi, (section, name, ev, bars) in enumerate(items):
                ev = humanise(st, ev, hr)
                fname = f"{gi + 1:02d}_{slug(name)}.mid"
                rel = f"{folder}/{fname}"
                write_midi(GDIR / rel, st, ev, bars, f"{st.name} {name}")
                zf.write(GDIR / rel, rel)
                index["grooves"].append({"style": st.id, "section": section, "name": name,
                                         "file": rel, "bpm": st.bpm, "sig": list(st.sig),
                                         "bars": bars, "len_qn": bars * st.bar_qn})
        (GDIR / "index.json").write_text(json.dumps(index, indent=1))
        zf.write(GDIR / "index.json", "index.json")
    print(f"{len(index['styles'])} styles, {len(index['grooves'])} grooves -> {GDIR}")
    for s in index["styles"]:
        print(f"  {s['name']:16s} {s['bpm']:4d} bpm {s['sig'][0]}/{s['sig'][1]}  {s['count']} grooves")


if __name__ == "__main__":
    main()
