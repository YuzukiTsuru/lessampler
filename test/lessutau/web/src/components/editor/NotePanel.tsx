import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import { Separator } from '@/components/ui/separator'
import { Slider } from '@/components/ui/slider'
import { ToggleGroup, ToggleGroupItem } from '@/components/ui/toggle-group'
import type { Analysis } from '@/lib/api'
import {
  DEFAULT_VIBRATO, defaultPitchPoints, LANES, laneValue, noteName, setField, vibratoOf, withLane, withPitchPoints,
  withVibrato, type Note, type Song, type Vibrato, type VibratoMode,
} from '@/lib/song'

interface Props {
  song: Song
  notes: Note[]
  analysis: Analysis | null
  /** key groups the steps of one slider into one undo step. */
  onEdit: (change: (note: Note) => Note, key: string) => void
}

const VIBRATO_ROWS: { label: string; unit: string; low: number; high: number }[] = [
  { label: '长度', unit: '%', low: 1, high: 100 },
  { label: '周期', unit: 'ms', low: 64, high: 400 },
  { label: '深度', unit: 'cent', low: 5, high: 200 },
  { label: '淡入', unit: '%', low: 0, high: 100 },
  { label: '淡出', unit: '%', low: 0, high: 100 },
  { label: '相位', unit: '%', low: 0, high: 100 },
]

function Row({ label, value, unit = '', low, high, onChange }: {
  label: string; value: number; unit?: string; low: number; high: number; onChange: (value: number) => void
}) {
  return (
    <div className="grid grid-cols-[5.5rem_1fr_3.5rem] items-center gap-2">
      <Label className="text-xs text-muted-foreground">{label}</Label>
      <Slider aria-label={label} value={[value]} min={low} max={Math.max(high, value)} step={1} onValueChange={([next]) => onChange(next)} />
      <span className="text-right text-xs tabular-nums">{Math.round(value)}{unit}</span>
    </div>
  )
}

function FieldInput({ label, note, name, placeholder, onEdit }: {
  label: string; note: Note; name: string; placeholder: string; onEdit: Props['onEdit']
}) {
  const value = note.fields[name] ?? ''
  const save = (text: string) => { if (text.trim() !== value) onEdit((other) => setField(other, name, text.trim() || null), name) }
  return (
    <div className="grid grid-cols-[5.5rem_1fr] items-center gap-2">
      <Label className="text-xs text-muted-foreground" htmlFor={`field-${name}`}>{label}</Label>
      <Input id={`field-${name}`} key={note.id + value} defaultValue={value} placeholder={placeholder} className="h-7 text-xs"
        onBlur={(event) => save(event.currentTarget.value)}
        onKeyDown={(event) => { if (event.key === 'Enter') event.currentTarget.blur() }} />
    </div>
  )
}

export function NotePanel({ song, notes, analysis, onEdit }: Props) {
  const note = notes[0]
  if (!note) {
    return (
      <div className="space-y-2 p-4 text-sm text-muted-foreground">
        <p>选中音符后在这里调整。</p>
        <p>拖动可移动音符，拖右边缘改长度，双击改歌词。</p>
        <p>切到「音高」工具后，拖黄色圆点改音高线，双击加点，Alt + 点击删点。</p>
      </div>
    )
  }
  const info = analysis?.notes[note.id]
  const vibrato = vibratoOf(note)
  const drawn = Boolean(note.fields.PBS || note.fields.PBW || note.fields.PBY)
  return (
    <div className="space-y-4 p-4">
      <div className="flex items-center gap-2">
        <span className="text-lg font-semibold">{notes.length > 1 ? `${notes.length} 个音符` : note.lyric}</span>
        <Badge variant="secondary">{noteName(note.midi)}</Badge>
        {analysis?.missing.includes(note.id) && <Badge variant="destructive">音源里没有</Badge>}
      </div>
      {notes.length === 1 && info && (
        <div className="grid grid-cols-2 gap-x-3 gap-y-1 rounded-md bg-muted/50 p-2 text-xs">
          <span className="text-muted-foreground">采样</span><span className="truncate" title={info.sample}>{info.alias}</span>
          <span className="text-muted-foreground">时长</span><span>{Math.round(info.duration_ms)} ms</span>
          <span className="text-muted-foreground">先行发声 / 重叠</span>
          <span>{Math.round(info.preutterance_ms)} / {Math.round(info.overlap_ms)} ms</span>
        </div>
      )}

      <section className="space-y-3">
        {LANES.map((lane) => (
          <Row key={lane.id} label={lane.label} value={laneValue(note, song, lane)} low={lane.low} high={lane.high}
            onChange={(value) => onEdit((other) => withLane(other, song, lane, value), lane.id)} />
        ))}
      </section>
      <Separator />

      <section className="space-y-3">
        <div className="flex items-center justify-between">
          <h3 className="text-sm font-medium">音高线</h3>
          <div className="flex gap-1">
            <Button size="sm" variant="secondary" onClick={() => onEdit((other) => withPitchPoints(other, defaultPitchPoints()), 'pitch-new')}>
              {drawn ? '重置' : '手动'}
            </Button>
            <Button size="sm" variant="ghost" disabled={!drawn} onClick={() => onEdit((other) => withPitchPoints(other, null), 'pitch-auto')}>自动</Button>
          </div>
        </div>
        <p className="text-xs text-muted-foreground">{drawn ? '手动：用「音高」工具拖动圆点。' : '自动：从前一个音滑入。'}</p>
      </section>
      <Separator />

      <section className="space-y-3">
        <div className="flex items-center justify-between">
          <h3 className="text-sm font-medium">颤音</h3>
          <ToggleGroup type="single" size="sm" variant="outline" value={vibrato.mode} aria-label="颤音"
            onValueChange={(mode) => mode && onEdit((other) => withVibrato(other, mode as VibratoMode, vibratoOf(other).value), 'vibrato-mode')}>
            <ToggleGroupItem value="auto">自动</ToggleGroupItem>
            <ToggleGroupItem value="on">手动</ToggleGroupItem>
            <ToggleGroupItem value="off">关</ToggleGroupItem>
          </ToggleGroup>
        </div>
        {vibrato.mode === 'on' && VIBRATO_ROWS.map((row, i) => (
          <Row key={row.label} {...row} value={vibrato.value[i]} onChange={(value) => onEdit((other) => {
            const old = vibratoOf(other)
            const next = [...(old.mode === 'on' ? old.value : DEFAULT_VIBRATO)] as Vibrato
            next[i] = value
            return withVibrato(other, 'on', next)
          }, `vibrato-${i}`)} />
        ))}
        {vibrato.mode === 'auto' && <p className="text-xs text-muted-foreground">自动：只给没有手画音高线的长音加颤音。</p>}
      </section>
      <Separator />

      <section className="space-y-2">
        <h3 className="text-sm font-medium">UST 参数</h3>
        <FieldInput label="先行发声" name="PreUtterance" note={note} placeholder={info ? `${info.preutterance_ms.toFixed(1)}（自动）` : '自动'} onEdit={onEdit} />
        <FieldInput label="重叠" name="VoiceOverlap" note={note} placeholder={info ? `${info.overlap_ms.toFixed(1)}（自动）` : '自动'} onEdit={onEdit} />
        <FieldInput label="包络" name="Envelope" note={note} placeholder="0,5,35,0,100,100,0" onEdit={onEdit} />
        <FieldInput label="Flags" name="Flags" note={note} placeholder={song.flags || '无'} onEdit={onEdit} />
      </section>
    </div>
  )
}
