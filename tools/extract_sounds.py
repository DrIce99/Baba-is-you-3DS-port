#!/usr/bin/env python3
"""Extracts the sound effects of your own copy of Baba Is You from Assets.dat.

    python tools/extract_sounds.py <path>/Assets.dat [--named-only]

The game has no Data/Sounds folder: its 153 effects are Ogg Vorbis streams inside Assets.dat,
addressed by number (the asset file has no names). Each record is u32 type (2 = sound),
u32 size, then the .ogg data; a table of u32 offsets to the records lists them in order.
The table is located automatically, so no offsets are hard-coded.

Output: romfs/Data/Sounds/<name>.ogg, played directly by the game (audio3ds.c decodes them with
Tremor on first use). No ffmpeg needed.

Names: MF_playsound("pop3") needs the real names. The executable has no name strings: it maps
names to ids with a gperf perfect hash. tools/sound_names.txt ("<id> <name>" per line) was derived
from it and is used by default; ids without a name are written as sound_NNN.ogg.

The extracted files are game data: they are in .gitignore and must never be distributed.
"""
import argparse
import os
import struct
import sys

SOUND_TYPE = 2


def find_streams(b):
    """Offsets of the records (type/size header) of all Ogg streams, in file order."""
    recs = []
    i = b.find(b'OggS')
    while i >= 0:
        if b[i + 5] & 2 and i >= 8 and struct.unpack_from('<I', b, i - 8)[0] == SOUND_TYPE:   # BOS page
            recs.append(i - 8)
        i = b.find(b'OggS', i + 1)
    return recs


def find_table(b, recs):
    """The u32 table listing the sound records: located by the offset of the first record."""
    start = b.find(struct.pack('<I', recs[0]))
    while start >= 0:
        n = 0
        while start + 4 * (n + 1) <= len(b):
            off = struct.unpack_from('<I', b, start + 4 * n)[0]
            if off + 12 > len(b) or b[off + 8:off + 12] != b'OggS' or \
                    struct.unpack_from('<I', b, off)[0] != SOUND_TYPE:
                break
            n += 1
        if n >= len(recs) * 0.9:
            return [struct.unpack_from('<I', b, start + 4 * k)[0] for k in range(n)]
        start = b.find(struct.pack('<I', recs[0]), start + 1)
    return recs                                    # no table: file order


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('assets', help='Assets.dat of your Baba Is You installation')
    ap.add_argument('--names', default=os.path.join(here, 'sound_names.txt'),
                    help='"<id> <name>" per line (default: tools/sound_names.txt)')
    ap.add_argument('--out', default=os.path.join(here, '..', 'romfs', 'Data', 'Sounds'))
    ap.add_argument('--named-only', action='store_true',
                    help='skip sounds without a name (the game cannot request them); smaller romfs')
    a = ap.parse_args()

    b = open(a.assets, 'rb').read()
    recs = find_streams(b)
    if not recs:
        sys.exit(f'{a.assets}: no Ogg sound streams found')
    table = find_table(b, recs)

    names = {}
    if a.names:                                    # lines "<id> <name>", '#' comments
        for line in open(a.names, encoding='utf-8'):
            line = line.split('#', 1)[0].split()
            if len(line) == 2 and line[0].isdigit():
                names[int(line[0])] = line[1]
        print(f'{len(names)} names for {len(table)} sounds; the others keep a numbered name')

    os.makedirs(a.out, exist_ok=True)
    total = written = 0
    for k, off in enumerate(table):
        size = struct.unpack_from('<I', b, off + 4)[0]
        if a.named_only and k not in names:
            continue
        name = names.get(k, f'sound_{k:03d}')
        with open(os.path.join(a.out, name + '.ogg'), 'wb') as f:
            f.write(b[off + 8:off + 8 + size])
        total += size
        written += 1
    print(f'{written} of {len(table)} sounds, {total / 1e6:.1f} MB -> {os.path.normpath(a.out)}')


if __name__ == '__main__':
    main()
