"""Automatic vibrato and portamento. Every feature only fills a gap the UST leaves."""
from __future__ import annotations

import sys
from pathlib import Path

from .ust import Vibrato, parse_vbr, pitch_points

try:
    import tomllib
except ModuleNotFoundError:  # Python < 3.11
    tomllib = None


def default_expression() -> dict[str, dict[str, object]]:
    """Automatic expression defaults. Every feature only fills a gap."""
    return {
        "breath": {
            "enabled": True,
            "min_gap_ms": 180.0,
            "max_ms": 600.0,
            "level": 0.15,
        },
        "vibrato": {
            "enabled": True,
            "min_duration_ms": 600.0,
            "delay_ms": 180.0,
            "fade_ms": 200.0,
            "rate_hz": 5.4,
            "depth_cents": 28.0,
        },
        "portamento": {
            "enabled": True,
            "max_gap_ms": 200.0,
            "max_semitones": 12.0,
            "glide_ms": 70.0,
        },
    }


def load_expression(path: Path | None) -> dict[str, dict[str, object]]:
    """Load an optional expression.toml on top of the built-in defaults."""
    expression = default_expression()
    if path is None:
        return expression
    if tomllib is None:
        print("[warn] tomllib unavailable; ignoring --expression", file=sys.stderr)
        return expression
    try:
        data = tomllib.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError, tomllib.TOMLDecodeError) as error:
        raise SystemExit(f"cannot read expression config {path}: {error}") from error

    for section, defaults in expression.items():
        table = data.get(section)
        if not isinstance(table, dict):
            continue
        for key, default in defaults.items():
            if key not in table:
                continue
            value = table[key]
            if isinstance(default, bool):
                if isinstance(value, bool):
                    defaults[key] = value
            else:
                try:
                    defaults[key] = float(value)
                except (TypeError, ValueError):
                    continue

    expression["breath"]["min_gap_ms"] = max(0.0, float(expression["breath"]["min_gap_ms"]))
    expression["breath"]["max_ms"] = max(1.0, float(expression["breath"]["max_ms"]))
    expression["breath"]["level"] = max(0.0, min(1.0, float(expression["breath"]["level"])))
    vibrato = expression["vibrato"]
    vibrato["min_duration_ms"] = max(0.0, float(vibrato["min_duration_ms"]))
    vibrato["delay_ms"] = max(0.0, float(vibrato["delay_ms"]))
    vibrato["fade_ms"] = max(0.0, float(vibrato["fade_ms"]))
    vibrato["rate_hz"] = max(0.5, min(20.0, float(vibrato["rate_hz"])))
    vibrato["depth_cents"] = max(0.0, min(200.0, float(vibrato["depth_cents"])))
    portamento = expression["portamento"]
    portamento["max_gap_ms"] = max(0.0, float(portamento["max_gap_ms"]))
    portamento["max_semitones"] = max(0.0, min(48.0, float(portamento["max_semitones"])))
    portamento["glide_ms"] = max(0.0, float(portamento["glide_ms"]))
    return expression


def has_pitch_curve(note: dict[str, str]) -> bool:
    return bool(pitch_points(note))


def auto_vibrato(duration_ms: float,
                 options: dict[str, object]) -> Vibrato | None:
    if not bool(options.get("enabled", True)):
        return None
    if duration_ms < float(options.get("min_duration_ms", 600.0)):
        return None
    delay = max(0.0, float(options.get("delay_ms", 180.0)))
    vibrato_ms = duration_ms - delay
    if vibrato_ms <= 0.0:
        return None
    fade_ms = max(0.0, float(options.get("fade_ms", 200.0)))
    rate = max(0.5, min(20.0, float(options.get("rate_hz", 5.4))))
    depth = max(0.0, min(200.0, float(options.get("depth_cents", 28.0))))
    if depth <= 0.0:
        return None
    length = 100.0 * vibrato_ms / duration_ms
    period = 1000.0 / rate
    fade_in = 100.0 * min(fade_ms, vibrato_ms) / vibrato_ms
    return length, period, depth, fade_in, 0.0, 0.0


def effective_vbr(note: dict[str, str],
                  duration_ms: float,
                  expression: dict[str, dict[str, object]] | None = None
                  ) -> Vibrato | None:
    """Explicit UST VBR wins; otherwise synthesize one for a long plain note."""
    if note.get("VBR", "").strip():
        # A present VBR field is a manual decision, even when it is zero or
        # malformed. Do not override it with automatic vibrato.
        return parse_vbr(note)
    if has_pitch_curve(note):
        return None
    options = expression["vibrato"] if expression is not None else default_expression()["vibrato"]
    return auto_vibrato(duration_ms, options)


def auto_portamento_glide(note: dict[str, str],
                          previous_midi: int | None,
                          midi: int,
                          gap_ms: float,
                          duration_ms: float,
                          options: dict[str, object]) -> float | None:
    """Return a glide length when the note has no explicit pitch curve."""
    if not bool(options.get("enabled", True)) or previous_midi is None:
        return None
    if has_pitch_curve(note):
        return None
    if gap_ms > float(options.get("max_gap_ms", 200.0)):
        return None
    if abs(previous_midi - midi) > float(options.get("max_semitones", 12.0)):
        return None
    glide = max(0.0, float(options.get("glide_ms", 70.0)))
    if glide <= 0.0 or duration_ms < glide:
        return None
    return glide
