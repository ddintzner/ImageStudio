#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Makes a photo-like JPG for the speed test's photo steps when the real test
# photo is not available (it is a copyrighted film still, so it is never in
# this public repository). Same size as the real one: soft colour fields,
# hard-edged objects, fine grain and JPEG compression, so filters and layer
# effects get photo-like pixels to chew on. Always the same image (fixed seed).
#
# Needs numpy and Pillow.   make_photo.py out.jpg [--width 6999 --height 1732]

import argparse

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def smooth_noise(rng, w, h, cells_x, cells_y):
    grid = rng.random((cells_y + 1, cells_x + 1, 3)).astype(np.float32)
    img = Image.fromarray((grid * 255).astype(np.uint8), "RGB")
    return np.asarray(img.resize((w, h), Image.BICUBIC), dtype=np.float32) / 255.0


def make(path, w, h, seed=2024):
    rng = np.random.default_rng(seed)
    # colour fields at a few scales, like out-of-focus backgrounds
    base = (0.55 * smooth_noise(rng, w, h, 6, 2) + 0.3 * smooth_noise(rng, w, h, 24, 6)
            + 0.15 * smooth_noise(rng, w, h, 96, 24))
    img = Image.fromarray(np.clip(base * 255, 0, 255).astype(np.uint8), "RGB")

    # hard-edged objects with shading, like props and figures
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    for _ in range(80):
        cx, cy = rng.integers(0, w), rng.integers(0, h)
        rx, ry = rng.integers(20, h // 3), rng.integers(20, h // 3)
        col = tuple(int(c) for c in rng.integers(0, 256, 3)) + (int(rng.integers(160, 256)),)
        box = [cx - rx, cy - ry, cx + rx, cy + ry]
        if rng.random() < 0.5:
            draw.ellipse(box, fill=col)
        else:
            draw.rounded_rectangle(box, radius=int(min(rx, ry) // 3), fill=col)
    layer = layer.filter(ImageFilter.GaussianBlur(1.2))
    img.paste(layer, (0, 0), layer)

    # lighting falloff and texture, then grain
    arr = np.asarray(img, dtype=np.float32) / 255.0
    light = smooth_noise(rng, w, h, 3, 1)[..., :1] * 0.5 + 0.7
    texture = smooth_noise(rng, w, h, w // 6, h // 6)[..., :1] - 0.5
    arr = arr * light + texture * 0.12
    arr += rng.normal(0, 0.015, (h, w, 1)).astype(np.float32)
    out = Image.fromarray(np.clip(arr * 255, 0, 255).astype(np.uint8), "RGB")
    out.save(path, "JPEG", quality=92)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--width", type=int, default=6999)
    ap.add_argument("--height", type=int, default=1732)
    args = ap.parse_args()
    make(args.out, args.width, args.height)


if __name__ == "__main__":
    main()
