#!/usr/bin/env python3
"""
Q-Watch v2 .anim Colorizer (tools/mochi_colorizer.py)
====================================================
Upgrades 1-bit 128x64 QANM v1 animations in data/mochi/, data/anim/, and data/boot/
to vibrant 16-color 120x68 QANC v2 INDEXED4 assets (pixel-doubled to 240x135 IPS).

Features:
- Per-frame polarity fix: auto-inverts inverted white-background frames (>52% lit).
- Blank-frame pruning: removes completely empty 0% flicker frames.
- Delay tuning: smooths overly slow clips (e.g. hello.anim 360ms -> 110ms).
- Multi-layer semantic colorizer: radial visor backdrop + rounded visor bezel +
  soft multi-stop glow halo + gradient sprite shading + semantic mood accents.
"""

import glob
import math
import os
import struct
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(SCRIPT_DIR)
sys.path.insert(0, SCRIPT_DIR)

import anim_packer as ap  # noqa: E402

TARGET_W = 120
TARGET_H = 68

# Mood / asset palettes: each defines 16 RGB colors:
# [0] bg_outer, [1] bg_mid, [2] bg_inner,
# [3] visor_rim, [4] visor_glint,
# [5] halo_dim, [6] halo_mid, [7] halo_bright,
# [8] core_hi (white/cream), [9] primary, [10] primary_shade, [11] secondary_accent,
# [12] cheek_pink, [13] gold_star, [14] sky_cyan, [15] crimson
PALETTES = {
    "cute": [
        (6, 9, 20), (11, 16, 34), (16, 24, 48),
        (56, 82, 128), (110, 152, 210),
        (20, 56, 88), (32, 118, 168), (64, 184, 232),
        (255, 252, 250), (110, 244, 255), (56, 178, 224), (130, 248, 196),
        (255, 130, 186), (255, 222, 110), (92, 208, 255), (255, 96, 132),
    ],
    "love": [
        (16, 7, 24), (28, 12, 40), (42, 18, 56),
        (120, 52, 98), (190, 92, 148),
        (78, 22, 62), (148, 36, 98), (220, 68, 138),
        (255, 246, 252), (255, 116, 176), (220, 60, 120), (255, 178, 214),
        (255, 146, 198), (255, 218, 118), (132, 218, 255), (255, 58, 98),
    ],
    "angry": [
        (18, 6, 10), (30, 10, 16), (44, 14, 22),
        (128, 44, 52), (196, 76, 82),
        (82, 18, 24), (156, 36, 44), (228, 64, 68),
        (255, 244, 236), (255, 108, 86), (214, 54, 58), (255, 184, 72),
        (255, 120, 128), (255, 214, 72), (255, 148, 84), (255, 42, 64),
    ],
    "sleepy": [
        (6, 8, 24), (11, 14, 40), (18, 22, 58),
        (56, 74, 136), (104, 134, 206),
        (28, 42, 94), (56, 86, 168), (104, 148, 224),
        (238, 242, 255), (156, 188, 255), (102, 134, 216), (196, 162, 255),
        (220, 152, 210), (255, 226, 128), (124, 214, 255), (176, 132, 248),
    ],
    "crying": [
        (6, 12, 26), (10, 20, 42), (16, 30, 58),
        (52, 92, 148), (98, 158, 224),
        (20, 64, 118), (38, 126, 204), (80, 186, 255),
        (244, 252, 255), (128, 220, 255), (68, 166, 238), (96, 238, 236),
        (255, 148, 188), (255, 224, 132), (64, 212, 255), (120, 156, 255),
    ],
    "gundam": [
        (8, 12, 24), (14, 20, 38), (22, 30, 56),
        (168, 182, 204), (228, 238, 252),
        (24, 72, 132), (40, 132, 214), (78, 204, 255),
        (252, 254, 255), (96, 232, 255), (42, 156, 232), (96, 255, 168),
        (245, 92, 108), (255, 212, 56), (0, 224, 255), (236, 48, 68),
    ],
    "dizzy": [
        (12, 10, 28), (20, 16, 46), (30, 24, 66),
        (96, 78, 158), (156, 132, 224),
        (48, 42, 112), (96, 86, 188), (164, 144, 246),
        (255, 250, 240), (196, 164, 255), (132, 104, 220), (112, 242, 224),
        (255, 150, 202), (255, 222, 68), (108, 224, 255), (255, 112, 156),
    ],
    "sushi": [
        (12, 14, 22), (20, 22, 36), (30, 32, 50),
        (82, 116, 136), (132, 174, 198),
        (36, 68, 86), (68, 132, 156), (128, 204, 216),
        (254, 252, 246), (255, 148, 96), (232, 92, 64), (88, 218, 148),
        (255, 158, 178), (255, 224, 108), (124, 224, 255), (238, 72, 76),
    ],
    "tac_green": [
        (4, 10, 8), (6, 18, 14), (10, 28, 20),
        (32, 112, 72), (64, 188, 120),
        (14, 68, 40), (24, 138, 76), (48, 212, 118),
        (220, 255, 232), (82, 255, 148), (38, 192, 98), (0, 232, 220),
        (255, 196, 72), (164, 255, 112), (72, 228, 255), (255, 76, 92),
    ],
    "tac_cyan": [
        (4, 9, 18), (8, 16, 30), (12, 24, 46),
        (36, 96, 138), (72, 168, 224),
        (14, 58, 92), (28, 124, 186), (62, 196, 248),
        (236, 252, 255), (72, 240, 255), (32, 168, 214), (88, 255, 168),
        (255, 168, 82), (255, 220, 96), (0, 224, 255), (255, 72, 96),
    ],
}

ASSET_THEME = {
    "love": "love", "adore": "love", "shy": "love",
    "angry": "angry", "irritated": "angry",
    "sleepy": "sleepy", "drowsy": "sleepy", "yawn": "sleepy", "serene": "sleepy", "relaxed": "sleepy",
    "crying": "crying",
    "gundam": "gundam", "handsome": "gundam", "speed": "gundam",
    "dizzy": "dizzy", "sparkle": "dizzy", "dancing": "dizzy", "playful": "dizzy",
    "sushi": "sushi",
    "radar": "tac_green", "matrix": "tac_green", "ecg": "tac_green",
    "lockon": "tac_cyan", "gunbarrel": "tac_cyan", "boot": "tac_cyan",
}

DELAY_OVERRIDES = {
    "hello": 110,
}


def decode_qanm_frame(frame_bytes):
    """Unpacks a 1024-byte 128x64 1-bit QANM v1 frame into a 64x128 bool grid."""
    grid = []
    for y in range(64):
        row = []
        row_off = y * 16
        for x in range(128):
            b = frame_bytes[row_off + (x >> 3)]
            lit = bool(b & (1 << (x & 7)))
            row.append(lit)
        grid.append(row)
    return grid


def resample_mask_to_target(grid_128x64, tw=TARGET_W, th=TARGET_H):
    """Crops/samples 128x64 mask cleanly onto 120x68 keeping vertical breathing room."""
    # Inset vertically by 2px top/bottom so visor frame encloses the artwork harmoniously
    inner_h = th - 4
    out = [[False] * tw for _ in range(th)]
    for dy in range(inner_h):
        sy = (dy * 64) // inner_h
        dst_y = dy + 2
        src_row = grid_128x64[sy]
        dst_row = out[dst_y]
        for dx in range(tw):
            sx = (dx * 128) // tw
            dst_row[dx] = src_row[sx]
    return out


def compute_distance_and_halo(mask, tw=TARGET_W, th=TARGET_H):
    """Computes simple 4/8-neighborhood halo rings for crisp glow around lit pixels."""
    ring1 = [[False] * tw for _ in range(th)]
    ring2 = [[False] * tw for _ in range(th)]
    for y in range(th):
        for x in range(tw):
            if mask[y][x]:
                continue
            near1 = False
            near2 = False
            for oy in range(-2, 3):
                ny = y + oy
                if ny < 0 or ny >= th:
                    continue
                mrow = mask[ny]
                for ox in range(-2, 3):
                    nx = x + ox
                    if nx < 0 or nx >= tw:
                        continue
                    if mrow[nx]:
                        d = abs(ox) + abs(oy)
                        if d <= 1:
                            near1 = True
                            break
                        elif d <= 2:
                            near2 = True
                if near1:
                    break
            ring1[y][x] = near1
            ring2[y][x] = near2
    return ring1, ring2


def build_static_backdrop(tw=TARGET_W, th=TARGET_H, draw_visor=True):
    """Precomputes subtle radial vignette + visor bevel indices (0..4)."""
    bg = [[0] * tw for _ in range(th)]
    cx = tw * 0.5
    cy = th * 0.5
    for y in range(th):
        for x in range(tw):
            dx = (x - cx) / (tw * 0.5)
            dy = (y - cy) / (th * 0.5)
            dist = math.sqrt(dx * dx + dy * dy)
            idx = 2 if dist < 0.45 else (1 if dist < 0.85 else 0)
            if draw_visor:
                # Rounded outer visor border at inset (x in [2..117], y in [2..65])
                if (x in (2, tw - 3) and 5 <= y <= th - 6) or (y in (2, th - 3) and 5 <= x <= tw - 6):
                    idx = 3
                elif y == 3 and 8 <= x <= tw - 9:
                    idx = 4
            bg[y][x] = idx
    return bg


VISOR_BG = build_static_backdrop(TARGET_W, TARGET_H, draw_visor=True)
TACTICAL_BG = build_static_backdrop(TARGET_W, TARGET_H, draw_visor=False)


def colorize_mask_to_indexed4(mask, stem, palette, frame_idx, is_mochi):
    """Maps a 68x120 boolean sprite mask + semantic theme to 16-color INDEXED4 frame bytes."""
    ring1, ring2 = compute_distance_and_halo(mask)
    bg_grid = VISOR_BG if is_mochi else TACTICAL_BG

    indices = bytearray(TARGET_W * TARGET_H)
    for y in range(TARGET_H):
        row_mask = mask[y]
        row_r1 = ring1[y]
        row_r2 = ring2[y]
        row_bg = bg_grid[y]
        row_off = y * TARGET_W
        for x in range(TARGET_W):
            if row_mask[x]:
                if stem == "gundam":
                    if y < 20:
                        cidx = 13  # Golden V-fin crest
                    elif y > 49 and 48 <= x <= 72:
                        cidx = 15  # Red chin sensor
                    else:
                        cidx = 8 if y < 32 else 9
                elif stem == "sushi":
                    if y > 44:
                        cidx = 9 if x < 64 else 11  # Salmon/nori accents
                    else:
                        cidx = 8 if (y & 1) == 0 else 10
                elif stem in ("love", "adore", "shy"):
                    if (y < 24 or y > 48) and (x < 34 or x > 86):
                        cidx = 15 if (x + frame_idx) & 1 else 12
                    else:
                        cidx = 8 if y < 28 else (9 if y < 44 else 12)
                elif stem == "crying":
                    cidx = 14 if y > 38 else (8 if y < 28 else 9)
                elif stem in ("dizzy", "sparkle"):
                    cidx = 13 if (y < 22 or x < 24 or x > 96) else (8 if y < 32 else 9)
                elif stem == "gunbarrel":
                    cidx = 15 if (44 <= x <= 76 and 20 <= y <= 48) else 9
                elif stem == "boot":
                    cidx = 13 if y > 46 else (8 if y < 28 else 9)
                else:
                    # Smooth vertical tint with crisp top specular core & warm bottom tint
                    has_interior = (
                        1 <= y < TARGET_H - 1 and 1 <= x < TARGET_W - 1
                        and mask[y - 1][x] and mask[y + 1][x]
                    )
                    if has_interior and y < 34:
                        cidx = 8  # Bright core
                    elif y >= 46 and (x < 36 or x > 84):
                        cidx = 12  # Cheek / lower flourish
                    elif y >= 40:
                        cidx = 10
                    else:
                        cidx = 9
            elif row_r1[x]:
                cidx = 7
            elif row_r2[x]:
                cidx = 6 if (x + y) % 2 == 0 else 5
            else:
                cidx = row_bg[x]
            indices[row_off + x] = cidx

    pal_bytes = bytearray()
    for r, g, b in palette[:16]:
        pal_bytes.extend(struct.pack("<H", ap.rgb_to_rgb565(r, g, b)))

    n_pix = TARGET_W * TARGET_H
    packed = bytearray((n_pix + 1) // 2)
    for i in range(0, n_pix, 2):
        packed[i >> 1] = ((indices[i] & 0x0F) << 4) | (indices[i + 1] & 0x0F)
    return bytes(pal_bytes) + bytes(packed)


def colorize_file(filepath, is_mochi=True):
    with open(filepath, "rb") as f:
        raw = f.read()
    if len(raw) < 16:
        raise ValueError(f"{filepath}: too small")

    magic, ver, w, h, frame_count, delay_ms, flags, fmt = struct.unpack("<IHBBHHHH", raw[:16])
    if magic != ap.ANIM_MAGIC:
        print(f"  [SKIP] {filepath} (already non-QANM magic 0x{magic:08X})")
        return len(raw), frame_count

    stem = os.path.splitext(os.path.basename(filepath))[0].lower()
    theme_key = ASSET_THEME.get(stem, "cute" if is_mochi else "tac_cyan")
    palette = PALETTES[theme_key]
    loop = bool(flags & ap.ANIM_FLAG_LOOP)
    invert_flag = bool(flags & ap.ANIM_FLAG_INVERT)

    cleaned_masks = []
    for i in range(frame_count):
        chunk = raw[16 + i * ap.ANIM_FRAME_BYTES : 16 + (i + 1) * ap.ANIM_FRAME_BYTES]
        if len(chunk) < ap.ANIM_FRAME_BYTES:
            break
        grid = decode_qanm_frame(chunk)
        if invert_flag:
            grid = [[not px for px in row] for row in grid]

        ones = sum(1 for row in grid for px in row if px)
        cov = ones / (128.0 * 64.0)
        if cov > 0.52:
            # Inverted white-background sprite (e.g. intro.anim, relaxed.anim)
            grid = [[not px for px in row] for row in grid]
            ones = (128 * 64) - ones

        if ones == 0:
            # Drop completely blank flicker frames (hello.anim #0, gundam.anim #18/#26)
            continue

        cleaned_masks.append(resample_mask_to_target(grid))

    if not cleaned_masks:
        cleaned_masks.append([[False] * TARGET_W for _ in range(TARGET_H)])

    new_delay = DELAY_OVERRIDES.get(stem, delay_ms)
    color_frames = [
        colorize_mask_to_indexed4(mask, stem, palette, idx, is_mochi)
        for idx, mask in enumerate(cleaned_masks)
    ]

    hdr = ap.create_anim_header(
        len(color_frames),
        delay_ms=new_delay,
        loop=loop,
        invert=False,
        magic=ap.ANIM_COLOR_MAGIC,
        version=ap.ANIM_VERSION_COLOR,
        width=TARGET_W,
        height=TARGET_H,
        pixel_format=ap.ANIM_FMT_INDEXED4,
    )
    out_bytes = hdr + b"".join(color_frames)
    with open(filepath, "wb") as f:
        f.write(out_bytes)
    return len(out_bytes), len(color_frames)


def main():
    targets = []
    for sub, is_m in (("mochi", True), ("anim", False), ("boot", False)):
        for p in sorted(glob.glob(os.path.join(REPO_ROOT, "data", sub, "*.anim"))):
            targets.append((p, is_m))

    total_bytes = 0
    for path, is_m in targets:
        sz, fc = colorize_file(path, is_mochi=is_m)
        total_bytes += sz
        rel = os.path.relpath(path, REPO_ROOT)
        print(f"  [OK] {rel:28s} -> 120x68 QANC v2 INDEXED4, {fc:2d} frames, {sz:6d} B")

    print(f"\nConverted {len(targets)} animations. Total data/*/*.anim size: {total_bytes / (1024 * 1024):.2f} MB ({total_bytes} B)")


if __name__ == "__main__":
    main()
