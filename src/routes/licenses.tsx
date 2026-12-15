import { useEffect, useState } from 'react'
import { createFileRoute } from '@tanstack/react-router'
import { WorksheetLayout } from '@/components/worksheet/worksheet-layout'
import { Breadcrumbs } from '@/components/worksheet/breadcrumbs'

/**
 * The licences of C64-Pad and of what ships inside it: public/NOTICE.txt
 * (written by hand: the app, the emulator core, fonts, platforms) and
 * third-party-licenses.md (written by the build: every bundled package,
 * see vite.config.ts).
 */
export const Route = createFileRoute('/licenses')({ component: Licenses })

const FILES = ['NOTICE.txt', 'third-party-licenses.md']

function Licenses() {
  const [texts, setTexts] = useState<Array<string> | null>(null)

  useEffect(() => {
    let live = true
    void Promise.all(
      FILES.map(async (file) => {
        const response = await fetch(`${import.meta.env.BASE_URL}${file}`)
        // In development the package list isn't built, and the dev server
        // may answer with the app's page instead.
        const text = response.ok ? await response.text() : ''
        return text.startsWith('<') ? '' : text
      }),
    ).then((list) => live && setTexts(list))
    return () => {
      live = false
    }
  }, [])

  return (
    <WorksheetLayout
      title="Licences"
      breadcrumbs={<Breadcrumbs items={[{ label: 'Licences' }]} />}
    >
      <div className="mx-auto w-full max-w-3xl p-5 compact:p-2.5">
        {texts === null ? (
          <p className="text-sm text-muted-foreground">Loading…</p>
        ) : (
          texts.map((text, i) =>
            text ? (
              <pre
                key={FILES[i]}
                className="mb-8 font-mono text-xs leading-relaxed whitespace-pre-wrap text-foreground"
              >
                {text}
              </pre>
            ) : null,
          )
        )}
      </div>
    </WorksheetLayout>
  )
}
