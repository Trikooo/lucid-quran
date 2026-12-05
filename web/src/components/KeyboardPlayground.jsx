import { useEffect, useState } from 'react';
import { AnimatePresence, motion } from 'framer-motion';

const MODES = [
  {
    id: 'curl',
    keys: ['Space'],
    hotkey: ' ',
    title: 'Turn pages with physical curl',
    description:
      'Tap Space or arrow keys for calm turns, hold to riffle rapidly, or press the opposite arrow to cancel a page smoothly mid-air.',
    kind: 'image',
    image: '/images/screenshot-page-turn.jpg',
    imageAlt: 'Two-page Madinah mushaf mid-turn with 3D page-curl shadow and spine lighting',
  },
  {
    id: 'shortcuts',
    keys: ['?'],
    hotkey: '?',
    title: 'Every command at a glance',
    description:
      'Press ? anytime to reveal the complete keyboard and mouse reference. Rebind any shortcut live in Settings, in Latin or Arabic keyboard layouts.',
    kind: 'image',
    image: '/images/screenshot-shortcuts.jpg',
    imageAlt: 'Quran desktop app keyboard shortcuts modal overlay',
  },
  {
    id: 'search',
    keys: ['/'],
    hotkey: '/',
    title: 'Search in Arabic, English, or Arabizi',
    description:
      'Jump to a page number, verse like 2:255, juz like j3, Arabic without diacritics, or Maghrebi Latin spellings such as fati7a, ba9ara, and 3asr.',
    kind: 'search',
  },
  {
    id: 'study',
    keys: ['Enter', 'P'],
    hotkey: 'p',
    title: 'Scholarly Tafsir and Al-Minshawi audio',
    description:
      'Open any of 10 official Tafasir docked opposite the active page, or play Sheikh Al-Minshawi Murattal per ayah with optional offline downloads.',
    kind: 'study',
  },
];

const ARABIZI_SAMPLES = [
  { query: 'fati7a', match: '1. Al-Fatihah', arabic: 'سورة الفاتحة', page: 'Page 1' },
  { query: 'ba9ara', match: '2. Al-Baqarah', arabic: 'سورة البقرة', page: 'Page 2' },
  { query: '2:255', match: 'Al-Baqarah 2:255', arabic: 'آية الكرسي', page: 'Page 42' },
  { query: '3asr', match: '103. Al-Asr', arabic: 'سورة العصر', page: 'Page 601' },
];

export default function KeyboardPlayground() {
  const [activeId, setActiveId] = useState('curl');
  const [sampleIdx, setSampleIdx] = useState(0);

  const active = MODES.find((m) => m.id === activeId) || MODES[0];

  useEffect(() => {
    const onKeyDown = (e) => {
      if (e.target && ['INPUT', 'TEXTAREA', 'SELECT'].includes(e.target.tagName)) return;
      if (e.metaKey || e.ctrlKey || e.altKey) return;
      const key = e.key.toLowerCase();
      if (key === '?') {
        setActiveId('shortcuts');
      } else if (key === '/') {
        e.preventDefault();
        setActiveId('search');
      } else if (key === 'p' || key === 'e') {
        setActiveId('study');
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, []);

  return (
    <section id="keyboard" className="mx-auto max-w-[1140px] px-6 py-24 sm:py-32">
      <div className="mb-12 max-w-[60ch]">
        <h2
          className="font-display font-normal tracking-[-0.025em] text-[#f3efe6]"
          style={{ fontSize: 'var(--text-heading)', lineHeight: 1.06 }}
        >
          Every page is two keystrokes away
        </h2>
        <p className="mt-4 text-[#9ea3b0]" style={{ fontSize: 'var(--text-body)', lineHeight: 1.65 }}>
          Select a command below or press the matching key on your keyboard to inspect how the reader responds without touching a menu bar.
        </p>
      </div>

      {/* Connected segmented mode switcher (non-button tab strip) */}
      <div
        role="tablist"
        aria-label="Interactive keyboard modes"
        className="mb-8 grid grid-cols-1 gap-px overflow-hidden rounded-xl border border-[#272b38] bg-[#272b38] sm:grid-cols-2 lg:grid-cols-4"
      >
        {MODES.map((mode) => {
          const selected = mode.id === activeId;
          return (
            <button
              key={mode.id}
              type="button"
              role="tab"
              aria-selected={selected}
              onClick={() => setActiveId(mode.id)}
              className={`flex cursor-pointer flex-col items-start gap-3 px-5 py-4 text-left ${
                selected ? 'bg-[#1c1f29]' : 'bg-[#12141b] hover:bg-[#171922]'
              }`}
              style={{
                transition: 'background-color 180ms cubic-bezier(0.22, 1, 0.36, 1)',
              }}
            >
              <div className="flex items-center gap-1.5">
                {mode.keys.map((k) => (
                  <span key={k} className={`kbd-cap ${selected ? 'kbd-cap-active' : ''}`}>
                    {k}
                  </span>
                ))}
              </div>
              <span
                className={`font-medium ${selected ? 'text-[#f3efe6]' : 'text-[#9ea3b0]'}`}
                style={{ fontSize: 'var(--text-sm)', lineHeight: 1.4 }}
              >
                {mode.title}
              </span>
            </button>
          );
        })}
      </div>

      {/* Interactive preview stage */}
      <div className="overflow-hidden rounded-2xl border border-[#272b38] bg-[#14161d]">
        <div className="border-b border-[#272b38] px-6 py-4">
          <p className="max-w-[65ch] text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.6 }}>
            {active.description}
          </p>
        </div>

        <div className="relative min-h-[340px] bg-[#0e1016] sm:min-h-[460px]">
          <AnimatePresence mode="wait">
            {active.kind === 'image' && (
              <motion.div
                key={active.id}
                initial={{ opacity: 0, y: 8 }}
                animate={{ opacity: 1, y: 0 }}
                exit={{ opacity: 0, y: -8 }}
                transition={{ duration: 0.22, ease: [0.22, 1, 0.36, 1] }}
                className="p-3 sm:p-5"
              >
                <img
                  src={active.image}
                  alt={active.imageAlt}
                  className="mx-auto block h-auto w-full rounded-xl border border-[#242836] object-cover"
                  loading="lazy"
                />
              </motion.div>
            )}

            {active.kind === 'search' && (
              <motion.div
                key="search"
                initial={{ opacity: 0, y: 8 }}
                animate={{ opacity: 1, y: 0 }}
                exit={{ opacity: 0, y: -8 }}
                transition={{ duration: 0.22, ease: [0.22, 1, 0.36, 1] }}
                className="flex flex-col items-center justify-center px-6 py-12 sm:py-16"
              >
                <div className="w-full max-w-[620px] rounded-xl border border-[#2e3345] bg-[#14161d] p-5 shadow-2xl">
                  <div className="flex items-center justify-between rounded-lg border border-[#d4a853]/60 bg-[#1a1d27] px-4 py-3">
                    <span className="text-[#f3efe6]" style={{ fontSize: 'var(--text-body)' }}>
                      {ARABIZI_SAMPLES[sampleIdx].query}
                    </span>
                    <span className="kbd-cap">Enter</span>
                  </div>

                  <div className="mt-4 divide-y divide-[#232735]">
                    {ARABIZI_SAMPLES.map((row, idx) => {
                      const isCurrent = idx === sampleIdx;
                      return (
                        <button
                          key={row.query}
                          type="button"
                          onClick={() => setSampleIdx(idx)}
                          className={`flex w-full cursor-pointer items-center justify-between px-4 py-3 text-left ${
                            isCurrent ? 'bg-[#d4a853]/12 text-[#f3efe6]' : 'text-[#9ea3b0] hover:bg-[#1a1d27]'
                          }`}
                          style={{ transition: 'background-color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
                        >
                          <div>
                            <div className="font-medium text-[#f3efe6]" style={{ fontSize: 'var(--text-sm)' }}>
                              {row.match}
                            </div>
                            <div className="text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)' }}>
                              Query: {row.query}
                            </div>
                          </div>
                          <div className="text-right">
                            <div className="text-[#d4a853]" style={{ fontSize: 'var(--text-body)' }}>
                              {row.arabic}
                            </div>
                            <div className="tabular-nums text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)' }}>
                              {row.page}
                            </div>
                          </div>
                        </button>
                      );
                    })}
                  </div>
                </div>
              </motion.div>
            )}

            {active.kind === 'study' && (
              <motion.div
                key="study"
                initial={{ opacity: 0, y: 8 }}
                animate={{ opacity: 1, y: 0 }}
                exit={{ opacity: 0, y: -8 }}
                transition={{ duration: 0.22, ease: [0.22, 1, 0.36, 1] }}
                className="grid grid-cols-1 gap-8 px-6 py-12 sm:px-12 sm:py-16 md:grid-cols-2"
              >
                <div className="flex flex-col justify-between border-b border-[#252938] pb-8 md:border-r md:border-b-0 md:pr-8 md:pb-0">
                  <div>
                    <h3 className="font-medium text-[#f3efe6]" style={{ fontSize: 'var(--text-body)' }}>
                      10 official Tafasir on demand
                    </h3>
                    <p className="mt-3 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.65 }}>
                      Al-Muyassar, Al-Mokhtasar, Al-Sa&apos;di, Ibn Kathir, Al-Tabari, Al-Qurtubi, Al-Baghawi, Al-Wasit, English Ibn Kathir, and Ma&apos;arif al-Qur&apos;an. Docked opposite your active page so the verse stays full size beside the commentary.
                    </p>
                  </div>
                  <div className="mt-6 flex items-center gap-2 text-[#d4a853]" style={{ fontSize: 'var(--text-sm)' }}>
                    <span className="kbd-cap">Enter</span>
                    <span>Toggle Tafsir</span>
                    <span className="mx-2 text-[#3a3f52]">|</span>
                    <span className="kbd-cap">Tab</span>
                    <span>Switch edition</span>
                  </div>
                </div>

                <div className="flex flex-col justify-between">
                  <div>
                    <h3 className="font-medium text-[#f3efe6]" style={{ fontSize: 'var(--text-body)' }}>
                      Sheikh Al-Minshawi Murattal per ayah
                    </h3>
                    <p className="mt-3 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.65 }}>
                      Play any highlighted verse individually, loop it for Hifz, or switch to continuous playback across pages. Download any Tafsir or the full 6,236-ayah recitation offline in Settings with live speed and ETA.
                    </p>
                  </div>
                  <div className="mt-6 flex items-center gap-2 text-[#d4a853]" style={{ fontSize: 'var(--text-sm)' }}>
                    <span className="kbd-cap">P</span>
                    <span>Play or pause</span>
                    <span className="mx-2 text-[#3a3f52]">|</span>
                    <span className="kbd-cap">A</span>
                    <span>Single / Continuous / Repeat</span>
                  </div>
                </div>
              </motion.div>
            )}
          </AnimatePresence>
        </div>
      </div>
    </section>
  );
}
