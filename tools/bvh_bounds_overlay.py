#!/usr/bin/env python3
"""Overlay BVH collision edges on a radar map PNG using explicit world bounds.

Draws every wall edge (XZ, edges <= 20 m) in red exactly where the radar
projects world coordinates onto the image. If the red geometry does not sit on
the drawn roads/buildings, the bounds in `CalibrateBoundsForMap()` (or the
profile's saved bounds) are wrong for that PNG -> every marker, including the
local player arrow, is shifted.

Usage:
    python bvh_bounds_overlay.py <city_colliders.bvh> <map.png> <out.png> \
        <minX> <maxX> <minZ> <maxZ>
"""
import struct
import sys

from PIL import Image, ImageDraw


def load_triangles(path):
    with open(path, "rb") as f:
        if f.read(4) != b"BVH1":
            raise SystemExit(f"Bad magic in {path}")
        num_nodes, num_tris = struct.unpack("<II", f.read(8))
        f.seek(12 + num_nodes * 32)
        tris = []
        for _ in range(num_tris):
            data = f.read(36)
            if len(data) < 36:
                break
            v = struct.unpack("<9f", data)
            tris.append(((v[0], v[1], v[2]), (v[3], v[4], v[5]), (v[6], v[7], v[8])))
    return tris


def main():
    if len(sys.argv) != 8:
        print(__doc__)
        sys.exit(1)
    bvh_path, map_path, out_path = sys.argv[1:4]
    xmin, xmax, zmin, zmax = (float(v) for v in sys.argv[4:8])
    span_x, span_z = xmax - xmin, zmax - zmin
    if span_x <= 0 or span_z <= 0:
        raise SystemExit("Degenerate bounds")

    tris = load_triangles(bvh_path)
    img = Image.open(map_path).convert("RGB")
    width, height = img.size
    draw = ImageDraw.Draw(img)
    print(f"map {width}x{height} bounds X[{xmin},{xmax}] Z[{zmin},{zmax}]")

    def px(x, z):
        return ((x - xmin) / span_x * width, (zmax - z) / span_z * height)

    drawn = 0
    for a, b, c in tris:
        if not (xmin <= a[0] <= xmax and zmin <= a[2] <= zmax):
            continue
        for p, q in ((a, b), (b, c), (c, a)):
            dx, dz = p[0] - q[0], p[2] - q[2]
            if dx * dx + dz * dz > 400.0:
                continue
            draw.line([px(p[0], p[2]), px(q[0], q[2])], fill=(255, 0, 0), width=2)
        drawn += 1
    img.save(out_path)
    print(f"drew {drawn} triangles -> {out_path}")


if __name__ == "__main__":
    main()
