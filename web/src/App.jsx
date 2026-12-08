import { useEffect, useState } from 'react';
import { motion } from 'framer-motion';
import { Download } from 'lucide-react';
import TiltStage from './components/TiltStage.jsx';
import SpotlightSurface from './components/SpotlightSurface.jsx';
import KeyboardPlayground from './components/KeyboardPlayground.jsx';
import PaperPaletteShowcase from './components/PaperPaletteShowcase.jsx';
import DownloadHub, { detectDefaultPlatform, getDirectDownload } from './components/DownloadHub.jsx';
import OsIcon from './components/OsIcon.jsx';

const FEATURES = [
  {
    title: 'Physical 3D page-curl physics',
    summary:
      'Grab any corner with the mouse, catch airborne sheets mid-flight, or cancel keyboard flips in mid-air. Hold an arrow key to riffle rapidly, and jump Surahs or Juz with proportional multi-sheet page fans.',
    detail: '120 Hz VSync GPU fragment shader with analytic edge anti-aliasing and spine shading.',
  },
  {
    title: 'Color-coded Tajweed carved into the page',
    summary:
      'Toggle Dar Al-Ma\u2019rifah Tajweed pigments calibrated separately for Mushaf Paper, Warm Sepia, and Night Ink. The rule key prints directly into the bottom page margin instead of floating over the text.',
    detail: 'Remembers your legend preference across sessions and adapts to two-page or single-page view.',
  },
  {
    title: 'On-demand Tafsir and Al-Minshawi audio',
    summary:
      'Read 10 official Tafasir from Quran.com API v4 and QuranEnc API v1 docked opposite your active verse, and listen to Sheikh Al-Minshawi Murattal per ayah without pre-bundled bloat.',
    detail: 'Dedicated Offline manager in Settings shows pre-download sizes, live speed, and ETA.',
  },
  {
    title: 'Bilingual English and Arabic RTL interface',
    summary:
      'Switch the entire interface, modals, and Surah references between English and Arabic live. Rebind any keyboard shortcut in Settings across both Latin and Arabic keyboard layouts.',
    detail: 'Right-click anywhere to toggle the compact quick action bar.',
  },
];

const OS_LABEL = {
  linux: 'Linux',
  macos: 'macOS',
  windows: 'Windows',
};

export default function App() {
  const [scrolled, setScrolled] = useState(false);
  const [platformId, setPlatformId] = useState('linux');
  const osLabel = OS_LABEL[platformId] || 'Desktop';
  const directDownload = getDirectDownload(platformId);

  useEffect(() => {
    setPlatformId(detectDefaultPlatform());
    const onScroll = () => setScrolled(window.scrollY > 24);
    onScroll();
    window.addEventListener('scroll', onScroll, { passive: true });
    return () => window.removeEventListener('scroll', onScroll);
  }, []);

  return (
    <div className="min-h-screen bg-[#0c0d11] text-[#f3efe6]">
      {/* Borderless single-line navigation bleeding over hero, separating cleanly on scroll */}
      <header
        className={`fixed top-0 right-0 left-0 z-50 ${
          scrolled
            ? 'border-b border-[#232735] bg-[#0c0d11]/88 backdrop-blur-md'
            : 'border-b border-transparent bg-transparent'
        }`}
        style={{
          transition: 'background-color 200ms cubic-bezier(0.22, 1, 0.36, 1), border-color 200ms cubic-bezier(0.22, 1, 0.36, 1)',
        }}
      >
        <nav
          aria-label="Primary"
          className="mx-auto flex h-16 max-w-[1140px] items-center justify-between px-6"
        >
          <a
            href="#"
            className="inline-flex items-center gap-2.5 font-display text-[1.75rem] leading-none tracking-[-0.02em] text-[#f3efe6]"
          >
            <img src="/favicon.svg" alt="" aria-hidden="true" className="h-7 w-7 rounded-md" />
            <span>Lucid Quran</span>
          </a>

          <div className="flex items-center gap-7" style={{ fontSize: 'var(--text-sm)' }}>
            <a
              href="#keyboard"
              className="hidden text-[#9ea3b0] hover:text-[#f3efe6] sm:inline"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Keyboard
            </a>
            <a
              href="#themes"
              className="hidden text-[#9ea3b0] hover:text-[#f3efe6] sm:inline"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Themes
            </a>
            <a
              href="#features"
              className="hidden text-[#9ea3b0] hover:text-[#f3efe6] sm:inline"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Features
            </a>
            <a
              href="#download"
              className="text-[#9ea3b0] hover:text-[#f3efe6]"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Download
            </a>
            <a
              href="https://github.com/Trikooo/lucid-quran"
              target="_blank"
              rel="noreferrer"
              className="text-[#f3efe6] hover:text-[#d4a853]"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              GitHub
            </a>
          </div>
        </nav>
      </header>

      <main>
        {/* Monumental centered hero bleeding to y = 0 + wide interactive 3D mushaf stage */}
        <section className="hero-glow relative px-6 pt-28 pb-16 sm:pt-36 sm:pb-24">
          <div className="mx-auto flex max-w-[980px] flex-col items-center text-center">
            <motion.h1
              initial={{ y: 10 }}
              animate={{ y: 0 }}
              transition={{ duration: 0.45, ease: [0.22, 1, 0.36, 1] }}
              className="font-display font-normal tracking-[-0.03em] text-[#f3efe6]"
              style={{
                fontSize: 'clamp(3.1rem, 7.2vw, 6.2rem)',
                lineHeight: 0.96,
              }}
            >
              The printed mushaf,
              <br />
              <span className="italic text-[#e6d5b2]">brought to your screen</span>
            </motion.h1>

            <p
              className="mt-6 max-w-[56ch] text-[#9ea3b0]"
              style={{ fontSize: 'var(--text-body)', lineHeight: 1.6 }}
            >
              Experience the 604-page Madinah mushaf with 3D page-curl physics, calibrated paper and ink palettes, color-coded Tajweed, tafsir, and recitation.
            </p>

            <div className="mt-8 flex flex-col items-center gap-3">
              <a
                href={directDownload.href}
                download={directDownload.artifact}
                className="inline-flex items-center gap-2.5 rounded-xl bg-[#d4a853] px-6 py-3.5 font-semibold text-[#0c0d11] hover:bg-[#e5be70]"
                style={{
                  fontSize: 'var(--text-sm)',
                  transition: 'background-color 160ms cubic-bezier(0.22, 1, 0.36, 1), transform 160ms cubic-bezier(0.22, 1, 0.36, 1)',
                }}
              >
                <OsIcon id={platformId} className="h-4 w-4 shrink-0" />
                <span>Download for {osLabel}</span>
                <Download className="h-4 w-4 opacity-80" aria-hidden="true" />
              </a>
              <a
                href="#download"
                className="text-[#9ea3b0] underline decoration-[#2d3242] underline-offset-4 hover:text-[#f3efe6] hover:decoration-[#d4a853]"
                style={{ fontSize: 'var(--text-xs, 0.8125rem)', transition: 'color 150ms ease' }}
              >
                All platforms &amp; install commands
              </a>
            </div>
          </div>

          <div className="mt-14 sm:mt-16">
            <TiltStage
              src="/images/screenshot-page-turn.jpg"
              alt="Lucid Quran displaying a two-page Madinah mushaf mid-turn with 3D chiaroscuro sunlight and page-curl physics"
            />
          </div>
        </section>

        {/* Interactive keyboard showcase */}
        <KeyboardPlayground />

        {/* Interactive paper, ink, and Tajweed theme showcase */}
        <PaperPaletteShowcase />

        {/* Asymmetric editorial feature rows separated by 1px hairlines */}
        <section id="features" className="mx-auto max-w-[1140px] px-6 py-24 sm:py-32">
          <div className="mb-14 max-w-[58ch]">
            <h2
              className="font-display font-normal tracking-[-0.025em] text-[#f3efe6]"
              style={{ fontSize: 'var(--text-heading)', lineHeight: 1.06 }}
            >
              Designed to stay out of the way of reading
            </h2>
            <p className="mt-4 text-[#9ea3b0]" style={{ fontSize: 'var(--text-body)', lineHeight: 1.65 }}>
              Every interaction is tuned for speed, silence, and physical clarity. Controls appear only when you ask for them and vanish when you return to the text.
            </p>
          </div>

          <div className="divide-y divide-[#232735] border-t border-b border-[#232735]">
            {FEATURES.map((item) => (
              <SpotlightSurface
                key={item.title}
                className="py-10 sm:py-12"
              >
                <div className="grid grid-cols-1 gap-4 md:grid-cols-12 md:items-start md:gap-10">
                  <div className="md:col-span-5">
                    <h3
                      className="font-display font-normal tracking-[-0.02em] text-[#f3efe6]"
                      style={{ fontSize: 'var(--text-heading)', lineHeight: 1.08 }}
                    >
                      {item.title}
                    </h3>
                  </div>
                  <div className="md:col-span-7">
                    <p
                      className="max-w-[60ch] text-[#d9d4c9]"
                      style={{ fontSize: 'var(--text-body)', lineHeight: 1.65 }}
                    >
                      {item.summary}
                    </p>
                    <p
                      className="mt-3 max-w-[60ch] text-[#9ea3b0]"
                      style={{ fontSize: 'var(--text-sm)', lineHeight: 1.6 }}
                    >
                      {item.detail}
                    </p>
                  </div>
                </div>
              </SpotlightSurface>
            ))}
          </div>
        </section>

        {/* Cross-platform download hub */}
        <DownloadHub />
      </main>

      <footer className="border-t border-[#232735] px-6 py-10">
        <div
          className="mx-auto flex max-w-[1140px] flex-col items-start justify-between gap-4 text-[#9ea3b0] sm:flex-row sm:items-center"
          style={{ fontSize: 'var(--text-sm)' }}
        >
          <div className="flex items-center gap-4">
            <span className="font-display text-xl text-[#f3efe6]">Lucid Quran</span>
            <span>MIT License</span>
          </div>
          <div className="flex items-center gap-6">
            <a
              href="https://github.com/Trikooo/lucid-quran"
              target="_blank"
              rel="noreferrer"
              className="hover:text-[#f3efe6]"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Source code
            </a>
            <a
              href="https://github.com/Trikooo/lucid-quran/releases"
              target="_blank"
              rel="noreferrer"
              className="hover:text-[#f3efe6]"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Releases
            </a>
            <a
              href="https://github.com/Trikooo/lucid-quran/blob/master/flatpak/io.github.trikooo.lucidquran.yml"
              target="_blank"
              rel="noreferrer"
              className="hover:text-[#f3efe6]"
              style={{ transition: 'color 150ms cubic-bezier(0.22, 1, 0.36, 1)' }}
            >
              Flatpak manifest
            </a>
          </div>
        </div>
      </footer>
    </div>
  );
}
