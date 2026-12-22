import { useState } from 'react'

/** − [value] + : a whole number, typed or stepped. */
export function Stepper({
  label,
  value,
  onChange,
  step = 1,
}: {
  label: string
  value: number
  onChange: (n: number) => void
  step?: number
}) {
  const [draft, setDraft] = useState<string | null>(null)
  return (
    <div className="flex items-center rounded-md border border-rule-soft">
      <button
        type="button"
        aria-label={`${label} minus ${step}`}
        onClick={() => {
          setDraft(null)
          onChange(value - step)
        }}
        className="h-8 w-6 shrink-0 text-muted-foreground hover:text-foreground"
      >
        −
      </button>
      <input
        aria-label={label}
        inputMode="text"
        value={draft ?? String(value)}
        onFocus={(e) => e.target.select()}
        onChange={(e) => {
          // Keep what's typed ("-" on its way to "-16"); apply whole numbers.
          const text = e.target.value.replace(/[^\d-]/g, '')
          setDraft(text)
          if (/^-?\d+$/.test(text)) onChange(Number(text))
        }}
        onBlur={() => setDraft(null)}
        className="h-8 w-full min-w-0 bg-transparent text-center font-mono text-xs outline-none"
      />
      <button
        type="button"
        aria-label={`${label} plus ${step}`}
        onClick={() => {
          setDraft(null)
          onChange(value + step)
        }}
        className="h-8 w-6 shrink-0 text-muted-foreground hover:text-foreground"
      >
        +
      </button>
    </div>
  )
}
