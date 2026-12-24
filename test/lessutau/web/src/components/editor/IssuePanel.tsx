import { Flag, X } from 'lucide-react'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import type { Job, Version } from '@/lib/api'
import { clock } from '@/lib/song'

interface Props {
  job: Job | null
  version: Version | null
  onGo: (seconds: number) => void
  onMark: () => void
  onMarks: (marks: Job['marks']) => void
}

const KINDS: Record<string, string> = {
  pop: '爆音', extra: '多余的声音', missing: '声音太小', buzz: '嗡嗡声', rough: '粗糙', pitch: '跑调', level: '音量不均',
}

function Line({ start, color, children, onGo }: { start: number; color: string; children: React.ReactNode; onGo: (seconds: number) => void }) {
  return (
    <button type="button" onClick={() => onGo(start)} className="flex w-full cursor-pointer items-center gap-2 rounded px-2 py-1 text-left text-xs hover:bg-accent">
      <span className="size-2 shrink-0 rounded-full" style={{ background: color }} />
      <span className="w-14 shrink-0 tabular-nums text-muted-foreground">{clock(start)}</span>
      <span className="min-w-0 flex-1 truncate">{children}</span>
    </button>
  )
}

export function IssuePanel({ job, version, onGo, onMark, onMarks }: Props) {
  if (!job) return <p className="p-4 text-sm text-muted-foreground">先打开一个渲染。</p>
  const checking = job.state === 'running' || job.state === 'queued'
  return (
    <div className="space-y-4 p-4">
      {version && version.id !== 'world' && (
        <section className="space-y-1">
          <h3 className="text-sm font-medium">Polish 丢掉的音 · {version.label}</h3>
          {version.lost === null
            ? <p className="text-xs text-muted-foreground">{checking ? '还在检查…' : '没有检查'}</p>
            : version.lost.length === 0
              ? <p className="text-xs text-muted-foreground">没有查到丢音。</p>
              : version.lost.map((hit) => (
                <Line key={hit.start_s} start={hit.start_s} color="#ff465a" onGo={onGo}>
                  {hit.lyric} — {hit.unvoiced_ms >= 25 ? `变成噪声 ${hit.unvoiced_ms} ms` : `丢声 ${hit.lost_ms} ms`}
                </Line>
              ))}
        </section>
      )}
      <section className="space-y-1">
        <h3 className="text-sm font-medium">自动检查（Polish 之前）</h3>
        {job.faults === null
          ? <p className="text-xs text-muted-foreground">{checking ? '还在检查…' : '没有检查'}</p>
          : job.faults.length === 0
            ? <p className="text-xs text-muted-foreground">没有查到问题。</p>
            : job.faults.map((fault, i) => (
              <Line key={i} start={fault.start_s} color="#ffaa3c" onGo={onGo}>
                {fault.lyric} — {KINDS[fault.kind] ?? fault.kind} {fault.amount} {fault.unit}
              </Line>
            ))}
      </section>
      <section className="space-y-1">
        <div className="flex items-center justify-between">
          <h3 className="text-sm font-medium">我的标记</h3>
          <Button size="sm" variant="secondary" onClick={onMark}><Flag />标记这里 (M)</Button>
        </div>
        {job.marks.map((mark, i) => (
          <div key={`${mark.start_s}-${i}`} className="flex items-center gap-1">
            <Button size="sm" variant="ghost" className="tabular-nums" onClick={() => onGo(mark.start_s)}>{clock(mark.start_s)}</Button>
            <Input defaultValue={mark.text} placeholder="哪里不对？" className="h-7 text-xs"
              onKeyDown={(event) => { if (event.key === 'Enter') event.currentTarget.blur() }}
              onBlur={(event) => {
                const text = event.currentTarget.value
                if (text !== mark.text) onMarks(job.marks.map((item, j) => (i === j ? { ...item, text } : item)))
              }} />
            <Button size="icon-xs" variant="ghost" aria-label="删除标记" onClick={() => onMarks(job.marks.filter((_, j) => j !== i))}><X /></Button>
          </div>
        ))}
      </section>
      {job.warnings.length > 0 && (
        <details className="text-xs text-muted-foreground">
          <summary className="cursor-pointer">渲染提示 {job.warnings.length} 条</summary>
          <ul className="mt-1 space-y-1">{job.warnings.map((text, i) => <li key={i} className="break-words">{text}</li>)}</ul>
        </details>
      )}
    </div>
  )
}
