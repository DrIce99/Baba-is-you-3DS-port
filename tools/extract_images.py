#!/usr/bin/env python3
"""Extracts MMF images that are not in Data/ from Assets.dat: the game font (the "Letter" object)
into romfs/Data/Font and a few interface sprites into romfs/Data/UI.

Assets.dat (Chowdren) starts with a table of u32 offsets, one per image. Each image is:
    i16 width, height, hotspot x, hotspot y, action x, action y
    u32 total size, then LZ4 blocks (each with its u32 compressed size, 64 KB of output at most)
    -> width * height RGBA8 pixels, top row first.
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

# (image index, interface sprite name); the three wobble frames are 3 separate images
UI_IMAGES = [
    (593, 'blocked_1'), (603, 'blocked_2'), (606, 'blocked_3'),   # red cross on a blocked rule
]

# Particle objects "effect_<name>": image indices of each animation, read from the object
# constructors in the executable (name string -> constructor -> image loads 0x474680 -> frame
# tables). Animation 0 loops while the particle lives, animation 1 plays once at the end
# (MMF animations 11/12). For smoke and hot, 0 and 1 are two alternative one-shot variants.
# Speeds are in particles3ds.c. Written as UI/effect_<name>_<anim>_<frame>.spr.
EFFECTS = {
    'destroy': [[103, 491, 525, 550]],
    'eat':     [[453, 456, 457, 458, 573]],
    'bling':   [[1297, 1299, 1300, 1298, 1301, 1293]],
    'smoke':   [[701, 702, 703, 704, 705, 706, 402, 778], [15, 23, 25, 27, 30, 37, 402, 778]],
    'hot':     [[532, 548, 799, 800, 801], [791, 793, 799, 800, 801]],
    'glow':    [[298, 570, 575], [576, 580]],
    'win':     [[1304, 1305, 1306], [103, 491, 525, 1308]],
    'bonus':   [[1302, 1303, 1292, 1303], [1303, 1292, 1296]],
    'unlock':  [[4, 978, 1265, 1277], [1292, 1296]],
    'wonder':  [[1468, 1469, 1470], [1468, 1472, 1471, 1473]],
    'tear':    [[802, 804, 805], [804, 1307, 1309, 1310, 1311]],
    'sleep':   [[1280, 1279, 1281], [1283, 1286, 1285]],
}
# Level particles (object "Level_particle", levelparticles() in effects.c): one 3-frame loop per
# MMF direction, chosen by the particle type: 0 bubbles, 1 soot/sparks/dust/snow, 2 clouds,
# 3 smoke, 4 (unused flower), 5 pollen. Written as UI/levelparticle_<dir>_<frame>.spr.
LEVEL_PARTICLES = [
    [443, 515, 451], [1283, 557, 558], [668, 671, 670],
    [1577, 1582, 1578], [1629, 1633, 1634], [1068, 1066, 1069],
]
# Intro and ending objects (sequences3ds.c), from their constructors in the executable:
# name -> list of animations, each a list of frames. Written as UI/<name>_<anim>_<frame>.spr.
SEQUENCE_OBJECTS = {
    # Flower_center: 0 = loop, 1 = appear (MMF anim 3)
    'flower_center': [[1026, 1029, 1030], [1015, 1018, 1020]],
    # Flower_petal (48x24, hotspot at the inner end): 0 loop, 1 appear (3), 2 disappear (12),
    # 3 loop of the open "you" flower (13)
    'flower_petal': [[1007, 1014, 1013], [1019, 1021, 1022, 1023, 1024, 1013],
                     [977, 1009, 1010, 1005, 998, 1004, 1006], [1011, 1017, 995]],
    # "the end": 0 = written (16 frames), 1 = loop (MMF anim 12); back = black panel behind it
    'theend': [[1354, 1351, 1353, 1350, 1347, 1352, 1346, 1345, 1349, 1344, 1315, 1331, 1341,
                1295, 1343, 1282], [1261, 1274, 1282]],
    'theend_back': [[1612, 1615, 1617, 1619, 1618, 1620, 1621, 1622, 1623, 1624, 1625, 1626,
                     1627], [1627, 1364, 1366]],
    'done_blob': [[234]], 'done_subblob': [[1614]], 'sprout': [[569, 1253, 1258]],
}
# Ending_credits: one 96x96 tile per MMF direction (dir = CreditTile.dir in ending.c), 3 frames
ENDING_CREDITS = [
    [1610, 1667, 1668], [1611, 1669, 1653], [1632, 1670, 1671], [1636, 1675, 1673],
    [1635, 1678, 1679], [1682, 1677, 1680], [1638, 1681, 1683], [1639, 1685, 1684],
    [1642, 1688, 1687], [1643, 1689, 1686], [1644, 1692, 1691], [1646, 1718, 1708],
    [1645, 1739, 1690], [1648, 1753, 1740], [1649, 1757, 1737], [1655, 1760, 1758],
    [1641, 1769, 1768], [1647, 1759, 1761], [1651, 1770, 1772], [1762, 1763, 1764],
    [1765, 1766, 1767], [1773, 1774, 1775], [1637, 1661, 1662], [1663, 1771, 1776],
    [1781, 1783, 1784], [1785, 1786, 1782], [1787, 1788, 1779], [1789, 1790, 1791],
    [1792, 1793, 1795],
]
UI_IMAGES += [(k, f'{name}_{a}_{f}')
              for name, anims in SEQUENCE_OBJECTS.items()
              for a, frames in enumerate(anims)
              for f, k in enumerate(frames)]
UI_IMAGES += [(k, f'credit_{d}_{f}')
              for d, frames in enumerate(ENDING_CREDITS)
              for f, k in enumerate(frames)]

# Title screen of the PC version (objects Title_b, Title_a, ... and Title_background, from
# their constructors): shown on the top screen in the menus. Letters 36x120, 3 wobble frames;
# only the first frame of the background (792x432, 2 MB as a texture).
TITLE_LETTERS = {'b': [77, 114, 182], 'a': [211, 581, 582], 'i': [803, 901, 902],
                 's': [906, 908, 909], 'y': [583, 592, 595], 'o': [596, 597, 605],
                 'u': [608, 609, 610]}
UI_IMAGES += [(k, f'title_{c}_{f}') for c, frames in TITLE_LETTERS.items() for f, k in enumerate(frames)]
UI_IMAGES += [(989, 'title_background')]

# Map level icons: object Editor_levelnum, one static 16x16 frame per value; the direction is
# VISUALSTYLE: 0 numbers 00-99 (+ "?" at 100), 1 letters a-z, 2 dots (0-9 = 1-10 dots, 9 = the
# single big dot). Written as UI/levelnum_<style>_<n>.spr.
LEVELNUM = [
    [10, 12, 16, 17, 22, 28, 29, 32, 36, 42, 44, 45, 46, 61, 64, 66, 68, 69, 70, 73, 74, 75, 6, 78,
     80, 84, 92, 93, 98, 100, 102, 106, 110, 111, 118, 128, 133, 137, 142, 148, 149, 152, 155, 157,
     158, 159, 160, 161, 162, 164, 167, 169, 172, 173, 174, 175, 189, 192, 194, 196, 223, 224, 227,
     230, 231, 241, 253, 254, 255, 258, 259, 261, 272, 274, 307, 308, 309, 316, 319, 322, 323, 327,
     329, 330, 335, 343, 345, 346, 347, 352, 382, 391, 393, 394, 395, 397, 398, 400, 401, 450, 461],
    [552, 559, 796, 1034, 1036, 1037, 1123, 1124, 1125, 1126, 31, 62, 65, 67, 2, 81, 79, 82, 83, 86,
     88, 90, 99, 89, 116, 125],
    [462, 463, 464, 465, 466, 470, 471, 76, 501, 502],
]
UI_IMAGES += [(k, f'levelnum_{st}_{n}') for st, frames in enumerate(LEVELNUM) for n, k in enumerate(frames)]

# level transition (MMF objects Transition_blob / Transition_bigblob, dotransition() in effects.c)
UI_IMAGES += [(234, 'transition_blob'), (572, 'transition_bigblob')]
UI_IMAGES += [(k, f'levelparticle_{d}_{f}')
              for d, frames in enumerate(LEVEL_PARTICLES)
              for f, k in enumerate(frames)]
UI_IMAGES += [(k, f'effect_{name}_{a}_{f}')
              for name, anims in EFFECTS.items()
              for a, frames in enumerate(anims)
              for f, k in enumerate(frames)]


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
    # after the 12-byte header: u32 total size (from here), then LZ4 blocks of up to 64 KB of
    # output, each preceded by its u32 compressed size (only big images have more than one)
    p = offsets[k]
    w, h, _hx, _hy, _ax, _ay, total, size = struct.unpack_from('<6h2I', data, p)
    end, q, rgba = p + 12 + total, p + 20, b''
    while True:
        rgba += lz4_block(data[q:q + size])
        q += size
        if q >= end or len(rgba) >= w * h * 4:
            break
        size = struct.unpack_from('<I', data, q)[0]
        q += 4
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
    for k, name in UI_IMAGES:
        w, h, rgba = read_image(data, offsets, k)
        with open(os.path.join(uidir, name + '.spr'), 'wb') as f:
            f.write(make_spr(w, h, rgba))
    print(f'{len(GLYPHS)} glyphs written to {fontdir}, {len(UI_IMAGES)} images to {uidir}')


if __name__ == '__main__':
    main()
