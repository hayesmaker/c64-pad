import { useSyncExternalStore } from 'react'

/**
 * Small screens: handhelds like the Retroid Pocket (about 640×456 CSS px) and
 * phones. The same query as the `compact:` variant in styles.css.
 */
export const COMPACT_QUERY = '(max-height: 600px), (max-width: 700px)'

/** On <html> while only the keyboard makes the screen small: see styles.css. */
const ROOMY = 'data-roomy'

/** Fields that bring up the on-screen keyboard. */
const TYPING =
  'textarea, [contenteditable="true"], input:not([type="range"], [type="checkbox"], [type="radio"], [type="color"], [type="file"], [type="button"])'

export interface Screen {
  readonly width: number
  /** Without the keyboard. */
  readonly height: number
  readonly compact: boolean
  /** The keyboard is taking some of the height. */
  readonly keyboard: boolean
}

/**
 * The screen after a resize. An on-screen keyboard takes height off the page
 * while typing. That isn't a smaller screen: going compact then would take
 * away the panel with the field being typed in, and with it the keyboard. So
 * the layout stays until the height is back, or the width changes too.
 */
export function nextScreen(
  was: Screen,
  now: { width: number; height: number; matches: boolean; typing: boolean },
): Screen {
  const { width, height, matches, typing } = now
  // Once open, it's there until the height is back: a tap elsewhere ends the
  // typing before the keyboard has gone.
  if (width === was.width && height < was.height && (typing || was.keyboard))
    return { ...was, keyboard: true }
  return { width, height, compact: matches, keyboard: false }
}

const matches = () => window.matchMedia(COMPACT_QUERY).matches
const measure = (): Screen => ({
  width: window.innerWidth,
  height: window.innerHeight,
  compact: matches(),
  keyboard: false,
})

let screen: Screen | null = null
const listeners = new Set<() => void>()

function onResize() {
  const was = screen ?? measure()
  const field = document.activeElement
  const typing = field instanceof HTMLElement && field.matches(TYPING)
  screen = nextScreen(was, {
    width: window.innerWidth,
    height: window.innerHeight,
    matches: matches(),
    typing,
  })
  document.documentElement.toggleAttribute(ROOMY, matches() && !screen.compact)
  if (screen.compact !== was.compact) listeners.forEach((l) => l())
  if (!typing) return
  // Into what's left of the page, once that's laid out.
  if (screen.keyboard)
    requestAnimationFrame(() => field.scrollIntoView({ block: 'center' }))
  // Closed with Back: the next tap on the field shouldn't bring it up again.
  else if (was.keyboard) field.blur()
}

function subscribe(onChange: () => void) {
  if (listeners.size === 0) {
    window.addEventListener('resize', onResize)
    onResize()
  }
  listeners.add(onChange)
  return () => {
    listeners.delete(onChange)
    if (listeners.size > 0) return
    window.removeEventListener('resize', onResize)
    document.documentElement.removeAttribute(ROOMY)
    screen = null
  }
}

/** True on small screens, where the editors use their compact layout. */
export function useCompact() {
  return useSyncExternalStore(
    subscribe,
    () => (screen ??= measure()).compact,
    () => false,
  )
}
