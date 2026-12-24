export interface Note {
  id: string
  tick: number
  length: number
  midi: number
  lyric: string
  /** The other UST fields of the note, by their UST names. */
  fields: Record<string, string>
}
export interface Song {
  flags: string
  tempos: { tick: number; bpm: number }[]
  notes: Note[]
}

export const QUARTER = 480
const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
export const noteName = (midi: number) => `${NAMES[((midi % 12) + 12) % 12]}${Math.floor(midi / 12) - 1}`
export const isBlack = (midi: number) => NAMES[((midi % 12) + 12) % 12].endsWith('#')
export const newId = () => Math.random().toString(36).slice(2, 12)
export const clamp = (value: number, low: number, high: number) => Math.min(high, Math.max(low, value))

export function tickToMs(song: Song, tick: number): number {
  let ms = 0
  for (let i = 0; i < song.tempos.length; i++) {
    const { tick: from, bpm } = song.tempos[i]
    const to = song.tempos[i + 1]?.tick ?? Infinity
    const rate = 60000 / (bpm * QUARTER)
    if (tick <= to) return ms + (tick - from) * rate
    ms += (to - from) * rate
  }
  return ms
}

export function msToTick(song: Song, ms: number): number {
  let at = 0
  for (let i = 0; i < song.tempos.length; i++) {
    const { tick: from, bpm } = song.tempos[i]
    const to = song.tempos[i + 1]?.tick ?? Infinity
    const rate = 60000 / (bpm * QUARTER)
    if (to === Infinity || ms <= at + (to - from) * rate) return from + (ms - at) / rate
    at += (to - from) * rate
  }
  return 0
}

export const songEnd = (song: Song) => song.notes.reduce((end, note) => Math.max(end, note.tick + note.length), 0)

/** UST sings one note at a time: the moved notes stay, the others make room. */
export function settle(notes: Note[], moved: Set<string>): Note[] {
  const sorted = [...notes].sort((a, b) => a.tick - b.tick || Number(moved.has(b.id)) - Number(moved.has(a.id)))
  const result: Note[] = []
  for (let note of sorted) {
    const last = result.at(-1)
    if (last && last.tick + last.length > note.tick) {
      if (moved.has(last.id) && !moved.has(note.id)) {
        const cut = last.tick + last.length - note.tick
        if (note.length - cut < 30) continue
        note = { ...note, tick: note.tick + cut, length: note.length - cut }
      } else if (note.tick - last.tick < 30) {
        result.pop()
      } else {
        result[result.length - 1] = { ...last, length: note.tick - last.tick }
      }
    }
    result.push(note)
  }
  return result
}

export function setField(note: Note, name: string, value: string | null): Note {
  const fields = { ...note.fields }
  if (value === null || value === '') delete fields[name]
  else fields[name] = value
  return { ...note, fields }
}
export const numberField = (note: Note, name: string, other: number) => {
  const value = parseFloat(note.fields[name] ?? '')
  return Number.isFinite(value) ? value : other
}
const short = (value: number) => String(Math.round(value * 10) / 10)

// Pitch points. x: ms from the start of the note. y: semitones from its key.

export interface PitchPoint { x: number; y: number; shape: string }

export function pitchPoints(note: Note): PitchPoint[] {
  const { PBS = '', PBW = '', PBY = '', PBM = '' } = note.fields
  if (!PBS && !PBW && !PBY) return []
  const [x = 0, y = 0] = PBS.split(/[;,]/).map((text) => parseFloat(text) || 0)
  const widths = PBW.split(',').filter((text) => text.trim()).map((text) => parseFloat(text) || 0)
  // As in the host: empty heights are dropped, missing ones are 0.
  const heights = PBY.split(',').filter((text) => text.trim()).map((text) => parseFloat(text) || 0)
  const shapes = PBM.split(',')
  const points = [{ x, y: y / 10, shape: '' }]
  widths.forEach((width, i) => {
    points.push({ x: points[i].x + width, y: (heights[i] ?? 0) / 10, shape: (shapes[i] ?? '').trim() })
  })
  return points
}

export function withPitchPoints(note: Note, points: PitchPoint[] | null): Note {
  const fields = { ...note.fields }
  for (const name of ['PBS', 'PBW', 'PBY', 'PBM']) delete fields[name]
  if (points && points.length > 0) {
    fields.PBS = `${short(points[0].x)};${short(points[0].y * 10)}`
    if (points.length > 1) {
      fields.PBW = points.slice(1).map((point, i) => short(point.x - points[i].x)).join(',')
      fields.PBY = points.slice(1).map((point) => short(point.y * 10)).join(',')
      if (points.some((point) => point.shape)) fields.PBM = points.slice(1).map((point) => point.shape).join(',')
    }
  }
  return { ...note, fields }
}
export const defaultPitchPoints = (): PitchPoint[] => [{ x: -40, y: 0, shape: '' }, { x: 40, y: 0, shape: '' }]

// Vibrato: length %, period ms, depth cents, fade in %, fade out %, phase %.

export type Vibrato = [number, number, number, number, number, number]
export type VibratoMode = 'auto' | 'on' | 'off'
export const DEFAULT_VIBRATO: Vibrato = [65, 180, 35, 20, 20, 0]

export function vibratoOf(note: Note): { mode: VibratoMode; value: Vibrato } {
  const text = note.fields.VBR ?? ''
  if (!text) return { mode: 'auto', value: DEFAULT_VIBRATO }
  const parts = text.split(',').map((part) => parseFloat(part) || 0)
  const value = [0, 1, 2, 3, 4, 5].map((i) => parts[i] ?? 0) as Vibrato
  return value[0] > 0 && value[2] > 0 ? { mode: 'on', value } : { mode: 'off', value: DEFAULT_VIBRATO }
}
export const withVibrato = (note: Note, mode: VibratoMode, value: Vibrato = DEFAULT_VIBRATO) =>
  setField(note, 'VBR', mode === 'auto' ? null : mode === 'off' ? '0,0,0' : [...value.map(short), '0'].join(','))

// Envelope: four points, plus an optional fifth one after the second.

export interface Envelope { p: [number, number, number, number]; v: [number, number, number, number]; fifth: [number, number] | null }

export function envelopeOf(note: Note): Envelope {
  const parts = (note.fields.Envelope || '0,5,35,0,100,100,0,%,0,10,100').split(',').filter((part) => part.trim() !== '%')
  const at = (i: number, other: number) => {
    const value = parseFloat(parts[i] ?? '')
    return Number.isFinite(value) ? value : other
  }
  return {
    p: [at(0, 0), at(1, 5), at(2, 35), at(7, 0)],
    v: [at(3, 0), at(4, 100), at(5, 100), at(6, 0)],
    fifth: parts.length > 9 ? [at(8, 10), at(9, 100)] : null,
  }
}
export function withEnvelope(note: Note, { p, v, fifth }: Envelope): Note {
  const parts = [p[0], p[1], p[2], ...v].map(short)
  if (fifth || p[3]) parts.push('%', short(p[3]))
  if (fifth) parts.push(short(fifth[0]), short(fifth[1]))
  return setField(note, 'Envelope', parts.join(','))
}
/** The points as [ms from the start of the sound, percent]. */
export function envelopePoints({ p, v, fifth }: Envelope, length: number): [number, number][] {
  const points: [number, number][] = [[p[0], v[0]], [p[0] + p[1], v[1]]]
  if (fifth) points.push([p[0] + p[1] + fifth[0], fifth[1]])
  points.push([length - p[3] - p[2], v[2]], [length - p[3], v[3]])
  return points
}

// Voice styles are capital letters in the UST flags; other flags stay as they are.

export type Style = 'C' | 'Y' | 'G'
const styleFlag = (style: Style) => new RegExp(`${style}(\\d+(?:\\.\\d+)?)?`)

export function styleOf(note: Note, song: Song, style: Style): number {
  const flags = note.fields.Flags ?? song.flags
  const match = flags.split('>')[0].match(styleFlag(style))
  return match ? parseFloat(match[1] ?? '100') : 0
}
export function withStyle(note: Note, song: Song, style: Style, value: number): Note {
  const flags = note.fields.Flags ?? song.flags
  const rest = flags.split('>')[0].replace(styleFlag(style), '')
  // A zero must be written when the song's own flags would otherwise return.
  const text = rest + (value > 0 || styleOf({ ...note, fields: {} }, song, style) > 0 ? `${style}${Math.round(value)}` : '')
  return setField(note, 'Flags', text)
}

export interface Lane { id: string; label: string; low: number; high: number; other: number }
export const LANES: Lane[] = [
  { id: 'Intensity', label: '音量', low: 0, high: 200, other: 100 },
  { id: 'Velocity', label: '辅音速度', low: 0, high: 200, other: 100 },
  { id: 'Modulation', label: '原声音高起伏', low: 0, high: 100, other: 0 },
  { id: 'C', label: '清亮', low: 0, high: 100, other: 0 },
  { id: 'Y', label: '哭腔', low: 0, high: 100, other: 0 },
  { id: 'G', label: '咆哮', low: 0, high: 100, other: 0 },
]
const isStyle = (id: string): id is Style => id === 'C' || id === 'Y' || id === 'G'
export function laneValue(note: Note, song: Song, lane: Lane): number {
  if (isStyle(lane.id)) return styleOf(note, song, lane.id)
  const old = lane.id === 'Modulation' ? numberField(note, 'Moduration', lane.other) : lane.other
  return numberField(note, lane.id, old)
}
export const withLane = (note: Note, song: Song, lane: Lane, value: number): Note =>
  isStyle(lane.id) ? withStyle(note, song, lane.id, value) : setField(note, lane.id, String(Math.round(value)))

export function clock(seconds: number): string {
  const whole = Math.max(0, seconds)
  return `${Math.floor(whole / 60)}:${(whole % 60).toFixed(2).padStart(5, '0')}`
}
/** Read "1:55", "1:55.3" or "115" as seconds. */
export function parseClock(text: string): number | null {
  const match = text.trim().replace('：', ':').match(/^(?:(\d+):)?(\d+(?:\.\d+)?)$/)
  return match ? Number(match[1] ?? 0) * 60 + Number(match[2]) : null
}

export const SNAPS = [
  { ticks: QUARTER, label: '1/4' }, { ticks: QUARTER / 2, label: '1/8' }, { ticks: QUARTER / 4, label: '1/16' },
  { ticks: QUARTER / 8, label: '1/32' }, { ticks: QUARTER / 3, label: '1/8 三连' }, { ticks: 5, label: '自由' },
]
