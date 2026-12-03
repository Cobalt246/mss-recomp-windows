#!/usr/bin/env python3
"""CPU levels 5 ("Superstar") and 6 ("Legend") from Slugout, for the recomp.

usage: slugout_levels.py <extracted disc> <out dir>

Runs Slugout's level 5 / 6 modules (tools/slugout: its "level-5" feature and the CPU changes that need it, the
cpu-* features, with cpu-cursed-ball left off) on a copy of the game's main.dol, the way Slugout's own builder
(charbuild._build) does; the few pieces of that builder they need are copied below. Writes to <out dir>:

  main.dol        the game with levels 5 / 6 in it (the runtime loads it in place of the disc's with RT_LEVELS56)
  dt_na.tail      what goes after the end of files/dt_na.dat (the menu text and pictures Slugout appends there)
  patches.txt     for ppcrecomp.py --patches: every game instruction that differs in main.dol, the instructions
                  level 5 / 6 swap in and out at match start, and Slugout's own code (CODE lines)

Needs numpy and Pillow (the menu pictures). tools/slugout/README.md says where the code comes from."""
import os
import struct
import sys


def put(path, data):
    """write `data` (bytes or str) to path unless it already holds exactly that (so the build doesn't redo work)"""
    b = data.encode() if isinstance(data, str) else bytes(data)
    if os.path.isfile(path) and open(path, "rb").read() == b:
        return
    with open(path, "wb") as f:
        f.write(b)


# ---- from Slugout's charbuild.py (Rakki and the Slugout team): its section layout and the helpers the level 5 / 6
#      modules are run with

CODE_BASE, DINO_CODE = 0x807B7000, 0x807BA400
ITEMS_BASE, ITEMS_SIZE = 0x807EF000, 0x8000
DATA_BASE = ITEMS_BASE + ITEMS_SIZE
DATA_LIMIT = DATA_BASE + 0x40000
SECTION_ALIGN = 0x1000
ARENA_LO_MAX = 0x808BF000
STOCK_IDS = 0x65
STATS_HEADER = 8
ARENA_LO_SITES = ((0x80595FC4, 0x80595FC8), (0x8059606C, 0x80596070), (0x80596014, 0x80596018))
# the lis / addi pairs that address the dt_na directory table (Slugout's hilo_pairs.tsv, these rows only)
DIR_PAIRS = [(0x802C5FD4, 0x802C5FE4, "r6", 0x806A0728, "addi", ""), (0x802C6000, 0x802C6010, "r6", 0x806A0728, "addi", "")]


def ha(v):
    return ((v >> 16) + ((v >> 15) & 1)) & 0xFFFF


def lo(v):
    return v & 0xFFFF


class Overflow(AssertionError):
    pass


class Space:
    """Sequential allocator inside a new DOL section."""
    def __init__(self, base, limit):
        self.base, self.limit, self.blob = base, limit, bytearray()

    @property
    def here(self):
        return self.base + len(self.blob)

    def put(self, data, align=32):
        self.blob += b"\0" * (-len(self.blob) % align)
        addr = self.here
        self.blob += data
        if self.here > self.limit:
            raise Overflow(f"section 0x{self.base:08X} overflow")
        return addr


def set_arena_low(dol, old, new):
    """Move arena low (set to `old`) to `new` at its three lis/addi sites."""
    assert new <= ARENA_LO_MAX
    for lis_addr, addi_addr in ARENA_LO_SITES:
        assert dol.u32(lis_addr) & 0xFFFF == ha(old) and dol.u32(addi_addr) & 0xFFFF == lo(old)
        dol.w32(lis_addr, (dol.u32(lis_addr) & 0xFFFF0000) | ha(new))
        dol.w32(addi_addr, (dol.u32(addi_addr) & 0xFFFF0000) | lo(new))


def relocate(dol, pairs, old, old_len, new):
    """Rewrite every lis/low-half pair addressing [old, old+old_len) to the same offset from new."""
    sel = [p for p in pairs if old <= p[3] < old + old_len]
    lises = {}
    for lis_addr, use_addr, reg, ea, kind, ins in sel:
        new_ea = new + (ea - old)
        w = dol.u32(use_addr)
        if kind == "ori":
            dol.w32(use_addr, (w & 0xFFFF0000) | (new_ea & 0xFFFF))
            hi = new_ea >> 16
        else:
            dol.w32(use_addr, (w & 0xFFFF0000) | lo(new_ea))
            hi = ha(new_ea)
        assert lises.setdefault(lis_addr, hi) == hi
    for lis_addr, hi in lises.items():
        dol.w32(lis_addr, (dol.u32(lis_addr) & 0xFFFF0000) | hi)
    return len(sel)

# ----


def main():
    disc, out = sys.argv[1:3]
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "slugout"))
    from dol import Dol
    import dtna_toc
    import level5, level5_menu, replay_state
    import cpu_stars, cpu_charge, cpu_bunt, cpu_track, cpu_rundown, cpu_rundown_log, cpu_items
    import cpu_item_defense, cpu_defense_log, cpu_subs, cpu_pitching, cpu_perfect, cpu_settings

    feats = {"level-5", "cpu-star-swings", "cpu-no-star-pitches", "cpu-charge-timing", "cpu-no-bunts",
             "cpu-batter-track", "cpu-rundown", "cpu-items", "cpu-item-defense", "cpu-subs", "cpu-pitching",
             "cpu-settings", "cpu-perfect-batting", "cpu-perfect-pitching", "cpu-perfect-fielding",
             "cpu-perfect-running"}
    on = feats.__contains__
    log = []
    dat_path = os.path.join(disc, "files", "dt_na.dat")
    stock = Dol(os.path.join(disc, "sys", "main.dol"))
    stock.trace = None
    dol = Dol(os.path.join(disc, "sys", "main.dol"))
    dol.trace = None
    code, data = Space(CODE_BASE, DINO_CODE), Space(DATA_BASE, DATA_LIMIT)
    item_code = Space(ITEMS_BASE, ITEMS_BASE + ITEMS_SIZE)
    # arena low above Slugout's sections (charbuild: new_lo starts at DATA_LIMIT)
    new_lo = DATA_LIMIT
    for lis_addr, addi_addr, old_lo in ((0x80595FC4, 0x80595FC8, 0x6E80), (0x8059606C, 0x80596070, 0x6E80),
                                        (0x80596014, 0x80596018, 0x4E80)):
        assert dol.u32(addi_addr) & 0xFFFF == old_lo and dol.u32(lis_addr) & 0xFFFF == 0x807B
        dol.w32(lis_addr, (dol.u32(lis_addr) & 0xFFFF0000) | ha(new_lo))
        dol.w32(addi_addr, (dol.u32(addi_addr) & 0xFFFF0000) | lo(new_lo))
    pairs = DIR_PAIRS
    toc_ptrs = dtna_toc.dir_pointers(dol)
    dat_end = os.path.getsize(dat_path)
    cursor = dat_end + (-dat_end % 32)
    appended = []
    dir_ptrs = list(toc_ptrs)

    # the menu: the 5th / 6th buttons and their messages
    level5.alloc(data)
    more, extra, cursor, msg5, msg6 = level5_menu.add_message(dol, data, dir_ptrs, dat_path, cursor, appended)
    log += more + level5_menu.apply(dol, code, msg5, msg6, level5.level6(), level5.chal_pick(),
                                    level5.chal_match())
    appended += extra
    if dir_ptrs != list(toc_ptrs):
        new_dirs = data.put(struct.pack(f">{len(dir_ptrs)}I", *dir_ptrs), align=4)
        n = relocate(dol, pairs, dtna_toc.DIR_TABLE, dtna_toc.N_DIRS * 4, new_dirs)
        log.append(f"dt_na dirs {n} refs -> 0x{new_dirs:08X}")

    # the CPU changes levels 5 / 6 switch on
    log += cpu_stars.apply_swings(dol, item_code)
    log += cpu_stars.apply_no_pitches(dol, item_code)
    log += cpu_charge.apply(dol, item_code)
    log += cpu_bunt.apply(dol, item_code)
    log += cpu_track.apply(dol, item_code, data)
    log += cpu_rundown.apply(dol, item_code, data)
    log += cpu_items.apply(dol, item_code, data)
    log += cpu_item_defense.apply(dol, item_code, data)
    log += cpu_defense_log.apply(dol, item_code, data)
    log += cpu_subs.apply(dol, item_code)
    stats = cpu_pitching.read_stats(dol.read, range(STOCK_IDS + 1), 0x806CE9A0 + STATS_HEADER, 0x80628EB0)
    cpu_pitching.apply_data(dol, data, stats)
    groups = [f for f in cpu_perfect.GROUPS if on(f)]
    swaps, swaps6, reset4 = cpu_settings.swaps(groups, dol.read)
    log += level5.apply(dol, item_code, data, swaps, swaps6, reset4)

    # the sections, as charbuild lays them out
    if data.blob:
        dol.add_section("data", DATA_BASE, bytes(data.blob))
    data_end = DATA_BASE + len(data.blob) + (-len(data.blob) % SECTION_ALIGN)
    set_arena_low(dol, new_lo, data_end)
    new_lo = data_end
    if item_code.blob:
        dol.add_section("text", ITEMS_BASE, bytes(item_code.blob))
    slots = []

    def region_section(size, fill):
        nonlocal new_lo
        base = new_lo
        region = Space(base, base + size)
        r = fill(region)
        if len(slots) > 1:
            slots[:] = [dol.merge_sections(slots)]
        slots.append(dol.add_section("text", base, bytes(region.blob)))
        set_arena_low(dol, new_lo, base + size)
        new_lo = base + size
        return r

    log += region_section(cpu_pitching.SECTION, lambda r: cpu_pitching.apply_code(dol, r)
                          + cpu_track.apply_mind(dol, r))
    log += region_section(cpu_items.SHOT_SECTION, lambda r: cpu_items.apply_shots(dol, r))
    if cpu_rundown_log.LOG_ENTRIES:
        log += region_section(cpu_rundown_log.SECTION, lambda r: cpu_rundown_log.apply_code(dol, r))
    regs = replay_state.regions(on)
    if regs:
        log += region_section(replay_state.SECTION, lambda r: replay_state.apply(dol, r, regs))
    if len(slots) > 1:
        dol.merge_sections(slots)
    if code.blob:
        dol.add_section("text", CODE_BASE, bytes(code.blob))

    # the menu's Level 5 / 6 pictures: dir 119 file 4 rebuilt, appended (dtna_toc.rebuild_file's way)
    rec = dtna_toc.dir_pointers(dol)[level5_menu.ART_DIR] + level5_menu.ART_FILE * dtna_toc.FILE_RECORD
    w = list(struct.unpack(">12I", dol.read(rec, 48)))
    placed = {}
    with open(dat_path, "rb") as f:
        for lang in range(3):
            off, length = w[2 + 4 * lang], w[1 + 4 * lang]
            if off not in placed:
                f.seek(off)
                new = level5_menu.layout_bytes(f.read(length))
                at = cursor
                appended.append((at, new))
                cursor = at + len(new) + (-len(new) % 32)
                placed[off] = (at, len(new))
            at, n = placed[off]
            w[1 + 4 * lang], w[2 + 4 * lang], w[3 + 4 * lang] = n, at, n
    dol.write(rec, struct.pack(">12I", *w))

    os.makedirs(out, exist_ok=True)
    tmp = os.path.join(out, "main.dol.tmp")
    dol.save(tmp)
    put(os.path.join(out, "main.dol"), open(tmp, "rb").read())
    os.remove(tmp)
    tail = bytearray(cursor - dat_end)
    for at, blob in appended:
        assert at >= dat_end, f"dt_na.dat +0x{at:x}: inside the game's own file"
        tail[at - dat_end:at - dat_end + len(blob)] = blob
    put(os.path.join(out, "dt_na.tail"), tail)

    # patches.txt: words that differ in the game's own code, and the ones the match-start swaps write
    def text_secs(d):
        return [(d.addrs[i], d.sizes[i]) for i in range(7) if d.sizes[i]]
    stock_text = text_secs(stock)
    lines = []
    seen = set()

    def note(a, wd, why):
        if (a, wd) not in seen and wd != stock.u32(a):
            seen.add((a, wd))
            lines.append(f"{a:08X} {wd:08X}  # {why}\n")
    for base, size in stock_text:
        for a in range(base, base + size, 4):
            if dol.u32(a) != stock.u32(a):
                note(a, dol.u32(a), "Slugout levels 5/6")
    # the swap tables: every state a word can be in (stock, level 4, level 5, level 6)
    in_text = lambda a: any(b <= a < b + n for b, n in stock_text)
    five = {at + i: x for at, st, new in swaps for i, x in enumerate(new)}
    six = dict(five)
    six.update({at + i: x for at, b5, b6 in swaps6 for i, x in enumerate(b6)})
    four = {}
    for at, b in (reset4 or {}).items():
        for i, x in enumerate(b):
            four[at + i] = x
    for state, name in ((four, "level 4"), (five, "level 5"), (six, "level 6")):
        for wa in sorted({a & ~3 for a in state if in_text(a)}):
            b = bytearray(dol.read(wa, 4))
            for k in range(4):
                if wa + k in state:
                    b[k] = state[wa + k]
            note(wa, struct.unpack(">I", b)[0], f"Slugout {name} swap")
    # Slugout's own code: every text section that isn't the game's, as "CODE ADDR LEN ID FILE" (its bytes in
    # FILE, ID their FNV-1a), and "ENTRY ADDR" for each word in the data that points at the start of a function
    # in it (stwu r1 / mflr r0 there): function pointers the game calls through
    def fnv(b):
        h = 2166136261
        for x in b:
            h = ((h ^ x) * 16777619) & 0xFFFFFFFF
        return h
    code = [(dol.addrs[i], dol.read(dol.addrs[i], dol.sizes[i])) for i in range(7)
            if dol.sizes[i] and (dol.addrs[i], dol.sizes[i]) not in stock_text]
    for a, b in code:
        path = os.path.abspath(os.path.join(out, f"code_{a:08X}.bin"))
        put(path, b)
        lines.append(f"CODE {a:08X} {len(b):08X} {fnv(b):08X} {path}\n")
    entries = set()
    for i in range(7, 18):
        a0, n = dol.addrs[i], dol.sizes[i]
        if not n:
            continue
        blob = dol.read(a0, n)
        for k in range(0, n - 3, 4):
            v = struct.unpack(">I", blob[k:k + 4])[0]
            for a, b in code:
                if a <= v < a + len(b) and v % 4 == 0:
                    w = struct.unpack(">I", b[v - a:v - a + 4])[0]
                    if w >> 16 == 0x9421 or w == 0x7C0802A6:
                        entries.add(v)
    lines += [f"ENTRY {v:08X}\n" for v in sorted(entries)]
    put(os.path.join(out, "patches.txt"), "".join(lines))
    put(os.path.join(out, "log.txt"), "\n".join(str(l) for l in log) + "\n")
    print(f"slugout levels: {sum(1 for l in lines if not l.startswith(('CODE', 'ENTRY')))} game instructions, "
          f"{len(code)} code sections, {len(entries)} function pointers, dt_na.dat +{len(tail):#x} bytes -> {out}")


if __name__ == "__main__":
    main()
