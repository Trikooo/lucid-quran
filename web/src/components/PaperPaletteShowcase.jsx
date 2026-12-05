import { useState } from 'react';
import { AnimatePresence, motion } from 'framer-motion';

const PALETTES = [
  {
    id: 'paper',
    name: 'Mushaf Paper',
    note: 'Clean ivory stock modeled after the printed Madinah edition for bright daylight reading.',
    swatch: '#f2ece0',
    swatchRing: '#c9beaa',
    image: '/images/screenshot-theme-paper.jpg',
    imageAlt: 'Quran desktop app rendered in Mushaf Paper theme showing Surah Al-Maidah',
  },
  {
    id: 'sepia',
    name: 'Warm Sepia',
    note: 'Soft parchment tone that cuts screen glare during long study and memorization sessions.',
    swatch: '#e4d5b7',
    swatchRing: '#b89f72',
    image: '/images/screenshot-theme-sepia.jpg',
    imageAlt: 'Quran desktop app rendered in Warm Sepia theme showing Surah Al-Anam',
  },
  {
    id: 'night',
    name: 'Night Ink',
    note: 'Deep obsidian pages with calibrated warm ink and subtle gold verse medallions for night reading.',
    swatch: '#13161f',
    swatchRing: '#3b4156',
    image: '/images/screenshot-theme-night.jpg',
    imageAlt: 'Quran desktop app rendered in Night Ink dark theme showing Surah Yunus',
  },
  {
    id: 'tajweed',
    name: 'Color-Coded Tajweed',
    note: 'Dar Al-Ma\u2019rifah Tajweed pigments calibrated per theme, with the rule key carved directly into the bottom margin.',
    swatch: 'linear-gradient(135deg, #c0392b 0%, #27ae60 50%, #2980b9 100%)',
    swatchRing: '#d4a853',
    image: '/images/screenshot-tajweed.jpg',
    imageAlt: 'Quran desktop app showing color-coded Tajweed text with carved bottom legend and Al-Minshawi audio bar',
  },
];

export default function PaperPaletteShowcase() {
  const [activeId, setActiveId] = useState('paper');
  const active = PALETTES.find((p) => p.id === activeId) || PALETTES[0];

  return (
    <section id="themes" className="mx-auto max-w-[1140px] px-6 py-24 sm:py-32">
      <div className="mb-12 flex flex-col justify-between gap-6 md:flex-row md:items-end">
        <div className="max-w-[56ch]">
          <h2
            className="font-display font-normal tracking-[-0.025em] text-[#f3efe6]"
            style={{ fontSize: 'var(--text-heading)', lineHeight: 1.06 }}
          >
            Calibrated paper, ink, and Tajweed
          </h2>
          <p className="mt-4 text-[#9ea3b0]" style={{ fontSize: 'var(--text-body)', lineHeight: 1.65 }}>
            Switch instantly between three hand-tuned reading palettes or enable Dar Al-Ma&apos;rifah Tajweed color rules at any time.
          </p>
        </div>

        {/* Tactile palette switcher */}
        <div
          role="tablist"
          aria-label="Reading themes and Tajweed preview"
          className="flex flex-wrap items-center gap-2"
        >
          {PALETTES.map((item) => {
            const selected = item.id === activeId;
            return (
              <button
                key={item.id}
                type="button"
                role="tab"
                aria-selected={selected}
                onClick={() => setActiveId(item.id)}
                className={`inline-flex cursor-pointer items-center gap-2.5 rounded-xl border px-4 py-2.5 font-medium ${
                  selected
                    ? 'border-[#d4a853] bg-[#1c1f29] text-[#f3efe6]'
                    : 'border-[#272b38] bg-[#12141b] text-[#9ea3b0] hover:border-[#3a4054] hover:text-[#f3efe6]'
                }`}
                style={{
                  fontSize: 'var(--text-sm)',
                  transition: 'border-color 160ms cubic-bezier(0.22, 1, 0.36, 1), background-color 160ms cubic-bezier(0.22, 1, 0.36, 1), color 160ms cubic-bezier(0.22, 1, 0.36, 1)',
                }}
              >
                <span
                  aria-hidden="true"
                  className="h-3.5 w-3.5 shrink-0 rounded-full"
                  style={{
                    background: item.swatch,
                    boxShadow: `inset 0 0 0 1px ${item.swatchRing}`,
                  }}
                />
                <span>{item.name}</span>
              </button>
            );
          })}
        </div>
      </div>

      <div className="overflow-hidden rounded-2xl border border-[#272b38] bg-[#14161d]">
        <div className="relative bg-[#0e1016] p-3 sm:p-5">
          <AnimatePresence mode="wait">
            <motion.div
              key={active.id}
              initial={{ opacity: 0 }}
              animate={{ opacity: 1 }}
              exit={{ opacity: 0 }}
              transition={{ duration: 0.24, ease: [0.22, 1, 0.36, 1] }}
            >
              <img
                src={active.image}
                alt={active.imageAlt}
                className="mx-auto block aspect-[16/10] w-full rounded-xl border border-[#242836] object-cover"
              />
            </motion.div>
          </AnimatePresence>
        </div>

        <div className="flex flex-col justify-between gap-2 border-t border-[#272b38] px-6 py-4 sm:flex-row sm:items-center">
          <span className="font-medium text-[#f3efe6]" style={{ fontSize: 'var(--text-sm)' }}>
            {active.name}
          </span>
          <p className="text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)' }}>
            {active.note}
          </p>
        </div>
      </div>
    </section>
  );
}
