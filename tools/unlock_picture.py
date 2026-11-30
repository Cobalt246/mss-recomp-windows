"""The "Unlock everything" save's built-in file picture (the drawing on the file select screen).

    python tools/unlock_picture.py image.png [--dither]   writes runtime/unlock_picture.h (+ a preview PNG next to it)
    python tools/unlock_picture.py --none                 no built-in picture (the save keeps its own)

The image is scaled to fill 256 x 256 (centred, the overflow cropped) and matched to the game's 16 drawing
colours, the same way as the launcher's "Save file picture..." (needs Pillow: pip install pillow). Rebuild
afterwards (make, or build-windows.bat)."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'runtime', 'unlock_picture.h')
PAL = [0x0020, 0x8C71, 0xEDF1, 0x6960, 0xB020, 0xDB21, 0xE700, 0x1CA0,
       0x12E0, 0x35B1, 0x051B, 0x0234, 0x286E, 0x894F, 0xE435, 0xEF7E]
W = H = 256


def rgb(v):
    return ((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)


def convert(path, dither):
    from PIL import Image
    src = Image.open(path).convert('RGBA')
    s = max(W / src.width, H / src.height)
    sw, sh = max(1, round(src.width * s)), max(1, round(src.height * s))
    src = src.resize((sw, sh), Image.LANCZOS)
    img = Image.new('RGBA', (W, H), (255, 255, 255, 255))   # transparent parts: white
    img.alpha_composite(src, ((W - sw) // 2, (H - sh) // 2))
    px = img.convert('RGB').load()
    err = [[list(px[x, y]) for x in range(W)] for y in range(H)]
    pal = [rgb(v) for v in PAL]
    idx = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            r, g, b = err[y][x]
            best = min(range(16), key=lambda i: (r - pal[i][0]) ** 2 * 0.3 + (g - pal[i][1]) ** 2 * 0.59 + (b - pal[i][2]) ** 2 * 0.11)
            idx[y][x] = best
            if not dither:
                continue
            e = [r - pal[best][0], g - pal[best][1], b - pal[best][2]]   # Floyd-Steinberg
            for dx, dy, w in ((1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)):
                if 0 <= x + dx < W and y + dy < H:
                    for k in range(3):
                        err[y + dy][x + dx][k] += e[k] * w / 16
    return idx


def main():
    args = sys.argv[1:]
    if args == ['--none']:
        open(OUT, 'w', newline='\n').write('/* the "Unlock everything" save\'s file picture: none (tools/unlock_picture.py) */\n'
                                           '#define UNLOCK_PICTURE 0\n')
        print('no built-in picture')
        return
    if not args or args[0].startswith('-'):
        print(__doc__)
        sys.exit(1)
    idx = convert(args[0], '--dither' in args)
    data = bytearray()
    for by in range(0, H, 8):
        for bx in range(0, W, 8):
            for y in range(8):
                for x in range(0, 8, 2):
                    data.append(idx[by + y][bx + x] << 4 | idx[by + y][bx + x + 1])
    lines = ['/* the "Unlock everything" save\'s file picture, made by tools/unlock_picture.py from %s: a 256 x 256'
             % os.path.basename(args[0]),
             ' * C4 image (8 x 8 tiles) in the drawing palette, as in the picture files (see unlock.c) */',
             '#define UNLOCK_PICTURE 1',
             'static const unsigned char UNLOCK_PICTURE_PIXELS[0x8000] = {']
    for i in range(0, len(data), 32):
        lines.append('    ' + ','.join('0x%02X' % b for b in data[i:i + 32]) + ',')
    lines.append('};')
    open(OUT, 'w', newline='\n').write('\n'.join(lines) + '\n')
    from PIL import Image
    prev = Image.new('RGB', (W, H))
    pal = [rgb(v) for v in PAL]
    for y in range(H):
        for x in range(W):
            prev.putpixel((x, y), pal[idx[y][x]])
    pp = os.path.splitext(args[0])[0] + '.unlock-preview.png'
    prev.save(pp)
    print('wrote', os.path.normpath(OUT), 'and', pp)


main()
