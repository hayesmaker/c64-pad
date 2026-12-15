import { cn } from '@/lib/utils'
import { ProBadge } from '@/components/pro'

/** Two-or-more option toggle in the worksheet style. */
export function Segmented<TValue extends string>({
  label,
  value,
  options,
  onChange,
  size = 'md',
  columns,
}: {
  label: string
  value: TValue
  options: ReadonlyArray<{
    value: TValue
    label: string
    disabled?: boolean
    /** A Pro feature: labelled PRO in the Free edition. */
    pro?: boolean
  }>
  onChange: (value: TValue) => void
  size?: 'sm' | 'md'
  /** Lay the options out in rows of this many (default: one row). */
  columns?: number
}) {
  return (
    <div
      role="group"
      aria-label={label}
      className={cn(
        'gap-[3px] rounded-[10px] border border-rule p-[3px]',
        columns ? 'grid' : 'flex',
      )}
      style={
        columns
          ? { gridTemplateColumns: `repeat(${columns}, minmax(0, 1fr))` }
          : undefined
      }
    >
      {options.map((o) => (
        <button
          key={o.value}
          type="button"
          aria-pressed={o.value === value}
          disabled={o.disabled}
          onClick={() => onChange(o.value)}
          className={cn(
            'flex-1 rounded-[7px] px-2.5',
            size === 'sm' ? 'h-8 text-xs' : 'h-9 text-sm',
            o.value === value
              ? 'bg-primary text-primary-foreground'
              : 'hover:bg-muted',
            'disabled:pointer-events-none disabled:opacity-40',
          )}
        >
          {o.label}
          {o.pro && <ProBadge />}
        </button>
      ))}
    </div>
  )
}
