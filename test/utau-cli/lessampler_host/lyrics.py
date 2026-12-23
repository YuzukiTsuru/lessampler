"""Fit a plain lyric to the aliases a voicebank has, from the note before it."""
from __future__ import annotations

from collections.abc import Collection, Iterable

from .breath import breath_vowel
from .oto import strip_pitch

# Lyrics that hold the vowel of the note before them.
HOLD_LYRICS = {"-", "ー", "+"}
HELD_KANA = {"a": "あ", "i": "い", "u": "う", "e": "え", "o": "お", "n": "ん"}
# Sounds that are the same today; banks often record only one of the two.
SAME_SOUND = {"づ": "ず", "ぢ": "じ", "を": "お", "ず": "づ", "じ": "ぢ", "お": "を"}


def is_plain_song(lyrics: Iterable[str]) -> bool:
    """True when no lyric names a transition ("a か"), so the host has to choose them."""
    return not any(" " in lyric.strip() for lyric in lyrics)


def fit_lyric(lyric: str, previous: str | None, aliases: Collection[str], plain_song: bool) -> str:
    """Return the alias to sing. `previous` is the lyric of the touching note, or None after a rest.

    A lyric that names an existing alias is left alone, except that plain songs
    take the transition out of the previous vowel when the voicebank has it.
    """
    vowel = breath_vowel(previous) if previous else None
    text = lyric.strip()
    if text in HOLD_LYRICS:
        if vowel is None:
            return lyric
        text = HELD_KANA[vowel]
    if text.startswith("?") or text in aliases:
        # An exact name wins, unless a plain song wants the transition.
        if not plain_song or " " in text or text.startswith("?"):
            return text
    # "e わA3" names the register of the voicebank the song was written for.
    text = strip_pitch(text)[0].strip() or text
    if " " in text:
        return text
    for candidate in (text, SAME_SOUND.get(text)):
        if candidate is None:
            continue
        if plain_song and f"{vowel or '-'} {candidate}" in aliases:
            return f"{vowel or '-'} {candidate}"
        if candidate in aliases:
            return candidate
    return text
