#!/usr/bin/env python3
"""A movie as the PSP menu's icon video (ICON1.PMF, 144x80, no sound): parts of one of the converted movies.
Differs from the game's own movies (pmf.py), which the menu does not play (PSP, 2026-12-26): version 0012, a table of the key pictures, one
every 30 pictures, larger buffer. The video and SND0.at3 may have 500 KB together (link.py checks).

usage: xmbicon.py MOVIE.pmf OUT.pmf KBIT START-END [START-END ...]      seconds; port/assets/ICON1.pmf: demo1.pmf OUT 160 88.8-93.85 96.2-104.9
       xmbicon.py --eboot EBOOT.PBP demo1.pmf    an EBOOT without icon and video (the download holds no picture of the game) gets both,
                                                 made from the player's own disc"""
import os
import struct
import subprocess
import sys
import tempfile

import pmf

GROUP = 30
TABLE = 0x92                    # right after pmf.mux's header
X264 = "ref=1:bframes=0:weightp=0:cabac=1:8x8dct=0:slices=1:scenecut=0:keyint=30:min-keyint=30:aud=1:repeat-headers=1:nal-hrd=vbr" \
       ":pic-struct=1:threads=1:aq-mode=3:overscan=show:colorprim=smpte170m:transfer=smpte170m:colormatrix=smpte170m"


def menu_pmf(es):
    pmf.STD_BUFFER = 0x21EF
    pmf.SYSTEM_HEADER = bytes.fromhex("000001bb000c80c35140f07fb9e1efbde004")
    pmf.RECOVERY_POINT = b""
    out = bytearray(pmf.mux(es, 144, 80))
    assert pmf.stream(out) == b"".join(p for p, _ in pmf.pictures(es))
    # the packs with a system header start a group
    packs = [(p - pmf.PACK) // pmf.PACK for p in range(pmf.PACK, len(out), pmf.PACK) if out[p + 14:p + 18] == b"\0\0\1\xbb"]
    keys = [i for i, p in enumerate(pmf.pictures(es)) if p[1]]
    assert len(keys) == len(packs) and TABLE + 10 * len(keys) <= pmf.PACK
    out[4:8] = b"0012"
    struct.pack_into(">II", out, 0x86, TABLE, len(keys))
    for n, (key, pack) in enumerate(zip(keys, packs)):
        struct.pack_into(">HII", out, TABLE + 10 * n, 0, pmf.FIRST + key * pmf.FRAME, pack)
    return bytes(out)


def make(movie, out, kbit, parts):
    pick = "+".join("between(t,%s,%s)" % tuple(p.split("-")) for p in parts)
    with tempfile.TemporaryDirectory(prefix="xmbicon_") as tmp:
        src, es = os.path.join(tmp, "in.264"), os.path.join(tmp, "out.264")
        with open(src, "wb") as f:
            f.write(pmf.stream(open(movie, "rb").read()))
        for n in "12":
            subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", "-r", "30000/1001", "-i", src, "-vf",
                            "select='%s',setpts=N/(30000/1001)/TB,crop=480:266,scale=144:80:flags=lanczos,setsar=1" % pick,
                            "-r", "30000/1001", "-c:v", "libx264", "-preset", "slow", "-profile:v", "main", "-level:v", "2.1",
                            "-pix_fmt", "yuv420p", "-b:v", kbit + "k", "-maxrate", "1000k", "-bufsize", "1000k", "-pass", n,
                            "-passlogfile", os.path.join(tmp, "pass"), "-x264-params", X264, "-f", "h264", es], check=True)
        with open(es, "rb") as f:
            data = menu_pmf(f.read())
    with open(out, "wb") as f:
        f.write(data)
    print("%s: %d KB" % (out, len(data) >> 10))


def fill(eboot, movie):
    """Sections of a PBP: PARAM.SFO, ICON0, ICON1, PIC0, PIC1, SND0, DATA.PSP, DATA.PSAR"""
    b = open(eboot, "rb").read()
    o = struct.unpack("<8I", b[8:40]) + (len(b),)
    part = [b[o[i]:o[i + 1]] for i in range(8)]
    if part[1] or part[2]:
        return
    with tempfile.TemporaryDirectory(prefix="xmbicon_") as tmp:
        src, video, png = (os.path.join(tmp, n) for n in ("in.264", "ICON1.PMF", "ICON0.PNG"))
        make(movie, video, "160", ["88.8-93.85", "96.2-104.9"])
        with open(src, "wb") as f:
            f.write(pmf.stream(open(movie, "rb").read()))
        subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", "-r", "30000/1001", "-i", src, "-vf",
                        "select='gte(t,103)',crop=480:266,scale=144:80:flags=lanczos,format=rgb24", "-frames:v", "1", png], check=True)
        part[1], part[2] = open(png, "rb").read(), open(video, "rb").read()
    at, head = 40, []
    for x in part:
        head.append(at)
        at += len(x)
    with open(eboot, "wb") as f:
        f.write(b[:8] + struct.pack("<8I", *head) + b"".join(part))


def main():
    if sys.argv[1] == "--eboot":
        fill(*sys.argv[2:4])
    else:
        make(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:])


if __name__ == "__main__":
    main()
