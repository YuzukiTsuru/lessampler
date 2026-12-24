import { useCallback, useEffect, useLayoutEffect, useMemo, useRef, useState } from 'react'
import type { Analysis } from '@/lib/api'
import {
  draw, Geometry, handles, KEYS, LANE, RULER, soundSpan, WAVE,
  type Below, type Issue, type Tool, type View,
} from '@/lib/draw'
import type { Player, Track } from '@/lib/player'
import {
  clamp, defaultPitchPoints, envelopeOf, envelopePoints, newId, pitchPoints, settle, tickToMs,
  withEnvelope, withLane, withPitchPoints, type Lane, type Note, type Song,
} from '@/lib/song'

interface Props {
  song: Song
  analysis: Analysis | null
  selection: Set<string>
  onSelect: (selection: Set<string>) => void
  onChange: (song: Song) => void
  tool: Tool
  lane: Lane | null
  /** Ticks that notes snap to. */
  snap: number
  range: [number, number] | null
  onRange: (range: [number, number] | null) => void
  player: Player
  track: Track | null
  sung: [number, number][]
  below: Below
  issues: Issue[]
  /** Scroll to a time; a new object scrolls again. */
  focus: { seconds: number } | null
}

type Drag =
  | { kind: 'move'; ids: Set<string>; tick: number; midi: number; copyOf: Song }
  | { kind: 'resize'; id: string; copyOf: Song }
  | { kind: 'draw'; note: Note; copyOf: Song }
  | { kind: 'pitch'; id: string; point: number; copyOf: Song }
  | { kind: 'envelope'; id: string; point: number; copyOf: Song }
  | { kind: 'lane'; copyOf: Song }
  | { kind: 'marquee'; x: number; y: number; before: Set<string> }
  | { kind: 'range'; seconds: number; x: number }

export function PianoRoll(props: Props) {
  const { song, analysis, selection, onSelect, onChange, tool, lane, snap, range, onRange, player, track, sung, below, issues, focus } = props
  const box = useRef<HTMLDivElement>(null)
  const canvas = useRef<HTMLCanvasElement>(null)
  const overlay = useRef<HTMLCanvasElement>(null)
  const drag = useRef<Drag | null>(null)
  const [size, setSize] = useState({ width: 800, height: 500 })
  const [view, setView] = useState<View>({ tick: 0, scale: 0.16, top: 76, row: 18 })
  const [draft, setDraft] = useState<Song | null>(null)
  const [marquee, setMarquee] = useState<[number, number, number, number] | null>(null)
  const [editing, setEditing] = useState<string | null>(null)
  const editingNow = useRef<string | null>(null)
  const edits = useCallback((id: string | null) => { editingNow.current = id; setEditing(id) }, [])
  const shown = draft ?? song
  const geometry = useMemo(() => new Geometry(shown, view, size.width, size.height), [shown, view, size])
  const latest = useRef({ geometry, view })
  useLayoutEffect(() => { latest.current = { geometry, view } })

  useEffect(() => {
    const observer = new ResizeObserver(([entry]) => {
      setSize({ width: Math.floor(entry.contentRect.width), height: Math.floor(entry.contentRect.height) })
    })
    observer.observe(box.current!)
    return () => observer.disconnect()
  }, [])

  const context = useCallback((target: HTMLCanvasElement) => {
    const ratio = window.devicePixelRatio || 1
    if (target.width !== Math.round(size.width * ratio) || target.height !== Math.round(size.height * ratio)) {
      target.width = Math.round(size.width * ratio)
      target.height = Math.round(size.height * ratio)
    }
    const result = target.getContext('2d')!
    result.setTransform(ratio, 0, 0, ratio, 0, 0)
    return result
  }, [size])

  useLayoutEffect(() => {
    draw(context(canvas.current!), geometry, { song: shown, analysis, selection, tool, lane, range, sung, track, below, issues, marquee })
  }, [context, geometry, shown, analysis, selection, tool, lane, range, sung, track, below, issues, marquee])

  // The playhead has its own canvas, so the rest is not drawn again while playing.
  useEffect(() => {
    let request = 0
    const frame = () => {
      const { geometry: now, view: current } = latest.current
      if (player.playing) {
        if (range && player.position >= range[1]) player.play(range[0])
        else if (player.position >= player.end) player.stop()
      }
      const x = now.xOfMs(player.position * 1000)
      const target = context(overlay.current!)
      target.clearRect(0, 0, now.width, now.height)
      if (x >= KEYS && x <= now.width) {
        target.fillStyle = '#ffffff'
        target.fillRect(x - 0.5, 0, 1.25, now.height)
        target.beginPath()
        target.moveTo(x - 6, 0)
        target.lineTo(x + 6, 0)
        target.lineTo(x, 9)
        target.fill()
      }
      if (player.playing && !drag.current && (x > now.width - 30 || x < KEYS)) {
        setView({ ...current, tick: Math.max(0, now.tick(x) - 40 / current.scale) })
      }
      request = requestAnimationFrame(frame)
    }
    request = requestAnimationFrame(frame)
    return () => cancelAnimationFrame(request)
  }, [player, range, context])

  // Start at the middle of the melody of another song.
  const first = song.notes[0]?.id
  useEffect(() => {
    if (!first) return
    const pitches = song.notes.map((note) => note.midi).sort((a, b) => a - b)
    const middle = pitches[pitches.length >> 1]
    setView((old) => ({ ...old, tick: 0, top: middle + Math.floor((latest.current.geometry.rollBottom - RULER) / old.row / 2) }))
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [first])

  useEffect(() => {
    if (!focus) return
    const { geometry: now } = latest.current
    const tick = now.tick(now.xOfMs(focus.seconds * 1000))
    const near = song.notes.find((note) => note.tick + note.length > tick)
    setView((old) => ({
      ...old,
      tick: Math.max(0, tick - (now.width - KEYS) / 3 / old.scale),
      top: near ? near.midi + Math.floor((now.rollBottom - RULER) / old.row / 2) : old.top,
    }))
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [focus])

  useEffect(() => {
    const target = box.current!
    const wheel = (event: WheelEvent) => {
      event.preventDefault()
      const x = event.clientX - target.getBoundingClientRect().left
      const y = event.clientY - target.getBoundingClientRect().top
      setView((old) => {
        const now = new Geometry(latest.current.geometry.song, old, target.clientWidth, target.clientHeight)
        if (event.ctrlKey || event.metaKey) {
          const scale = clamp(old.scale * Math.exp(-event.deltaY * 0.0015), 0.01, 3)
          return { ...old, scale, tick: Math.max(0, now.tick(x) - (x - KEYS) / scale) }
        }
        if (event.altKey) {
          const row = clamp(old.row * Math.exp(-event.deltaY * 0.0015), 8, 40)
          return { ...old, row, top: now.midi(y) - 0.5 + (y - RULER) / row }
        }
        const across = event.shiftKey || Math.abs(event.deltaX) > Math.abs(event.deltaY) || y > now.rollBottom || y < RULER
        if (across) return { ...old, tick: Math.max(0, old.tick + (event.deltaX || event.deltaY) / old.scale) }
        return { ...old, top: clamp(old.top - event.deltaY / old.row / 2, 24, 119) }
      })
    }
    target.addEventListener('wheel', wheel, { passive: false })
    return () => target.removeEventListener('wheel', wheel)
  }, [])

  const place = (event: React.MouseEvent) => {
    const bounds = box.current!.getBoundingClientRect()
    return { x: event.clientX - bounds.left, y: event.clientY - bounds.top }
  }
  const snapped = (tick: number, free: boolean) => (free ? Math.round(tick) : Math.round(tick / snap) * snap)
  const hit = (x: number, y: number) => {
    if (y < RULER || y > geometry.rollBottom || x < KEYS) return null
    return shown.notes.find((note) => {
      const at = geometry.noteBox(note)
      return x >= at.x && x <= at.x + at.w && y >= at.y && y <= at.y + at.h
    }) ?? null
  }
  const hitHandle = (x: number, y: number) => {
    let best: { id: string; point: number; distance: number } | null = null
    shown.notes.forEach((note, index) => {
      if (geometry.x(note.tick + note.length) < x - 200 || geometry.x(note.tick) > x + 200) return
      handles(geometry, shown, index).forEach((at, point) => {
        const distance = Math.hypot(at.x - x, at.y - y)
        if (distance < 9 && (!best || distance < best.distance)) best = { id: note.id, point, distance }
      })
    })
    return best as { id: string; point: number } | null
  }
  const hitEnvelope = (x: number, y: number) => {
    for (const note of shown.notes) {
      if (!selection.has(note.id)) continue
      const span = soundSpan(shown, analysis, note)
      const points = envelopePoints(envelopeOf(note), span.length)
      const point = points.findIndex(([ms, volume]) =>
        Math.hypot(geometry.xOfMs(span.start + ms) - x, geometry.laneY(volume / 200) - y) < 8)
      if (point >= 0) return { id: note.id, point }
    }
    return null
  }
  const replace = (from: Song, id: string, change: (note: Note) => Note): Song =>
    ({ ...from, notes: from.notes.map((note) => (note.id === id ? change(note) : note)) })

  const paintLane = (from: Song, x: number, y: number): Song => {
    if (!lane) return from
    const tick = geometry.tick(x)
    const under = from.notes.find((note) => tick >= note.tick && tick < note.tick + note.length)
    if (!under) return from
    const value = clamp(lane.low + geometry.laneShare(y) * (lane.high - lane.low), lane.low, lane.high)
    // Dragging on a selected note sets the whole selection.
    const all = selection.has(under.id) && selection.size > 1
    return { ...from, notes: from.notes.map((note) => (note === under || (all && selection.has(note.id)) ? withLane(note, from, lane, value) : note)) }
  }

  const down = (event: React.PointerEvent) => {
    if (event.button !== 0 || editing) return
    const { x, y } = place(event)
    if (x < KEYS) return
    event.currentTarget.setPointerCapture(event.pointerId)
    const seconds = geometry.ms(x) / 1000
    if (y < RULER || y > geometry.laneBottom) {
      drag.current = { kind: 'range', seconds, x }
      return
    }
    if (y > geometry.rollBottom) {
      if (lane) {
        drag.current = { kind: 'lane', copyOf: song }
        setDraft(paintLane(song, x, y))
        return
      }
      const found = hitEnvelope(x, y)
      if (found) drag.current = { kind: 'envelope', ...found, copyOf: song }
      else {
        const tick = geometry.tick(x)
        const under = song.notes.find((note) => tick >= note.tick && tick < note.tick + note.length)
        onSelect(new Set(under ? [under.id] : []))
      }
      return
    }
    if (tool === 'pitch') {
      const found = hitHandle(x, y)
      if (found) {
        onSelect(new Set([found.id]))
        if (event.altKey) {
          onChange(replace(song, found.id, (note) => {
            const points = pitchPoints(note)
            return points.length > 2 ? withPitchPoints(note, points.filter((_, i) => i !== found.point)) : note
          }))
        } else drag.current = { kind: 'pitch', ...found, copyOf: song }
        return
      }
    }
    const under = hit(x, y)
    if (under) {
      const more = event.ctrlKey || event.metaKey || event.shiftKey
      let next = selection
      if (more) {
        next = new Set(selection)
        if (!next.delete(under.id)) next.add(under.id)
      } else if (!selection.has(under.id)) next = new Set([under.id])
      onSelect(next)
      if (tool === 'pitch' || more) return
      const at = geometry.noteBox(under)
      drag.current = x > at.x + at.w - Math.min(8, at.w / 3)
        ? { kind: 'resize', id: under.id, copyOf: song }
        : { kind: 'move', ids: next, tick: geometry.tick(x), midi: under.midi, copyOf: song }
      return
    }
    if (tool === 'draw') {
      const tick = Math.max(0, Math.floor(geometry.tick(x) / snap) * snap)
      const note: Note = { id: newId(), tick, length: Math.max(snap, 60), midi: clamp(Math.round(geometry.midi(y)), 12, 119), lyric: 'あ', fields: {} }
      drag.current = { kind: 'draw', note, copyOf: song }
      setDraft({ ...song, notes: settle([...song.notes, note], new Set([note.id])) })
      onSelect(new Set([note.id]))
      return
    }
    drag.current = { kind: 'marquee', x, y, before: event.shiftKey || event.ctrlKey ? selection : new Set() }
  }

  const move = (event: React.PointerEvent) => {
    const { x, y } = place(event)
    const now = drag.current
    if (!now) {
      const target = event.currentTarget as HTMLElement
      let cursor = 'default'
      if (x > KEYS && y > RULER && y < geometry.rollBottom) {
        const under = hit(x, y)
        if (tool === 'pitch') cursor = hitHandle(x, y) ? 'grab' : 'crosshair'
        else if (under) cursor = x > geometry.x(under.tick + under.length) - 8 ? 'ew-resize' : 'move'
        else if (tool === 'draw') cursor = 'crosshair'
      } else if (y > geometry.rollBottom && y < geometry.laneBottom) cursor = lane ? 'ns-resize' : hitEnvelope(x, y) ? 'grab' : 'default'
      else if (x > KEYS) cursor = 'text'
      target.style.cursor = cursor
      return
    }
    const free = event.altKey
    switch (now.kind) {
      case 'move': {
        const anchor = Math.min(...now.copyOf.notes.filter((note) => now.ids.has(note.id)).map((note) => note.tick))
        const ticks = Math.max(-anchor, snapped(anchor + geometry.tick(x) - now.tick, free) - anchor)
        const keys = Math.round(geometry.midi(y)) - now.midi
        // A small wobble of the hand must not move a note off its place.
        const shift = Math.abs(geometry.tick(x) - now.tick) * view.scale < 4 ? 0 : ticks
        const notes = now.copyOf.notes.map((note) =>
          now.ids.has(note.id) ? { ...note, tick: note.tick + shift, midi: clamp(note.midi + keys, 12, 119) } : note)
        setDraft({ ...now.copyOf, notes: settle(notes, now.ids) })
        break
      }
      case 'resize':
        setDraft({ ...now.copyOf, notes: settle(replace(now.copyOf, now.id, (note) =>
          ({ ...note, length: Math.max(30, snapped(geometry.tick(x), free) - note.tick) })).notes, new Set([now.id])) })
        break
      case 'draw': {
        const note = { ...now.note, length: Math.max(snap, 30, snapped(geometry.tick(x), free) - now.note.tick) }
        setDraft({ ...now.copyOf, notes: settle([...now.copyOf.notes, note], new Set([note.id])) })
        break
      }
      case 'pitch':
        setDraft(replace(now.copyOf, now.id, (note) => {
          const points = pitchPoints(note).map((point) => ({ ...point }))
          const at = geometry.ms(x) - tickToMs(song, note.tick)
          const least = points[now.point - 1]?.x ?? -Infinity
          const most = points[now.point + 1]?.x ?? Infinity
          points[now.point].x = clamp(at, least, most)
          points[now.point].y = clamp(geometry.midi(y) - note.midi, -24, 24)
          // The curve ends on the note unless it is pulled away on purpose.
          if (Math.abs(points[now.point].y) < 4 / view.row) points[now.point].y = 0
          return withPitchPoints(note, points)
        }))
        break
      case 'envelope':
        setDraft(replace(now.copyOf, now.id, (note) => {
          const envelope = envelopeOf(note)
          const span = soundSpan(song, analysis, note)
          const p = [...envelope.p] as typeof envelope.p
          const v = [...envelope.v] as typeof envelope.v
          let fifth = envelope.fifth
          const ms = clamp(geometry.ms(x) - span.start, 0, span.length)
          const volume = clamp(geometry.laneShare(y) * 200, 0, 200)
          const point = fifth ? [0, 1, 4, 2, 3][now.point] : now.point
          if (point === 0) { p[1] = Math.max(0, p[0] + p[1] - ms); p[0] = ms }
          else if (point === 1) p[1] = Math.max(0, ms - p[0])
          else if (point === 2) p[2] = Math.max(0, span.length - p[3] - ms)
          else if (point === 3) { const rest = span.length - ms; p[2] = Math.max(0, p[2] + p[3] - rest); p[3] = rest }
          else fifth = [Math.max(0, ms - p[0] - p[1]), volume]
          if (point < 4) v[point] = volume
          return withEnvelope(note, { p, v, fifth })
        }))
        break
      case 'lane':
        setDraft((old) => paintLane(old ?? now.copyOf, x, y))
        break
      case 'marquee': {
        const [x1, x2] = [Math.min(now.x, x), Math.max(now.x, x)]
        const [y1, y2] = [Math.min(now.y, y), Math.max(now.y, y)]
        setMarquee([x1, y1, x2, y2])
        const inside = shown.notes.filter((note) => {
          const at = geometry.noteBox(note)
          return at.x < x2 && at.x + at.w > x1 && at.y < y2 && at.y + at.h > y1
        })
        onSelect(new Set([...now.before, ...inside.map((note) => note.id)]))
        break
      }
      case 'range':
        if (Math.abs(x - now.x) > 4) {
          const other = Math.max(0, geometry.ms(x) / 1000)
          onRange([Math.min(now.seconds, other), Math.max(now.seconds, other)])
        }
        break
    }
  }

  const up = (event: React.PointerEvent) => {
    const now = drag.current
    drag.current = null
    if (!now) return
    const { x, y } = place(event)
    if (now.kind === 'range') {
      if (Math.abs(x - now.x) <= 4) {
        if (range && (now.seconds < range[0] || now.seconds > range[1])) onRange(null)
        player.seek(Math.max(0, now.seconds))
      }
    } else if (now.kind === 'marquee') {
      setMarquee(null)
      if (Math.hypot(x - now.x, y - now.y) < 4) onSelect(now.before)
    } else if (draft) onChange(draft)
    setDraft(null)
  }

  const twice = (event: React.MouseEvent) => {
    const { x, y } = place(event)
    if (tool === 'pitch' && y < geometry.rollBottom) {
      if (hitHandle(x, y)) return
      const tick = geometry.tick(x)
      const target = hit(x, y) ?? shown.notes.find((note) => tick >= note.tick && tick < note.tick + note.length)
      if (!target) return
      onSelect(new Set([target.id]))
      onChange(replace(song, target.id, (note) => {
        const points = pitchPoints(note)
        if (points.length < 2) return withPitchPoints(note, defaultPitchPoints())
        const point = { x: geometry.ms(x) - tickToMs(song, note.tick), y: clamp(geometry.midi(y) - note.midi, -24, 24), shape: '' }
        return withPitchPoints(note, [...points, point].sort((a, b) => a.x - b.x))
      }))
      return
    }
    const under = hit(x, y)
    if (under) edits(under.id)
  }

  const edited = editing ? song.notes.find((note) => note.id === editing) : undefined
  const at = edited && geometry.noteBox(edited)
  const finish = (text: string, next: boolean) => {
    // Closing the input also blurs it, which must not end the next edit.
    if (!edited || editingNow.current !== edited.id) return
    editingNow.current = null
    const lyric = text.trim()
    if (lyric && lyric !== edited.lyric) onChange(replace(song, edited.id, (note) => ({ ...note, lyric })))
    const following = song.notes[song.notes.indexOf(edited) + 1]
    edits(next && following ? following.id : null)
    if (next && following) onSelect(new Set([following.id]))
  }

  return (
    <div ref={box} className="relative h-full min-h-0 w-full overflow-hidden select-none touch-none"
      onPointerDown={down} onPointerMove={move} onPointerUp={up}
      onPointerCancel={() => { drag.current = null; setDraft(null); setMarquee(null) }}
      onDoubleClick={twice} data-testid="roll" style={{ minHeight: RULER + LANE + WAVE + 80 }}>
      <canvas ref={canvas} className="absolute inset-0 size-full" />
      <canvas ref={overlay} className="pointer-events-none absolute inset-0 size-full" />
      {edited && at && (
        <input key={edited.id} autoFocus defaultValue={edited.lyric} aria-label="歌词"
          className="absolute z-10 rounded border border-primary bg-popover px-1 text-sm outline-none select-text"
          style={{ left: at.x, top: at.y - 2, width: Math.max(72, at.w), height: at.h + 4 }}
          onFocus={(event) => event.currentTarget.select()}
          onPointerDown={(event) => event.stopPropagation()} onDoubleClick={(event) => event.stopPropagation()}
          onBlur={(event) => finish(event.currentTarget.value, false)}
          onKeyDown={(event) => {
            event.stopPropagation()
            if (event.nativeEvent.isComposing) return
            if (event.key === 'Enter') finish(event.currentTarget.value, false)
            else if (event.key === 'Tab') { event.preventDefault(); finish(event.currentTarget.value, true) }
            else if (event.key === 'Escape') edits(null)
          }} />
      )}
    </div>
  )
}
