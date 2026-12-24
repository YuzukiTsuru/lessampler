import { api } from './api'

export interface Track {
  key: string
  start: number
  buffer: AudioBuffer
  /** Gain that brings every track of a render to the same loudness. */
  gain: number
}

function level(buffer: AudioBuffer): number {
  const samples = buffer.getChannelData(0)
  let sum = 0
  for (let i = 0; i < samples.length; i += 4) sum += samples[i] * samples[i]
  return Math.sqrt((sum * 4) / Math.max(1, samples.length))
}

/** Plays the versions of one render together and lets one of them through, so switching never skips. */
export class Player {
  private context: AudioContext | null = null
  private sources: { key: string; node: AudioBufferSourceNode; gain: GainNode }[] = []
  private startedAt = 0
  private from = 0
  tracks: Track[] = []
  active = ''
  playing = false

  private get audio() {
    this.context ??= new AudioContext()
    return this.context
  }

  async load(job: string, versions: { id: string; start_s: number }[]): Promise<Track[]> {
    const tracks = await Promise.all(versions.map(async (version) => ({
      key: version.id,
      start: version.start_s,
      buffer: await this.audio.decodeAudioData(await api.audio(job, version.id)),
      gain: 1,
    })))
    const levels = tracks.map((track) => level(track.buffer))
    const quietest = Math.min(...levels.filter((value) => value > 1e-4))
    tracks.forEach((track, i) => { track.gain = levels[i] > 1e-4 ? quietest / levels[i] : 1 })
    return tracks
  }

  setTracks(tracks: Track[], active: string) {
    const position = this.position
    const playing = this.playing
    this.stop()
    this.tracks = tracks
    this.active = active
    if (playing && tracks.length) this.play(position)
    else this.from = position
  }

  get position() {
    if (!this.playing || !this.context) return this.from
    return this.from + Math.max(0, this.context.currentTime - this.startedAt)
  }

  get end() {
    return this.tracks.reduce((end, track) => Math.max(end, track.start + track.buffer.duration), 0)
  }

  play(from: number) {
    this.stop()
    if (!this.tracks.length) return
    const context = this.audio
    void context.resume()
    const first = Math.min(...this.tracks.map((track) => track.start))
    this.from = from < first || from >= this.end - 0.02 ? first : from
    this.startedAt = context.currentTime + 0.03
    for (const track of this.tracks) {
      const node = context.createBufferSource()
      node.buffer = track.buffer
      const gain = context.createGain()
      gain.gain.value = track.key === this.active ? track.gain : 0
      node.connect(gain).connect(context.destination)
      const inside = this.from - track.start
      if (inside < track.buffer.duration) node.start(this.startedAt + Math.max(0, -inside), Math.max(0, inside))
      this.sources.push({ key: track.key, node, gain })
    }
    this.playing = true
  }

  stop() {
    this.from = this.position
    this.playing = false
    for (const { node, gain } of this.sources) {
      node.disconnect()
      gain.disconnect()
    }
    this.sources = []
  }

  seek(seconds: number) {
    if (this.playing) this.play(seconds)
    else this.from = Math.max(0, seconds)
  }

  choose(key: string) {
    this.active = key
    for (const source of this.sources) {
      const track = this.tracks.find((item) => item.key === source.key)
      source.gain.gain.setTargetAtTime(source.key === key ? (track?.gain ?? 1) : 0, this.audio.currentTime, 0.005)
    }
  }
}
