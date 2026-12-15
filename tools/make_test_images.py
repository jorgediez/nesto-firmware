"""Makes the JPEGs the unit tests decode, in tests/images.

    python3 tools/make_test_images.py [DIR]

Run by hand, in the dev container (it has Pillow), when the tests need other
pictures; the results are committed.
"""

from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image


def halves() -> Image.Image:
    """32x16: red on the left, blue on the right."""
    image = Image.new("RGB", (32, 16), (0, 0, 255))
    image.paste((255, 0, 0), (0, 0, 16, 16))
    return image


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "tests/images")
    out.mkdir(parents=True, exist_ok=True)
    halves().save(out / "halves-444.jpg", quality=95, subsampling=0)
    halves().save(out / "halves-420.jpg", quality=95, subsampling=2)
    # Not a whole number of 8x8 blocks either way.
    Image.new("RGB", (21, 13), (0, 200, 0)).save(out / "green-21x13.jpg", quality=95)
    Image.new("L", (8, 8), 128).save(out / "grey.jpg", quality=95)
    halves().save(out / "progressive.jpg", quality=95, progressive=True)
    for path in sorted(out.glob("*.jpg")):
        print(f"{path}: {path.stat().st_size} bytes")


if __name__ == "__main__":
    main()
