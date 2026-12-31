#!/usr/bin/env python3
"""Headless OpenGL E2E runner, frame-pacing telemetry auditor, and preview PNG validator.

Pure Python 3 standard library implementation (zero external pip dependencies).
Supports:
  - Dual-viewport xvfb-run Mesa GL --e2e-suite verification (default: 1440x900, 1280x720)
  - Strict 11-key telemetry JSON schema, monotonicity, stall budget, and check validation
  - 12-shot deterministic 1280x720 visual preview gallery capture & pure-stdlib PNG validation
  - --self-test mode to deterministically verify the PNG decoder and telemetry validator
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable, Sequence

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"

REQUIRED_TELEMETRY_KEYS = (
    "frame_count",
    "p50_ms",
    "p95_ms",
    "p99_ms",
    "max_ms",
    "fixed_steps_total",
    "viewport_checks",
    "mode_checks",
    "camera_checks",
    "shot_checks",
    "fullscreen_checks",
)

CHECK_KEYS = (
    "viewport_checks",
    "mode_checks",
    "camera_checks",
    "shot_checks",
    "fullscreen_checks",
)

FATAL_LOG_PATTERNS = (
    re.compile(r"SHADER:.*Failed", re.IGNORECASE),
    re.compile(r"WARNING:\s*SHADER:.*failed", re.IGNORECASE),
    re.compile(r"\bGL_INVALID_[A-Z_]+\b"),
    re.compile(r"Segmentation fault", re.IGNORECASE),
    re.compile(r"Assertion\s+.*failed", re.IGNORECASE),
    re.compile(r"terminate called", re.IGNORECASE),
    re.compile(r"AddressSanitizer|UndefinedBehaviorSanitizer"),
)


@dataclass(frozen=True)
class PreviewSpec:
    filename: str
    args: tuple[str, ...]
    description: str


PREVIEW_GALLERY: tuple[PreviewSpec, ...] = (
    PreviewSpec(
        "01_hero_chinese8.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "hero"),
        "The Chinese table from a corner, with the 8-ball rack",
    ),
    PreviewSpec(
        "02_gold_legs.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "legs"),
        "Six gold legs, silver band, red panel and ball rails",
    ),
    PreviewSpec(
        "03_rounded_pocket.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "pocket"),
        "A corner pocket: jaws, cushions and white leather",
    ),
    PreviewSpec(
        "04_cue_pov.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "cue"),
        "Heyball Cue Aim POV + aim assist + Broadcast HUD + Spin Dial",
    ),
    PreviewSpec(
        "05_side_rail_elevated_pov.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "side_elevated"),
        "Side-rail high-elevation cue POV regression check",
    ),
    PreviewSpec(
        "06_free_orbit_view.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "orbit"),
        "Free 3D Orbit camera framing",
    ),
    PreviewSpec(
        "07_overhead_tactical.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "high", "--view", "overhead"),
        "Top-Down Tactical overhead view (head string, foot spot, cloth markings)",
    ),
    PreviewSpec(
        "08_nineball_rack.png",
        ("--mode", "9ball", "--play", "2p", "--quality", "high", "--view", "hero"),
        "9-Ball diamond rack & HUD",
    ),
    PreviewSpec(
        "09_snooker.png",
        ("--mode", "snooker", "--play", "2p", "--quality", "high", "--view", "hero"),
        "Snooker: 15 reds and 6 colours on the full-size table",
    ),
    PreviewSpec(
        "10_snooker_overhead.png",
        ("--mode", "snooker", "--play", "2p", "--quality", "high", "--view", "overhead"),
        "12-ft WPBSA Snooker table toggle overhead view",
    ),
    PreviewSpec(
        "11_ultra_hdr_bloom.png",
        ("--mode", "8ball", "--play", "2p", "--quality", "ultra", "--view", "cue"),
        "Ultra preset RGBA16F HDR bloom + HUD check",
    ),
    PreviewSpec(
        "12_career_ladder.png",
        ("--overlay", "career"),
        "Career ladder of a new player",
    ),
    PreviewSpec(
        "13_chinese_nineball.png",
        ("--mode", "9ball-cn", "--play", "2p", "--quality", "high", "--view", "overhead", "--overlay", "rack_end"),
        "Chinese 9-ball: rack with the 9 on the spot, score to 30, Big Gold panel",
    ),
    PreviewSpec(
        "14_training_list.png",
        ("--overlay", "training"),
        "Training: 7 lessons and 12 drills",
    ),
    PreviewSpec(
        "15_training_lesson.png",
        ("--exercise", "lesson3", "--quality", "high", "--view", "cue"),
        "Training: a lesson, with the spot for the tip marked on the dial",
    ),
    PreviewSpec(
        "16_opponent_turn.png",
        ("--overlay", "opponent", "--quality", "high"),
        "The computer's turn: its cue lining up, seen from beside it",
    ),
    PreviewSpec(
        "17_winning_shot.png",
        ("--mode", "8ball", "--play", "ai", "--ai", "easy", "--quality", "high", "--overlay", "winning_shot"),
        "The winning shot again, in slow motion from behind the pocket",
    ),
    PreviewSpec(
        "18_match_result.png",
        ("--mode", "8ball", "--play", "ai", "--ai", "medium", "--quality", "high", "--overlay", "match_result"),
        "Match result with both players' figures",
    ),
    PreviewSpec(
        "19_online_room.png",
        ("--overlay", "room"),
        "Online: a room with its code and both players",
    ),
    PreviewSpec(
        "20_friend_turn.png",
        ("--mode", "8ball", "--quality", "high", "--overlay", "friend_turn"),
        "Online: a friend lining up, seen live",
    ),
    PreviewSpec(
        "21_move_balls.png",
        ("--mode", "8ball", "--play", "practice", "--quality", "high", "--overlay", "move_balls"),
        "Practice: setting up a position, a ball in hand",
    ),
    PreviewSpec(
        "22_unfinished_match.png",
        ("--mode", "8ball", "--play", "ai", "--ai", "medium", "--quality", "high", "--overlay", "unfinished"),
        "Home screen with an unfinished match to go on with",
    ),
    PreviewSpec(
        "23_lag.png",
        ("--mode", "8ball", "--play", "ai", "--ai", "medium", "--quality", "high", "--overlay", "lag"),
        "The lag that decides who breaks first",
    ),
    PreviewSpec(
        "24_saved_positions.png",
        ("--mode", "8ball", "--play", "practice", "--quality", "high", "--overlay", "positions"),
        "Practice: the saved positions",
    ),
    PreviewSpec(
        "25_cues.png",
        ("--overlay", "cues", "--quality", "high"),
        "The Cues screen",
    ),
    PreviewSpec(
        "26_player_card.png",
        ("--overlay", "card", "--quality", "high"),
        "The player's card on its screen",
    ),
    PreviewSpec(
        "27_entrance.png",
        ("--quality", "high", "--overlay", "entrance"),
        "The player's card before a match",
    ),
    PreviewSpec(
        "28_store.png",
        ("--overlay", "store", "--quality", "high"),
        "The Store screen",
    ),
    PreviewSpec(
        "29_stories.png",
        ("--overlay", "story", "--quality", "high"),
        "The heroes of the stories",
    ),
    PreviewSpec(
        "30_scene.png",
        ("--overlay", "story_scene", "--quality", "high"),
        "A scene of a story",
    ),
    PreviewSpec(
        "31_opening.png",
        ("--overlay", "opening", "--quality", "high"),
        "The opening, before any key",
    ),
    PreviewSpec(
        "32_ranks.png",
        ("--overlay", "ranks", "--quality", "high"),
        "The eight ranks",
    ),
    PreviewSpec(
        "33_new_rank.png",
        ("--overlay", "rank_new", "--quality", "high"),
        "A new rank after a match",
    ),
    PreviewSpec(
        "34_room.png",
        ("--room", "arena", "--view", "hero", "--quality", "high"),
        "The arena, where ranked matches are played",
    ),
    PreviewSpec(
        "35_painted_cue.png",
        ("--overlay", "cues", "--cue", "firebird", "--quality", "high"),
        "A painted cue",
    ),
    PreviewSpec(
        "36_american_eight.png",
        ("--mode", "8ball-us", "--play", "2p", "--overlay", "weak_break", "--quality", "high"),
        "American 8-ball: the choice after a weak break",
    ),
)


@dataclass
class PngMetrics:
    width: int
    height: int
    bit_depth: int
    color_type: int
    file_bytes: int
    mean_luma: float
    stddev_luma: float
    non_black_ratio: float
    unique_buckets: int


class ValidationError(Exception):
    """Raised when telemetry, PNG, or subprocess verification fails."""


def _paeth_predictor(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def decode_png_rgb_rows(data: bytes, verify_crc: bool = True) -> tuple[int, int, int, int, list[bytes]]:
    """Pure-stdlib PNG decoder returning (width, height, bit_depth, color_type, rgb_rows).

    Supports all 5 PNG scanline filters (None, Sub, Up, Average, Paeth) for 8-bit
    grayscale, RGB, grayscale+alpha, and RGBA non-interlaced PNGs. Falls back to
    Pillow only if an interlaced or exotic palette PNG is encountered.
    """
    if len(data) < 33 or data[:8] != PNG_SIGNATURE:
        raise ValidationError("Invalid PNG signature or truncated header")

    offset = 8
    width = height = bit_depth = color_type = compression = filter_method = interlace = -1
    saw_ihdr = False
    saw_iend = False
    idat_parts: list[bytes] = []

    while offset < len(data):
        if offset + 12 > len(data):
            raise ValidationError(f"Truncated PNG chunk header at offset {offset}")
        length = struct.unpack(">I", data[offset : offset + 4])[0]
        chunk_type = data[offset + 4 : offset + 8]
        payload_start = offset + 8
        payload_end = payload_start + length
        crc_end = payload_end + 4
        if crc_end > len(data):
            raise ValidationError(f"Truncated PNG chunk {chunk_type!r} payload")

        payload = data[payload_start:payload_end]
        stored_crc = struct.unpack(">I", data[payload_end:crc_end])[0]
        if verify_crc:
            computed_crc = zlib.crc32(chunk_type + payload) & 0xFFFFFFFF
            if computed_crc != stored_crc:
                raise ValidationError(
                    f"PNG CRC mismatch in chunk {chunk_type!r}: stored={stored_crc:#x} computed={computed_crc:#x}"
                )

        if chunk_type == b"IHDR":
            if saw_ihdr or length != 13:
                raise ValidationError("Duplicate or malformed IHDR chunk")
            width, height, bit_depth, color_type, compression, filter_method, interlace = struct.unpack(
                ">IIBBBBB", payload
            )
            saw_ihdr = True
        elif chunk_type == b"IDAT":
            if not saw_ihdr:
                raise ValidationError("IDAT encountered before IHDR")
            idat_parts.append(payload)
        elif chunk_type == b"IEND":
            saw_iend = True
            break

        offset = crc_end

    if not saw_ihdr or not saw_iend or not idat_parts:
        raise ValidationError("PNG missing required IHDR, IDAT, or IEND chunk")
    if width <= 0 or height <= 0:
        raise ValidationError(f"Invalid PNG dimensions: {width}x{height}")
    if compression != 0 or filter_method != 0:
        raise ValidationError(f"Unsupported PNG compression/filter method: {compression}/{filter_method}")

    if interlace != 0 or bit_depth != 8 or color_type not in (0, 2, 4, 6):
        # Optional Pillow fallback ONLY for interlaced/palette/16-bit PNGs
        try:
            import io
            from PIL import Image  # type: ignore

            with Image.open(io.BytesIO(data)) as img:
                rgb = img.convert("RGB")
                raw_rgb = rgb.tobytes()
                stride = width * 3
                rows = [raw_rgb[y * stride : (y + 1) * stride] for y in range(height)]
                return width, height, bit_depth, color_type, rows
        except Exception as exc:
            raise ValidationError(
                f"Unsupported PNG format (depth={bit_depth}, color_type={color_type}, interlace={interlace}): {exc}"
            ) from exc

    bpp = {0: 1, 2: 3, 4: 2, 6: 4}[color_type]
    row_bytes = width * bpp
    try:
        raw = zlib.decompress(b"".join(idat_parts))
    except zlib.error as exc:
        raise ValidationError(f"Corrupt PNG IDAT zlib stream: {exc}") from exc

    expected_raw = height * (1 + row_bytes)
    if len(raw) != expected_raw:
        raise ValidationError(f"Decompressed PNG size mismatch: got {len(raw)}, expected {expected_raw}")

    prev = bytearray(row_bytes)
    rgb_rows: list[bytes] = []
    pos = 0

    for _y in range(height):
        flt = raw[pos]
        pos += 1
        src = raw[pos : pos + row_bytes]
        pos += row_bytes
        recon = bytearray(row_bytes)

        if flt == 0:
            recon[:] = src
        elif flt == 1:
            for i in range(row_bytes):
                a = recon[i - bpp] if i >= bpp else 0
                recon[i] = (src[i] + a) & 0xFF
        elif flt == 2:
            for i in range(row_bytes):
                recon[i] = (src[i] + prev[i]) & 0xFF
        elif flt == 3:
            for i in range(row_bytes):
                a = recon[i - bpp] if i >= bpp else 0
                b = prev[i]
                recon[i] = (src[i] + ((a + b) >> 1)) & 0xFF
        elif flt == 4:
            for i in range(row_bytes):
                a = recon[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                recon[i] = (src[i] + _paeth_predictor(a, b, c)) & 0xFF
        else:
            raise ValidationError(f"Unknown PNG scanline filter type: {flt}")

        prev = recon

        if color_type == 2:
            rgb_rows.append(bytes(recon))
        elif color_type == 6:
            rgb = bytearray(width * 3)
            rgb[0::3] = recon[0::4]
            rgb[1::3] = recon[1::4]
            rgb[2::3] = recon[2::4]
            rgb_rows.append(bytes(rgb))
        elif color_type == 0:
            rgb = bytearray(width * 3)
            rgb[0::3] = recon
            rgb[1::3] = recon
            rgb[2::3] = recon
            rgb_rows.append(bytes(rgb))
        else:  # color_type == 4 (Gray + Alpha)
            rgb = bytearray(width * 3)
            gray = recon[0::2]
            rgb[0::3] = gray
            rgb[1::3] = gray
            rgb[2::3] = gray
            rgb_rows.append(bytes(rgb))

    return width, height, bit_depth, color_type, rgb_rows


def validate_png_bytes(
    data: bytes,
    expected_size: tuple[int, int] | None = None,
    min_bytes: int = 1024,
    sample_stride: int = 4,
) -> PngMetrics:
    """Validate PNG structure, dimensions, size, and non-blank visual variance."""
    if len(data) < min_bytes:
        raise ValidationError(f"PNG file too small: {len(data)} bytes < {min_bytes} bytes")

    width, height, bit_depth, color_type, rgb_rows = decode_png_rgb_rows(data, verify_crc=True)
    if expected_size is not None and (width, height) != expected_size:
        raise ValidationError(
            f"PNG dimensions mismatch: got {width}x{height}, expected {expected_size[0]}x{expected_size[1]}"
        )

    stride = max(1, sample_stride)
    if width < stride * 4 or height < stride * 4:
        stride = 1

    count = 0
    sum_y = 0.0
    sum_y2 = 0.0
    non_black = 0
    buckets: set[int] = set()

    for y in range(0, height, stride):
        row = rgb_rows[y]
        for x in range(0, width, stride):
            idx = x * 3
            r = row[idx]
            g = row[idx + 1]
            b = row[idx + 2]
            luma = 0.2126 * r + 0.7152 * g + 0.0722 * b
            sum_y += luma
            sum_y2 += luma * luma
            if luma > 8.0:
                non_black += 1
            buckets.add(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4))
            count += 1

    if count == 0:
        raise ValidationError("Zero pixels sampled from PNG")

    mean_luma = sum_y / count
    var_luma = max(0.0, (sum_y2 / count) - (mean_luma * mean_luma))
    stddev_luma = math.sqrt(var_luma)
    non_black_ratio = non_black / count
    unique_buckets = len(buckets)

    if not (3.0 < mean_luma < 252.0):
        raise ValidationError(f"PNG appears blank/blown-out: mean_luma={mean_luma:.2f}")
    if stddev_luma <= 5.0:
        raise ValidationError(f"PNG lacks visual variance (solid color?): stddev_luma={stddev_luma:.2f}")
    if non_black_ratio < 0.05:
        raise ValidationError(f"PNG is almost entirely black: non_black_ratio={non_black_ratio:.3f}")
    if unique_buckets < 12:
        raise ValidationError(f"PNG color diversity too low: unique_buckets={unique_buckets} < 12")

    return PngMetrics(
        width=width,
        height=height,
        bit_depth=bit_depth,
        color_type=color_type,
        file_bytes=len(data),
        mean_luma=mean_luma,
        stddev_luma=stddev_luma,
        non_black_ratio=non_black_ratio,
        unique_buckets=unique_buckets,
    )


def validate_png_file(
    path: Path,
    expected_size: tuple[int, int] | None = None,
    min_bytes: int = 10_000,
) -> PngMetrics:
    if not path.is_file():
        raise ValidationError(f"Screenshot PNG not found: {path}")
    return validate_png_bytes(path.read_bytes(), expected_size=expected_size, min_bytes=min_bytes)


def _is_strict_int(val: Any) -> bool:
    return isinstance(val, int) and not isinstance(val, bool)


def _is_finite_number(val: Any) -> bool:
    return isinstance(val, (int, float)) and not isinstance(val, bool) and math.isfinite(float(val))


def _evaluate_check_field(name: str, value: Any) -> None:
    """Strictly validate one of the 5 *_checks telemetry fields."""
    if isinstance(value, bool):
        if not value:
            raise ValidationError(f"{name} evaluated to False")
        return

    if _is_strict_int(value):
        if value < 1:
            raise ValidationError(f"{name} count must be >= 1, got {value}")
        return

    if isinstance(value, dict):
        if not value:
            raise ValidationError(f"{name} dict is empty")
        if "failed" in value:
            failed = value["failed"]
            if _is_strict_int(failed) and failed != 0:
                raise ValidationError(f"{name} reported failed={failed}")
            if isinstance(failed, list) and len(failed) != 0:
                raise ValidationError(f"{name} reported failed items: {failed}")
        if "errors" in value and value["errors"]:
            raise ValidationError(f"{name} reported errors: {value['errors']}")
        if "passed" in value:
            passed = value["passed"]
            if isinstance(passed, bool):
                if not passed:
                    raise ValidationError(f"{name}.passed is False")
                return
            if _is_strict_int(passed):
                if passed < 1:
                    raise ValidationError(f"{name}.passed count must be >= 1, got {passed}")
                return
            raise ValidationError(f"{name}.passed has unsupported type {type(passed).__name__}")
        if "ok" in value:
            if value["ok"] is not True:
                raise ValidationError(f"{name}.ok is not True")
            return
        # Fallback for dict of named boolean subchecks
        bool_vals = [v for v in value.values() if isinstance(v, bool)]
        if not bool_vals:
            raise ValidationError(f"{name} dict has no 'passed'/'ok' or boolean subchecks")
        if not all(bool_vals):
            raise ValidationError(f"{name} contains failing boolean subcheck: {value}")
        return

    if isinstance(value, list):
        if not value:
            raise ValidationError(f"{name} list is empty")
        for idx, item in enumerate(value):
            _evaluate_check_field(f"{name}[{idx}]", item)
        return

    raise ValidationError(f"{name} has invalid/falsy check value: {value!r}")


# How much longer than the yardstick (tools/speed_yardstick.cpp) one picture of the game may take, for 95 pictures in 100.
# Measured with the game of 2026-12-31: 2.2 to 2.4. It fails when the game gets about 40% slower, on any machine.
MAX_P95_RATIO = 3.2


def machine_speed(measured: Sequence[float]) -> float:
    """The yardstick's time on this machine (ms), from runs before and after the game: others may use it as well."""
    if not measured or any(not _is_finite_number(v) or v <= 0.0 for v in measured):
        raise ValidationError(f"The yardstick gave no time: {list(measured)!r}")
    return sum(measured) / len(measured)


def validate_telemetry_dict(
    data: Any,
    yardstick_ms: float,
    max_p95_ratio: float = MAX_P95_RATIO,
    max_frame_ms: float = 1500.0,
) -> dict[str, Any]:
    """Validate all 11 required telemetry keys, numeric invariants, stall bounds, and check fields."""
    if not isinstance(data, dict):
        raise ValidationError(f"Telemetry JSON root must be an object, got {type(data).__name__}")

    missing = [k for k in REQUIRED_TELEMETRY_KEYS if k not in data]
    if missing:
        raise ValidationError(f"Telemetry JSON missing required keys: {', '.join(missing)}")

    frame_count = data["frame_count"]
    fixed_steps = data["fixed_steps_total"]
    if not _is_strict_int(frame_count) or frame_count < 30:
        raise ValidationError(f"frame_count must be integer >= 30, got {frame_count!r}")
    if not _is_strict_int(fixed_steps) or fixed_steps < 60:
        raise ValidationError(f"fixed_steps_total must be integer >= 60, got {fixed_steps!r}")

    percentile_keys = ("p50_ms", "p95_ms", "p99_ms", "max_ms")
    vals: list[float] = []
    for key in percentile_keys:
        raw = data[key]
        if not _is_finite_number(raw):
            raise ValidationError(f"{key} must be a finite number, got {raw!r}")
        v = float(raw)
        if v <= 0.0:
            raise ValidationError(f"{key} must be > 0.0, got {v}")
        vals.append(v)

    p50, p95, p99, max_ms = vals
    if not (0.0 < p50 <= p95 <= p99 <= max_ms):
        raise ValidationError(
            f"Frame time percentiles are not monotonic: p50={p50}, p95={p95}, p99={p99}, max={max_ms}"
        )
    if p95 > yardstick_ms * max_p95_ratio:
        raise ValidationError(
            f"Frame pacing p95_ms={p95:.2f} is {p95 / yardstick_ms:.2f} times this machine's yardstick "
            f"({yardstick_ms:.2f} ms), more than {max_p95_ratio:.2f}"
        )
    if max_ms > max_frame_ms:
        raise ValidationError(f"Severe frame stall max_ms={max_ms:.2f} exceeded budget {max_frame_ms:.2f} ms")

    for check_key in CHECK_KEYS:
        _evaluate_check_field(check_key, data[check_key])

    return data


def detect_default_binary(repo_root: Path) -> Path:
    candidates = (
        repo_root / "build-linux" / "3d-pool",
        repo_root / "build-linux" / "snooker",
    )
    for c in candidates:
        if c.is_file() and os.access(c, os.X_OK):
            return c
    return candidates[0]


def parse_viewport(spec: str) -> tuple[int, int]:
    m = re.fullmatch(r"(\d+)x(\d+)", spec.strip().lower())
    if not m:
        raise argparse.ArgumentTypeError(f"Invalid viewport '{spec}' (expected WxH, e.g. 1440x900)")
    w, h = int(m.group(1)), int(m.group(2))
    if w < 320 or h < 240:
        raise argparse.ArgumentTypeError(f"Viewport too small: {w}x{h}")
    return w, h


def check_fatal_logs(output: str) -> list[str]:
    hits: list[str] = []
    for line in output.splitlines():
        for pat in FATAL_LOG_PATTERNS:
            if pat.search(line):
                hits.append(line.strip())
                break
    return hits


def run_app_headless(
    binary: Path,
    app_args: Sequence[str],
    viewport: tuple[int, int],
    *,
    use_xvfb: bool,
    timeout: int,
    cwd: Path,
    verbose: bool,
) -> tuple[int, str]:
    cmd: list[str] = []
    if use_xvfb:
        if shutil.which("xvfb-run") is None:
            raise ValidationError("xvfb-run not found on PATH (pass --no-xvfb if DISPLAY is already active)")
        w, h = viewport
        cmd.extend(["xvfb-run", "-a", "-s", f"-screen 0 {w}x{h}x24"])

    cmd.append(str(binary.resolve()))
    cmd.extend(app_args)

    env = os.environ.copy()
    if use_xvfb:
        env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        env.setdefault("MESA_SHADER_CACHE_DISABLE", "true")

    try:
        proc = subprocess.Popen(
            cmd,
            cwd=str(cwd.resolve()),
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            start_new_session=True,
        )
        output, _ = proc.communicate(timeout=timeout)
    except subprocess.TimeoutExpired as exc:
        # Stop xvfb-run together with the X server and the game it started, or they run on
        os.killpg(proc.pid, signal.SIGKILL)
        partial, _ = proc.communicate()
        raise ValidationError(f"Command timed out after {timeout}s: {' '.join(cmd)}\n{partial[-800:]}") from exc

    output = output or ""
    if verbose:
        print(output)
    return proc.returncode, output


def run_yardstick(yardstick: Path, viewport: tuple[int, int], *, use_xvfb: bool) -> float:
    if not yardstick.is_file():
        raise ValidationError(f"{yardstick} is missing: build the target speed-yardstick")
    rc, output = run_app_headless(yardstick, [str(viewport[0]), str(viewport[1])], viewport, use_xvfb=use_xvfb, timeout=300,
                                  cwd=yardstick.parent, verbose=False)
    found = re.search(r"^yardstick_ms=([0-9.]+)$", output, re.MULTILINE)
    if rc != 0 or found is None:
        raise ValidationError(f"The yardstick exited with code {rc}: {output[-400:]}")
    return float(found.group(1))


def run_e2e_suite(
    binary: Path,
    viewports: Sequence[tuple[int, int]],
    telemetry_dir: Path,
    *,
    use_xvfb: bool,
    timeout: int,
    max_p95_ratio: float,
    max_frame_ms: float,
    verbose: bool,
) -> None:
    telemetry_dir.mkdir(parents=True, exist_ok=True)
    print(f"[run_e2e] Running --e2e-suite on {binary} across {len(viewports)} viewport(s)")

    for w, h in viewports:
        tel_path = (telemetry_dir / f"telemetry_{w}x{h}.json").resolve()
        if tel_path.exists():
            tel_path.unlink()

        args = [
            "--nomenu",
            "--no-audio",
            "--e2e-suite",
            "--width",
            str(w),
            "--height",
            str(h),
            "--telemetry-out",
            str(tel_path),
        ]
        yardstick = binary.resolve().parent / "speed-yardstick"
        measured = [run_yardstick(yardstick, (w, h), use_xvfb=use_xvfb) for _ in range(2)]
        rc, output = run_app_headless(
            binary,
            args,
            (w, h),
            use_xvfb=use_xvfb,
            timeout=timeout,
            cwd=binary.parent,
            verbose=verbose,
        )

        fatal = check_fatal_logs(output)
        if fatal:
            raise ValidationError(
                f"Viewport {w}x{h} emitted fatal GL/shader/crash log lines:\n  " + "\n  ".join(fatal[:8])
            )
        if rc != 0:
            raise ValidationError(
                f"Viewport {w}x{h} --e2e-suite exited with code {rc}.\nLast output:\n{output[-1000:]}"
            )
        if not tel_path.is_file():
            raise ValidationError(f"Viewport {w}x{h} did not write telemetry JSON: {tel_path}")

        try:
            raw_json = json.loads(tel_path.read_text(encoding="utf-8"))
        except json.JSONDecodeError as exc:
            raise ValidationError(f"Viewport {w}x{h} produced invalid JSON in {tel_path}: {exc}") from exc

        try:
            measured += [run_yardstick(yardstick, (w, h), use_xvfb=use_xvfb) for _ in range(2)]
            yardstick_ms = machine_speed(measured)
            tel = validate_telemetry_dict(raw_json, yardstick_ms, max_p95_ratio=max_p95_ratio, max_frame_ms=max_frame_ms)
        except ValidationError as exc:
            slow = "\n".join(line for line in output.splitlines() if line.startswith("[e2e]"))
            raise ValidationError(f"Viewport {w}x{h}: {exc}\nWhere it was:\n{slow}") from exc
        print(
            f"[run_e2e] PASS {w}x{h}: frames={tel['frame_count']} fixed_steps={tel['fixed_steps_total']} "
            f"p50={float(tel['p50_ms']):.1f}ms p95={float(tel['p95_ms']):.1f}ms "
            f"p99={float(tel['p99_ms']):.1f}ms max={float(tel['max_ms']):.1f}ms checks=5/5 "
            f"yardstick={yardstick_ms:.1f}ms ({', '.join(f'{v:.0f}' for v in measured)}) "
            f"p95 is {float(tel['p95_ms']) / yardstick_ms:.2f} of {max_p95_ratio:.2f}"
        )


def check_missing_graphics(binary: Path, timeout: float) -> None:
    """Without a usable OpenGL 3.3 the game must explain itself and exit 2, never crash."""
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    proc = subprocess.run([str(binary), "--nomenu", "--no-audio"], env=env, capture_output=True, text=True,
                          timeout=timeout, check=False)
    output = proc.stdout + proc.stderr
    if proc.returncode != 2 or "OpenGL 3.3" not in output:
        raise ValidationError(f"No-graphics start: exit {proc.returncode} (expected 2 and a message): {output[-400:]}")
    print("[run_e2e] PASS: no graphics available -> clear message, exit 2")


def check_display_closing_with_last_window(binary: Path, timeout: float) -> None:
    """Start-up opens a hidden test window before the real one. A display that shuts down with its
    last window must survive that, so the game has to stay connected in between."""
    if shutil.which("Xvfb") is None:
        raise ValidationError("Xvfb not found on PATH (pass --no-xvfb if DISPLAY is already active)")
    server = subprocess.Popen(
        ["Xvfb", "-displayfd", "1", "-screen", "0", "640x480x24", "-terminate"],
        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
    )
    try:
        assert server.stdout is not None
        number = server.stdout.readline().strip()
        if not number:
            raise ValidationError("Xvfb did not start for the closing-display check")
        env = {k: v for k, v in os.environ.items() if k != "WAYLAND_DISPLAY"}
        env["DISPLAY"] = f":{number}"
        with tempfile.TemporaryDirectory(prefix="3dpool_e2e_start_") as tmp:
            shot = Path(tmp) / "start.png"
            proc = subprocess.run(
                [str(binary), "--no-audio", "--nomenu", "--quality", "low", "--width", "640", "--height", "480",
                 "--screenshot", str(shot)],
                env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=timeout,
            )
            if proc.returncode != 0 or not shot.is_file():
                raise ValidationError(f"Start-up on a display that closes with its last window: exit {proc.returncode}\n{proc.stdout}")
    finally:
        server.terminate()
        server.wait()
    print("[run_e2e] PASS start-up keeps its display connection")


def capture_previews(
    binary: Path,
    out_dir: Path,
    *,
    use_xvfb: bool,
    timeout: int,
    verbose: bool,
) -> None:
    out_dir_resolved = out_dir.resolve()
    out_dir_resolved.mkdir(parents=True, exist_ok=True)
    viewport = (1280, 720)
    print(f"[run_e2e] Capturing {len(PREVIEW_GALLERY)} visual previews (1280x720) into {out_dir_resolved}")

    for idx, spec in enumerate(PREVIEW_GALLERY, start=1):
        out_path = out_dir_resolved / spec.filename
        if out_path.exists():
            out_path.unlink()

        args = [
            *(() if {"career", "cues", "card", "training"} & set(spec.args) else ("--nomenu",)),
            "--no-audio",
            "--width",
            str(viewport[0]),
            "--height",
            str(viewport[1]),
            *spec.args,
            "--screenshot",
            str(out_path),
        ]
        # Set cwd=out_dir_resolved so Raylib TakeScreenshot() (which strips dir prefixes) still saves to out_path
        rc, output = run_app_headless(
            binary,
            args,
            viewport,
            use_xvfb=use_xvfb,
            timeout=timeout,
            cwd=out_dir_resolved,
            verbose=verbose,
        )

        fatal = check_fatal_logs(output)
        if fatal:
            raise ValidationError(
                f"Preview {spec.filename} emitted fatal GL/shader/crash logs:\n  " + "\n  ".join(fatal[:8])
            )
        if rc != 0:
            raise ValidationError(
                f"Preview {spec.filename} exited with code {rc}.\nLast output:\n{output[-1000:]}"
            )

        metrics = validate_png_file(out_path, expected_size=viewport, min_bytes=10_000)
        print(
            f"[run_e2e] [{idx:02d}/{len(PREVIEW_GALLERY):02d}] PASS {spec.filename} "
            f"({metrics.width}x{metrics.height}, {metrics.file_bytes:,} B, "
            f"luma={metrics.mean_luma:.1f}±{metrics.stddev_luma:.1f}, buckets={metrics.unique_buckets})"
        )


# -----------------------------------------------------------------------------
# Pure-Stdlib PNG Synthetic Encoder & Deterministic --self-test
# -----------------------------------------------------------------------------


def _make_png_chunk(chunk_type: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + payload) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + chunk_type + payload + struct.pack(">I", crc)


def _encode_synthetic_png(
    width: int,
    height: int,
    pixel_fn,
    *,
    color_type: int = 6,
    filter_type: int = 0,
) -> bytes:
    """Encode an 8-bit PNG using specified filter type (0..4) for self-test verification."""
    bpp = 4 if color_type == 6 else 3
    row_bytes = width * bpp
    raw = bytearray()
    prev = bytearray(row_bytes)

    for y in range(height):
        cur = bytearray(row_bytes)
        for x in range(width):
            r, g, b = pixel_fn(x, y)
            idx = x * bpp
            cur[idx] = r & 0xFF
            cur[idx + 1] = g & 0xFF
            cur[idx + 2] = b & 0xFF
            if bpp == 4:
                cur[idx + 3] = 255

        raw.append(filter_type)
        if filter_type == 0:
            raw.extend(cur)
        elif filter_type == 1:
            for i in range(row_bytes):
                a = cur[i - bpp] if i >= bpp else 0
                raw.append((cur[i] - a) & 0xFF)
        elif filter_type == 2:
            for i in range(row_bytes):
                raw.append((cur[i] - prev[i]) & 0xFF)
        elif filter_type == 3:
            for i in range(row_bytes):
                a = cur[i - bpp] if i >= bpp else 0
                b = prev[i]
                raw.append((cur[i] - ((a + b) >> 1)) & 0xFF)
        elif filter_type == 4:
            for i in range(row_bytes):
                a = cur[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                raw.append((cur[i] - _paeth_predictor(a, b, c)) & 0xFF)
        else:
            raise ValueError(f"Unsupported filter_type {filter_type}")
        prev = cur

    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    idat = zlib.compress(bytes(raw), level=1)
    return (
        PNG_SIGNATURE
        + _make_png_chunk(b"IHDR", ihdr)
        + _make_png_chunk(b"IDAT", idat)
        + _make_png_chunk(b"IEND", b"")
    )


def _expect_validation_failure(label: str, fn) -> None:
    try:
        fn()
    except ValidationError:
        return
    raise AssertionError(f"Self-test expected ValidationError for '{label}', but it passed")


def run_self_test() -> int:
    print("[run_e2e --self-test] Running deterministic PNG & telemetry validator self-tests...")

    def varied_scene(x: int, y: int) -> tuple[int, int, int]:
        return ((x * 5 + y * 3) % 256, (y * 7 + 40) % 256, ((x ^ y) * 9) % 256)

    # 1. All 5 PNG filter types (0..4) round-trip and pass validation
    for flt in range(5):
        png = _encode_synthetic_png(64, 48, varied_scene, color_type=6 if flt % 2 == 0 else 2, filter_type=flt)
        metrics = validate_png_bytes(png, expected_size=(64, 48), min_bytes=64, sample_stride=1)
        assert metrics.width == 64 and metrics.height == 48
        assert metrics.stddev_luma > 5.0 and metrics.unique_buckets >= 12

    # 2. Solid black PNG must FAIL
    black_png = _encode_synthetic_png(64, 48, lambda x, y: (0, 0, 0), filter_type=0)
    _expect_validation_failure(
        "solid black PNG",
        lambda: validate_png_bytes(black_png, expected_size=(64, 48), min_bytes=32, sample_stride=1),
    )

    # 3. Solid non-black clear-color PNG must FAIL variance check
    solid_png = _encode_synthetic_png(64, 48, lambda x, y: (18, 90, 45), filter_type=0)
    _expect_validation_failure(
        "solid single-color PNG",
        lambda: validate_png_bytes(solid_png, expected_size=(64, 48), min_bytes=32, sample_stride=1),
    )

    # 4. Wrong dimensions must FAIL
    valid_png = _encode_synthetic_png(64, 48, varied_scene, filter_type=4)
    _expect_validation_failure(
        "wrong PNG dimensions",
        lambda: validate_png_bytes(valid_png, expected_size=(1280, 720), min_bytes=32, sample_stride=1),
    )

    # 5. Corrupt signature & bad CRC must FAIL
    _expect_validation_failure(
        "corrupt signature",
        lambda: validate_png_bytes(b"NOTAPNG!" + valid_png[8:], min_bytes=32),
    )
    corrupted_crc = bytearray(valid_png)
    corrupted_crc[20] ^= 0xFF
    _expect_validation_failure(
        "corrupt CRC",
        lambda: validate_png_bytes(bytes(corrupted_crc), min_bytes=32),
    )

    # 6. Valid telemetry with all supported check shapes must PASS
    good_tel = {
        "frame_count": 180,
        "p50_ms": 16.5,
        "p95_ms": 28.4,
        "p99_ms": 42.1,
        "max_ms": 85.0,
        "fixed_steps_total": 720,
        "viewport_checks": True,
        "mode_checks": 3,
        "camera_checks": {"passed": True, "modes": 4},
        "shot_checks": {"passed": 2, "failed": 0},
        "fullscreen_checks": [{"name": "toggle", "passed": True}],
    }
    validate_telemetry_dict(good_tel, 10.0)

    # 7. Missing key must FAIL
    bad_missing = dict(good_tel)
    del bad_missing["fullscreen_checks"]
    _expect_validation_failure("missing telemetry key", lambda: validate_telemetry_dict(bad_missing, 10.0))

    # 8. NaN percentile must FAIL
    bad_nan = dict(good_tel, p95_ms=float("nan"))
    _expect_validation_failure("NaN percentile", lambda: validate_telemetry_dict(bad_nan, 10.0))

    # 9. Non-monotonic percentiles must FAIL
    bad_mono = dict(good_tel, p50_ms=30.0, p95_ms=20.0)
    _expect_validation_failure("non-monotonic percentiles", lambda: validate_telemetry_dict(bad_mono, 10.0))

    # 10. False / failing / empty checks must FAIL
    _expect_validation_failure(
        "false bool check",
        lambda: validate_telemetry_dict(dict(good_tel, viewport_checks=False), 10.0),
    )
    _expect_validation_failure(
        "zero count check",
        lambda: validate_telemetry_dict(dict(good_tel, mode_checks=0), 10.0),
    )
    _expect_validation_failure(
        "failed subcheck",
        lambda: validate_telemetry_dict(dict(good_tel, shot_checks={"passed": 1, "failed": 1}), 10.0),
    )
    _expect_validation_failure(
        "empty check list",
        lambda: validate_telemetry_dict(dict(good_tel, fullscreen_checks=[]), 10.0),
    )

    # 11. Frame stall & low frame_count must FAIL
    _expect_validation_failure(
        "frame stall max_ms",
        lambda: validate_telemetry_dict(dict(good_tel, max_ms=2500.0), 10.0, max_frame_ms=1500.0),
    )
    _expect_validation_failure(
        "low frame_count",
        lambda: validate_telemetry_dict(dict(good_tel, frame_count=5), 10.0),
    )

    # 12. Speed: judged by the machine it ran on
    slow_machine, slow_game = dict(good_tel, p95_ms=60.0, p99_ms=70.0), dict(good_tel, p95_ms=33.0)
    validate_telemetry_dict(slow_machine, 20.0)
    _expect_validation_failure("the same time on a fast machine", lambda: validate_telemetry_dict(slow_machine, 10.0))
    _expect_validation_failure("a game that got slower", lambda: validate_telemetry_dict(slow_game, 10.0))
    if machine_speed([10.0, 20.0]) != 15.0:
        raise ValidationError("machine_speed is not the middle of its runs")
    _expect_validation_failure("a yardstick without a time", lambda: machine_speed([]))
    _expect_validation_failure("a yardstick that says 0", lambda: machine_speed([12.0, 0.0]))

    print("[run_e2e --self-test] ALL 20 PNG & TELEMETRY VALIDATOR CHECKS PASSED.")
    return 0


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Headless Mesa OpenGL E2E runner, telemetry validator, and visual preview gallery capture for 3d-pool.",
    )
    parser.add_argument(
        "--bin",
        type=Path,
        default=None,
        help="Path to Linux app binary (default auto-detect: build-linux/3d-pool, fallback build-linux/snooker)",
    )
    parser.add_argument(
        "--viewports",
        nargs="+",
        type=parse_viewport,
        default=[(1440, 900), (1280, 720)],
        help="Viewports for --e2e-suite (default: 1440x900 1280x720)",
    )
    parser.add_argument(
        "--telemetry-dir",
        type=Path,
        default=None,
        help="Directory to write telemetry JSON files (default: temporary directory)",
    )
    parser.add_argument(
        "--capture-previews",
        type=Path,
        default=None,
        help="Capture all 11 1280x720 visual preview PNGs into DIR and validate every PNG",
    )
    parser.add_argument(
        "--skip-e2e-suite",
        action="store_true",
        help="Skip --e2e-suite (useful when running --capture-previews standalone)",
    )
    parser.add_argument(
        "--timeout",
        type=int,
        default=1800,
        help="Subprocess timeout per invocation in seconds (default: 1800; the suite takes 8 to 16 minutes on the GitHub machines, whichever one it gets). Guards against a hang; the frame-time budgets judge speed",
    )
    parser.add_argument(
        "--max-p95-ratio",
        type=float,
        default=MAX_P95_RATIO,
        help=f"Max allowed p95 frame time, in times of the yardstick on the same machine (default: {MAX_P95_RATIO})",
    )
    parser.add_argument(
        "--max-frame-ms",
        type=float,
        default=1500.0,
        help="Max allowed single-frame max_ms in ms (default: 1500.0 for Mesa llvmpipe)",
    )
    parser.add_argument(
        "--no-xvfb",
        action="store_true",
        help="Run directly without xvfb-run (when DISPLAY is already active)",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print full app stdout/stderr",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run built-in deterministic PNG decoder and telemetry validator self-tests and exit",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    if args.self_test:
        try:
            return run_self_test()
        except Exception as exc:
            print(f"[run_e2e --self-test] FAIL: {exc}", file=sys.stderr)
            return 1

    repo_root = Path(__file__).resolve().parent.parent
    binary = args.bin if args.bin is not None else detect_default_binary(repo_root)
    if not binary.is_file() or not os.access(binary, os.X_OK):
        print(f"[run_e2e] ERROR: App binary not found or not executable: {binary}", file=sys.stderr)
        return 2

    if args.skip_e2e_suite and args.capture_previews is None:
        print("[run_e2e] ERROR: --skip-e2e-suite requires --capture-previews <dir>", file=sys.stderr)
        return 2

    use_xvfb = not args.no_xvfb
    temp_ctx = None
    try:
        if not args.skip_e2e_suite:
            check_missing_graphics(binary.resolve(), args.timeout)
            if use_xvfb:
                check_display_closing_with_last_window(binary.resolve(), args.timeout)
            if args.telemetry_dir is not None:
                tel_dir = args.telemetry_dir
            else:
                temp_ctx = tempfile.TemporaryDirectory(prefix="3dpool_e2e_tel_")
                tel_dir = Path(temp_ctx.name)

            run_e2e_suite(
                binary,
                args.viewports,
                tel_dir,
                use_xvfb=use_xvfb,
                timeout=args.timeout,
                max_p95_ratio=args.max_p95_ratio,
                max_frame_ms=args.max_frame_ms,
                verbose=args.verbose,
            )

        if args.capture_previews is not None:
            capture_previews(
                binary,
                args.capture_previews,
                use_xvfb=use_xvfb,
                timeout=args.timeout,
                verbose=args.verbose,
            )
    except ValidationError as exc:
        print(f"[run_e2e] FAIL: {exc}", file=sys.stderr)
        return 1
    finally:
        if temp_ctx is not None:
            temp_ctx.cleanup()

    print("[run_e2e] ALL CHECKS PASSED.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
