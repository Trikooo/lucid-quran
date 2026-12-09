import { useEffect, useState } from 'react';
import { Check, Copy, Download, Terminal } from 'lucide-react';
import OsIcon from './OsIcon.jsx';

const RELEASES_BASE = 'https://github.com/Trikooo/lucid-quran/releases/latest/download';
const RELEASES_PAGE = 'https://github.com/Trikooo/lucid-quran/releases';

const OS_TABS = [
  { id: 'linux', label: 'Linux' },
  { id: 'macos', label: 'macOS' },
  { id: 'windows', label: 'Windows' },
];

const LINUX_FORMATS = [
  {
    id: 'flatpak',
    label: 'Flatpak (Any distro)',
    artifact: 'lucid-quran-linux-x86_64.flatpak',
    href: `${RELEASES_BASE}/lucid-quran-linux-x86_64.flatpak`,
    ctaLabel: 'Download Flatpak',
    summary: 'Works across Ubuntu, Fedora, Debian, Mint, openSUSE, Arch, and SteamOS with Wayland, X11, and PipeWire audio.',
    terminal: {
      shellLabel: 'Terminal',
      subtitle: 'Downloads the Flatpak bundle, installs it for your user (no root needed), and opens Lucid Quran.',
      command: `curl -fLO ${RELEASES_BASE}/lucid-quran-linux-x86_64.flatpak && flatpak install --user -y lucid-quran-linux-x86_64.flatpak && flatpak run io.github.trikooo.lucidquran`,
    },
    manual: {
      subtitle: 'Download the .flatpak file in your browser, then install it:',
      steps: [
        'Double-click lucid-quran-linux-x86_64.flatpak in your Downloads folder to open Software / Discover and click Install.',
        'Or install the downloaded file from Terminal:',
      ],
      postCommand: 'flatpak install --user ~/Downloads/lucid-quran-linux-x86_64.flatpak',
    },
  },
  {
    id: 'arch',
    label: 'Arch Linux (pacman)',
    artifact: 'lucid-quran-1.0.0-1-x86_64.pkg.tar.zst',
    href: `${RELEASES_BASE}/lucid-quran-1.0.0-1-x86_64.pkg.tar.zst`,
    ctaLabel: 'Download Arch Package',
    summary: 'Native pacman package for Arch Linux, Omarchy, EndeavourOS, and CachyOS. ARM64 users can build from source with ./bin/install.',
    terminal: {
      shellLabel: 'Terminal',
      subtitle: 'Downloads the Arch package and installs it with pacman in one command.',
      command: `curl -fLO ${RELEASES_BASE}/lucid-quran-1.0.0-1-x86_64.pkg.tar.zst && sudo pacman -U lucid-quran-1.0.0-1-x86_64.pkg.tar.zst`,
    },
    manual: {
      subtitle: 'Download the .pkg.tar.zst file in your browser, then install it:',
      steps: [
        'Save lucid-quran-1.0.0-1-x86_64.pkg.tar.zst to your Downloads folder.',
        'Run pacman on the downloaded package, then launch Lucid Quran from your app launcher:',
      ],
      postCommand: 'sudo pacman -U ~/Downloads/lucid-quran-1.0.0-1-x86_64.pkg.tar.zst',
    },
  },
];

const OS_DOWNLOADS = {
  macos: {
    label: 'macOS',
    artifact: 'LucidQuran-macos-arm64.dmg',
    href: `${RELEASES_BASE}/LucidQuran-macos-arm64.dmg`,
    ctaLabel: 'Download DMG',
    summary: 'Native Apple Silicon bundle. Future versions update automatically inside the app via Lucid Quran → About Lucid Quran.',
    terminal: {
      shellLabel: 'Terminal',
      subtitle: 'Downloads and installs straight to /Applications with no macOS Gatekeeper warning, then opens the app.',
      command: 'curl -fsSL https://raw.githubusercontent.com/Trikooo/lucid-quran/master/install.sh | sh',
    },
    manual: {
      subtitle: 'Prefer downloading the disk image in your browser?',
      steps: [
        'Open LucidQuran-macos-arm64.dmg and drag Lucid Quran into Applications.',
        'First launch only (ad-hoc signed): run the command below once, or allow it in System Settings → Privacy & Security → Open Anyway.',
      ],
      postCommand: 'xattr -cr "/Applications/Lucid Quran.app"',
    },
  },
  windows: {
    label: 'Windows',
    artifact: 'LucidQuran-windows-x64.zip',
    href: `${RELEASES_BASE}/LucidQuran-windows-x64.zip`,
    ctaLabel: 'Download ZIP',
    summary: 'Portable 64-bit bundle with Qt 6 and the Madinah mushaf font pack included. Future updates install inside Settings → About.',
    terminal: {
      shellLabel: 'PowerShell',
      subtitle: 'Downloads the latest release, installs to %LOCALAPPDATA%\\LucidQuran with a Start Menu shortcut, and launches the app.',
      command: 'irm https://raw.githubusercontent.com/Trikooo/lucid-quran/master/install.ps1 | iex',
    },
    manual: {
      subtitle: 'Prefer downloading the portable ZIP in your browser?',
      steps: [
        'Right-click LucidQuran-windows-x64.zip in your Downloads folder and select Extract All…',
        'Open the extracted LucidQuran folder and double-click LucidQuran.exe to run.',
      ],
      postCommand: null,
    },
  },
};

export function detectDefaultPlatform() {
  if (typeof navigator === 'undefined') return 'linux';
  const ua = navigator.userAgent.toLowerCase();
  if (ua.includes('mac')) return 'macos';
  if (ua.includes('win')) return 'windows';
  return 'linux';
}

export function getDirectDownload(platformId) {
  if (platformId === 'macos') return OS_DOWNLOADS.macos;
  if (platformId === 'windows') return OS_DOWNLOADS.windows;
  return LINUX_FORMATS[0];
}

function CommandBox({ command, copyKey, copiedKey, onCopy, ariaLabel }) {
  const isCopied = copiedKey === copyKey;
  return (
    <div className="flex items-center justify-between gap-3 rounded-xl border border-[#262a38] bg-[#0c0d11] px-3.5 py-2.5">
      <code
        className="overflow-x-auto whitespace-nowrap text-[#e7e1d4]"
        style={{ fontSize: 'var(--text-sm)' }}
      >
        {command}
      </code>
      <button
        type="button"
        onClick={() => onCopy(command, copyKey)}
        aria-label={ariaLabel}
        className="inline-flex shrink-0 cursor-pointer items-center gap-1.5 rounded-lg border border-[#2d3242] bg-[#161922] px-2.5 py-1.5 text-[#f3efe6] hover:border-[#d4a853]"
        style={{
          fontSize: '0.8125rem',
          transition: 'border-color 150ms cubic-bezier(0.22, 1, 0.36, 1)',
        }}
      >
        {isCopied ? (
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
  );
}

export default function DownloadHub() {
  const [selectedOs, setSelectedOs] = useState('linux');
  const [linuxFormat, setLinuxFormat] = useState('flatpak');
  const [copiedKey, setCopiedKey] = useState('');

  useEffect(() => {
    setSelectedOs(detectDefaultPlatform());
  }, []);

  const current =
    selectedOs === 'linux'
      ? LINUX_FORMATS.find((f) => f.id === linuxFormat) || LINUX_FORMATS[0]
      : OS_DOWNLOADS[selectedOs];

  const handleCopy = async (text, key) => {
    try {
      await navigator.clipboard.writeText(text);
      setCopiedKey(key);
      setTimeout(() => setCopiedKey((prev) => (prev === key ? '' : prev)), 1800);
    } catch {
      setCopiedKey('');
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
            No Electron, no browser engine, and no background telemetry. Choose either the one-command terminal installer or a manual browser download below.
          </p>
        </div>

        {/* Clean 3-OS segmented selector */}
        <div className="mt-10 flex flex-wrap items-center justify-between gap-4">
          <div
            role="tablist"
            aria-label="Choose operating system"
            className="inline-grid w-full max-w-[440px] grid-cols-3 gap-1 rounded-xl border border-[#272b38] bg-[#14161d] p-1"
          >
            {OS_TABS.map((os) => {
              const active = os.id === selectedOs;
              return (
                <button
                  key={os.id}
                  type="button"
                  role="tab"
                  aria-selected={active}
                  onClick={() => {
                    setSelectedOs(os.id);
                    setCopiedKey('');
                  }}
                  className={`inline-flex cursor-pointer items-center justify-center gap-2 rounded-lg px-3 py-2.5 font-medium ${
                    active ? 'bg-[#222634] text-[#f3efe6]' : 'text-[#9ea3b0] hover:text-[#f3efe6]'
                  }`}
                  style={{
                    fontSize: 'var(--text-sm)',
                    transition:
                      'background-color 160ms cubic-bezier(0.22, 1, 0.36, 1), color 160ms cubic-bezier(0.22, 1, 0.36, 1)',
                  }}
                >
                  <OsIcon id={os.id} className={`h-4 w-4 shrink-0 ${active ? 'text-[#d4a853]' : 'text-[#9ea3b0]'}`} />
                  <span>{os.label}</span>
                </button>
              );
            })}
          </div>

          {selectedOs === 'linux' && (
            <div className="flex flex-wrap items-center gap-2">
              {LINUX_FORMATS.map((fmt) => {
                const active = fmt.id === linuxFormat;
                return (
                  <button
                    key={fmt.id}
                    type="button"
                    onClick={() => {
                      setLinuxFormat(fmt.id);
                      setCopiedKey('');
                    }}
                    className={`inline-flex cursor-pointer items-center gap-2 rounded-lg border px-3.5 py-2 font-medium ${
                      active
                        ? 'border-[#d4a853] bg-[#1c1f29] text-[#f3efe6]'
                        : 'border-[#272b38] bg-[#101218] text-[#9ea3b0] hover:border-[#383e52] hover:text-[#f3efe6]'
                    }`}
                    style={{
                      fontSize: 'var(--text-sm)',
                      transition:
                        'border-color 150ms cubic-bezier(0.22, 1, 0.36, 1), color 150ms cubic-bezier(0.22, 1, 0.36, 1)',
                    }}
                  >
                    <OsIcon id={fmt.id} className={`h-3.5 w-3.5 shrink-0 ${active ? 'text-[#d4a853]' : 'text-[#9ea3b0]'}`} />
                    <span>{fmt.label}</span>
                  </button>
                );
              })}
            </div>
          )}
        </div>

        {/* Two clearly separated installation paths */}
        <div className="mt-6 grid grid-cols-1 gap-5 lg:grid-cols-2">
          {/* Option 1: One-command terminal install (no browser download needed) */}
          <div className="flex flex-col justify-between rounded-2xl border border-[#d4a853]/40 bg-[#14161d] p-6 sm:p-7">
            <div>
              <div className="flex flex-wrap items-center justify-between gap-2">
                <div className="inline-flex items-center gap-2 text-[#f3efe6]">
                  <Terminal className="h-4 w-4 text-[#d4a853]" aria-hidden="true" />
                  <h3 className="font-semibold" style={{ fontSize: 'var(--text-body)' }}>
                    Option 1 · Install via {current.terminal.shellLabel}
                  </h3>
                </div>
                <span
                  className="rounded-full border border-[#d4a853]/40 bg-[#d4a853]/10 px-2.5 py-0.5 font-medium text-[#e5be70]"
                  style={{ fontSize: '0.75rem' }}
                >
                  Recommended
                </span>
              </div>

              <p className="mt-2.5 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.6 }}>
                <span className="font-medium text-[#f3efe6]">No browser download needed.</span>{' '}
                {current.terminal.subtitle}
              </p>

              <div className="mt-5">
                <CommandBox
                  command={current.terminal.command}
                  copyKey="terminal"
                  copiedKey={copiedKey}
                  onCopy={handleCopy}
                  ariaLabel={`Copy ${current.terminal.shellLabel} install command`}
                />
              </div>
            </div>

            <p className="mt-5 text-[#7c8293]" style={{ fontSize: '0.8125rem', lineHeight: 1.55 }}>
              {current.summary}
            </p>
          </div>

          {/* Option 2: Manual browser download + exact post-download steps */}
          <div className="flex flex-col justify-between rounded-2xl border border-[#272b38] bg-[#14161d] p-6 sm:p-7">
            <div>
              <div className="flex flex-wrap items-center justify-between gap-3">
                <div className="inline-flex items-center gap-2 text-[#f3efe6]">
                  <Download className="h-4 w-4 text-[#9ea3b0]" aria-hidden="true" />
                  <h3 className="font-semibold" style={{ fontSize: 'var(--text-body)' }}>
                    Option 2 · Direct Download
                  </h3>
                </div>
                <span
                  className="font-mono text-[#7c8293]"
                  style={{ fontSize: '0.78rem' }}
                >
                  {current.artifact}
                </span>
              </div>

              <p className="mt-2.5 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.6 }}>
                {current.manual.subtitle}
              </p>

              <div className="mt-4">
                <a
                  href={current.href}
                  className="inline-flex items-center justify-center gap-2 rounded-xl bg-[#d4a853] px-5 py-2.5 font-semibold text-[#0c0d11] hover:bg-[#e5be70]"
                  style={{
                    fontSize: 'var(--text-sm)',
                    transition:
                      'background-color 160ms cubic-bezier(0.22, 1, 0.36, 1), transform 160ms cubic-bezier(0.22, 1, 0.36, 1)',
                  }}
                >
                  <OsIcon id={selectedOs} className="h-4 w-4 shrink-0" />
                  <span>{current.ctaLabel}</span>
                  <Download className="h-4 w-4 shrink-0 opacity-80" aria-hidden="true" />
                </a>
              </div>

              <div className="mt-5 border-t border-[#232735] pt-4">
                <p
                  className="font-medium uppercase tracking-[0.06em] text-[#7c8293]"
                  style={{ fontSize: '0.72rem' }}
                >
                  After downloading
                </p>
                <ol className="mt-2.5 space-y-2 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.55 }}>
                  {current.manual.steps.map((step, idx) => (
                    <li key={idx} className="flex items-start gap-2.5">
                      <span
                        className="mt-0.5 inline-flex h-5 w-5 shrink-0 items-center justify-center rounded-full border border-[#2d3242] bg-[#0c0d11] font-mono text-[#e5be70]"
                        style={{ fontSize: '0.72rem' }}
                      >
                        {idx + 1}
                      </span>
                      <span>{step}</span>
                    </li>
                  ))}
                </ol>

                {current.manual.postCommand && (
                  <div className="mt-3">
                    <CommandBox
                      command={current.manual.postCommand}
                      copyKey="manual"
                      copiedKey={copiedKey}
                      onCopy={handleCopy}
                      ariaLabel="Copy post-download command"
                    />
                  </div>
                )}
              </div>
            </div>
          </div>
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
    </section>
  );
}
