#!/usr/bin/env python3
"""Flags of the room scripts: what the PS2's code sets, clears and tests against what decomp/src/st* does.
usage: flags.py [ROOM ...]   one block per room with a difference; '-' only the PS2 does it, '+' only ours
The PS2 side: a room's functions are the ones its named functions (R30fMain ...) reach by call or by address; the flag
words are fields of *pG (offsets in FIELD). A word tested through a pointer or a loop is not seen."""
import collections, glob, os, re, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, R + "/port/tools")
import ps2rel

ROOM = re.compile(r"[Rr]([0-9a-f]{3})(?![0-9a-f])")
TEMP = ["v0", "v1", "at"] + ["a%d" % i for i in range(4)] + ["t%d" % i for i in range(10)]
SAVE = 1 << 20    # the room's save record, as if it were a field of *pG
BRANCH = re.compile(r"(b\w+|j|jr|jal|jalr)$")


def functions(L, names):
    """{start: [lines]}: a function starts at a symbol, a call's target, an address taken, or after `jr ra` + slot"""
    text = {a: i for i, (a, t, s) in enumerate(L)}
    starts, hi = {a for a, _ in names if a in text}, {}
    code_end = max((a for a, t, s in L if t.startswith("jr ra")), default=0) + 8
    for i, (a, t, s) in enumerate(L):
        if a < code_end and t.startswith("jr ra"):
            k = i + 2
            while k < len(L) and L[k][1] == "nop":
                k += 1
            if k < len(L):
                starts.add(L[k][0])
    starts = sorted(x for x in starts if x < code_end)
    out = {}
    for x, y in zip(starts, starts[1:] + [code_end]):
        out[x] = L[text[x]:text[y] if y in text else len(L)]
    return out


WHERE = collections.defaultdict(list)    # (id of a function's result, offset, bit, op): addresses


def scan(body, start=0):
    """(flag operations {(offset, bit, op)}, addresses mentioned)"""
    reg, ops, refs, words = {}, collections.Counter(), set(), collections.Counter()

    def bits(v):
        return [b for b in range(32) if v >> (31 - b) & 1]

    body = list(body)
    i = 0
    while i < len(body) - 1:    # a call's delay slot runs before the call
        if body[i][1].startswith("jal"):
            body[i], body[i + 1] = body[i + 1], body[i]
            i += 1
        i += 1
    for a, t, s in body:
        p = t.split(" ", 1)
        op, arg = p[0], [x.strip() for x in p[1].split(",")] if len(p) > 1 else []
        name = s[0] if s else None
        if op in ("jal", "jalr"):
            if op == "jal" and not name:
                refs.add(int(arg[0], 16))
            for r in TEMP:
                reg.pop(r, None)
            if name and name.startswith("getRoomSavePtr"):
                reg["v0"] = ("G", SAVE)
            continue
        if op == "lui":
            reg[arg[0]] = ("&pG",) if name == "pG" else ("K", int(arg[1], 16) << 16)
            continue
        m = re.match(r"(-?\w+)\((\w+)\)", arg[1]) if len(arg) == 2 else None
        if op in ("lw", "lwu") and m:
            b = reg.get(m[2])
            reg[arg[0]] = ("G", 0) if name == "pG" or b == ("&pG",) else ("F", b[1] + int(m[1], 0)) if b and b[0] == "G" else None
            continue
        if op == "sw" and m:
            v = reg.get(arg[0])
            g = reg.get(m[2])
            if g and g[0] == "G" and v and v[0] in ("OR", "AND") and v[1] == g[1] + int(m[1], 0):
                for b in bits(v[2] if v[0] == "OR" else ~v[2] & 0xFFFFFFFF):
                    ops[v[1], b, "On" if v[0] == "OR" else "Off"] += 1
                    WHERE[start, v[1], b, "On" if v[0] == "OR" else "Off"].append(a)
            continue
        if op in ("bltz", "bgez", "bltzl", "bgezl"):
            v = reg.get(arg[0])
            if v and v[0] == "F":
                ops[v[1], 0, "Chk"] += 1
                WHERE[start, v[1], 0, "Chk"].append(a)
            elif v and v[0] == "SHL":
                ops[v[1], v[2], "Chk"] += 1
            continue
        if BRANCH.match(op) or not arg:
            continue
        k = lambda x: reg.get(x) if not re.match(r"-?(0x[0-9a-f]+|\d+)$", x) else ("K", int(x, 0) & 0xFFFFFFFF)
        d, r = arg[0], None
        if op == "move":
            r = ("K", 0) if arg[1] == "zero" else reg.get(arg[1])
        elif op == "li":
            r = ("K", int(arg[1], 0) & 0xFFFFFFFF)
        elif len(arg) == 3:
            x, y = k(arg[1]), k(arg[2])
            if x and x[0] == "K" and y and y[0] != "K":
                x, y = y, x
            if x and y and y[0] == "K":
                if x[0] == "K":
                    v = {"or": x[1] | y[1], "ori": x[1] | y[1], "addiu": x[1] + y[1], "nor": ~(x[1] | y[1])}.get(op)
                    r = ("K", v & 0xFFFFFFFF) if v is not None else None
                    if op == "addiu" and r:
                        refs.add(r[1])
                elif x[0] == "G" and op in ("addu", "addiu"):
                    r = ("G", x[1] + (y[1] ^ 0x80000000) - 0x80000000)
                elif x[0] == "F" and op in ("or", "ori"):
                    r = ("OR", x[1], y[1])
                elif x[0] == "F" and op in ("and", "andi"):
                    n = bin(y[1]).count("1")
                    r = ("AND", x[1], y[1])
                    if n <= 4:
                        for b in bits(y[1]):
                            ops[x[1], b, "Chk"] += 1
                            WHERE[start, x[1], b, "Chk"].append(a)
                elif x[0] in ("AND", "OR") and op in ("or", "ori") and x[0] == "OR":
                    r = ("OR", x[1], x[2] | y[1])
                elif x[0] == "AND" and op == "and":
                    r = ("AND", x[1], x[2] & y[1])
                elif x[0] == "F" and op in ("sll", "dsll"):
                    r = ("SHL", x[1], y[1])
        reg[d] = r
    return ops, refs


PLACE = collections.defaultdict(set)    # (room, (offset, bit, op)): module:address


def ps2():
    """{room: {(offset, bit, op): count}}"""
    out = collections.defaultdict(collections.Counter)
    for f in sorted(glob.glob(R + "/build/ps2/rel/st*_*.rel")):
        L, names = ps2rel.lines(os.path.basename(f))
        fn = functions(L, names)
        res = {a: scan(b, (f[-8:-4], a)) for a, b in fn.items()}
        owner = {}
        named = {a: ROOM.search(n.split("__")[0]) for a, n in names if a in fn}
        for a, m in named.items():
            if not m:
                continue
            todo = [a]
            while todo:
                x = todo.pop()
                if x in owner.setdefault(m[1], set()) or x not in res or (x != a and named.get(x) and named[x][1] != m[1]):
                    continue
                if x != a and x in named and not named[x]:
                    continue    # the module's shared classes
                owner[m[1]].add(x)
                todo += res[x][1]
        for room, s in owner.items():
            for x in s:
                out[room].update(res[x][0])
                for k in res[x][0]:
                    PLACE[room, k].update("%s:%06x" % (f[-8:-4], y) for y in WHERE[((f[-8:-4], x),) + k])
    return out


FIELD = {92: ("Sys", 0), 96: ("Dpf", 0), 452: ("Spf", 0), 456: ("Rmf", 0), 460: ("Rmf", 1), 464: ("Rmf", 2), 468: ("Rmf", 3),
         32592: ("Sta", 0), 32596: ("Sta", 1), 32600: ("Sta", 2), 32604: ("Sta", 3), 33216: ("Itf", 0), 33220: ("Itf", 1),
         33280: ("Scf", 0), 33284: ("Scf", 1), 33288: ("Scf", 2), 33312: ("Kyf", 0), SAVE + 4: ("Rsf", 0)}


def ours():
    """{room: {(kind, bit, op): count}}, {(room, bit): name}, {kind: {bit: name}}"""
    def enum(t):
        r = {}
        for body in re.findall(r"enum\s*\w*\s*\{([^}]*)\}", re.sub(r"//.*", "", t)):
            v = -1
            for item in body.split(","):
                m = re.match(r"\s*(\w+)\s*(?:=\s*(\w+))?", item)
                if m:
                    v = v + 1 if not m[2] else int(m[2], 0) if m[2][0].isdigit() else r.get(m[2], -999)
                    r[m[1]] = v
        return r
    glob_names = enum(open(R + "/decomp/include/global.h").read())
    out, names = {}, {}
    for f in glob.glob(R + "/decomp/src/st*/r???.cpp"):
        room, t = os.path.basename(f)[1:4], open(f).read()
        t = re.sub(r"//.*", "", t)
        n, c = {**glob_names, **enum(t)}, collections.Counter()
        for kind, op, a in re.findall(r"\b(Rmf|Spf|Sta|Scf|Sys|Dpf|Itf|Kyf)Flag(On|Off|Chk|Xor)\(\s*pG\s*,\s*([^()]+)\)", t):
            v = n.get(a.strip(), int(a, 0) if re.match(r"\w*\d$", a.strip()) and a.strip()[0].isdigit() else None)
            c[kind, v if v is not None else a, op] += 1
            names[room, kind, v] = a
        word = {"Room_flg": "Rmf", "Stop_flg": "Spf", "Status_flg": "Sta", "Scenario_flg": "Scf", "System_flg": "Sys", "Disp_flg": "Dpf"}
        t = re.sub(r"R\w{3}_SAVE_FLAGS|r11c_save\(\)->flags", "pG->Rsf_flg", t)
        t = re.sub(r"\*\s*\(u32\s*\*\)\s*\(+(?:\(\w+\s*\*\)\s*)?RoomData\.getRoomSavePtr\(pG->room_id\)\s*\+\s*4\)+", "pG->Rsf_flg", t)
        word["Rsf_flg"] = "Rsf"
        W = r"(?:pG->(Room_flg|Stop_flg|Status_flg|Scenario_flg|System_flg|Disp_flg|Rsf_flg)|eventFlags\(\))(?:\[(\d)\])?"
        for pat, op in ((W + r"\s*&\s*(0x\w+)", "Chk"), (W + r"\s*\|=\s*(0x\w+)", "On"), (W + r"\s*&=\s*~\(?(0x\w+)", "Off")):
            for w, i, m in re.findall(pat, t):
                for b in range(32):
                    if int(m.rstrip("uU"), 16) >> (31 - b) & 1:
                        c[word.get(w, "Rmf"), int(i or 0) * 32 + b, op] += 1
        for op, w, i, a in re.findall(r"Flag(Chk|On|Off)\w*\(\s*&?" + W + r"\s*,\s*(\w+)\)", t):
            v = n.get(a, int(a, 0) if a[0].isdigit() else None)
            if v is not None:
                c[word.get(w, "Rmf"), int(i or 0) * 32 + v, op] += 1
        for op, r, a in re.findall(r"\bRsf(Set|Clear|Check)\(([^,()]+(?:\([^()]*\))?),\s*([^()]+)\)", t):
            v = n.get(a.strip(), int(a, 0) if re.match(r"(0x[0-9a-fA-F]+|\d+)$", a.strip()) else a)
            if re.fullmatch(r"0x\w+", r.strip()) and int(r, 0) != int(room, 16):
                continue
            c["Rsf", v, {"Set": "On", "Clear": "Off", "Check": "Chk"}[op]] += 1
        out[room] = c
    return out, names


if __name__ == "__main__":
    P = ps2()
    if sys.argv[1:] == ["words"]:
        c = collections.Counter()
        for v in P.values():
            for (o, b, op), n in v.items():
                c[o] += n
        print(len(P), "rooms", c.most_common(40))
        sys.exit()
    O, N = ours()
    label = {}
    for (room, kind, v), a in N.items():
        label.setdefault((kind, v), a) if kind not in ("Rmf", "Rsf") else None
    total = 0
    for room in sorted(set(O) & set(P)):
        if sys.argv[1:] and room not in sys.argv[1:]:
            continue
        p = collections.Counter()
        for (o, b, op), n in P[room].items():
            if o in FIELD:
                p[FIELD[o][0], FIELD[o][1] * 32 + b, op] += n
        o = O[room]
        loose = {k for (k, v, op) in o if not isinstance(v, int)}    # flag numbers from a variable: not comparable
        D = [("-", *k) for k in p if k not in o] + [("+", *k) for k in o if k not in p and isinstance(k[1], int)]
        if D:
            total += len(D)
            print("r" + room + (" (variable numbers: %s)" % " ".join(sorted(loose)) if loose else ""))
            for sign, k, v, op in sorted(D, key=lambda x: (x[1], x[2], x[0], x[3])):
                print("  %s %s %s %d (0x%08x) %s" % (sign, op, k, v, 0x80000000 >> (v & 31), N.get((room, k, v)) or label.get((k, v), "")))
    print(total, "differences,", len(set(P) - set(O)), "PS2 rooms without a file of ours:", " ".join(sorted(set(P) - set(O))))
