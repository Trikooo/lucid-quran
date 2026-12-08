import { useEffect, useState } from 'react';
import { AnimatePresence, motion } from 'framer-motion';

const MODES = [
  {
    id: 'audio',
    keys: ['P'],
    title: 'Al-Minshawi audio per ayah',
    description:
      'Play any highlighted verse individually, repeat it for Hifz, or switch to continuous playback across pages. Download the full 6,236-ayah recitation offline in Settings.',
    image: '/images/screenshot-audio-night.jpg',
    imageAlt: 'Mushaf Paper theme playing Sheikh Al-Minshawi Murattal continuous recitation on Surah Yunus 10:10 with highlighted verse',
  },
  {
    id: 'tafsir',
    keys: ['Enter'],
    title: 'Docked scholarly Tafsir',
    description:
      'Open any of 10 official Tafasir docked opposite the active page so the highlighted verse stays full size beside the commentary. Press Tab to switch editions.',
    image: '/images/screenshot-tafsir.jpg',
    imageAlt: 'Al-Muyassar Tafsir panel docked on the left opposite highlighted ayah Surah Yunus 10:10 with audio player',
  },
  {
    id: 'search',
    keys: ['/'],
    title: 'Arabic, English & Arabizi search',
    description:
      'Jump to any page, verse like 2:255, juz like j3, Arabic without diacritics, or Maghrebi Latin spellings such as al fati7ah, ba9ara, and 3asr.',
    image: '/images/screenshot-search.jpg',
    imageAlt: 'Command palette searching al fati7ah and matching Al-Fatihah with calligraphic Surah titles',
  },
  {
    id: 'curl',
    keys: ['Space'],
    title: 'Physical 3D page curl',
    description:
      'Tap Space or arrow keys for calm turns, hold to riffle rapidly, or press the opposite arrow to cancel a page smoothly mid-air.',
    image: '/images/screenshot-page-turn.jpg',
    imageAlt: 'Two-page Madinah mushaf mid-turn with 3D page-curl shadow and spine lighting',
  },
  {
    id: 'shortcuts',
    keys: ['?'],
    title: 'Every shortcut at a glance',
    description:
      'Press ? anytime to reveal the complete keyboard and mouse reference. Rebind any shortcut live in Settings across both Latin and Arabic keyboard layouts.',
    image: '/images/screenshot-shortcuts.jpg',
    imageAlt: 'Quran desktop app keyboard shortcuts modal overlay',
  },
];

export default function KeyboardPlayground() {
  const [activeId, setActiveId] = useState('audio');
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
      } else if (key === 'p') {
        setActiveId('audio');
      } else if (key === 't') {
        setActiveId('tafsir');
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

      {/* Connected 5-column segmented switcher */}
      <div
        role="tablist"
        aria-label="Interactive keyboard modes"
        className="mb-8 grid grid-cols-1 gap-px overflow-hidden rounded-xl border border-[#272b38] bg-[#272b38] sm:grid-cols-2 lg:grid-cols-5"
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
              className={`flex cursor-pointer flex-col items-start gap-3 px-4 py-4 text-left ${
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

      {/* Real app screenshot preview stage */}
      <div className="overflow-hidden rounded-2xl border border-[#272b38] bg-[#14161d]">
        <div className="border-b border-[#272b38] px-6 py-4">
          <p className="max-w-[70ch] text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.6 }}>
            {active.description}
          </p>
        </div>

        <div className="relative bg-[#0e1016] p-3 sm:p-5">
          <AnimatePresence mode="wait">
            <motion.div
              key={active.id}
              initial={{ opacity: 0, y: 6 }}
              animate={{ opacity: 1, y: 0 }}
              exit={{ opacity: 0, y: -6 }}
              transition={{ duration: 0.2, ease: [0.22, 1, 0.36, 1] }}
            >
              <img
                src={active.image}
                alt={active.imageAlt}
                className="mx-auto block aspect-[16/10] w-full rounded-xl border border-[#242836] object-cover"
              />
            </motion.div>
          </AnimatePresence>
        </div>
      </div>
    </section>
  );
}
