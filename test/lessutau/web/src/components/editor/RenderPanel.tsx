import { Download, FolderOpen, Square, Trash2 } from 'lucide-react'
import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Checkbox } from '@/components/ui/checkbox'
import { Label } from '@/components/ui/label'
import { Progress } from '@/components/ui/progress'
import { Select, SelectContent, SelectItem, SelectTrigger, SelectValue } from '@/components/ui/select'
import { Separator } from '@/components/ui/separator'
import { Slider } from '@/components/ui/slider'
import { Switch } from '@/components/ui/switch'
import { audioUrl, type Job, type Library, type RenderOptions } from '@/lib/api'
import { clock } from '@/lib/song'

export type Settings = Omit<RenderOptions, 'range'>

interface Props {
  library: Library
  settings: Settings
  onSettings: (settings: Settings) => void
  jobs: Job[]
  open: string | null
  onOpen: (job: Job) => void
  onCancel: (job: Job) => void
  onDelete: (job: Job) => void
  onLoadSong: (job: Job) => void
}

const MASTERS = [['none', '无'], ['natural', '自然'], ['warm', '温暖'], ['power', '有力']]
const STAGES: Record<string, string> = { notes: '渲染音符', world: 'WORLD 母带', pitch: '测量音高', check: '检查问题' }
const STATES: Record<Job['state'], string> = { queued: '排队中', running: '渲染中', done: '完成', failed: '失败', cancelled: '已停止' }

export function stageText(job: Job, library: Library | null) {
  if (job.state !== 'running') return STATES[job.state]
  const engine = library?.engines.find((item) => item.id === job.stage && item.id !== 'world')
  const name = engine ? `${engine.label} Polish` : (STAGES[job.stage] ?? '准备中')
  return job.stage === 'notes' && job.total ? `${name} ${job.done}/${job.total}` : name
}

export function RenderPanel({ library, settings, onSettings, jobs, open, onOpen, onCancel, onDelete, onLoadSong }: Props) {
  const set = (change: Partial<Settings>) => onSettings({ ...settings, ...change })
  return (
    <div className="space-y-4 p-4">
      <section className="space-y-3">
        <h3 className="text-sm font-medium">要渲染的版本</h3>
        {library.engines.map((engine) => (
          <div key={engine.id} className="flex items-center gap-2">
            <Checkbox id={`engine-${engine.id}`} checked={settings.engines.includes(engine.id)}
              onCheckedChange={(checked) => set({
                engines: checked ? [...settings.engines, engine.id] : settings.engines.filter((id) => id !== engine.id),
              })} />
            <Label htmlFor={`engine-${engine.id}`}>{engine.id === 'world' ? 'WORLD（不 Polish）' : `${engine.label} Polish`}</Label>
          </div>
        ))}
        {library.engines.length === 1 && <p className="text-xs text-muted-foreground">没有找到神经模型。启动时用 --models 指定文件夹。</p>}
      </section>
      <section className="space-y-3">
        <div className="flex items-center justify-between">
          <Label>母带</Label>
          <Select value={settings.master} onValueChange={(master) => set({ master })}>
            <SelectTrigger size="sm" className="w-28" aria-label="母带"><SelectValue /></SelectTrigger>
            <SelectContent>{MASTERS.map(([id, label]) => <SelectItem key={id} value={id}>{label}</SelectItem>)}</SelectContent>
          </Select>
        </div>
        <div className="grid grid-cols-[5.5rem_1fr_2.5rem] items-center gap-2">
          <Label>乐句强弱</Label>
          <Slider aria-label="乐句强弱" min={0} max={100} value={[settings.dynamics * 100]} onValueChange={([value]) => set({ dynamics: value / 100 })} />
          <span className="text-right text-xs tabular-nums">{Math.round(settings.dynamics * 100)}%</span>
        </div>
        {([['vibrato', '自动颤音'], ['portamento', '自动滑音']] as const).map(([name, label]) => (
          <div key={name} className="flex items-center justify-between">
            <Label htmlFor={name}>{label}</Label>
            <Switch id={name} checked={settings[name]} onCheckedChange={(checked) => set({ [name]: checked })} />
          </div>
        ))}
        <div className="flex items-center justify-between">
          <Label htmlFor="join">平滑连接</Label>
          <Switch id="join" checked={settings.join === 'smooth'} onCheckedChange={(checked) => set({ join: checked ? 'smooth' : 'classic' })} />
        </div>
      </section>
      <Separator />
      <section className="space-y-2">
        <h3 className="text-sm font-medium">渲染记录</h3>
        {jobs.length === 0 && <p className="text-xs text-muted-foreground">还没有渲染。点上方的「渲染」开始。</p>}
        {jobs.map((job) => {
          const busy = job.state === 'queued' || job.state === 'running'
          const lost = job.versions.reduce((sum, version) => sum + (version.lost?.length ?? 0), 0)
          return (
            <div key={job.id} data-testid="job" className={`rounded-md border p-2 text-xs ${job.id === open ? 'border-primary bg-accent/50' : ''}`}>
              <button type="button" className="w-full cursor-pointer text-left disabled:cursor-default" disabled={job.versions.length === 0} onClick={() => onOpen(job)}>
                <div className="flex items-center justify-between gap-2">
                  <span className="truncate text-sm font-medium">{job.name}</span>
                  <span className="shrink-0 text-muted-foreground">{new Date(job.created * 1000).toLocaleTimeString('zh-CN', { hour: '2-digit', minute: '2-digit' })}</span>
                </div>
                <div className="truncate text-muted-foreground">
                  {job.bank_name} · {job.range ? `${clock(job.range[0])}–${clock(job.range[1])}` : '整首'}
                </div>
                <div className="mt-1 flex flex-wrap items-center gap-1">
                  {job.versions.map((version) => (
                    <Badge key={version.id} variant={version.error ? 'destructive' : 'secondary'} title={version.error}>{version.label}</Badge>
                  ))}
                  {lost > 0 && <Badge variant="destructive">丢音 {lost}</Badge>}
                  {job.state !== 'done' && <span className={job.state === 'failed' ? 'text-destructive' : 'text-muted-foreground'}>{stageText(job, library)}</span>}
                </div>
                {job.error && <p className="mt-1 break-words text-destructive">{job.error}</p>}
              </button>
              {job.state === 'running' && <Progress className="mt-2 h-1" value={job.total ? (100 * job.done) / job.total : null} />}
              <div className="mt-1 flex justify-end gap-1">
                {job.versions.filter((version) => !version.error).map((version) => (
                  <Button key={version.id} asChild size="icon-xs" variant="ghost" title={`下载 ${version.label}`}>
                    <a href={audioUrl(job.id, version.id)} download={`${job.name}-${version.id}.wav`} aria-label={`下载 ${version.label}`}><Download /></a>
                  </Button>
                ))}
                <Button size="icon-xs" variant="ghost" title="打开渲染时的工程" aria-label="打开渲染时的工程" onClick={() => onLoadSong(job)}><FolderOpen /></Button>
                {busy
                  ? <Button size="icon-xs" variant="ghost" title="停止" aria-label="停止" onClick={() => onCancel(job)}><Square /></Button>
                  : <Button size="icon-xs" variant="ghost" title="删除" aria-label="删除" onClick={() => onDelete(job)}><Trash2 /></Button>}
              </div>
            </div>
          )
        })}
      </section>
    </div>
  )
}
