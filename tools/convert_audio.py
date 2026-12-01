#!/usr/bin/env python3
"""Converts the audio of your own copy of Baba Is You for the 3DS port.

    python tools/convert_audio.py "<game folder>/Data"

Input:  <Data>/Sounds/*  and  <Data>/Music/*   (any format ffmpeg reads: .ogg, .wav, ...)
Output: romfs/Data/Sounds/<name>.pcm   sound effects, PCM 16 bit (header "SND1", see audio3ds.c)
        romfs/Data/Music/<name>.ogg    music, re-encoded OGG Vorbis (streamed with Tremor)

Requires ffmpeg on the PATH (with libvorbis, as in the usual Windows/Linux builds).
The converted files are game data: they are in .gitignore and must never be distributed.

Defaults favour size and Old 3DS CPU time: effects mono 22050 Hz, music mono 32000 Hz at
Vorbis quality 2. Use --stereo-music / --music-rate / --music-quality to trade size for quality.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys

AUDIO_EXT = ('.ogg', '.wav', '.mp3', '.flac')


def ffmpeg(args):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-y'] + args, capture_output=True)
    if r.returncode != 0:
        raise RuntimeError(r.stderr.decode(errors='replace').strip())
    return r.stdout


def sources(folder):
    if not os.path.isdir(folder):
        return []
    return sorted(f for f in os.listdir(folder)
                  if f.lower().endswith(AUDIO_EXT) and not f.endswith('.tmp.ogg'))


def original_rate(path):
    """Sample rate of the source file (Vorbis header or WAV), 0 if unknown.
    Stored in the .pcm header: MF_playsound_freq(name, hz) plays at hz / original rate."""
    try:
        with open(path, 'rb') as f:
            head = f.read(4096)
        i = head.find(b'\x01vorbis')
        if i >= 0:
            return struct.unpack_from('<I', head, i + 12)[0]
        if head[:4] == b'RIFF' and head[8:12] == b'WAVE':
            return struct.unpack_from('<I', head, 24)[0]
    except OSError:
        pass
    return 0


def convert_sounds(src, dst, rate):
    os.makedirs(dst, exist_ok=True)
    total = 0
    files = sources(src)
    for f in files:
        name = os.path.splitext(f)[0]
        orig = original_rate(os.path.join(src, f))
        pcm = ffmpeg(['-i', os.path.join(src, f), '-ac', '1', '-ar', str(rate), '-f', 's16le', '-'])
        frames = len(pcm) // 2
        with open(os.path.join(dst, name + '.pcm'), 'wb') as out:
            out.write(b'SND1' + struct.pack('<IHHI', rate, 1, orig if orig < 65536 else 0, frames))
            out.write(pcm[:frames * 2])
        total += 16 + frames * 2
    return len(files), total


def convert_music(src, dst, rate, channels, quality):
    os.makedirs(dst, exist_ok=True)
    total = 0
    files = sources(src)
    for f in files:
        name = os.path.splitext(f)[0]
        out = os.path.join(dst, name + '.ogg')
        # always via a temporary file: source and destination can be the same folder
        # (original .ogg files copied straight into romfs/Data/Music are converted in place)
        tmp = out + '.tmp.ogg'
        ffmpeg(['-i', os.path.join(src, f), '-vn', '-ac', str(channels), '-ar', str(rate),
                '-c:a', 'libvorbis', '-q:a', str(quality), tmp])
        os.replace(tmp, out)
        total += os.path.getsize(out)
    return len(files), total


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('data', help='the Data folder of your Baba Is You installation')
    ap.add_argument('--out', default=os.path.join(here, '..', 'romfs', 'Data'), help='romfs Data folder')
    ap.add_argument('--sound-rate', type=int, default=22050)
    ap.add_argument('--music-rate', type=int, default=32000)
    ap.add_argument('--music-quality', type=float, default=2, help='Vorbis -q, 0 (small) .. 10')
    ap.add_argument('--stereo-music', action='store_true')
    a = ap.parse_args()

    if not shutil.which('ffmpeg'):
        sys.exit('ffmpeg not found: install it and add it to the PATH')
    if not os.path.isdir(os.path.join(a.data, 'Sounds')) and not os.path.isdir(os.path.join(a.data, 'Music')):
        sys.exit(f'{a.data}: no Sounds/ or Music/ folder (pass the game\'s Data folder)')

    n, size = convert_sounds(os.path.join(a.data, 'Sounds'), os.path.join(a.out, 'Sounds'), a.sound_rate)
    print(f'Sounds: {n} files, {size / 1e6:.1f} MB')
    n, size = convert_music(os.path.join(a.data, 'Music'), os.path.join(a.out, 'Music'),
                            a.music_rate, 2 if a.stereo_music else 1, a.music_quality)
    print(f'Music:  {n} files, {size / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
