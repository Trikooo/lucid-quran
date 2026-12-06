# Lucid Quran

![Page-turn animation in two-page spread](docs/screenshot-page-turn.jpg)

![Keyboard shortcuts overlay](docs/screenshot-shortcuts.jpg)

A keyboard-driven native C++17 and Qt 6 Quick reader for the **604-page, 15-line Madinah mushaf** in **DigitalKhatt New Madina** (Uthman Taha calligraphy) with GPU 3D page-curl physics, color-coded Tajweed, on-demand scholarly Tafsir, per-ayah Al-Minshawi recitation, and full English & Arabic RTL support.

## Highlights

- **Edge-to-edge Madinah mushaf:** All 604 pages rendered with authentic calligraphic justification, 3D open-book spine shading, and three bespoke palettes (`Mushaf Paper`, `Warm Sepia`, `Night Ink`).
- **Tactile GPU 3D page-curl physics:** Drag corners with the mouse, catch airborne pages mid-flight, cancel keyboard flips mid-air, hold arrow keys for thumb-riffle speed, and watch proportional multi-sheet riffles when jumping Surahs or Juz'.
- **Color-coded Tajweed & carved printed legend:** Toggle Tajweed colors (`C`) and the printed Dar Al-Ma'rifah legend carved directly into the page margin (`R`).
- **Arabizi & dual-orthography search:** Instant omni-search (`/` or `Ctrl+K`) supporting page numbers, `2:255`, `j3`, Arabic text without diacritics, and Maghrebi/Arabizi Latin spellings (`fati7a`, `ba9ara`, `3asr`, `i5las`).
- **On-demand Tafsir & Al-Minshawi recitation:** 10 official Tafasir (Quran.com API v4 & QuranEnc API v1) docked opposite the active page, plus per-ayah Sheikh Al-Minshawi Murattal audio — zero pre-bundled bloat, with a dedicated **Settings → Offline** downloader showing pre-download sizes, live speed, and ETA.
- **Customizable shortcuts & Arabic RTL UI:** Rebind any shortcut live in Settings (works in Arabic and Latin keyboard layouts) and switch the entire interface between English and Arabic (`العربية`) instantaneously.

## Download & Install

Prebuilt releases for **Linux (Arch & Flatpak)**, **macOS (Apple Silicon)**, and **Windows (x64)** are published on [GitHub Releases](https://github.com/Trikooo/lucid-quran/releases).

### Arch Linux / Omarchy
```bash
sudo pacman -U https://github.com/Trikooo/lucid-quran/releases/latest/download/lucid-quran-1.0.0-1-x86_64.pkg.tar.zst
```
Or build from source:
```bash
git clone https://github.com/Trikooo/lucid-quran.git && cd lucid-quran && ./bin/install
```

### Flatpak (All Linux Distros)
```bash
flatpak install --user lucid-quran-linux-x86_64.flatpak
flatpak run io.github.trikooo.lucidquran
```

### macOS & Windows
- **macOS:** Download `LucidQuran-macos-arm64.dmg` from Releases and drag `Quran.app` to Applications. *(On first open, right-click → Open or allow in System Settings → Privacy & Security since it is ad-hoc signed.)*
- **Windows:** Download `LucidQuran-windows-x64.zip`, extract, and run `Quran.exe`.

## Keyboard & Mouse Shortcuts

| Shortcut | Action |
|---|---|
| `Space`, `→`, `L`, `PgDn` | Next page / spread (hold to riffle; opposite key cancels mid-air) |
| `Shift+Space`, `←`, `H`, `PgUp` | Previous page / spread |
| Mouse drag | Grab, curl, and catch pages interactively |
| `Right Click` or `Ctrl+.` | Toggle quick action bar |
| `Click` empty space or `Esc` | Deselect verse and close Tafsir |
| `]` / `[` and `}` / `{` | Next / previous surah or juz' (multi-sheet riffle) |
| `gg` / `G` / `<N>g` | First page, last page, or jump to page `N` (e.g. `42g`) |
| `/` or `Ctrl+K` | Omni-search (page, `2:255`, surah, `j3`, Arabic, Arabizi) |
| `S` / `B` | Surah index / Bookmarks & Khatmah progress |
| `J` / `K` or `↓` / `↑` | Focus next or previous verse |
| `Enter` or `E` | Open or close Tafsir for focused verse |
| `P` / `Shift+P` / `A` | Play/pause Al-Minshawi, stop, or cycle Single / Continuous / Repeat |
| `C` / `R` | Toggle Tajweed colors / printed Tajweed legend |
| `T` / `V` | Cycle theme / toggle two-page spread & single page |
| `,` / `?` | Open Settings (Appearance, Reading, Offline, Shortcuts, System) / Shortcuts sheet |

## Build & Test Locally

```bash
./bin/build    # builds build/quran via qmake6 + make
./bin/test     # runs the Qt Test suite offscreen
./bin/install  # builds and installs the Arch package via makepkg -fsi
```

## License

MIT — see [LICENSE](LICENSE).
