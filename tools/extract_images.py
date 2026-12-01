#!/usr/bin/env python3
"""Extracts MMF images that are not in Data/ from Assets.dat: the game font (the "Letter" object)
into romfs/Data/Font and a few interface sprites into romfs/Data/UI.

Assets.dat (Chowdren) starts with a table of u32 offsets, one per image. Each image is:
    i16 width, height, hotspot x, hotspot y, action x, action y
    u32 decompressed size? (unused), u32 compressed size
    LZ4 block -> width * height RGBA8 pixels, top row first.
The glyphs are not contiguous (the images are interleaved with other objects), so the indices
below were identified by looking at them. They are 8x24 white letters (7x13 visible, hotspot in
the centre) plus five coloured 14x24 icons used by the save-slot labels.

Font: romfs/Data/Font/<code>.spr, <code> = two hex digits of the Latin-1 character
(41.spr = 'A'), in the same SPR1 format as the other sprites (8x8 Morton tiles, top row first,
image in the top-left corner of the power-of-two texture, ABGR, zlib). Only uppercase exists: the renderer maps lowercase onto it.

UI: romfs/Data/UI/<name>.spr (see UI_IMAGES).

    python tools/extract_images.py <game folder>/Assets.dat [romfs/Data]
"""
import os
import struct
import sys
import zlib

IMAGE_TABLE = 3728      # offset of the image offset table
IMAGE_COUNT = 1864      # the sound table follows it

# image index -> Latin-1 character
GLYPHS = {
    445: 'A', 1488: 'B', 1490: 'C', 1491: 'D', 18: 'E', 403: 'F', 404: 'G', 141: 'H', 109: 'I',
    405: 'J', 1438: 'K', 407: 'L', 409: 'M', 408: 'N', 410: 'O', 411: 'P', 412: 'Q', 413: 'R',
    414: 'S', 415: 'T', 416: 'U', 417: 'V', 418: 'W', 419: 'X', 420: 'Y', 421: 'Z',
    422: '0', 423: '1', 424: '2', 425: '3', 427: '4', 428: '5', 429: '6', 430: '7', 431: '8',
    432: '9',
    433: '.', 437: ',', 439: ':', 435: '?', 436: '!', 438: "'", 434: '-', 41: '_', 601: '&',
    637: '(', 713: ')', 639: '/', 1605: '+', 226: '<', 50: '>',
    602: '\xc4', 627: '\xd6', 692: '\xcb', 1518: '\xc6', 1072: '\x8a',   # Ä Ö Ë Æ Š (cp1252)
    # icons of the save-slot labels (menudata.c: slot_label)
    1613: '\xa3',   # £ clock: play time
    1616: '@',      # pink flower: prizes
    1608: '\xa4',   # ¤ yellow tree: cleared maps (assumed)
    1672: '{',      # flag: game finished (assumed)
    1830: '}',      # Baba: everything done (assumed)
}

# image index -> interface sprite (the three wobble frames are 3 separate images)
UI_IMAGES = {
    593: 'blocked_1', 603: 'blocked_2', 606: 'blocked_3',    # red cross on words of a blocked rule
}


def lz4_block(src):
    out = bytearray()
    i = 0
    while i < len(src):
        token = src[i]; i += 1
        n = token >> 4
        if n == 15:
            while True:
                b = src[i]; i += 1; n += b
                if b != 255:
                    break
        out += src[i:i + n]; i += n
        if i >= len(src):
            break
        off = src[i] | (src[i + 1] << 8); i += 2
        m = token & 15
        if m == 15:
            while True:
                b = src[i]; i += 1; m += b
                if b != 255:
                    break
        for _ in range(m + 4):
            out.append(out[-off])
    return bytes(out)


def read_image(data, offsets, k):
    p = offsets[k]
    w, h, _hx, _hy, _ax, _ay, _usize, csize = struct.unpack_from('<6h2I', data, p)
    rgba = lz4_block(data[p + 20:p + 20 + csize])
    if len(rgba) != w * h * 4:
        raise ValueError(f'image {k}: {len(rgba)} bytes, expected {w * h * 4}')
    return w, h, rgba


def morton(x, y):
    r = 0
    for i in range(3):
        r |= ((x >> i) & 1) << (2 * i) | ((y >> i) & 1) << (2 * i + 1)
    return r


def pow2(n):
    p = 8
    while p < n:
        p *= 2
    return p


def make_spr(w, h, rgba):
    tw, th = pow2(w), pow2(h)
    tex = bytearray(tw * th * 4)
    for y in range(h):                      # top row first, image in the top-left corner
        for x in range(w):
            r, g, b, a = rgba[(y * w + x) * 4:(y * w + x) * 4 + 4]
            t = (y // 8) * (tw // 8) + x // 8
            i = (t * 64 + morton(x % 8, y % 8)) * 4
            tex[i:i + 4] = bytes((a, b, g, r))
    comp = zlib.compress(bytes(tex), 9)
    return b'SPR1' + struct.pack('<HHHHBxxxI', w, h, tw, th, 0, len(comp)) + comp


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    data = open(sys.argv[1], 'rb').read()
    datadir = sys.argv[2] if len(sys.argv) > 2 else os.path.join('romfs', 'Data')
    fontdir, uidir = os.path.join(datadir, 'Font'), os.path.join(datadir, 'UI')
    os.makedirs(fontdir, exist_ok=True)
    os.makedirs(uidir, exist_ok=True)
    offsets = struct.unpack_from(f'<{IMAGE_COUNT}I', data, IMAGE_TABLE)
    if offsets[0] != 12200 or any(a >= b for a, b in zip(offsets, offsets[1:])):
        sys.exit('unexpected image table: different Assets.dat version (indices would be wrong)')
    for k, ch in sorted(GLYPHS.items(), key=lambda kv: kv[1]):
        w, h, rgba = read_image(data, offsets, k)
        with open(os.path.join(fontdir, f'{ord(ch):02x}.spr'), 'wb') as f:
            f.write(make_spr(w, h, rgba))
    for k, name in UI_IMAGES.items():
        w, h, rgba = read_image(data, offsets, k)
        with open(os.path.join(uidir, name + '.spr'), 'wb') as f:
            f.write(make_spr(w, h, rgba))
    print(f'{len(GLYPHS)} glyphs written to {fontdir}, {len(UI_IMAGES)} images to {uidir}')


if __name__ == '__main__':
    main()
