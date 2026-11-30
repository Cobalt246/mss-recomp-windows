"""The "Unlock everything" save's built-in file pictures (the drawings on the file select screen).

    python tools/unlock_picture.py file1.png file2.png file3.png [--dither]
        writes runtime/unlock_picture.h (+ a preview PNG next to each image); "-" for a file keeps
        that file's own picture; "image.png@dither" dithers just that one (--dither: all of them)
    python tools/unlock_picture.py --none    no built-in pictures (the files keep their own)

Each image is scaled to fill 256 x 256 (centred, the overflow cropped) and matched to the game's 16
drawing colours, the same way as the launcher's "Save file picture..." (needs Pillow: pip install
pillow). Rebuild afterwards (make, or build-windows.bat)."""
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


def preview(idx, path):
    from PIL import Image
    pal = [rgb(v) for v in PAL]
    prev = Image.new('RGB', (W, H))
    for y in range(H):
        for x in range(W):
            prev.putpixel((x, y), pal[idx[y][x]])
    pp = os.path.splitext(path)[0] + '.unlock-preview.png'
    prev.save(pp)
    return pp


def main():
    args = sys.argv[1:]
    dither = '--dither' in args
    images = [a for a in args if a != '--dither']
    if args == ['--none']:
        images = []
    elif not 1 <= len(images) <= 3 or any(a.startswith('--') for a in images):
        print(__doc__)
        sys.exit(1)
    images += ['-'] * (3 - len(images))
    lines = ['/* the "Unlock everything" save\'s file pictures, made by tools/unlock_picture.py: 256 x 256 C4 images',
             ' * (8 x 8 tiles) in the drawing palette, as in the picture files (see unlock.c) */']
    for n, path in enumerate(images, 1):
        if path == '-':
            lines.append('#define UNLOCK_PICTURE_FILE%d 0   /* none: the file keeps its own */' % n)
            continue
        one = path.endswith('@dither')
        if one:
            path = path[:-len('@dither')]
        idx = convert(path, dither or one)
        data = bytearray()
        for by in range(0, H, 8):
            for bx in range(0, W, 8):
                for y in range(8):
                    for x in range(0, 8, 2):
                        data.append(idx[by + y][bx + x] << 4 | idx[by + y][bx + x + 1])
        lines.append('#define UNLOCK_PICTURE_FILE%d 1   /* from %s%s */' % (n, os.path.basename(path), ', dithered' if dither or one else ''))
        lines.append('static const unsigned char UNLOCK_PICTURE_FILE%d_PIXELS[0x8000] = {' % n)
        for i in range(0, len(data), 32):
            lines.append('    ' + ','.join('0x%02X' % b for b in data[i:i + 32]) + ',')
        lines.append('};')
        print('File %d: %s (preview: %s)' % (n, path, preview(idx, path)))
    open(OUT, 'w', newline='\n').write('\n'.join(lines) + '\n')
    print('wrote', os.path.normpath(OUT))


main()
