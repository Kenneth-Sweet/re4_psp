#!/usr/bin/env python3
"""Enemies that only the PS2's room scripts create: list entries (etc/*.esl) that are off at the start, that the PS2 code
names in a spawn call, and that the same room of decomp/src/st* never names in one.
usage: spawns.py [ROOM ...]   numbers from tables or loops are not seen on either side"""
import collections, glob, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import flags
from flags import R, ROOM, ps2rel

ROW = 0x20


def lists():
    """{room: {(file, number): (id, on at the start)}}"""
    out = collections.defaultdict(dict)
    for f in sorted(glob.glob(R + "/build/disc_act/etc/*.esl")):
        d = open(f, "rb").read()
        for i in range(len(d) // ROW):
            room, = struct.unpack_from("<H", d, i * ROW + 0x18)
            if d[i * ROW + 1]:
                out["%x%02x" % (room >> 8, room & 0xFF)][os.path.basename(f), i] = d[i * ROW + 1], d[i * ROW] & 1
    return out


def ps2():
    """{room: {number: address}}: constant a0 / a1 of the calls that end in EmSetFromList*"""
    out = collections.defaultdict(dict)
    for f in sorted(glob.glob(R + "/build/ps2/rel/st*_*.rel")):
        L, names = ps2rel.lines(os.path.basename(f))
        fn = flags.functions(L, names)
        calls, spawn = {}, set()
        for a, b in fn.items():
            reg, calls[a] = {}, []
            b = list(b)
            for i, (x, t, s) in enumerate(b):
                if t.startswith("jal "):
                    slot = re.match(r"li (a\d),(-?\w+)", b[i + 1][1]) if i + 1 < len(b) else None
                    r = dict(reg, **({slot[1]: int(slot[2], 0)} if slot else {}))
                    calls[a].append((x, s[0] if s else int(t.split()[1], 16), r))
                    if s and s[0].startswith("EmSetFromList"):
                        spawn.add(a)
                    reg = {}
                else:
                    m = re.match(r"(\w+) (\w+)(?:,(.*))?", t)
                    if m and m[1] == "li":
                        reg[m[2]] = int(m[3], 0)
                    elif m:
                        reg.pop(m[2], None)
        named = {a: ROOM.search(n.split("__")[0]) for a, n in names if a in fn}
        helper = {a for a in spawn if not named.get(a) and len(fn[a]) < 80}    # setEm and cEmWrap::setEm
        refs = {a: flags.scan(b)[1] for a, b in fn.items()}
        for a, m in named.items():
            todo, seen = [a] if m else [], set()
            while todo:
                x = todo.pop()
                if x in seen or x not in fn or (x != a and x in named):
                    continue
                seen.add(x)
                todo += refs[x]
                for at, c, r in calls[x]:
                    wrap = "a0" if r.get("a1") == -1 else "a1"    # setEm(no, list -1, ..) or this->setEm(no, ..)
                    k = "a0" if isinstance(c, str) and c.startswith("EmSetFromList") else wrap if c in helper else None
                    if k and r.get(k) is None:
                        out[m[1]].setdefault(-at, "")    # a number the code computes
                    if k and r.get(k) is not None and 0 <= r[k] < 256:
                        out[m[1]].setdefault(r[k], "%s:%06x" % (f[-8:-4], at))
    return out


if __name__ == "__main__":
    P, E, n = ps2(), lists(), 0
    anywhere = lambda t: {int(x, 0) for x in re.findall(r"(?<![\w.])(0x[0-9A-Fa-f]+|\d+)(?![\w.])", t)}
    for room in sorted(P):
        src = R + "/decomp/src/st%s/r%s.cpp" % (room[0], room)
        if not os.path.exists(src) or sys.argv[1:] and room not in sys.argv[1:]:
            continue
        t = re.sub(r"//.*", "", open(src).read())
        ours = {int(x, 0) for x in re.findall(r"(?:[sS]etEm\w*|EmSetFromList\w*)\((?:[^(),]*[^(),\w][^(),]*,\s*)?(0x[0-9A-Fa-f]+|\d+)\b", t)}
        miss = {k: v for k, v in P[room].items() if k not in ours}
        off = {j for (f, j), (i, on) in E[room].items() if not on} - anywhere(t)
        computed = sum(k < 0 for k in P[room])
        if off:
            print("r" + room, "| off in the list, not named by us:", " ".join("%02x" % x for x in sorted(off)),
                  "| PS2: %d spawn calls with a computed number" % computed)
        rows = [(k, v, ["%s %s id %02x" % (f[:-4], "on" if on else "OFF", i) for (f, j), (i, on) in E[room].items() if j == k])
                for k, v in sorted(miss.items())]
        rows = [r for r in rows if any("OFF" in x for x in r[2])]
        n += len(rows)
        if rows:
            print("r" + room, "|", "PS2 names %d, list has %d off" % (len(P[room]), sum(not on for _, on in E[room].values())))
            for k, v, e in rows:
                print("   0x%02x %s  %s" % (k, v, "; ".join(e)))
    print(n, "enemies only the PS2 creates")
