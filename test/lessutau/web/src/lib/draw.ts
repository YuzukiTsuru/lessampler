import type { Analysis } from './api'
import {
  clock, envelopeOf, envelopePoints, isBlack, laneValue, msToTick, noteName, pitchPoints, QUARTER, tickToMs,
  type Lane, type Note, type Song,
} from './song'
import type { Track } from './player'
import { drawSpectrum } from './spectrum'

export const KEYS = 52
export const RULER = 28
export const LANE = 104
export const WAVE = 112
const FONT = '"Geist Variable", "Noto Sans CJK SC", "Noto Sans CJK JP", sans-serif'

export interface View {
  /** Tick at the left edge, pixels per tick, key at the top edge, pixels per key. */
  tick: number
  scale: number
  top: number
  row: number
}
export interface Issue { start: number; end: number; kind: 'lost' | 'fault' | 'mark'; text: string }
export type Tool = 'select' | 'pitch' | 'draw'
export type Below = 'wave' | 'spectrum'

export interface Scene {
  song: Song
  analysis: Analysis | null
  selection: Set<string>
  tool: Tool
  lane: Lane | null
  range: [number, number] | null
  sung: [number, number][]
  track: Track | null
  below: Below
  issues: Issue[]
  marquee: [number, number, number, number] | null
}

export class Geometry {
  readonly rollBottom: number
  readonly laneBottom: number
  readonly song: Song
  readonly view: View
  readonly width: number
  readonly height: number
  constructor(song: Song, view: View, width: number, height: number) {
    this.song = song
    this.view = view
    this.width = width
    this.height = height
    this.laneBottom = height - WAVE
    this.rollBottom = Math.max(RULER + 40, this.laneBottom - LANE)
  }
  x = (tick: number) => KEYS + (tick - this.view.tick) * this.view.scale
  tick = (x: number) => this.view.tick + (x - KEYS) / this.view.scale
  xOfMs = (ms: number) => this.x(msToTick(this.song, ms))
  ms = (x: number) => tickToMs(this.song, this.tick(x))
  /** The middle of a key. */
  y = (midi: number) => RULER + (this.view.top - midi + 0.5) * this.view.row
  midi = (y: number) => this.view.top + 0.5 - (y - RULER) / this.view.row
  noteBox(note: Note) {
    return { x: this.x(note.tick), y: this.y(note.midi) - this.view.row / 2, w: note.length * this.view.scale, h: this.view.row }
  }
  laneY = (share: number) => this.laneBottom - 6 - share * (LANE - 30)
  laneShare = (y: number) => (this.laneBottom - 6 - y) / (LANE - 30)
}

/** Where the pitch handles of a note are. The first one of a connected note sits on the note before it. */
export function handles(geometry: Geometry, song: Song, index: number) {
  const note = song.notes[index]
  const before = song.notes[index - 1]
  const connected = before !== undefined && before.tick + before.length === note.tick
  const start = tickToMs(song, note.tick)
  const points = pitchPoints(note)
  return points.map((point, i) => ({
    x: geometry.xOfMs(start + point.x),
    y: geometry.y(i === 0 && connected && points.length > 1 ? before.midi : note.midi + point.y),
    locked: i === 0 && connected,
  }))
}

/** The sounding part of a note, for its envelope. */
export function soundSpan(song: Song, analysis: Analysis | null, note: Note) {
  const info = analysis?.notes[note.id]
  const start = tickToMs(song, note.tick)
  const length = tickToMs(song, note.tick + note.length) - start
  return info ? { start: start - info.preutterance_ms, length: info.length_ms } : { start, length }
}

let spectrumKey = ''
let spectrumOwner: Track | null = null
let spectrumImage: ImageBitmap | HTMLCanvasElement | null = null

export function draw(context: CanvasRenderingContext2D, geometry: Geometry, scene: Scene) {
  const { width, height, view, rollBottom, laneBottom, song } = geometry
  const { analysis, selection } = scene
  context.clearRect(0, 0, width, height)
  context.fillStyle = '#1b1e27'
  context.fillRect(0, 0, width, height)
  const from = geometry.tick(KEYS)
  const to = geometry.tick(width)
  const seen = (note: Note) => note.tick < to && note.tick + note.length > from

  // Keys
  context.save()
  context.beginPath()
  context.rect(0, RULER, width, rollBottom - RULER)
  context.clip()
  const low = Math.floor(geometry.midi(rollBottom))
  const high = Math.ceil(geometry.midi(RULER))
  for (let midi = low; midi <= high; midi++) {
    const y = geometry.y(midi) - view.row / 2
    if (isBlack(midi)) {
      context.fillStyle = '#161922'
      context.fillRect(KEYS, y, width, view.row)
    }
    context.fillStyle = midi % 12 === 0 ? '#3a4050' : '#232734'
    context.fillRect(KEYS, Math.round(y + view.row) - 1, width, 1)
  }

  // Beats
  const beat = QUARTER * view.scale
  const step = beat >= 60 ? QUARTER / 4 : beat >= 14 ? QUARTER : QUARTER * 4
  for (let tick = Math.max(0, Math.floor(from / step) * step); tick < to; tick += step) {
    context.fillStyle = tick % (QUARTER * 4) === 0 ? '#454c60' : tick % QUARTER === 0 ? '#2d3240' : '#222631'
    context.fillRect(Math.round(geometry.x(tick)), RULER, 1, rollBottom - RULER)
  }

  for (const issue of scene.issues) {
    const x = geometry.xOfMs(issue.start * 1000)
    const w = Math.max(3, geometry.xOfMs(issue.end * 1000) - x)
    context.fillStyle = issue.kind === 'lost' ? 'rgba(255,70,90,.22)' : issue.kind === 'fault' ? 'rgba(255,170,60,.16)' : 'rgba(190,130,255,.2)'
    context.fillRect(x, RULER, w, rollBottom - RULER)
  }

  // Notes
  const missing = new Set(analysis?.missing)
  context.textBaseline = 'middle'
  for (const note of song.notes) {
    if (!seen(note)) continue
    const { x, y, w, h } = geometry.noteBox(note)
    const info = analysis?.notes[note.id]
    const chosen = selection.has(note.id)
    if (info) {
      const early = info.preutterance_ms
      const left = geometry.xOfMs(info.start_ms - early)
      context.fillStyle = 'rgba(96,190,190,.16)'
      context.fillRect(left, y + 2, x - left, h - 4)
    }
    context.beginPath()
    context.roundRect(x + 0.5, y + 1, Math.max(3, w - 1), h - 2, 4)
    context.fillStyle = missing.has(note.id) ? '#7a3340' : chosen ? '#4fb8bd' : '#2f6f7c'
    context.fill()
    context.strokeStyle = chosen ? '#d8fbff' : '#59a6b0'
    context.lineWidth = chosen ? 1.5 : 1
    context.stroke()
    context.save()
    context.beginPath()
    context.rect(x, y - 16, Math.max(w - 2, 0), h + 16)
    context.clip()
    context.fillStyle = chosen ? '#07262a' : '#eafcff'
    context.font = `600 ${Math.min(14, h - 5)}px ${FONT}`
    context.fillText(note.lyric, x + 5, y + h / 2 + 0.5)
    if (w > 22) {
      context.font = `10px ${FONT}`
      context.fillStyle = missing.has(note.id) ? '#ff8c9b' : '#8f9ab3'
      context.fillText(missing.has(note.id) ? '音源里没有' : (info?.alias ?? ''), x + 2, y - 7)
    }
    context.restore()
  }

  // What the score asks for
  if (analysis) {
    context.lineJoin = 'round'
    context.strokeStyle = '#ffd479'
    context.lineWidth = 1.75
    for (const note of song.notes) {
      const info = analysis.notes[note.id]
      if (!info || !seen(note)) continue
      context.beginPath()
      info.pitch.forEach((midi, i) => context.lineTo(geometry.xOfMs(info.start_ms + i * analysis.pitch_step_ms), geometry.y(midi)))
      context.stroke()
    }
  }

  // What was sung
  if (scene.sung.length) {
    context.strokeStyle = '#ff6fae'
    context.lineWidth = 1.25
    context.beginPath()
    const first = geometry.ms(KEYS) / 1000
    const last = geometry.ms(width) / 1000
    let joined = false
    for (const [seconds, hertz] of scene.sung) {
      if (seconds < first || seconds > last || hertz <= 0) {
        joined = false
        continue
      }
      const x = geometry.xOfMs(seconds * 1000)
      const y = geometry.y(69 + 12 * Math.log2(hertz / 440))
      if (joined) context.lineTo(x, y)
      else context.moveTo(x, y)
      joined = true
    }
    context.stroke()
  }

  if (scene.tool === 'pitch') {
    song.notes.forEach((note, index) => {
      if (!seen(note)) return
      for (const { x, y, locked } of handles(geometry, song, index)) {
        context.beginPath()
        context.arc(x, y, 4.5, 0, 2 * Math.PI)
        context.fillStyle = locked ? '#8a7440' : '#ffd479'
        context.fill()
        context.strokeStyle = '#1b1e27'
        context.lineWidth = 1.5
        context.stroke()
      }
    })
  }
  if (scene.marquee) {
    const [x1, y1, x2, y2] = scene.marquee
    context.fillStyle = 'rgba(120,220,225,.12)'
    context.strokeStyle = '#78dce1'
    context.lineWidth = 1
    context.fillRect(x1, y1, x2 - x1, y2 - y1)
    context.strokeRect(x1, y1, x2 - x1, y2 - y1)
  }

  // Piano
  for (let midi = low; midi <= high; midi++) {
    const y = geometry.y(midi) - view.row / 2
    context.fillStyle = isBlack(midi) ? '#12141b' : '#c9cfdb'
    context.fillRect(0, y, KEYS - 1, view.row - 1)
    if (midi % 12 === 0 || view.row >= 18) {
      context.fillStyle = isBlack(midi) ? '#7c869c' : '#3b4252'
      context.font = `10px ${FONT}`
      context.fillText(noteName(midi), 22, y + view.row / 2)
    }
  }
  context.restore()

  drawLane(context, geometry, scene, seen)
  drawSound(context, geometry, scene)

  // Ruler
  context.fillStyle = '#242836'
  context.fillRect(0, 0, width, RULER)
  context.font = `10px ${FONT}`
  let lastText = -100
  for (let bar = Math.max(0, Math.floor(from / (QUARTER * 4))); bar * QUARTER * 4 < to; bar++) {
    const x = geometry.x(bar * QUARTER * 4)
    if (x < KEYS || x - lastText < 74) continue
    lastText = x
    context.fillStyle = '#454c60'
    context.fillRect(Math.round(x), 14, 1, RULER - 14)
    context.fillStyle = '#c4ccdc'
    context.fillText(String(bar + 1), x + 4, 9)
    context.fillStyle = '#7f8aa1'
    context.fillText(clock(tickToMs(song, bar * QUARTER * 4) / 1000), x + 4, 21)
  }
  for (const { tick, bpm } of song.tempos.slice(1)) {
    const x = geometry.x(tick)
    if (x < KEYS || x > width) continue
    context.fillStyle = '#ffd479'
    context.fillText(`♩${Math.round(bpm)}`, x + 30, 9)
  }
  if (scene.range) {
    const x1 = Math.max(KEYS, geometry.xOfMs(scene.range[0] * 1000))
    const x2 = geometry.xOfMs(scene.range[1] * 1000)
    if (x2 > KEYS) {
      context.fillStyle = 'rgba(79,184,189,.45)'
      context.fillRect(x1, 0, x2 - x1, RULER)
      context.fillStyle = 'rgba(79,184,189,.07)'
      context.fillRect(x1, RULER, x2 - x1, height - RULER)
    }
  }
  context.fillStyle = '#242836'
  context.fillRect(0, 0, KEYS, RULER)
  context.fillStyle = '#3a4050'
  for (const y of [RULER, rollBottom, laneBottom]) context.fillRect(0, y, width, 1)
}

function drawLane(context: CanvasRenderingContext2D, geometry: Geometry, scene: Scene, seen: (note: Note) => boolean) {
  const { rollBottom, laneBottom, width } = geometry
  const { song, lane, selection, analysis } = scene
  context.save()
  context.beginPath()
  context.rect(KEYS, rollBottom, width, laneBottom - rollBottom)
  context.clip()
  context.fillStyle = '#171a23'
  context.fillRect(KEYS, rollBottom, width, laneBottom - rollBottom)
  const base = geometry.laneY(0)
  for (const note of song.notes) {
    if (!seen(note)) continue
    const chosen = selection.has(note.id)
    if (lane) {
      const { x, w } = geometry.noteBox(note)
      const y = geometry.laneY((laneValue(note, song, lane) - lane.low) / (lane.high - lane.low))
      context.fillStyle = chosen ? 'rgba(79,184,189,.55)' : 'rgba(79,184,189,.25)'
      context.fillRect(x + 1, y, Math.max(2, w - 2), base - y)
      context.fillStyle = chosen ? '#d8fbff' : '#4fb8bd'
      context.fillRect(x + 1, y - 1, Math.max(2, w - 2), 2)
      if (w > 26) {
        context.font = `10px ${FONT}`
        context.fillStyle = '#aab4c8'
        context.fillText(String(Math.round(laneValue(note, song, lane))), x + 3, Math.max(rollBottom + 8, y - 8))
      }
    } else {
      const span = soundSpan(song, analysis, note)
      const points = envelopePoints(envelopeOf(note), span.length)
      context.beginPath()
      context.moveTo(geometry.xOfMs(span.start), base)
      for (const [ms, volume] of points) context.lineTo(geometry.xOfMs(span.start + ms), geometry.laneY(volume / 200))
      context.lineTo(geometry.xOfMs(span.start + span.length), base)
      context.fillStyle = chosen ? 'rgba(255,212,121,.3)' : 'rgba(255,212,121,.1)'
      context.fill()
      context.strokeStyle = chosen ? '#ffd479' : '#9c8551'
      context.lineWidth = 1.25
      context.stroke()
      if (chosen) {
        context.fillStyle = '#ffd479'
        for (const [ms, volume] of points) {
          context.beginPath()
          context.arc(geometry.xOfMs(span.start + ms), geometry.laneY(volume / 200), 4, 0, 2 * Math.PI)
          context.fill()
        }
      }
    }
  }
  if (lane) {
    context.fillStyle = 'rgba(255,255,255,.12)'
    context.fillRect(KEYS, geometry.laneY((lane.other - lane.low) / (lane.high - lane.low)), width, 1)
  }
  context.restore()
  context.fillStyle = '#1f2330'
  context.fillRect(0, rollBottom, KEYS, laneBottom - rollBottom)
  context.fillStyle = '#7f8aa1'
  context.font = `10px ${FONT}`
  context.fillText(String(lane ? lane.high : 200), 6, geometry.laneY(1))
  context.fillText(String(lane ? lane.low : 0), 6, base - 3)
}

function drawSound(context: CanvasRenderingContext2D, geometry: Geometry, scene: Scene) {
  const { laneBottom, width, height } = geometry
  const { track, issues } = scene
  const top = laneBottom + 1
  const tall = Math.floor(height - top)
  context.fillStyle = '#12141b'
  context.fillRect(0, top, width, tall)
  context.font = `11px ${FONT}`
  if (!track) {
    context.fillStyle = '#7f8aa1'
    context.fillText('渲染后在这里看波形和频谱', KEYS + 12, top + tall / 2)
    return
  }
  const wide = Math.max(1, Math.floor(width - KEYS))
  const second = (x: number) => geometry.ms(KEYS + x) / 1000 - track.start
  if (scene.below === 'spectrum') {
    const key = [second(0), second(wide), wide, tall].join()
    if (key !== spectrumKey || spectrumOwner !== track || !spectrumImage) {
      const canvas = document.createElement('canvas')
      canvas.width = wide
      canvas.height = tall
      canvas.getContext('2d')!.putImageData(drawSpectrum(track.buffer, track.gain, wide, tall, second), 0, 0)
      spectrumKey = key
      spectrumOwner = track
      spectrumImage = canvas
    }
    context.drawImage(spectrumImage, KEYS, top)
    context.fillStyle = '#aab4c8'
    for (const khz of [1, 3, 6, 10]) context.fillText(`${khz}k`, 26, top + tall * (1 - Math.sqrt(khz / 12)))
  } else {
    const samples = track.buffer.getChannelData(0)
    const middle = top + tall / 2
    context.fillStyle = '#4fb8bd'
    for (let x = 0; x < wide; x++) {
      const first = Math.floor(second(x) * track.buffer.sampleRate)
      const last = Math.ceil(second(x + 1) * track.buffer.sampleRate)
      if (last <= 0 || first >= samples.length) continue
      let low = 0
      let high = 0
      const stride = Math.max(1, Math.floor((last - first) / 200))
      for (let i = Math.max(0, first); i < Math.min(last, samples.length); i += stride) {
        if (samples[i] < low) low = samples[i]
        else if (samples[i] > high) high = samples[i]
      }
      const scale = (tall / 2 - 3) * track.gain
      context.fillRect(KEYS + x, middle - high * scale, 1, Math.max(1, (high - low) * scale))
    }
  }
  for (const issue of issues) {
    const x = geometry.xOfMs(issue.start * 1000)
    if (x < KEYS || x > width) continue
    context.fillStyle = issue.kind === 'lost' ? '#ff465a' : issue.kind === 'fault' ? '#ffaa3c' : '#be82ff'
    context.fillRect(x, top, Math.max(3, geometry.xOfMs(issue.end * 1000) - x), 4)
  }
}
