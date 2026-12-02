#!/usr/bin/env python3
"""Builds the HOME menu banner for the CIA (make cia) from the game's own title images.

    python tools/make_banner.py <game folder>/Assets.dat

Writes cia/banner.png (256x128: the title scene of the PC version with "BABA IS YOU" on it)
and cia/banner.wav (1 s of silence: bannertool requires a sound, at most 3 s). Both come from
the game's data, so they are not committed (.gitignore). Needs Pillow (pip install pillow).
"""
import os
import struct
import sys
import wave

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract_images as ei  # noqa: E402  (read_image, IMAGE_TABLE, IMAGE_COUNT, TITLE_LETTERS)


def image(data, offsets, k):
    w, h, rgba = ei.read_image(data, offsets, k)
    return Image.frombytes('RGBA', (w, h), rgba)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    data = open(sys.argv[1], 'rb').read()
    offsets = struct.unpack_from(f'<{ei.IMAGE_COUNT}I', data, ei.IMAGE_TABLE)
    os.makedirs('cia', exist_ok=True)

    # background: the title scene (792x432) scaled to cover 256x128, slightly darkened
    bg = image(data, offsets, 989)
    k = max(256 / bg.width, 128 / bg.height)
    bg = bg.resize((round(bg.width * k), round(bg.height * k)), Image.NEAREST)
    left, top = (bg.width - 256) // 2, (bg.height - 128) // 2
    banner = bg.crop((left, top, left + 256, top + 128)).convert('RGBA')
    banner = Image.alpha_composite(banner, Image.new('RGBA', banner.size, (0, 0, 0, 90)))

    # "BABA IS YOU": the 36x120 title letters at 0.5x, pink / white / pink as in the menus
    pink, white = (217, 57, 106, 255), (255, 255, 255, 255)
    word, adv, gap, scale = 'baba is you', 17, 10, 0.5
    x = (256 - (9 * adv + 2 * gap)) // 2
    for i, c in enumerate(word):
        if c == ' ':
            x += gap
            continue
        letter = image(data, offsets, ei.TITLE_LETTERS[c][0])
        letter = letter.resize((round(letter.width * scale), round(letter.height * scale)), Image.NEAREST)
        colour = white if 5 <= i <= 6 else pink
        tinted = Image.new('RGBA', letter.size, colour)
        tinted.putalpha(letter.getchannel('A'))
        banner.alpha_composite(tinted, (x + (adv - letter.width) // 2, (128 - letter.height) // 2))
        x += adv
    banner.convert('RGB').save(os.path.join('cia', 'banner.png'))

    with wave.open(os.path.join('cia', 'banner.wav'), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(22050)
        w.writeframes(b'\0\0' * 22050)
    print('cia/banner.png and cia/banner.wav written')


if __name__ == '__main__':
    main()
