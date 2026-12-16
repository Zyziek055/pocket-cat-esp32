"""Verify flood-fill semantics independently of checked-in artwork/masks."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from generate_sprite_masks import SIZE, is_matte, mask_for


def rgb565(r, g, b):
    return (r << 11) | (g << 5) | b


# A non-matte foreground fills the frame. All eight measured-family variants
# form a connected path from the left border, including a bend.
pixels = [0xFFFF] * (SIZE * SIZE)
variants = [rgb565(r, g, b) for r in (17, 18) for g in (42, 43) for b in (15, 16)]
path = [10 * SIZE + x for x in range(8)] + [y * SIZE + 7 for y in range(11, 16)]
for n, index in enumerate(path):
    pixels[index] = variants[n % len(variants)]
# The same colors enclosed inside the artwork must survive.
enclosed = [40 * SIZE + x for x in range(40, 48)]
for index, color in zip(enclosed, variants):
    pixels[index] = color
# Similar but darker source artwork touching the exterior path must survive.
dark = 11 * SIZE + 3
pixels[dark] = 0x84CF
assert not is_matte(pixels[dark])
mask = mask_for(pixels)
masked = {n for n in range(len(pixels)) if mask[n // 8] & (1 << (n % 8))}
assert masked == set(path), (masked ^ set(path))
assert all(index not in masked for index in enclosed)
assert dark not in masked
print('Sprite matte generator topology/palette tests passed')
