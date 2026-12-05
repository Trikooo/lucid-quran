import { useEffect, useState } from 'react';
import { Check, Copy, Download } from 'lucide-react';
import OsIcon from './OsIcon.jsx';

const RELEASES_BASE = 'https://github.com/Trikooo/quran/releases/latest/download';
const RELEASES_PAGE = 'https://github.com/Trikooo/quran/releases';

const PLATFORMS = [
  {
    id: 'arch',
    label: 'Arch Linux',
    artifact: 'quran-1.0.0-1-x86_64.pkg.tar.zst',
    href: `${RELEASES_BASE}/quran-1.0.0-1-x86_64.pkg.tar.zst`,
    command: `sudo pacman -U ${RELEASES_BASE}/quran-1.0.0-1-x86_64.pkg.tar.zst`,
    note: 'Works on Arch Linux, Omarchy, EndeavourOS, and CachyOS. ARM64 users can build in one step via git clone and ./bin/install.',
  },
  {
    id: 'flatpak',
    label: 'Flatpak',
    artifact: 'quran-linux-x86_64.flatpak',
    href: `${RELEASES_BASE}/quran-linux-x86_64.flatpak`,
    command: 'flatpak install --user quran-linux-x86_64.flatpak && flatpak run io.github.trikooo.quran',
    note: 'Runs across Ubuntu, Fedora, Debian, Mint, openSUSE, and SteamOS with Wayland, X11, and PipeWire audio.',
  },
  {
    id: 'macos',
    label: 'macOS',
    artifact: 'Quran-macos-arm64.dmg',
    href: `${RELEASES_BASE}/Quran-macos-arm64.dmg`,
    command: 'open Quran-macos-arm64.dmg',
    note: 'Native Apple Silicon bundle. On first launch, right-click Quran.app and choose Open to approve the ad-hoc signature.',
  },
  {
    id: 'windows',
    label: 'Windows',
    artifact: 'Quran-windows-x64.zip',
    href: `${RELEASES_BASE}/Quran-windows-x64.zip`,
    command: 'Expand-Archive Quran-windows-x64.zip -DestinationPath Quran && .\\Quran\\Quran.exe',
    note: 'Portable 64-bit bundle including Qt 6 runtime and the compressed Madinah mushaf font pack. Extract and run.',
  },
];

export function detectDefaultPlatform() {
  if (typeof navigator === 'undefined') return 'arch';
  const ua = navigator.userAgent.toLowerCase();
  if (ua.includes('mac')) return 'macos';
  if (ua.includes('win')) return 'windows';
  return 'arch';
}

export default function DownloadHub() {
  const [selectedId, setSelectedId] = useState('arch');
  const [copied, setCopied] = useState(false);

  useEffect(() => {
    setSelectedId(detectDefaultPlatform());
  }, []);

  const current = PLATFORMS.find((p) => p.id === selectedId) || PLATFORMS[0];

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(current.command);
      setCopied(true);
      setTimeout(() => setCopied(false), 1800);
    } catch {
      setCopied(false);
    }
  };

  return (
    <section id="download" className="mx-auto max-w-[1140px] px-6 py-24 sm:py-32">
      <div className="border-t border-[#232735] pt-20">
        <div className="max-w-[58ch]">
          <h2
            className="font-display font-normal tracking-[-0.025em] text-[#f3efe6]"
            style={{ fontSize: 'var(--text-heading)', lineHeight: 1.06 }}
          >
            Native on Linux, macOS, and Windows
          </h2>
          <p className="mt-4 text-[#9ea3b0]" style={{ fontSize: 'var(--text-body)', lineHeight: 1.65 }}>
            No Electron, no browser engine, and no background telemetry. Download the release package for your operating system or build directly from source.
          </p>
        </div>

        {/* Connected segmented OS control */}
        <div
          role="tablist"
          aria-label="Choose operating system"
          className="mt-10 inline-grid w-full max-w-[620px] grid-cols-2 gap-1 rounded-xl border border-[#272b38] bg-[#14161d] p-1 sm:grid-cols-4"
        >
          {PLATFORMS.map((p) => {
            const active = p.id === selectedId;
            return (
              <button
                key={p.id}
                type="button"
                role="tab"
                aria-selected={active}
                onClick={() => {
                  setSelectedId(p.id);
                  setCopied(false);
                }}
                className={`inline-flex cursor-pointer items-center justify-center gap-2 rounded-lg px-3 py-2.5 font-medium ${
                  active ? 'bg-[#222634] text-[#f3efe6]' : 'text-[#9ea3b0] hover:text-[#f3efe6]'
                }`}
                style={{
                  fontSize: 'var(--text-sm)',
                  transition: 'background-color 160ms cubic-bezier(0.22, 1, 0.36, 1), color 160ms cubic-bezier(0.22, 1, 0.36, 1)',
                }}
              >
                <OsIcon id={p.id} className={`h-4 w-4 shrink-0 ${active ? 'text-[#d4a853]' : 'text-[#9ea3b0]'}`} />
                <span>{p.label}</span>
              </button>
            );
          })}
        </div>

        {/* Selected OS download details */}
        <div className="mt-6 rounded-2xl border border-[#272b38] bg-[#14161d] p-6 sm:p-8">
          <div className="flex flex-col justify-between gap-6 sm:flex-row sm:items-center">
            <div>
              <h3 className="font-medium text-[#f3efe6]" style={{ fontSize: 'var(--text-body)' }}>
                {current.artifact}
              </h3>
              <p className="mt-1.5 max-w-[58ch] text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.6 }}>
                {current.note}
              </p>
            </div>

            <a
              href={current.href}
              className="inline-flex shrink-0 items-center justify-center gap-2 rounded-xl bg-[#d4a853] px-5 py-3 font-semibold text-[#0c0d11] hover:bg-[#e5be70]"
              style={{
                fontSize: 'var(--text-sm)',
                transition: 'background-color 160ms cubic-bezier(0.22, 1, 0.36, 1), transform 160ms cubic-bezier(0.22, 1, 0.36, 1)',
              }}
            >
              <OsIcon id={current.id} className="h-4 w-4 shrink-0" />
              <span>Download for {current.label}</span>
              <Download className="h-4 w-4 shrink-0 opacity-80" aria-hidden="true" />
            </a>
          </div>

          <div className="mt-6 flex items-center justify-between gap-4 rounded-xl border border-[#262a38] bg-[#0c0d11] px-4 py-3">
            <code
              className="overflow-x-auto whitespace-nowrap text-[#e7e1d4]"
              style={{ fontSize: 'var(--text-sm)' }}
            >
              {current.command}
            </code>
            <button
              type="button"
              onClick={handleCopy}
              aria-label="Copy install command"
              className="inline-flex shrink-0 cursor-pointer items-center gap-1.5 rounded-lg border border-[#2d3242] bg-[#161922] px-3 py-1.5 text-[#f3efe6] hover:border-[#d4a853]"
              style={{
                fontSize: 'var(--text-sm)',
                transition: 'border-color 150ms cubic-bezier(0.22, 1, 0.36, 1)',
              }}
            >
              {copied ? (
                <>
                  <Check className="h-3.5 w-3.5 text-[#d4a853]" aria-hidden="true" />
                  <span>Copied</span>
                </>
              ) : (
                <>
                  <Copy className="h-3.5 w-3.5 text-[#9ea3b0]" aria-hidden="true" />
                  <span>Copy</span>
                </>
              )}
            </button>
          </div>

          <div className="mt-5 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)' }}>
            All releases and SHA256 checksums are published on{' '}
            <a
              href={RELEASES_PAGE}
              target="_blank"
              rel="noreferrer"
              className="text-[#f3efe6] underline decoration-[#d4a853]/60 underline-offset-4 hover:decoration-[#d4a853]"
            >
              GitHub Releases
            </a>
            .
          </div>
        </div>
      </div>
    </section>
  );
}
