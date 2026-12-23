"""Command line of test/utau-cli/render_ust.py."""
from __future__ import annotations

import argparse
from pathlib import Path

from .render import RenderOptions, render


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Render a UTAU .ust with lessampler")
    parser.add_argument("--ust", required=True, type=Path)
    parser.add_argument("--voicebank", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--lessampler", type=Path, default=Path("build/max-gcc/bin/lessampler"))
    parser.add_argument("--wavtool", type=Path, default=None,
                        help="override the wavtool binary (defaults to --lessampler)")
    parser.add_argument("--polish", action="store_true",
                        help="re-render the assembled mix through the neural vocoder (requires [neural] model_path)")
    parser.add_argument("--feature", action="store_true",
                        help="assemble mel/F0 features and run the vocoder once (requires [neural] model_path)")
    parser.add_argument("--master", choices=["none", "natural", "warm", "power"], default="warm",
                        help="final tone/level preset (default: warm; use none for the old raw mix)")
    parser.add_argument("--join", choices=["smooth", "classic"], default="smooth",
                        help="smooth crossfades, phase-aligns and level-matches touching notes; "
                             "classic mixes the UST envelopes only (default: smooth)")
    parser.add_argument("--dynamics", type=float, default=1.0,
                        help="phrase dynamics from 0 (off) to 1: louder high notes, phrase arches, "
                             "swells on long notes (default: 1)")
    parser.add_argument("--expression", type=Path, default=None,
                        help="optional expression.toml for automatic breath/vibrato/portamento")
    parser.add_argument("--auto-breath", dest="auto_breath", action="store_true", default=None,
                        help="insert breath segments into phrase gaps (default: on)")
    parser.add_argument("--no-auto-breath", dest="auto_breath", action="store_false",
                        help="disable automatic breath insertion")
    parser.add_argument("--auto-vibrato", dest="auto_vibrato", action="store_true", default=None,
                        help="synthesize vibrato for plain long notes (default: on)")
    parser.add_argument("--no-auto-vibrato", dest="auto_vibrato", action="store_false",
                        help="disable automatic vibrato")
    parser.add_argument("--auto-portamento", dest="auto_portamento", action="store_true", default=None,
                        help="glide into notes without a UST pitch curve (default: on)")
    parser.add_argument("--no-auto-portamento", dest="auto_portamento", action="store_false",
                        help="keep the legacy first-note pitch fallback")
    parser.add_argument("--jobs", type=int, default=None,
                        help="resampler processes to run at once (default: every CPU)")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.polish and args.feature:
        parser.error("--polish and --feature are mutually exclusive")
    render(RenderOptions(**vars(args)))
    return 0
