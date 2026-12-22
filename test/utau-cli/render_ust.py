#!/usr/bin/env python3
"""Render a UTAU .ust file with lessampler.

This is a UTAU host, not a resampler. It selects the oto.ini entry for each
note, computes the classic preutterance/overlap placement, invokes lessampler
once per note, and then hands all note buffers back to the same binary in
wavtool mode with their UST envelopes. It is test tooling: it drives the
C++ binary with real songs. The code lives in lessampler_host next to this file.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from lessampler_host.cli import main  # noqa: E402

if __name__ == "__main__":
    raise SystemExit(main())
