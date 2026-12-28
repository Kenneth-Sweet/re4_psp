#!/usr/bin/env python3
"""Outlines of the soft pictures (2026-12-26): DISC/fxtrim.bin for gx/effect_trim.inl.

usage: fxtrim.py [DISC]            (default build/disc_act)

Mist and smoke are large quads whose picture is mostly nothing. For every picture with 256 colours and see-through
texels in ge.pak: eight-sided outlines of its texels above each alpha of LEVELS. Reads the pack, changes nothing in it.
File: "FXTR", u32 rows; sorted rows u32 key, u16 w, h, u8 cut[len(LEVELS)][8]: lower and upper limit of u, v, u + v,
u - v + 1 in 1/254 (the sums 1/127); lower 255, upper 0 = no texel that bright."""
import functools
import glob
import multiprocessing
import os
import struct
import sys

import numpy as np

from gedup import read_index
from gemodel import T4_SALT

LEVELS = (0, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192)      # effect_trim.inl trim_alpha
SMALLEST = 32                                                 # effect_trim.inl trim_can
WORTH = 0.9                                                   # of the picture left at alpha 32: else no row


def picture(blob, w, h):
    """alpha per texel of an entry: 256 colours ABGR, then the texels in blocks of 16 x 8"""
    alpha = np.frombuffer(blob, np.uint8, 1024)[3::4]
    t = np.frombuffer(blob, np.uint8, w * h, 1024).reshape(h // 8, w // 16, 8, 16)
    return alpha[t.transpose(0, 2, 1, 3).reshape(h, w)]


def outline(a):
    """[len(LEVELS)][8] of a picture's alpha; one texel wider on each side for the filter"""
    h, w = a.shape
    x, y = np.arange(w)[None, :], np.arange(h)[:, None]
    u0, u1, v0, v1 = (x - 1) / w, (x + 2) / w, (y - 1) / h, (y + 2) / h
    low = [np.broadcast_to(k, a.shape) for k in (u0, v0, u0 + v0, u0 - v1 + 1)]
    high = [np.broadcast_to(k, a.shape) for k in (u1, v1, u1 + v1, u1 - v0 + 1)]
    out = []
    for level in LEVELS:
        seen = a > level
        if not seen.any():
            out.append([255, 0] * 4)
            continue
        row = []
        for i in range(4):
            top, scale = (1, 254) if i < 2 else (2, 127)
            row.append(int(max(low[i][seen].min(), 0) * scale))
            row.append(int(np.ceil(min(high[i][seen].max(), top) * scale)))
        out.append(row)
    return out


def area(cut):
    """what the outline leaves of the picture, 0 .. 1"""
    if cut[0] > cut[1]:
        return 0.0
    u, v = np.meshgrid(np.arange(64) / 63, np.arange(64) / 63)
    ins = [cut[2 * i] / s <= k for i, (k, s) in enumerate(((u, 254), (v, 254), (u + v, 127), (u - v + 1, 127)))]
    ins += [k <= cut[2 * i + 1] / s for i, (k, s) in enumerate(((u, 254), (v, 254), (u + v, 127), (u - v + 1, 127)))]
    return np.logical_and.reduce(ins).mean()


def one(pak, job):
    (key, w, h), at = job
    with open(pak, "rb") as f:
        f.seek(at)
        blob = f.read(1024 + w * h)
    if min(blob[3:1024:4]) > LEVELS[0]:
        return None                              # nothing to see through
    cut = outline(picture(blob, w, h))
    if area(cut[LEVELS.index(32)]) > WORTH:
        return None
    return struct.pack("<IHH", key, w, h) + bytes(sum(cut, []))


def self_check():
    a = np.zeros((32, 64), np.uint8)
    a[8:16, 16:32] = 100
    cut = outline(a)
    assert cut[0] == cut[9] == [int(15 / 64 * 254), int(np.ceil(33 / 64 * 254)), int(7 / 32 * 254), int(np.ceil(17 / 32 * 254)),
                               int((15 / 64 + 7 / 32) * 127), int(np.ceil((33 / 64 + 17 / 32) * 127)),
                               int((15 / 64 - 17 / 32 + 1) * 127), int(np.ceil((33 / 64 - 7 / 32 + 1) * 127))]
    assert cut[10] == [255, 0] * 4 and area(cut[10]) == 0 and 0.05 < area(cut[0]) < 0.15


def main():
    self_check()
    disc = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../build/disc_act")
    jobs = {}
    for name in sorted(glob.glob(os.path.join(disc, "**", "*.ge"), recursive=True)):
        for k1, k2, at, size in read_index(name)[1] or ():
            t = k2 ^ T4_SALT
            w, h = t & 0xFFF, t >> 12 & 0xFFF
            if t >> 24 == 14 and size == 1024 + w * h and min(w, h) >= SMALLEST and not w & (w - 1) and not h & (h - 1):
                jobs.setdefault((k1, w, h), at)
    with multiprocessing.Pool() as pool:
        rows = [r for r in pool.map(functools.partial(one, os.path.join(disc, "ge.pak")), sorted(jobs.items()), 16) if r]
    with open(os.path.join(disc, "fxtrim.bin.tmp"), "wb") as f:
        f.write(struct.pack("<4sI", b"FXTR", len(rows)) + b"".join(rows))
    os.replace(f.name, os.path.join(disc, "fxtrim.bin"))
    print("fxtrim: %d of %d pictures, %d KB" % (len(rows), len(jobs), (8 + sum(map(len, rows))) // 1024))


if __name__ == "__main__":
    main()
