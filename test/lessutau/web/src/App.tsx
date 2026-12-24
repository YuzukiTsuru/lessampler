import { useCallback, useEffect, useMemo, useRef, useState } from 'react'
import { ChevronsUpDown, Loader2, MousePointer2, Pause, Pencil, Play, Redo2, Save, Share, Spline, Undo2, Upload } from 'lucide-react'
import { toast } from 'sonner'
import { IssuePanel } from '@/components/editor/IssuePanel'
import { NotePanel } from '@/components/editor/NotePanel'
import { PianoRoll } from '@/components/editor/PianoRoll'
import { RenderPanel, stageText, type Settings } from '@/components/editor/RenderPanel'
import { Button } from '@/components/ui/button'
import { Command, CommandEmpty, CommandInput, CommandItem, CommandList } from '@/components/ui/command'
import { Input } from '@/components/ui/input'
import { Popover, PopoverContent, PopoverTrigger } from '@/components/ui/popover'
import { ScrollArea } from '@/components/ui/scroll-area'
import { Select, SelectContent, SelectItem, SelectTrigger, SelectValue } from '@/components/ui/select'
import { Toaster } from '@/components/ui/sonner'
import { Tabs, TabsContent, TabsList, TabsTrigger } from '@/components/ui/tabs'
import { ToggleGroup, ToggleGroupItem } from '@/components/ui/toggle-group'
import { Tooltip, TooltipContent, TooltipProvider, TooltipTrigger } from '@/components/ui/tooltip'
import { api, type Analysis, type Item, type Job, type Library } from '@/lib/api'
import type { Below, Issue, Tool } from '@/lib/draw'
import { Player, type Track } from '@/lib/player'
import { clamp, clock, LANES, newId, parseClock, SNAPS, type Note, type Song } from '@/lib/song'

const EMPTY: Song = { flags: '', tempos: [{ tick: 0, bpm: 120 }], notes: [] }
const SETTINGS: Settings = { engines: ['world'], master: 'warm', join: 'smooth', dynamics: 1, vibrato: true, portamento: true }
const player = new Player()

const problem = (error: unknown) => toast.error(error instanceof Error ? error.message : String(error))
function stored<T>(name: string, other: T): T {
  try {
    const text = localStorage.getItem(`lessutau-${name}`)
    return text === null ? other : JSON.parse(text)
  } catch {
    return other
  }
}
const store = (name: string, value: unknown) => localStorage.setItem(`lessutau-${name}`, JSON.stringify(value))

function Picker({ items, value, label, onPick }: { items: Item[]; value: string; label: string; onPick: (id: string) => void }) {
  const [open, setOpen] = useState(false)
  const chosen = items.find((item) => item.id === value)
  return (
    <Popover open={open} onOpenChange={setOpen}>
      <PopoverTrigger asChild>
        <Button variant="outline" size="sm" className="max-w-52 justify-between" aria-label={label} title={value}>
          <span className="truncate">{chosen?.name ?? label}</span><ChevronsUpDown className="opacity-50" />
        </Button>
      </PopoverTrigger>
      <PopoverContent className="w-96 p-0" align="start">
        <Command filter={(text, search) => Number(search.toLowerCase().split(/\s+/).every((word) => text.toLowerCase().includes(word)))}>
          <CommandInput placeholder={`搜索${label}…`} />
          <CommandList>
            <CommandEmpty>没有找到</CommandEmpty>
            {items.map((item) => (
              <CommandItem key={item.id} value={`${item.name} ${item.id}`} onSelect={() => { setOpen(false); onPick(item.id) }}>
                <div className="min-w-0">
                  <div className="truncate">{item.name}</div>
                  <div className="truncate text-xs text-muted-foreground">{item.id}</div>
                </div>
              </CommandItem>
            ))}
          </CommandList>
        </Command>
      </PopoverContent>
    </Popover>
  )
}

function Tip({ text, children }: { text: string; children: React.ReactNode }) {
  return <Tooltip><TooltipTrigger asChild>{children}</TooltipTrigger><TooltipContent>{text}</TooltipContent></Tooltip>
}

/** The transport clock updates itself, so the page does not render again while playing. */
function Clock({ onGo }: { onGo: (seconds: number) => void }) {
  const input = useRef<HTMLInputElement>(null)
  useEffect(() => {
    const timer = setInterval(() => {
      if (input.current && document.activeElement !== input.current) input.current.value = clock(player.position)
    }, 50)
    return () => clearInterval(timer)
  }, [])
  return (
    <Input ref={input} defaultValue="0:00.00" aria-label="时间" title="输入 1:55 后回车跳转" className="h-7 w-24 text-center tabular-nums"
      onFocus={(event) => event.currentTarget.select()}
      onKeyDown={(event) => {
        if (event.key !== 'Enter') return
        const seconds = parseClock(event.currentTarget.value)
        if (seconds === null) toast.error('时间写成 1:55 或 115 这样')
        else onGo(seconds)
        event.currentTarget.blur()
      }} />
  )
}

interface History { past: Song[]; now: Song; future: Song[]; key: string }

export default function App() {
  const [library, setLibrary] = useState<Library | null>(null)
  const [songId, setSongId] = useState('')
  const [name, setName] = useState('')
  const [bank, setBank] = useState<string>(() => stored('bank', ''))
  const [history, setHistory] = useState<History>({ past: [], now: EMPTY, future: [], key: '' })
  const [dirty, setDirty] = useState(false)
  const [selection, setSelection] = useState<Set<string>>(new Set())
  const [analysis, setAnalysis] = useState<Analysis | null>(null)
  const [tool, setTool] = useState<Tool>('select')
  const [laneId, setLaneId] = useState('Intensity')
  const [snap, setSnap] = useState(60)
  const [below, setBelow] = useState<Below>('wave')
  const [range, setRange] = useState<[number, number] | null>(null)
  const [settings, setSettings] = useState<Settings>(() => ({ ...SETTINGS, ...stored('settings', {}) }))
  const [jobs, setJobs] = useState<Job[]>([])
  const [openJob, setOpenJob] = useState<string | null>(null)
  const [tracks, setTracks] = useState<Track[]>([])
  const [active, setActive] = useState('')
  const [sung, setSung] = useState<Record<string, [number, number][]>>({})
  const [playing, setPlaying] = useState(false)
  const [focus, setFocus] = useState<{ seconds: number } | null>(null)
  const [tab, setTab] = useState('note')
  const upload = useRef<HTMLInputElement>(null)
  const song = history.now

  useEffect(() => { store('settings', settings) }, [settings])
  useEffect(() => { store('bank', bank) }, [bank])

  const change = useCallback((next: Song, key = '') => {
    setDirty(true)
    setHistory((old) => ({
      past: key && key === old.key ? old.past : [...old.past.slice(-199), old.now], now: next, future: [], key,
    }))
  }, [])
  const undo = useCallback(() => setHistory((old) => old.past.length
    ? { past: old.past.slice(0, -1), now: old.past.at(-1)!, future: [old.now, ...old.future], key: '' } : old), [])
  const redo = useCallback(() => setHistory((old) => old.future.length
    ? { past: [...old.past, old.now], now: old.future[0], future: old.future.slice(1), key: '' } : old), [])

  const show = useCallback((next: Song, id: string, title: string) => {
    setHistory({ past: [], now: next, future: [], key: '' })
    setSelection(new Set())
    setAnalysis(null)
    setRange(null)
    setSongId(id)
    setName(title)
    setDirty(false)
  }, [])

  const close = useCallback(() => {
    player.setTracks([], '')
    setPlaying(false)
    setTracks([])
    setSung({})
    setOpenJob(null)
  }, [])

  const openSong = useCallback(async (id: string, title: string) => {
    try {
      const read = await api.song(id)
      show({ ...read, notes: read.notes.map((note) => ({ ...note, id: newId() })) }, id, title)
      store('song', id)
      close()
      player.seek(0)
    } catch (error) {
      problem(error)
    }
  }, [show, close])

  const refresh = useCallback(async () => {
    const found = await api.library()
    setLibrary(found)
    return found
  }, [])

  useEffect(() => {
    refresh().then((found) => {
      setBank((old) => (found.banks.some((item) => item.id === old) ? old : (found.banks[0]?.id ?? '')))
      setSettings((old) => ({ ...old, engines: old.engines.filter((id) => found.engines.some((engine) => engine.id === id)) }))
      const last = found.songs.find((item) => item.id === stored('song', '')) ?? found.songs[0]
      if (last) void openSong(last.id, last.name)
    }).catch(problem)
  }, [refresh, openSong])

  // The host decides samples, timing and pitch, so ask it after every edit.
  const { vibrato, portamento } = settings
  useEffect(() => {
    if (!bank || !song.notes.length) return
    const stop = new AbortController()
    const timer = setTimeout(() => {
      api.analyze(song, bank, vibrato, portamento, stop.signal).then(setAnalysis).catch((error) => {
        if (!stop.signal.aborted) { setAnalysis(null); problem(error) }
      })
    }, 150)
    return () => { clearTimeout(timer); stop.abort() }
  }, [song, bank, vibrato, portamento])

  const busy = jobs.some((job) => job.state === 'queued' || job.state === 'running')
  useEffect(() => {
    let live = true
    const poll = () => api.renders().then((next) => live && setJobs((old) => (JSON.stringify(old) === JSON.stringify(next) ? old : next))).catch(() => {})
    void poll()
    const timer = setInterval(poll, busy ? 700 : 5000)
    return () => { live = false; clearInterval(timer) }
  }, [busy])

  const job = jobs.find((item) => item.id === openJob) ?? null
  const ready = job?.versions.filter((version) => !version.error) ?? []
  const readyKey = ready.map((version) => version.id).join()
  const pitchKey = ready.filter((version) => version.f0).map((version) => version.id).join()

  // Versions appear one by one while a render runs; keep playing when one is added.
  useEffect(() => {
    if (!openJob || !readyKey) return
    let live = true
    player.load(openJob, ready).then((loaded) => {
      if (!live) return
      const next = loaded.some((track) => track.key === player.active) ? player.active : loaded.at(-1)!.key
      player.setTracks(loaded, next)
      setTracks(loaded)
      setActive(next)
    }).catch(problem)
    return () => { live = false }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [openJob, readyKey])
  useEffect(() => {
    if (!openJob || !pitchKey) return
    let live = true
    Promise.all(pitchKey.split(',').map(async (id) => [id, await api.f0(openJob, id)] as const))
      .then((all) => { if (live) setSung(Object.fromEntries(all)) }).catch(problem)
    return () => { live = false }
  }, [openJob, pitchKey])

  const open = useCallback((target: Job) => {
    if (target.id === openJob) return
    setSung({})
    setTracks([])
    player.setTracks([], player.active)
    setOpenJob(target.id)
    setTab('issues')
  }, [openJob])

  const render = useCallback(async (part: boolean) => {
    try {
      const started = await api.render(song, name || '未命名', bank, { ...settings, range: part ? range : null })
      setJobs((old) => [started, ...old])
      setSung({})
      setTracks([])
      player.setTracks([], player.active)
      setOpenJob(started.id)
      setTab('render')
    } catch (error) {
      problem(error)
    }
  }, [song, name, bank, settings, range])

  const go = useCallback((seconds: number) => { player.seek(seconds); setFocus({ seconds }) }, [])
  const toggle = useCallback(() => {
    if (player.playing) player.stop()
    else if (player.tracks.length) {
      const at = player.position
      player.play(range && (at < range[0] || at >= range[1]) ? range[0] : at)
    } else toast.info('先渲染，再播放')
    setPlaying(player.playing)
  }, [range])
  useEffect(() => {
    const timer = setInterval(() => setPlaying(player.playing), 200)
    return () => clearInterval(timer)
  }, [])
  const choose = useCallback((key: string) => { player.choose(key); setActive(key) }, [])

  const setMarks = useCallback((marks: Job['marks']) => {
    if (!openJob) return
    setJobs((old) => old.map((item) => (item.id === openJob ? { ...item, marks } : item)))
    api.marks(openJob, marks).catch(problem)
  }, [openJob])
  const mark = useCallback(() => {
    if (!job) { toast.info('先打开一个渲染'); return }
    const at = { start_s: Math.round(player.position * 1000) / 1000, text: '' }
    setMarks([...job.marks, at].sort((a, b) => a.start_s - b.start_s))
    toast.success(`已标记 ${clock(at.start_s)}`)
  }, [job, setMarks])

  const edit = useCallback((apply: (note: Note) => Note, key: string) => {
    change({ ...song, notes: song.notes.map((note) => (selection.has(note.id) ? apply(note) : note)) }, `${key}:${[...selection].join()}`)
  }, [change, song, selection])

  const save = useCallback(async () => {
    try {
      const saved = await api.save(song, name || '未命名')
      setDirty(false)
      setSongId(saved.id)
      store('song', saved.id)
      await refresh()
      toast.success('已保存到 lessutau 的歌曲文件夹')
    } catch (error) {
      problem(error)
    }
  }, [song, name, refresh])

  useEffect(() => {
    const press = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement
      if (target.closest('input, textarea, [contenteditable], [role=dialog], [role=listbox]')) return
      const command = event.ctrlKey || event.metaKey
      const key = event.key.toLowerCase()
      const number = Number(event.key)
      if (key === ' ') toggle()
      else if (command && key === 'z') { if (event.shiftKey) redo(); else undo() }
      else if (command && key === 'y') redo()
      else if (command && key === 's') void save()
      else if (command && key === 'a') setSelection(new Set(song.notes.map((note) => note.id)))
      else if (command || event.altKey) return
      else if (key === 'v') setTool('select')
      else if (key === 'p') setTool('pitch')
      else if (key === 'b') setTool('draw')
      else if (key === 'm') mark()
      else if (key === 'escape') { setSelection(new Set()); setRange(null) }
      else if (number >= 1 && number <= tracks.length) choose(tracks[number - 1].key)
      else if ((key === 'delete' || key === 'backspace') && selection.size) {
        change({ ...song, notes: song.notes.filter((note) => !selection.has(note.id)) })
        setSelection(new Set())
      } else if ((key === 'arrowup' || key === 'arrowdown') && selection.size && !target.closest('[role=slider], [role=tab], [role=radio]')) {
        const by = (key === 'arrowup' ? 1 : -1) * (event.shiftKey ? 12 : 1)
        edit((note) => ({ ...note, midi: clamp(note.midi + by, 12, 119) }), 'transpose')
      } else return
      event.preventDefault()
    }
    window.addEventListener('keydown', press)
    return () => window.removeEventListener('keydown', press)
  }, [toggle, undo, redo, save, mark, choose, change, edit, song, selection, tracks])

  useEffect(() => {
    if (!dirty) return
    const warn = (event: BeforeUnloadEvent) => event.preventDefault()
    window.addEventListener('beforeunload', warn)
    return () => window.removeEventListener('beforeunload', warn)
  }, [dirty])

  const leave = () => !dirty || window.confirm('当前修改还没有保存，要放弃吗？')
  const version = job?.versions.find((item) => item.id === active) ?? null
  const issues = useMemo<Issue[]>(() => job ? [
    ...(version?.lost ?? []).map((hit) => ({ start: hit.start_s, end: hit.end_s, kind: 'lost' as const, text: hit.lyric })),
    ...(job.faults ?? []).map((fault) => ({ start: fault.start_s, end: fault.end_s, kind: 'fault' as const, text: fault.lyric })),
    ...job.marks.map((item) => ({ start: item.start_s, end: item.start_s + 0.03, kind: 'mark' as const, text: item.text })),
  ] : [], [job, version])
  const chosen = useMemo(() => song.notes.filter((note) => selection.has(note.id)), [song, selection])
  const running = jobs.find((item) => item.state === 'running')
  const nothing: [number, number][] = useMemo(() => [], [])

  return (
    <TooltipProvider>
      <div className="flex h-full flex-col">
        <header className="flex flex-wrap items-center gap-2 border-b bg-card px-3 py-2">
          <span className="mr-1 font-semibold">less<span className="text-primary">utau</span></span>
          <Picker items={library?.songs ?? []} value={songId} label="歌曲" onPick={(id) => {
            const item = library?.songs.find((other) => other.id === id)
            if (item && leave()) void openSong(id, item.name)
          }} />
          <Picker items={library?.banks ?? []} value={bank} label="音源" onPick={setBank} />
          <input ref={upload} type="file" accept=".ust" className="hidden" aria-label="导入 UST 文件" onChange={async (event) => {
            const file = event.currentTarget.files?.[0]
            event.currentTarget.value = ''
            if (!file || !leave()) return
            try {
              const { id } = await api.upload(file)
              await refresh()
              await openSong(id, file.name.replace(/\.ust$/i, ''))
            } catch (error) {
              problem(error)
            }
          }} />
          <Tip text="导入 UST"><Button size="icon-sm" variant="ghost" aria-label="导入 UST" onClick={() => upload.current?.click()}><Upload /></Button></Tip>
          <Tip text="保存 (Ctrl+S)，不会改动原文件"><Button size="icon-sm" variant="ghost" aria-label="保存" onClick={save}><Save /></Button></Tip>
          <Tip text="导出 UST"><Button size="icon-sm" variant="ghost" aria-label="导出 UST" onClick={async () => {
            try {
              const link = document.createElement('a')
              link.href = URL.createObjectURL(await api.exportUst(song, name || 'song'))
              link.download = `${name || 'song'}.ust`
              link.click()
              setTimeout(() => URL.revokeObjectURL(link.href), 1000)
            } catch (error) {
              problem(error)
            }
          }}><Share /></Button></Tip>
          <Tip text="撤销 (Ctrl+Z)"><Button size="icon-sm" variant="ghost" aria-label="撤销" disabled={!history.past.length} onClick={undo}><Undo2 /></Button></Tip>
          <Tip text="重做 (Ctrl+Y)"><Button size="icon-sm" variant="ghost" aria-label="重做" disabled={!history.future.length} onClick={redo}><Redo2 /></Button></Tip>

          <div className="mx-auto flex items-center gap-2">
            <Button size="icon-sm" aria-label={playing ? '暂停' : '播放'} title="空格" onClick={toggle}>{playing ? <Pause /> : <Play />}</Button>
            <Clock onGo={go} />
            {tracks.length > 0 && (
              <ToggleGroup type="single" size="sm" variant="outline" value={active} aria-label="版本" onValueChange={(key) => key && choose(key)}>
                {tracks.map((track, i) => (
                  <ToggleGroupItem key={track.key} value={track.key} className="data-[state=on]:bg-primary data-[state=on]:text-primary-foreground">
                    <span className="opacity-60">{i + 1}</span>{job?.versions.find((item) => item.id === track.key)?.label}
                  </ToggleGroupItem>
                ))}
              </ToggleGroup>
            )}
          </div>

          {running && <span className="flex items-center gap-1 text-xs text-muted-foreground"><Loader2 className="size-3 animate-spin" />{stageText(running, library)}</span>}
          {range && <Button size="sm" variant="secondary" disabled={!settings.engines.length} onClick={() => render(true)}>渲染选区 {clock(range[0])}–{clock(range[1])}</Button>}
          <Button size="sm" disabled={!bank || !song.notes.length || !settings.engines.length} onClick={() => render(false)}>渲染整首</Button>
        </header>

        <div className="flex min-h-0 flex-1">
          <main className="flex min-w-0 flex-1 flex-col">
            <div className="flex flex-wrap items-center gap-3 border-b px-3 py-1.5">
              <ToggleGroup type="single" size="sm" variant="outline" value={tool} aria-label="工具" onValueChange={(value) => value && setTool(value as Tool)}>
                <ToggleGroupItem value="select" title="V"><MousePointer2 />选择</ToggleGroupItem>
                <ToggleGroupItem value="pitch" title="P"><Spline />音高</ToggleGroupItem>
                <ToggleGroupItem value="draw" title="B"><Pencil />画音符</ToggleGroupItem>
              </ToggleGroup>
              <Select value={String(snap)} onValueChange={(value) => setSnap(Number(value))}>
                <SelectTrigger size="sm" className="w-28" aria-label="吸附"><SelectValue /></SelectTrigger>
                <SelectContent>{SNAPS.map(({ ticks, label }) => <SelectItem key={ticks} value={String(ticks)}>{label}</SelectItem>)}</SelectContent>
              </Select>
              <Select value={laneId} onValueChange={setLaneId}>
                <SelectTrigger size="sm" className="w-36" aria-label="参数栏"><SelectValue /></SelectTrigger>
                <SelectContent>
                  {LANES.map((lane) => <SelectItem key={lane.id} value={lane.id}>{lane.label}</SelectItem>)}
                  <SelectItem value="envelope">包络</SelectItem>
                </SelectContent>
              </Select>
              <ToggleGroup type="single" size="sm" variant="outline" value={below} aria-label="下方显示" onValueChange={(value) => value && setBelow(value as Below)}>
                <ToggleGroupItem value="wave">波形</ToggleGroupItem>
                <ToggleGroupItem value="spectrum">频谱</ToggleGroupItem>
              </ToggleGroup>
              <span className="flex items-center gap-1.5 text-xs text-muted-foreground"><i className="h-0.5 w-4 bg-[#ffd479]" />目标音高</span>
              <span className="flex items-center gap-1.5 text-xs text-muted-foreground"><i className="h-0.5 w-4 bg-[#ff6fae]" />实际唱出</span>
              <span className="ml-auto text-xs text-muted-foreground">Ctrl + 滚轮缩放 · 在时间轴上拖动选区</span>
            </div>
            <div className="min-h-0 flex-1">
              <PianoRoll song={song} analysis={analysis} selection={selection} onSelect={setSelection} onChange={change} tool={tool}
                lane={LANES.find((lane) => lane.id === laneId) ?? null} snap={snap} range={range} onRange={setRange} player={player}
                track={tracks.find((track) => track.key === active) ?? null} sung={sung[active] ?? nothing} below={below} issues={issues} focus={focus} />
            </div>
          </main>
          <aside className="flex w-80 shrink-0 flex-col border-l bg-card">
            <Tabs value={tab} onValueChange={setTab} className="min-h-0 flex-1 gap-0">
              <TabsList className="m-2 w-[calc(100%-1rem)]">
                <TabsTrigger value="note">音符</TabsTrigger>
                <TabsTrigger value="render">渲染</TabsTrigger>
                <TabsTrigger value="issues">问题{issues.length > 0 && ` ${issues.length}`}</TabsTrigger>
              </TabsList>
              <ScrollArea className="min-h-0 flex-1 [&_[data-slot=scroll-area-viewport]>div]:block!">
                <TabsContent value="note"><NotePanel song={song} notes={chosen} analysis={analysis} onEdit={edit} /></TabsContent>
                <TabsContent value="render">
                  {library && <RenderPanel library={library} settings={settings} onSettings={setSettings} jobs={jobs} open={openJob} onOpen={open}
                    onCancel={(item) => api.cancel(item.id).catch(problem)}
                    onDelete={(item) => {
                      if (!window.confirm(`删除「${item.name}」的这次渲染？`)) return
                      if (item.id === openJob) close()
                      api.remove(item.id).then(() => setJobs((old) => old.filter((other) => other.id !== item.id))).catch(problem)
                    }}
                    onLoadSong={async (item) => {
                      if (!leave()) return
                      try {
                        show(await api.renderedSong(item.id), '', item.name)
                        if (library.banks.some((other) => other.id === item.bank_id)) setBank(item.bank_id)
                        if (item.versions.length) open(item)
                      } catch (error) {
                        problem(error)
                      }
                    }} />}
                </TabsContent>
                <TabsContent value="issues"><IssuePanel job={job} version={version} onGo={go} onMark={mark} onMarks={setMarks} /></TabsContent>
              </ScrollArea>
            </Tabs>
            {library?.built && <p className="border-t px-3 py-1.5 text-xs text-muted-foreground">lessampler 编译于 {new Date(library.built * 1000).toLocaleString('zh-CN')}</p>}
          </aside>
        </div>
        <footer className="border-t bg-card px-3 py-1 text-xs text-muted-foreground">
          {name || '未命名'}{dirty && ' · 未保存'} · {song.notes.length} 个音符 · ♩{Math.round(song.tempos[0].bpm)}
          {analysis && analysis.missing.length > 0 && <span className="text-destructive"> · {analysis.missing.length} 个歌词音源里没有</span>}
          <span className="float-right">空格播放 · 1–{Math.max(2, tracks.length)} 切换版本 · M 标记</span>
        </footer>
      </div>
      <Toaster theme="dark" position="top-center" />
    </TooltipProvider>
  )
}
