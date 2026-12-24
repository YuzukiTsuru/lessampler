import type { Song } from './song'

export interface Item { id: string; name: string; saved?: boolean }
export interface Library {
  songs: Item[]
  banks: Item[]
  engines: { id: string; label: string }[]
  /** When the lessampler binary was built, in seconds since 1970. */
  built: number | null
}
export interface NoteInfo {
  alias: string
  sample: string
  start_ms: number
  duration_ms: number
  preutterance_ms: number
  overlap_ms: number
  consonant_ms: number
  length_ms: number
  /** Semitones, one value every pitch_step_ms. */
  pitch: number[]
  vibrato: number[] | null
}
export interface Analysis {
  pitch_step_ms: number
  end_ms: number
  notes: Record<string, NoteInfo>
  missing: string[]
  breaths: string[]
}
export interface Fault { start_s: number; end_s: number; kind: string; amount: number; unit: string; lyric: string }
export interface Lost { start_s: number; end_s: number; lyric: string; lost_ms: number; unvoiced_ms: number }
export interface Mark { start_s: number; text: string }
export interface Version {
  id: string
  label: string
  start_s: number
  seconds: number
  error: string
  f0: boolean
  lost: Lost[] | null
}
export interface RenderOptions {
  engines: string[]
  range: [number, number] | null
  master: string
  join: string
  dynamics: number
  vibrato: boolean
  portamento: boolean
}
export interface Job extends RenderOptions {
  id: string
  name: string
  bank_id: string
  bank_name: string
  created: number
  state: 'queued' | 'running' | 'done' | 'failed' | 'cancelled'
  stage: string
  done: number
  total: number
  error: string
  warnings: string[]
  versions: Version[]
  faults: Fault[] | null
  marks: Mark[]
}

async function ask(path: string, options?: RequestInit): Promise<Response> {
  let reply: Response
  try {
    reply = await fetch(path, options)
  } catch (error) {
    if (options?.signal?.aborted) throw error
    throw new Error('连不上 lessutau 服务', { cause: error })
  }
  if (!reply.ok) {
    const body = await reply.json().catch(() => null)
    throw new Error(body?.error ?? `服务出错 (${reply.status})`)
  }
  return reply
}

const post = (path: string, body: unknown, signal?: AbortSignal) =>
  ask(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body), signal })
const path = (text: string) => encodeURIComponent(text)

export const api = {
  library: async (): Promise<Library> => (await ask('/api/library')).json(),
  song: async (id: string): Promise<Omit<Song, 'notes'> & { notes: Omit<Song['notes'][number], 'id'>[] }> =>
    (await ask(`/api/song/${path(id)}`)).json(),
  upload: async (file: File): Promise<{ id: string }> =>
    (await ask(`/api/upload/${path(file.name)}`, {
      method: 'POST', headers: { 'Content-Type': 'application/octet-stream' }, body: file,
    })).json(),
  analyze: async (song: Song, bank: string, vibrato: boolean, portamento: boolean, signal: AbortSignal): Promise<Analysis> =>
    (await post('/api/analyze', { song, bank, vibrato, portamento }, signal)).json(),
  save: async (song: Song, name: string): Promise<{ id: string }> => (await post('/api/save', { song, name })).json(),
  exportUst: async (song: Song, name: string): Promise<Blob> => (await post('/api/export', { song, name })).blob(),
  render: async (song: Song, name: string, bank: string, options: RenderOptions): Promise<Job> =>
    (await post('/api/render', { song, name, bank, ...options })).json(),
  renders: async (): Promise<Job[]> => (await ask('/api/renders')).json(),
  cancel: (id: string) => post(`/api/render/${id}/cancel`, {}),
  remove: (id: string) => post(`/api/render/${id}/delete`, {}),
  marks: (id: string, marks: Mark[]) => post(`/api/render/${id}/marks`, { marks }),
  renderedSong: async (id: string): Promise<Song> => (await ask(`/api/render/${id}/song.json`)).json(),
  audio: async (id: string, version: string): Promise<ArrayBuffer> => (await ask(audioUrl(id, version))).arrayBuffer(),
  f0: async (id: string, version: string): Promise<[number, number][]> => (await ask(`/api/render/${id}/${version}.f0`)).json(),
}

export const audioUrl = (id: string, version: string) => `/api/render/${id}/${version}.wav`
