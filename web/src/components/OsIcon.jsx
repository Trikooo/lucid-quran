export default function OsIcon({ id, className = 'h-4 w-4' }) {
  if (id === 'arch') {
    return (
      <svg viewBox="0 0 24 24" fill="currentColor" aria-hidden="true" className={className}>
        <path d="M12 1.8c-.92 2.25-1.48 3.72-2.5 5.91.63.67 1.4 1.45 2.66 2.33-1.35-.56-2.27-1.12-2.96-1.7-1.31 2.74-3.36 6.64-7.53 14.12 3.27-1.89 5.81-3.05 8.17-3.5-.1-.44-.16-.91-.15-1.4l.01-.11c.05-2.06 1.12-3.65 2.39-3.54 1.27.11 2.26 1.87 2.21 3.93-.01.39-.06.76-.13 1.11 2.34.46 4.86 1.62 8.08 3.51-.64-1.17-1.2-2.22-1.75-3.23-.85-.66-1.74-1.52-3.56-2.45 1.25.32 2.14.7 2.84 1.12C14.37 7.6 13.94 6.13 12 1.8Z" />
      </svg>
    );
  }

  if (id === 'flatpak') {
    return (
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.9" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true" className={className}>
        <path d="M12 2.5 20.5 7.4v9.2L12 21.5 3.5 16.6V7.4L12 2.5Z" />
        <path d="M12 12v9.5" />
        <path d="M12 12 20.5 7.4" />
        <path d="M12 12 3.5 7.4" />
        <path d="M12 2.5 20.5 7.4 12 12Z" fill="currentColor" stroke="none" opacity="0.35" />
      </svg>
    );
  }

  if (id === 'macos') {
    return (
      <svg viewBox="0 0 24 24" fill="currentColor" aria-hidden="true" className={className}>
        <path d="M18.71 19.5c-.83 1.24-1.71 2.45-3.05 2.47-1.34.03-1.77-.79-3.29-.79-1.53 0-2 .77-3.27.82-1.31.05-2.3-1.32-3.14-2.53C4.25 17 2.94 12.45 4.7 9.39c.87-1.52 2.43-2.48 4.12-2.51 1.28-.02 2.5.87 3.29.87.78 0 2.26-1.07 3.81-.91.65.03 2.47.26 3.64 1.98-.09.06-2.17 1.28-2.15 3.81.03 3.02 2.65 4.03 2.68 4.04-.03.07-.42 1.44-1.38 2.83M15.97 6.33c.64-.78 1.08-1.86.96-2.94-.93.04-2.06.62-2.72 1.4-.58.68-1.1 1.79-.96 2.84 1.04.08 2.09-.52 2.72-1.3Z" />
      </svg>
    );
  }

  if (id === 'windows') {
    return (
      <svg viewBox="0 0 24 24" fill="currentColor" aria-hidden="true" className={className}>
        <path d="M3 4.5 11.2 3.3v8.1H3V4.5Zm9.4-1.4L21 1.8v9.6h-8.6V3.1ZM3 12.6h8.2v8.1L3 19.5v-6.9Zm9.4 0H21v9.6l-8.6-1.3v-8.3Z" />
      </svg>
    );
  }

  // Generic Linux / terminal fallback
  return (
    <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.9" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true" className={className}>
      <rect x="3" y="4" width="18" height="16" rx="3" />
      <path d="m7 9 3 3-3 3" />
      <path d="M13 15h4" />
    </svg>
  );
}
