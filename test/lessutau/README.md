# lessutau

A small editor in the browser for testing lessampler with real songs: it shows
and edits a UST on a piano roll, renders it with the C++ binary, and compares
the WORLD render with the neural polishes at the same moment. It serves this
computer only.

## Start

```bash
# once, and after changes to the page (Node 22.12+)
cd test/lessutau/web && npm install && npm run build && cd -

python3 test/lessutau/server.py --songs data --voicebanks data --models <folder with .onnx files>
```

Then open <http://localhost:8770>. `--lessampler` picks the binary (default:
`build/max-gcc/bin/lessampler`); a neural build is needed for the polishes.
`--songs`, `--voicebanks` and `--models` can be repeated. With numpy installed
for that Python, every render is also checked for faults and for sounds that a
polish lost. Vocoder weights are not distributed. Linux and macOS only.

## What it does

- **Notes**: move, stretch, draw and delete notes, edit lyrics (double-click, `Tab`
  goes on to the next note).
- **Pitch**: drag the points of a pitch curve (`P`). The yellow line is the pitch the
  score asks for, the pink one is what the render really sang.
- **Parameters**: loudness, consonant velocity, modulation, voice styles, envelope,
  vibrato, preutterance and overlap.
- **Render** the whole song or a selected range. Unchanged notes are reused, so an
  edit renders quickly.
- **Compare** versions while they play (`1`, `2`, `3`); they are matched in loudness.
- **Problems**: faults found by `test/quality`, notes a polish lost, and your own
  marks (`M`).

Songs are never changed in place. Edits, renders and caches go to `build/lessutau`
(`--work`). Rendered notes are kept in its `notes` folder, which can be deleted at
any time.

## Files

- `server.py` - the web server and the list of songs and voicebanks
- `song.py` - UST to editor notes and back, and what the host will sing
- `jobs.py` - the render queue
- `web/` - the page: React, Tailwind and [shadcn/ui](https://ui.shadcn.com)
