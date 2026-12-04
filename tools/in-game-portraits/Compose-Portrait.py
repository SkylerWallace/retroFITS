"""Combine a 2x main-camera color and depth capture in Blender background mode."""

import argparse
from pathlib import Path
import sys

import bpy
import numpy as np


def read_image(path):
    image = bpy.data.images.load(str(path.resolve()), check_existing=False)
    try:
        width, height = image.size
        data = np.empty(width * height * 4, dtype=np.float32)
        image.pixels.foreach_get(data)
        return data.reshape(height, width, 4)
    finally:
        bpy.data.images.remove(image)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--left", type=int, default=1536)
    parser.add_argument("--top", type=int, default=220)
    parser.add_argument("--size", type=int, default=2048)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    color = read_image(args.capture / "cover-portrait.png")
    depth = read_image(args.capture / "beachbabes-depth.hdr")[:, :, 0]
    if color.shape[:2] != depth.shape:
        raise ValueError("Color and depth dimensions differ")
    height, width = depth.shape
    size = args.size
    if (size <= 0 or size % 2 or min(args.left, args.top) < 0
            or args.left + size > width or args.top + size > height):
        raise ValueError("The crop must have an even size and fit inside the capture")
    bottom = height - args.top
    rows = slice(bottom - size, bottom)
    cols = slice(args.left, args.left + size)
    distance = depth[rows, cols]
    silhouette = np.isfinite(distance) & (distance > 150) & (distance < 550)
    if not silhouette.any():
        raise ValueError("The depth pass has no subject in the portrait distance range")
    rgb = color[rows, cols, :3] * silhouette[:, :, None]
    half = size // 2
    rgb = rgb.reshape(half, 2, half, 2, 3).mean(axis=(1, 3))
    alpha = silhouette.reshape(half, 2, half, 2).mean(axis=(1, 3)).astype(np.float32)
    alpha = alpha[:, :, None]
    np.divide(rgb, alpha, out=rgb, where=alpha > 0)
    rgba = np.concatenate((rgb, alpha), axis=2)

    image = bpy.data.images.new("retroFITS portrait", half, half, alpha=True)
    try:
        image.pixels.foreach_set(rgba.ravel())
        image.filepath_raw = str((args.capture / "portrait.png").resolve())
        image.file_format = "PNG"
        image.save()
    finally:
        bpy.data.images.remove(image)


if __name__ == "__main__":
    main()
