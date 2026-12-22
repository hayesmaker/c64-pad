import { describe, expect, it } from 'vitest'
import { nextScreen } from './compact'

const tablet = { width: 1066, height: 668, compact: false, keyboard: false }
const small = { width: 1066, height: 376, matches: true }

describe('nextScreen', () => {
  it('keeps the layout while the keyboard is open', () => {
    const open = nextScreen(tablet, { ...small, typing: true })
    expect(open).toEqual({ ...tablet, keyboard: true })
    // A tap elsewhere: no longer typing, the keyboard still on its way out.
    const closing = nextScreen(open, { ...small, height: 500, typing: false })
    expect(closing).toEqual({ ...tablet, keyboard: true })
    const back = { width: 1066, height: 668, matches: false, typing: false }
    expect(nextScreen(closing, back)).toEqual(tablet)
  })

  it('goes compact when the window itself gets smaller', () => {
    expect(nextScreen(tablet, { ...small, typing: false }).compact).toBe(true)
    const narrow = { width: 500, height: 668, matches: true, typing: true }
    expect(nextScreen(tablet, narrow).compact).toBe(true)
  })

  it('stays compact on small screens, keyboard or not', () => {
    const handheld = {
      width: 640,
      height: 456,
      compact: true,
      keyboard: false,
    }
    const typing = { width: 640, height: 250, matches: true, typing: true }
    expect(nextScreen(handheld, typing).compact).toBe(true)
  })
})
