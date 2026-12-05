import { FaApple, FaLinux, FaWindows } from 'react-icons/fa6';
import { SiArchlinux, SiFlatpak } from 'react-icons/si';

export default function OsIcon({ id, className = 'h-4 w-4' }) {
  if (id === 'linux') return <FaLinux aria-hidden="true" className={className} />;
  if (id === 'macos') return <FaApple aria-hidden="true" className={className} />;
  if (id === 'windows') return <FaWindows aria-hidden="true" className={className} />;
  if (id === 'arch') return <SiArchlinux aria-hidden="true" className={className} />;
  if (id === 'flatpak') return <SiFlatpak aria-hidden="true" className={className} />;
  return <FaLinux aria-hidden="true" className={className} />;
}
