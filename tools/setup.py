#!/usr/bin/env python3
"""One-step game setup: disc image -> extracted disc + symbols + recompiled C.

usage: setup.py <game.wbfs | game.iso | game.rvz | extracted disc folder> [--build DIR]

1. finds decomp-toolkit (dtk) on PATH or in tools/, or downloads the pinned release
2. extracts the disc to build/disc (skipped when it is already there)
3. checks main.dol is the US release (RMBE01) this runtime was written against
4. has dtk analyse main.dol and write symbols.txt (function boundaries, jump tables) to build/dtk
5. names the SDK functions the runtime replaces: tools/rmbe01_names.txt (found for this setup)
   then tools/ref_names.txt
6. runs tools/ppcrecomp.py into build/gen

--slugout <Slugout folder> (or MSS_SLUGOUT; remembered in build/slugout/source.txt): CPU levels 5 and 6 from
Slugout compiled in (tools/slugout_levels.py; the launcher's "CPU Levels 5 & 6" option, RT_LEVELS56).
--slugout none forgets it.

Afterwards `make` builds build/mss, which runs the extracted disc in build/disc by default.
`make GAME=<image>` does all of it in one go.
"""
import argparse, hashlib, os, platform, re, shutil, subprocess, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

DOL_SHA1 = "08236f3164360f08075459f1f7a76b16e25fe734"   # RMBE01 (USA) main.dol
DTK_VERSION = "v1.9.1"
DTK_RELEASES = {   # asset name, sha256
    ("Windows", "AMD64"): ("dtk-windows-x86_64.exe", "1782c628bbd13dc4ecd831ab33d96d5c818e7331942a89a7d344bfd148c78f6a"),
    ("Linux", "x86_64"): ("dtk-linux-x86_64", None),
    ("Linux", "aarch64"): ("dtk-linux-aarch64", None),
    ("Darwin", "arm64"): ("dtk-macos-arm64", None),
    ("Darwin", "x86_64"): ("dtk-macos-x86_64", None),
}


def log(msg):
    print(f"setup: {msg}", flush=True)


def die(msg):
    sys.exit(f"setup: error: {msg}")


def sha(path, algo):
    h = hashlib.new(algo)
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def find_dtk():
    exe = ".exe" if os.name == "nt" else ""
    for p in (os.environ.get("DTK"), os.path.join(HERE, "dtk" + exe), os.path.join(ROOT, "..", "tools", "dtk" + exe),
              shutil.which("dtk")):
        if p and os.path.isfile(p):
            return p
    key = (platform.system(), platform.machine())
    if key not in DTK_RELEASES:
        die(f"no decomp-toolkit download for {key}; install dtk and put it on PATH (or set DTK=path)")
    asset, want = DTK_RELEASES[key]
    url = f"https://github.com/encounter/decomp-toolkit/releases/download/{DTK_VERSION}/{asset}"
    dst = os.path.join(HERE, "dtk" + exe)
    log(f"downloading decomp-toolkit {DTK_VERSION} ({asset})")
    urllib.request.urlretrieve(url, dst + ".part")
    if want and sha(dst + ".part", "sha256") != want:
        os.remove(dst + ".part")
        die(f"{asset}: checksum mismatch, not using it")
    os.replace(dst + ".part", dst)
    os.chmod(dst, 0o755)
    return dst


def run(cmd, **kw):
    log(" ".join(f'"{c}"' if " " in str(c) else str(c) for c in cmd))
    r = subprocess.run(cmd, **kw)
    if r.returncode:
        die(f"{os.path.basename(str(cmd[0]))} failed (exit {r.returncode})")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game", help="disc image (.wbfs, .iso, .rvz, ...) or an already extracted disc folder")
    ap.add_argument("--build", default=os.path.join(ROOT, "build"), help="build directory (default: build)")
    ap.add_argument("--force-gen", action="store_true", help="rerun the recompiler even if build/gen is up to date")
    ap.add_argument("--slugout", help="Slugout folder: compile in its CPU levels 5 and 6 ('none': stop)")
    a = ap.parse_args()
    build = os.path.abspath(a.build)
    disc = os.path.join(build, "disc")
    dtkdir = os.path.join(build, "dtk")
    gen = os.path.join(build, "gen")
    os.makedirs(build, exist_ok=True)

    dtk = None
    # 1-2: extracted disc
    if os.path.isdir(a.game):
        if not os.path.isfile(os.path.join(a.game, "sys", "main.dol")):
            die(f"{a.game} is not an extracted disc (no sys/main.dol)")
        disc = os.path.abspath(a.game)
        log(f"using extracted disc {disc}")
    elif os.path.isfile(os.path.join(disc, "sys", "main.dol")):
        log(f"disc already extracted in {disc}")
    else:
        if not os.path.isfile(a.game):
            die(f"{a.game}: no such file")
        dtk = find_dtk()
        tmp = disc + ".part"
        shutil.rmtree(tmp, ignore_errors=True)
        log(f"extracting {a.game} (about 1.5 GB)")
        run([dtk, "disc", "extract", a.game, tmp], stdout=subprocess.DEVNULL)
        if not os.path.isfile(os.path.join(tmp, "sys", "main.dol")):
            die("extraction did not produce sys/main.dol")
        shutil.rmtree(disc, ignore_errors=True)
        os.replace(tmp, disc)
    dol = os.path.join(disc, "sys", "main.dol")

    # 3: right game and version
    with open(os.path.join(disc, "sys", "boot.bin"), "rb") as f:
        game_id = f.read(6).decode("ascii", "replace")
    digest = sha(dol, "sha1")
    if digest != DOL_SHA1:
        die(f"main.dol is {game_id} (sha1 {digest}); this recompilation needs Mario Super Sluggers USA, RMBE01 "
            f"(sha1 {DOL_SHA1})")
    log(f"{game_id}: main.dol matches")

    # 4: symbols from dtk's analysis
    symbols = os.path.join(dtkdir, "symbols.txt")
    if not os.path.isfile(symbols):
        dtk = dtk or find_dtk()
        os.makedirs(dtkdir, exist_ok=True)
        # bare file names, run from build/dtk: dtk misreads drive-letter paths like C:/... in its config
        shutil.copyfile(dol, os.path.join(dtkdir, "main.dol"))
        with open(os.path.join(dtkdir, "config.yml"), "w") as f:
            f.write(f"object: main.dol\nhash: {DOL_SHA1}\nsymbols: symbols.txt\nsplits: splits.txt\n")
        log("analysing main.dol (dtk, about half a minute)")
        run([dtk, "dol", "split", "config.yml", "out"], stdout=subprocess.DEVNULL, cwd=dtkdir)
        shutil.rmtree(os.path.join(dtkdir, "out"), ignore_errors=True)   # only symbols.txt is needed
        os.remove(os.path.join(dtkdir, "main.dol"))
        if not os.path.isfile(symbols):
            die("dtk did not write symbols.txt")
    nfn = sum(1 for l in open(symbols) if "type:function" in l)
    log(f"symbols: {nfn} functions")

    # 5: names (identified SDK functions first, then the reference-decomp list)
    names = os.path.join(dtkdir, "names.txt")
    with open(names, "w") as out:
        for src in ("rmbe01_names.txt", "ref_names.txt"):
            for l in open(os.path.join(HERE, src)):
                if len(l.split()) == 2:
                    out.write(l if l.endswith("\n") else l + "\n")

    # 5b: CPU levels 5 and 6 from Slugout (tools/slugout_levels.py): its code and the game instructions it
    #     changes are compiled into both builds; the runtime switches them on with RT_LEVELS56
    sdir = os.path.join(build, "slugout")
    saved = os.path.join(sdir, "source.txt")
    slug = a.slugout or os.environ.get("MSS_SLUGOUT") or (open(saved).read().strip() if os.path.isfile(saved) else "")
    slug_patches = None
    if slug and slug.lower() != "none":
        run([sys.executable, os.path.join(HERE, "slugout_levels.py"), slug, disc, sdir])
        with open(saved, "w") as f:
            f.write(os.path.abspath(slug))
        slug_patches = os.path.join(sdir, "patches.txt")
    elif os.path.isdir(sdir):
        shutil.rmtree(sdir)
        log("levels 5/6: not compiled in")

    # 6: Gecko codes that change instructions: the instructions they write get compiled in too
    #    (gecko_patches.py; the file only changes when those instructions do)
    if os.environ.get("MSS_GECKO"):
        gecko_ini = os.environ["MSS_GECKO"]
    elif os.name == "nt" or os.environ.get("APPDATA"):
        gecko_ini = os.path.join(os.environ.get("APPDATA", ""), "mss-recomp", "gecko.ini")
    else:
        gecko_ini = os.path.join(os.path.expanduser("~"), ".local", "share", "mss-recomp", "gecko.ini")
    patches = os.path.join(a.build, "gecko_patches.txt")
    run([sys.executable, os.path.join(HERE, "gecko_patches.py"), dol, gecko_ini, patches])

    # 7: recompile the game as it is (build/gen -> build/mss), unless build/gen is newer than everything it
    #    comes from; only changed files are rewritten, so make recompiles just those
    recomp = [sys.executable, os.path.join(HERE, "ppcrecomp.py"), dol, symbols]
    out = os.path.join(gen, ".done")
    inputs = [dol, symbols, os.path.join(HERE, "ppcrecomp.py"), os.path.join(HERE, "rmbe01_names.txt"),
              os.path.join(HERE, "ref_names.txt")] + ([slug_patches] if slug_patches else [])
    mark = f"slugout {slug_patches}\n" if slug_patches else ""   # what build/gen was made with
    if (a.force_gen or not os.path.isfile(out) or open(out).read() != mark
            or os.path.getmtime(out) < max(map(os.path.getmtime, inputs))):
        log("recompiling main.dol to C (a few minutes)")
        run(recomp + [gen, "--names", names] + (["--patches", slug_patches] if slug_patches else []))
        with open(out, "w") as f:
            f.write(mark)
    else:
        log("build/gen is up to date")
    stale = os.path.join(gen, "gen_gecko.c")   # (from builds that compiled codes into the game itself)
    if os.path.isfile(stale):
        os.remove(stale)

    # 8: the codes build (build/gen-gecko -> build/mss-gecko, the Cheats tab's "Play with codes"): the game
    #    again with the codes' instructions compiled in. build/gen-gecko only keeps the files that differ from
    #    build/gen (the rest of the codes build is the game's own objects), so it costs a few files.
    full = os.path.join(build, "gen-gecko-full")
    ggen = os.path.join(build, "gen-gecko")
    if os.path.getsize(patches) if os.path.isfile(patches) else 0:
        both = patches
        if slug_patches:   # the codes build has levels 5 / 6 too
            both = os.path.join(build, "gecko_slugout_patches.txt")
            text = open(patches).read() + open(slug_patches).read()
            if not os.path.isfile(both) or open(both).read() != text:
                with open(both, "w") as f:
                    f.write(text)
        out = os.path.join(full, ".done")
        if (a.force_gen or not os.path.isfile(out) or open(out).read() != mark
                or os.path.getmtime(out) < max(map(os.path.getmtime, inputs + [both]))):
            log("recompiling the codes build")
            run(recomp + [full, "--names", names, "--patches", both])
            with open(out, "w") as f:
                f.write(mark)
        os.makedirs(ggen, exist_ok=True)
        keep = set()
        for fn in sorted(os.listdir(full)):
            if not fn.endswith(".c"):
                continue
            src = open(os.path.join(full, fn)).read()
            mine = os.path.join(gen, fn)
            if fn in ("functab.c", "gen_gecko.c") or not os.path.isfile(mine) or open(mine).read() != src:
                keep.add(fn)
                dst = os.path.join(ggen, fn)
                if not os.path.isfile(dst) or open(dst).read() != src:
                    with open(dst, "w") as f:
                        f.write(src)
        for fn in os.listdir(ggen):
            if fn not in keep:
                os.remove(os.path.join(ggen, fn))
        log(f"codes build: {len(keep)} files differ from the game's")
    else:
        for d in (ggen, full):
            shutil.rmtree(d, ignore_errors=True)
        for exe in ("mss-gecko", "mss-gecko.exe"):
            if os.path.isfile(os.path.join(build, exe)):
                os.remove(os.path.join(build, exe))

    # every host replacement must have found its guest function
    hdr = open(os.path.join(gen, "names.h")).read()
    have = set(re.findall(r"#define (?:FN|DATA)_(\w+) ", hdr))
    need = set()
    for fn in os.listdir(os.path.join(ROOT, "runtime")):
        if fn.endswith(".c"):
            src = open(os.path.join(ROOT, "runtime", fn), encoding="utf-8", errors="replace").read()
            need |= (set(re.findall(r"\bHLE\((\w+)\)", src)) | set(re.findall(r"\bSTUB\((\w+),", src)) |
                     set(re.findall(r"\bFN_(\w+)\(c\)", src)))
    # not separate functions in this build (inlined into their callers), so nothing to replace
    absent = {"name", "EXIProbe", "EXIProbeEx"}
    missing = sorted(n for n in need - absent if n not in have)
    if missing:
        log("warning: no guest function found for " + ", ".join(missing))
    log(f"done: run `make` to build (game files in {disc})")


if __name__ == "__main__":
    main()
