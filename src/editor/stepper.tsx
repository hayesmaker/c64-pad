import { useEffect, useRef, useState } from 'react'
import { cn } from '@/lib/utils'
import type { MouseEvent, PointerEvent } from 'react'

/** How long a press is a hold, and how fast a held button repeats. */
const HOLD_MS = 450
const REPEAT_MS = 90

/**
 * − [value] + : a whole number, stepped or typed. Holding − or + repeats.
 *
 * A finger easily lands on the number instead of a button, and the on-screen
 * keyboard then covers the page. So by touch the number's halves are part of
 * − and +, and only holding the number opens the keyboard.
 */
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
  const [typing, setTyping] = useState(false)
  /** The number is held: let go to type. */
  const [held, setHeld] = useState(false)
  const input = useRef<HTMLInputElement>(null)
  const timer = useRef<number | undefined>(undefined)
  /** This press was a hold, so the click that ends it isn't a step. */
  const wasHold = useRef(false)

  const live = useRef({ value, onChange })
  live.current = { value, onChange }
  const stepBy = (n: number) => {
    setDraft(null)
    live.current.onChange(live.current.value + n)
  }

  const release = () => {
    window.clearTimeout(timer.current)
    setHeld(false)
  }
  useEffect(() => () => window.clearTimeout(timer.current), [])

  const button = (n: number) => ({
    type: 'button' as const,
    onPointerDown: (e: PointerEvent) => {
      wasHold.current = false
      if (e.button !== 0) return
      const repeat = () => {
        wasHold.current = true
        stepBy(n)
        timer.current = window.setTimeout(repeat, REPEAT_MS)
      }
      window.clearTimeout(timer.current)
      timer.current = window.setTimeout(repeat, HOLD_MS)
    },
    onPointerUp: release,
    onPointerLeave: release,
    onPointerCancel: release, // the panel scrolls
    onContextMenu: (e: MouseEvent) => e.preventDefault(),
    onClick: (e: MouseEvent) => {
      // detail 0: from the keyboard, with no press before it.
      if (e.detail === 0 || !wasHold.current) stepBy(n)
      wasHold.current = false
    },
    className:
      'h-8 w-7 shrink-0 touch-manipulation text-muted-foreground select-none hover:text-foreground',
  })

  return (
    <div
      className={cn(
        'flex items-center rounded-md border border-rule-soft',
        (typing || held) && 'border-primary ring-1 ring-primary',
      )}
    >
      <button aria-label={`${label} minus ${step}`} {...button(-step)}>
        −
      </button>
      <div className="relative min-w-0 flex-1">
        <input
          ref={input}
          aria-label={label}
          inputMode="numeric"
          value={draft ?? String(value)}
          onFocus={(e) => {
            setTyping(true)
            e.target.select()
          }}
          onChange={(e) => {
            // Keep what's typed ("-" on its way to "-16"); apply whole numbers.
            const text = e.target.value.replace(/[^\d-]/g, '')
            setDraft(text)
            if (/^-?\d+$/.test(text)) onChange(Number(text))
          }}
          onKeyDown={(e) => {
            if (e.key === 'Enter') e.currentTarget.blur()
          }}
          onBlur={() => {
            setTyping(false)
            setDraft(null)
          }}
          className="block h-8 w-full min-w-0 bg-transparent text-center font-mono text-xs outline-none"
        />
        {!typing && (
          // Over the number, so the browser doesn't focus it by itself.
          <div
            aria-hidden="true"
            className="absolute inset-0 cursor-text touch-manipulation select-none"
            // The browser would take the focus off the number again.
            onMouseDown={(e) => e.preventDefault()}
            onContextMenu={(e) => e.preventDefault()}
            onPointerDown={(e) => {
              wasHold.current = false
              if (e.button !== 0) return
              if (e.pointerType !== 'touch') {
                wasHold.current = true
                input.current?.focus()
                return
              }
              window.clearTimeout(timer.current)
              timer.current = window.setTimeout(() => {
                wasHold.current = true
                setHeld(true)
              }, HOLD_MS)
            }}
            onPointerUp={() => {
              release()
              // Only now: keyboards don't open without a finger's say-so.
              if (wasHold.current) input.current?.focus()
            }}
            onPointerLeave={release}
            onPointerCancel={release}
            onClick={(e) => {
              if (wasHold.current) return
              const box = e.currentTarget.getBoundingClientRect()
              stepBy(e.clientX < box.left + box.width / 2 ? -step : step)
            }}
          />
        )}
      </div>
      <button aria-label={`${label} plus ${step}`} {...button(step)}>
        +
      </button>
    </div>
  )
}
