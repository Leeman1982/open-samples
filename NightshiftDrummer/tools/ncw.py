"""
Decoder for Native Instruments' compressed wave format (.ncw), as used by the
Open Samples "Solo Marching Percussion" Kontakt library.

Layout (worked out from the files themselves; verified by block-to-block
continuity of delta-coded blocks and by the decoded audio's spectrum):

  header  (little endian)
    u32 signature   0x01A89ED6 / 0x01A89ED5
    u32 version
    u16 channels
    u16 bits        16 / 24 / 32
    u32 sample rate
    u32 frames
    u32 block-table offset
    u32 data offset
    u32 data size
  block table: (ceil(frames/512) + 1) u32 offsets, relative to data offset
  each block = one sub-block per channel:
    u32 0x3E9A0C16, i32 base, i16 bits, u16 flags, u32 0
    bits > 0 : 512 deltas of `bits` bits (LSB first); s[0] = base, s[i] = s[i-1] + d[i-1]
    bits < 0 : 512 raw values of -bits bits
    bits == 0: 512 copies of base
  32-bit files (flags & 2) hold IEEE float bit patterns.
"""
import struct

import numpy as np

BLOCK = 512


def _unpack(buf, nbits, count):
    a = np.frombuffer(buf, dtype=np.uint8)
    bits = np.unpackbits(a, bitorder="little")[: nbits * count].reshape(count, nbits)
    weights = (np.uint64(1) << np.arange(nbits, dtype=np.uint64))
    v = (bits.astype(np.uint64) * weights).sum(axis=1).astype(np.int64)
    return np.where(v >= (1 << (nbits - 1)), v - (1 << nbits), v)


def decode(path):
    """Returns (float32 array [frames, channels], sample_rate)."""
    d = open(path, "rb").read()
    sig, _ver, ch, bps, sr, frames, table, data_off, _size = struct.unpack("<IIHHIIIII", d[:32])
    if sig not in (0x01A89ED6, 0x01A89ED5, 0xD69EA801):
        raise ValueError(f"{path}: not an NCW file")
    nb = (frames + BLOCK - 1) // BLOCK
    offs = struct.unpack("<%dI" % (nb + 1), d[table:table + 4 * (nb + 1)])
    out = np.zeros((ch, nb * BLOCK), dtype=np.int64)
    is_float = False
    for b in range(nb):
        p = data_off + offs[b]
        for c in range(ch):
            s, base, bits, flags, _ = struct.unpack("<IihHI", d[p:p + 16])
            p += 16
            if s != 0x3E9A0C16:
                raise ValueError(f"{path}: bad block signature")
            is_float = is_float or bool(flags & 2)
            if bits > 0:
                n = BLOCK * bits // 8
                deltas = _unpack(d[p:p + n], bits, BLOCK)
                p += n
                v = np.empty(BLOCK, np.int64)
                v[0] = base
                v[1:] = base + np.cumsum(deltas[:-1])
            elif bits < 0:
                n = BLOCK * (-bits) // 8
                v = _unpack(d[p:p + n], -bits, BLOCK)
                p += n
            else:
                v = np.full(BLOCK, base, np.int64)
            out[c, b * BLOCK:(b + 1) * BLOCK] = v
    out = out[:, :frames]
    if bps == 32 and is_float:
        x = (out & 0xFFFFFFFF).astype(np.uint32).view(np.float32)
    elif bps == 32:
        x = out.astype(np.float64) / float(1 << 31)
    elif bps == 24:
        x = out.astype(np.float64) / float(1 << 23)
    else:
        x = out.astype(np.float64) / float(1 << 15)
    x = np.nan_to_num(np.asarray(x, dtype=np.float32), nan=0.0, posinf=0.0, neginf=0.0)
    return np.ascontiguousarray(x.T), sr
