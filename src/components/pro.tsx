import { useEffect, useState } from 'react'
import { Capacitor } from '@capacitor/core'
import { Browser } from '@capacitor/browser'
import { Button } from '@/components/ui/button'
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogHeader,
  DialogTitle,
} from '@/components/ui/dialog'
import { FREE_LIMIT, IS_PRO, PRO_URL, RUN_ON_C64 } from '@/edition'

/**
 * Pro features in the Free edition: they stay in view with a PRO label, and
 * using one explains that it comes with Pro. Free always keeps opening and
 * saving projects and raw .bin exports, so no one is locked out of their work.
 */

/** A small "PRO" label for a Pro feature's button or option (Free only). */
export function ProBadge() {
  if (IS_PRO) return null
  return (
    <span className="ml-1.5 rounded-[4px] border border-current px-1 py-px align-middle font-mono text-[10px] leading-none font-semibold tracking-wide opacity-70">
      PRO
    </span>
  )
}

/** A text label with " · PRO" in Free, for menus that take plain text. */
export function proText(label: string): string {
  return IS_PRO ? label : `${label} · PRO`
}

let show: ((feature: string) => void) | null = null

/** Opens the "comes with Pro" dialog for a feature, e.g. "SpritePad export". */
export function showProDialog(feature: string) {
  show?.(feature)
}

/**
 * Whether Free's limit stops adding one more to `count` things (projects, or a
 * project's sprite sets, charsets or screens); if so, says so in the dialog.
 * `what` is plural: "projects", "sprite sets".
 */
export function overFreeLimit(count: number, what: string): boolean {
  if (IS_PRO || count < FREE_LIMIT) return false
  showProDialog(`More than ${FREE_LIMIT} ${what}`)
  return true
}

/** `action` in Pro; in Free, the dialog naming `feature` instead. */
export function proGate<TArgs extends Array<unknown>>(
  feature: string,
  action: (...args: TArgs) => void,
): (...args: TArgs) => void {
  return IS_PRO ? action : () => showProDialog(feature)
}

async function openProPage() {
  if (Capacitor.isNativePlatform()) await Browser.open({ url: PRO_URL })
  else window.open(PRO_URL, '_blank', 'noopener')
}

/** The dialog itself, mounted once at the root (__root.tsx). */
export function ProDialogHost() {
  const [feature, setFeature] = useState<string | null>(null)
  useEffect(() => {
    show = setFeature
    return () => {
      show = null
    }
  }, [])
  if (IS_PRO) return null
  return (
    <Dialog open={feature !== null} onOpenChange={() => setFeature(null)}>
      <DialogContent className="sm:max-w-md">
        <DialogHeader>
          <DialogTitle>{feature} with C64-Pad Pro</DialogTitle>
          <DialogDescription>
            This is C64-Pad Free. Pro adds the SpritePad, CharPad, Koala and PNG
            exports, the imports, tracing paper,
            {RUN_ON_C64 ? ' Run on C64,' : ''} big bitmap charsets, merging
            charsets, saving to the cloud, and no limit on projects, sprite
            sets, charsets and screens.
          </DialogDescription>
        </DialogHeader>
        <p className="text-sm text-muted-foreground">
          Free draws, saves and opens projects (up to {FREE_LIMIT}, with up to{' '}
          {FREE_LIMIT} each of sprite sets, charsets and screens), and exports
          KickAss programs and raw .bin files. Projects are the same files in
          both, so everything you make carries over to Pro.
        </p>
        <DialogFooter>
          <Button variant="outline" onClick={() => setFeature(null)}>
            Close
          </Button>
          {PRO_URL && (
            <Button
              onClick={() => {
                setFeature(null)
                void openProPage()
              }}
            >
              Get Pro
            </Button>
          )}
        </DialogFooter>
      </DialogContent>
    </Dialog>
  )
}
