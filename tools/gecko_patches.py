#!/usr/bin/env python3
"""Instructions that the Gecko codes in gecko.ini may write, for the recompiler (ppcrecomp.py --patches).

usage: gecko_patches.py <main.dol> <gecko.ini> <out.txt>

Every code in the [Gecko] section counts, enabled or not, so ticking a code in the launcher doesn't
need a rebuild. Each code's writes into the game's code (00 / 02 / 04, 06 string, 08 serial, C6 branch
writes, with ba / po from E0 / E2) are applied to a copy of the code; every instruction word that
comes out different is listed as "ADDR WORD  # code name"; insert codes (C2) as "INSERT ADDR ID WORDS..."
(their instructions, for the recompiler to translate). Writes under conditionals count too (they
may happen). Writes through pointers read at run time (40 / 48 ...) can't be known here. The output is
only rewritten when it changes."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ppcrecomp import load_dol  # noqa: E402


def read_codes(path):
    codes, name, words, section = [], None, [], ""
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.strip()
        if line.startswith("["):
            if name:
                codes.append((name, words))
            name, words, section = None, [], line
            continue
        if section != "[Gecko]":
            continue
        if line.startswith("$"):
            if name:
                codes.append((name, words))
            name, words = line[1:], []
            continue
        for tok in line.split():
            if tok[0] in "*#;":
                break
            if len(tok) == 8:
                try:
                    words.append(int(tok, 16))
                except ValueError:
                    break
    if name:
        codes.append((name, words))
    return codes


def insert_id(addr, body):
    """a C2 code's id: FNV-1a over its address and instructions, big-endian (gecko.c computes the same)"""
    h = 2166136261
    for w in [addr] + list(body):
        for b in struct.pack(">I", w & 0xFFFFFFFF):
            h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def fnv(data):
    """FNV-1a over bytes (riivo.c checks a mod's code in memory against the one compiled in with it)"""
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def branch_target(w, pc):
    """where an unconditional b / bl goes (None for anything else)"""
    if w >> 26 != 18:
        return None
    li = w & 0x03FFFFFC
    if li & 0x02000000:
        li -= 0x04000000
    return (li if w & 2 else pc + li) & 0xFFFFFFFF


def writes(words):
    """(address, bytes) of the code's writes, as far as they can be known without running the game"""
    out = []
    ba = po = 0x80000000
    i = 0
    n = len(words) & ~1
    while i < n:
        a, v = words[i], words[i + 1]
        t = a >> 24
        kind = t & 0xEE
        addr = ((po if t & 0x10 else ba) + (a & 0x01FFFFFF)) & 0xFFFFFFFF
        i += 2
        if kind == 0x00:
            out.append((addr, bytes([v & 0xFF]) * ((v >> 16) + 1)))
        elif kind == 0x02:
            out.append((addr, struct.pack(">H", v & 0xFFFF) * ((v >> 16) + 1)))
        elif kind == 0x04:
            out.append((addr, struct.pack(">I", v)))
        elif kind == 0x06:
            nw = ((v + 7) // 8) * 2
            data = b"".join(struct.pack(">I", w) for w in words[i:i + nw])[:v]
            out.append((addr, data))
            i += nw
        elif kind == 0x08 and i + 1 < n:
            a2, inc = words[i], words[i + 1]
            i += 2
            size, cnt, step = a2 >> 28, ((a2 >> 16) & 0xFFF) + 1, a2 & 0xFFFF
            fmt = {0: ">B", 1: ">H", 2: ">I"}.get(size)
            if fmt:
                for k in range(cnt):
                    val = (v + k * inc) & 0xFFFFFFFF
                    out.append(((addr + k * step) & 0xFFFFFFFF, struct.pack(fmt, val & {0: 0xFF, 1: 0xFFFF, 2: 0xFFFFFFFF}[size])))
        elif kind == 0xC6:
            out.append((addr, struct.pack(">I", 0x48000000 | ((v - addr) & 0x03FFFFFC))))
        elif t in (0xC2, 0xD2):   # insert: its own instructions run in place of the one at addr
            out.append(("INSERT", addr, words[i:i + 2 * v]))
            i += 2 * v
        elif t in (0xC0, 0xC3, 0xC4, 0xD0, 0xD4):
            i += 2 * v   # its own PowerPC code run another way: can't be compiled
        elif t in (0xF2, 0xF3, 0xF4, 0xF5, 0xF0):
            break
        elif t in (0xE0, 0xE2):
            if v >> 16:
                ba = v & 0xFFFF0000
            if v & 0xFFFF:
                po = (v << 16) & 0xFFFFFFFF
    return out


def main():
    dol, ini, out = sys.argv[1:4]
    secs, _ = load_dol(dol)
    text = [(base, bytearray(data)) for base, data, is_text in secs if is_text]

    def text_word(a):
        for base, data in text:
            if base <= a and a + 4 <= base + len(data):
                return struct.unpack(">I", data[a - base:a - base + 4])[0]
        return None

    lines = []
    if os.path.isfile(ini):
        for name, words in read_codes(ini):
            image = {}   # word address -> bytearray (this code's view of the code it writes)
            seen = set()
            for wr in writes(words):
                if wr[0] == "INSERT":   # a C2 code: the recompiler translates its instructions (INSERT ADDR ID WORDS)
                    _, addr, body = wr
                    addr = (addr & 0x3FFFFFFF) | 0x80000000
                    if text_word(addr & ~3) is not None and body:
                        lines.append(f"INSERT {addr:08X} {insert_id(addr, body):08X} " + " ".join(f"{w:08X}" for w in body) + f"  # {name}\n")
                    continue
                addr, data = wr
                touched = set()
                for k, b in enumerate(data):
                    p = ((addr + k) & 0x3FFFFFFF) | 0x80000000   # uncached mirror: the same code
                    wa = p & ~3
                    if text_word(wa) is None:
                        continue
                    if wa not in image:
                        image[wa] = bytearray(struct.pack(">I", text_word(wa)))
                    image[wa][p & 3] = b
                    touched.add(wa)
                for wa in sorted(touched):   # every state a word goes through (a code may switch it on and off)
                    w = struct.unpack(">I", image[wa])[0]
                    if w != text_word(wa) and (wa, w) not in seen:
                        seen.add((wa, w))
                        lines.append(f"{wa:08X} {w:08X}  # {name}\n")
    # Riivolution memory patches into the code (the launcher's resolved list, riivo.c's format)
    riivo = sys.argv[4] if len(sys.argv) > 4 else ""
    other = []   # memory patches outside the game's code: (address, bytes)
    jumps = set()   # where the patched-in instructions branch to outside the game's code
    if riivo and os.path.isfile(riivo):
        seen = set()

        def patch_bytes(addr, data):
            image = {}
            for k, b in enumerate(data):
                p = ((addr + k) & 0x3FFFFFFF) | 0x80000000
                wa = p & ~3
                if text_word(wa) is None:
                    continue
                image.setdefault(wa, bytearray(struct.pack(">I", text_word(wa))))[p & 3] = b
            for wa in sorted(image):
                w = struct.unpack(">I", image[wa])[0]
                if w != text_word(wa) and (wa, w) not in seen:
                    seen.add((wa, w))
                    lines.append(f"{wa:08X} {w:08X}  # Riivolution\n")
                    t = branch_target(w, wa)
                    if t is not None and text_word(t) is None:
                        jumps.add(t)
            if not image:
                other.append((addr, bytes(data)))

        for l in open(riivo, encoding="utf-8", errors="replace"):
            f = l.rstrip("\r\n").split("|")
            try:
                if f[0] == "memory" and len(f) >= 3:
                    patch_bytes(int(f[1], 16) | 0x80000000, bytes.fromhex(f[2]))
                elif f[0] == "search" and len(f) >= 4:
                    val, orig, align = bytes.fromhex(f[1]), bytes.fromhex(f[2]), max(1, int(f[3] or "1"))
                    for base, data in text:   # the first match, as the game does it (riivo.c)
                        k = data.find(orig)
                        while k >= 0 and (base + k) % align:
                            k = data.find(orig, k + 1)
                        if k >= 0:
                            patch_bytes(base + k, val)
                            break
            except ValueError:
                continue
    # a patch outside the game's code that the patched-in instructions jump into is the mod's own code:
    # "CODE ADDR LEN ID FILE" (its bytes, as memory holds them once every patch is in, go to FILE) for the
    # recompiler; words in the other patches that point into it (function pointers) as "ENTRY ADDR"
    code = []
    for addr, data in other:
        if any(addr <= t < addr + len(data) for t in jumps) and not any(a <= addr < a + len(d) for a, d in code):
            img = bytearray(data)
            for a2, d2 in other:   # other patches that write into it
                lo, hi = max(a2, addr), min(a2 + len(d2), addr + len(img))
                if lo < hi and (a2, d2) != (addr, data):
                    img[lo - addr:hi - addr] = d2[lo - a2:hi - a2]
            code.append((addr, bytes(img)))
    for addr, img in code:
        path = f"{out}.{addr:08X}.bin"
        if not os.path.isfile(path) or open(path, "rb").read() != img:
            with open(path, "wb") as f:
                f.write(img)
        lines.append(f"CODE {addr:08X} {len(img):08X} {fnv(img):08X} {path}  # Riivolution\n")
    for addr, data in other:
        if any(a == addr for a, _ in code):
            continue
        for k in range(0, len(data) - 3, 4):
            v = struct.unpack(">I", data[k:k + 4])[0]
            if any(a <= v < a + len(img) for a, img in code):
                lines.append(f"ENTRY {v:08X}  # Riivolution\n")
    text_out = "".join(lines)
    if not os.path.isfile(out) or open(out).read() != text_out:
        with open(out, "w") as f:
            f.write(text_out)
    print(f"gecko: {len(lines)} instruction{'s' if len(lines) != 1 else ''} from codes in {ini}" if lines
          else f"gecko: no codes change instructions ({ini})")


if __name__ == "__main__":
    main()
