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
    label: 'Flatpak',
    artifact: 'lucid-quran-linux-x86_64.flatpak',
    href: `${RELEASES_BASE}/lucid-quran-linux-x86_64.flatpak`,
    ctaLabel: 'Download Flatpak',
    terminal: {
      title: 'Terminal',
      instruction: 'Download, install, and open Lucid Quran:',
      command: `curl -fLO ${RELEASES_BASE}/lucid-quran-linux-x86_64.flatpak && flatpak install --user -y lucid-quran-linux-x86_64.flatpak && flatpak run io.github.trikooo.lucidquran`,
    },
    manual: {
      steps: [
        'Open lucid-quran-linux-x86_64.flatpak in Software or Discover and click Install.',
        'Or install the downloaded file in Terminal:',
      ],
      postCommand: 'flatpak install --user ~/Downloads/lucid-quran-linux-x86_64.flatpak',
    },
  },
  {
    id: 'arch',
    label: 'Arch Linux',
    artifact: 'lucid-quran-1.0.0-1-x86_64.pkg.tar.zst',
    href: `${RELEASES_BASE}/lucid-quran-1.0.0-1-x86_64.pkg.tar.zst`,
    ctaLabel: 'Download Arch Package',
    terminal: {
      title: 'Terminal',
      instruction: 'Download and install with pacman:',
      command: `curl -fLO ${RELEASES_BASE}/lucid-quran-1.0.0-1-x86_64.pkg.tar.zst && sudo pacman -U lucid-quran-1.0.0-1-x86_64.pkg.tar.zst`,
    },
    manual: {
      steps: [
        'Install the downloaded package in Terminal:',
        'Open Lucid Quran from your app launcher or run lucid-quran.',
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
    terminal: {
      title: 'Terminal',
      instruction: 'Download, install to /Applications, and open Lucid Quran:',
      command: 'curl -fsSL https://raw.githubusercontent.com/Trikooo/lucid-quran/master/install.sh | sh',
    },
    manual: {
      steps: [
        'Open LucidQuran-macos-arm64.dmg and drag Lucid Quran to Applications.',
        'If macOS blocks the first launch, run this once in Terminal:',
      ],
      postCommand: 'xattr -cr "/Applications/Lucid Quran.app"',
    },
  },
  windows: {
    label: 'Windows',
    artifact: 'LucidQuran-windows-x64.zip',
    href: `${RELEASES_BASE}/LucidQuran-windows-x64.zip`,
    ctaLabel: 'Download ZIP',
    terminal: {
      title: 'PowerShell',
      instruction: 'Download, install, add a Start Menu shortcut, and open Lucid Quran:',
      command: 'irm https://raw.githubusercontent.com/Trikooo/lucid-quran/master/install.ps1 | iex',
    },
    manual: {
      steps: [
        'Right-click LucidQuran-windows-x64.zip and select Extract All…',
        'Open LucidQuran and run LucidQuran.exe.',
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

function CommandBox({ command, copyKey, copiedKey, onCopy, ariaLabel, primary = false }) {
  const isCopied = copiedKey === copyKey;
  return (
    <div className="flex items-center justify-between gap-3 rounded-xl border border-[#262a38] bg-[#0c0d11] px-3.5 py-2.5">
      <code
        className="no-scrollbar block min-w-0 flex-1 overflow-x-auto whitespace-nowrap py-0.5 text-[#e7e1d4]"
        style={{ fontSize: 'var(--text-sm)' }}
      >
        {command}
      </code>
      <button
        type="button"
        onClick={() => onCopy(command, copyKey)}
        aria-label={ariaLabel}
        className={
          primary
            ? 'inline-flex shrink-0 cursor-pointer items-center gap-1.5 rounded-lg bg-[#d4a853] px-3 py-1.5 font-semibold text-[#0c0d11] hover:bg-[#e5be70]'
            : 'inline-flex shrink-0 cursor-pointer items-center gap-1.5 rounded-lg border border-[#2d3242] bg-[#161922] px-2.5 py-1.5 text-[#f3efe6] hover:border-[#d4a853]'
        }
        style={{
          fontSize: '0.8125rem',
          transition: 'background-color 150ms cubic-bezier(0.22, 1, 0.36, 1), border-color 150ms cubic-bezier(0.22, 1, 0.36, 1)',
        }}
      >
        {isCopied ? (
          <>
            <Check className={`h-3.5 w-3.5 ${primary ? 'text-[#0c0d11]' : 'text-[#d4a853]'}`} aria-hidden="true" />
            <span>Copied</span>
          </>
        ) : (
          <>
            <Copy className={`h-3.5 w-3.5 ${primary ? 'text-[#0c0d11]/80' : 'text-[#9ea3b0]'}`} aria-hidden="true" />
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
            Download Lucid Quran
          </h2>
          <p className="mt-4 text-[#9ea3b0]" style={{ fontSize: 'var(--text-body)', lineHeight: 1.65 }}>
            Install from the command line or download the package directly.
          </p>
        </div>

        {/* Primary level: OS selector */}
        <div
          role="tablist"
          aria-label="Choose operating system"
          className="mt-10 inline-grid w-full max-w-[440px] grid-cols-3 gap-1 rounded-xl border border-[#272b38] bg-[#14161d] p-1"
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

        {/* Selected OS container */}
        <div className="mt-5 rounded-2xl border border-[#272b38] bg-[#14161d] p-5 sm:p-7">
          {/* Secondary level (Linux only): nested package format selector */}
          {selectedOs === 'linux' && (
            <div className="mb-6 flex flex-wrap items-center gap-5 border-b border-[#232735] pb-4">
              <span
                className="font-medium uppercase tracking-[0.06em] text-[#7c8293]"
                style={{ fontSize: '0.72rem' }}
              >
                Package
              </span>
              <div className="flex items-center gap-1" role="tablist" aria-label="Choose Linux package format">
                {LINUX_FORMATS.map((fmt) => {
                  const active = fmt.id === linuxFormat;
                  return (
                    <button
                      key={fmt.id}
                      type="button"
                      role="tab"
                      aria-selected={active}
                      onClick={() => {
                        setLinuxFormat(fmt.id);
                        setCopiedKey('');
                      }}
                      className={`inline-flex cursor-pointer items-center gap-1.5 rounded-lg px-3 py-1.5 font-medium ${
                        active
                          ? 'bg-[#222634] text-[#f3efe6]'
                          : 'text-[#8c92a4] hover:text-[#f3efe6]'
                      }`}
                      style={{
                        fontSize: '0.8125rem',
                        transition:
                          'background-color 150ms cubic-bezier(0.22, 1, 0.36, 1), color 150ms cubic-bezier(0.22, 1, 0.36, 1)',
                      }}
                    >
                      <OsIcon id={fmt.id} className={`h-3.5 w-3.5 shrink-0 ${active ? 'text-[#d4a853]' : 'text-[#8c92a4]'}`} />
                      <span>{fmt.label}</span>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* Two separate install methods */}
          <div className="grid grid-cols-1 gap-5 lg:grid-cols-2">
            {/* Terminal / PowerShell */}
            <div className="rounded-xl border border-[#d4a853]/35 bg-[#101218] p-5 sm:p-6">
              <div className="flex flex-wrap items-center justify-between gap-2">
                <div className="inline-flex items-center gap-2 text-[#f3efe6]">
                  <Terminal className="h-4 w-4 text-[#d4a853]" aria-hidden="true" />
                  <h3 className="font-semibold" style={{ fontSize: 'var(--text-body)' }}>
                    {current.terminal.title}
                  </h3>
                </div>
                <span
                  className="rounded-full border border-[#d4a853]/40 bg-[#d4a853]/10 px-2.5 py-0.5 font-medium text-[#e5be70]"
                  style={{ fontSize: '0.75rem' }}
                >
                  Recommended
                </span>
              </div>

              <p className="mt-2 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.55 }}>
                {current.terminal.instruction}
              </p>

              <div className="mt-4">
                <CommandBox
                  command={current.terminal.command}
                  copyKey="terminal"
                  copiedKey={copiedKey}
                  onCopy={handleCopy}
                  ariaLabel={`Copy ${current.terminal.title} command`}
                  primary
                />
              </div>
            </div>

            {/* Direct Download */}
            <div className="rounded-xl border border-[#232735] bg-[#101218] p-5 sm:p-6">
              <div className="flex flex-wrap items-center justify-between gap-2">
                <div className="inline-flex items-center gap-2 text-[#f3efe6]">
                  <Download className="h-4 w-4 text-[#9ea3b0]" aria-hidden="true" />
                  <h3 className="font-semibold" style={{ fontSize: 'var(--text-body)' }}>
                    Direct download
                  </h3>
                </div>
                <span className="font-mono text-[#7c8293]" style={{ fontSize: '0.78rem' }}>
                  {current.artifact}
                </span>
              </div>

              <div className="mt-4">
                <a
                  href={current.href}
                  className="inline-flex items-center justify-center gap-2 rounded-xl border border-[#2d3242] bg-[#161922] px-5 py-2.5 font-medium text-[#f3efe6] hover:border-[#d4a853]"
                  style={{
                    fontSize: 'var(--text-sm)',
                    transition:
                      'border-color 160ms cubic-bezier(0.22, 1, 0.36, 1), background-color 160ms cubic-bezier(0.22, 1, 0.36, 1)',
                  }}
                >
                  <OsIcon id={selectedOs} className="h-4 w-4 shrink-0 text-[#9ea3b0]" />
                  <span>{current.ctaLabel}</span>
                  <Download className="h-4 w-4 shrink-0 text-[#9ea3b0]" aria-hidden="true" />
                </a>
              </div>

              <ol className="mt-5 space-y-2 border-t border-[#232735] pt-4 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)', lineHeight: 1.55 }}>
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
                    ariaLabel="Copy install command"
                  />
                </div>
              )}
            </div>
          </div>

          <div className="mt-5 text-[#9ea3b0]" style={{ fontSize: 'var(--text-sm)' }}>
            All releases and SHA256 checksums are on{' '}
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
