import { useState } from 'react'

/** An on/off setting remembered on this device (localStorage). */
export function useStoredFlag(
  key: string,
  initial: boolean,
): [boolean, (on: boolean) => void] {
  const [on, setOn] = useState(() => {
    try {
      const stored = localStorage.getItem(key)
      return stored === null ? initial : stored === '1'
    } catch {
      return initial
    }
  })
  return [
    on,
    (next: boolean) => {
      setOn(next)
      try {
        localStorage.setItem(key, next ? '1' : '0')
      } catch {
        // Remembered for this page only.
      }
    },
  ]
}
