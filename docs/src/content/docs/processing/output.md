---
title: "Output"
description: "Note leveling, WAV writing, wavtool assembly and the neural modes."
---

After synthesis, the note is leveled and written; the host then assembles the note buffers or hands the whole timeline to a neural mode.

`LevelNote` brings every part of a note to a common loudness $L_0$:

$$
g_{\text{part}}=v_{\text{vol}}\cdot\operatorname{clamp}\left(\frac{L_0}{L_{\text{part}}},\frac{g_0}{k},k\,g_0\right),
\qquad
g_0=\frac{0.5}{\max_n\left|y[n]\right|},\quad k=12\ \text{dB}.
$$

$L_{\text{part}}$ is a K-weighted (ITU-R BS.1770) level. A VCV sample starts inside the previous vowel, so that vowel and the note's own vowel after the fixed part are measured separately, and the gain glides from one to the other across the consonant. A quiet vowel therefore does not lift its consonant. Three rules refine the curve:

- slow level changes inside the vowel are reduced by up to 4 dB;
- a 10 ms window may not exceed $L_0$ by more than 2 dB, and hissing consonants stay 6 dB below it;
- a breath after a vowel keeps its recorded distance to that vowel.

A note without any voice keeps the plain peak gain $g_0$. The result is clamped to $[-1,1]$.

An all-zero note becomes silence. `WavFile::WriteMono` writes mono 16-bit PCM. The UST host in `test/utau-cli` then places the note buffers with `lessampler` in wavtool mode; the placement, envelope and overlap equations are in [Rendering a UST](../guides/rendering.md). Whole-song polish and feature assembly replace the wavtool stage with one neural pass.

Back to [Processing pipeline](index.md).
